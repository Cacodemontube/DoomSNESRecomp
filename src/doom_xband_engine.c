#include "doom_xband_engine.h"
#include "doom_xband_settings.h"
#include "snes/superfx.h"
#include "crc32.h"
#include <string.h>
enum { ObjectBase=0x5a8e,ObjectStride=38,ObjectCount=100,PlayerPointer=0x18c };
static int Object(unsigned p) {
    return p>=ObjectBase && p<ObjectBase+ObjectStride*ObjectCount && (p-ObjectBase)%ObjectStride==0;
}
static unsigned Word(const SuperFx *fx,unsigned p) {return superfx_ram_peek(fx,p)|(unsigned)superfx_ram_peek(fx,p+1)<<8;}
int DoomXbandEngineSupported(const SuperFx *fx) {
    static const uint8_t entry[]={0x3d,0xa9,0xf8,0x3d,0xa1,0x16,0xe1,0x0b,0x1f,0x01};
    static const uint8_t gate[]={0xa0,0x22,0x3d,0xa2,0xc6,0x52,0x11,0x40};
    static const uint8_t damage[]={0x3d,0xa0,0xc6,0x6d,0x08,0x05,0xbd,0xff,0x01,0x85,0x01};
    return fx && fx->rom && fx->ram && (fx->rom_size==0x200000 || fx->rom_size==0x400000) &&
        fx->ram_size>=65536 && fx->rambr==0 && fx->pbr==0 &&
        !memcmp(fx->rom+0x184,entry,sizeof(entry)) && !memcmp(fx->rom+0x1ac,gate,sizeof(gate)) &&
        !memcmp(fx->rom+0x11ef,damage,sizeof(damage));
}
static void Put(SuperFx *fx,unsigned address,uint8_t value) {
    fx->ram[address]=value;
    /* A store issued just before a hook may still be in flight. It must not
     * overwrite the newly selected context when the RAM latch completes. */
    if(fx->ramcl && fx->ramar==address)fx->ramdr=value;
}
static void ReadBlock(const SuperFx *fx,unsigned address,uint8_t *out,unsigned count) {
    for(unsigned i=0;i<count;i++)out[i]=superfx_ram_peek(fx,address+i);
}
static void WriteBlock(SuperFx *fx,unsigned address,const uint8_t *in,unsigned count) {
    for(unsigned i=0;i<count;i++)Put(fx,address+i,in[i]);
}
int DoomXbandPlayerCapture(const SuperFx *fx,DoomXbandPlayerContext *out) {
    if(!out || !DoomXbandEngineSupported(fx) || !Object(Word(fx,PlayerPointer)))return 0;
    DoomXbandPlayerContext p;memset(&p,0,sizeof(p));p.object=(uint16_t)Word(fx,PlayerPointer);
    ReadBlock(fx,0x1a,p.messages,sizeof(p.messages));
    ReadBlock(fx,0x2a,p.player_weapon,sizeof(p.player_weapon));
    ReadBlock(fx,0x1d0,p.hud,sizeof(p.hud));ReadBlock(fx,0x1f0,p.input,sizeof(p.input));
    *out=p;return 1;
}
int DoomXbandPlayerApply(SuperFx *fx,const DoomXbandPlayerContext *p) {
    if(!p || !Object(p->object) || !DoomXbandEngineSupported(fx))return 0;
    WriteBlock(fx,0x1a,p->messages,sizeof(p->messages));
    WriteBlock(fx,0x2a,p->player_weapon,sizeof(p->player_weapon));
    WriteBlock(fx,0x1d0,p->hud,sizeof(p->hud));WriteBlock(fx,0x1f0,p->input,sizeof(p->input));
    Put(fx,PlayerPointer,(uint8_t)p->object);Put(fx,PlayerPointer+1,(uint8_t)(p->object>>8));return 1;
}
static int StateValid(const DoomXbandEngineState *s) {
    return s && s->active<2 && s->local_view<2 && s->mode<=DOOM_XBAND_COOPERATIVE &&
        s->pickup_rules<=DOOM_XBAND_PICKUP_MASK &&
        (s->frag_limit==0 || s->frag_limit==5 || s->frag_limit==10 || s->frag_limit==20) && s->damage_open<2 && s->damage_owner<2 && s->scored_dead<4 && s->tick_open<2 && Object(s->players[0].object) &&
        Object(s->players[1].object) && s->players[0].object!=s->players[1].object;
}
int DoomXbandEngineInit(DoomXbandEngineState *s,const DoomXbandPlayerContext *a,
                       const DoomXbandPlayerContext *b,unsigned view) {
    if(!s || !a || !b)return 0;
    DoomXbandEngineState next={0};next.players[0]=*a;next.players[1]=*b;next.local_view=view;
    if(!StateValid(&next))return 0;
    *s=next;return 1;
}
static int Switch(SuperFx *fx,DoomXbandEngineState *s,unsigned player) {
    if(player>=2 || !StateValid(s) || !DoomXbandEngineSupported(fx) ||
       Word(fx,PlayerPointer)!=s->players[s->active].object)return 0;
    DoomXbandPlayerContext previous;
    if(!DoomXbandPlayerCapture(fx,&previous))return 0;
    previous.frags=s->players[s->active].frags;
    if(player!=s->active && !DoomXbandPlayerApply(fx,&s->players[player]))return 0;
    s->players[s->active]=previous;s->active=player;return 1;
}
int DoomXbandEngineSwitch(SuperFx *fx,DoomXbandEngineState *s,unsigned player) {
    if(!StateValid(s) || s->damage_open)return 0;
    return Switch(fx,s,player);
}
int DoomXbandEngineBeginDamage(SuperFx *fx,DoomXbandEngineState *s,unsigned victim) {
    if(!StateValid(s) || s->damage_open)return 0;
    unsigned target=s->players[0].object==victim?0:s->players[1].object==victim?1:2;
    unsigned owner=s->active;
    if(target==2 || !Switch(fx,s,target))return 0;
    s->damage_owner=owner;s->damage_open=1;return 1;
}
int DoomXbandEngineEndDamage(SuperFx *fx,DoomXbandEngineState *s) {
    if(!StateValid(s) || !s->damage_open || !Switch(fx,s,s->damage_owner))return 0;
    s->damage_open=s->damage_owner=0;return 1;
}
int DoomXbandEngineScoreDeaths(SuperFx *fx,DoomXbandEngineState *s) {
    if(!StateValid(s) || s->tick_open || !DoomXbandEngineSwitch(fx,s,s->active))return 0;
    /* Original _XBRLMain24000 awards the opponent a point for any death,
     * including environmental deaths, once until the victim respawns.
     * Keep its 15-bit score; the death latch is separate from display data. */
    for(unsigned victim=0;victim<2;victim++) {
        unsigned bit=1u<<victim;
        const uint8_t *p=s->players[victim].player_weapon;
        unsigned dead=p[2]|(unsigned)p[3]<<8; /* PlayerDead at $002c. */
        if(dead) {
            if(!(s->scored_dead&bit) && s->mode==DOOM_XBAND_DEATHMATCH)
                s->players[victim^1].frags=(uint16_t)((s->players[victim^1].frags+1u)&0x7fff);
            s->scored_dead|=bit;
        } else s->scored_dead&=~bit;
    }
    return 1;
}
int DoomXbandEngineFinishTick(SuperFx *fx,DoomXbandEngineState *s) {
    if(!StateValid(s) || s->tick_open || s->ticks==UINT64_MAX ||
       !DoomXbandEngineSwitch(fx,s,s->local_view) || !DoomXbandEngineScoreDeaths(fx,s))return 0;
    s->ticks++;return 1;
}
int DoomXbandEngineRoundEnded(const DoomXbandEngineState *s) {
    if(!StateValid(s) || s->tick_open || s->damage_open)return 0;
    if(s->mode==DOOM_XBAND_DEATHMATCH && s->frag_limit &&
       (s->players[0].frags>=s->frag_limit || s->players[1].frags>=s->frag_limit))return 1;
    /* Retail RAGE reads the low byte with M=8. The high byte may be a
     * linedef tag; another actor's negative death/restart must not mask a
     * valid positive exit from this actor. */
    for(unsigned i=0;i<2;i++) {
        unsigned exit=s->players[i].hud[24];
        if(exit && !(exit&0x80))return 1;
    }
    return 0;
}
static void Write16(uint8_t *p,unsigned v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static unsigned Read16(const uint8_t *p){return p[0]|(unsigned)p[1]<<8;}
static void Write32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i));}
static uint32_t Read32(const uint8_t *p){uint32_t v=0;for(unsigned i=0;i<4;i++)v|=(uint32_t)p[i]<<(8*i);return v;}
int DoomXbandTickBegin(SuperFx *fx,DoomXbandEngineState *s,DoomXbandTick *tick,
                      const DoomXbandTickInput input[2]) {
    static const uint8_t weapon[]={0x94,0xff,0xc0,0x85,0x01,0x3d,0xa1,0x2c};
    static const uint8_t sector[]={0x3d,0xa7,0xf7,0x3d,0xa5,0x04,0xf0,0x98};
    if(!tick || tick->open || !input || !StateValid(s) || s->tick_open || s->damage_open ||
       s->ticks==UINT64_MAX || !DoomXbandEngineSupported(fx) ||
       Word(fx,0x198)!=0x8184 || Word(fx,0x19a)!=0x854f || Word(fx,0x19c)!=0xd61f ||
       memcmp(fx->rom+0x54f,weapon,sizeof(weapon)) ||
       memcmp(fx->rom+0x561f,sector,sizeof(sector)) || !DoomXbandEngineSwitch(fx,s,0))return 0;
    /* Capture the previously viewed actor first, then replace both input
     * blocks. Inputs are supplied in stable player order, never view order. */
    for(unsigned i=0;i<2;i++) {
        /* Original _XBPlayer resets the once-per-update hurt/sound latch for
         * both actors, not just the local CPU's visible HUD context. */
        s->players[i].player_weapon[30]=1;
        /* _XBPlayer also resets each actor's desired RGB, otherwise an
         * off-screen damage/pickup flash survives its original update. */
        Write16(s->players[i].hud+10,0xffff); /* $01da RLRGB = rgbNone */
        Write16(s->players[i].input,input[i].joy);
        Write16(s->players[i].input+2,input[i].mouse_x);
        Write16(s->players[i].input+4,input[i].mouse_y);
        Write16(s->players[i].input+6,input[i].weapon_built);
    }
    DoomXbandPlayerApply(fx,&s->players[0]);
    tick->open=1;tick->actor=0;s->tick_open=1;return 1;
}
int DoomXbandTickNext(SuperFx *fx,DoomXbandEngineState *s,DoomXbandTick *tick) {
    if(!tick || !tick->open || tick->actor>1 || !StateValid(s) || !s->tick_open ||
       s->active!=tick->actor || s->damage_open)return 0;
    if(tick->actor==0) {
        if(!DoomXbandEngineSwitch(fx,s,1))return 0;
        tick->actor=1;return 1;
    }
    s->tick_open=0;
    if(!DoomXbandEngineFinishTick(fx,s)){s->tick_open=1;return 0;}
    tick->open=0;tick->actor=0;return 2;
}
int DoomXbandEngineSave(const DoomXbandEngineState *s,uint8_t *out,size_t cap) {
    if(!out || cap<DOOM_XBAND_ENGINE_WIRE_SIZE || !StateValid(s) || s->damage_open || s->tick_open)return 0;
    uint8_t data[DOOM_XBAND_ENGINE_WIRE_SIZE]={0};memcpy(data,"DXB3",4);
    data[4]=3;data[5]=(uint8_t)s->active;data[6]=(uint8_t)s->local_view;
    unsigned finish=s->frag_limit==5?1:s->frag_limit==10?2:s->frag_limit==20?3:0;
    data[7]=(uint8_t)(s->scored_dead|(s->mode<<2)|(finish<<3)|(s->pickup_rules<<5));
    for(unsigned i=0;i<8;i++)data[8+i]=(uint8_t)(s->ticks>>(8*i));
    for(unsigned i=0;i<2;i++) {
        const DoomXbandPlayerContext *p=&s->players[i];uint8_t *d=data+16+i*110;
        Write16(d,p->object);Write16(d+2,p->frags);memcpy(d+4,p->messages,8);
        memcpy(d+12,p->player_weapon,62);memcpy(d+74,p->hud,28);memcpy(d+102,p->input,8);
    }
    Write32(data+236,crc32_compute(data,236));memcpy(out,data,sizeof(data));return 1;
}
int DoomXbandEngineLoad(DoomXbandEngineState *out,const uint8_t *d,size_t size) {
    if(!out || !d || size!=DOOM_XBAND_ENGINE_WIRE_SIZE || memcmp(d,"DXB3",4) ||
       d[4]!=3 || (d[7]>>5)>DOOM_XBAND_PICKUP_MASK || crc32_compute(d,236)!=Read32(d+236))return 0;
    DoomXbandEngineState s={0};s.active=d[5];s.local_view=d[6];s.scored_dead=d[7]&3;s.mode=(d[7]>>2)&1;
    static const unsigned limits[]={0,5,10,20};s.frag_limit=limits[(d[7]>>3)&3];
    s.pickup_rules=d[7]>>5;
    for(unsigned i=0;i<8;i++)s.ticks|=(uint64_t)d[8+i]<<(8*i);
    for(unsigned i=0;i<2;i++) {
        DoomXbandPlayerContext *p=&s.players[i];const uint8_t *b=d+16+i*110;
        p->object=(uint16_t)Read16(b);p->frags=(uint16_t)Read16(b+2);memcpy(p->messages,b+4,8);
        memcpy(p->player_weapon,b+12,62);memcpy(p->hud,b+74,28);memcpy(p->input,b+102,8);
    }
    if(!StateValid(&s))return 0;
    *out=s;return 1;
}
