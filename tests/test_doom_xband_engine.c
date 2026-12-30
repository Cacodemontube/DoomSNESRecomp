#include "doom_xband_engine.h"
#include "doom_xband_controls.h"
#include "doom_xband_level.h"
#include "doom_xband_settings.h"
#include "doom_xband_sight.h"
#include "doom_xband_bus.h"
#include "doom_xband_simulation.h"
#include "doom_xband_private.h"
#include "doom_xband_grid.h"
#include "doom_xband_native_bot.h"
#include "doom_xband_navigation.h"
#include "doom_xband_private.h"
#include "snes/superfx.h"
#include "crc32.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static void Put(uint8_t *p,unsigned a,unsigned v){p[a]=(uint8_t)v;p[a+1]=(uint8_t)(v>>8);}
static unsigned Word(const uint8_t *p,unsigned a){return p[a]|(unsigned)p[a+1]<<8;}
static void Run(SuperFx *fx,unsigned entry) {
    superfx_reset(fx);
    superfx_set_reg(fx,11,0xf800);
    superfx_cpu_write_io(fx,0x301e,(uint8_t)entry);superfx_cpu_write_io(fx,0x301f,(uint8_t)(entry>>8));
    superfx_sync(fx,fx->master_clock+1000000);
    if(superfx_is_running(fx))fprintf(stderr,"Native call %04x stuck at %04x after %llu instructions\n",entry,superfx_reg(fx,15),(unsigned long long)fx->instruction_count);
    CHECK(!superfx_is_running(fx));
}
static void Damage(SuperFx *fx,unsigned amount,unsigned victim) {
    superfx_reset(fx);superfx_set_reg(fx,4,(uint16_t)amount);superfx_set_reg(fx,11,0xf800);
    superfx_set_reg(fx,13,(uint16_t)victim);
    /* Actual generic object-damage dispatch, not a direct player helper. */
    superfx_cpu_write_io(fx,0x301e,0xef);superfx_cpu_write_io(fx,0x301f,0x91);
    superfx_sync(fx,1000000);CHECK(!superfx_is_running(fx));
}
static DoomXbandEngineState Seed(SuperFx *fx) {
    memset(fx->ram,0,65536);Put(fx->ram,8,256);Put(fx->ram,0x19a,0xf800);
    Put(fx->ram,0x3082,0);Put(fx->ram,0x3084,128);
    DoomXbandPlayerContext p[2];
    for(unsigned i=0;i<2;i++) {
        unsigned object=0x5a8e + i*38;
        Put(fx->ram,object+8,100+i*100);Put(fx->ram,object+12,100+i*100);
        Put(fx->ram,object+32,100-i*20);Put(fx->ram,object+34,0);Put(fx->ram,object+36,128);
        fx->ram[object+4]=0xc0;fx->ram[object+5]=(uint8_t)i;
        Put(fx->ram,object+20,0x1000+i*0x6000);
        Put(fx->ram,0x18c,object);Put(fx->ram,0x30,42);
        Put(fx->ram,0x1d2,100-i*20);Put(fx->ram,0x1d4,50+i*30);
        Put(fx->ram,0x1f2,i?0xffe0:64);Put(fx->ram,0x5e,50+i*10);
        CHECK(DoomXbandPlayerCapture(fx,&p[i]));
        /* Distinct data in every byte catches omitted or overlapping fields,
         * rather than testing mostly identical zero-filled contexts. */
        for(unsigned n=0;n<sizeof(p[i].messages);n++)p[i].messages[n]=(uint8_t)(17+n+i*39);
        for(unsigned n=0;n<sizeof(p[i].player_weapon);n++)p[i].player_weapon[n]=(uint8_t)(3*n+i*11);
        for(unsigned n=0;n<sizeof(p[i].hud);n++)p[i].hud[n]=(uint8_t)(5*n+i*23);
        for(unsigned n=0;n<sizeof(p[i].input);n++)p[i].input[n]=(uint8_t)(7*n+i*31);
        Put(p[i].hud,4,50+i*30);Put(p[i].player_weapon,0x5e - 0x2a,50+i*10);
        Put(p[i].player_weapon,2,0);
    }
    DoomXbandEngineState s;CHECK(DoomXbandEngineInit(&s,&p[0],&p[1],0));
    CHECK(DoomXbandPlayerApply(fx,&p[0]));return s;
}
static int Owned(unsigned a) {
    return (a>=0x1a && a<0x22) || (a>=0x2a && a<0x68) ||
        (a>=0x1d0 && a<0x1ec) || (a>=0x1f0 && a<0x1f8) || a==0x18c || a==0x18d;
}
static DoomXbandEngineState NativeSeed(SuperFx *fx,const char *path,unsigned *second) {
    FILE *f=fopen(path,"rb");CHECK(f);
    CHECK(fread(fx->ram,1,65536,f)==65536 && fgetc(f)==EOF);fclose(f);
    CHECK(Word(fx->ram,0x18c)==0x5a8e && Word(fx->ram,0x198)==0x8184);
    *second=0x5a8e + 99*38;
    CHECK(Word(fx->ram,*second)==0xffff); /* Use an actually free fixture slot. */
    memcpy(fx->ram+*second,fx->ram+0x5a8e,38);Put(fx->ram,*second,0);Put(fx->ram,*second+2,0);
    Put(fx->ram,*second+32,80);
    superfx_reset(fx);superfx_set_reg(fx,12,(uint16_t)*second);superfx_set_reg(fx,11,0xf800);
    superfx_cpu_write_io(fx,0x301e,0x3d);superfx_cpu_write_io(fx,0x301f,0x8d);
    superfx_sync(fx,1000000);CHECK(!superfx_is_running(fx)); /* Native sector-list insertion. */
    Put(fx->ram,0x5a8e + 20,0x1000);Put(fx->ram,*second+20,0x7000);
    Put(fx->ram,0x19a,0xf800);Put(fx->ram,8,256);Put(fx->ram,0x1d4,50);
    Put(fx->ram,0x1f0,0);Put(fx->ram,0x1f2,64);Put(fx->ram,0x1f4,0);
    DoomXbandPlayerContext a,b;CHECK(DoomXbandPlayerCapture(fx,&a));b=a;b.object=(uint16_t)*second;
    Put(b.hud,2,80);Put(b.hud,4,80);Put(b.input,2,0xffe0);
    DoomXbandEngineState s;CHECK(DoomXbandEngineInit(&s,&a,&b,0));return s;
}
typedef struct TickHarness {
    DoomXbandEngineState *state;
    DoomXbandTick tick;
    unsigned boundaries,world_passes;
} TickHarness;
static void SectorBoundary(SuperFx *fx,uint32_t pc,void *context) {
    (void)pc;TickHarness *h=context;h->boundaries++;
    int next=DoomXbandTickNext(fx,h->state,&h->tick);CHECK(next);
    if(next==1)superfx_hook_redirect(fx,0x8184);
    else {h->world_passes++;superfx_hook_redirect(fx,0xf800);}
}
static void LevelTests(SuperFx *fx,const char *path) {
    FILE *f=fopen(path,"rb");CHECK(f && fread(fx->ram,1,65536,f)==65536);fclose(f);
    superfx_reset(fx);
    DoomXbandLevel level;CHECK(DoomXbandLevelRead(fx,&level));
    CHECK(level.player_mask==15 && level.deathmatch_count>=2 && level.object_count>4);
    CHECK(level.players[0].x==(int16_t)Word(fx->ram,0x5a8e + 8));
    CHECK(level.players[0].y==(int16_t)Word(fx->ram,0x5a8e + 12));
    for(unsigned n=0;n<256;n++) {
        int16_t x=(int16_t)(n*251u-30000u),y=(int16_t)(n*971u-31000u);
        if(n<level.deathmatch_count){x=level.deathmatch[n].x;y=level.deathmatch[n].y;}
        unsigned sector;CHECK(DoomXbandLevelSector(fx,x,y,&sector));
        superfx_reset(fx);superfx_set_reg(fx,7,(uint16_t)x);superfx_set_reg(fx,8,(uint16_t)y);
        superfx_set_reg(fx,11,0xf800);
        superfx_cpu_write_io(fx,0x301e,0xc9);superfx_cpu_write_io(fx,0x301f,0x8c);
        superfx_sync(fx,1000000);CHECK(!superfx_is_running(fx));
        CHECK(sector==superfx_reg(fx,6));
    }
    uint8_t before[65536];memcpy(before,fx->ram,sizeof(before));
    DoomXbandPlayerContext p={0},unchanged=p;
    CHECK(!DoomXbandLevelAddPlayer(fx,&level.players[0],&p));
    CHECK(!memcmp(before,fx->ram,sizeof(before)) && !memcmp(&p,&unchanged,sizeof(p)));
    unsigned original=Word(fx->ram,0x18c),count=Word(fx->ram,0x172),processed=Word(fx->ram,0x174);
    Put(fx->ram,0x172,count+1);memcpy(before,fx->ram,sizeof(before));
    CHECK(!DoomXbandLevelAddPlayer(fx,&level.deathmatch[0],&p));
    CHECK(!memcmp(before,fx->ram,sizeof(before)) && !memcmp(&p,&unchanged,sizeof(p)));
    Put(fx->ram,0x172,count);
    unsigned spawn=0;
    while(spawn<level.deathmatch_count && !DoomXbandLevelAddPlayer(fx,&level.deathmatch[spawn],&p))spawn++;
    CHECK(spawn<level.deathmatch_count);
    CHECK(p.object!=original && p.object==0x5a8e + count*38);
    CHECK(Word(fx->ram,0x172)==count+1 && Word(fx->ram,0x174)==processed);
    CHECK(Word(fx->ram,0x18c)==original);
    CHECK((int16_t)Word(fx->ram,p.object+8)==level.deathmatch[spawn].x);
    CHECK((int16_t)Word(fx->ram,p.object+12)==level.deathmatch[spawn].y);
    unsigned sector;CHECK(DoomXbandLevelSector(fx,level.deathmatch[spawn].x,level.deathmatch[spawn].y,&sector));
    CHECK(fx->ram[p.object+22]==sector && Word(fx->ram,0x3080+14*sector+12)==p.object);
    CHECK(Word(fx->ram,p.object+2)==0 && fx->ram[p.object+23]==15 && Word(fx->ram,p.object+32)==100);
    CHECK(Word(fx->ram,p.object)==0 || Word(fx->ram,Word(fx->ram,p.object)+2)==p.object);
    DoomXbandPlayerContext fresh;CHECK(DoomXbandPlayerCapture(fx,&fresh));
    DoomXbandEngineState pair;CHECK(DoomXbandEngineInit(&pair,&fresh,&p,0));
    CHECK(DoomXbandEngineSwitch(fx,&pair,1));Put(fx->ram,0x19a,0xf800);Put(fx->ram,0x1f2,64);Put(fx->ram,8,256);
    unsigned angle=Word(fx->ram,p.object+20);Run(fx,0x8184);
    CHECK(Word(fx->ram,p.object+20)==(uint16_t)(angle+64));
    CHECK(DoomXbandEngineSwitch(fx,&pair,0));
    CHECK(DoomXbandEngineBeginDamage(fx,&pair,p.object));
    Put(fx->ram,0,1);Put(fx->ram,0x48,0);Damage(fx,1000,p.object);
    CHECK(DoomXbandEngineEndDamage(fx,&pair));CHECK(DoomXbandEngineFinishTick(fx,&pair));
    CHECK(pair.players[0].frags==1 && pair.scored_dead==2);
    memcpy(before,fx->ram,sizeof(before));DoomXbandEngineState before_pair=pair;
    CHECK(!DoomXbandLevelRespawn(fx,&pair,1,&level.players[0],&fresh));
    CHECK(!memcmp(before,fx->ram,sizeof(before)) && !memcmp(&pair,&before_pair,sizeof(pair)));
    {
        DoomXbandLevel blocked=level;blocked.deathmatch_count=1;blocked.deathmatch[0]=level.players[0];
        CHECK(!DoomXbandLevelRespawnDeathmatch(fx,&pair,1,&blocked,&fresh));
        CHECK(!memcmp(before,fx->ram,sizeof(before)) && !memcmp(&pair,&before_pair,sizeof(pair)));
        unsigned used[DOOM_XBAND_MAX_STARTS]={0},distinct=0;
        for(unsigned trial=0;trial<64;trial++) {
            int chosen_x=0,chosen_y=0;
            for(unsigned replica=0;replica<2;replica++) {
                memcpy(fx->ram,before,sizeof(before));pair=before_pair;pair.ticks=trial*37+1;
                CHECK(DoomXbandLevelRespawnDeathmatch(fx,&pair,1,&level,&fresh));
                int px=(int16_t)Word(fx->ram,p.object+8),py=(int16_t)Word(fx->ram,p.object+12);
                if(replica)CHECK(px==chosen_x && py==chosen_y);
                else {
                    chosen_x=px;chosen_y=py;unsigned found=level.deathmatch_count;
                    for(unsigned i=0;i<level.deathmatch_count;i++)if(level.deathmatch[i].x==px && level.deathmatch[i].y==py){found=i;break;}
                    CHECK(found<level.deathmatch_count);if(!used[found]++)distinct++;
                }
                CHECK(pair.players[0].frags==1 && !pair.scored_dead && Word(fx->ram,p.object+32)==100);
            }
        }
        printf("Shuffled native respawns:64deaths, %u different clear starts, identical choices on paired replicas\n",distinct);
        CHECK(distinct>=2);
        memcpy(fx->ram,before,sizeof(before));pair=before_pair;
    }
    unsigned respawn=0;
    while(respawn<level.deathmatch_count && !DoomXbandLevelRespawn(fx,&pair,1,&level.deathmatch[respawn],&fresh))respawn++;
    CHECK(respawn<level.deathmatch_count && pair.scored_dead==0 && pair.players[0].frags==1);
    CHECK(!memcmp(&pair.players[0],&before_pair.players[0],sizeof(fresh)));
    CHECK(Word(fx->ram,0x18c)==original && Word(fx->ram,0x172)==count+1 && Word(fx->ram,0x174)==processed);
    CHECK(Word(fx->ram,p.object+32)==100 && Word(pair.players[1].player_weapon,2)==0);
    CHECK(Word(pair.players[1].player_weapon,0x5e - 0x2a)==50);
    CHECK(DoomXbandEngineSwitch(fx,&pair,1));
    CHECK(Word(fx->ram,0x1d2)==100 && Word(fx->ram,0x2c)==0);
    Put(fx->ram,0x1f2,64);angle=Word(fx->ram,p.object+20);Run(fx,0x8184);
    CHECK(Word(fx->ram,p.object+20)==(uint16_t)(angle+64));
    CHECK(DoomXbandEngineBeginDamage(fx,&pair,p.object));Damage(fx,1000,p.object);
    CHECK(DoomXbandEngineEndDamage(fx,&pair));pair.local_view=1;
    CHECK(DoomXbandEngineFinishTick(fx,&pair));CHECK(pair.players[0].frags==2);
    unsigned old_sector=fx->ram[p.object+22],other_start=0;
    for(;other_start<level.deathmatch_count;other_start++) {
        unsigned candidate;
        CHECK(DoomXbandLevelSector(fx,level.deathmatch[other_start].x,level.deathmatch[other_start].y,&candidate));
        if(candidate!=old_sector && DoomXbandLevelRespawn(fx,&pair,1,&level.deathmatch[other_start],&fresh))break;
    }
    CHECK(other_start<level.deathmatch_count && pair.active==1 && pair.local_view==1);
    CHECK(fx->ram[p.object+22]!=old_sector && Word(fx->ram,0x2c)==0 && Word(fx->ram,0x1d2)==100);
    CHECK(pair.players[0].frags==2 && pair.scored_dead==0);
    CHECK(DoomXbandEngineBeginDamage(fx,&pair,p.object));Damage(fx,1000,p.object);
    CHECK(DoomXbandEngineEndDamage(fx,&pair));
    uint64_t ticks=pair.ticks;CHECK(DoomXbandEngineScoreDeaths(fx,&pair));
    CHECK(pair.ticks==ticks && pair.players[0].frags==3 && pair.active==1);
    CHECK(DoomXbandEngineScoreDeaths(fx,&pair) && pair.players[0].frags==3);
    CHECK(DoomXbandLevelRespawn(fx,&pair,1,&level.deathmatch[1],&fresh));
    memcpy(before,fx->ram,sizeof(before));int visible=-1;
    SuperFx live_before=*fx;
    CHECK(DoomXbandSight(fx,original,p.object,&visible) && visible==1);
    CHECK(!memcmp(before,fx->ram,sizeof(before)) && !memcmp(&live_before,fx,sizeof(*fx)));
    CHECK(DoomXbandSight(fx,p.object,original,&visible) && visible==1);
    CHECK(!memcmp(before,fx->ram,sizeof(before)));
    DoomXbandTarget candidate;CHECK(DoomXbandTargetBuild(fx,p.object,original,&candidate));
    /* Actor one faces away from actor zero at this original start. Native
     * projection must cull the opponent instead of using actor zero's view. */
    CHECK(!candidate.present && !memcmp(before,fx->ram,sizeof(before)));
    unsigned facing=Word(fx->ram,p.object+20);Put(fx->ram,p.object+20,0xc000);
    memcpy(before,fx->ram,sizeof(before));CHECK(DoomXbandTargetBuild(fx,p.object,original,&candidate));
    CHECK(candidate.present && Word(candidate.object,4)==original && Word(candidate.list,0)==0x9a30);
    CHECK(!memcmp(before,fx->ram,sizeof(before)));Put(fx->ram,p.object+20,facing);
    CHECK(DoomXbandEngineBeginDamage(fx,&pair,p.object));Damage(fx,1000,p.object);
    CHECK(DoomXbandEngineEndDamage(fx,&pair) && DoomXbandEngineScoreDeaths(fx,&pair));
    CHECK(DoomXbandLevelRespawn(fx,&pair,1,&level.deathmatch[0],&fresh));
    memcpy(before,fx->ram,sizeof(before));
    CHECK(DoomXbandSight(fx,original,p.object,&visible) && visible==0);
    CHECK(DoomXbandSight(fx,p.object,original,&visible) && visible==0);
    CHECK(!memcmp(before,fx->ram,sizeof(before)));
    puts("Private native sight: reciprocal nearby-player visibility, authoritative RAM unchanged");
    printf("Level setup: %u objects, %u deathmatch starts; 256 BSP queries match native sector lookup; safe free-slot allocation and native player execution passed\n",level.object_count,level.deathmatch_count);
    puts("Respawn: native lethal damage, occupied-start rejection, same/cross-sector relinking, active/inactive actor restoration, fresh inventory, score preservation and native movement passed");
}
static void NavigationTests(SuperFx *fx,const char *path) {
    FILE *f=fopen(path,"rb");CHECK(f && fread(fx->ram,1,65536,f)==65536);fclose(f);superfx_reset(fx);
    uint8_t before[65536];memcpy(before,fx->ram,sizeof(before));
    DoomXbandNavigation navigation;CHECK(DoomXbandNavigationBuild(fx,&navigation));
    CHECK(navigation.count>0 && navigation.sectors==Word(fx->ram,0x9a));
    unsigned routes=0;
    for(unsigned from=0;from<navigation.sectors;from++)for(unsigned to=0;to<navigation.sectors;to++) {
        DoomXbandWaypoint point;
        if(!DoomXbandNavigationNext(fx,&navigation,from,to,&point))continue;
        unsigned sector;CHECK(point.from==from && point.to<navigation.sectors && point.to!=from);
        CHECK(DoomXbandLevelSector(fx,point.x,point.y,&sector) && sector==point.to);
        routes++;
    }
    CHECK(routes>navigation.sectors && !memcmp(before,fx->ram,sizeof(before)));
    DoomXbandLevel starts;CHECK(DoomXbandLevelRead(fx,&starts) && starts.deathmatch_count>=2);
    DoomXbandWaypoint grid_point,repeat;
    CHECK(DoomXbandGridNext(fx,&navigation,starts.deathmatch[0].x,starts.deathmatch[0].y,
        starts.deathmatch[1].x,starts.deathmatch[1].y,&grid_point));
    CHECK(DoomXbandGridNext(fx,&navigation,starts.deathmatch[0].x,starts.deathmatch[0].y,
        starts.deathmatch[1].x,starts.deathmatch[1].y,&repeat) && !memcmp(&grid_point,&repeat,sizeof(repeat)));
    CHECK(!memcmp(before,fx->ram,sizeof(before)));
    DoomXbandNavigation stale=navigation;stale.identity^=1;repeat=grid_point;
    CHECK(!DoomXbandGridNext(fx,&stale,0,0,0,0,&repeat) && !memcmp(&grid_point,&repeat,sizeof(repeat)));
    CHECK(!DoomXbandGridNext(fx,&navigation,40000,0,0,0,&repeat));
    DoomXbandNavigation low=navigation;memset(low.door,0,sizeof(low.door));
    for(unsigned i=0;i<navigation.sectors;i++){Put(fx->ram,0x3080+i*14+2,0);Put(fx->ram,0x3080+i*14+4,40);}
    CHECK(!DoomXbandGridNext(fx,&low,starts.deathmatch[0].x,starts.deathmatch[0].y,
        starts.deathmatch[1].x,starts.deathmatch[1].y,&repeat));
    memcpy(fx->ram,before,sizeof(before));
    puts("Clearance grid: repeatable read-only route, stale/out-of-range rejection and current native headroom checks passed");
    /* Isolate one real portal to exercise native step/headroom limits and
     * planning through a closed door. Querying never opens that door. */
    DoomXbandNavigation corridor=navigation;corridor.count=1;memset(corridor.door,0,sizeof(corridor.door));
    unsigned near=corridor.portals[0].sector[0],far=corridor.portals[0].sector[1];
    unsigned a=0x3080+near*14,b=0x3080+far*14;
    Put(fx->ram,a+2,0);Put(fx->ram,a+4,128);Put(fx->ram,b+2,24);Put(fx->ram,b+4,128);
    DoomXbandWaypoint passage;CHECK(DoomXbandNavigationNext(fx,&corridor,near,far,&passage));
    Put(fx->ram,b+2,25);CHECK(!DoomXbandNavigationNext(fx,&corridor,near,far,&passage));
    Put(fx->ram,b+2,(uint16_t)-25);CHECK(!DoomXbandNavigationNext(fx,&corridor,near,far,&passage));
    Put(fx->ram,b+2,0);uint8_t old_flags=fx->ram[b];fx->ram[b]|=8;
    CHECK(!DoomXbandNavigationNext(fx,&corridor,near,far,&passage));fx->ram[b]=old_flags;

    Put(fx->ram,b+2,0);CHECK(DoomXbandNavigationNext(fx,&corridor,near,far,&passage));
    int sx=(int)corridor.portals[0].x1+corridor.portals[0].x2-passage.x;
    int sy=(int)corridor.portals[0].y1+corridor.portals[0].y2-passage.y;
    CHECK(DoomXbandNavigationSafeStep(fx,sx,sy,passage.x,passage.y));
    Put(fx->ram,b+2,(uint16_t)-64);CHECK(!DoomXbandNavigationSafeStep(fx,sx,sy,passage.x,passage.y));
    Put(fx->ram,b+2,0);fx->ram[b]|=8;CHECK(!DoomXbandNavigationSafeStep(fx,sx,sy,passage.x,passage.y));fx->ram[b]=old_flags;
    Put(fx->ram,b+2,24);Put(fx->ram,b+4,79);CHECK(!DoomXbandNavigationNext(fx,&corridor,near,far,&passage));
    Put(fx->ram,b+2,0);Put(fx->ram,b+4,0);corridor.door[far]=1;
    CHECK(DoomXbandNavigationNext(fx,&corridor,near,far,&passage) && passage.use && !Word(fx->ram,b+4));
    memcpy(fx->ram,before,sizeof(before));
    DoomXbandWaypoint point={0},saved=point;
    Put(fx->ram,0x7c,Word(fx->ram,0x7c)^1);
    CHECK(!DoomXbandNavigationNext(fx,&navigation,0,1,&point) && !memcmp(&point,&saved,sizeof(point)));
    memcpy(fx->ram,before,sizeof(before));
    DoomXbandNavigation saved_navigation=navigation;Put(fx->ram,0x8e,0);
    CHECK(!DoomXbandNavigationBuild(fx,&navigation) && !memcmp(&navigation,&saved_navigation,sizeof(navigation)));
    memcpy(fx->ram,before,sizeof(before));
    printf("Native navigation: %u portals, %u BSP-validated sector routes, read-only queries and stale/invalid geometry rejection passed\n",navigation.count,routes);
}
static void NativeBotRouteTests(SuperFx *fx,const char *path) {
    FILE *f=fopen(path,"rb");CHECK(f && fread(fx->ram,1,65536,f)==65536);fclose(f);superfx_reset(fx);
    DoomXbandLevel level;DoomXbandPlayerContext fresh,other;unsigned removed;
    CHECK(DoomXbandLevelRead(fx,&level) && DoomXbandPlayerCapture(fx,&fresh));
    CHECK(DoomXbandLevelDeathmatch(fx,&removed) && DoomXbandLevelDeathmatchKeys(fx,&fresh));
    uint8_t setup[65536];memcpy(setup,fx->ram,sizeof(setup));
    unsigned first=0,second=0,found=0;
    for(first=0;first<level.deathmatch_count && !found;first++)for(second=0;second<level.deathmatch_count;second++) {
        memcpy(fx->ram,setup,sizeof(setup));
        if(!DoomXbandLevelPlacePlayer(fx,&level.deathmatch[first],&fresh) ||
           !DoomXbandLevelAddPlayer(fx,&level.deathmatch[second],&other))continue;
        int visible;CHECK(DoomXbandSight(fx,other.object,fresh.object,&visible));
        if(!visible){found=1;break;}
    }
    CHECK(found);first--;
    DoomXbandEngineState pair;CHECK(DoomXbandEngineInit(&pair,&fresh,&other,0));
    pair.players[1].hud[9]=0xff;Put(pair.players[1].hud,2,200);Put(pair.players[1].hud,4,200);Put(fx->ram,other.object+32,200);
    for(unsigned ammo=52;ammo<=58;ammo+=2)Put(pair.players[1].player_weapon,ammo,200);
    DoomXbandSimulation *sim=DoomXbandSimulationCreate(fx,&pair,&fresh);CHECK(sim);
    DoomXbandNativeBot bot;DoomXbandNativeBotReset(&bot,42);bot.goal=first;
    uint8_t visited[205]={0};unsigned sectors=0,running=0;
    for(unsigned tick=0;tick<400;tick++) {
        const SuperFx *core=DoomXbandSimulationCore(sim);const DoomXbandEngineState *state=DoomXbandSimulationState(sim);
        unsigned sector=core->ram[other.object+22];CHECK(sector<205);
        if(!visited[sector]){visited[sector]=1;sectors++;}
        DoomXbandCommand inputs[2]={{0}};
        CHECK(DoomXbandNativeBotThink(&bot,core,state,&level,DoomXbandSimulationPickups(sim),1,&inputs[1]));
        if(inputs[1].native.joy&0x8000) {
            CHECK(inputs[1].native.mouse_y==2880);running++;
        }
        CHECK(DoomXbandSimulationCommands(sim,inputs,3));
    }
    printf("Native routed bot: starts=%u,%u routed_ticks=%u visited_sectors=%u\n",first,second,bot.routed_ticks,sectors);
    printf("safety stops=%u pos=%d,%d goal=%d,%d waypoint=%d,%d\n",bot.hazard_stops,bot.last_x,bot.last_y,bot.route_goal_x,bot.route_goal_y,bot.waypoint.x,bot.waypoint.y);
    CHECK(bot.routed_ticks && sectors>=2);
    printf("Native routed bot: run inputs=%u\n",running);
    CHECK(running);
    DoomXbandSimulationDestroy(sim);
}
static void FloorComplete(SuperFx *fx,uint32_t pc,void *context) {
    *(int *)context=1;fx->sfr&=(uint16_t)~0x20u;superfx_hook_redirect(fx,(uint16_t)pc);
}
static int NativeFloorCall(SuperFx *source,const DoomXbandEngineState *pair,const DoomXbandPlayerContext *fresh,
                           unsigned selected,unsigned sector,int height,int solid) {
    DoomXbandSimulation *sim=DoomXbandSimulationCreate(source,pair,fresh);CHECK(sim);
    SuperFx *core=(SuperFx *)DoomXbandSimulationCore(sim);int done=0;
    /* A controlled room containing only the second marine: other actors
     * cannot accidentally mask an omitted-player obstruction. */
    unsigned object=pair->players[1].object;
    if(!solid)core->ram[object+4]&=(uint8_t)~8u;
    Put(core->ram,0x3080+sector*14+12,object);Put(core->ram,object,0);Put(core->ram,object+2,0);
    Put(core->ram,0x18c,pair->players[selected].object);
    CHECK(superfx_set_pc_hook(core,0xf800,FloorComplete,&done));
    superfx_set_reg(core,9,0x3080+sector*14+2);superfx_set_reg(core,3,(uint16_t)height);superfx_set_reg(core,11,0xf800);
    DoomXbandPrivateStart(core,0xdd1b);superfx_sync(core,1000000);
    CHECK(done && !superfx_is_running(core));int result=(int16_t)superfx_reg(core,0);
    DoomXbandSimulationDestroy(sim);return result;
}
static void NativeFloorPlayerTests(SuperFx *fx,const char *path) {
    FILE *f=fopen(path,"rb");CHECK(f && fread(fx->ram,1,65536,f)==65536);fclose(f);superfx_reset(fx);
    DoomXbandPlayerContext fresh,other;DoomXbandLevel level;unsigned removed;
    CHECK(DoomXbandPlayerCapture(fx,&fresh) && DoomXbandLevelRead(fx,&level) && DoomXbandLevelDeathmatch(fx,&removed));
    unsigned sector=0,start=0;
    for(;start<level.deathmatch_count;start++) {
        CHECK(DoomXbandLevelSector(fx,level.deathmatch[start].x,level.deathmatch[start].y,&sector));
        if(sector!=fx->ram[fresh.object+22] && DoomXbandLevelAddPlayer(fx,&level.deathmatch[start],&other))break;
    }
    CHECK(start<level.deathmatch_count);
    DoomXbandEngineState pair;CHECK(DoomXbandEngineInit(&pair,&fresh,&other,0));
    int floor=(int16_t)Word(fx->ram,0x3080+sector*14+2),ceiling=(int16_t)Word(fx->ram,other.object+36);
    int blocked=ceiling-56+1;CHECK(blocked>floor);
    int first=NativeFloorCall(fx,&pair,&fresh,0,sector,blocked,1),second=NativeFloorCall(fx,&pair,&fresh,1,sector,blocked,1);
    printf("Native floor obstruction: selected0=%d selected1=%d old=%d requested=%d\n",first,second,floor,blocked);
    CHECK(first==floor && second==floor);
    CHECK(NativeFloorCall(fx,&pair,&fresh,0,sector,floor+1,1)==floor+1);
    CHECK(NativeFloorCall(fx,&pair,&fresh,0,sector,blocked,0)==blocked);
    puts("Native floor: second-player headroom obstruction independent of selected actor; unobstructed rise preserved");
}
static void NativeSectorDamageTests(SuperFx *fx,const char *path) {
    FILE *f=fopen(path,"rb");CHECK(f && fread(fx->ram,1,65536,f)==65536);fclose(f);superfx_reset(fx);
    DoomXbandPlayerContext fresh,other;DoomXbandLevel level;unsigned removed,spawn=0;
    CHECK(DoomXbandPlayerCapture(fx,&fresh) && DoomXbandLevelRead(fx,&level) && DoomXbandLevelDeathmatch(fx,&removed));
    while(spawn<level.deathmatch_count && !DoomXbandLevelAddPlayer(fx,&level.deathmatch[spawn],&other))spawn++;
    CHECK(spawn<level.deathmatch_count);
    DoomXbandEngineState pair;CHECK(DoomXbandEngineInit(&pair,&fresh,&other,0));
    DoomXbandSimulation *sim=DoomXbandSimulationCreate(fx,&pair,&fresh);CHECK(sim);
    SuperFx *core=(SuperFx *)DoomXbandSimulationCore(sim);
    /* Converted nukage uses native mutable sector flags, avoiding ROM edits.
     * Both idle marines stand on damaging floors for the same native time. */
    for(unsigned actor=0;actor<2;actor++) {
        unsigned sector=core->ram[pair.players[actor].object+22];
        core->ram[0x3080+sector*14]=8;
    }
    DoomXbandTickInput idle[2]={{0}};
    unsigned face_changes[2]={0},previous_face[2]={~0u,~0u};
    for(unsigned tick=0;tick<100;tick++) {
        CHECK(DoomXbandSimulationStep(sim,idle,3));
        const DoomXbandEngineState *live=DoomXbandSimulationState(sim);
        for(unsigned actor=0;actor<2;actor++) {
            unsigned face=Word(live->players[actor].hud,6); /* $01d6 PlayerFace */
            if(tick && face!=previous_face[actor])face_changes[actor]++;
            previous_face[actor]=face;
        }
    }
    unsigned hp0=Word(core->ram,fresh.object+32),hp1=Word(core->ram,other.object+32);
    printf("Native damaging floors: health=%u,%u after 100 idle updates\n",hp0,hp1);
    CHECK(hp0<100 && hp1<100);
    printf("Native multiplayer faces: changes=%u,%u\n",face_changes[0],face_changes[1]);
    CHECK(face_changes[0] && face_changes[1]);
    DoomXbandSimulationDestroy(sim);
}
typedef struct CoopAcquireTrace {unsigned objects[2],mask,calls;} CoopAcquireTrace;
static void ObserveCoopAcquire(SuperFx *fx,uint32_t pc,void *context) {
    (void)pc;CoopAcquireTrace *trace=context;unsigned target=superfx_reg(fx,13);trace->calls++;
    for(unsigned actor=0;actor<2;actor++)if(target==trace->objects[actor])trace->mask|=1u<<actor;
}
static void CooperativeInventoryTests(SuperFx *fx,const char *path) {
    FILE *file=fopen(path,"rb");CHECK(file && fread(fx->ram,1,65536,file)==65536);fclose(file);superfx_reset(fx);
    DoomXbandPlayerContext fresh,other;DoomXbandLevel level;DoomXbandEngineState pair;
    unsigned original_player=Word(fx->ram,0x18c);uint8_t stale[65536];
    Put(fx->ram,0x1d2,73);Put(fx->ram,original_player+32,90);memcpy(stale,fx->ram,sizeof(stale));
    CHECK(!DoomXbandLevelFreshCoopPlayer(fx,&fresh) && !memcmp(stale,fx->ram,sizeof(stale)));
    Put(fx->ram,original_player+32,100);memcpy(stale,fx->ram,sizeof(stale));
    CHECK(DoomXbandLevelFreshCoopPlayer(fx,&fresh) && Word(fresh.hud,2)==100);
    Put(stale,0x1d2,100);CHECK(!memcmp(stale,fx->ram,sizeof(stale)));
    CHECK(DoomXbandPlayerCapture(fx,&fresh) && DoomXbandLevelRead(fx,&level));
    CHECK(DoomXbandLevelAddCoopPlayer(fx,&level,&other));
    CHECK(DoomXbandEngineInit(&pair,&fresh,&other,0));pair.mode=DOOM_XBAND_COOPERATIVE;
    DoomXbandEngineState previous=pair;previous.ticks=10;Put(previous.players[0].hud,24,11);
    for(unsigned actor=0;actor<2;actor++) {
        DoomXbandPlayerContext *p=&previous.players[actor];
        Put(p->hud,2,73+actor*69);Put(p->hud,4,35+actor*45);p->hud[8]=7;p->hud[9]=255;
        Put(p->hud,12,actor?8:4);p->player_weapon[29]=(uint8_t)actor;
        for(unsigned ammo=0;ammo<4;ammo++)Put(p->player_weapon,52+2*ammo,31+actor*32+ammo*7);
        memset(p->player_weapon+18,0xa5,11);memset(p->messages,0xa5,sizeof(p->messages));
    }
    uint8_t before[65536];memcpy(before,fx->ram,sizeof(before));DoomXbandEngineState original=pair;
    DoomXbandEngineState invalid=previous;Put(invalid.players[1].hud,12,3);
    CHECK(!DoomXbandLevelCarryCoopInventory(fx,&pair,&invalid));
    CHECK(!memcmp(before,fx->ram,sizeof(before)) && !memcmp(&original,&pair,sizeof(pair)));
    CHECK(DoomXbandLevelCarryCoopInventory(fx,&pair,&previous));
    for(unsigned actor=0;actor<2;actor++) {
        const DoomXbandPlayerContext *p=&pair.players[actor],*old=&previous.players[actor],*spawn=&original.players[actor];
        CHECK(p->object==spawn->object && !p->hud[8] && p->hud[9]==255);
        CHECK(Word(fx->ram,p->object+32)==73+actor*69 && Word(p->hud,2)==73+actor*69);
        CHECK(Word(p->hud,4)==35+actor*45 && Word(p->hud,20)==(actor?8:4));
        CHECK(!memcmp(p->player_weapon+52,old->player_weapon+52,8) && p->player_weapon[29]==actor);
        CHECK(!memcmp(p->player_weapon+18,spawn->player_weapon+18,11) && !memcmp(p->messages,spawn->messages,sizeof(p->messages)));
        CHECK(!Word(p->hud,24));
    }
    CHECK(Word(fresh.hud,2)==100);
    DoomXbandSimulation *sim=DoomXbandSimulationCreate(fx,&pair,&fresh);CHECK(sim);
    DoomXbandTickInput idle[2]={{0}};idle[0].weapon_built=4;idle[1].weapon_built=8;
    for(unsigned tick=0;tick<40;tick++)CHECK(DoomXbandSimulationStep(sim,idle,3));
    const DoomXbandEngineState *live=DoomXbandSimulationState(sim);
    CHECK(Word(live->players[0].hud,12)==4 && Word(live->players[1].hud,12)==8);
    DoomXbandSimulationDestroy(sim);
    memcpy(fx->ram,before,sizeof(before));pair=original;
    Put(previous.players[1].player_weapon,2,1);Put(previous.players[1].hud,2,0);
    CHECK(DoomXbandLevelCarryCoopInventory(fx,&pair,&previous));
    CHECK(Word(pair.players[1].hud,2)==100 && pair.players[1].hud[9]==original.players[1].hud[9]);
    CHECK(!memcmp(pair.players[1].player_weapon+52,original.players[1].player_weapon+52,8));
    puts("Cooperative inventory: distinct survivor inventories, native shotgun/chaingun equip, fresh powers/keys, dead-player reset, atomic invalid-input rejection");
}
static void CooperativeCombatTests(SuperFx *fx,const char *path) {
    for(unsigned actor=0;actor<2;actor++) {
        FILE *file=fopen(path,"rb");CHECK(file && fread(fx->ram,1,65536,file)==65536);fclose(file);superfx_reset(fx);
        DoomXbandPlayerContext fresh,other;DoomXbandLevel level;DoomXbandEngineState pair;
        CHECK(DoomXbandPlayerCapture(fx,&fresh) && DoomXbandLevelRead(fx,&level));
        CHECK(DoomXbandLevelAddCoopPlayer(fx,&level,&other));
        CHECK(DoomXbandEngineInit(&pair,&fresh,&other,0));pair.mode=DOOM_XBAND_COOPERATIVE;
        CHECK(DoomXbandEngineSwitch(fx,&pair,actor));
        DoomXbandPlayerContext selected;CHECK(DoomXbandPlayerCapture(fx,&selected));
        unsigned placed=0,enemy=0;
        const int offsets[][2]={{96,0},{-96,0},{0,96},{0,-96},{64,64},{-64,-64}};
        for(unsigned p=0x5a8e;p<0x6966 && !placed;p+=38) {
            if(Word(fx->ram,p)==65535 || fx->ram[p+5]<6 || fx->ram[p+5]>14)continue;
            for(unsigned n=0;n<sizeof(offsets)/sizeof(offsets[0]);n++) {
                DoomXbandStart near={(int16_t)(Word(fx->ram,p+8)+offsets[n][0]),(int16_t)(Word(fx->ram,p+12)+offsets[n][1]),0};
                unsigned sector;
                if(!DoomXbandLevelSector(fx,near.x,near.y,&sector) || sector!=fx->ram[p+22])continue;
                if(DoomXbandLevelPlacePlayer(fx,&near,&selected)){placed=1;enemy=p;break;}
            }
        }
        CHECK(placed && DoomXbandEngineSwitch(fx,&pair,0));
        DoomXbandSimulation *sim=DoomXbandSimulationCreate(fx,&pair,&fresh);CHECK(sim);
        DoomXbandTickInput idle[2]={{0}};unsigned tick,damaged=0,targeted=0;
        for(tick=0;tick<600 && !damaged;tick++) {
            CHECK(DoomXbandSimulationStep(sim,idle,3));
            const DoomXbandEngineState *live=DoomXbandSimulationState(sim);
            damaged=Word(DoomXbandSimulationCore(sim)->ram,live->players[actor].object+32)<100;
            targeted|=Word(DoomXbandSimulationCore(sim)->ram,enemy+34)==live->players[actor].object;
            CHECK(!live->players[0].frags && !live->players[1].frags);
        }
        printf("Cooperative native combat actor=%u nearby_enemy=%04x ticks=%u targeted=%u damaged=%u\n",actor,enemy,tick,targeted,damaged);
        CHECK(targeted && damaged);
        /* Enemy updates precede Player(), so a fatal hit and the automatic
         * co-op respawn can occur within one simulation tick. Save the tick
         * BEFORE it; restoring that snapshot must reproduce both the native
         * fatal attack and the return to the authored player start. */
        uint8_t *wire=malloc(DOOM_XBAND_SIMULATION_WIRE_SIZE);CHECK(wire);
        DoomXbandSimulation *restored=NULL;unsigned respawn_tick=0,after=0;
        for(unsigned n=0;n<1200;n++) {
            const DoomXbandEngineState *before=DoomXbandSimulationState(sim);
            const SuperFx *before_core=DoomXbandSimulationCore(sim);
            unsigned body=before->players[actor].object;
            unsigned old_health=Word(before_core->ram,body+32);
            unsigned old_x=Word(before_core->ram,body+8),old_y=Word(before_core->ram,body+12);
            if(!restored)CHECK(DoomXbandSimulationSave(sim,wire,DOOM_XBAND_SIMULATION_WIRE_SIZE));
            CHECK(DoomXbandSimulationStep(sim,idle,3));
            const DoomXbandEngineState *live=DoomXbandSimulationState(sim);
            const SuperFx *core=DoomXbandSimulationCore(sim);
            CHECK(!live->players[0].frags && !live->players[1].frags);
            CHECK(!DoomXbandEngineRoundEnded(live));
            if(!restored && old_health<100 && Word(core->ram,body+32)==100 &&
               (old_x!=(uint16_t)level.players[actor].x || old_y!=(uint16_t)level.players[actor].y) &&
               Word(core->ram,body+8)==(uint16_t)level.players[actor].x &&
               Word(core->ram,body+12)==(uint16_t)level.players[actor].y) {
                CHECK(!Word(live->players[actor].player_weapon,2));
                CHECK(!(live->scored_dead&(1u<<actor)));
                CHECK(Word(live->players[actor].hud,2)==100);
                CHECK(Word(live->players[actor].player_weapon,52)==50);
                restored=DoomXbandSimulationRestore(fx,wire,DOOM_XBAND_SIMULATION_WIRE_SIZE);CHECK(restored);
                respawn_tick=n+1;
            }
            if(restored) {
                CHECK(DoomXbandSimulationStep(restored,idle,3));
                CHECK(!memcmp(core->ram,DoomXbandSimulationCore(restored)->ram,65536));
                CHECK(!memcmp(live->players,DoomXbandSimulationState(restored)->players,sizeof(live->players)));
                if(++after==64)break;
            }
        }
        printf("Cooperative native death/respawn actor=%u respawn_after=%u identical_ticks=%u\n",actor,respawn_tick,after);
        CHECK(respawn_tick && after==64);
        free(wire);DoomXbandSimulationDestroy(restored);DoomXbandSimulationDestroy(sim);
    }
}
/* Walk through Hangar's real fixed shotgun. Only its type is changed for
 * other cases. All awards, rejections, unlinking and sounds run in the GSU. */
