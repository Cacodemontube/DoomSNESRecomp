#include "doom_xband_simulation.h"
#include "doom_xband_level.h"
#include "doom_xband_sight.h"
#include "doom_xband_settings.h"
#include "doom_xband_private.h"
#include "snes/superfx.h"
#include "crc32.h"
#include <stdlib.h>
#include <string.h>
struct DoomXbandSimulation {
    SuperFx *fx;
    SuperFx *views[2];
    SuperFx *ceiling_probe;
    unsigned ceiling_done;
    DoomXbandEngineState state;
    DoomXbandEngineState seed;
    DoomXbandTick tick;
    DoomXbandTickInput input[2];
    DoomXbandCommand command[2];
    DoomXbandPlayerContext fresh;
    DoomXbandLevel level;
    DoomXbandPickups pickups;
    uint64_t fields;
    unsigned fault,done,players,world,sector_phase;
    uint8_t sound_owner[8];
    unsigned sound_source;
    uint32_t rom_crc;
};
static unsigned Word(const SuperFx *f,unsigned a) {
    return superfx_ram_peek(f,(uint16_t)a)|(unsigned)superfx_ram_peek(f,(uint16_t)(a+1))<<8;
}
static void Byte(SuperFx *f,unsigned a,uint8_t v) {
    f->ram[a]=v;if(f->ramcl && f->ramar==a)f->ramdr=v;
}
static void Put(SuperFx *f,unsigned a,unsigned v) {Byte(f,a,(uint8_t)v);Byte(f,a+1,(uint8_t)(v>>8));}
static void Stop(SuperFx *f,uint32_t pc) {
    f->sfr&=(uint16_t)~0x20u;superfx_hook_redirect(f,(uint16_t)pc);
}
static void CeilingProbeDone(SuperFx *f,uint32_t pc,void *context) {
    ((DoomXbandSimulation *)context)->ceiling_done=1;Stop(f,pc);
}
static void ObstructionPlayers(SuperFx *f,uint32_t pc,void *context) {
    DoomXbandSimulation *s=context;
    unsigned object=s->state.players[1].object,count=0;
    while(count<63 && Word(f,0xd80+count*2)) {
        if(Word(f,0xd80+count*2)==object)return;
        count++;
    }
    if(count==63){s->fault=1;Stop(f,pc);return;}
    if(!s->ceiling_probe) {
        uint8_t *ram=malloc(65536);
        if(ram)s->ceiling_probe=superfx_create(f->rom,f->rom_size,ram,65536);
        if(!s->ceiling_probe){free(ram);s->fault=1;Stop(f,pc);return;}
        if(!superfx_set_pc_hook(s->ceiling_probe,0xf800,CeilingProbeDone,s)){s->fault=1;Stop(f,pc);return;}
    }
    SuperFx *probe=s->ceiling_probe;
    superfx_reset(probe);
    for(unsigned i=0;i<65536;i++)probe->ram[i]=superfx_ram_peek(f,(uint16_t)i);
    for(unsigned i=0;i<16;i++)superfx_set_reg(probe,i,superfx_reg(f,i));
    probe->rombr=f->rombr;
    unsigned sector=Word(f,0x162);
    if(sector<0x3080 || (sector-0x3080)%14 || (sector-0x3080)/14>=205){s->fault=1;Stop(f,pc);return;}
    Put(probe,0x18c,object);superfx_set_reg(probe,4,sector+12);superfx_set_reg(probe,11,0xf800);
    s->ceiling_done=0;DoomXbandPrivateStart(probe,0xdf86);superfx_sync(probe,1000000);
    if(!s->ceiling_done || superfx_is_running(probe)){s->fault=1;Stop(f,pc);return;}
    /* The original list builder performs the native sector/radius overlap
     * checks with player2 selected in a private copy. Keep the authoritative
     * prop/player1 list and add only player2 when that native test includes it. */
    for(unsigned i=0;i<64 && Word(probe,0xd80+i*2);i++)if(Word(probe,0xd80+i*2)==object) {
        Put(f,0xd80+count*2,object);Put(f,0xd80+(count+1)*2,0);break;
    }
}
static void Fail(DoomXbandSimulation *s,uint32_t pc) {s->fault=1;Stop(s->fx,pc);}
static void SoundOrigin(SuperFx *f,uint32_t pc,void *context) {
    (void)f;DoomXbandSimulation *s=context;
    s->sound_source=pc==0xd786?s->state.active+1:0;
}
static void SoundStored(SuperFx *f,uint32_t pc,void *context) {
    DoomXbandSimulation *s=context;
    unsigned address=superfx_reg(f,pc==0xd779?6:0);
    if(address<0x320 || address>=0x330 || (address&1)){Fail(s,pc);return;}
    s->sound_owner[(address-0x320)/2]=(uint8_t)s->sound_source;
}
static int ShareKeys(DoomXbandSimulation *s) {
    if(s->state.mode!=DOOM_XBAND_COOPERATIVE)return 1;
    /* Capture the selected native HUD before merging. Keep the fresh/seed
     * inventory unchanged so a new game cannot inherit the previous keys. */
    if(!DoomXbandEngineSwitch(s->fx,&s->state,s->state.active))return 0;
    uint8_t keys=s->state.players[0].hud[8]|s->state.players[1].hud[8];
    s->state.players[0].hud[8]=s->state.players[1].hud[8]=keys;
    Byte(s->fx,0x1d8,keys);return 1;
}
/* _RLMoveXY7 reaches $ac02 only after passing the alive/solid checks.
 * Skip a claimed weapon BEFORE giving ammo, switching weapons or beeping.
 * $ac5e is the successful pickup path, after the native item code and sound.
 * A rejected pickup (e.g. full ammo) never gets a cooldown or a claim. */
