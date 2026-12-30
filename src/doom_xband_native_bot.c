#include "doom_xband_native_bot.h"
#include "doom_xband_sight.h"
#include "doom_xband_controls.h"
#include "doom_xband_grid.h"
#include "snes/superfx.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
static unsigned Word(const SuperFx *f,unsigned p){return superfx_ram_peek(f,p)|(unsigned)superfx_ram_peek(f,p+1)<<8;}
static uint32_t Random(DoomXbandNativeBot *b){b->seed^=b->seed<<13;b->seed^=b->seed>>17;b->seed^=b->seed<<5;return b->seed;}
static unsigned Weapon(const DoomXbandPlayerContext *p,int distance) {
    unsigned arms=p->hud[9];
    unsigned bullets=p->player_weapon[52]|(unsigned)p->player_weapon[53]<<8;
    unsigned shells=p->player_weapon[54]|(unsigned)p->player_weapon[55]<<8;
    unsigned rockets=p->player_weapon[56]|(unsigned)p->player_weapon[57]<<8;
    unsigned cells=p->player_weapon[58]|(unsigned)p->player_weapon[59]<<8;
    if((arms&64) && cells)return 6;
    if((arms&128) && cells>=40 && distance>=256)return 7;
    if((arms&4) && shells && distance<256)return 3;
    if((arms&16) && bullets)return 4;
    if((arms&32) && rockets && distance>=256)return 5;
    if((arms&4) && shells)return 3;
    return bullets?2:1;
}
void DoomXbandNativeBotReset(DoomXbandNativeBot *b,uint32_t seed){if(b){memset(b,0,sizeof(*b));b->seed=seed?seed:1;}}
static int Monster(const SuperFx *f,unsigned p) {
    return p>=0x5a8e && p<0x6966 && !((p-0x5a8e)%38) && Word(f,p)!=65535 &&
        superfx_ram_peek(f,p+5)>=6 && superfx_ram_peek(f,p+5)<=14 &&
        (superfx_ram_peek(f,p+4)&0x20) && (int16_t)Word(f,p+32)>0;
}
static int EscortSpace(const SuperFx *f,unsigned human,int x,int y) {
    unsigned sector;
    if(x< -32768 || x>32767 || y< -32768 || y>32767 ||
       !DoomXbandLevelSector(f,(int16_t)x,(int16_t)y,&sector))return 0;
    unsigned leader_sector=superfx_ram_peek(f,human+22);
    if(sector>=205 || leader_sector>=205)return 0;
    int floor=(int16_t)Word(f,0x3080+sector*14+2),ceiling=(int16_t)Word(f,0x3080+sector*14+4);
    return ceiling-floor>=56 && abs(floor-(int16_t)Word(f,0x3080+leader_sector*14+2))<=24;
}
static unsigned WeaponPickup(const SuperFx *f,unsigned p,const DoomXbandPlayerContext *player,int supplies,int *x,int *y) {
    unsigned fixed=p>=0x6966;
    if(p<0x5a8e || p>=0x6f06 || (fixed?(p-0x6966)%8:(p-0x5a8e)%38) || Word(f,p)==65535)return 0;
    unsigned flags=superfx_ram_peek(f,p+4),type=superfx_ram_peek(f,p+5);
    if(!(flags&0x10) || (flags&8))return 0;
    /* Dead sergeants carry the native dropped shotgun item flag. */
    unsigned bit=type==7?4:type>=15 && type<=20?4u<<(type-15):0;
    unsigned utility=bit && !(player->hud[9]&bit)?32:0;
    unsigned health=Word(f,player->object+32);
    unsigned armor=player->hud[4]|(unsigned)player->hud[5]<<8;
    if(supplies && !utility) {
        /* A placed gun is also ammunition. An already owned shotgun/chaingun
         * must remain a useful destination when its ammo is exhausted. */
        unsigned gun_ammo=type==7 || type==15?54:type==17?52:type==18?56:type==19 || type==20?58:0;
        unsigned gun_limit=gun_ammo==52?50:gun_ammo==54?12:gun_ammo==56?4:40;
        if(gun_ammo && (player->player_weapon[gun_ammo]|(unsigned)player->player_weapon[gun_ammo+1]<<8)<gun_limit)utility=48;
        if((type==36 || type==37) && health<100)utility=health<40?160:64;
        else if((type==38 || type==42) && health<200)utility=health<40?160:48;
        else if(type>=39 && type<=41 && armor<(type==41?200:100))utility=24;
        else {
            unsigned ammo=type==28 || type==29?52:type==30 || type==31?54:type==32 || type==33?56:type==34 || type==35?58:0;
            unsigned limit=ammo==52?50:ammo==54?12:ammo==56?4:40;
            if(ammo && (ammo==52 || (player->hud[9]&(ammo==54?4:ammo==56?32:192))) && (player->player_weapon[ammo]|(unsigned)player->player_weapon[ammo+1]<<8)<limit)utility=40;
            if(type==27 && (player->player_weapon[52]<50 || player->player_weapon[54]<12))utility=40;
        }
    }
    if(!utility)return 0;
    if(!fixed){*x=(int16_t)Word(f,p+8);*y=(int16_t)Word(f,p+12);return utility;}
    unsigned bank=superfx_ram_peek(f,0x98),address=Word(f,p+6);
    if(bank<0x40 || bank>=0x60 || address>65532)return 0;
    unsigned offset=((bank-0x40)<<16)|address;
    if(offset+4>f->rom_size)return 0;
    const uint8_t *data=f->rom+offset;
    *x=(int16_t)(data[0]|(unsigned)data[1]<<8);*y=(int16_t)(data[2]|(unsigned)data[3]<<8);
    /* Native pickups unlink fixed items without clearing their old record.
     * Check the live sector list, not the stale item/type bytes. */
    unsigned sector;if(!DoomXbandLevelSector(f,(int16_t)*x,(int16_t)*y,&sector))return 0;
    unsigned link=Word(f,0x3080+sector*14+12);
    for(unsigned n=0;link && n<280;n++) {
        if(link==p)return utility;
        if(link<0x5a8e || link>=0x6f06 || (link<0x6966?(link-0x5a8e)%38:(link-0x6966)%8))return 0;
        link=Word(f,link);
    }
    return 0;
}
int DoomXbandNativeBotThink(DoomXbandNativeBot *b,const SuperFx *f,const DoomXbandEngineState *s,
    const DoomXbandLevel *level,const DoomXbandPickups *pickups,unsigned actor,DoomXbandCommand *out) {
    if(!b || !out || !s || !level || actor>1 || s->mode>DOOM_XBAND_COOPERATIVE ||
       (s->mode==DOOM_XBAND_DEATHMATCH && !level->deathmatch_count) ||
       level->deathmatch_count>DOOM_XBAND_MAX_STARTS || s->tick_open || s->damage_open || !DoomXbandEngineSupported(f))return 0;
    unsigned object=s->players[actor].object,enemy=s->players[actor^1].object;
    if(object<0x5a8e || object>=0x6966 || (object-0x5a8e)%38 || enemy<0x5a8e || enemy>=0x6966 || (enemy-0x5a8e)%38 || object==enemy)return 0;
    DoomXbandCommand command={0};b->ticks++;b->visible=b->fired=0;
    unsigned cooperative=s->mode==DOOM_XBAND_COOPERATIVE,human=enemy;
    if(s->players[actor].player_weapon[2] || s->players[actor].player_weapon[3]) {
        b->memory=b->stuck=b->avoid=b->moving=b->route_valid=b->enemy_target=b->weapon_goal=0;b->weapon_ticks=0;b->visited_goals=0;b->scout_remaining=b->escort_valid=0;*out=command;return 1;
    }
    int x=(int16_t)Word(f,object+8),y=(int16_t)Word(f,object+12);
    int leader_distance=cooperative?abs((int16_t)Word(f,human+8)-x)+abs((int16_t)Word(f,human+12)-y):0;
    if(abs(x-b->last_x)+abs(y-b->last_y)>128)b->route_valid=0; /* Teleport/respawn. */
    if(b->moving && abs(x-b->last_x)+abs(y-b->last_y)<2)b->stuck++;else b->stuck=0;
    b->last_x=x;b->last_y=y;
    int visible=0;
    if(cooperative) {
        /* Bound expensive native sight queries. Prefer nearby visible living
         * monsters; the other marine is the leader, never an enemy candidate. */
        if(b->enemy_target && !Monster(f,b->enemy_target)){b->enemy_target=0;b->memory=0;}
        if(b->enemy_target) {
            int ex=(int16_t)Word(f,b->enemy_target+8),ey=(int16_t)Word(f,b->enemy_target+12);
            unsigned distance=(unsigned)(abs(ex-x)+abs(ey-y));
            if(distance>1024 || (distance>256 && abs(ex-(int16_t)Word(f,human+8))+abs(ey-(int16_t)Word(f,human+12))>2048))b->enemy_target=0;
        }
        if(b->enemy_target && !DoomXbandSight(f,object,b->enemy_target,&visible))return 0;
        if(b->ticks%8==1) {
            unsigned candidate[100],score[100],count=0;
            int hx=(int16_t)Word(f,human+8),hy=(int16_t)Word(f,human+12);
            for(unsigned p=0x5a8e;p<0x6966;p+=38)if(Monster(f,p)) {
                int ex=(int16_t)Word(f,p+8),ey=(int16_t)Word(f,p+12);
                unsigned distance=(unsigned)(abs(ex-x)+abs(ey-y));
                if(distance>1024 || (distance>256 && abs(ex-hx)+abs(ey-hy)>2048))continue;
                unsigned i=count++;
                while(i && distance<score[i-1]){score[i]=score[i-1];candidate[i]=candidate[i-1];i--;}
                candidate[i]=p;score[i]=distance;
            }
            /* Always check the two nearest, then rotate through every other
             * candidate. Occluded neighbours cannot starve visible threats.
             * Retain a visible current target between discovery passes. */
            if(!visible)b->enemy_target=0;
            for(unsigned query=0;query<3 && query<count;query++) {
                unsigned i=query<2?query:2+(b->target_scan++%(count-2));
                int seen=0;if(!DoomXbandSight(f,object,candidate[i],&seen))return 0;
                if(seen){b->enemy_target=candidate[i];visible=1;break;}
            }
        }
        enemy=b->enemy_target;
    }
    if(!cooperative && (s->players[actor^1].player_weapon[2] || s->players[actor^1].player_weapon[3])){enemy=0;b->memory=0;}
    if(!cooperative && enemy && !DoomXbandSight(f,object,enemy,&visible))return 0;
    if(visible) {
        b->visible=1;b->seen_x=(int16_t)Word(f,enemy+8);b->seen_y=(int16_t)Word(f,enemy+12);b->memory=cooperative?60:200;
    } else if(b->memory)b->memory--;
    int pickup_x=0,pickup_y=0,pickup=0;
    const DoomXbandPlayerContext *inventory=&s->players[actor];
    if(b->weapon_retry)b->weapon_retry--;else b->weapon_skip=0;
    if(b->weapon_goal && (DoomXbandPickupClaimed(pickups,b->weapon_goal,actor) ||
       !WeaponPickup(f,b->weapon_goal,inventory,!cooperative,&pickup_x,&pickup_y) ||
       abs(pickup_x-x)+abs(pickup_y-y)>(cooperative?512:1536) ||
       (cooperative && (leader_distance>768 || abs(pickup_x-(int16_t)Word(f,human+8))+abs(pickup_y-(int16_t)Word(f,human+12))>768)))) {
        b->weapon_goal=0;b->weapon_ticks=0;
    }
    if(!b->weapon_goal && b->ticks%16==1 && (!cooperative || leader_distance<=768)) {
        unsigned best=~0u;
        for(unsigned p=0x5a8e;p<0x6f06;p+=p<0x6966?38:8) {
            if(DoomXbandPickupClaimed(pickups,p,actor))continue;
            int px,py;unsigned utility=WeaponPickup(f,p,inventory,!cooperative,&px,&py);if(p==b->weapon_skip || !utility)continue;
            unsigned distance=(unsigned)(abs(px-x)+abs(py-y));
            if(distance>(cooperative?512:1536) || distance*32/utility>=best ||
               (cooperative && abs(px-(int16_t)Word(f,human+8))+abs(py-(int16_t)Word(f,human+12))>768))continue;
            best=distance*32/utility;b->weapon_goal=p;pickup_x=px;pickup_y=py;
        }
        b->weapon_ticks=0;
    }
    if(b->weapon_goal && (!visible || (!cooperative && Word(f,object+32)<40) ||
       (abs(b->seen_x-x)+abs(b->seen_y-y)>384 && abs(pickup_x-x)+abs(pickup_y-y)<=192))) {
        pickup=1;b->weapon_seeking_ticks++;
        if(++b->weapon_ticks>240 || (b->stuck>10 && b->weapon_ticks>40)) {
            b->weapon_skip=b->weapon_goal;b->weapon_retry=240;b->weapon_goal=0;b->weapon_ticks=0;pickup=0;
        }
    }
    if(cooperative && !visible && b->memory && abs(b->seen_x-(int16_t)Word(f,human+8))+abs(b->seen_y-(int16_t)Word(f,human+12))>512)b->memory=0;
    if(b->scout_remaining)b->scout_remaining--;
    if(visible || leader_distance>384)b->scout_remaining=0;
    if(cooperative && !visible && !pickup && !b->memory && leader_distance>=64 && leader_distance<320 && b->ticks%160==80) {
        if(!b->navigation_ready) {b->navigation_ready=DoomXbandNavigationBuild(f,&b->navigation)?1:2;b->navigation_identity=Word(f,0x7c)|(uint32_t)superfx_ram_peek(f,0x7e)<<16;}
        if(b->navigation_ready==1) {
            static const int offset[8][2]={{128,0},{90,90},{0,128},{-90,90},{-128,0},{-90,-90},{0,-128},{90,-90}};
            unsigned first=Random(b)&7;
            for(unsigned attempt=0;attempt<8;attempt++) {
                int px=x+offset[(first+attempt)&7][0],py=y+offset[(first+attempt)&7][1];unsigned sector;DoomXbandWaypoint point;
                if(abs(px-(int16_t)Word(f,human+8))+abs(py-(int16_t)Word(f,human+12))>256 ||
                   !DoomXbandLevelSector(f,(int16_t)px,(int16_t)py,&sector) || sector>=205 || (superfx_ram_peek(f,0x3080+sector*14)&8) ||
                   !DoomXbandGridNext(f,&b->navigation,x,y,px,py,&point))continue;
                b->scout_x=px;b->scout_y=py;b->scout_remaining=80;break;
            }
        }
    }
    int tx,ty,direct=visible,positioning=0,positioning_distance=0;
    if(pickup){tx=pickup_x;ty=pickup_y;direct=visible=0;}
    else if(cooperative && !visible && b->scout_remaining && !b->memory) {
        tx=b->scout_x;ty=b->scout_y;direct=0;b->scout_ticks++;
        if(abs(tx-x)+abs(ty-y)<32)b->scout_remaining=0;
    }
    else if(cooperative && !visible && !b->memory) {
        b->memory=0;b->following_ticks++;
        tx=(int16_t)Word(f,human+8);ty=(int16_t)Word(f,human+12);
        if(!DoomXbandSight(f,object,human,&direct))return 0;
        if(leader_distance<320) {
            /* Stay on a rear flank rather than aiming at the leader's body.
             * A slow side change gives idle companions a little movement;
             * it never takes priority over combat, pickups or catching up. */
            int hx=tx,hy=ty;
            if(!b->escort_valid || abs(hx-b->escort_anchor_x)+abs(hy-b->escort_anchor_y)>64 || b->ticks%120==1) {
                double a=Word(f,human+20)*(6.2831853071795864769/65536.0);
                int side=((b->ticks/120+actor)&1)?1:-1;
                b->escort_x=hx-(int)lround(48*cos(a))-(int)lround(side*80*sin(a));
                b->escort_y=hy-(int)lround(48*sin(a))+(int)lround(side*80*cos(a));
                b->escort_anchor_x=hx;b->escort_anchor_y=hy;b->escort_valid=1;
            }
            int px=b->escort_x,py=b->escort_y;
            if(leader_distance<64) {
                /* Sidestep the player's forward lane first. Simply moving
                 * farther ahead can keep blocking their movement and aim. */
                double a=Word(f,human+20)*(6.2831853071795864769/65536.0);
                double sx=-sin(a),sy=cos(a),side=(x-hx)*sx+(y-hy)*sy;
                int sign=side<0?-1:side>0?1:actor?1:-1;
                px=x+(int)lround(sign*80*sx);py=y+(int)lround(sign*80*sy);
                if(!EscortSpace(f,human,px,py)){px=x-(int)lround(sign*80*sx);py=y-(int)lround(sign*80*sy);}
                if(!EscortSpace(f,human,px,py)) {
                    double dx=x-hx,dy=y-hy,length=hypot(dx,dy);
                    if(length<1) {double a=Word(f,human+20)*(6.2831853071795864769/65536.0);dx=-sin(a);dy=cos(a);length=1;}
                    px=x+(int)lround(80*dx/length);py=y+(int)lround(80*dy/length);
                }
            }
            if(EscortSpace(f,human,px,py)) {
                /* Seeing the leader does not establish a clear path to a
                 * flank behind a wall. Route the offset through the same
                 * native-clearance planner used for ordinary following. */
                tx=px;ty=py;positioning=1;positioning_distance=abs(px-x)+abs(py-y);direct=0;b->escort_ticks++;
                if(leader_distance<64)b->yield_ticks++;
            }
        } else b->escort_valid=0;
    }
    else if(visible || b->memory){tx=b->seen_x;ty=b->seen_y;}
    else {
        b->goal%=level->deathmatch_count;
        const DoomXbandStart *point=&level->deathmatch[b->goal];
        if(abs(x-point->x)+abs(y-point->y)<24 || b->stuck>10) {
            b->visited_goals|=UINT64_C(1)<<b->goal;
            uint64_t all=level->deathmatch_count==64?UINT64_MAX:(UINT64_C(1)<<level->deathmatch_count)-1;
            if((b->visited_goals&all)==all)b->visited_goals=0;
            unsigned random=Random(b),best=~0u;
            for(unsigned i=0;i<level->deathmatch_count;i++) {
                if(b->visited_goals&(UINT64_C(1)<<i))continue;
                const DoomXbandStart *candidate=&level->deathmatch[i];
                unsigned score=(unsigned)(abs(x-candidate->x)+abs(y-candidate->y))*16+((random>>(i%16))&15);
                if(score<best){best=score;b->goal=i;}
            }
            point=&level->deathmatch[b->goal];
        }
        tx=point->x;ty=point->y;
    }
    if(!direct) {
        uint32_t identity=Word(f,0x7c)|(uint32_t)superfx_ram_peek(f,0x7e)<<16;
        if(!b->navigation_ready || b->navigation_identity!=identity) {
            b->navigation_ready=DoomXbandNavigationBuild(f,&b->navigation)?1:2;
            b->navigation_identity=identity;b->route_valid=0;
        }
        unsigned from=superfx_ram_peek(f,object+22),destination;
        if(b->navigation_ready==1 && DoomXbandLevelSector(f,(int16_t)tx,(int16_t)ty,&destination)) {
            unsigned goal_changed=cooperative && !pickup?(abs(b->route_goal_x-tx)+abs(b->route_goal_y-ty)>=64):(b->route_goal_x!=tx || b->route_goal_y!=ty);
            if(!b->route_valid || goal_changed || b->route_destination!=destination || b->stuck>10 ||
               abs(x-b->waypoint.x)+abs(y-b->waypoint.y)<24 ||
               (b->waypoint.line!=65535 && b->waypoint.to==from)) {
                b->route_valid=DoomXbandGridNext(f,&b->navigation,x,y,tx,ty,&b->waypoint);
                if(!b->route_valid && from!=destination)
                    b->route_valid=DoomXbandNavigationNext(f,&b->navigation,from,destination,&b->waypoint);
                b->route_destination=destination;
                b->route_goal_x=tx;b->route_goal_y=ty;
            }
            if(b->route_valid){tx=b->waypoint.x;ty=b->waypoint.y;b->routed_ticks++;}
        } else b->route_valid=0;
    } else b->route_valid=0;
    int dx=tx-x,dy=ty-y;
    unsigned desired=(unsigned)(int)(atan2((double)dy,(double)dx)*(65536.0/6.2831853071795864769))&65535u;
    unsigned raw=(desired-Word(f,object+20))&65535u;
    int error=raw>32767?(int)raw-65536:(int)raw;
    command.flags=DOOM_XBAND_COMMAND_MODERN;
    command.yaw=(int16_t)(error>768?768:error< -768?-768:error);
    unsigned input=0;int distance=abs(dx)+abs(dy);
    command.weapon=(uint8_t)Weapon(&s->players[actor],distance);
    if(cooperative && visible && (command.weapon==5 || command.weapon==7)) {
        int hx=(int16_t)Word(f,human+8),hy=(int16_t)Word(f,human+12);
        if(abs(hx-tx)+abs(hy-ty)<384) {
            DoomXbandPlayerContext safe=s->players[actor];safe.hud[9]&=(uint8_t)~(32|128);
            command.weapon=(uint8_t)Weapon(&safe,distance);
        }
    }
    int ranged=command.weapon!=1;
    if(abs(error)<8192 && (!visible || distance>(ranged?(cooperative?160:112):48)) &&
       (!cooperative || visible || pickup || (positioning?positioning_distance>24:leader_distance>96)))input|=0x800;
    if(visible && ranged && abs(error)<4096) {
        /* Keep aim independent of native lateral movement. Change direction
         * in deliberate bursts rather than jittering on every update. */
        input|=((b->ticks/(cooperative?24:16)+actor)&1)?0x10:0x20;
        if(distance<96)input|=0x400;
    }
    if(visible && abs(error)<=1800 && (ranged || distance<=64)){input|=0x4000;b->fired=1;}
    if(cooperative && (input&0x4000)) {
        int64_t ex=(int16_t)Word(f,enemy+8)-x,ey=(int16_t)Word(f,enemy+12)-y;
        int64_t hx=(int16_t)Word(f,human+8)-x,hy=(int16_t)Word(f,human+12)-y;
        int64_t length=ex*ex+ey*ey,dot=ex*hx+ey*hy,cross=ex*hy-ey*hx;
        if(dot>0 && dot<length && (double)cross*(double)cross<784.0*(double)length)input&=~0x4000u;
    }
    if(b->stuck>10 && !b->avoid){b->avoid=16;b->stuck=0;}
    if(b->avoid) {
        /* Real native movement still resolves every collision. Back off and
         * turn at blocked corners; Use below requires an actual interaction. */
        input= b->avoid>12?0x400:0x800;command.yaw=1024;b->avoid--;
    }
    /* Brief nearby adjustments, then a quiet pause. Avoid endless corner
     * fidgeting when the leader is idle; combat, pickups, close yielding and
     * catching up still take priority over this local patrol rest. */
    if(positioning && !visible && !pickup && b->ticks%120>=40 &&
       leader_distance>=64 && leader_distance<=192) {
        input=0;command.yaw=0;b->avoid=b->stuck=0;
    }
    if(b->use_retry)b->use_retry--;
    if(b->ticks%12==0) {
        unsigned line;
        if(DoomXbandNavigationUseLine(f,x,y,Word(f,object+20)+(int)command.yaw,&line) &&
           (b->use_line!=line+1 || !b->use_retry)) {
            input|=0x80;b->use_line=line+1;b->use_retry=60;b->use_count++;
        }
    }
    /* Native Run also raises the collision routine's velocity cap. Keep
     * walking near targets/corners and during blocked-route recovery. */
    int run_distance=cooperative && !visible?leader_distance:distance;
    if((input&0x800) && !b->avoid && abs(error)<2048 && run_distance>128 && (!cooperative || distance>48))input|=0x8000;
    unsigned unsafe_motion=0;
    if(input&0xc30) {
        double a=((Word(f,object+20)+(int)command.yaw)&65535u)*(6.2831853071795864769/65536.0);
        int forward=(input&0x800)?1:(input&0x400)?-1:0;
        int side=(input&0x10)?-1:(input&0x20)?1:0;
        double dx=forward*cos(a)-side*sin(a),dy=forward*sin(a)+side*cos(a),length=hypot(dx,dy);
        int reach=(input&0x8000)?72:32;
        if(length && (input&0x8000) && !DoomXbandNavigationSafeStep(f,x,y,x+(int)lround(reach*dx/length),y+(int)lround(reach*dy/length))) {input&=~0x8000u;reach=32;}
        if(length && !DoomXbandNavigationSafeStep(f,x,y,x+(int)lround(reach*dx/length),y+(int)lround(reach*dy/length))) {
            input&=~0x8c30u;b->hazard_stops++;b->route_valid=0;unsafe_motion=1;
        }
    }
    /* A safety stop clears moving, so the ordinary collision-stuck counter
     * cannot detect this case. Give up a repeatedly unsafe item/scout target
     * instead of standing at the same edge until its long goal timeout. */
    if(unsafe_motion)b->hazard_streak++;else b->hazard_streak=0;
    if(b->hazard_streak>=20) {
        if(b->weapon_goal) {
            b->weapon_skip=b->weapon_goal;b->weapon_retry=240;
            b->weapon_goal=b->weapon_ticks=0;b->abandoned_goals++;
        }
        b->scout_remaining=0;b->route_valid=0;
        if(!visible)b->memory=0;
        if(!cooperative && level->deathmatch_count) {
            b->visited_goals|=UINT64_C(1)<<b->goal;
            b->goal=(b->goal+1)%level->deathmatch_count;
        }
        b->hazard_streak=0;
    }
    const uint8_t *p=s->players[actor].input;
    DoomXbandTickInput previous={(uint16_t)(p[0]|(unsigned)p[1]<<8),(uint16_t)(p[2]|(unsigned)p[3]<<8),
        (uint16_t)(p[4]|(unsigned)p[5]<<8),(uint16_t)(p[6]|(unsigned)p[7]<<8)};
    command.native=DoomXbandPadConvert((uint16_t)input,&previous,(uint16_t)(s->players[actor].hud[12]|(unsigned)s->players[actor].hud[13]<<8));
    b->fired=(input&0x4000)!=0;b->moving=(input&0xc30)!=0;*out=command;return 1;
}