enum { TestPickup=0x6966 };
static void PickupSlotTests(SuperFx *fx) {
    superfx_reset(fx);memset(fx->ram,0,65536);
    DoomXbandPickups items={0};
    unsigned a=TestPickup,b=TestPickup+8,head=0x308c;
    Put(fx->ram,0x9a,1);
    /* Two copies of the same weapon have distinct claims. */
    Put(fx->ram,a+4,0x0f90);Put(fx->ram,b+4,0x0f90);
    CHECK(DoomXbandPickupTaken(fx,&items,DOOM_XBAND_PICKUP_MASK,a,0,head));
    CHECK(!DoomXbandPickupClaimed(&items,b,0) && !DoomXbandPickupClaimed(&items,a,1));
    CHECK(DoomXbandPickupTaken(fx,&items,DOOM_XBAND_PICKUP_MASK,b,0,head));
    CHECK(DoomXbandPickupTaken(fx,&items,DOOM_XBAND_PICKUP_MASK,a,1,head));
    CHECK(DoomXbandPickupsAdvance(fx,&items,1800));
    CHECK(DoomXbandPickupClaimed(&items,a,0) && DoomXbandPickupClaimed(&items,b,0));
    DoomXbandPickupsNewLife(&items,0);
    CHECK(!DoomXbandPickupClaimed(&items,a,0) && !DoomXbandPickupClaimed(&items,b,0));
    CHECK(DoomXbandPickupClaimed(&items,a,1));DoomXbandPickupsNewLife(&items,1);
    /* Adjacent map items may come back together while both former neighbours
     * are missing. Neither one's stale list links may be reused. */
    Put(fx->ram,a,b);Put(fx->ram,b+2,a);
    for(unsigned type=15;type<=48;type++) {
        fx->ram[a+5]=(uint8_t)type;
        CHECK(!DoomXbandPickupTaken(fx,&items,DOOM_XBAND_RESPAWN_ITEMS,a,0,head));
        CHECK(items.slots[DOOM_XBAND_MOVABLE_SLOTS].remaining==((type==43 || type==45)?0:1800));
        memset(&items,0,sizeof(items));
    }
    fx->ram[a+5]=28;fx->ram[b+5]=36;
    CHECK(!DoomXbandPickupTaken(fx,&items,DOOM_XBAND_PICKUP_MASK,a,0,head));
    CHECK(!DoomXbandPickupTaken(fx,&items,DOOM_XBAND_PICKUP_MASK,b,1,head));
    for(unsigned n=0;n<599;n++)CHECK(DoomXbandPickupsAdvance(fx,&items,3));
    CHECK(DoomXbandPickupsAdvance(fx,&items,2) && !Word(fx->ram,head));
    CHECK(DoomXbandPickupsAdvance(fx,&items,1) && Word(fx->ram,head)==b);
    CHECK(!Word(fx->ram,b+2) && Word(fx->ram,b)==a && Word(fx->ram,a+2)==b && !Word(fx->ram,a));
    CHECK(DoomXbandPickupsAdvance(fx,&items,1800) && Word(fx->ram,head)==b && Word(fx->ram,b)==a);
    puts("Pickup slots: separate copies, all item types, simultaneous returns and the exact 1800-field boundary passed");
}
static int PickupVisible(const SuperFx *f) {
    unsigned area;CHECK(DoomXbandLevelSector(f,3264,-3936,&area));
    unsigned p=Word(f->ram,0x308c+area*14),previous=0,count=0,found=0;
    for(;p;p=Word(f->ram,p)) {
        CHECK(p>=0x5a8e && p<0x6f06 && count++<280 && Word(f->ram,p+2)==previous);
        if(p==TestPickup)found++;
        previous=p;
    }
    CHECK(found<=1);return found!=0;
}
static void PositionPickupPlayer(DoomXbandSimulation *sim,unsigned actor,int near_item) {
    SuperFx *f=(SuperFx *)DoomXbandSimulationCore(sim);
    const DoomXbandEngineState *s=DoomXbandSimulationState(sim);
    DoomXbandStart start=near_item?(DoomXbandStart){3264,-3872,0}:(DoomXbandStart){1056,-3616,0};
    CHECK(DoomXbandPlayerApply(f,&s->players[actor]));
    CHECK(DoomXbandLevelPlacePlayer(f,&start,&s->players[actor]));
    CHECK(DoomXbandPlayerApply(f,&s->players[0]));
}
static void WalkOverPickup(DoomXbandSimulation *sim,unsigned actor) {
    DoomXbandTickInput cmd[2]={{0}};
    PositionPickupPlayer(sim,actor,1);
    for(unsigned n=0;n<16;n++) {
        cmd[actor]=DoomXbandPadConvert(0x10,&cmd[actor],2);
        CHECK(DoomXbandSimulationStep(sim,cmd,3));
    }
}
static void CooperativeDropTests(SuperFx *fx,const char *path) {
    for(unsigned type=6;type<=7;type++) {
        FILE *file=fopen(path,"rb");CHECK(file && fread(fx->ram,1,65536,file)==65536);fclose(file);superfx_reset(fx);
        DoomXbandPlayerContext fresh,other,body;DoomXbandLevel level;unsigned removed;
        CHECK(DoomXbandPlayerCapture(fx,&fresh) && DoomXbandLevelRead(fx,&level));
        /* Isolate a finished soldier/sergeant death from the rest of the AI.
         * Use a real linked movable slot at the shotgun, with no active thinker. */
        CHECK(DoomXbandLevelDeathmatch(fx,&removed) && DoomXbandLevelAddCoopPlayer(fx,&level,&other));
        DoomXbandStart here={3264,-3936,0};CHECK(DoomXbandLevelAddPlayer(fx,&here,&body));
        fx->ram[TestPickup+4]&=(uint8_t)~0x10;
        unsigned p=body.object;
        fx->ram[p+4]=0xd0;fx->ram[p+5]=(uint8_t)type;Put(fx->ram,p+32,0);
        DoomXbandEngineState pair;CHECK(DoomXbandEngineInit(&pair,&fresh,&other,0));
        pair.mode=DOOM_XBAND_COOPERATIVE;pair.pickup_rules=DOOM_XBAND_PICKUP_MASK;
        DoomXbandSimulation *sim=DoomXbandSimulationCreate(fx,&pair,&fresh);CHECK(sim);
        WalkOverPickup(sim,0);
        const DoomXbandPickups *items=DoomXbandSimulationPickups(sim);
        const DoomXbandPickupSlot *slot=&items->slots[(p-0x5a8e)/38];
        const SuperFx *core=DoomXbandSimulationCore(sim);
        const DoomXbandEngineState *state=DoomXbandSimulationState(sim);
        CHECK(DoomXbandPickupsValid(core,items,pair.pickup_rules));
        if(type==6) {
            CHECK(Word(state->players[0].player_weapon,52)>50 && !(core->ram[p+4]&0x10) && slot->remaining);
            DoomXbandTickInput idle[2]={{0}};
            unsigned gap=slot->remaining;
            while(gap>3) {CHECK(DoomXbandSimulationStep(sim,idle,3));gap-=3;}
            CHECK(!(core->ram[p+4]&0x10) && DoomXbandSimulationStep(sim,idle,gap));
            CHECK((core->ram[p+4]&0x10) && !slot->remaining);
        } else {
            CHECK((state->players[0].hud[9]&4) && (core->ram[p+4]&0x10) && slot->claims==1);
            PositionPickupPlayer(sim,0,0);
            WalkOverPickup(sim,1);
            CHECK((state->players[1].hud[9]&4) && slot->claims==3);
        }
        DoomXbandSimulationDestroy(sim);
    }
    puts("Co-op drops: a soldier clip returns and the same sergeant shotgun can be taken once per marine");
}
static void PickupRulesTests(SuperFx *fx,const char *path) {
    static const unsigned types[]={28,30,38,40,42,43,44,45,46,47,48,15,16,17,18,19,20};
    const size_t size=DOOM_XBAND_SIMULATION_WIRE_SIZE;
    uint8_t *wire=malloc(size);CHECK(wire);
    for(unsigned rules=0;rules<=DOOM_XBAND_PICKUP_MASK;rules++)for(unsigned i=0;i<sizeof(types)/sizeof(*types);i++) {
        unsigned type=types[i],weapon=type>=15 && type<=20;
        if(!weapon && type!=28 && rules!=DOOM_XBAND_RESPAWN_ITEMS)continue;
        if(weapon && type!=15 && rules!=DOOM_XBAND_PICKUP_MASK)continue;
        FILE *file=fopen(path,"rb");CHECK(file && fread(fx->ram,1,65536,file)==65536);fclose(file);superfx_reset(fx);
        DoomXbandPlayerContext fresh,other;DoomXbandLevel level;unsigned removed;
        CHECK(DoomXbandPlayerCapture(fx,&fresh) && DoomXbandLevelRead(fx,&level) && DoomXbandLevelDeathmatch(fx,&removed));
        CHECK(DoomXbandLevelAddPlayer(fx,&level.deathmatch[0],&other));
        DoomXbandEngineState pair;CHECK(DoomXbandEngineInit(&pair,&fresh,&other,0));pair.pickup_rules=rules;
        CHECK(fx->ram[TestPickup+5]==15 && PickupVisible(fx));
        fx->ram[TestPickup+5]=(uint8_t)type;
        if(type==28 && rules==DOOM_XBAND_RESPAWN_ITEMS) {
            DoomXbandEngineState full=pair;Put(full.players[0].player_weapon,52,200);
            CHECK(DoomXbandPlayerApply(fx,&full.players[0]));
            DoomXbandSimulation *probe=DoomXbandSimulationCreate(fx,&full,&fresh);CHECK(probe);
            WalkOverPickup(probe,0);
            CHECK(PickupVisible(DoomXbandSimulationCore(probe)) &&
                  !DoomXbandSimulationPickups(probe)->slots[DOOM_XBAND_MOVABLE_SLOTS].remaining);
            DoomXbandSimulationDestroy(probe);CHECK(DoomXbandPlayerApply(fx,&pair.players[0]));
        }
        DoomXbandSimulation *sim=DoomXbandSimulationCreate(fx,&pair,&fresh);CHECK(sim);
        WalkOverPickup(sim,0);
        const SuperFx *core=DoomXbandSimulationCore(sim);
        const DoomXbandPickupSlot *slot=&DoomXbandSimulationPickups(sim)->slots[DOOM_XBAND_MOVABLE_SLOTS];
        int stays=weapon && (rules&DOOM_XBAND_WEAPONS_STAY);
        int timed=!stays && (rules&DOOM_XBAND_RESPAWN_ITEMS) && type!=43 && type!=45;
        printf("Native pickup type=%u rules=%u y=%d visible=%d timer=%u claims=%u\n",type,rules,(int16_t)Word(core->ram,fresh.object+12),PickupVisible(core),slot->remaining,slot->claims);
        CHECK(PickupVisible(core)==stays && (slot->remaining!=0)==timed && slot->claims==stays);
        if(type==28 && timed) {
            /* Reject impossible timers, a forged sector and a claim on ammo
             * even with an otherwise well-formed snapshot and fresh CRC. */
            for(unsigned bad=0;bad<3;bad++) {
                CHECK(DoomXbandSimulationSave(sim,wire,size));
                uint8_t *saved=wire+DOOM_XBAND_SIMULATION_PICKUPS+4*DOOM_XBAND_MOVABLE_SLOTS;
                if(!bad)Put(saved,0,1801);
                else if(bad==1)saved[2]^=1;
                else saved[3]=1;
                uint32_t crc=crc32_compute(wire,DOOM_XBAND_SIMULATION_CRC);
                for(unsigned n=0;n<4;n++)wire[DOOM_XBAND_SIMULATION_CRC+n]=(uint8_t)(crc>>(n*8));
                CHECK(!DoomXbandSimulationRestore(fx,wire,size));
            }
        }
        CHECK(DoomXbandSimulationSave(sim,wire,size));
        DoomXbandSimulation *copy=DoomXbandSimulationRestore(fx,wire,size);CHECK(copy);
        CHECK(!memcmp(DoomXbandSimulationPickups(copy),DoomXbandSimulationPickups(sim),sizeof(DoomXbandPickups)));
        DoomXbandSimulationDestroy(sim);sim=copy;
        core=DoomXbandSimulationCore(sim);slot=&DoomXbandSimulationPickups(sim)->slots[DOOM_XBAND_MOVABLE_SLOTS];
        DoomXbandTickInput idle[2]={{0}};
        if(stays) {
            unsigned bit=4u<<(type-15);
            const DoomXbandEngineState *state=DoomXbandSimulationState(sim);
            CHECK((state->players[0].hud[9]&bit) && !(state->players[1].hud[9]&bit));
            uint8_t ammo[8];memcpy(ammo,state->players[0].player_weapon+52,8);
            WalkOverPickup(sim,0);
            CHECK(!memcmp(ammo,state->players[0].player_weapon+52,8) && slot->claims==1);
            PositionPickupPlayer(sim,0,0);
            WalkOverPickup(sim,1);
            CHECK((state->players[1].hud[9]&bit) && slot->claims==3 && PickupVisible(core));
            if(type==15) {
                for(unsigned n=0;n<610;n++)CHECK(DoomXbandSimulationStep(sim,idle,3));
                CHECK(slot->claims==3);
                DoomXbandNativeBot bot;DoomXbandNativeBotReset(&bot,42);bot.weapon_goal=TestPickup;
                DoomXbandCommand cmd;
                CHECK(DoomXbandNativeBotThink(&bot,core,state,&level,DoomXbandSimulationPickups(sim),1,&cmd));
                CHECK(bot.weapon_goal!=TestPickup);
                /* A native death and respawn must release that actor only. */
                SuperFx *f=(SuperFx *)core;
                Put(f->ram,0,1);Put(f->ram,0x48,0);Damage(f,1000,state->players[1].object);
                CHECK(DoomXbandSimulationStep(sim,idle,3));
                CHECK(slot->claims==1 && !(state->players[1].hud[9]&bit));
                WalkOverPickup(sim,1);
                CHECK(slot->claims==3 && (state->players[1].hud[9]&bit));
            }
        } else {
            /* Stop outside pickup range, then advance right to the field
             * boundary. Neither presentation nor saving advances this clock. */
            unsigned wait=timed?slot->remaining:DOOM_XBAND_PICKUP_FIELDS;
            while(wait>1) {
                unsigned step=wait>4?3:wait-1;
                CHECK(DoomXbandSimulationStep(sim,idle,step));wait-=step;
            }
            CHECK(!PickupVisible(core) && slot->remaining==(unsigned)timed);
            CHECK(DoomXbandSimulationStep(sim,idle,1));
            CHECK(PickupVisible(core)==timed && !slot->remaining);
            if(type==28 && timed) {
                unsigned ammo=Word(DoomXbandSimulationState(sim)->players[0].player_weapon,52);
                WalkOverPickup(sim,0);
                CHECK(!PickupVisible(core) && slot->remaining &&
                      Word(DoomXbandSimulationState(sim)->players[0].player_weapon,52)>ammo);
            }
        }
        DoomXbandSimulationDestroy(sim);
    }
    free(wire);
    puts("Native pickup rules: timed items, exclusions, persistent weapons, separate claims, death and snapshot restoration passed");
}
static void BotWeaponPickupTests(SuperFx *fx,const char *path) {
    for(unsigned mode=0;mode<2;mode++)for(unsigned actor=0;actor<2;actor++)for(unsigned kind=0;kind<6;kind++) {
        FILE *file=fopen(path,"rb");CHECK(file && fread(fx->ram,1,65536,file)==65536);fclose(file);superfx_reset(fx);
        DoomXbandPlayerContext fresh,other;DoomXbandLevel level;unsigned removed;
        CHECK(DoomXbandPlayerCapture(fx,&fresh) && DoomXbandLevelRead(fx,&level));
        if(!mode)CHECK(DoomXbandLevelDeathmatch(fx,&removed));
        CHECK(mode?DoomXbandLevelAddCoopPlayer(fx,&level,&other):DoomXbandLevelAddPlayer(fx,&level.deathmatch[0],&other));
        DoomXbandEngineState pair;CHECK(DoomXbandEngineInit(&pair,&fresh,&other,0));pair.mode=(uint8_t)mode;
        unsigned weapon=0x6966,bit=4u<<kind;
        CHECK(fx->ram[weapon+5]==15 && (fx->ram[weapon+4]&0x10));
        /* The stock shotgun stays untouched for kind0. Other cases replace
         * only this fixed item's type to exercise all native weapon pickups. */
        fx->ram[weapon+5]=(uint8_t)(15+kind);
        CHECK(DoomXbandEngineSwitch(fx,&pair,actor));
        DoomXbandPlayerContext selected;CHECK(DoomXbandPlayerCapture(fx,&selected));
        DoomXbandStart start={3264,-3872,0};CHECK(DoomXbandLevelPlacePlayer(fx,&start,&selected));
        if(mode) {
            CHECK(DoomXbandEngineSwitch(fx,&pair,actor^1));
            CHECK(DoomXbandPlayerCapture(fx,&selected));
            unsigned placed=0;
            const int offsets[][2]={{128,0},{-128,0},{0,128},{0,-128}};
            for(unsigned n=0;n<4 && !placed;n++) {
                DoomXbandStart leader={(int16_t)(start.x+offsets[n][0]),(int16_t)(start.y+offsets[n][1]),0};
                placed=DoomXbandLevelPlacePlayer(fx,&leader,&selected);
            }
            CHECK(placed);
        }
        CHECK(DoomXbandEngineSwitch(fx,&pair,0));
        DoomXbandSimulation *sim=DoomXbandSimulationCreate(fx,&pair,&fresh);CHECK(sim);
        DoomXbandNativeBot bot;DoomXbandNativeBotReset(&bot,42);
        unsigned picked=0;uint8_t before[65536];
        for(unsigned tick=0;tick<300;tick++) {
            const SuperFx *core=DoomXbandSimulationCore(sim);
            const DoomXbandEngineState *live=DoomXbandSimulationState(sim);
            DoomXbandCommand commands[2]={{0}};
            memcpy(before,core->ram,sizeof(before));
            CHECK(DoomXbandNativeBotThink(&bot,core,live,&level,DoomXbandSimulationPickups(sim),actor,&commands[actor]));
            CHECK(!memcmp(before,core->ram,sizeof(before)));
            CHECK(DoomXbandSimulationCommands(sim,commands,3));
            live=DoomXbandSimulationState(sim);
            if(live->players[actor].hud[9]&bit) {
                CHECK(!(live->players[actor^1].hud[9]&bit));
                const SuperFx *world=DoomXbandSimulationCore(sim);unsigned sector;
                CHECK(DoomXbandLevelSector(world,3264,-3936,&sector));
                unsigned link=Word(world->ram,0x3080+sector*14+12),count=0;
                while(link && count++<280){CHECK(link!=weapon);link=Word(world->ram,link);}
                CHECK(!link);
                picked=tick+1;break;
            }
        }
        printf("Native bot weapon pickup mode=%u actor=%u kind=%u picked_after=%u seeking=%u\n",mode,actor,kind,picked,bot.weapon_seeking_ticks);
        CHECK(picked && bot.weapon_seeking_ticks);
        if(actor==0 && kind==0) {
            DoomXbandCommand idle[2]={{0}};
            for(unsigned tick=0;tick<900;tick++)CHECK(DoomXbandSimulationCommands(sim,idle,3));
            const SuperFx *world=DoomXbandSimulationCore(sim);unsigned sector;
            CHECK(DoomXbandLevelSector(world,3264,-3936,&sector));
            unsigned link=Word(world->ram,0x3080+sector*14+12),visits=0;
            while(link && visits++<280){CHECK(link!=weapon);link=Word(world->ram,link);}
            CHECK(!link);printf("Native item persistence mode=%u: taken shotgun still absent after45 simulated seconds\n",mode);
        }
        const DoomXbandEngineState *live=DoomXbandSimulationState(sim);
        DoomXbandCommand command;
        CHECK(DoomXbandNativeBotThink(&bot,DoomXbandSimulationCore(sim),live,&level,DoomXbandSimulationPickups(sim),actor,&command));
        CHECK(bot.weapon_goal!=weapon);
        DoomXbandNativeBot other_bot;DoomXbandNativeBotReset(&other_bot,43);
        CHECK(DoomXbandNativeBotThink(&other_bot,DoomXbandSimulationCore(sim),live,&level,DoomXbandSimulationPickups(sim),actor^1,&command));
        CHECK(other_bot.weapon_goal!=weapon); /* Do not chase stale taken items. */
        DoomXbandSimulationDestroy(sim);
    }
}
static void BotSupplyTests(SuperFx *fx,const char *path) {
    const unsigned types[]={36,37,28,30,32,34,40,15,17,18,19,20};
    for(unsigned actor=0;actor<2;actor++)for(unsigned i=0;i<sizeof(types)/sizeof(*types);i++) {
        FILE *file=fopen(path,"rb");CHECK(file && fread(fx->ram,1,65536,file)==65536);fclose(file);superfx_reset(fx);
        DoomXbandPlayerContext fresh,other;DoomXbandLevel level;unsigned removed;
        CHECK(DoomXbandPlayerCapture(fx,&fresh) && DoomXbandLevelRead(fx,&level) && DoomXbandLevelDeathmatch(fx,&removed));
        CHECK(DoomXbandLevelAddPlayer(fx,&level.deathmatch[0],&other));
        DoomXbandEngineState pair;CHECK(DoomXbandEngineInit(&pair,&fresh,&other,0));
        fx->ram[0x6966+5]=(uint8_t)types[i];
        /* Isolate native consumption/desire for this resource, not a
         * competition against closer stock supplies elsewhere in Hangar. */
        for(unsigned item=0x6966+8;item<0x6f06;item+=8)fx->ram[item+4]&=(uint8_t)~0x10u;

        CHECK(DoomXbandEngineSwitch(fx,&pair,actor));DoomXbandPlayerContext selected;CHECK(DoomXbandPlayerCapture(fx,&selected));
        DoomXbandStart start={3264,-3872,0};CHECK(DoomXbandLevelPlacePlayer(fx,&start,&selected));
        CHECK(DoomXbandEngineSwitch(fx,&pair,0));
        for(unsigned a=0;a<2;a++) {
            unsigned health=types[i]==36 || types[i]==37?25:200;
            pair.players[a].hud[9]=0xff;Put(pair.players[a].hud,2,health);Put(pair.players[a].hud,4,types[i]==40?0:200);
            for(unsigned ammo=52;ammo<=58;ammo+=2)Put(pair.players[a].player_weapon,ammo,200);
            unsigned wanted=types[i]==28 || types[i]==17?52:types[i]==30 || types[i]==15?54:types[i]==32 || types[i]==18?56:types[i]==34 || types[i]==19 || types[i]==20?58:0;
            if(wanted)Put(pair.players[a].player_weapon,wanted,0);
            Put(fx->ram,pair.players[a].object+32,health);
        }
        CHECK(DoomXbandPlayerApply(fx,&pair.players[0]));
        DoomXbandSimulation *sim=DoomXbandSimulationCreate(fx,&pair,&fresh);CHECK(sim);
        if(actor==0 && i==0) {
            uint8_t *wire=malloc(DOOM_XBAND_SIMULATION_WIRE_SIZE);CHECK(wire && DoomXbandSimulationSave(sim,wire,DOOM_XBAND_SIMULATION_WIRE_SIZE));
            for(unsigned side=0x10;side<=0x20;side+=0x10) {
                DoomXbandSimulation *probe=DoomXbandSimulationRestore(fx,wire,DOOM_XBAND_SIMULATION_WIRE_SIZE);CHECK(probe);
                SuperFx *core=(SuperFx *)DoomXbandSimulationCore(probe);Put(core->ram,pair.players[0].object+20,0);
                int oldy=(int16_t)Word(core->ram,pair.players[0].object+12);DoomXbandTickInput cmd[2]={{0}};
                for(unsigned tick=0;tick<6;tick++){cmd[0]=DoomXbandPadConvert((uint16_t)side,&cmd[0],2);CHECK(DoomXbandSimulationStep(probe,cmd,3));}
                printf("Native strafe raw=%x delta_y=%d\n",side,(int16_t)Word(core->ram,pair.players[0].object+12)-oldy);
                CHECK(side==0x10 ? (int16_t)Word(core->ram,pair.players[0].object+12)<oldy : (int16_t)Word(core->ram,pair.players[0].object+12)>oldy);
                DoomXbandSimulationDestroy(probe);
            }
            free(wire);
        }
        if(actor==0 && i==0) {
            SuperFx *probe=(SuperFx *)DoomXbandSimulationCore(sim);
            unsigned sector=probe->ram[pair.players[actor].object+22],address=0x3080+sector*14+4;
            unsigned old_ceiling=Word(probe->ram,address),old_angle=Word(probe->ram,pair.players[actor].object+20);
            Put(probe->ram,pair.players[actor].object+20,0xc000);
            Put(probe->ram,address,Word(probe->ram,address-2)+40);
            uint8_t before[65536];memcpy(before,probe->ram,sizeof(before));
            DoomXbandNativeBot stalled;DoomXbandNativeBotReset(&stalled,42);
            for(unsigned decision=0;decision<80 && !stalled.abandoned_goals;decision++) {
                DoomXbandCommand cmd;
                CHECK(DoomXbandNativeBotThink(&stalled,probe,DoomXbandSimulationState(sim),&level,DoomXbandSimulationPickups(sim),actor,&cmd));
                CHECK(!cmd.native.mouse_y && !cmd.native.mouse_x);
            }
            CHECK(stalled.abandoned_goals && stalled.weapon_skip==0x6966 && stalled.weapon_retry);
            CHECK(!memcmp(before,probe->ram,sizeof(before)));
            Put(probe->ram,address,old_ceiling);Put(probe->ram,pair.players[actor].object+20,old_angle);
            puts("Bot blocked supply: repeated native headroom safety stops abandon the item without changing world RAM");
        }
        DoomXbandNativeBot bot;DoomXbandNativeBotReset(&bot,42);unsigned picked=0;
        unsigned offset=types[i]==28 || types[i]==17?52:types[i]==30 || types[i]==15?54:types[i]==32 || types[i]==18?56:58;
        for(unsigned tick=0;tick<240;tick++) {
            DoomXbandCommand command[2]={{0}};
            CHECK(DoomXbandNativeBotThink(&bot,DoomXbandSimulationCore(sim),DoomXbandSimulationState(sim),&level,DoomXbandSimulationPickups(sim),actor,&command[actor]));
            CHECK(DoomXbandSimulationCommands(sim,command,3));
            const DoomXbandPlayerContext *p=&DoomXbandSimulationState(sim)->players[actor];
            if(types[i]==36 || types[i]==37 ? Word(DoomXbandSimulationCore(sim)->ram,pair.players[actor].object+32)>25 : types[i]==40 ? Word(p->hud,4)>0 : Word(p->player_weapon,offset)>0){picked=tick+1;break;}
        }
        printf("DM supply actor=%u type=%u pickup_after=%u goal=%x pos=%d,%d stops=%u ammo=%u,%u,%u,%u\n",actor,types[i],picked,bot.weapon_goal,bot.last_x,bot.last_y,bot.hazard_stops,Word(DoomXbandSimulationState(sim)->players[actor].player_weapon,52),Word(DoomXbandSimulationState(sim)->players[actor].player_weapon,54),Word(DoomXbandSimulationState(sim)->players[actor].player_weapon,56),Word(DoomXbandSimulationState(sim)->players[actor].player_weapon,58));CHECK(picked && bot.weapon_seeking_ticks);
        DoomXbandSimulationDestroy(sim);
    }
}
static void CooperativeBotOcclusionTest(SuperFx *fx,const char *path) {
    FILE *file=fopen(path,"rb");CHECK(file && fread(fx->ram,1,65536,file)==65536);fclose(file);superfx_reset(fx);
    DoomXbandPlayerContext fresh,other;DoomXbandLevel level;DoomXbandEngineState pair;
    CHECK(DoomXbandPlayerCapture(fx,&fresh) && DoomXbandLevelRead(fx,&level));
    CHECK(DoomXbandLevelAddCoopPlayer(fx,&level,&other));
    CHECK(DoomXbandEngineInit(&pair,&fresh,&other,0));pair.mode=DOOM_XBAND_COOPERATIVE;
    CHECK(DoomXbandEngineSwitch(fx,&pair,1));
    DoomXbandPlayerContext selected;CHECK(DoomXbandPlayerCapture(fx,&selected));
    DoomXbandStart start={3296,-3968,0};
    CHECK(DoomXbandLevelPlacePlayer(fx,&start,&selected));
    unsigned hidden=0x5b00,target=0x5ada;
    int seen=0;CHECK(DoomXbandSight(fx,other.object,hidden,&seen) && !seen);
    CHECK(DoomXbandSight(fx,other.object,target,&seen) && seen);
    /* Decision-only crowded-room fixture: three additional monsters share
     * the nearer occluded monster's genuine native position/sector. No
     * simulation is advanced with these unlinked test records. */
    unsigned copies=0;
    for(unsigned p=0x5a8e;p<0x6966 && copies<3;p+=38)if(Word(fx->ram,p)==65535) {
        memcpy(fx->ram+p,fx->ram+hidden,38);copies++;
    }
    CHECK(copies==3);
    uint8_t leader_record[38];memcpy(leader_record,fx->ram+fresh.object,38);
    /* Keep the leader nearby in this decision-only fixture. */
    Put(fx->ram,fresh.object+8,(unsigned)start.x);Put(fx->ram,fresh.object+12,(unsigned)start.y);
    fx->ram[fresh.object+22]=fx->ram[other.object+22];
    DoomXbandNativeBot bot;DoomXbandNativeBotReset(&bot,42);DoomXbandCommand command;
    uint8_t before[65536];memcpy(before,fx->ram,sizeof(before));
    unsigned acquired=0;
    for(unsigned tick=0;tick<64;tick++) {
        CHECK(DoomXbandNativeBotThink(&bot,fx,&pair,&level,NULL,1,&command));
        CHECK(!memcmp(before,fx->ram,sizeof(before)));
        if(bot.visible){CHECK(bot.enemy_target==target);acquired=tick+1;break;}
    }
    CHECK(acquired);
    for(unsigned tick=0;tick<32;tick++) {
        CHECK(DoomXbandNativeBotThink(&bot,fx,&pair,&level,NULL,1,&command));
        CHECK(bot.visible && bot.enemy_target==target);
        CHECK(!memcmp(before,fx->ram,sizeof(before)));
    }
    memcpy(fx->ram+fresh.object,leader_record,38);
    CHECK(DoomXbandNativeBotThink(&bot,fx,&pair,&level,NULL,1,&command));
    CHECK(!bot.visible && bot.enemy_target!=target && bot.following_ticks);
    printf("Companion crowded-room sight: visible target=%04x acquired_after=%u stable_updates=32, world unchanged\n",target,acquired);
}
static void CooperativeBotTests(SuperFx *fx,const char *path) {
    CooperativeBotOcclusionTest(fx,path);
    for(unsigned scenario=0;scenario<4;scenario++) {
        FILE *file=fopen(path,"rb");CHECK(file && fread(fx->ram,1,65536,file)==65536);fclose(file);superfx_reset(fx);
        DoomXbandPlayerContext fresh,other;DoomXbandLevel level;DoomXbandEngineState pair;
        CHECK(DoomXbandPlayerCapture(fx,&fresh) && DoomXbandLevelRead(fx,&level));
        if(!scenario){unsigned removed;CHECK(DoomXbandLevelDeathmatch(fx,&removed) && removed);fresh.hud[8]=7;CHECK(DoomXbandPlayerApply(fx,&fresh));}
        CHECK(DoomXbandLevelAddCoopPlayer(fx,&level,&other));
        CHECK(DoomXbandEngineInit(&pair,&fresh,&other,0));pair.mode=DOOM_XBAND_COOPERATIVE;
        unsigned enemy=0,placed=0;
        if(!scenario) {
            for(unsigned i=0;i<level.deathmatch_count;i++) {
                const DoomXbandStart *start=&level.deathmatch[i];
                int distance=abs(start->x-(int16_t)Word(fx->ram,other.object+8))+abs(start->y-(int16_t)Word(fx->ram,other.object+12));
                if(distance>256 && distance<1600 && DoomXbandLevelPlacePlayer(fx,start,&fresh)){placed=1;break;}
            }
        } else {
            CHECK(DoomXbandEngineSwitch(fx,&pair,1));
            DoomXbandPlayerContext selected;CHECK(DoomXbandPlayerCapture(fx,&selected));
            const int offsets[][3]={{96,0,0x8000},{-96,0,0},{0,96,0xc000},{0,-96,0x4000}};
            for(unsigned p=0x5a8e;p<0x6966 && !placed;p+=38) {
                if(Word(fx->ram,p)==65535 || fx->ram[p+5]!=6)continue;
                for(unsigned i=0;i<4;i++) {
                    DoomXbandStart start={(int16_t)(Word(fx->ram,p+8)+offsets[i][0]),(int16_t)(Word(fx->ram,p+12)+offsets[i][1]),(uint16_t)offsets[i][2]};
                    unsigned sector;
                    if(DoomXbandLevelSector(fx,start.x,start.y,&sector) && sector==fx->ram[p+22] && DoomXbandLevelPlacePlayer(fx,&start,&selected)){placed=1;enemy=p;break;}
                }
            }
            CHECK(DoomXbandEngineSwitch(fx,&pair,0));
            if(scenario>=2) {
                for(unsigned ammo=52;ammo<=58;ammo+=2)Put(pair.players[1].player_weapon,ammo,0);
                if(scenario==3)pair.players[1].hud[9]|=8;
            }
        }
        CHECK(placed);
        if(scenario==1) {
            /* A leader crossing a clear firing line must suppress the shot.
             * Keep this decision query read-only and restore the test scene
             * before the native combat simulation below. */
            uint8_t saved[65536];memcpy(saved,fx->ram,sizeof(saved));
            DoomXbandEngineState original=pair;
            int bx=(int16_t)Word(fx->ram,other.object+8),by=(int16_t)Word(fx->ram,other.object+12);
            DoomXbandStart between={(int16_t)((bx+(int16_t)Word(fx->ram,enemy+8))/2),(int16_t)((by+(int16_t)Word(fx->ram,enemy+12))/2),0};
            DoomXbandPlayerContext leader;CHECK(DoomXbandPlayerCapture(fx,&leader));
            CHECK(DoomXbandLevelPlacePlayer(fx,&between,&leader));
            DoomXbandNativeBot safety;DoomXbandNativeBotReset(&safety,42);DoomXbandCommand command;
            CHECK(DoomXbandNativeBotThink(&safety,fx,&pair,&level,NULL,1,&command));
            CHECK(safety.visible && safety.enemy_target==enemy && !(command.native.joy&0x4000));
            memcpy(fx->ram,saved,sizeof(saved));pair=original;
        }
        printf("Cooperative companion start scenario=%u human=%d,%d bot=%d,%d keys=%u,%u\n",scenario,
            (int16_t)Word(fx->ram,fresh.object+8),(int16_t)Word(fx->ram,fresh.object+12),
            (int16_t)Word(fx->ram,other.object+8),(int16_t)Word(fx->ram,other.object+12),pair.players[0].hud[8],pair.players[1].hud[8]);
        DoomXbandSimulation *sim=DoomXbandSimulationCreate(fx,&pair,&fresh);CHECK(sim);
        DoomXbandNativeBot bot;DoomXbandNativeBotReset(&bot,42);
        unsigned closest=~0u,fire=0,killed=0;uint8_t before[65536];
        for(unsigned tick=0;tick<(scenario?900:1800);tick++) {
            const DoomXbandEngineState *live=DoomXbandSimulationState(sim);const SuperFx *core=DoomXbandSimulationCore(sim);
            DoomXbandCommand commands[2]={{0}};
            if(!tick)memcpy(before,core->ram,sizeof(before));
            CHECK(DoomXbandNativeBotThink(&bot,core,live,&level,DoomXbandSimulationPickups(sim),1,&commands[1]));
            if(!tick)CHECK(!memcmp(before,core->ram,sizeof(before)));
            CHECK(bot.enemy_target!=live->players[0].object);
            if(!scenario)CHECK(!(commands[1].native.joy&0x4000));
            if(scenario>=2 && bot.visible)CHECK(commands[1].weapon==1);
            fire+=!!(commands[1].native.joy&0x4000);
            CHECK(DoomXbandSimulationCommands(sim,commands,3));
            live=DoomXbandSimulationState(sim);core=DoomXbandSimulationCore(sim);
            CHECK(!live->players[0].frags && !live->players[1].frags);
            unsigned distance=(unsigned)(abs((int16_t)Word(core->ram,live->players[0].object+8)-(int16_t)Word(core->ram,live->players[1].object+8))+abs((int16_t)Word(core->ram,live->players[0].object+12)-(int16_t)Word(core->ram,live->players[1].object+12)));
            if(distance<closest)closest=distance;
            if(!scenario && tick%100==0)printf("Companion route tick=%u bot=%d,%d angle=%04x waypoint=%d,%d line=%u to=%u sector=%u yaw=%d joy=%04x stuck=%u avoid=%u\n",tick,
                (int16_t)Word(core->ram,live->players[1].object+8),(int16_t)Word(core->ram,live->players[1].object+12),Word(core->ram,live->players[1].object+20),
                bot.waypoint.x,bot.waypoint.y,bot.waypoint.line,bot.waypoint.to,core->ram[live->players[1].object+22],commands[1].yaw,commands[1].native.joy,bot.stuck,bot.avoid);
            if(enemy && (int16_t)Word(core->ram,enemy+32)<=0){killed=1;break;}
            if(!scenario && closest<=112 && tick>60)break;
        }
        printf("Cooperative companion scenario=%u closest=%u following=%u shots=%u enemy_killed=%u routed=%u\n",scenario,closest,bot.following_ticks,fire,killed,bot.routed_ticks);
        if(!scenario)CHECK(closest<=112 && bot.following_ticks && !fire);
        else CHECK(killed && fire);
        DoomXbandSimulationDestroy(sim);
    }
}
static void CooperativeSetupTests(SuperFx *fx,const char *path) {
    unsigned next=99;
    CHECK(DoomXbandLevelCoopNext(4,11,&next)==1 && next==6); /* Missing E1M6. */
    CHECK(DoomXbandLevelCoopNext(9,11,&next)==1 && next==11); /* Missing E2M2. */
    CHECK(DoomXbandLevelCoopNext(12,11,&next)==1 && next==14);
    CHECK(DoomXbandLevelCoopNext(14,11,&next)==1 && next==16);
    CHECK(DoomXbandLevelCoopNext(21,11,&next)==1 && next==23);
    const unsigned secret_from[]={2,11,23},secret_to[]={8,17,26},secret_return[]={3,12,24};
    for(unsigned i=0;i<3;i++) {
        CHECK(DoomXbandLevelCoopNext(secret_from[i],51,&next)==1 && next==secret_to[i]);
        CHECK(DoomXbandLevelCoopNext(next,11,&next)==1 && next==secret_return[i]);
    }
    CHECK(DoomXbandLevelCoopNext(7,11,&next)==1 && next==9);
    CHECK(DoomXbandLevelCoopNext(16,11,&next)==1 && next==18);
    CHECK(DoomXbandLevelCoopNext(17,52,&next)==1 && next==12);
    CHECK(DoomXbandLevelCoopNext(26,52,&next)==1 && next==24);
    CHECK(DoomXbandLevelCoopNext(0,0x8034,&next)==1 && next==1);
    CHECK(DoomXbandLevelCoopNext(11,0xff33,&next)==1 && next==17);
    CHECK(!DoomXbandLevelCoopNext(0,0x10034,&next));
    next=99;CHECK(DoomXbandLevelCoopNext(25,11,&next)==2 && next==99);
    CHECK(!DoomXbandLevelCoopNext(5,11,&next) && !DoomXbandLevelCoopNext(0,51,&next));
    CHECK(!DoomXbandLevelCoopNext(0,0xffff,&next) && !DoomXbandLevelCoopNext(27,11,&next));
    /* Exhaustive loader-policy coverage: preserve all difficulty/type/solid
     * bits and every deathmatch record. Only co-op non-marker MP changes. */
    for(unsigned flags=0;flags<65536;flags++) {
        CHECK(DoomXbandLevelObjectFlags(DOOM_XBAND_DEATHMATCH,(uint16_t)flags)==((flags>>8)>=15 ? flags&~0x10u : flags));
        unsigned expected=(flags>>8)>=6 ? flags&~0x10u : flags;
        CHECK(DoomXbandLevelObjectFlags(DOOM_XBAND_COOPERATIVE,(uint16_t)flags)==expected);
        CHECK(DoomXbandLevelObjectFlags(2,(uint16_t)flags)==flags);
    }
    FILE *file=fopen(path,"rb");CHECK(file && fread(fx->ram,1,65536,file)==65536);fclose(file);superfx_reset(fx);
    DoomXbandPlayerContext fresh,other;DoomXbandLevel level;
    CHECK(DoomXbandPlayerCapture(fx,&fresh) && DoomXbandLevelRead(fx,&level));
    unsigned mp_expected=0,mp_allocated=0;
    CHECK(DoomXbandLevelMultiplayerAudit(fx,1,DOOM_XBAND_COOPERATIVE,&mp_expected,&mp_allocated));
    CHECK(mp_expected && !mp_allocated); /* Original SP fixture skipped these records. */
    CHECK(!DoomXbandLevelMultiplayerAudit(fx,3,DOOM_XBAND_COOPERATIVE,&mp_expected,&mp_allocated));
    uint8_t *fixture_rom=malloc(fx->rom_size),*fixture_ram=malloc(65536);CHECK(fixture_rom && fixture_ram);
    memcpy(fixture_rom,fx->rom,fx->rom_size);memcpy(fixture_ram,fx->ram,65536);
    CHECK(fixture_rom[0x1bec0a]==0xef && fixture_rom[0x1bec0b]==6);
    fixture_rom[0x1bec0a]|=0x10; /* Existing native enemy is now MP-only. */
    SuperFx *fixture=superfx_create(fixture_rom,fx->rom_size,fixture_ram,65536);CHECK(fixture);
    unsigned enemy_expected=0,enemy_allocated=0;
    CHECK(DoomXbandLevelMultiplayerAudit(fixture,1,DOOM_XBAND_COOPERATIVE,&enemy_expected,&enemy_allocated));
    CHECK(enemy_expected==mp_expected+1 && enemy_allocated==1);
    superfx_destroy(fixture);free(fixture_rom);free(fixture_ram);
    uint8_t before[65536];memcpy(before,fx->ram,sizeof(before));unsigned monsters=0;
    for(unsigned p=0x5a8e;p<0x6966;p+=38)if(Word(before,p)!=65535 && before[p+5]>=6 && before[p+5]<=14)monsters++;
    CHECK(monsters && (level.player_mask&3)==3);
    CHECK(DoomXbandLevelAddCoopPlayer(fx,&level,&other));
    CHECK(Word(fx->ram,other.object+8)==(uint16_t)level.players[1].x && Word(fx->ram,other.object+12)==(uint16_t)level.players[1].y);
    CHECK(!memcmp(before+fresh.object+4,fx->ram+fresh.object+4,34));
    CHECK(!memcmp(before+0x70b6,fx->ram+0x70b6,200) && Word(before,0x174)==Word(fx->ram,0x174));
    CHECK(Word(before,0xb2)==Word(fx->ram,0xb2) && other.hud[8]==fresh.hud[8]);
    for(unsigned p=0x5a8e;p<0x6966;p+=38)if(Word(before,p)!=65535 && before[p+5]>=6 && before[p+5]<=14)
        CHECK(!memcmp(before+p+4,fx->ram+p+4,34));
    DoomXbandEngineState pair;CHECK(DoomXbandEngineInit(&pair,&fresh,&other,0));pair.mode=DOOM_XBAND_COOPERATIVE;
    uint8_t wire[DOOM_XBAND_ENGINE_WIRE_SIZE];DoomXbandEngineState loaded;
    CHECK(DoomXbandEngineSave(&pair,wire,sizeof(wire)) && DoomXbandEngineLoad(&loaded,wire,sizeof(wire)) && loaded.mode==DOOM_XBAND_COOPERATIVE);
    DoomXbandSimulation *sim=DoomXbandSimulationCreate(fx,&pair,&fresh);CHECK(sim);
    SuperFx *core=(SuperFx *)DoomXbandSimulationCore(sim);
    CoopAcquireTrace trace={{fresh.object,other.object},0,0};
    CHECK(superfx_set_pc_hook(core,0x93c7,ObserveCoopAcquire,&trace));
    unsigned damage[2]={0,0};DoomXbandTickInput idle[2]={{0}};
    for(unsigned tick=0;tick<200;tick++) {
        CHECK(DoomXbandSimulationStep(sim,idle,3));
        const DoomXbandEngineState *live=DoomXbandSimulationState(sim);
        for(unsigned actor=0;actor<2;actor++) {
            damage[actor]|=Word(core->ram,live->players[actor].object+32)<100;
            CHECK(!live->players[actor].frags);
        }
    }
    printf("Native cooperative AI: acquire_calls=%u target_mask=%u damaged=%u,%u\n",trace.calls,trace.mask,damage[0],damage[1]);
    CHECK(trace.mask==3);
    uint8_t *snapshot=malloc(DOOM_XBAND_SIMULATION_WIRE_SIZE),*again=malloc(DOOM_XBAND_SIMULATION_WIRE_SIZE);CHECK(snapshot && again);
    CHECK(DoomXbandSimulationSave(sim,snapshot,DOOM_XBAND_SIMULATION_WIRE_SIZE));
    DoomXbandSimulation *restored=DoomXbandSimulationRestore(fx,snapshot,DOOM_XBAND_SIMULATION_WIRE_SIZE);CHECK(restored);
    CHECK(DoomXbandSimulationState(restored)->mode==DOOM_XBAND_COOPERATIVE);
    CHECK(DoomXbandSimulationStep(sim,idle,3) && DoomXbandSimulationStep(restored,idle,3));
    CHECK(DoomXbandSimulationSave(sim,snapshot,DOOM_XBAND_SIMULATION_WIRE_SIZE) && DoomXbandSimulationSave(restored,again,DOOM_XBAND_SIMULATION_WIRE_SIZE));
    CHECK(!memcmp(snapshot,again,DOOM_XBAND_SIMULATION_WIRE_SIZE));
    snapshot[272+7]^=4; /* A checksummed seed cannot silently change mode. */
    uint32_t crc=crc32_compute(snapshot+272,236);for(unsigned i=0;i<4;i++)snapshot[508+i]=(uint8_t)(crc>>(8*i));
    crc=crc32_compute(snapshot,DOOM_XBAND_SIMULATION_CRC);for(unsigned i=0;i<4;i++)snapshot[DOOM_XBAND_SIMULATION_CRC+i]=(uint8_t)(crc>>(8*i));
    CHECK(!DoomXbandSimulationRestore(fx,snapshot,DOOM_XBAND_SIMULATION_WIRE_SIZE));
    DoomXbandSimulationDestroy(restored);free(snapshot);free(again);
    /* Simulate a native key pickup in the currently selected HUD, first
     * by P1, then by P2. The next authoritative update shares the union. */
    for(unsigned actor=0;actor<2;actor++) {
        DoomXbandEngineState *live=(DoomXbandEngineState *)DoomXbandSimulationState(sim);
        CHECK(DoomXbandEngineSwitch(core,live,actor));
        core->ram[0x1d8]|=(uint8_t)(1u<<actor);
        CHECK(DoomXbandSimulationStep(sim,idle,3));
        CHECK(live->players[0].hud[8]==((1u<<(actor+1))-1) && live->players[1].hud[8]==live->players[0].hud[8]);
        CHECK(core->ram[0x1d8]==live->players[0].hud[8]);
    }
    CHECK(!fresh.hud[8]);
    DoomXbandSimulationDestroy(sim);
    pair.players[0].hud[8]=1;pair.players[1].hud[8]=2;
    CHECK(DoomXbandPlayerApply(fx,&pair.players[pair.active]));
    for(unsigned actor=0;actor<2;actor++) {
        CHECK(DoomXbandEngineBeginDamage(fx,&pair,pair.players[actor].object));
        Put(fx->ram,0,1);Put(fx->ram,0x48,0);Damage(fx,1000,pair.players[actor].object);
        CHECK(DoomXbandEngineEndDamage(fx,&pair) && DoomXbandEngineScoreDeaths(fx,&pair));
        CHECK(pair.scored_dead&(1u<<actor));CHECK(!pair.players[0].frags && !pair.players[1].frags);
        CHECK(DoomXbandLevelRespawn(fx,&pair,actor,&level.players[actor],&fresh));
        CHECK(pair.mode==DOOM_XBAND_COOPERATIVE && pair.players[actor].hud[8]==3 && !fresh.hud[8]);
    }
    printf("Cooperative foundation: %u native monsters and AI list retained, authored P2 start, P1/inventory unchanged, mode roundtrip and no frag grants on either death/respawn\n",monsters);
}
static void DeathmatchPlacementTests(SuperFx *fx,const char *path) {
    FILE *f=fopen(path,"rb");CHECK(f && fread(fx->ram,1,65536,f)==65536);fclose(f);superfx_reset(fx);
    DoomXbandPlayerContext fresh,after,second;DoomXbandLevel level;unsigned removed;
    CHECK(DoomXbandPlayerCapture(fx,&fresh) && DoomXbandLevelRead(fx,&level));
    CHECK(DoomXbandLevelDeathmatch(fx,&removed) && DoomXbandLevelDeathmatchKeys(fx,&fresh));
    uint8_t before[65536];memcpy(before,fx->ram,sizeof(before));
    DoomXbandPlayerContext bad=fresh;bad.hud[2]=99;
    CHECK(!DoomXbandLevelPlacePlayer(fx,&level.deathmatch[0],&bad) && !memcmp(before,fx->ram,sizeof(before)));
    fx->ramcl=1;CHECK(!DoomXbandLevelPlacePlayer(fx,&level.deathmatch[0],&fresh));fx->ramcl=0;
    CHECK(!memcmp(before,fx->ram,sizeof(before)));
    unsigned first=0;while(first<level.deathmatch_count && !DoomXbandLevelPlacePlayer(fx,&level.deathmatch[first],&fresh))first++;
    CHECK(first<level.deathmatch_count);
    CHECK(Word(fx->ram,fresh.object+8)==(uint16_t)level.deathmatch[first].x &&
          Word(fx->ram,fresh.object+12)==(uint16_t)level.deathmatch[first].y &&
          Word(fx->ram,fresh.object+20)==level.deathmatch[first].angle);
    CHECK(DoomXbandPlayerCapture(fx,&after) && !memcmp(&after,&fresh,sizeof(fresh)));
    memcpy(before,fx->ram,sizeof(before));
    CHECK(!DoomXbandLevelAddPlayer(fx,&level.deathmatch[first],&second) && !memcmp(before,fx->ram,sizeof(before)));
    unsigned next=0;while(next<level.deathmatch_count && !DoomXbandLevelAddPlayer(fx,&level.deathmatch[next],&second))next++;
    CHECK(next<level.deathmatch_count && next!=first && second.object!=fresh.object);
    CHECK(Word(fx->ram,second.object+8)==(uint16_t)level.deathmatch[next].x &&
          Word(fx->ram,second.object+12)==(uint16_t)level.deathmatch[next].y &&
          Word(fx->ram,second.object+20)==level.deathmatch[next].angle);
    DoomXbandEngineState pair;CHECK(DoomXbandEngineInit(&pair,&fresh,&second,0));
    DoomXbandSimulation *sim=DoomXbandSimulationCreate(fx,&pair,&fresh);CHECK(sim);
    DoomXbandTickInput idle[2]={{0}};
    for(unsigned tick=0;tick<3;tick++)CHECK(DoomXbandSimulationStep(sim,idle,3));
    const DoomXbandEngineState *live=DoomXbandSimulationState(sim);const SuperFx *core=DoomXbandSimulationCore(sim);
    CHECK(Word(core->ram,live->players[0].object+32)==100 && Word(core->ram,live->players[1].object+32)==100);
    for(unsigned view=0;view<2;view++) {
        const SuperFx *picture=DoomXbandSimulationView(sim,view,0);CHECK(picture);
        unsigned object=live->players[view].object;
        CHECK(Word(picture->ram,0x22)==Word(picture->ram,object+8) && Word(picture->ram,0x24)==Word(picture->ram,object+12));
    }
    DoomXbandSimulationDestroy(sim);
    puts("Deathmatch initial placement: both native actors use distinct actual DM starts; first actor slot/inventory/HUD preserved; rejected placement is atomic");
}
static void DeathmatchKeysTests(SuperFx *fx,const char *path) {
    FILE *f=fopen(path,"rb");CHECK(f && fread(fx->ram,1,65536,f)==65536);fclose(f);superfx_reset(fx);
    DoomXbandPlayerContext fresh;CHECK(DoomXbandPlayerCapture(fx,&fresh));
    uint8_t before[65536];memcpy(before,fx->ram,sizeof(before));
    DoomXbandPlayerContext bad=fresh;bad.hud[2]=99;
    CHECK(!DoomXbandLevelDeathmatchKeys(fx,&bad) && bad.hud[2]==99 && !memcmp(before,fx->ram,sizeof(before)));
    fx->ramcl=1;CHECK(!DoomXbandLevelDeathmatchKeys(fx,&fresh));fx->ramcl=0;
    CHECK(!memcmp(before,fx->ram,sizeof(before)));
    CHECK(DoomXbandLevelDeathmatchKeys(fx,&fresh) && fresh.hud[8]==0xff);
    for(unsigned i=0;i<sizeof(before);i++)if(i!=0x1d8)CHECK(before[i]==fx->ram[i]);
    CHECK(fresh.hud[9]==before[0x1d9] && Word(fresh.player_weapon,52)==Word(before,0x5e));
    unsigned removed;CHECK(DoomXbandLevelDeathmatch(fx,&removed));
    DoomXbandLevel level;CHECK(DoomXbandLevelRead(fx,&level));DoomXbandPlayerContext second;
    unsigned spawn=0;while(spawn<level.deathmatch_count && !DoomXbandLevelAddPlayer(fx,&level.deathmatch[spawn],&second))spawn++;
    CHECK(spawn<level.deathmatch_count && second.hud[8]==0xff);
    DoomXbandEngineState pair;CHECK(DoomXbandEngineInit(&pair,&fresh,&second,0));
    for(unsigned actor=0;actor<2;actor++) {
        CHECK(DoomXbandEngineSwitch(fx,&pair,actor) && fx->ram[0x1d8]==0xff);
        CHECK(DoomXbandEngineBeginDamage(fx,&pair,pair.players[actor].object));
        Put(fx->ram,0,1);Put(fx->ram,0x48,0);Damage(fx,1000,pair.players[actor].object);
        CHECK(DoomXbandEngineEndDamage(fx,&pair) && DoomXbandEngineScoreDeaths(fx,&pair));
        unsigned at=0;while(at<level.deathmatch_count && !DoomXbandLevelRespawn(fx,&pair,actor,&level.deathmatch[at],&fresh))at++;
        CHECK(at<level.deathmatch_count && pair.players[actor].hud[8]==0xff);
        CHECK(DoomXbandEngineSwitch(fx,&pair,actor) && fx->ram[0x1d8]==0xff && Word(fx->ram,0x1d2)==100);
        CHECK(Word(pair.players[actor].player_weapon,52)==50 && pair.players[actor].hud[9]==fresh.hud[9]);
    }
    puts("Original XBAND keys: setup changes only the key byte; both players and both native death/respawn paths retain all keys without extra weapons/ammo");
}
static void AllLevelTests(SuperFx *fx) {
    unsigned maps=0,queries=0,starts=0;
    for(unsigned map=0;map<27;map++) {
        unsigned count=Word(fx->rom,0x1f35d2+map*2);if(!count)continue;
        unsigned a=0x1f32a8+map*4,b=0x1f3566+map*4;
        Put(fx->ram,0x7c,Word(fx->rom,a));fx->ram[0x7e]=fx->rom[a+2];
        Put(fx->ram,0x80,Word(fx->rom,0x1f3314+map*2));
        Put(fx->ram,0x82,Word(fx->rom,0x1f334a+map*2));
        Put(fx->ram,0x96,Word(fx->rom,b));fx->ram[0x98]=fx->rom[b+2];
        Put(fx->ram,0x9a,count);Put(fx->ram,0x9c,Word(fx->rom,0x1f3608+map*2));
        const unsigned ram_header[]={0x84,0x86,0x8e,0x90,0x94};
        const unsigned rom_header[]={0x1f3380,0x1f33ec,0x1f33b6,0x1f3422,0x1f3530};
        for(unsigned h=0;h<5;h++)Put(fx->ram,ram_header[h],Word(fx->rom,rom_header[h]+map*2));
        DoomXbandNavigation navigation;
        if(!DoomXbandNavigationBuild(fx,&navigation))fprintf(stderr,"Navigation parse failed on native map %u\n",map);
        CHECK(DoomXbandNavigationBuild(fx,&navigation));
        DoomXbandLevel level;CHECK(DoomXbandLevelRead(fx,&level));
        CHECK((level.player_mask&3)==3);maps++;starts+=level.deathmatch_count;
        for(unsigned n=0;n<64+level.deathmatch_count;n++) {
            int16_t x=(int16_t)(n*977u-31000u),y=(int16_t)(n*1747u-32000u);
            if(n<level.deathmatch_count){x=level.deathmatch[n].x;y=level.deathmatch[n].y;}
            unsigned sector;CHECK(DoomXbandLevelSector(fx,x,y,&sector));
            superfx_reset(fx);superfx_set_reg(fx,7,(uint16_t)x);superfx_set_reg(fx,8,(uint16_t)y);
            superfx_set_reg(fx,11,0xf800);
            superfx_cpu_write_io(fx,0x301e,0xc9);superfx_cpu_write_io(fx,0x301f,0x8c);
            superfx_sync(fx,1000000);CHECK(!superfx_is_running(fx));
            CHECK(sector==superfx_reg(fx,6));queries++;
        }
    }
    CHECK(maps==22);
    DoomXbandLevel previous;memset(&previous,0x71,sizeof(previous));DoomXbandLevel rejected=previous;
    unsigned pointer=Word(fx->ram,0x9c);Put(fx->ram,0x9c,0xffff);
    CHECK(!DoomXbandLevelRead(fx,&rejected) && !memcmp(&previous,&rejected,sizeof(previous)));
    Put(fx->ram,0x9c,pointer);
    printf("Retail campaign: %u maps, %u original deathmatch starts, %u BSP queries agree with native engine; truncated list rejected atomically\n",maps,starts,queries);
}
static void DeathmatchLevelTests(SuperFx *fx,const char *path) {
    FILE *f=fopen(path,"rb");CHECK(f && fread(fx->ram,1,65536,f)==65536);fclose(f);superfx_reset(fx);
    uint8_t before[65536];unsigned removed=999;
    unsigned processing=Word(fx->ram,0x70b6);Put(fx->ram,0x70b6,0x5a8d);
    memcpy(before,fx->ram,sizeof(before));
    CHECK(!DoomXbandLevelDeathmatch(fx,&removed));
    CHECK(removed==999 && !memcmp(before,fx->ram,sizeof(before)));
    Put(fx->ram,0x70b6,processing);memcpy(before,fx->ram,sizeof(before));
    CHECK(DoomXbandLevelDeathmatch(fx,&removed));CHECK(removed==6);
    CHECK(Word(fx->ram,0x172)==1 && Word(fx->ram,0x174)==0);
    CHECK(Word(fx->ram,0x5a8e)!=65535);
    for(unsigned i=1;i<7;i++)CHECK(Word(fx->ram,0x5a8e + i*38)==65535);
    for(unsigned i=0;i<100;i++)CHECK(Word(fx->ram,0x70b6+i*2)==65535);
    CHECK(Word(fx->ram,0x717e)==Word(before,0x717e)); /* Reserved word is not a sentinel. */
    for(unsigned a=0;a<65536;a++) {
        int allowed=(a>=0x172 && a<0x176) || a==0xb2 || a==0xb3 || a==0x4c || a==0x4d ||
            (a>=0x3080 && a<0x3080+14*85 && (a-0x3080)%14>=12) ||
            (a>=0x5a8e && a<0x6966 && (a-0x5a8e)%38<6) ||
            (a>=0x6966 && a<0x6f06 && (a-0x6966)%8<4) || (a>=0x70b6 && a<0x7180);
        if(!allowed)CHECK(fx->ram[a]==before[a]);
    }
    DoomXbandLevel level;CHECK(DoomXbandLevelRead(fx,&level));DoomXbandPlayerContext player;
    unsigned spawn=0;
    while(spawn<level.deathmatch_count && !DoomXbandLevelAddPlayer(fx,&level.deathmatch[spawn],&player))spawn++;
    CHECK(spawn<level.deathmatch_count && player.object==0x5ab4 && Word(fx->ram,0x172)==2);
    puts("Deathmatch level: six native monsters unlinked, AI list/counts updated, other world bytes preserved, second player safely reuses a freed slot; malformed processing list rejected atomically");
}
typedef struct SetupHarness { unsigned calls; } SetupHarness;
static void SetupAtPlayer(SuperFx *fx,uint32_t pc,void *context) {
    (void)pc;SetupHarness *h=context;CHECK(superfx_is_running(fx));
    DoomXbandLevel level;DoomXbandPlayerContext player;unsigned removed;
    CHECK(DoomXbandLevelRead(fx,&level) && DoomXbandLevelDeathmatch(fx,&removed));
    unsigned spawn=0;
    while(spawn<level.deathmatch_count && !DoomXbandLevelAddPlayer(fx,&level.deathmatch[spawn],&player))spawn++;
    CHECK(spawn<level.deathmatch_count && player.object==0x5ab4);h->calls++;
    superfx_hook_redirect(fx,0xf800);
}
static void SetupBoundaryTest(SuperFx *fx,const char *path) {
    FILE *f=fopen(path,"rb");CHECK(f && fread(fx->ram,1,65536,f)==65536);fclose(f);superfx_reset(fx);
    SetupHarness h={0};CHECK(superfx_set_pc_hook(fx,0x8184,SetupAtPlayer,&h));
    Run(fx,0x8184);CHECK(h.calls==1 && Word(fx->ram,0x172)==2);
    CHECK(superfx_set_pc_hook(fx,0x8184,NULL,NULL));
    puts("Native setup boundary: monster removal and second-player allocation succeeded inside running GSU _RLPlayer entry hook");
}
static void TargetSceneTests(SuperFx *fx,const char *path) {
    FILE *f=fopen(path,"rb");CHECK(f && fread(fx->ram,1,65536,f)==65536);fclose(f);superfx_reset(fx);
    unsigned removed;CHECK(DoomXbandLevelDeathmatch(fx,&removed));
    DoomXbandLevel level;CHECK(DoomXbandLevelRead(fx,&level));DoomXbandPlayerContext second;
    CHECK(DoomXbandLevelAddPlayer(fx,&level.deathmatch[1],&second));
    uint8_t before[65536];memcpy(before,fx->ram,sizeof(before));SuperFx original=*fx;
    DoomXbandTargets targets;CHECK(DoomXbandTargetsBuild(fx,0x5a8e,0xa0,&targets));
    CHECK(!memcmp(before,fx->ram,sizeof(before)) && !memcmp(&original,fx,sizeof(*fx)));
    unsigned props=0,players=0;
    for(unsigned i=0;i<targets.count;i++) {
        unsigned object=Word(targets.objects,i*26+4);
        props+=object>=0x6966;players+=object==second.object;
        if(object>=0x6966)printf("Native target prop %04x, distance %u\n",object,Word(targets.list,i*6+4));
        CHECK(Word(targets.list,i*6)==0x9a30+i*26);
        if(i)CHECK(Word(targets.list,(i-1)*6+4)<=Word(targets.list,i*6+4));
    }
    CHECK(props>0 && players==1 && Word(targets.list,targets.count*6)==0);
    DoomXbandTargets canonical=targets;
    for(unsigned frame=0;frame<21;frame+=3) {
        fx->ram[second.object+23]=(uint8_t)frame;
        CHECK(DoomXbandTargetsBuild(fx,0x5a8e,0xa0,&targets));
        CHECK(!memcmp(&canonical,&targets,sizeof(targets)));
    }
    CHECK(DoomXbandTargetsBuild(fx,0x5a8e,0xe0,&targets) && targets.count==1);
    CHECK(Word(targets.objects,4)==second.object);
    unsigned prop=0,sector_data=0;
    for(unsigned i=0;i<canonical.count;i++)if(Word(canonical.objects,i*26+4)>=0x6966) {
        prop=Word(canonical.objects,i*26+4);sector_data=Word(canonical.objects,i*26+16);break;
    }
    CHECK(prop && sector_data>=0x3080 && sector_data<0x3080+205*14);
    unsigned allocated=Word(fx->ram,0x172);
    superfx_reset(fx);superfx_set_reg(fx,1,(uint16_t)sector_data);superfx_set_reg(fx,13,(uint16_t)prop);
    superfx_set_reg(fx,4,24);superfx_set_reg(fx,11,0xf800);
    superfx_cpu_write_io(fx,0x301e,0xef);superfx_cpu_write_io(fx,0x301f,0x91);superfx_sync(fx,1000000);
    CHECK(!superfx_is_running(fx));
    CHECK(!(fx->ram[prop+4]&0x80) && Word(fx->ram,0x172)==allocated+1);
    printf("Canonical scene: %u barrel targets plus opponent, sorted native records; marine poses do not change aim; projectile target flags exclude fixed props\n",props);
    puts("Native barrel damage: scene-provided prop/sector pair removed the fixed barrel and birthed its native explosion object");
}
static void DrawContinuation(SuperFx *fx,uint32_t pc,void *context) {
    (void)pc;(*(unsigned *)context)++;CHECK(superfx_reg(fx,1)==0);
    superfx_hook_redirect(fx,0xf800);
}
static void DrawPointerTest(SuperFx *fx) {
    superfx_reset(fx);Put(fx->ram,0x1ae,0);
    CHECK(DoomXbandLevelEnablePlayerDrawing(fx));unsigned called=0;
    CHECK(superfx_set_pc_hook(fx,0xd3de,DrawContinuation,&called));
    Run(fx,0xd3da);CHECK(called==1);
    CHECK(superfx_set_pc_hook(fx,0xd3de,NULL,NULL));
    puts("Native marine draw pointer: dispatch reaches the unflipped continuation without a gameplay hook, including in a private core");
}
static void StripTransferTest(SuperFx *fx) {
    SuperFx view=*fx;
    view.ram=malloc(65536);CHECK(view.ram);
    memset(view.ram,0xa5,65536);memset(fx->ram,0x5a,65536);
    fx->ramcl=4;fx->ramar=0x307f;fx->ramdr=0x33;
    DoomXbandPublishView(fx,&view);
    CHECK(fx->ramdr==0x33);
    unsigned retained=0;
    for(unsigned a=0;a<65536;a++) {
        int pixel=a>=0x400 && a<0x3080 && (a-0x400)%0x500<0x480;
        CHECK(fx->ram[a]==(pixel?0x5a:0xa5));
        CHECK(view.ram[a]==0xa5);
        retained+=pixel;
    }
    CHECK(retained==72*144);
    fx->ramar=0xd80; /* Scratch at the end of the second column. */
    DoomXbandPublishView(fx,&view);CHECK(fx->ramdr==0xa5);
    fx->ramcl=0;free(view.ram);
    puts("Local display keeps the pending third while simulation scratch and the RAM latch update");
}
static void BusTests(SuperFx *fx) {
    DoomXbandEngineState s=Seed(fx);DoomXbandBus b={0},other={0};
    CHECK(DoomXbandBusAttach(&b,fx,&s));
    CHECK(!DoomXbandBusAttach(&other,fx,&s));
    uint8_t original[8];memcpy(original,fx->ram+0x1f0,8);
    for(unsigned i=0;i<8;i++)superfx_cpu_write_ram(fx,0x101f0+i,(uint8_t)(0x10+i));
    CHECK(!memcmp(original,fx->ram+0x1f0,8) && b.writes==8);
    DoomXbandTickInput input;CHECK(DoomXbandBusSample(&b,&input));
    CHECK(input.joy==0x1110 && input.mouse_x==0x1312 && input.mouse_y==0x1514 && input.weapon_built==0x1716);
    CHECK(DoomXbandEngineSwitch(fx,&s,1));
    CHECK(superfx_cpu_read_ram(fx,0x18c,0)==(uint8_t)s.players[0].object);
    CHECK(superfx_cpu_read_ram(fx,0x1d4,0)==s.players[0].hud[4]);
    CHECK(superfx_cpu_read_ram(fx,0x5e,0)==s.players[0].player_weapon[52]);
    CHECK(fx->ram[0x1d4]==s.players[1].hud[4]);
    fx->sfr|=0x20;fx->scmr|=0x08;
    CHECK(superfx_cpu_read_ram(fx,0x1d4,0xab)==0xab); /* Native bus lock wins. */
    superfx_reset(fx);CHECK(fx->cpu_ram_context==&b);
    for(unsigned i=0;i<8;i++)CHECK(superfx_cpu_read_ram(fx,0x1f0+i,0)==0x10+i);
    superfx_cpu_write_ram(fx,0x200,0x73);CHECK(fx->ram[0x200]==0x73);
    DoomXbandBusDetach(&b);CHECK(!fx->cpu_ram_read && !fx->cpu_ram_write && !fx->cpu_ram_context);
    for(unsigned i=0;i<8;i++)CHECK(fx->ram[0x1f0+i]==0x10+i);
    superfx_cpu_write_ram(fx,0x1f0,0x55);CHECK(fx->ram[0x1f0]==0x55);
    CHECK(!DoomXbandBusSample(&b,&input));
    puts("CPU bridge: queued input, view-owned HUD, bus locks, masked addresses, reset and detach passed");
}
static void ConcurrentCpuInput(SuperFx *fx,uint32_t pc,void *context) {
    (void)pc;unsigned *count=context;(*count)++;
    for(unsigned i=0;i<8;i++)superfx_cpu_write_ram(fx,0x1f0+i,(uint8_t)(*count+i));
}
static void SimulationViewTests(DoomXbandSimulation *sim) {
    uint8_t *wire=malloc(DOOM_XBAND_SIMULATION_WIRE_SIZE),*after=malloc(DOOM_XBAND_SIMULATION_WIRE_SIZE);
    uint8_t *ram[2]={malloc(65536),malloc(65536)};CHECK(wire && after && ram[0] && ram[1]);
    CHECK(DoomXbandSimulationSave(sim,wire,DOOM_XBAND_SIMULATION_WIRE_SIZE));
    CHECK(!DoomXbandSimulationView(sim,2,0));
    const DoomXbandEngineState *state=DoomXbandSimulationState(sim);
    const unsigned entry[]={0xb9fe,0xe4f4,0xc811,0xe4eb,0xc80a,0xe4e2};
    const unsigned stop[]={0xc835,0xe528,0xc835,0xe549,0xc835,0xe570};
    for(unsigned view=0;view<2;view++)for(unsigned animated=0;animated<2;animated++) {
        const SuperFx *source=DoomXbandSimulationView(sim,view,(int)animated);CHECK(source);
        CHECK(source->pipeline_pc==0xb9fe && superfx_is_running(source));
        CHECK(Word(source->ram,0x18c)==state->players[view].object);
        CHECK(Word(source->ram,0x22)==Word(source->ram,state->players[view].object+8));
        CHECK(Word(source->ram,0x24)==Word(source->ram,state->players[view].object+12));
        CHECK(Word(source->ram,0x1d2)==Word(source->ram,state->players[view].object+32));
        CHECK(!source->pc_hook_count && !source->cpu_ram_read && !source->cpu_ram_write);
        if(!animated)for(unsigned actor=0;actor<2;actor++)CHECK(source->ram[state->players[actor].object+23]==15);
        const SuperFx original=*source;uint8_t before[65536];memcpy(before,source->ram,65536);
        SuperFx current=*source;
        for(unsigned task=0;task<6;task++) {
            if(task) {
                current.enhancement_mode=kSuperFxEnhancement_PresentationReplay;
                DoomXbandPrivateStart(&current,(uint16_t)entry[task]);
            }
            uint8_t *work=ram[task&1];memcpy(work,current.ram,65536);SuperFx result;
            CHECK(superfx_replay_snapshot(&current,work,&result));
            CHECK(!superfx_is_running(&result) && superfx_reg(&result,15)==stop[task]);
            current=result;
        }
        CHECK(!memcmp(source,&original,sizeof(original)) && !memcmp(source->ram,before,65536));
        CHECK(DoomXbandSimulationSave(sim,after,DOOM_XBAND_SIMULATION_WIRE_SIZE));
        CHECK(!memcmp(wire,after,DOOM_XBAND_SIMULATION_WIRE_SIZE));
    }
    free(wire);free(after);free(ram[0]);free(ram[1]);
    puts("Simulation presentation: both player cameras/HUDs and animation settings complete all six native build/draw phases; shared world snapshot remains byte-identical");
}
static void PlayerSoundTests(SuperFx *fx,const char *path) {
    for(unsigned actor=0;actor<2;actor++) {
        FILE *file=fopen(path,"rb");CHECK(file && fread(fx->ram,1,65536,file)==65536);fclose(file);superfx_reset(fx);
        DoomXbandPlayerContext first,second;DoomXbandLevel level;unsigned removed;
        CHECK(DoomXbandPlayerCapture(fx,&first) && DoomXbandLevelDeathmatch(fx,&removed));
        CHECK(DoomXbandLevelRead(fx,&level) && DoomXbandLevelAddPlayer(fx,&level.deathmatch[0],&second));
        DoomXbandEngineState pair;CHECK(DoomXbandEngineInit(&pair,&first,&second,0));
        DoomXbandSimulation *sim=DoomXbandSimulationCreate(fx,&pair,&first);CHECK(sim);
        uint8_t *wire=malloc(DOOM_XBAND_SIMULATION_WIRE_SIZE),*after=malloc(DOOM_XBAND_SIMULATION_WIRE_SIZE);CHECK(wire && after);
        unsigned found=0,sound=0;
        for(unsigned tick=0;tick<100 && !found;tick++) {
            DoomXbandTickInput input[2]={{0}};input[actor].joy=0x4000;
            CHECK(DoomXbandSimulationStep(sim,input,3));
            CHECK(DoomXbandSimulationSave(sim,wire,DOOM_XBAND_SIMULATION_WIRE_SIZE));
            for(unsigned n=0;n<Word(wire,512+0x1ec);n++)if(wire[24+n]==actor+1 && wire[512+0x321+n*2]==25) {
                sound=Word(wire,512+0x320+n*2);found=1;break;
            }
        }
        CHECK(found && (sound&255)==255);
        /* Preserve a real native pistol event and an unrelated world switch.
         * Move only the sound-source coordinates in this presentation fixture. */
        unsigned source=pair.players[actor].object,listener=pair.players[actor^1].object;
        const unsigned distances[]={0,253,254,511,512,1023,1024};
        const unsigned effects[][3]={{25,26,27},{49,75,101},{8,9,10},{5,6,7},{23,65535,65535},{3,65535,65535}};
        for(unsigned e=0;e<sizeof(effects)/sizeof(effects[0]);e++)for(unsigned n=0;n<sizeof(distances)/sizeof(distances[0]);n++) {
            CHECK(DoomXbandSimulationSave(sim,wire,DOOM_XBAND_SIMULATION_WIRE_SIZE));
            memset(wire+24,0,8);wire[24]=(uint8_t)(actor+1);
            unsigned event=(effects[e][0]<<8)|255;
            Put(wire,512+0x1ec,2);Put(wire,512+0x320,event);Put(wire,512+0x322,0x03ff);
            Put(wire,512+source+8,Word(wire,512+listener+8)+distances[n]);
            Put(wire,512+source+12,Word(wire,512+listener+12));
            uint32_t crc=crc32_compute(wire,DOOM_XBAND_SIMULATION_CRC);for(unsigned b=0;b<4;b++)wire[DOOM_XBAND_SIMULATION_CRC+b]=(uint8_t)(crc>>(8*b));
            DoomXbandSimulation *restored=DoomXbandSimulationRestore(fx,wire,DOOM_XBAND_SIMULATION_WIRE_SIZE);CHECK(restored);
            const SuperFx *view=DoomXbandSimulationView(restored,actor^1,1);CHECK(view);
            unsigned distance=distances[n];
            unsigned expected=effects[e][distance<254?0:distance<512?1:2];
            unsigned muted=distance>=1024 || expected==65535;
            CHECK(Word(view->ram,0x1ec)==(muted?1:2));
            if(!muted)CHECK(view->ram[0x321]==expected);
            CHECK(Word(view->ram,0x320+(muted?0:2))==0x03ff);
            view=DoomXbandSimulationView(restored,actor,0);CHECK(view);
            CHECK(Word(view->ram,0x1ec)==2 && Word(view->ram,0x320)==event);
            CHECK(DoomXbandSimulationSave(restored,after,DOOM_XBAND_SIMULATION_WIRE_SIZE));
            CHECK(!memcmp(wire,after,DOOM_XBAND_SIMULATION_WIRE_SIZE));
            DoomXbandSimulationDestroy(restored);
        }
        /* Invalid ownership must be rejected even with a repaired checksum. */
        wire[24]=3;uint32_t crc=crc32_compute(wire,DOOM_XBAND_SIMULATION_CRC);
        for(unsigned b=0;b<4;b++)wire[DOOM_XBAND_SIMULATION_CRC+b]=(uint8_t)(crc>>(8*b));
        CHECK(!DoomXbandSimulationRestore(fx,wire,DOOM_XBAND_SIMULATION_WIRE_SIZE));
        printf("Native player sounds actor=%u: native pistol provenance, near/medium/far samples, distant mute, own/world sounds preserved, snapshot roundtrip, read-only views\n",actor);
        free(wire);free(after);DoomXbandSimulationDestroy(sim);
    }
}
static void SimulationTests(SuperFx *fx,const char *path) {
    /* Retail _RLMisc itself stores -1 with SM($ed), i.e. RAM $01da.
     * HUD $01d0 is PlayerAmmo and must not be mistaken for the tint. */
    static const uint8_t rgb_reset[]={0xa0,0xff,0x3e,0xa0,0xed,0x60};
    CHECK(!memcmp(fx->rom+0x5565,rgb_reset,sizeof(rgb_reset)));
    SuperFxJob *jobs_before=malloc(4096*sizeof(*jobs_before)),*jobs_after=malloc(4096*sizeof(*jobs_after));
    CHECK(jobs_before && jobs_after);int job_count=superfx_job_log(jobs_before,4096);
    FILE *f=fopen(path,"rb");CHECK(f && fread(fx->ram,1,65536,f)==65536);fclose(f);superfx_reset(fx);
    DoomXbandPlayerContext first,second;DoomXbandLevel level;unsigned removed=0,spawn=0;
    CHECK(DoomXbandPlayerCapture(fx,&first));CHECK(DoomXbandLevelDeathmatch(fx,&removed));
    CHECK(DoomXbandLevelRead(fx,&level));
    while(spawn<level.deathmatch_count && !DoomXbandLevelAddPlayer(fx,&level.deathmatch[spawn],&second))spawn++;
    CHECK(spawn<level.deathmatch_count && DoomXbandLevelEnablePlayerDrawing(fx));
    DoomXbandEngineState state;CHECK(DoomXbandEngineInit(&state,&first,&second,0));
    Put(fx->ram,first.object+20,0x2786); /* Exposed first-room barrel. */
    uint8_t source_ram[65536];memcpy(source_ram,fx->ram,sizeof(source_ram));SuperFx source=*fx;
    CHECK(!DoomXbandSimulationCreate(fx,&state,NULL));
    DoomXbandPlayerContext bad_fresh=first;bad_fresh.hud[2]=99;
    CHECK(!DoomXbandSimulationCreate(fx,&state,&bad_fresh));
    DoomXbandSimulation *a=DoomXbandSimulationCreate(fx,&state,&first);CHECK(a);
    CHECK(!memcmp(source_ram,fx->ram,sizeof(source_ram)) && !memcmp(&source,fx,sizeof(source)));
    CHECK(DoomXbandEngineSwitch(fx,&state,1));state.local_view=1;
    Put(fx->ram,0x22,1234);Put(fx->ram,0x24,2345);Put(fx->ram,0x26,3456);Put(fx->ram,0x28,4567);
    Put(fx->ram,0x0e,0x1234);Put(fx->ram,0x10,0x5678);Put(fx->ram,0x1ee,15);
    DoomXbandSimulation *b=DoomXbandSimulationCreate(fx,&state,&first);CHECK(b);
    const SuperFx *fa=DoomXbandSimulationCore(a),*fb=DoomXbandSimulationCore(b);
    CHECK(!fa->cpu_ram_read && !fa->cpu_ram_write && !fa->presentation);
    CHECK(!fb->cpu_ram_read && !fb->cpu_ram_write && !fb->presentation);
    uint8_t before[65536];memcpy(before,fa->ram,sizeof(before));
    DoomXbandTickInput input[2]={{0}};
    CHECK(!DoomXbandSimulationStep(a,input,0) && !DoomXbandSimulationStep(a,input,16));
    CHECK(!DoomXbandSimulationStep(a,NULL,3) && !memcmp(before,fa->ram,sizeof(before)));
    unsigned frame=Word(fa->ram,0x16);
    for(unsigned n=0;n<100;n++) {
        input[0]=(DoomXbandTickInput){n<60?0x4000:0,0,0,0};
        input[1]=(DoomXbandTickInput){0,n<40?64:0,n>=60?1920:0,0};
        CHECK(DoomXbandSimulationStep(a,input,3));
        CHECK(DoomXbandSimulationStep(b,input,3));
        const DoomXbandEngineState *sa=DoomXbandSimulationState(a),*sb=DoomXbandSimulationState(b);
        CHECK(sa->ticks==n+1 && sb->ticks==n+1 && !sa->tick_open && !sa->damage_open);
        CHECK(!memcmp(sa->players,sb->players,sizeof(sa->players)));
        if(memcmp(fa->ram,fb->ram,65536))for(unsigned p=0;p<65536;p++)if(fa->ram[p]!=fb->ram[p]) {
            fprintf(stderr,"simulation divergence tick=%u address=%04x values=%02x,%02x\n",n+1,p,fa->ram[p],fb->ram[p]);break;
        }
        CHECK(!memcmp(fa->ram,fb->ram,65536));
        CHECK(Word(fa->ram,0x16)==(uint16_t)(frame+3*(n+1)));
        CHECK(fa->pipeline_pc==0xb9fe && !superfx_is_running(fa));
    }
    CHECK(DoomXbandSimulationFields(a)==300 && DoomXbandSimulationFields(b)==300);
    CHECK(fa->ram[0x6b6e + 4]==0 && fa->ram[0x6bae + 4]==0xa8);
    CHECK(Word(DoomXbandSimulationState(a)->players[0].player_weapon,52)<50);
    SimulationViewTests(a);
    uint8_t *wire=malloc(DOOM_XBAND_SIMULATION_WIRE_SIZE),*again=malloc(DOOM_XBAND_SIMULATION_WIRE_SIZE);
    CHECK(wire && again && DoomXbandSimulationSave(a,wire,DOOM_XBAND_SIMULATION_WIRE_SIZE));
    CHECK(!DoomXbandSimulationSave(a,again,DOOM_XBAND_SIMULATION_WIRE_SIZE-1));
    CHECK(!DoomXbandSimulationRestore(fx,wire,DOOM_XBAND_SIMULATION_WIRE_SIZE-1));
    const unsigned corrupt[]={0,4,8,12,16,24,32,271,272,511,512,9000,66047,DOOM_XBAND_SIMULATION_CRC};
    for(unsigned i=0;i<sizeof(corrupt)/sizeof(corrupt[0]);i++) {
        wire[corrupt[i]]^=1;
        CHECK(!DoomXbandSimulationRestore(fx,wire,DOOM_XBAND_SIMULATION_WIRE_SIZE));
        wire[corrupt[i]]^=1;
    }
    const unsigned inconsistent[]={5,16,512+0x19a,512+0x5e};
    for(unsigned n=0;n<sizeof(inconsistent)/sizeof(inconsistent[0]);n++) {
        wire[inconsistent[n]]^=1;uint32_t crc=crc32_compute(wire,DOOM_XBAND_SIMULATION_CRC);
        for(unsigned i=0;i<4;i++)wire[DOOM_XBAND_SIMULATION_CRC+i]=(uint8_t)(crc>>(8*i));
        CHECK(!DoomXbandSimulationRestore(fx,wire,DOOM_XBAND_SIMULATION_WIRE_SIZE));
        CHECK(DoomXbandSimulationSave(a,wire,DOOM_XBAND_SIMULATION_WIRE_SIZE));
    }
    CHECK(DoomXbandSimulationSave(a,wire,DOOM_XBAND_SIMULATION_WIRE_SIZE));
    fx->rom[0x100000]^=1;
    CHECK(!DoomXbandSimulationRestore(fx,wire,DOOM_XBAND_SIMULATION_WIRE_SIZE));
    fx->rom[0x100000]^=1;
    DoomXbandSimulation *restored=DoomXbandSimulationRestore(fx,wire,DOOM_XBAND_SIMULATION_WIRE_SIZE);CHECK(restored);
    CHECK(DoomXbandSimulationSave(restored,again,DOOM_XBAND_SIMULATION_WIRE_SIZE));
    CHECK(!memcmp(wire,again,DOOM_XBAND_SIMULATION_WIRE_SIZE));
    unsigned elapsed=300;
    for(unsigned n=0;n<60;n++) {
        unsigned fields=1+n%15;elapsed+=fields;
        input[0]=(DoomXbandTickInput){n<30?0x4000:0,64,0,0};
        input[1]=(DoomXbandTickInput){0,0,0,0};
        CHECK(DoomXbandSimulationStep(a,input,fields) && DoomXbandSimulationStep(restored,input,fields));
        CHECK(!memcmp(fa->ram,DoomXbandSimulationCore(restored)->ram,65536));
        CHECK(DoomXbandSimulationSave(a,wire,DOOM_XBAND_SIMULATION_WIRE_SIZE));
        CHECK(DoomXbandSimulationSave(restored,again,DOOM_XBAND_SIMULATION_WIRE_SIZE));
        CHECK(!memcmp(wire,again,DOOM_XBAND_SIMULATION_WIRE_SIZE));
        CHECK(DoomXbandSimulationFields(a)==elapsed);
        CHECK(Word(fa->ram,0x16)==(uint16_t)(frame+elapsed));
    }
    DoomXbandSimulationDestroy(restored);free(wire);free(again);
    DoomXbandSimulationDestroy(a);DoomXbandSimulationDestroy(b);
    CHECK(superfx_job_log(jobs_after,4096)==job_count);
    CHECK(!memcmp(jobs_before,jobs_after,(size_t)job_count*sizeof(*jobs_before)));
    free(jobs_before);free(jobs_after);
    puts("Full native simulation: 100 agreed three-field world ticks, timers, two player/weapon passes, sectors and exposed barrel destruction; opposite initial views produce identical contexts and all RAM without rendering");
    puts("World snapshots: whole RAM, contexts, clock and fresh respawn template; corrupt/incompatible packets rejected; restore matches uninterrupted simulation for 60 variable-duration native world ticks");
}
static void WalkingTests(SuperFx *fx,const char *path) {
    FILE *f=fopen(path,"rb");CHECK(f && fread(fx->ram,1,65536,f)==65536);fclose(f);superfx_reset(fx);
    DoomXbandPlayerContext first,second;
    DoomXbandLevel level;unsigned removed;
    CHECK(DoomXbandPlayerCapture(fx,&first) && DoomXbandLevelDeathmatch(fx,&removed));
    CHECK(DoomXbandLevelRead(fx,&level));
    unsigned spawn=0;
    while(spawn<level.deathmatch_count && !DoomXbandLevelAddPlayer(fx,&level.deathmatch[spawn],&second))spawn++;
    CHECK(spawn<level.deathmatch_count);
    DoomXbandEngineState pair;CHECK(DoomXbandEngineInit(&pair,&first,&second,0));
    /* E1M1's starting corridor faces +Y. From rest, forward thrust used to
     * lose all momentum every three fields, while Run already accelerated. */
    unsigned distance[2]={0};
    for(unsigned run=0;run<2;run++) {
        DoomXbandSimulation *sim=DoomXbandSimulationCreate(fx,&pair,&first);CHECK(sim);
        const uint8_t *ram=DoomXbandSimulationCore(sim)->ram;
        unsigned obj=first.object,start=Word(ram,obj+12),sway=0,view_sway=0,peak_height=0;
        DoomXbandTickInput pad[2]={{0}};
        pad[0]=DoomXbandPadConvert(run?0x8800:0x800,NULL,2);
        for(unsigned n=0;n<10;n++) {
            CHECK(DoomXbandSimulationStep(sim,pad,3));
            CHECK((int16_t)Word(ram,obj+18)>0);
            sway|=Word(ram,0x34);
            uint8_t saved[4];
            memcpy(saved,ram+0x58,sizeof(saved));
            const SuperFx *view=DoomXbandSimulationView(sim,0,0);CHECK(view);
            CHECK(!memcmp(saved,ram+0x58,sizeof(saved)));
            CHECK(Word(view->ram,0x1e0)==127+(int16_t)Word(view->ram,0x58));
            CHECK(Word(view->ram,0x1e2)==96+(int16_t)Word(view->ram,0x5a));
            if(run)CHECK(!memcmp(saved,view->ram+0x58,sizeof(saved)));
            unsigned amplitude=Word(view->ram,0x34),height=Word(view->ram,0x5a);
            if(amplitude>view_sway)view_sway=amplitude;
            if(height>peak_height)peak_height=height;
        }
        distance[run]=(uint16_t)(Word(ram,obj+12)-start);
        CHECK(sway && distance[run]>75 && distance[run]<240);
        printf("Native %s display sway=%u peak Y=%u\n",run?"run":"walk",view_sway,peak_height);
        if(!run)CHECK(view_sway==34 && peak_height>=13 && peak_height<=16);
        /* Turning is not thrust. Friction must bring the player to rest. */
        pad[0]=DoomXbandPadConvert(0x100,NULL,2);
        for(unsigned n=0;n<16;n++)CHECK(DoomXbandSimulationStep(sim,pad,3));
        CHECK(!Word(ram,obj+16) && !Word(ram,obj+18) && !Word(ram,0x34));
        const SuperFx *rest=DoomXbandSimulationView(sim,0,1);CHECK(rest);
        CHECK(!Word(rest->ram,0x58) && !Word(rest->ram,0x5a));
        DoomXbandSimulationDestroy(sim);
    }
    CHECK(distance[1]*10>distance[0]*14 && distance[1]*10<distance[0]*16);
    /* Check player two independently with the animated marine enabled.
     * The idle host keeps a centered weapon. Rendering either view must
     * preserve the simulation, including native attack frames. */
    DoomXbandSimulation *duel=DoomXbandSimulationCreate(fx,&pair,&first);CHECK(duel);
    unsigned guest_peak=0,fired=0;
    for(unsigned n=0;n<36;n++) {
        DoomXbandTickInput pad[2]={{0}};
        pad[1]=DoomXbandPadConvert(n<16?0x800:0x4800,NULL,2);
        CHECK(DoomXbandSimulationStep(duel,pad,3));
        const DoomXbandEngineState *state=DoomXbandSimulationState(duel);
        DoomXbandPlayerContext before=state->players[1];
        const SuperFx *guest=DoomXbandSimulationView(duel,1,1);CHECK(guest);
        if(Word(before.player_weapon,0x52-0x2a)!=4) {
            CHECK(!memcmp(guest->ram+0x58,before.player_weapon+(0x58-0x2a),4));
            if(n>=16)fired++;
        } else if(n<16 && Word(guest->ram,0x5a)>guest_peak)guest_peak=Word(guest->ram,0x5a);
        const SuperFx *host=DoomXbandSimulationView(duel,0,1);CHECK(host);
        CHECK(!Word(host->ram,0x58) && !Word(host->ram,0x5a));
        CHECK(!memcmp(&before,&state->players[1],sizeof(before)));
    }
    printf("Guest walk peak Y=%u, unmodified attack poses=%u\n",guest_peak,fired);
    CHECK(guest_peak>=13 && guest_peak<=16 && fired);
    DoomXbandSimulationDestroy(duel);
    printf("Fixed movement over 30 fields: walk=%u run=%u, sway active and release stops\n",distance[0],distance[1]);
}
static void SimulationCommandTests(SuperFx *fx,const char *path) {
    FILE *f=fopen(path,"rb");CHECK(f && fread(fx->ram,1,65536,f)==65536);fclose(f);superfx_reset(fx);
    DoomXbandPlayerContext fresh,second;DoomXbandLevel level;unsigned removed=0,spawn=0;
    CHECK(DoomXbandPlayerCapture(fx,&fresh) && DoomXbandLevelDeathmatch(fx,&removed));
    CHECK(DoomXbandLevelRead(fx,&level));
    while(spawn<level.deathmatch_count && !DoomXbandLevelAddPlayer(fx,&level.deathmatch[spawn],&second))spawn++;
    CHECK(spawn<level.deathmatch_count);
    DoomXbandEngineState pair;CHECK(DoomXbandEngineInit(&pair,&fresh,&second,0));
    DoomXbandSimulation *sim=DoomXbandSimulationCreate(fx,&pair,&fresh);CHECK(sim);
    const SuperFx *core=DoomXbandSimulationCore(sim);
    unsigned angle0=Word(core->ram,fresh.object+20),angle1=Word(core->ram,second.object+20);
    unsigned x=Word(core->ram,fresh.object+8),y=Word(core->ram,fresh.object+12);
    DoomXbandCommand commands[2]={0};
    commands[0].flags=commands[1].flags=DOOM_XBAND_COMMAND_MODERN;
    commands[0].native=(DoomXbandTickInput){0x20,1920,0,2}; /* Strafe while mouse turns. */
    commands[1].native.weapon_built=2;
    commands[0].yaw=64;commands[1].yaw=-128;
    CHECK(DoomXbandSimulationCommands(sim,commands,3));
    CHECK(Word(core->ram,fresh.object+20)==(uint16_t)(angle0+64));
    CHECK(Word(core->ram,second.object+20)==(uint16_t)(angle1-128));
    CHECK(x!=Word(core->ram,fresh.object+8) || y!=Word(core->ram,fresh.object+12));
    uint8_t *wire=malloc(DOOM_XBAND_SIMULATION_WIRE_SIZE),*after=malloc(DOOM_XBAND_SIMULATION_WIRE_SIZE);
    CHECK(wire && after && DoomXbandSimulationSave(sim,wire,DOOM_XBAND_SIMULATION_WIRE_SIZE));
    DoomXbandSimulation *restored=DoomXbandSimulationRestore(fx,wire,DOOM_XBAND_SIMULATION_WIRE_SIZE);CHECK(restored);
    commands[0].native=(DoomXbandTickInput){0,0,0,2};commands[0].yaw=commands[1].yaw=0;
    CHECK(DoomXbandSimulationCommands(sim,commands,3) && DoomXbandSimulationCommands(restored,commands,3));
    CHECK(Word(core->ram,fresh.object+20)==(uint16_t)(angle0+64)); /* No stale command replay. */
    CHECK(Word(core->ram,second.object+20)==(uint16_t)(angle1-128));
    CHECK(!memcmp(core->ram,DoomXbandSimulationCore(restored)->ram,65536));
    DoomXbandSimulationDestroy(restored);
    for(unsigned slot=1;slot<=2;slot++) {
        for(unsigned n=0;n<60;n++) {
            const DoomXbandEngineState *s=DoomXbandSimulationState(sim);
            for(unsigned p=0;p<2;p++)commands[p].native.weapon_built=(uint16_t)Word(s->players[p].hud,12);
            commands[0].weapon=n?0:(uint8_t)slot;
            CHECK(DoomXbandSimulationCommands(sim,commands,3));
        }
        const DoomXbandEngineState *s=DoomXbandSimulationState(sim);
        CHECK(Word(s->players[0].hud,12)==(slot==1?0:2));
        CHECK(Word(s->players[1].hud,12)==2); /* Selection is per player. */
    }
    CHECK(!(DoomXbandSimulationState(sim)->players[0].hud[9]&0x80));
    commands[0].weapon=7;CHECK(DoomXbandSimulationCommands(sim,commands,3));
    CHECK(Word(DoomXbandSimulationState(sim)->players[0].hud,20)!=14); /* Unowned BFG rejected. */
    commands[0].weapon=0;CHECK(DoomXbandSimulationSave(sim,wire,DOOM_XBAND_SIMULATION_WIRE_SIZE));
    commands[1].flags=2;CHECK(!DoomXbandSimulationCommands(sim,commands,3));
    commands[1].flags=DOOM_XBAND_COMMAND_MODERN;commands[1].weapon=8;
    CHECK(!DoomXbandSimulationCommands(sim,commands,3));
    commands[1].weapon=0;commands[1].flags=0;commands[1].yaw=1;
    CHECK(!DoomXbandSimulationCommands(sim,commands,3));
    CHECK(DoomXbandSimulationSave(sim,after,DOOM_XBAND_SIMULATION_WIRE_SIZE));
    CHECK(!memcmp(wire,after,DOOM_XBAND_SIMULATION_WIRE_SIZE));
    free(wire);free(after);DoomXbandSimulationDestroy(sim);
    puts("Native modern commands: independent yaw during strafe, no replay after restore, per-player fists/pistol, unowned weapon and malformed command rejection");
}
/* Synthetic capacity boundary, not a claim about sustained real-map combat.
 * Fill native sector lists with inert, non-solid bodies using the production
 * allocator, then execute the actual native weapon state machine. */