static void Pickup(SuperFx *f,uint32_t pc,void *context) {
    DoomXbandSimulation *s=context;
    if(!s->tick.open || s->tick.actor!=s->state.active){Fail(s,pc);return;}
    unsigned actor=s->tick.actor;
    if(pc==0xac02) {
        if(DoomXbandPickupClaimed(&s->pickups,superfx_reg(f,2),actor))superfx_hook_redirect(f,0xab08);
        return;
    }
    unsigned object=Word(f,0x12a); /* MVLine, saved before calling the item code */
    unsigned head=Word(f,Word(f,0x128)+16); /* MVMLPtr -> rlmlSectorData */
    if(DoomXbandPickupTaken(f,&s->pickups,s->state.pickup_rules,object,actor,head))
        superfx_hook_redirect(f,0xab08);
}
static void Player(SuperFx *f,uint32_t pc,void *context) {
    DoomXbandSimulation *s=context;
    if(s->players++==0) {
        if(!ShareKeys(s)){Fail(s,pc);return;}
        if(!DoomXbandEngineScoreDeaths(f,&s->state)){Fail(s,pc);return;}
        for(unsigned actor=0;actor<2;actor++)if(s->state.scored_dead&(1u<<actor)) {
            int respawned=s->state.mode==DOOM_XBAND_COOPERATIVE ?
                (s->level.player_mask&(1u<<actor)) &&
                 DoomXbandLevelRespawn(f,&s->state,actor,&s->level.players[actor],&s->fresh) :
                DoomXbandLevelRespawnDeathmatch(f,&s->state,actor,&s->level,&s->fresh);
            if(!respawned)s->input[actor]=(DoomXbandTickInput){0};
            else if(s->state.pickup_rules&DOOM_XBAND_WEAPONS_STAY)DoomXbandPickupsNewLife(&s->pickups,actor);
        }
        if(!DoomXbandTickBegin(f,&s->state,&s->tick,s->input))Fail(s,pc);
    } else if(s->players!=2 || !s->tick.open || s->tick.actor!=1)Fail(s,pc);
}
static void Sectors(SuperFx *f,uint32_t pc,void *context) {
    DoomXbandSimulation *s=context;
    if(s->sector_phase==2)return;
    int next=DoomXbandTickNext(f,&s->state,&s->tick);
    if(next==1)superfx_hook_redirect(f,0x8184);
    else if(next==2) {
        s->world++;s->sector_phase=1;
        if(!DoomXbandEngineSwitch(f,&s->state,1))Fail(s,pc);
    }
    else Fail(s,pc);
}
static void SectorFinished(SuperFx *f,uint32_t pc,void *context) {
    DoomXbandSimulation *s=context;
    if(s->sector_phase==1) {
        if(!DoomXbandEngineSwitch(f,&s->state,0)){Fail(s,pc);return;}
        s->sector_phase=2;superfx_hook_redirect(f,0xd61f);
    } else if(s->sector_phase!=2)Fail(s,pc);
}
static void Damage(SuperFx *f,uint32_t pc,void *context) {
    DoomXbandSimulation *s=context;unsigned victim=superfx_reg(f,13);
    if((victim==s->state.players[0].object || victim==s->state.players[1].object) &&
       !DoomXbandEngineBeginDamage(f,&s->state,victim))Fail(s,pc);
}
static void DamageReturn(SuperFx *f,uint32_t pc,void *context) {
    DoomXbandSimulation *s=context;
    if(s->state.damage_open && !DoomXbandEngineEndDamage(f,&s->state))Fail(s,pc);
}
static void Movement(SuperFx *f,uint32_t pc,void *context) {
    (void)pc;DoomXbandSimulation *s=context;
    DoomXbandCommand *command=&s->command[s->state.active];
    if(!(command->flags&DOOM_XBAND_COMMAND_MODERN))return;
    if(!Word(f,0x1e6))superfx_set_reg(f,9,superfx_reg(f,9)&~0x40u);
    unsigned object=s->state.players[s->state.active].object;
    if(command->yaw)Put(f,object+20,Word(f,object+20)+(unsigned)(int)command->yaw);
    if(command->weapon) {
        static const uint8_t types[]={0,2,4,8,10,12,14};
        unsigned slot=command->weapon-1,type=types[slot],arms=superfx_ram_peek(f,0x1d9);
        if(!slot && (arms&8))type=6;
        if(!type || (arms&(1u<<(type/2))))Put(f,0x1e4,type);
    }
    command->yaw=0;command->weapon=0;
}
/* Retail applies 75% ground friction, then discards small residual speeds.
 * At a fixed three fields per tick, walking from rest can fall inside that
 * cutoff every tick (including the velocity used to drive PlayerSway).
 * Skip only the two zero stores while a live player is applying thrust.
 * Release, turning in place, collisions and the native velocity caps stay
 * intact. This hook runs only in the private synchronized simulation. */