static void ProjectileCapacityTests(SuperFx *fx,const char *path) {
    for(unsigned weapon=5;weapon<=7;weapon++)for(unsigned mode=0;mode<2;mode++)for(unsigned capacity=98;capacity<=100;capacity++) {
        FILE *f=fopen(path,"rb");CHECK(f && fread(fx->ram,1,65536,f)==65536);fclose(f);superfx_reset(fx);
        DoomXbandPlayerContext fresh,other;DoomXbandLevel level;unsigned removed=0;
        CHECK(DoomXbandPlayerCapture(fx,&fresh) && DoomXbandLevelDeathmatch(fx,&removed));
        CHECK(DoomXbandLevelRead(fx,&level));
        unsigned spawn=0;
        while(spawn<level.deathmatch_count && !DoomXbandLevelAddPlayer(fx,&level.deathmatch[spawn],&other))spawn++;
        CHECK(spawn<level.deathmatch_count);
        unsigned flags=fx->ram[other.object+4];fx->ram[other.object+4]=0x40;
        while(Word(fx->ram,0x172)<capacity) {
            DoomXbandPlayerContext filler;
            CHECK(DoomXbandLevelAddPlayer(fx,&level.deathmatch[spawn],&filler));
            fx->ram[filler.object+4]=0x40;
        }
        fx->ram[other.object+4]=(uint8_t)flags;
        DoomXbandEngineState pair;CHECK(DoomXbandEngineInit(&pair,&fresh,&other,0));pair.mode=(uint8_t)mode;
        for(unsigned actor=0;actor<2;actor++) {
            pair.players[actor].hud[9]=0xff;
            Put(pair.players[actor].player_weapon,58,200); /* Cells. */
            Put(pair.players[actor].player_weapon,56,200); /* Rockets. */
            Put(pair.players[actor].player_weapon,22,30000); /* Native invulnerability timer. */
        }
        CHECK(DoomXbandPlayerApply(fx,&pair.players[0]));
        DoomXbandSimulation *sim=DoomXbandSimulationCreate(fx,&pair,&fresh);CHECK(sim);
        DoomXbandCommand command[2]={0};unsigned peak=capacity;
        for(unsigned tick=0;tick<180;tick++) {
            const DoomXbandEngineState *state=DoomXbandSimulationState(sim);
            for(unsigned actor=0;actor<2;actor++) {
                command[actor].flags=DOOM_XBAND_COMMAND_MODERN;
                command[actor].weapon=tick?0:(uint8_t)weapon;
                command[actor].native.joy=0x4000;
                command[actor].native.weapon_built=(uint16_t)Word(state->players[actor].hud,12);
            }
            CHECK(DoomXbandSimulationCommands(sim,command,3));
            const SuperFx *core=DoomXbandSimulationCore(sim);
            unsigned allocated=Word(core->ram,0x172);CHECK(allocated<=100);
            if(allocated>peak)peak=allocated;
            for(unsigned actor=0;actor<2;actor++) {
                unsigned object=pair.players[actor].object;
                CHECK(DoomXbandSimulationState(sim)->players[actor].object==object);
                CHECK(Word(core->ram,object)!=0xffff && core->ram[object+5]==0);
                CHECK(Word(core->ram,object+32)==100);
            }
        }
        const DoomXbandEngineState *state=DoomXbandSimulationState(sim);
        unsigned ammo=weapon==5?56:58;
        unsigned native_weapon=weapon==5?10:weapon==6?12:14;
        unsigned spent=400-Word(state->players[0].player_weapon,ammo)-Word(state->players[1].player_weapon,ammo);
        CHECK(Word(state->players[0].hud,12)==native_weapon && Word(state->players[1].hud,12)==native_weapon);
        CHECK(capacity<99 ? spent>0 && peak>capacity : spent==0 && peak==capacity);
        printf("Projectile capacity weapon=%u mode=%u initial=%u peak=%u ammo_spent=%u: both player bodies preserved\n",weapon,mode,capacity,peak,spent);
        DoomXbandSimulationDestroy(sim);
    }
}
static void DuelPixels(DoomXbandSimulation *sim,unsigned view,unsigned animated,unsigned hidden,int pose,unsigned direction,uint8_t frame[216*144]) {
    const DoomXbandEngineState *state=DoomXbandSimulationState(sim);
    const SuperFx *picture=DoomXbandSimulationView(sim,view,(int)animated);CHECK(picture);SuperFx current=*picture;
    const unsigned entry[]={0xb9fe,0xe4f4,0xc811,0xe4eb,0xc80a,0xe4e2};
    uint8_t *ram[2]={malloc(65536),malloc(65536)};CHECK(ram[0] && ram[1]);
    for(unsigned task=0;task<6;task++) {
        if(task){current.enhancement_mode=kSuperFxEnhancement_PresentationReplay;DoomXbandPrivateStart(&current,(uint16_t)entry[task]);}
        uint8_t *work=ram[task&1];memcpy(work,current.ram,65536);
        if(!task) {
            unsigned target=state->players[view^1].object;
            if(hidden)work[target+4]&=(uint8_t)~0x80u;
            if(pose>=0){work[target+23]=(uint8_t)pose;Put(work,target+20,direction*0x2000);}
        }
        SuperFx next;CHECK(superfx_replay_snapshot(&current,work,&next) && !superfx_is_running(&next));current=next;
        if(task&1)for(unsigned y=0;y<144;y++)for(unsigned x=0;x<72;x++) {
            unsigned tile=((x&0xf8)<<1)+((x&0xf8)>>1)+((y&0xf8)>>3);
            unsigned address=0x400+tile*64+(y&7)*2;uint8_t color=0;
            for(unsigned bit=0;bit<8;bit++)color|=((current.ram[address+((bit>>1)<<4)+(bit&1)]>>((x&7)^7))&1)<<bit;
            frame[y*216+(task/2)*72+x]=color;
        }
    }
    free(ram[0]);free(ram[1]);
}
static void DuelVisibilityTests(DoomXbandSimulation *sim) {
    const DoomXbandEngineState *state=DoomXbandSimulationState(sim);
    const unsigned entry[]={0xb9fe,0xe4f4,0xc811,0xe4eb,0xc80a,0xe4e2};
    const unsigned stop[]={0xc835,0xe528,0xc835,0xe549,0xc835,0xe570};
    uint8_t *ram[2]={malloc(65536),malloc(65536)};CHECK(ram[0] && ram[1]);
    for(unsigned view=0;view<2;view++)for(unsigned animated=0;animated<2;animated++) {
        const SuperFx *picture=DoomXbandSimulationView(sim,view,(int)animated);CHECK(picture);SuperFx current=*picture;
        unsigned found=0,drawn=0,target=state->players[view^1].object;
        for(unsigned task=0;task<6;task++) {
            if(task){current.enhancement_mode=kSuperFxEnhancement_PresentationReplay;DoomXbandPrivateStart(&current,(uint16_t)entry[task]);}
            uint8_t *work=ram[task&1];memcpy(work,current.ram,65536);SuperFx next;
            CHECK(superfx_replay_snapshot(&current,work,&next) && !superfx_is_running(&next) && superfx_reg(&next,15)==stop[task]);
            current=next;
            unsigned node=Word(current.ram,0xda);
            for(unsigned n=0;node && n<200;n++) {
                CHECK(node>=0x9a30 && node+26<=65536);
                if(Word(current.ram,node+4)==target){found=1;drawn|=Word(current.ram,node+20)!=0;}
                node=Word(current.ram,node+2);
            }
        }
        printf("Marine visibility view=%u animation=%u opponent=%04x listed=%u drawn=%u\n",view,animated,target,found,drawn);
        CHECK(found && drawn);
        uint8_t visible[216*144],hidden[216*144];
        DuelPixels(sim,view,animated,0,-1,0,visible);DuelPixels(sim,view,animated,1,-1,0,hidden);
        unsigned pixels=0;for(unsigned i=0;i<sizeof(visible);i++)pixels+=visible[i]!=hidden[i];
        printf("Marine native pixels view=%u animation=%u changed=%u\n",view,animated,pixels);CHECK(pixels);
    }
    /* Every live/death pose must survive the native visibility and raster path
     * from either camera, regardless of which way the opponent faces. Work on
     * replay copies so these presentation checks cannot alter the duel. */
    const unsigned poses[]={0,3,6,9,12,15,18,21,22,23,24,25};
    for(unsigned view=0;view<2;view++) {
        uint8_t visible[216*144],hidden[216*144];unsigned cases=0;
        for(unsigned p=0;p<sizeof(poses)/sizeof(*poses);p++)for(unsigned direction=0;direction<8;direction++) {
            DuelPixels(sim,view,1,0,(int)poses[p],direction,visible);
            DuelPixels(sim,view,1,1,(int)poses[p],direction,hidden);
            unsigned changed=0;for(unsigned i=0;i<sizeof(visible);i++)changed+=visible[i]!=hidden[i];
            if(!changed)fprintf(stderr,"Invisible marine view=%u pose=%u direction=%u\n",view,poses[p],direction);
            CHECK(changed);cases++;
        }
        printf("Marine native pose visibility view=%u cases=%u passed\n",view,cases);
    }
    free(ram[0]);free(ram[1]);
}
static void WalkingPresentationTests(DoomXbandSimulation *source) {
    uint8_t *wire=malloc(DOOM_XBAND_SIMULATION_WIRE_SIZE);CHECK(wire);
    CHECK(DoomXbandSimulationSave(source,wire,DOOM_XBAND_SIMULATION_WIRE_SIZE));
    for(unsigned actor=0;actor<2;actor++) {
        DoomXbandSimulation *sim=DoomXbandSimulationRestore(DoomXbandSimulationCore(source),wire,DOOM_XBAND_SIMULATION_WIRE_SIZE);CHECK(sim);
        unsigned frames=0,moved=0;
        for(unsigned tick=0;tick<16;tick++) {
            const DoomXbandEngineState *before=DoomXbandSimulationState(sim);unsigned object=before->players[actor].object;
            const SuperFx *core=DoomXbandSimulationCore(sim);unsigned x=Word(core->ram,object+8),y=Word(core->ram,object+12);
            DoomXbandTickInput input[2]={{0}};input[0].weapon_built=input[1].weapon_built=2;
            input[actor].mouse_y=1920;
            CHECK(DoomXbandSimulationStep(sim,input,3));core=DoomXbandSimulationCore(sim);
            moved|=Word(core->ram,object+8)!=x || Word(core->ram,object+12)!=y;
            const SuperFx *animated=DoomXbandSimulationView(sim,actor^1,1);CHECK(animated);
            unsigned frame=animated->ram[object+23];CHECK(frame==0 || frame==3 || frame==6 || frame==9);
            frames|=1u<<(frame/3);
            const SuperFx *original=DoomXbandSimulationView(sim,actor^1,0);CHECK(original && original->ram[object+23]==15);
        }
        CHECK(moved && frames==15);DoomXbandSimulationDestroy(sim);
        printf("Native marine walking actor=%u: movement observed, all four walk frames in opponent view, original mode firing-only\n",actor);
    }
    free(wire);
}
static void BotUseAndSpaceTests(SuperFx *fx,const char *path) {
    for(unsigned mode=0;mode<2;mode++) {
        FILE *file=fopen(path,"rb");CHECK(file && fread(fx->ram,1,65536,file)==65536);fclose(file);superfx_reset(fx);
        DoomXbandLevel level;DoomXbandPlayerContext fresh,other;DoomXbandEngineState pair;unsigned removed;
        CHECK(DoomXbandPlayerCapture(fx,&fresh) && DoomXbandLevelRead(fx,&level));
        CHECK(DoomXbandLevelDeathmatch(fx,&removed));
        DoomXbandStart door={1504,-2496,0};CHECK(DoomXbandLevelAddPlayer(fx,&door,&other));
        CHECK(DoomXbandEngineInit(&pair,&fresh,&other,0));pair.mode=mode;
        DoomXbandSimulation *sim=DoomXbandSimulationCreate(fx,&pair,&fresh);CHECK(sim);
        const SuperFx *core=DoomXbandSimulationCore(sim);unsigned line;
        CHECK(DoomXbandNavigationUseLine(core,door.x,door.y,0,&line) && line==151);
        CHECK(!DoomXbandNavigationUseLine(core,door.x,door.y,0x8000,&line));
        DoomXbandNativeBot bot;DoomXbandNativeBotReset(&bot,42);bot.ticks=11;
        DoomXbandCommand commands[2]={{0}};
        CHECK(DoomXbandNativeBotThink(&bot,core,DoomXbandSimulationState(sim),&level,DoomXbandSimulationPickups(sim),1,&commands[1]));
        CHECK(commands[1].native.joy&0x80);
        CHECK(DoomXbandSimulationCommands(sim,commands,3));
        memset(commands,0,sizeof(commands));
        for(unsigned tick=0;tick<24;tick++)CHECK(DoomXbandSimulationCommands(sim,commands,3));
        core=DoomXbandSimulationCore(sim);
        CHECK((int16_t)Word(core->ram,0x3080+4*14+4)-(int16_t)Word(core->ram,0x3080+4*14+2)>=56);
        CHECK(!DoomXbandNavigationUseLine(core,door.x,door.y,0,&line));
        DoomXbandSimulationDestroy(sim);
        /* The original spawn has no usable lines in reach. Repeated bot
         * decisions must stay silent and must not edit native world RAM. */
        DoomXbandNativeBotReset(&bot,42);uint8_t before[65536];memcpy(before,fx->ram,sizeof(before));
        unsigned presses=0;
        for(unsigned tick=0;tick<120;tick++) {
            CHECK(DoomXbandNativeBotThink(&bot,fx,&pair,&level,NULL,0,&commands[0]));
            presses+=!!(commands[0].native.joy&0x80);
        }
        CHECK(!presses && !memcmp(before,fx->ram,sizeof(before)));
        printf("Bot Use mode=%u: native door opens, open door left alone, wrong-facing rejected, empty-space Use=0/120, world query read-only\n",mode);
    }
    FILE *file=fopen(path,"rb");CHECK(file && fread(fx->ram,1,65536,file)==65536);fclose(file);superfx_reset(fx);
    DoomXbandLevel level;DoomXbandPlayerContext fresh,other;DoomXbandEngineState pair;unsigned removed;
    CHECK(DoomXbandPlayerCapture(fx,&fresh) && DoomXbandLevelRead(fx,&level) && DoomXbandLevelDeathmatch(fx,&removed));
    CHECK(DoomXbandLevelAddCoopPlayer(fx,&level,&other) && DoomXbandEngineInit(&pair,&fresh,&other,0));pair.mode=DOOM_XBAND_COOPERATIVE;
    pair.players[1].hud[9]=0xff; /* Idle-spacing case, no unowned weapon detour. */
    DoomXbandSimulation *sim=DoomXbandSimulationCreate(fx,&pair,&fresh);CHECK(sim);
    DoomXbandNativeBot bot;DoomXbandNativeBotReset(&bot,42);unsigned farthest=0,quiet=0;
    for(unsigned tick=0;tick<240;tick++) {
        DoomXbandCommand commands[2]={{0}};
        /* Approach the authored P2 start through actual movement, rather
         * than placing a body beside a wall without collision clearance. */
        if(tick<12)commands[0].native.mouse_y=(uint16_t)-1920;
        CHECK(DoomXbandNativeBotThink(&bot,DoomXbandSimulationCore(sim),DoomXbandSimulationState(sim),&level,DoomXbandSimulationPickups(sim),1,&commands[1]));
        if(tick>=40 && !commands[1].yaw && !commands[1].native.mouse_x && !commands[1].native.mouse_y && !commands[1].native.joy)quiet++;
        CHECK(DoomXbandSimulationCommands(sim,commands,3));
        const SuperFx *core=DoomXbandSimulationCore(sim);
        unsigned distance=(unsigned)(abs((int16_t)Word(core->ram,other.object+8)-(int16_t)Word(core->ram,fresh.object+8))+abs((int16_t)Word(core->ram,other.object+12)-(int16_t)Word(core->ram,fresh.object+12)));
        if(distance>farthest)farthest=distance;
        CHECK(distance<=320);
    }
    printf("Companion spacing: yielded=%u escort=%u farthest=%u quiet=%u; clears64-unit personal space, stays within320\n",bot.yield_ticks,bot.escort_ticks,farthest,quiet);
    CHECK(bot.yield_ticks && bot.escort_ticks>60 && farthest>80 && quiet>40 && bot.scout_ticks>0);
    printf("Co-op scouting updates=%u safety stops=%u\n",bot.scout_ticks,bot.hazard_stops);
    DoomXbandSimulationDestroy(sim);
}
static void NativeExitSwitchTests(SuperFx *fx,const char *path) {
    unsigned successes=0;
    /* Retail E1M1 exit switch is the vertical line at x=2912, y=-4800..-4736.
     * Try each side because only its usable face may activate the switch. */
    for(unsigned side=0;side<2;side++) {
        FILE *f=fopen(path,"rb");CHECK(f && fread(fx->ram,1,65536,f)==65536);fclose(f);superfx_reset(fx);
        DoomXbandPlayerContext fresh,other;unsigned removed;
        CHECK(DoomXbandPlayerCapture(fx,&fresh) && DoomXbandLevelDeathmatch(fx,&removed));
        DoomXbandStart start={(int16_t)(side?2944:2880),-4768,(uint16_t)(side?0x8000:0)};
        if(!DoomXbandLevelAddPlayer(fx,&start,&other))continue;
        DoomXbandEngineState state;CHECK(DoomXbandEngineInit(&state,&fresh,&other,0));
        DoomXbandSimulation *sim=DoomXbandSimulationCreate(fx,&state,&fresh);CHECK(sim);
        const SuperFx *use_core=DoomXbandSimulationCore(sim);unsigned use_line=0;
        uint8_t use_before[65536];memcpy(use_before,use_core->ram,sizeof(use_before));
        int usable=DoomXbandNavigationUseLine(use_core,start.x,start.y,start.angle,&use_line);
        CHECK(!memcmp(use_before,use_core->ram,sizeof(use_before)));
        if(usable) {
            /* Decision-only lift/switch variants of this real usable face:
             * filtering must not accidentally support only manual doors. */
            SuperFx variant=*use_core;variant.rom=malloc(use_core->rom_size);CHECK(variant.rom);
            memcpy(variant.rom,use_core->rom,use_core->rom_size);
            unsigned address=(variant.ram[0x7e]-0x40)*65536+Word(variant.ram,0x86)+use_line*12;
            const unsigned kinds[]={21,62};
            for(unsigned i=0;i<2;i++){variant.rom[address+10]=(uint8_t)kinds[i];unsigned candidate;
                CHECK(DoomXbandNavigationUseLine(&variant,start.x,start.y,start.angle,&candidate) && candidate==use_line);}
            variant.rom[address+5]&=(uint8_t)~8;
            CHECK(!DoomXbandNavigationUseLine(&variant,start.x,start.y,start.angle,&use_line));
            free(variant.rom);
        }
        DoomXbandTickInput inputs[2]={{0},{0x80,0,0,0}};
        CHECK(DoomXbandSimulationStep(sim,inputs,3));
        const DoomXbandEngineState *result=DoomXbandSimulationState(sim);
        if(DoomXbandEngineRoundEnded(result)) {
            CHECK(usable);
            CHECK(Word(result->players[1].hud,24)==11 && !Word(result->players[0].hud,24));successes++;
            printf("Native exit switch: second player activates E1M1 exit from x=%d; shared round ends on update %llu\n",start.x,(unsigned long long)result->ticks);
        }
        CHECK(usable==DoomXbandEngineRoundEnded(result));
        DoomXbandSimulationDestroy(sim);
    }
    CHECK(successes);
}
static void RoundStopTests(DoomXbandSimulation *source) {
    DoomXbandEngineState state=*DoomXbandSimulationState(source);
    CHECK(!DoomXbandEngineRoundEnded(&state) && !DoomXbandEngineRoundEnded(NULL));
    for(unsigned mode=0;mode<2;mode++)for(unsigned actor=0;actor<2;actor++)
    for(unsigned tag=0;tag<256;tag++)for(unsigned kind=0;kind<3;kind++) {
        const unsigned types[]={11,51,52};DoomXbandEngineState mixed=state;mixed.mode=mode;
        Put(mixed.players[actor].hud,24,(tag<<8)|types[kind]);
        Put(mixed.players[actor^1].hud,24,0xfffe);
        CHECK(DoomXbandEngineRoundEnded(&mixed));
        mixed.tick_open=1;CHECK(!DoomXbandEngineRoundEnded(&mixed));mixed.tick_open=0;
        mixed.damage_open=1;CHECK(!DoomXbandEngineRoundEnded(&mixed));mixed.damage_open=0;
        Put(mixed.players[actor].hud,24,tag<<8);CHECK(!DoomXbandEngineRoundEnded(&mixed));
    }
    for(unsigned actor=0;actor<2;actor++) {
        Put(state.players[actor].hud,24,actor?51:11);CHECK(DoomXbandEngineRoundEnded(&state));
        Put(state.players[actor^1].hud,24,0xffff);CHECK(DoomXbandEngineRoundEnded(&state));
        Put(state.players[actor^1].hud,24,0);state.tick_open=1;CHECK(!DoomXbandEngineRoundEnded(&state));state.tick_open=0;
        SuperFx copy=*DoomXbandSimulationCore(source);copy.ram=malloc(65536);CHECK(copy.ram);
        memcpy(copy.ram,DoomXbandSimulationCore(source)->ram,65536);
        CHECK(DoomXbandPlayerApply(&copy,&state.players[0]));
        DoomXbandSimulation *ended=DoomXbandSimulationCreate(&copy,&state,&DoomXbandSimulationState(source)->players[0]);CHECK(ended);
        uint8_t before[DOOM_XBAND_SIMULATION_WIRE_SIZE],after[DOOM_XBAND_SIMULATION_WIRE_SIZE];
        CHECK(DoomXbandSimulationSave(ended,before,sizeof(before)));
        DoomXbandCommand input[2]={{{0x4000,0,1920,0},512,0,DOOM_XBAND_COMMAND_MODERN},{0}};
        CHECK(!DoomXbandSimulationCommands(ended,input,3));
        CHECK(DoomXbandSimulationView(ended,0,1) && DoomXbandSimulationView(ended,1,0));
        CHECK(DoomXbandSimulationSave(ended,after,sizeof(after)) && !memcmp(before,after,sizeof(before)));
        DoomXbandSimulation *restored=DoomXbandSimulationRestore(&copy,before,sizeof(before));CHECK(restored);
        CHECK(DoomXbandEngineRoundEnded(DoomXbandSimulationState(restored)));
        DoomXbandSimulationDestroy(restored);DoomXbandSimulationDestroy(ended);free(copy.ram);
        Put(state.players[actor].hud,24,0);
    }
    puts("Round exits: either player's normal/secret exit ends the round; negative death values do not; world freezes, both views render and terminal snapshots restore");
}
static void NativeBotDuelTests(DoomXbandSimulation *source) {
    uint8_t *wire=malloc(DOOM_XBAND_SIMULATION_WIRE_SIZE);CHECK(wire);
    CHECK(DoomXbandSimulationSave(source,wire,DOOM_XBAND_SIMULATION_WIRE_SIZE));
    for(unsigned actor=0;actor<2;actor++) {
        unsigned object=DoomXbandSimulationState(source)->players[actor].object;
        unsigned angle=Word(wire,512+object+20);
        Put(wire,512+object+20,angle+0x8000);
        uint32_t crc=crc32_compute(wire,DOOM_XBAND_SIMULATION_CRC);
        for(unsigned i=0;i<4;i++)wire[DOOM_XBAND_SIMULATION_CRC+i]=(uint8_t)(crc>>(8*i));
        DoomXbandSimulation *sim=DoomXbandSimulationRestore(DoomXbandSimulationCore(source),wire,DOOM_XBAND_SIMULATION_WIRE_SIZE);CHECK(sim);
        DoomXbandNativeBot bot;DoomXbandNativeBotReset(&bot,42);unsigned turned=0,shots=0,damage=0,frags=0,strafed=0;
        for(unsigned n=0;n<400;n++) {
            const SuperFx *f=DoomXbandSimulationCore(sim);const DoomXbandEngineState *s=DoomXbandSimulationState(sim);
            DoomXbandLevel level;CHECK(DoomXbandLevelRead(f,&level));
            uint8_t unchanged[65536];memcpy(unchanged,f->ram,65536);
            DoomXbandNativeBot copy=bot;DoomXbandCommand command[2]={{0}},same={0};
            CHECK(DoomXbandNativeBotThink(&bot,f,s,&level,DoomXbandSimulationPickups(sim),actor,&command[actor]));
            CHECK(DoomXbandNativeBotThink(&copy,f,s,&level,DoomXbandSimulationPickups(sim),actor,&same));
            CHECK(!memcmp(&same,&command[actor],sizeof(same)) && !memcmp(&copy,&bot,sizeof(bot)));
            CHECK(!memcmp(unchanged,f->ram,65536) && DoomXbandCommandValid(&command[actor]));
            turned+=command[actor].yaw!=0;shots+=bot.fired;
            strafed+=(command[actor].native.joy&0x30)!=0;
            CHECK(DoomXbandSimulationCommands(sim,command,3));
            s=DoomXbandSimulationState(sim);damage|=Word(DoomXbandSimulationCore(sim)->ram,s->players[actor^1].object+32)<100;
            if(s->players[actor].frags){frags=s->players[actor].frags;break;}
        }
        CHECK(turned && shots && strafed && damage && frags==1);
        printf("Native bot actor=%u turned=%u firing_inputs=%u damaged opponent and earned a frag\n",actor,turned,shots);
        const DoomXbandEngineState *dead=DoomXbandSimulationState(sim);DoomXbandLevel level;
        CHECK(DoomXbandLevelRead(DoomXbandSimulationCore(sim),&level));
        DoomXbandNativeBot victim;DoomXbandNativeBotReset(&victim,17);
        victim.route_valid=1;victim.visited_goals=UINT64_MAX;
        DoomXbandCommand idle[2]={{0}},zero={0};
        CHECK(DoomXbandNativeBotThink(&victim,DoomXbandSimulationCore(sim),dead,&level,DoomXbandSimulationPickups(sim),actor^1,&idle[actor^1]));
        CHECK(!memcmp(&idle[actor^1],&zero,sizeof(zero)) && !victim.memory && !victim.route_valid && !victim.visited_goals);
        CHECK(DoomXbandSimulationCommands(sim,idle,3));
        dead=DoomXbandSimulationState(sim);
        CHECK(!dead->players[actor^1].player_weapon[2] && !dead->players[actor^1].player_weapon[3]);
        CHECK(DoomXbandNativeBotThink(&victim,DoomXbandSimulationCore(sim),dead,&level,DoomXbandSimulationPickups(sim),actor^1,&idle[actor^1]));
        CHECK(idle[actor^1].flags==DOOM_XBAND_COMMAND_MODERN);
        unsigned x=Word(DoomXbandSimulationCore(sim)->ram,object+8),y=Word(DoomXbandSimulationCore(sim)->ram,object+12),moved=0;
        for(unsigned n=0;n<100;n++) {
            DoomXbandCommand inputs[2]={{0}};
            CHECK(DoomXbandNativeBotThink(&bot,DoomXbandSimulationCore(sim),DoomXbandSimulationState(sim),&level,DoomXbandSimulationPickups(sim),actor,&inputs[actor]));
            CHECK(DoomXbandSimulationCommands(sim,inputs,3));
            const uint8_t *ram=DoomXbandSimulationCore(sim)->ram;
            moved|=Word(ram,object+8)!=x || Word(ram,object+12)!=y;
        }
        CHECK(moved);printf("Native bot actor=%u patrol movement and dead/respawn input recovery passed\n",actor);
        DoomXbandSimulationDestroy(sim);
        Put(wire,512+object+20,angle);
    }
    free(wire);
}
static void NativeBotWeaponTests(DoomXbandSimulation *source) {
    const SuperFx *core=DoomXbandSimulationCore(source);DoomXbandLevel level;
    CHECK(DoomXbandLevelRead(core,&level));
    uint8_t before[65536];memcpy(before,core->ram,sizeof(before));
    /* The nearby native duel checks inventory decisions without granting
     * ammo or moving either object. Unowned ammo cannot select a weapon. */
    static const unsigned cases[][6]={
        {0,0,0,0,0,1},{8,0,0,0,0,1},{2,1,0,0,0,2},
        {4,0,1,0,0,3},{16,1,0,0,0,4},{64,0,0,0,1,6},
        {0,0,1,1,39,1},{128,0,0,0,39,1},{32,0,0,1,0,1},
        {4|16,1,1,0,0,3}
    };
    for(unsigned actor=0;actor<2;actor++)for(unsigned i=0;i<sizeof(cases)/sizeof(cases[0]);i++) {
        DoomXbandEngineState state=*DoomXbandSimulationState(source);
        DoomXbandPlayerContext *p=&state.players[actor];p->hud[9]=(uint8_t)cases[i][0];
        for(unsigned ammo=0;ammo<4;ammo++)Put(p->player_weapon,52+ammo*2,cases[i][ammo+1]);
        DoomXbandNativeBot bot;DoomXbandNativeBotReset(&bot,42);DoomXbandCommand command;
        CHECK(DoomXbandNativeBotThink(&bot,core,&state,&level,DoomXbandSimulationPickups(source),actor,&command));
        CHECK(command.weapon==cases[i][5]);
        CHECK(!memcmp(before,core->ram,sizeof(before)));
    }
    puts("Native bot inventory: both roles select usable owned weapons; empty ammo and unsafe close rockets fall back to melee; world remains read-only");
}
static void NativeBotMeleeTests(DoomXbandSimulation *source) {
    for(unsigned actor=0;actor<2;actor++)for(unsigned saw=0;saw<2;saw++) {
        const SuperFx *original=DoomXbandSimulationCore(source);SuperFx seed=*original;
        seed.ram=malloc(65536);CHECK(seed.ram);memcpy(seed.ram,original->ram,65536);
        DoomXbandEngineState state=*DoomXbandSimulationState(source);
        for(unsigned i=0;i<2;i++) {
            for(unsigned offset=52;offset<=58;offset+=2)Put(state.players[i].player_weapon,offset,0);
            Put(state.players[i].hud,4,0);
        }
        if(saw)state.players[actor].hud[9]|=8;else state.players[actor].hud[9]&=(uint8_t)~8u;
        CHECK(DoomXbandPlayerApply(&seed,&state.players[0]));
        DoomXbandSimulation *sim=DoomXbandSimulationCreate(&seed,&state,&DoomXbandSimulationState(source)->players[0]);CHECK(sim);free(seed.ram);
        DoomXbandLevel level;CHECK(DoomXbandLevelRead(DoomXbandSimulationCore(sim),&level));
        DoomXbandNativeBot bot;DoomXbandNativeBotReset(&bot,42);unsigned fire=0,damage=0;
        for(unsigned tick=0;tick<600;tick++) {
            const DoomXbandEngineState *live=DoomXbandSimulationState(sim);const SuperFx *core=DoomXbandSimulationCore(sim);
            CHECK(!Word(live->players[actor].hud,4));
            DoomXbandCommand inputs[2]={{0}};
            CHECK(DoomXbandNativeBotThink(&bot,core,live,&level,DoomXbandSimulationPickups(sim),actor,&inputs[actor]) && inputs[actor].weapon==1);
            fire+=bot.fired;CHECK(DoomXbandSimulationCommands(sim,inputs,3));
            live=DoomXbandSimulationState(sim);core=DoomXbandSimulationCore(sim);
            damage=Word(core->ram,live->players[actor^1].object+32)<100;
            if(damage)break;
        }
        printf("Empty-ammo bot actor=%u chainsaw=%u firing_inputs=%u native_damage=%u\n",actor,saw,fire,damage);
        CHECK(fire && damage);
        CHECK(Word(DoomXbandSimulationState(sim)->players[actor].hud,12)==(saw?6u:0u));
        DoomXbandSimulationDestroy(sim);
    }
}
static void NativeFragLimitTests(DoomXbandSimulation *source) {
    static const unsigned limits[]={0,5,10,20};
    for(unsigned i=0;i<4;i++) {
        DoomXbandEngineState state=*DoomXbandSimulationState(source);state.frag_limit=limits[i];
        for(unsigned actor=0;actor<2;actor++)state.players[actor].frags=(uint16_t)(limits[i]?limits[i]-1:0);
        DoomXbandSimulation *sim=DoomXbandSimulationCreate(DoomXbandSimulationCore(source),&state,&state.players[0]);CHECK(sim);
        unsigned killed=0;
        for(unsigned tick=0;tick<250;tick++) {
            DoomXbandTickInput input[2]={{0x4000,0,0,0},{0x4000,0,0,0}};
            CHECK(DoomXbandSimulationStep(sim,input,3));
            const DoomXbandEngineState *live=DoomXbandSimulationState(sim);
            if(live->scored_dead) {
                killed=1;CHECK(DoomXbandEngineRoundEnded(live)==(limits[i]!=0));
                uint8_t *before=malloc(DOOM_XBAND_SIMULATION_WIRE_SIZE),*after=malloc(DOOM_XBAND_SIMULATION_WIRE_SIZE);CHECK(before && after);
                CHECK(DoomXbandSimulationSave(sim,before,DOOM_XBAND_SIMULATION_WIRE_SIZE));
                DoomXbandSimulation *restored=DoomXbandSimulationRestore(DoomXbandSimulationCore(source),before,DOOM_XBAND_SIMULATION_WIRE_SIZE);CHECK(restored);
                CHECK(DoomXbandSimulationState(restored)->frag_limit==limits[i]);
                CHECK(DoomXbandSimulationStep(sim,input,3)==(limits[i]==0));
                CHECK(DoomXbandSimulationStep(restored,input,3)==(limits[i]==0));
                CHECK(DoomXbandSimulationSave(sim,after,DOOM_XBAND_SIMULATION_WIRE_SIZE));
                if(limits[i])CHECK(!memcmp(before,after,DOOM_XBAND_SIMULATION_WIRE_SIZE));
                CHECK(DoomXbandSimulationSave(restored,before,DOOM_XBAND_SIMULATION_WIRE_SIZE));
                CHECK(!memcmp(before,after,DOOM_XBAND_SIMULATION_WIRE_SIZE));
                free(before);free(after);DoomXbandSimulationDestroy(restored);break;
            }
        }
        CHECK(killed);DoomXbandSimulationDestroy(sim);
    }
    puts("Native frag limits: actual pistol kill ends5/10/20 rounds, unlimited continues, terminal worlds freeze and restore identically");
}
static void SimulationDuelTests(SuperFx *fx,const char *path) {
    FILE *f=fopen(path,"rb");CHECK(f && fread(fx->ram,1,65536,f)==65536);fclose(f);superfx_reset(fx);
    DoomXbandPlayerContext fresh,opponent;unsigned removed=0;
    CHECK(DoomXbandPlayerCapture(fx,&fresh) && DoomXbandLevelDeathmatch(fx,&removed));
    DoomXbandStart close={(int16_t)(Word(fx->ram,fresh.object+8)+8),
        (int16_t)(Word(fx->ram,fresh.object+12)+56),0xc000};
    CHECK(DoomXbandLevelAddPlayer(fx,&close,&opponent));
    Put(fx->ram,fresh.object+20,0x4000);
    DoomXbandEngineState pair;CHECK(DoomXbandEngineInit(&pair,&fresh,&opponent,0));
    DoomXbandSimulation *sim=DoomXbandSimulationCreate(fx,&pair,&fresh);CHECK(sim);
    SimulationViewTests(sim);
    DuelVisibilityTests(sim);
    WalkingPresentationTests(sim);
    NativeBotDuelTests(sim);
    NativeBotWeaponTests(sim);
    NativeBotMeleeTests(sim);
    RoundStopTests(sim);NativeFragLimitTests(sim);
    DoomXbandSimulation *restored=NULL;unsigned dead=2,death_tick=0,respawned=0;
    uint8_t *wire=malloc(DOOM_XBAND_SIMULATION_WIRE_SIZE);CHECK(wire);
    for(unsigned n=0;n<250;n++) {
        DoomXbandTickInput input[2]={{0x4000,0,0,0},{0x4000,0,0,0}};
        /* Release the dead player's trigger so the fresh inventory can be
         * inspected before it immediately fires its first respawned shot. */
        if(restored)input[dead]=(DoomXbandTickInput){0};
        CHECK(DoomXbandSimulationStep(sim,input,3));
        const DoomXbandEngineState *s=DoomXbandSimulationState(sim);
        if(restored) {
            CHECK(DoomXbandSimulationStep(restored,input,3));
            CHECK(!memcmp(DoomXbandSimulationCore(sim)->ram,DoomXbandSimulationCore(restored)->ram,65536));
            CHECK(!memcmp(s->players,DoomXbandSimulationState(restored)->players,sizeof(s->players)));
            if(!(s->scored_dead&(1u<<dead))) {
                const SuperFx *core=DoomXbandSimulationCore(sim);
                CHECK(Word(core->ram,s->players[dead].object+32)==100);
                CHECK(!Word(s->players[dead].player_weapon,2));
                CHECK(Word(s->players[dead].player_weapon,52)==50);
                CHECK(s->players[dead^1].frags==1);respawned=1;break;
            }
        } else if(s->scored_dead) {
            dead=(s->scored_dead&1)?0:1;death_tick=n+1;
            CHECK(s->players[dead^1].frags==1);
            CHECK(DoomXbandSimulationSave(sim,wire,DOOM_XBAND_SIMULATION_WIRE_SIZE));
            restored=DoomXbandSimulationRestore(fx,wire,DOOM_XBAND_SIMULATION_WIRE_SIZE);CHECK(restored);
        }
    }
    CHECK(death_tick && respawned);
    printf("Full native duel: actor %u dies on tick %u, opponent gains one frag; snapshot while dead restores identical next-tick respawn, health and fresh ammo\n",dead,death_tick);
    free(wire);DoomXbandSimulationDestroy(sim);DoomXbandSimulationDestroy(restored);
}
typedef struct NativeCeilingAudit {
    DoomXbandSimulation *sim;
    unsigned checks,missing,present;
} NativeCeilingAudit;
static void AuditCeilingList(SuperFx *fx,uint32_t pc,void *context) {
    (void)pc;NativeCeilingAudit *audit=context;
    unsigned sector=Word(fx->ram,0x162),object=DoomXbandSimulationState(audit->sim)->players[1].object;
    if(sector<0x3080 || (sector-0x3080)%14 || (sector-0x3080)/14>=205)return;
    sector=(sector-0x3080)/14;
    unsigned listed=0,count=0;
    while(count<128 && Word(fx->ram,0xd80+count*2)) {
        listed|=Word(fx->ram,0xd80+count*2)==object;count++;
    }
    unsigned missing=fx->ram[object+22]==sector && !listed;
    audit->checks++;audit->present+=listed;audit->missing+=missing;
    if((listed || missing) && audit->present+audit->missing<=8)printf("ceiling-check sector=%u player2=%04x listed=%u count=%u selected=%04x\n",
        sector,object,listed,count,Word(fx->ram,0x18c));
}
int main(int argc,char **argv) {
    CHECK(argc==2 || argc==3 || argc==5);FILE *f=fopen(argv[1],"rb");CHECK(f);
    uint8_t *rom=malloc(0x200000),*ram=calloc(65536,1),*baseline=malloc(65536);CHECK(rom && ram && baseline);
    CHECK(fread(rom,1,0x200000,f)==0x200000 && fgetc(f)==EOF);fclose(f);
    if(argc==5) {
        int pursuit=!strcmp(argv[2],"--bot-pursuit");CHECK(pursuit || !strcmp(argv[2],"--bot-snapshot"));
        unsigned ticks=(unsigned)strtoul(argv[4],NULL,10);CHECK(ticks && ticks<=10000);
        uint8_t wire[DOOM_XBAND_SIMULATION_WIRE_SIZE];f=fopen(argv[3],"rb");CHECK(f);
        CHECK(fread(wire,1,sizeof(wire),f)==sizeof(wire) && fgetc(f)==EOF);fclose(f);
        memcpy(ram,wire+512,65536); /* Restore validates the native task chain. */
        SuperFx *source=superfx_create(rom,0x200000,ram,65536);CHECK(source);
        DoomXbandSimulation *sim=DoomXbandSimulationRestore(source,wire,sizeof(wire));CHECK(sim);
        NativeCeilingAudit audit={sim,0,0,0};
        static const uint8_t list_ready[]={0xf4,0x7f,0x0d,0x02,0xd4,0x44};
        CHECK(!memcmp(rom+0x5e2c,list_ready,sizeof(list_ready)));
        CHECK(superfx_set_pc_hook((SuperFx *)DoomXbandSimulationCore(sim),0xde2f,AuditCeilingList,&audit));
        const SuperFx *core=DoomXbandSimulationCore(sim);DoomXbandLevel level;CHECK(DoomXbandLevelRead(core,&level));
        DoomXbandNativeBot bot;DoomXbandNativeBotReset(&bot,(Word(core->ram,0x7c)|(uint32_t)Word(core->ram,0x7e)<<16)^0x5842414e);
        unsigned visible=0,firing=0;uint8_t visited[205]={0};unsigned sectors=0;
        puts("tick,x,y,sector,goal,route,next_x,next_y,line,avoid,visible,memory,opponent_x,opponent_y");
        for(unsigned tick=0;tick<ticks;tick++) {
            core=DoomXbandSimulationCore(sim);const DoomXbandEngineState *state=DoomXbandSimulationState(sim);
            unsigned object=state->players[1].object,other=state->players[0].object,sector=core->ram[object+22];CHECK(sector<205);
            if(!visited[sector]){visited[sector]=1;sectors++;}
            DoomXbandCommand inputs[2]={{0}};CHECK(DoomXbandNativeBotThink(&bot,core,state,&level,DoomXbandSimulationPickups(sim),1,&inputs[1]));
            visible+=bot.visible;firing+=bot.fired;
            if(tick%16==0)printf("%u,%d,%d,%u,%u,%u,%d,%d,%u,%u,%u,%u,%d,%d\n",tick,
                (int16_t)Word(core->ram,object+8),(int16_t)Word(core->ram,object+12),sector,bot.goal,bot.route_valid,
                bot.waypoint.x,bot.waypoint.y,bot.waypoint.line,bot.avoid,bot.visible,bot.memory,
                (int16_t)Word(core->ram,other+8),(int16_t)Word(core->ram,other+12));
            if(DoomXbandEngineRoundEnded(state))break;
            CHECK(DoomXbandSimulationCommands(sim,inputs,3));
        }
        core=DoomXbandSimulationCore(sim);
        unsigned object=DoomXbandSimulationState(sim)->players[1].object,sector=core->ram[object+22];
        unsigned frags=DoomXbandSimulationState(sim)->players[1].frags;
        printf("summary ticks=%u routed=%u sectors=%u visible=%u firing=%u angle=%u floor=%d ceiling=%d frags=%u\n",bot.ticks,bot.routed_ticks,sectors,visible,firing,
            Word(core->ram,object+20),(int16_t)Word(core->ram,0x3080+sector*14+2),(int16_t)Word(core->ram,0x3080+sector*14+4),frags);
        printf("ceiling-audit checks=%u missing=%u present=%u\n",audit.checks,audit.missing,audit.present);
        CHECK(!audit.missing);
        if(pursuit)CHECK(visible && firing && frags);
        DoomXbandSimulationDestroy(sim);superfx_destroy(source);free(rom);free(ram);free(baseline);return 0;
    }
    /* STOP fixture in a private copy only. Never alter the supplied ROM. */
    rom[0x7800]=0;rom[0x7801]=1;
    SuperFx *fx=superfx_create(rom,0x200000,ram,65536);CHECK(fx && DoomXbandEngineSupported(fx));
    PickupSlotTests(fx);
    StripTransferTest(fx);
    BusTests(fx);
    DoomXbandEngineState s=Seed(fx);
    memcpy(baseline,ram,65536);
    for(unsigned i=0;i<1000;i++) {
        unsigned actor=i&1;CHECK(DoomXbandEngineSwitch(fx,&s,actor));
        CHECK(Word(ram,0x18c)==0x5a8e + actor*38);
        CHECK(Word(ram,0x1d4)==50+actor*30);
        CHECK(Word(ram,0x5e)==50+actor*10);
        DoomXbandPlayerContext selected;CHECK(DoomXbandPlayerCapture(fx,&selected));
        CHECK(!memcmp(selected.messages,s.players[actor].messages,sizeof(selected.messages)));
        CHECK(!memcmp(selected.player_weapon,s.players[actor].player_weapon,sizeof(selected.player_weapon)));
        CHECK(!memcmp(selected.hud,s.players[actor].hud,sizeof(selected.hud)));
        CHECK(!memcmp(selected.input,s.players[actor].input,sizeof(selected.input)));
    }
    for(unsigned a=0;a<65536;a++)if(!Owned(a))CHECK(ram[a]==baseline[a]);
    CHECK(DoomXbandEngineSwitch(fx,&s,0));
    fx->ramcl=4;fx->ramar=0x1d4;fx->ramdr=99;
    CHECK(DoomXbandEngineSwitch(fx,&s,1));CHECK(s.players[0].hud[4]==99 && fx->ramdr==80);
    fx->ramcl=0;
    CHECK(DoomXbandEngineSwitch(fx,&s,0));CHECK(Word(ram,0x1d4)==99);
    CHECK(DoomXbandEngineFinishTick(fx,&s));CHECK(s.active==0 && s.ticks==1);
    uint8_t bytes[DOOM_XBAND_ENGINE_WIRE_SIZE],again[DOOM_XBAND_ENGINE_WIRE_SIZE];
    s.local_view=1;s.ticks=UINT64_C(0x0102030405060708);
    CHECK(DoomXbandEngineSave(&s,bytes,sizeof(bytes)));CHECK(!memcmp(bytes,"DXB3\x03\x00\x01\x00\x08\x07\x06\x05\x04\x03\x02\x01",16));
    DoomXbandEngineState loaded={0};CHECK(DoomXbandEngineLoad(&loaded,bytes,sizeof(bytes)));
    CHECK(DoomXbandEngineSave(&loaded,again,sizeof(again)) && !memcmp(bytes,again,sizeof(bytes)));
    /* Frag targets are shared portable state and stop only completed DM ticks.
     * Co-op ignores this rule, and zero retains original unlimited scoring. */
    for(unsigned limit_index=0;limit_index<4;limit_index++) {
        static const unsigned limits[]={0,5,10,20};
        unsigned limit=limits[limit_index];DoomXbandEngineState rule=s,roundtrip;
        rule.frag_limit=limit;rule.players[0].hud[24]=rule.players[1].hud[24]=0;
        for(unsigned actor=0;actor<2;actor++) {
            rule.players[0].frags=rule.players[1].frags=0;
            rule.players[actor].frags=(uint16_t)(limit?limit-1:100);
            CHECK(!DoomXbandEngineRoundEnded(&rule));
            if(limit) {
                rule.players[actor].frags++;
                CHECK(DoomXbandEngineRoundEnded(&rule));
                rule.tick_open=1;CHECK(!DoomXbandEngineRoundEnded(&rule));rule.tick_open=0;
                rule.mode=DOOM_XBAND_COOPERATIVE;CHECK(!DoomXbandEngineRoundEnded(&rule));rule.mode=0;
            }
            CHECK(DoomXbandEngineSave(&rule,again,sizeof(again)));
            CHECK(DoomXbandEngineLoad(&roundtrip,again,sizeof(again)) && roundtrip.frag_limit==limit);
            CHECK(DoomXbandEngineRoundEnded(&roundtrip)==(limit!=0));
        }
    }
    DoomXbandEngineState previous=loaded;
    for(unsigned bit=0;bit<sizeof(bytes)*8;bit++) {
        bytes[bit/8]^=(uint8_t)(1u<<(bit%8));CHECK(!DoomXbandEngineLoad(&loaded,bytes,sizeof(bytes)));
        CHECK(!memcmp(&loaded,&previous,sizeof(loaded)));bytes[bit/8]^=(uint8_t)(1u<<(bit%8));
    }
    CHECK(!DoomXbandEngineLoad(&loaded,bytes,sizeof(bytes)-1));
    bytes[5]=2;Put(bytes,236,0);uint32_t crc=crc32_compute(bytes,236);
    for(unsigned i=0;i<4;i++)bytes[236+i]=(uint8_t)(crc>>(8*i));
    CHECK(!DoomXbandEngineLoad(&loaded,bytes,sizeof(bytes)));
    memcpy(baseline,ram,65536);DoomXbandPlayerContext bad=s.players[0];bad.object++;
    CHECK(!DoomXbandPlayerApply(fx,&bad) && !memcmp(ram,baseline,65536));
    rom[0x184]^=1;CHECK(!DoomXbandPlayerApply(fx,&s.players[0]) && !memcmp(ram,baseline,65536));rom[0x184]^=1;
    puts("Context: 1000 switches, shared-world preservation, pending-store latch and portable state validation passed");
    if(argc!=3) {
        puts("Native pair tests require an additional captured gameplay SRAM fixture; context tests only.");
        superfx_destroy(fx);free(rom);free(ram);free(baseline);return 0;
    }
    PickupRulesTests(fx,argv[2]);
    CooperativeDropTests(fx,argv[2]);
    unsigned second;s=NativeSeed(fx,argv[2],&second);
    for(unsigned actor=0;actor<2;actor++) {
        CHECK(DoomXbandEngineSwitch(fx,&s,actor));
        unsigned object=actor?second:0x5a8e,other=actor?0x5a8e:second;
        unsigned old=Word(ram,other+20),oldhealth=Word(ram,other+32);
        Run(fx,0x8184); /* Full native player routine, stops at the weapons handoff. */
        CHECK(Word(ram,object+20)==(actor?0x6fe0:0x1040));
        CHECK(Word(ram,other+20)==old && Word(ram,other+32)==oldhealth);
    }
    CHECK(DoomXbandEngineFinishTick(fx,&s));CHECK(Word(ram,0x18c)==0x5a8e);
    puts("Native engine: both actors completed the retail player routine with independent rotation");
    CHECK(DoomXbandEngineBeginDamage(fx,&s,second));Put(ram,0,1);Put(ram,0x48,0);
    CHECK(!DoomXbandEngineBeginDamage(fx,&s,0x5a8e));
    CHECK(!DoomXbandEngineSwitch(fx,&s,0) && !DoomXbandEngineFinishTick(fx,&s));
    CHECK(!DoomXbandEngineSave(&s,bytes,sizeof(bytes)));
    Damage(fx,20,second);
    CHECK(!superfx_is_running(fx));CHECK(Word(ram,second+32)==70);CHECK(Word(ram,0x1d4)==70);
    CHECK(DoomXbandEngineEndDamage(fx,&s) && s.active==0);
    CHECK(Word(ram,0x1d4)==50 && Word(ram,0x5a8e + 32)==100);
    puts("Native damage: second actor lost its own health/armor; first actor retained its state");
    CHECK(DoomXbandEngineSwitch(fx,&s,1));
    Put(ram,0x19c,0xf800);Put(ram,0x1f0,0x4000);Put(ram,0x1ee,3);
    unsigned ammunition=Word(ram,0x5e);
    for(unsigned i=0;i<20;i++){Put(ram,0x1ec,0);Run(fx,0x854f);}
    CHECK(Word(ram,0x5e)<ammunition);
    unsigned remaining=Word(ram,0x5e);
    CHECK(DoomXbandEngineSwitch(fx,&s,0));CHECK(Word(ram,0x5e)==50);
    CHECK(DoomXbandEngineSwitch(fx,&s,1));CHECK(Word(ram,0x5e)==remaining);
    puts("Native weapons: second actor's pistol state machine consumed its own ammo; first actor's ammo stayed independent");
    Put(ram,0x40,1);CHECK(DoomXbandEngineSwitch(fx,&s,0));
    CHECK(DoomXbandEngineBeginDamage(fx,&s,second));Damage(fx,500,second);
    CHECK(Word(ram,second+32)==70);CHECK(DoomXbandEngineEndDamage(fx,&s));CHECK(Word(ram,0x40)==0);
    CHECK(DoomXbandEngineSwitch(fx,&s,1));Put(ram,0x40,0);Put(ram,0x48,0);
    CHECK(DoomXbandEngineSwitch(fx,&s,0));CHECK(DoomXbandEngineBeginDamage(fx,&s,second));Damage(fx,200,second);
    CHECK(Word(ram,second+32)==0 && Word(ram,0x2c)!=0);
    CHECK(DoomXbandEngineEndDamage(fx,&s));CHECK(!Word(ram,0x2c) && Word(ram,0x5a8e + 32)==100);
    puts("Native death: second actor's death/armor state did not kill or overwrite first actor");
    CHECK(DoomXbandEngineFinishTick(fx,&s));
    CHECK(s.players[0].frags==1 && s.players[1].frags==0 && s.scored_dead==2);
    CHECK(DoomXbandEngineSave(&s,bytes,sizeof(bytes)));
    CHECK(DoomXbandEngineLoad(&loaded,bytes,sizeof(bytes)) && loaded.scored_dead==2);
    s=loaded;
    for(unsigned i=0;i<100;i++)CHECK(DoomXbandEngineFinishTick(fx,&s));
    CHECK(s.players[0].frags==1); /* Holding a corpse never repeats a frag. */
    CHECK(DoomXbandEngineSwitch(fx,&s,1));Put(ram,0x2c,0);
    CHECK(DoomXbandEngineFinishTick(fx,&s) && s.scored_dead==0);
    CHECK(DoomXbandEngineSwitch(fx,&s,1));Put(ram,0x2c,1);
    CHECK(DoomXbandEngineFinishTick(fx,&s));CHECK(s.players[0].frags==2);
    /* Simultaneous deaths, including environment/suicide, follow XBAND's
     * opponent scoring. A new death of actor zero credits actor one. */
    Put(ram,0x2c,1);CHECK(DoomXbandEngineFinishTick(fx,&s));
    CHECK(s.players[0].frags==2 && s.players[1].frags==1 && s.scored_dead==3);
    puts("Deathmatch scoring: native death credited once, survives snapshot restore, rearms on respawn and handles simultaneous deaths");
    s=NativeSeed(fx,argv[2],&second);
    Put(ram,0x19a,0x854f);Put(ram,0x19c,0xd61f);
    TickHarness h={0};h.state=&s;
    CHECK(superfx_set_pc_hook(fx,0xd61f,SectorBoundary,&h));
    DoomXbandTickInput probe[2]={{0}};
    Put(ram,0x19c,0xf800);memcpy(baseline,ram,65536);
    CHECK(!DoomXbandTickBegin(fx,&s,&h.tick,probe));
    CHECK(!memcmp(baseline,ram,65536) && !h.tick.open && !s.tick_open);
    Put(ram,0x19c,0xd61f);
    unsigned ammo0=Word(s.players[0].player_weapon,0x5e - 0x2a);
    unsigned ammo1=Word(s.players[1].player_weapon,0x5e - 0x2a);
    for(unsigned n=0;n<20;n++) {
        DoomXbandTickInput inputs[2]={{0x4000,64,0,0},{0x4000,0xffe0,0,0}};
        s.local_view=n&1;Put(ram,0x1ec,0);Put(ram,0x1ee,3);
        if(!n) {
            Put(s.players[0].hud,10,0x1234);Put(s.players[1].hud,10,0x5678);
            Put(ram,0x1da,0x9abc);
        }
        CHECK(DoomXbandTickBegin(fx,&s,&h.tick,inputs));
        CHECK(Word(s.players[0].hud,10)==0xffff && Word(s.players[1].hud,10)==0xffff && Word(ram,0x1da)==0xffff);
        CHECK(Word(ram,0x1d0)==Word(s.players[0].hud,0) && Word(ram,0x1d0)!=0xffff);
        CHECK(!DoomXbandTickBegin(fx,&s,&h.tick,inputs));
        CHECK(!DoomXbandEngineSave(&s,bytes,sizeof(bytes)));
        CHECK(!DoomXbandEngineFinishTick(fx,&s));
        Run(fx,0x8184);
        CHECK(!h.tick.open && !s.tick_open && s.ticks==n+1);
        CHECK(s.active==s.local_view && Word(ram,0x18c)==s.players[s.local_view].object);
        CHECK(h.boundaries==2*(n+1) && h.world_passes==n+1);
        CHECK(Word(ram,0x5a8e + 20)==(uint16_t)(0x1000+64*(n+1)));
        CHECK(Word(ram,second+20)==(uint16_t)(0x7000-32*(n+1)));
        CHECK(DoomXbandEngineSave(&s,bytes,sizeof(bytes)));
        CHECK(!DoomXbandTickNext(fx,&s,&h.tick));
    }
    CHECK(Word(s.players[0].player_weapon,0x5e - 0x2a)<ammo0);
    CHECK(Word(s.players[1].player_weapon,0x5e - 0x2a)<ammo1);
    CHECK(DoomXbandEngineSwitch(fx,&s,0));
    memcpy(baseline,ram,65536);
    DoomXbandPlayerContext final_players[2];memcpy(final_players,s.players,sizeof(final_players));
    s=NativeSeed(fx,argv[2],&second);h.tick=(DoomXbandTick){0};
    h.boundaries=h.world_passes=0;
    DoomXbandBus bus={0};unsigned cpu_writes=0;
    CHECK(DoomXbandBusAttach(&bus,fx,&s));
    CHECK(superfx_set_pc_hook(fx,0x8184,ConcurrentCpuInput,&cpu_writes));
    CHECK(superfx_set_pc_hook(fx,0x854f,ConcurrentCpuInput,&cpu_writes));
    Put(ram,0x19a,0x854f);Put(ram,0x19c,0xd61f);
    for(unsigned n=0;n<20;n++) {
        DoomXbandTickInput inputs[2]={{0x4000,64,0,0},{0x4000,0xffe0,0,0}};
        s.local_view=(n&1)^1;Put(ram,0x1ec,0);Put(ram,0x1ee,3);
        CHECK(DoomXbandTickBegin(fx,&s,&h.tick,inputs));Run(fx,0x8184);
    }
    CHECK(DoomXbandEngineSwitch(fx,&s,0));
    CHECK(!memcmp(final_players,s.players,sizeof(final_players)));
    CHECK(!memcmp(baseline,ram,65536));
    CHECK(cpu_writes==80 && bus.writes==640);
    CHECK(superfx_set_pc_hook(fx,0x8184,NULL,NULL));
    CHECK(superfx_set_pc_hook(fx,0x854f,NULL,NULL));
    DoomXbandBusDetach(&bus);
    puts("Native input isolation: 640 concurrent CPU stores across 20 two-player ticks preserve both actors and world exactly");
    CHECK(superfx_set_pc_hook(fx,0xd61f,NULL,NULL));
    puts("Native task sequence: twenty two-player movement/weapon ticks, independent inputs/ammo, alternating local views, one world handoff per tick");
    puts("View independence: opposite local-view choices produced identical player contexts and all 65536 world RAM bytes after selecting the same actor");
    WalkingTests(fx,argv[2]);
    LevelTests(fx,argv[2]);
    DeathmatchKeysTests(fx,argv[2]);
    DeathmatchPlacementTests(fx,argv[2]);
    NavigationTests(fx,argv[2]);
    NativeBotRouteTests(fx,argv[2]);
    NativeFloorPlayerTests(fx,argv[2]);
    CooperativeSetupTests(fx,argv[2]);
    CooperativeCombatTests(fx,argv[2]);
    CooperativeBotTests(fx,argv[2]);
    BotWeaponPickupTests(fx,argv[2]);
    BotSupplyTests(fx,argv[2]);
    CooperativeInventoryTests(fx,argv[2]);
    NativeSectorDamageTests(fx,argv[2]);
    AllLevelTests(fx);
    DeathmatchLevelTests(fx,argv[2]);
    SetupBoundaryTest(fx,argv[2]);
    TargetSceneTests(fx,argv[2]);
    DrawPointerTest(fx);
    PlayerSoundTests(fx,argv[2]);
    SimulationTests(fx,argv[2]);
    SimulationCommandTests(fx,argv[2]);
    ProjectileCapacityTests(fx,argv[2]);
    SimulationDuelTests(fx,argv[2]);
    BotUseAndSpaceTests(fx,argv[2]);
    NativeExitSwitchTests(fx,argv[2]);
    superfx_destroy(fx);free(rom);free(ram);free(baseline);return 0;
}