static void GroundStop(SuperFx *f,uint32_t pc,void *context) {
    (void)pc;
    DoomXbandSimulation *s=context;
    const DoomXbandTickInput *p=&s->input[s->state.active];
    if(Word(f,0x1ee)==3 && !Word(f,0x2c) &&
       DoomXbandMarineMoving(p->joy,(int16_t)p->mouse_x,(int16_t)p->mouse_y,0))
        superfx_hook_redirect(f,0x844a);
}
static void Target(SuperFx *f,uint32_t pc,void *context) {
    DoomXbandSimulation *s=context;DoomXbandTargets targets;
    unsigned flags=pc==0x8929?0xa0:superfx_reg(f,13);
    if(!DoomXbandTargetsBuild(f,s->state.players[s->state.active].object,flags,&targets)){Fail(s,pc);return;}
    for(unsigned i=0;i<sizeof(targets.list);i++)Byte(f,0x7180+i,targets.list[i]);
    for(unsigned i=0;i<sizeof(targets.objects);i++)Byte(f,0x9a30+i,targets.objects[i]);
    superfx_hook_redirect(f,superfx_reg(f,11));
}
static void EnemyAcquire(SuperFx *f,uint32_t pc,void *context) {
    (void)pc;DoomXbandSimulation *s=context;
    if(s->state.mode!=DOOM_XBAND_COOPERATIVE)return;
    unsigned enemy=superfx_reg(f,12);
    if(enemy<0x5a8e || enemy>=0x6966 || (enemy-0x5a8e)%38){Fail(s,pc);return;}
    /* Preserve native retaliation/current targets. This boundary runs only
     * when a monster has no target. Try both live players across successive
     * updates and leave the full native REJECT/sight/attack chain in charge. */
    unsigned actor=(unsigned)((s->state.ticks+(enemy-0x5a8e)/38)&1u);
    if(!Word(f,s->state.players[actor].object+32))actor^=1;
    superfx_set_reg(f,13,s->state.players[actor].object);superfx_hook_redirect(f,0x93c7);
}
static void Finished(SuperFx *f,uint32_t pc,void *context) {
    DoomXbandSimulation *s=context;
    if(s->players!=2 || s->world!=1 || s->tick.open ||
       !DoomXbandEngineScoreDeaths(f,&s->state) || !ShareKeys(s))s->fault=1;
    s->done=1;Stop(f,pc);
}
static void FaceDone(SuperFx *f,uint32_t pc,void *context) {
    *(unsigned *)context=1;Stop(f,pc);
}
static int Supported(const SuperFx *f) {
    static const uint8_t misc[]={0x02,0x3d,0xa0,0x0a,0xf6,0x00,0xf0,0x66};
    static const uint8_t misc2[]={0x3d,0xa2,0xc6,0x22,0x3e,0x58,0x42,0x3e};
    static const uint8_t bsp[]={0xfa,0xc0,0x9a,0xf9,0x80,0x71,0xf0,0x44};
    static const uint8_t movement[]={0x29,0x10,0xa1,0x20,0x71,0x09,0x07,0x01};
    static const uint8_t ground_stop[]={0xa1,0xfe,0x61,0x07,0x05,0x60,0x90,0xe2,0xe2,0x32,0xa0,0x16,0x3d,0xa1,0xc6};
    static const uint8_t angle[]={0xa0,0x14,0x3d,0xa1,0xc6,0x51,0x40,0x56,0x3f,0x71,0x90};
    static const uint8_t ceiling[]={0xf4,0x7f,0x0d,0x02,0xd4,0x44};
    static const uint8_t check_objects[]={0xf6,0x80,0x0d,0xb4,0x3e,0x6c,0x3e,0xa0,0xb1};
    static const uint8_t face[]={0x3d,0xa1,0xf7,0x3d,0xa0,0x1d,0x61,0xe0};
    static const uint8_t acquire[]={0x3d,0xad,0xc7,0xbc,0x54,0x3d,0x40};
    static const uint8_t sound_world[]={0x3d,0xa0,0x11,0x64};
    static const uint8_t sound_player[]={0xf1,0xff,0x00,0x05,0xbf,0x01};
    static const uint8_t sound_replace[]={0x36,0x9b,0x01};
    static const uint8_t sound_append[]={0x30,0x9b,0x01};
    if(!DoomXbandEngineSupported(f))return 0;
    static const uint16_t chain[]={0xd857,0x8ea9,0x9028,0x9395,0x8184,0x854f,0xd61f,0xd5de,0xb9fe};
    for(unsigned i=0;i<sizeof(chain)/sizeof(chain[0]);i++)if(Word(f,0x190+i*2)!=chain[i])return 0;
    return
        !memcmp(f->rom+0x550f,misc,sizeof(misc)) &&
        !memcmp(f->rom+0x55de,misc2,sizeof(misc2)) &&
        !memcmp(f->rom+0x440,ground_stop,sizeof(ground_stop)) &&
        !memcmp(f->rom+0x39fe,bsp,sizeof(bsp)) &&
        !memcmp(f->rom+0x1c1,movement,sizeof(movement)) && !memcmp(f->rom+0x23b,angle,sizeof(angle)) &&
        !memcmp(f->rom+0x5e2c,ceiling,sizeof(ceiling)) && !memcmp(f->rom+0x5d2c,ceiling,sizeof(ceiling)) &&
        !memcmp(f->rom+0x5f86,check_objects,sizeof(check_objects)) &&
        !memcmp(f->rom+0x6889,face,sizeof(face)) && !memcmp(f->rom+0x13c4,acquire,sizeof(acquire)) &&
        !memcmp(f->rom+0x56fc,sound_world,sizeof(sound_world)) && !memcmp(f->rom+0x5786,sound_player,sizeof(sound_player)) &&
        !memcmp(f->rom+0x5779,sound_replace,sizeof(sound_replace)) && !memcmp(f->rom+0x5783,sound_append,sizeof(sound_append));
}
DoomXbandSimulation *DoomXbandSimulationCreate(const SuperFx *source,const DoomXbandEngineState *state,
                                              const DoomXbandPlayerContext *fresh) {
    uint8_t wire[DOOM_XBAND_ENGINE_WIRE_SIZE];
    if(!Supported(source) || !DoomXbandEngineSave(state,wire,sizeof(wire)) || !fresh ||
       fresh->object!=state->players[0].object || fresh->player_weapon[2] || fresh->player_weapon[3] ||
       fresh->hud[2]!=100 || fresh->hud[3])return NULL;
    DoomXbandSimulation *s=calloc(1,sizeof(*s));if(!s)return NULL;
    uint8_t *ram=malloc(65536);if(!ram){free(s);return NULL;}
    for(unsigned i=0;i<65536;i++)ram[i]=superfx_ram_peek(source,(uint16_t)i);
    s->fx=superfx_create(source->rom,source->rom_size,ram,65536);
    if(!s->fx){free(ram);free(s);return NULL;}
    s->state=*state;s->state.local_view=0;
    if(!DoomXbandEngineSwitch(s->fx,&s->state,0) || !DoomXbandLevelRead(s->fx,&s->level))goto fail;
    s->fresh=*fresh;
    s->seed=s->state;s->seed.players[0]=*fresh;
    s->rom_crc=crc32_compute(source->rom,source->rom_size);
    const uint32_t pc[]={0x8184,0xd61f,0x91ef,0x854d,0x8929,0x892c,0xb9fe,0x81c1,0xd5de};
    SuperFxPcHook *const hook[]={Player,Sectors,Damage,DamageReturn,Target,Target,Finished,Movement,SectorFinished};
    for(unsigned i=0;i<sizeof(pc)/sizeof(pc[0]);i++)if(!superfx_set_pc_hook(s->fx,pc[i],hook[i],s))goto fail;
    if(!superfx_set_pc_hook(s->fx,0x8446,GroundStop,s) ||
       !superfx_set_pc_hook(s->fx,0xde2c,ObstructionPlayers,s) ||
       !superfx_set_pc_hook(s->fx,0xdd2c,ObstructionPlayers,s) ||
       !superfx_set_pc_hook(s->fx,0x93c4,EnemyAcquire,s) ||
       !superfx_set_pc_hook(s->fx,0xd6fc,SoundOrigin,s) ||
       !superfx_set_pc_hook(s->fx,0xd786,SoundOrigin,s) ||
       !superfx_set_pc_hook(s->fx,0xd779,SoundStored,s) ||
       !superfx_set_pc_hook(s->fx,0xd783,SoundStored,s))goto fail;
    if((state->pickup_rules&DOOM_XBAND_WEAPONS_STAY) && !superfx_set_pc_hook(s->fx,0xac02,Pickup,s))goto fail;
    if(state->pickup_rules && !superfx_set_pc_hook(s->fx,0xac5e,Pickup,s))goto fail;
    return s;
fail:
    DoomXbandSimulationDestroy(s);return NULL;
}
void DoomXbandSimulationDestroy(DoomXbandSimulation *s) {
    if(!s)return;
    if(s->ceiling_probe){uint8_t *ram=s->ceiling_probe->ram;superfx_destroy(s->ceiling_probe);free(ram);}
    for(unsigned i=0;i<2;i++)if(s->views[i]) {
        uint8_t *ram=s->views[i]->ram;superfx_destroy(s->views[i]);free(ram);
    }
    if(s->fx){uint8_t *ram=s->fx->ram;superfx_destroy(s->fx);free(ram);}
    free(s);
}
int DoomXbandSimulationCommands(DoomXbandSimulation *s,const DoomXbandCommand input[2],unsigned fields) {
    if(!s || !input || !fields || fields>15 || s->fault || s->tick.open ||
       s->state.ticks==UINT64_MAX || s->fields>UINT64_MAX-fields)return 0;
    if(!DoomXbandCommandValid(&input[0]) || !DoomXbandCommandValid(&input[1]) || DoomXbandEngineRoundEnded(&s->state))return 0;
    SuperFx *f=s->fx;superfx_reset(f);s->done=s->players=s->world=s->sector_phase=0;
    /* Both actors see returns on the same field. New pickups made during
     * this update will receive their full 30 seconds starting next tick. */
    if((s->state.pickup_rules&DOOM_XBAND_RESPAWN_ITEMS) && !DoomXbandPickupsAdvance(f,&s->pickups,fields)) {
        s->fault=1;return 0;
    }
    memset(s->sound_owner,0,sizeof(s->sound_owner));s->sound_source=0;
    memcpy(s->command,input,sizeof(s->command));
    for(unsigned i=0;i<2;i++)s->input[i]=input[i].native;
    Put(f,0x1ee,fields);Put(f,0x1f8,(unsigned)(s->fields+fields));
    /* Canonical previous-view values for native world helpers. Neither peer's
     * local render camera may be authoritative input to this task. */
    unsigned object=s->state.players[0].object,angle=Word(f,object+20);
    Put(f,0x22,Word(f,object+8));Put(f,0x24,Word(f,object+12));
    Put(f,0x26,Word(f,object+14)+Word(f,0x30));Put(f,0x28,angle);
    unsigned index=(0x200-((angle>>5)&~1u))&0x7fe;
    Put(f,0x0e,f->rom[0xae4d1+index]|(unsigned)f->rom[0xae4d2+index]<<8);
    Put(f,0x10,f->rom[0xae6d1+index]|(unsigned)f->rom[0xae6d2+index]<<8);
    DoomXbandPrivateStart(f,0xd50f);
    uint64_t limit=f->instruction_count+2000000;
    while(superfx_is_running(f) && f->instruction_count<limit)superfx_sync(f,f->master_clock+4096);
    if(!s->done || s->fault || superfx_is_running(f)){s->fault=1;return 0;}
    /* _RLAnimFace normally runs in a disposable drawing task. Advance its
     * native timers once here for each player so Publish cannot rewind them. */
    unsigned face_done=0;
    if(!superfx_set_pc_hook(f,0xf802,FaceDone,&face_done)){s->fault=1;return 0;}
    for(unsigned actor=0;actor<2;actor++) {
        if(!DoomXbandEngineSwitch(f,&s->state,actor)){s->fault=1;break;}
        superfx_reset(f);face_done=0;superfx_set_reg(f,11,0xf802);
        DoomXbandPrivateStart(f,0xe889);superfx_sync(f,f->master_clock+100000);
        if(!face_done || superfx_is_running(f)){s->fault=1;break;}
    }
    superfx_set_pc_hook(f,0xf802,NULL,NULL);
    if(s->fault || !DoomXbandEngineSwitch(f,&s->state,0)) {
        s->fault=1;return 0;
    }
    f->redirect_pending=false;f->pipeline_pc=0xb9fe;
    f->pipeline=f->rom[0x39fe];superfx_set_reg(f,15,0xb9ff);
    s->fields+=fields;return 1;
}
int DoomXbandSimulationStep(DoomXbandSimulation *s,const DoomXbandTickInput input[2],unsigned fields) {
    if(!input)return 0;
    DoomXbandCommand commands[2]={{0}};
    for(unsigned i=0;i<2;i++)commands[i].native=input[i];
    return DoomXbandSimulationCommands(s,commands,fields);
}
const SuperFx *DoomXbandSimulationCore(const DoomXbandSimulation *s) {return s?s->fx:NULL;}
const DoomXbandEngineState *DoomXbandSimulationState(const DoomXbandSimulation *s) {return s?&s->state:NULL;}
const DoomXbandPickups *DoomXbandSimulationPickups(const DoomXbandSimulation *s) {return s?&s->pickups:NULL;}
uint64_t DoomXbandSimulationFields(const DoomXbandSimulation *s) {return s?s->fields:0;}
static void ViewReady(SuperFx *f,uint32_t pc,void *context) {*(unsigned *)context=1;Stop(f,pc);}
static int PlayerSoundVariant(unsigned effect,unsigned distance) {
    if(distance<254)return (int)effect;
    if(distance>=1024)return -1;
    unsigned band=distance<512?1:2;
    /* Retail quieter sample variants, from doommus.asm. Priority alone does
     * not change APU gain. Switches/chainsaw have no quieter variants, so
     * their player-only sounds remain local to the nearby marine. */
    if(effect==0 || effect==5 || effect==8 || effect==11 || effect==20 || effect==25)return (int)(effect+band);
    if(effect>=28 && effect<=53)return (int)(effect+26*band);
    return -1;
}
static int ViewSounds(DoomXbandSimulation *s,SuperFx *f,unsigned view) {
    unsigned count=Word(f,0x1ec),kept=0;
    if(count>8)return 0;
    unsigned listener=s->state.players[view].object;
    for(unsigned i=0;i<count;i++) {
        unsigned sound=Word(f,0x320+i*2),owner=s->sound_owner[i];
        if(owner && owner!=view+1) {
            unsigned source=s->state.players[owner-1].object;
            int dx=abs((int16_t)Word(f,source+8)-(int16_t)Word(f,listener+8));
            int dy=abs((int16_t)Word(f,source+12)-(int16_t)Word(f,listener+12));
            unsigned distance=(unsigned)(dx>dy?dx:dy);
            int effect=PlayerSoundVariant(sound>>8,distance);
            if(effect<0)continue;
            sound=(unsigned)effect<<8|(distance<254?255:distance<512?208:128);
        }
        Put(f,0x320+kept++*2,sound);
    }
    Put(f,0x1ec,kept);return 1;
}
/* _RLPlayer measures velocity per update. A normal retail walk takes
 * about six fields per update, while the link always advances three.
 * Normalize the two components BEFORE squaring and quantizing, using
 * the retail cap and _RLReadyWeapon's 64-field cosine / folded sine.
 * Do this only in the selected player's disposable display copy. */
static void WalkingWeapon(SuperFx *f,unsigned object) {
    enum { Ready=4, Run=0x8000, SinTable=0xae4d1, CosTable=0xae6d1 };
    if(Word(f,0x1ee)!=3 || Word(f,0x2c) || Word(f,0x52)!=Ready ||
       (Word(f,0x1f0)&Run) || f->rom_size<CosTable+2048)return;
    const unsigned native=Word(f,0x34);
    if(native>=34)return;
    unsigned energy=0;
    for(unsigned a=object+16;a<=object+18;a+=2) {
        int velocity=(int16_t)Word(f,a);
        /* The GSU complements a negative high byte before MULT. */
        unsigned magnitude=(unsigned)(velocity<0 ? ~velocity : velocity);
        unsigned speed=(magnitude*2)>>8;
        energy+=speed*speed;
    }
    unsigned sway=(energy>>3)&~1u;
    if(sway>34)sway=34;
    if(sway<=native)return;
    unsigned phase=(Word(f,0x1f8)&63u)*32;
    const uint8_t *cosine=f->rom+CosTable+phase;
    const uint8_t *sine=f->rom+SinTable+(phase&1023u);
    int cx=(int16_t)(cosine[0]|cosine[1]<<8);
    int sy=(int16_t)(sine[0]|sine[1]<<8);
    /* Only adjust a pose that came from the ready weapon calculation.
     * Fire, switching and raising can leave other offsets in these slots. */
    if((int16_t)Word(f,0x58)!=(cx*(int)native>>16) ||
       (int16_t)Word(f,0x5a)!=(sy*(int)native>>16))return;
    int x=cx*(int)sway>>16, y=sy*(int)sway>>16;
    Put(f,0x34,sway);
    Put(f,0x58,x);Put(f,0x5a,y);
    Put(f,0x1e0,127+x);Put(f,0x1e2,96+y);
}
const SuperFx *DoomXbandSimulationView(DoomXbandSimulation *s,unsigned view,int animated) {
    if(!s || view>1 || s->fault || s->tick.open || superfx_is_running(s->fx))return NULL;
    if(!s->views[view]) {
        uint8_t *ram=malloc(65536);if(!ram)return NULL;
        s->views[view]=superfx_create(s->fx->rom,s->fx->rom_size,ram,65536);
        if(!s->views[view]){free(ram);return NULL;}
    }
    SuperFx *f=s->views[view];superfx_reset(f);memcpy(f->ram,s->fx->ram,65536);
    if(!DoomXbandLevelEnablePlayerDrawing(f) || !DoomXbandPlayerApply(f,&s->state.players[view]))return NULL;
    for(unsigned actor=0;actor<2;actor++) {
        const DoomXbandPlayerContext *p=&s->state.players[actor];
        unsigned joy=p->input[0]|(unsigned)p->input[1]<<8;
        int moving=DoomXbandMarineMoving(joy,(int16_t)(p->input[2]|(unsigned)p->input[3]<<8),
            (int16_t)(p->input[4]|(unsigned)p->input[5]<<8),Word(f,p->object+16)!=0 || Word(f,p->object+18)!=0);
        unsigned frame=DoomXbandMarineFrame(animated,p->player_weapon[2]|p->player_weapon[3],
            p->player_weapon[30]==0,joy,moving,s->state.ticks);
        Byte(f,p->object+23,(uint8_t)frame);
    }
    unsigned done=0;if(!superfx_set_pc_hook(f,0xb9fe,ViewReady,&done))return NULL;
    DoomXbandPrivateStart(f,0xd5de);
    superfx_sync(f,f->master_clock+16384);
    superfx_set_pc_hook(f,0xb9fe,NULL,NULL);
    if(!done || superfx_is_running(f))return NULL;
    if(!ViewSounds(s,f,view))return NULL;
    WalkingWeapon(f,s->state.players[view].object);
    /* Retail's 160-row, 8bpp tile surface starts at $0400. These are local
     * rendering registers, unrelated to the private non-rendering world. */
    f->scmr=0x1f;f->scbr=1;f->cfgr=0xa0;f->clsr=1;
    f->enhancement_mode=kSuperFxEnhancement_PresentationReplay;f->sfr|=0x20;
    return f;
}
static void Write32(uint8_t *p,uint32_t v) {for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i));}
static uint32_t Read32(const uint8_t *p) {return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
int DoomXbandSimulationSave(const DoomXbandSimulation *s,uint8_t *out,size_t capacity) {
    if(!s || !out || capacity<DOOM_XBAND_SIMULATION_WIRE_SIZE || s->fault || s->tick.open ||
       superfx_is_running(s->fx) || s->state.active || s->state.local_view)return 0;
    uint8_t state[DOOM_XBAND_ENGINE_WIRE_SIZE],seed[DOOM_XBAND_ENGINE_WIRE_SIZE];
    if(!DoomXbandEngineSave(&s->state,state,sizeof(state)) || !DoomXbandEngineSave(&s->seed,seed,sizeof(seed)))return 0;
    memset(out,0,32);memcpy(out,"DXSW",4);out[4]=3;
    Write32(out+8,s->rom_crc);Write32(out+12,DOOM_XBAND_SIMULATION_WIRE_SIZE);
    for(unsigned i=0;i<8;i++)out[16+i]=(uint8_t)(s->fields>>(8*i));
    memcpy(out+24,s->sound_owner,sizeof(s->sound_owner));
    memcpy(out+32,state,sizeof(state));memcpy(out+272,seed,sizeof(seed));
    memcpy(out+512,s->fx->ram,65536);
    for(unsigned i=0;i<DOOM_XBAND_PICKUP_SLOTS;i++) {
        const DoomXbandPickupSlot *slot=&s->pickups.slots[i];
        uint8_t *p=out+DOOM_XBAND_SIMULATION_PICKUPS+4*i;
        p[0]=(uint8_t)slot->remaining;p[1]=(uint8_t)(slot->remaining>>8);
        p[2]=slot->sector;p[3]=slot->claims;
    }
    Write32(out+DOOM_XBAND_SIMULATION_CRC,crc32_compute(out,DOOM_XBAND_SIMULATION_CRC));return 1;
}
DoomXbandSimulation *DoomXbandSimulationRestore(const SuperFx *source,const uint8_t *in,size_t size) {
    if(!Supported(source) || !in || size!=DOOM_XBAND_SIMULATION_WIRE_SIZE || memcmp(in,"DXSW",4) ||
       in[4]!=3 || in[5] || in[6] || in[7] || Read32(in+12)!=size ||
       Read32(in+DOOM_XBAND_SIMULATION_CRC)!=crc32_compute(in,DOOM_XBAND_SIMULATION_CRC) ||
        Read32(in+8)!=crc32_compute(source->rom,source->rom_size))return NULL;
    for(unsigned i=24;i<32;i++)if(in[i]>2)return NULL;
    DoomXbandEngineState state,seed;
    if(!DoomXbandEngineLoad(&state,in+32,240) || !DoomXbandEngineLoad(&seed,in+272,240) ||
       state.active || state.local_view || seed.active || seed.local_view || state.mode!=seed.mode ||
        state.frag_limit!=seed.frag_limit || state.pickup_rules!=seed.pickup_rules ||
       state.players[0].object!=seed.players[0].object || state.players[1].object!=seed.players[1].object)return NULL;
    uint64_t fields=0;for(unsigned i=0;i<8;i++)fields|=(uint64_t)in[16+i]<<(8*i);
    if(state.ticks<seed.ticks)return NULL;
    uint64_t ticks=state.ticks-seed.ticks;
    if(fields<ticks || fields/15+(fields%15!=0)>ticks)return NULL;
    if(ticks && ((in[512+0x1f8]|(unsigned)in[512+0x1f9]<<8)!=(fields&0xffff)))return NULL;
    uint8_t *ram=malloc(65536);if(!ram)return NULL;memcpy(ram,in+512,65536);
    SuperFx *temporary=superfx_create(source->rom,source->rom_size,ram,65536);
    if(!temporary){free(ram);return NULL;}
    DoomXbandSimulation *s=DoomXbandSimulationCreate(temporary,&state,&seed.players[0]);
    superfx_destroy(temporary);free(ram);if(!s)return NULL;
    /* RAM and context must describe the same completed selected actor, rather
     * than silently repairing a mismatched packet during Create's capture. */
    for(unsigned i=0;i<DOOM_XBAND_PICKUP_SLOTS;i++) {
        const uint8_t *p=in+DOOM_XBAND_SIMULATION_PICKUPS+4*i;
        s->pickups.slots[i]=(DoomXbandPickupSlot){(uint16_t)(p[0]|(unsigned)p[1]<<8),p[2],p[3]};
    }
    if(memcmp(s->state.players,state.players,sizeof(state.players)) ||
       !DoomXbandPickupsValid(s->fx,&s->pickups,state.pickup_rules)) {
        DoomXbandSimulationDestroy(s);return NULL;
    }
    s->seed=seed;s->fresh=seed.players[0];
    s->fields=fields;
    memcpy(s->sound_owner,in+24,sizeof(s->sound_owner));
    return s;
}
