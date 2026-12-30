#include "doom_xband_runtime.h"
#include "doom_xband_pregame.h"
#include "doom_xband_level.h"
#include "doom_xband_online.h"
#include "doom_xband_sight.h"
#include "doom_xband_controls.h"
#include "doom_xband_settings.h"
#include "doom_rotations.h"
#include "doom_xband_vote.h"
#include "doom_xband_native_bot.h"
#include "doom_xband_bus.h"
#include "doom_xband_simulation.h"
#include "doom_xband_udp.h"
#include "doom_music.h"
#include "doom_input.h"
#include "doom_renderer.h"
#include "mod_runtime.h"
#include "snes_osd.h"
#include "common_cpu_infra.h"
#include "snes/cart.h"
#include "snes/superfx.h"
#include "snes/interp_bridge.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct Runtime {
    SuperFx *fx;
    DoomXbandEngineState state;
    DoomXbandTick tick;
    DoomXbandPlayerContext fresh;
    DoomXbandLevel level;
    uint32_t identity;
    unsigned pending,active,fault,return_fire,map_requested;
    uint16_t pad_override;
    unsigned override_pad;
    DoomXbandSettings options;
    int mirror,unused_faces;
    DoomXbandBus bus;
    DoomXbandSimulation *simulation;
    DoomXbandLink *link;
    DoomXbandUdp *udp;
    unsigned link_status,closed;
    unsigned hud_logged,hud_view,hud_ended;
    uint16_t hud_frags[2];
    unsigned fixed_phase;
    uint64_t published_tick,notice_at,link_began;
    uint64_t sound_forwarded,sound_muted;
    DoomXbandNativeBot bot;
    unsigned bot_enabled,bot_visible,bot_fire;
    unsigned round_logged,round_confirmed;
    uint64_t link_round;
    unsigned rematch_fire,rematch_requested;
    uint8_t *offline_seed;
    unsigned dm_phase,dm_target,dm_view,dm_rounds;
    uint64_t dm_identity;
    unsigned coop_phase,coop_target,coop_view,coop_ending_fields;
    unsigned coop_ending_wait;
    CpuState coop_ending_saved;
    uint64_t coop_identity;
    DoomXbandEngineState coop_previous;
    unsigned coop_test_ammo[2],coop_test_x[2],coop_test_y[2],coop_test_moved[2],coop_test_fired[2],coop_test_logged;
} Runtime;
static Runtime r;
static unsigned object_load_skill;
static void CoopCpu(CpuState *cpu,uint32_t pc);
static void Fault(const char *event);
static unsigned RequestedMode(void) {
    const char *mode=getenv("DOOM_XBAND_MODE");
    return mode && !strcmp(mode,"coop")?DOOM_XBAND_COOPERATIVE:DOOM_XBAND_DEATHMATCH;
}
static void ObjectLoad(CpuState *cpu,uint32_t pc) {
    (void)pc;
    if(r.coop_phase>=5)return;
    if(DoomXbandRuntimeMultiplayer() && !(cpu->P&CPU_P_M) && !cpu->D) {
        object_load_skill=g_snes->ram[0x1e];
        cpu->A=DoomXbandLevelObjectFlags(RequestedMode(),cpu->A);
    }
}
static void SkillLoad(CpuState *cpu,uint32_t pc) {
    (void)pc;
    /* RestoreVars is about to store native SkillLevel at $700000. Override
     * only the multiplayer copy, retaining the player's saved SP settings.
     * The native object loader and monster/damage rules use this same value. */
    if(DoomXbandRuntimeMultiplayer() && RequestedMode()==DOOM_XBAND_COOPERATIVE)
        cpu->A=(uint16_t)DoomXbandPregameDifficulty();
}
static int ArmObjectLoad(void) {
    Cart *cart=g_snes?g_snes->cart:NULL;
    static const uint8_t signature[]={0x89,0x10,0,0xd0,7,0x24,0x1e,0xd0,7,0x4c,0x98,0x3b};
    static const uint8_t exit_read[]={0xaf,0xe8,0x01,0x70,0x10,0x0a};
    static const uint8_t ending[]={0xc2,0x20,0x9c,0x38,0x07,0x22,0xdd,0xff,0x50,0x4c,0xaf,0xfa};
    static const uint8_t skill[]={0x8f,0,0,0x70,0x6b};
    return cart && cart->rom && cart->romSize>=0x200000 &&
        !memcmp(cart->rom+0x1f3a45,signature,sizeof(signature)) &&
        !memcmp(cart->rom+0x1ffaff,exit_read,sizeof(exit_read)) &&
        !memcmp(cart->rom+0x1ffbba,ending,sizeof(ending)) &&
        !memcmp(cart->rom+0x10ff9c,skill,sizeof(skill)) &&
        interp_bridge_add_pre_opcode_hook(0x50ff9c,SkillLoad) &&
        interp_bridge_add_pre_opcode_hook(0x5f3a45,ObjectLoad) &&
        interp_bridge_add_pre_opcode_hook(0x5ffaff,CoopCpu) &&
        interp_bridge_add_pre_opcode_hook(0x5ffbba,CoopCpu);
}
int DoomXbandRuntimeGameplayActive(void){return r.active!=0;}
int DoomXbandRuntimeCampaignComplete(void){return r.coop_phase>=6;}
int DoomXbandRuntimeLinkEnded(void){return r.closed || r.fault || DoomXbandPregameGuestHold();}
/* A normal peer goodbye can take both players back to their room. Keep
 * failures and the cooperative ending on screen for the player to read. */
int DoomXbandRuntimePeerLeft(void){
    return DoomXbandPregamePeerReturned() || (r.closed && !r.fault && r.coop_phase<4);
}
uint32_t DoomXbandRuntimeFilterInput(uint32_t inputs) {
    if(r.coop_phase>=6)return 0;
    if(r.coop_phase==5 && r.coop_ending_fields%120>=60) {
        const char *test=getenv("DOOM_XBAND_TEST_COOP_FINALE"),*hidden=getenv("DOOM_XBAND_NO_UI");
        if(test && !strcmp(test,"1") && hidden && !strcmp(hidden,"1"))inputs|=1u<<8;
    }
    return inputs;
}
int DoomXbandRuntimeMultiplayer(void) {
    if(r.active || r.pending)return 1;
    const char *probe=getenv("DOOM_XBAND_ENGINE_PROBE");
    return probe && !strcmp(probe,"1");
}
static void Setup(SuperFx *fx);
static void Publish(SuperFx *fx);
static void LogState(const char *,const DoomXbandEngineState *,const SuperFx *);
static int CoopLoad(SuperFx *);
static void CoopAdvance(void);
static void DeathmatchAdvance(void);
static int DeathmatchLoad(SuperFx *);
static void DropWorld(void) {
    DoomRendererSetMatchView(NULL);
    DoomInputSetMatchMode(0);
    DoomXbandLinkDestroy(r.link);r.link=NULL;DoomXbandUdpClose(r.udp);r.udp=NULL;
    DoomXbandSimulationDestroy(r.simulation);r.simulation=NULL;
    free(r.offline_seed);r.offline_seed=NULL;
    r.closed=0;
    r.hud_logged=0;
    r.link_round=0;r.round_logged=r.round_confirmed=r.rematch_requested=r.rematch_fire=0;
    r.coop_phase=r.dm_phase=0;
}
static const DoomXbandEngineState *World(void) {return r.link?DoomXbandLinkWorld(r.link):DoomXbandSimulationState(r.simulation);}
static const SuperFx *WorldCore(void) {return r.link?DoomXbandLinkCore(r.link):DoomXbandSimulationCore(r.simulation);}
static int Fixed(void){return r.link || r.simulation;}
static void RoundRestarted(void) {
    unsigned view=r.state.local_view;r.state=*World();r.state.local_view=r.state.active=view;
    r.round_logged=r.round_confirmed=r.rematch_requested=r.rematch_fire=0;
    r.hud_logged=r.fixed_phase=0;r.published_tick=UINT64_MAX;
    if(r.bot_enabled){DoomXbandNativeBotReset(&r.bot,r.identity^0x5842414e);r.bot_visible=r.bot_fire=0;}
    DoomInputCommitMatchCommand();LogState("round-restarted",World(),WorldCore());
}
static unsigned Word(const SuperFx *fx,unsigned p) {
    return superfx_ram_peek(fx,(uint16_t)p)|(unsigned)superfx_ram_peek(fx,(uint16_t)(p+1))<<8;
}
static void Put(SuperFx *fx,unsigned p,unsigned value) {
    for(unsigned i=0;i<2;i++){uint8_t byte=(uint8_t)(value>>(i*8));fx->ram[p+i]=byte;if(fx->ramcl && fx->ramar==p+i)fx->ramdr=byte;}
}
static int LocalViewActive(void) {
    return r.active && !r.fault && !r.closed && r.dm_phase<2 && r.coop_phase<2 && r.state.local_view<2;
}
int DoomXbandRuntimeMirror(void) {
    return LocalViewActive() && r.mirror;
}
int DoomXbandRuntimeFace(DoomXbandFaceSample *out) {
    if(!out || !LocalViewActive() || !r.unused_faces)return 0;
    /* The display GSU cycles through players and can trail the simulation by
     * several fields. Read the local player's completed state directly. */
    const DoomXbandEngineState *world=Fixed()?World():&r.state;
    const SuperFx *fx=Fixed()?WorldCore():r.fx;
    if(!world || !fx || !world->ticks || world->tick_open || world->damage_open)return 0;
    const DoomXbandPlayerContext *p=&world->players[r.state.local_view];
    const uint8_t *weapon=p->player_weapon; /* Starts at $002a. */
    int health=(int16_t)Word(fx,p->object+32);
    *out=(DoomXbandFaceSample){
        r.identity,p->object,health>0?(unsigned)health:0,p->hud[9],
        weapon[22] || weapon[23] || (weapon[12]==0xb8 && weapon[13]==0xe8),
        (p->input[1]&0x40)!=0};
    return 1;
}
int DoomXbandRuntimeHud(DoomXbandHud *out) {
    if(!out || !r.active || r.dm_phase>=2 || !g_snes || !g_snes->ram || !(g_snes->ram[0x2c]&0x40) || DoomNativeMenuActive())return 0;
    const DoomXbandEngineState *state=Fixed()?World():&r.state;
    if(!state || state->mode!=DOOM_XBAND_DEATHMATCH || !state->ticks || state->tick_open || state->damage_open || r.state.local_view>1 ||
       (r.link && DoomXbandLinkStatus(r.link)<DOOM_XBAND_LINK_PLAYING))return 0;
    *out=(DoomXbandHud){r.state.local_view,{state->players[0].frags,state->players[1].frags},DoomXbandEngineRoundEnded(state),
        (r.link?DoomXbandLinkRematchReady(r.link):0)|(r.rematch_requested?1u:0u)};
    /* Automatic native fade/voting replaces the legacy Fire-to-rematch
     * result overlay. Keep FRAG numbers visible until the normal fade. */
    out->round_ended=0;out->rematch_ready=0;
    if(!r.hud_logged || r.hud_view!=out->local_view || r.hud_ended!=out->round_ended || memcmp(r.hud_frags,out->frags,sizeof(out->frags))) {
        FILE *file=fopen("xband-engine-probe.log","a");
        if(file){fprintf(file,"hud-score view=%u you=%u foe=%u tick=%llu round_ended=%u\n",out->local_view,
            out->frags[out->local_view],out->frags[out->local_view^1],(unsigned long long)state->ticks,out->round_ended);fclose(file);}
        r.hud_logged=1;r.hud_view=out->local_view;r.hud_ended=out->round_ended;memcpy(r.hud_frags,out->frags,sizeof(out->frags));
    }
    return 1;
}
static uint32_t Identity(const SuperFx *fx){return Word(fx,0x7c)|(uint32_t)Word(fx,0x7e)<<16;}
static void LogState(const char *event,const DoomXbandEngineState *state,const SuperFx *fx) {
    FILE *f=fopen("xband-engine-probe.log","a");if(!f)return;
    if(!strcmp(event,"native-pair-ready")) {
        fprintf(f,"match-mods mirror=%d unused_faces=%d\n",r.mirror,r.unused_faces);
        fprintf(f,"local-rotations requested=%d active=%d\n",r.options.sprite_rotations,DoomRotationsEnabled());
        fprintf(f,"match-rules mode=%s difficulty=%u frag_limit=%u local_sfx=%d animated_marines=%d item_respawn=%u weapons_stay=%u\n",
            state->mode==DOOM_XBAND_COOPERATIVE?"coop":"deathmatch",
            DoomXbandPregameDifficulty(),state->frag_limit,r.options.sound_effects,r.options.animated_marines,
            !!(state->pickup_rules&DOOM_XBAND_RESPAWN_ITEMS),!!(state->pickup_rules&DOOM_XBAND_WEAPONS_STAY));
    }
    fprintf(f,"%s active=%u fault=%u tick=%llu selected=%u p0=%04x p1=%04x health=%u,%u ammo=%u,%u frags=%u,%u view=%u fields=%llu world_crc=%08x\n",
        event,r.active,r.fault,(unsigned long long)state->ticks,state->active,
        state->players[0].object,state->players[1].object,
        r.active?Word(fx,state->players[0].object+32):0,
        r.active?Word(fx,state->players[1].object+32):0,
        state->players[0].player_weapon[52]|(unsigned)state->players[0].player_weapon[53]<<8,
        state->players[1].player_weapon[52]|(unsigned)state->players[1].player_weapon[53]<<8,
        state->players[0].frags,state->players[1].frags,r.state.local_view,
        (unsigned long long)(r.link?DoomXbandLinkFields(r.link):DoomXbandSimulationFields(r.simulation)),
        r.link?DoomXbandLinkWorldCrc(r.link):0);
    fclose(f);
}
static void Log(const char *event){LogState(event,&r.state,r.fx);}
static void CoopCpu(CpuState *cpu,uint32_t pc) {
    if(pc==0x5ffaff && r.dm_phase==1) {
        LogState("deathmatch-native-fade-complete",World(),WorldCore());
        DoomXbandBusDetach(&r.bus);DoomRendererSetMatchView(NULL);DoomInputSetMatchMode(0);
        if(!DoomXbandPregameRoundVote(r.link,r.dm_view,World()->frag_limit)){Fault("deathmatch-revote-failed");return;}
        r.dm_phase=2;interp_bridge_pre_opcode_redirect(0x5ffaaf);return;
    }
    if(pc==0x5ffaff && r.coop_phase==4 && r.fx && Word(r.fx,0x1e8)==11) {
        /* The shared terminal world is confirmed. Let BOTH retail CPUs run
         * the normal score/episode ending, without multiplayer render hooks
         * copying the final gameplay world over the native ending buffers. */
        LogState("coop-native-ending-consumed",World(),WorldCore());
        DoomXbandBusDetach(&r.bus);DoomInputSetMatchMode(0);r.coop_phase=5;r.coop_ending_fields=0;
    } else if(pc==0x5ffbba && r.coop_phase==5) {
        r.coop_phase=6;LogState("coop-native-ending-complete",World(),WorldCore());
        /* The original red-font overlay provides the completion instructions. */
        snes_osd_push("Campaign complete",1500);
    }
    if(pc==0x5ffbba && r.coop_phase==6) {
        if(r.coop_ending_wait) {
            if(cpu->S!=r.coop_ending_saved.S){Fault("coop-ending-wait-stack-failed");return;}
            const CpuState *saved=&r.coop_ending_saved;
            cpu->A=saved->A;cpu->X=saved->X;cpu->Y=saved->Y;cpu->D=saved->D;cpu->DB=saved->DB;cpu->PB=saved->PB;
            cpu->P=saved->P;cpu->emulation=saved->emulation;cpu->host_return_valid=saved->host_return_valid;cpu_p_to_mirrors(cpu);
        }
        r.coop_ending_saved=*cpu;r.coop_ending_wait=1;
        /* Keep the completed native score state in its vblank wait routine.
         * Do not fall into title/attract/new single-player gameplay. */
        unsigned ret=0xfbb9;
        cpu_write8(cpu,0,cpu->S--,0x5f);cpu_write8(cpu,0,cpu->S--,ret>>8);cpu_write8(cpu,0,cpu->S--,ret);
        cpu->A=cpu->Y=cpu->D=cpu->DB=0;cpu->P&=~(CPU_P_M|CPU_P_X|CPU_P_D);cpu_p_to_mirrors(cpu);
        interp_bridge_pre_opcode_redirect(0x52ff73);
    }
}
static void NoticeFailure(void) {
    const char *message="Multiplayer stopped. Close and start a new match.";
    if(r.closed)message="Other player left. Close and rejoin the lobby.";
    else if(r.link)switch(DoomXbandLinkFailure(r.link)) {
        case DOOM_XBAND_LINK_TIMEOUT:message="Other player not responding. Close and rejoin.";break;
        case DOOM_XBAND_LINK_ROM:message="ROM mismatch. Both players need the same ROM.";break;
        case DOOM_XBAND_LINK_WORLD:message="Level mismatch. Restart on the same map.";break;
        case DOOM_XBAND_LINK_PROTOCOL:message="Build mismatch. Both players need the same build.";break;
        case DOOM_XBAND_LINK_SIMULATION:message="Games went out of sync. Restart the match.";break;
        case DOOM_XBAND_LINK_IO:message="Connection failed. Close and rejoin the lobby.";break;
        default:break;
    }
    snes_osd_push(message,3000);r.notice_at=DoomXbandUdpNow();
}
static void Fault(const char *event){if(!r.fault){r.fault=1;DoomInputSetMatchMode(0);Log(event);NoticeFailure();}}
/* Developer routes use retail SNES linedefs, including its relocated E2M3
 * secret exit. Return the native trigger type; 52 requires walking, not Use. */
static unsigned CoopTestRoutePoint(unsigned level,const char *path,DoomXbandStart *start) {
    if(level==0 && (!path || !*path || !strcmp(path,"normal") || !strcmp(path,"secret") || !strcmp(path,"secret-return"))) {*start=(DoomXbandStart){2944,-4768,0x8000};return 11;}
    if(!path)return 0;
    if(!strcmp(path,"normal") || !strcmp(path,"secret") || !strcmp(path,"secret-return")) {
        if(level==1){*start=(DoomXbandStart){-288,2336,0};return 11;}
        if(level==2){*start=!strncmp(path,"secret",6)?(DoomXbandStart){-1088,-1504,0xc000}:(DoomXbandStart){704,-1728,0xc000};return !strncmp(path,"secret",6)?51:11;}
        if(level==8 && !strcmp(path,"secret-return")){*start=(DoomXbandStart){455,1337,0x6000};return 11;}
    } else if(!strcmp(path,"episode2-secret")) {
        if(level==11){*start=(DoomXbandStart){2144,1776,0x4000};return 51;}
        if(level==17){*start=(DoomXbandStart){2592,-352,0x4000};return 52;}
    } else if(!strcmp(path,"episode3-secret")) {
        if(level==23){*start=(DoomXbandStart){896,3088,0x4000};return 51;}
        if(level==26){*start=(DoomXbandStart){464,-352,0x2d1c};return 52;}
    }
    return 0;
}
static int CoopTestHumanExit(void) {
    const char *human=getenv("DOOM_XBAND_TEST_COOP_HUMAN_EXIT");return human && !strcmp(human,"1");
}
static void CoopInventoryDeparture(const DoomXbandEngineState *state) {
    const DoomXbandPlayerContext *a=&state->players[0],*b=&state->players[1];
    FILE *log=fopen("xband-engine-probe.log","a");if(!log)return;
    fprintf(log,"coop-inventory-departure level=%u health=%u,%u bullets=%u,%u armor=%u,%u\n",g_snes->ram[0x6d1],
        a->hud[2]|(unsigned)a->hud[3]<<8,b->hud[2]|(unsigned)b->hud[3]<<8,
        a->player_weapon[52]|(unsigned)a->player_weapon[53]<<8,b->player_weapon[52]|(unsigned)b->player_weapon[53]<<8,
        a->hud[4]|(unsigned)a->hud[5]<<8,b->hud[4]|(unsigned)b->hud[5]<<8);fclose(log);
}
static void DeathmatchAdvance(void) {
    if(r.fault || r.closed)return;
    if(r.dm_phase==4) {
        if(r.link && DoomXbandLinkIdentity(r.link)!=r.dm_identity)return;
        r.identity=Identity(WorldCore());r.state.local_view=r.dm_view;
        r.dm_phase=0;RoundRestarted();DoomInputSetMatchMode(1);DoomXbandPregamePlaying();
        LogState("deathmatch-level-playing",World(),WorldCore());return;
    }
    if(r.dm_phase==2) {
        unsigned target;
        if(!DoomXbandPregameRoundSelection(&target))return;
        if(r.link) {
            unsigned agreed;
            if(!DoomXbandLinkRequestLevelChange(r.link,target)){Fault("deathmatch-map-request-failed");return;}
            if(!DoomXbandLinkLevelChangeReady(r.link,&agreed,&r.dm_identity))return;
            if(agreed!=target){Fault("deathmatch-map-disagreement");return;}
        }
        r.dm_target=target;r.dm_phase=3;DoomXbandPregameRoundRelease();
        LogState("deathmatch-level-loading",World(),WorldCore());return;
    }
    if(r.dm_phase)return;
    const DoomXbandEngineState *state=World();
    if(!state || state->mode!=DOOM_XBAND_DEATHMATCH || !DoomXbandEngineRoundEnded(state) ||
       (r.link && !DoomXbandLinkRoundConfirmed(r.link)))return;
    r.dm_view=r.state.local_view;r.dm_phase=1;
    LogState("deathmatch-native-fade-start",state,WorldCore());
}
static int DeathmatchLoad(SuperFx *fx) {
    DoomXbandLevel level;DoomXbandPlayerContext fresh,other;DoomXbandEngineState next;
    unsigned removed,expected,allocated;
    if(!DoomXbandLevelRead(fx,&level) || level.deathmatch_count<2 ||
       !DoomXbandLevelFreshCoopPlayer(fx,&fresh) ||
       !DoomXbandLevelMultiplayerAudit(fx,object_load_skill,DOOM_XBAND_DEATHMATCH,&expected,&allocated) || expected!=allocated ||
       !DoomXbandLevelDeathmatch(fx,&removed) || !DoomXbandLevelDeathmatchKeys(fx,&fresh))return 0;
    unsigned first=0,second=1;
    while(first<level.deathmatch_count && !DoomXbandLevelPlacePlayer(fx,&level.deathmatch[first],&fresh))first++;
    if(first==level.deathmatch_count)return 0;
    second=(first+1)%level.deathmatch_count;
    unsigned tried=0;
    while(tried<level.deathmatch_count && !DoomXbandLevelAddPlayer(fx,&level.deathmatch[second],&other)){second=(second+1)%level.deathmatch_count;tried++;}
    if(tried==level.deathmatch_count || !DoomXbandEngineInit(&next,&fresh,&other,0))return 0;
    next.frag_limit=DoomXbandPregameFragLimit();
    next.pickup_rules=r.state.pickup_rules;
    if(!DoomXbandLevelEnablePlayerDrawing(fx))return 0;
    DoomXbandSimulation *simulation=NULL;
    if(!r.link || !r.dm_view) {
        simulation=DoomXbandSimulationCreate(fx,&next,&fresh);if(!simulation)return 0;
    }
    if(r.link) {
        int staged=r.dm_view?DoomXbandLinkStageGuestLevel(r.link,fx):DoomXbandLinkStageHostLevel(r.link,simulation);
        if(!staged){DoomXbandSimulationDestroy(simulation);return 0;}
    } else {DoomXbandSimulationDestroy(r.simulation);r.simulation=simulation;}
    r.state=next;r.state.local_view=r.dm_view;r.fresh=fresh;r.level=level;
    if(!DoomXbandBusAttach(&r.bus,fx,&r.state))return 0;
    free(r.offline_seed);r.offline_seed=NULL;
    r.published_tick=UINT64_MAX;r.dm_phase=4;r.dm_rounds++;
    LogState("deathmatch-level-staged",&next,fx);return 1;
}
static void CoopAdvance(void) {
    if(r.coop_phase>=4)return;
    if(r.coop_phase==3) {
        if(r.link && DoomXbandLinkIdentity(r.link)!=r.coop_identity)return;
        r.identity=Identity(WorldCore());r.state.local_view=r.coop_view;
        r.coop_phase=0;RoundRestarted();
        LogState("coop-level-playing",World(),WorldCore());
        snes_osd_push("Cooperative level ready",2000);return;
    }
    if(r.coop_phase==2)return;
    const DoomXbandEngineState *state=World();
    if(!state || state->mode!=DOOM_XBAND_COOPERATIVE || !DoomXbandEngineRoundEnded(state) ||
       (r.link && !DoomXbandLinkRoundConfirmed(r.link)))return;
    if(!r.coop_phase) {
        unsigned code=11;
        for(unsigned actor=0;actor<2;actor++) {
            unsigned value=state->players[actor].hud[24];
            if(!value || (value&0x80))continue; /* No exit, or this actor died. */
            if(value==51)code=51;
            else if(value!=11 && value!=52){Fault("coop-invalid-campaign-exit");return;}
        }
        unsigned next=0;int result=DoomXbandLevelCoopNext(g_snes->ram[0x6d1],code,&next);
        if(!result){Fault("coop-invalid-next-level");return;}
        if(result==2){r.coop_phase=4;LogState("coop-campaign-complete",state,WorldCore());snes_osd_push("Cooperative campaign complete",10000);return;}
        r.coop_target=next;r.coop_view=r.state.local_view;r.coop_phase=1;
        if(r.link && !DoomXbandLinkRequestLevelChange(r.link,next)){Fault("coop-next-level-request-failed");return;}
    }
    if(r.link) {
        unsigned target;
        if(!DoomXbandLinkLevelChangeReady(r.link,&target,&r.coop_identity))return;
        if(target!=r.coop_target){Fault("coop-next-level-disagreement");return;}
    }
    r.coop_previous=*state;r.coop_phase=2;
    CoopInventoryDeparture(state);
    LogState("coop-level-loading",state,WorldCore());
    snes_osd_push("Loading the next cooperative level...",3000);
}
static int CoopLoadFailed(SuperFx *fx,const char *step) {
    FILE *log=fopen("xband-engine-probe.log","a");
    if(log) {
        fprintf(log,"coop-load-failed step=%s hud_health=%u body_health=%u allocated=%u previous_weapons=%u,%u previous_arms=%u,%u previous_dead=%u,%u\n",
            step,Word(fx,0x1d2),Word(fx,Word(fx,0x18c)+32),Word(fx,0x172),
            r.coop_previous.players[0].hud[12]|(unsigned)r.coop_previous.players[0].hud[13]<<8,
            r.coop_previous.players[1].hud[12]|(unsigned)r.coop_previous.players[1].hud[13]<<8,
            r.coop_previous.players[0].hud[9],r.coop_previous.players[1].hud[9],
            r.coop_previous.players[0].player_weapon[2]|(unsigned)r.coop_previous.players[0].player_weapon[3]<<8,
            r.coop_previous.players[1].player_weapon[2]|(unsigned)r.coop_previous.players[1].player_weapon[3]<<8);fclose(log);
    }
    uint8_t wire[DOOM_XBAND_ENGINE_WIRE_SIZE];
    if(DoomXbandEngineSave(&r.coop_previous,wire,sizeof(wire))) {
        FILE *file=fopen("xband-coop-load-previous.bin","wb");if(file){fwrite(wire,1,sizeof(wire),file);fclose(file);}
    }
    FILE *file=fopen("xband-coop-load-failure.sram.bin","wb");if(file){fwrite(fx->ram,1,65536,file);fclose(file);}
    return 0;
}
static int CoopLoad(SuperFx *fx) {
    DoomXbandLevel level;DoomXbandPlayerContext fresh,other;DoomXbandEngineState next;
    unsigned expected=0,allocated=0;
    if(!DoomXbandLevelRead(fx,&level))return CoopLoadFailed(fx,"read-level");
    if(!DoomXbandLevelFreshCoopPlayer(fx,&fresh))return CoopLoadFailed(fx,"capture-fresh-player");
    if(!DoomXbandLevelMultiplayerAudit(fx,object_load_skill,DOOM_XBAND_COOPERATIVE,&expected,&allocated) || expected!=allocated)
        return CoopLoadFailed(fx,"multiplayer-objects");
    if(!DoomXbandLevelAddCoopPlayer(fx,&level,&other))return CoopLoadFailed(fx,"add-player");
    /* Bounded developer route: exercise successive native Use exits, including
     * Toxin Refinery's secret switch. Ordinary sessions retain authored starts.
     * These are the original map coordinates, not synthetic ExitLevel writes. */
    const char *path=getenv("DOOM_XBAND_TEST_COOP_PATH");
    if(path && *path) {
        const char *test=getenv("DOOM_XBAND_TEST_COOP_TRANSITION"),*hidden=getenv("DOOM_XBAND_NO_UI"),*scene=getenv("DOOM_XBAND_TEST_EXIT_SCENE");
        if(!test || strcmp(test,"1") || !hidden || strcmp(hidden,"1") || !scene || strcmp(scene,"1"))return CoopLoadFailed(fx,"invalid-test-route");
        DoomXbandStart start={0};unsigned place=CoopTestRoutePoint(r.coop_target,path,&start);
        const DoomXbandPlayerContext *test_player=CoopTestHumanExit()?&fresh:&other;
        if(place && (!DoomXbandPlayerApply(fx,test_player) || !DoomXbandLevelPlacePlayer(fx,&start,test_player) || !DoomXbandPlayerApply(fx,&fresh)))
            return CoopLoadFailed(fx,"place-test-route");
    }
    if(!DoomXbandEngineInit(&next,&fresh,&other,0))return CoopLoadFailed(fx,"init-state");
    next.mode=DOOM_XBAND_COOPERATIVE;
    next.pickup_rules=r.coop_previous.pickup_rules;
    if(!DoomXbandLevelCarryCoopInventory(fx,&next,&r.coop_previous))return CoopLoadFailed(fx,"carry-inventory");
    if(path && !strcmp(path,"episode2-secret") && r.coop_target==17) {
        /* Explicit developer preparation for the retail yellow-key exit door.
         * The native Use/movement routines still have to open/cross it. */
        next.players[0].hud[8]=next.players[1].hud[8]=4;
        if(!DoomXbandPlayerApply(fx,&next.players[next.active]))return CoopLoadFailed(fx,"test-exit-key");
        FILE *test_log=fopen("xband-engine-probe.log","a");
        if(test_log){fputs("coop-test-exit-key level=17 keys=4,4\n",test_log);fclose(test_log);}
    }
    if(!DoomXbandLevelEnablePlayerDrawing(fx))return CoopLoadFailed(fx,"player-drawing");
    DoomXbandSimulation *simulation=NULL;
    if(!r.link || !r.coop_view) {
        simulation=DoomXbandSimulationCreate(fx,&next,&fresh);if(!simulation)return CoopLoadFailed(fx,"simulation");
    }
    if(r.link) {
        int staged=r.coop_view?DoomXbandLinkStageGuestLevel(r.link,fx):DoomXbandLinkStageHostLevel(r.link,simulation);
        if(!staged){DoomXbandSimulationDestroy(simulation);return CoopLoadFailed(fx,"network-stage");}
    } else {
        DoomXbandSimulationDestroy(r.simulation);r.simulation=simulation;
    }
    DoomXbandBusDetach(&r.bus);r.state=next;r.state.local_view=r.coop_view;
    if(!DoomXbandBusAttach(&r.bus,fx,&r.state))return CoopLoadFailed(fx,"bus-attach");
    r.level=level;r.fresh=fresh;r.coop_phase=3;r.published_tick=UINT64_MAX;
    free(r.offline_seed);r.offline_seed=NULL;
    FILE *log=fopen("xband-engine-probe.log","a");
    if(log) {
        fprintf(log,"coop-level-staged level=%u expected=%u allocated=%u health=%u,%u bullets=%u,%u armor=%u,%u keys=%u,%u\n",r.coop_target,expected,allocated,
            next.players[0].hud[2]|(unsigned)next.players[0].hud[3]<<8,next.players[1].hud[2]|(unsigned)next.players[1].hud[3]<<8,
            next.players[0].player_weapon[52]|(unsigned)next.players[0].player_weapon[53]<<8,
            next.players[1].player_weapon[52]|(unsigned)next.players[1].player_weapon[53]<<8,
            next.players[0].hud[4]|(unsigned)next.players[0].hud[5]<<8,next.players[1].hud[4]|(unsigned)next.players[1].hud[5]<<8,
            next.players[0].hud[8],next.players[1].hud[8]);fclose(log);
    }
    return 1;
}
static int CoopFinaleScene(SuperFx *fx) {
    const char *enabled=getenv("DOOM_XBAND_TEST_COOP_FINALE");
    if(!enabled || strcmp(enabled,"1"))return 1;
    const char *hidden=getenv("DOOM_XBAND_NO_UI");
    if(r.state.mode!=DOOM_XBAND_COOPERATIVE || !hidden || strcmp(hidden,"1") || g_snes->ram[0x6d1]!=25)return 0;
    unsigned actor=r.state.active,boss=0;
    for(unsigned p=0x5a8e;p<0x6966;p+=38)if(Word(fx,p)!=65535 && superfx_ram_peek(fx,p+5)==14 && Word(fx,p+32)){boss=p;break;}
    if(!boss || !DoomXbandEngineSwitch(fx,&r.state,0))return 0;
    DoomXbandPlayerContext selected;if(!DoomXbandPlayerCapture(fx,&selected))return 0;
    static const int offsets[][3]={{-160,0,0},{160,0,0x8000},{0,-160,0x4000},{0,160,0xc000}};
    unsigned placed=0;
    for(unsigned n=0;n<4;n++) {
        DoomXbandStart start={(int16_t)(Word(fx,boss+8)+offsets[n][0]),(int16_t)(Word(fx,boss+12)+offsets[n][1]),(uint16_t)offsets[n][2]};
        unsigned sector;
        if(DoomXbandLevelSector(fx,start.x,start.y,&sector) && sector==superfx_ram_peek(fx,boss+22) && DoomXbandLevelPlacePlayer(fx,&start,&selected)){placed=1;break;}
    }
    if(!placed || !DoomXbandEngineSwitch(fx,&r.state,actor))return 0;
    /* The test supplies a weakened boss, not an exit command. A real native
     * pistol hit must kill it and run _RLMASpiderDemonDie to end Dis. */
    Put(fx,boss+32,1);Log("coop-finale-test-ready");return 1;
}
static void Player(SuperFx *fx,uint32_t pc,void *context) {
    (void)pc;(void)context;
    if(r.coop_phase>=5)return;
    if(r.fault)return;
    if(r.dm_phase) {
        if(r.dm_phase==3 && g_snes->ram[0x6d1]==r.dm_target && !fx->ramcl) {
            if(!DeathmatchLoad(fx))Fault("deathmatch-next-level-setup-failed");
        }
        if(r.dm_phase==1)Publish(fx);else superfx_hook_redirect(fx,0xd5de);
        return;
    }
    if(r.coop_phase==2) {
        if(g_snes->ram[0x6d1]==r.coop_target) {
            if(!fx->ramcl && !CoopLoad(fx))Fault("coop-next-level-setup-failed");
            superfx_hook_redirect(fx,0xd5de);return;
        }
        Publish(fx);return;
    }
    if(r.coop_phase==3){superfx_hook_redirect(fx,0xd5de);return;}
    if(r.active && (Identity(fx)!=r.identity ||
       superfx_ram_peek(fx,r.state.players[0].object+5)!=0 ||
       superfx_ram_peek(fx,r.state.players[1].object+5)!=0)) {
        DoomXbandBusDetach(&r.bus);
        DropWorld();r.fixed_phase=0;
        r.active=0;r.pending=0;r.tick=(DoomXbandTick){0};
    }
    if(!r.active){r.pending=1;Setup(fx);if(!r.active)return;}
    if(Fixed()){Publish(fx);return;}
    if(r.tick.open) {
        if(r.tick.actor!=1 || r.state.active!=1)Fault("bad-second-player-entry");
        return;
    }
    if(!DoomXbandEngineScoreDeaths(fx,&r.state)){Fault("death-score-failed");return;}
    for(unsigned actor=0;actor<2;actor++)if(r.state.scored_dead&(1u<<actor)) {
        if(DoomXbandLevelRespawnDeathmatch(fx,&r.state,actor,&r.level,&r.fresh))Log(actor?"respawn-player-one":"respawn-player-zero");
    }
    unsigned local=r.state.local_view,remote=local^1;
    const uint8_t *last=r.state.players[remote].input,*hud=r.state.players[remote].hud;
    DoomXbandTickInput previous={(uint16_t)(last[0]|(unsigned)last[1]<<8),(uint16_t)(last[2]|(unsigned)last[3]<<8),
        (uint16_t)(last[4]|(unsigned)last[5]<<8),(uint16_t)(last[6]|(unsigned)last[7]<<8)};
    DoomXbandTickInput input[2]={{(uint16_t)Word(fx,0x1f0),(uint16_t)Word(fx,0x1f2),
        (uint16_t)Word(fx,0x1f4),(uint16_t)Word(fx,0x1f6)},{0,0,0,0}};
    if(!DoomXbandBusSample(&r.bus,&input[local])){Fault("local-input-sample-failed");return;}
    /* Read the authoritative frame input after the host has combined keyboard,
     * gamepad buttons and axes. The keyboard callback sees only one source. */
    uint16_t runner_pad=r.override_pad?r.pad_override:(g_snes?g_snes->input2_currentState:0);
    input[remote]=DoomXbandPadConvert(DoomXbandPadRaw(runner_pad),&previous,
        (uint16_t)(hud[12]|(unsigned)hud[13]<<8));
    if(r.return_fire) {
        input[remote].joy=0x4000;
        input[remote].weapon_built=(uint16_t)(hud[12]|(unsigned)hud[13]<<8);
    }
    /* If every start is blocked, wait with no action input rather than letting
     * the retail dead-player shortcut restart the entire level. */
    for(unsigned actor=0;actor<2;actor++)if(r.state.scored_dead&(1u<<actor))
        input[actor]=(DoomXbandTickInput){0};
    /* Default passive actor or deterministic return-fire probe; not the bot. */
    if(!DoomXbandTickBegin(fx,&r.state,&r.tick,input))Fault("tick-begin-failed");
}
static void Sectors(SuperFx *fx,uint32_t pc,void *context) {
    (void)pc;(void)context;if(!r.active || r.fault || r.coop_phase>=5 || r.dm_phase>=2)return;
    int next=DoomXbandTickNext(fx,&r.state,&r.tick);
    if(next==1)superfx_hook_redirect(fx,0x8184);
    else if(next!=2)Fault("tick-next-failed");
    else {
        for(unsigned actor=0;actor<2;actor++) {
            const DoomXbandPlayerContext *p=&r.state.players[actor];
            unsigned joy=p->input[0]|(unsigned)p->input[1]<<8;
            int moving=DoomXbandMarineMoving(joy,(int16_t)(p->input[2]|(unsigned)p->input[3]<<8),
                (int16_t)(p->input[4]|(unsigned)p->input[5]<<8),Word(fx,p->object+16)!=0 || Word(fx,p->object+18)!=0);
            unsigned frame=DoomXbandMarineFrame(r.options.animated_marines,
                p->player_weapon[2]|p->player_weapon[3],p->player_weapon[30]==0,joy,
                moving,r.state.ticks);
            unsigned address=p->object+23;fx->ram[address]=(uint8_t)frame;
            if(fx->ramcl && fx->ramar==address)fx->ramdr=(uint8_t)frame;
        }
        if(r.state.ticks%120==0)Log("native-pair-tick");
    }
}
static void Damage(SuperFx *fx,uint32_t pc,void *context) {
    (void)pc;(void)context;if(!r.active || r.fault || r.coop_phase>=5 || r.dm_phase>=2)return;
    unsigned victim=superfx_reg(fx,13);
    if(victim!=r.state.players[0].object && victim!=r.state.players[1].object)return;
    if(!DoomXbandEngineBeginDamage(fx,&r.state,victim))Fault("damage-enter-failed");
}
static void DamageReturn(SuperFx *fx,uint32_t pc,void *context) {
    (void)pc;(void)context;
    if(r.active && !r.fault && r.state.damage_open && !DoomXbandEngineEndDamage(fx,&r.state))
        Fault("damage-return-failed");
}
static void Weapons(SuperFx *fx,uint32_t pc,void *context) {
    (void)pc;(void)context;if(!r.active || r.fault || !r.tick.open)return;
    const uint8_t *input=r.state.players[r.state.active].input;
    unsigned mismatch=0;
    for(unsigned i=0;i<8;i++)if(superfx_ram_peek(fx,(uint16_t)(0x1f0+i))!=input[i])mismatch=1;
    if(mismatch)Log(r.state.active?"second-actor-input-replaced":"first-actor-input-replaced");
    for(unsigned i=0;i<8;i++) {
        unsigned p=0x1f0+i;fx->ram[p]=input[i];
        if(fx->ramcl && fx->ramar==p)fx->ramdr=input[i];
    }
}
static void Target(SuperFx *fx,uint32_t pc,void *context) {
    (void)context;
    if(!r.active || r.fault || r.coop_phase>=5 || r.dm_phase>=2)return;
    DoomXbandTargets target;
    unsigned actor=r.state.active;
    unsigned flags=pc==0x8929?0xa0:superfx_reg(fx,13);
    if(!DoomXbandTargetsBuild(fx,r.state.players[actor].object,flags,&target)) {
        Fault("private-target-failed");return;
    }
    for(unsigned i=0;i<sizeof(target.list);i++) {
        unsigned a=0x7180+i;fx->ram[a]=target.list[i];
        if(fx->ramcl && fx->ramar==a)fx->ramdr=target.list[i];
    }
    for(unsigned i=0;i<sizeof(target.objects);i++) {
        unsigned a=0x9a30+i;fx->ram[a]=target.objects[i];
        if(fx->ramcl && fx->ramar==a)fx->ramdr=target.objects[i];
    }
    superfx_hook_redirect(fx,superfx_reg(fx,11));
}
static void Publish(SuperFx *fx) {
    unsigned view=r.state.local_view;
    const DoomXbandEngineState *state=World();
    if(!state){superfx_hook_redirect(fx,0xd5de);return;}
    const SuperFx *picture=r.link?DoomXbandLinkView(r.link,r.options.animated_marines):
        DoomXbandSimulationView(r.simulation,view,r.options.animated_marines);
    if(!picture){Fault("fixed-view-failed");return;}
    DoomXbandPublishView(fx,picture);
    /* RLNumSounds is consumed by the retail CPU/APU transfer. Keep the
     * authoritative world's sound list intact; mute only this local render
     * copy. A repeated presentation of the same world must not replay it. */
    if(r.published_tick!=state->ticks) {
        unsigned count=Word(fx,0x1ec);
        if(r.options.sound_effects)r.sound_forwarded+=count;else r.sound_muted+=count;
    }
    if(!r.options.sound_effects || r.published_tick==state->ticks)Put(fx,0x1ec,0);
    r.published_tick=state->ticks;r.state=*state;
    r.state.active=r.state.local_view=view;
    if(!DoomXbandEngineSwitch(fx,&r.state,view)){Fault("fixed-view-context-failed");return;}
    /* A positive ExitLevel belongs to the shared round result. Never let the
     * single-player CPU consume it and load a new map on just one machine. */
    Put(fx,0x1e8,r.dm_phase==1?11:r.coop_phase==2?(r.coop_target<<8)|0x52:r.coop_phase==4?11:0);
    superfx_hook_redirect(fx,0xd5de);
}
static void FixedMisc(SuperFx *fx,uint32_t pc,void *context) {
    (void)pc;(void)context;if(!Fixed())return;
    if(r.coop_phase>=5)return;
    if(r.dm_phase>=2){
        if(r.dm_phase==3 && g_snes->ram[0x6d1]==r.dm_target)return;
        superfx_hook_redirect(fx,0xd5de);return;
    }
    if(r.fault){superfx_hook_redirect(fx,0xd5de);return;}
    if(r.coop_phase==3){superfx_hook_redirect(fx,0xd5de);return;}
    if(r.coop_phase==2 && g_snes->ram[0x6d1]==r.coop_target)return;
    if(Identity(fx)!=r.identity) {
        DoomXbandBusDetach(&r.bus);DropWorld();
        r.active=r.pending=r.fixed_phase=0;r.tick=(DoomXbandTick){0};return;
    }
    Publish(fx);
}
static void FixedAdvance(void) {
    if(!Fixed() || r.fault || r.closed || (!r.link && DoomNativeMenuActive()))return;
    if(r.dm_phase){DeathmatchAdvance();return;}
    if(r.coop_phase){CoopAdvance();if(r.coop_phase)return;}
    if(r.link && DoomXbandLinkStatus(r.link)!=DOOM_XBAND_LINK_PLAYING)return;
    const DoomXbandEngineState *state=World();
    if(DoomXbandEngineRoundEnded(state)) {
        if(state->mode==DOOM_XBAND_COOPERATIVE){CoopAdvance();return;}
        DeathmatchAdvance();
        return;
    }
    /* Result-screen buttons use every host input poll, rather than the
     * slower three-field world cadence, so a short Fire press is retained. */
    if(++r.fixed_phase<3)return;
    r.fixed_phase=0;
    uint64_t before=state->ticks;
    DoomXbandTickInput inputs[2]={{0}};unsigned local=r.state.local_view;
    for(unsigned actor=0;actor<2;actor++) {
        if(r.link && actor!=local)continue;
        const uint8_t *p=state->players[actor].input,*hud=state->players[actor].hud;
        DoomXbandTickInput previous={(uint16_t)(p[0]|(unsigned)p[1]<<8),(uint16_t)(p[2]|(unsigned)p[3]<<8),
            (uint16_t)(p[4]|(unsigned)p[5]<<8),(uint16_t)(p[6]|(unsigned)p[7]<<8)};
        uint16_t pad=actor==local?g_snes->input1_currentState:g_snes->input2_currentState;
        if(actor!=local && r.override_pad)pad=r.pad_override;
        inputs[actor]=DoomXbandPadConvert(DoomXbandPadRaw(pad),&previous,(uint16_t)(hud[12]|(unsigned)hud[13]<<8));
        if(actor!=local && r.return_fire)inputs[actor].joy=0x4000;
    }
    DoomInputMatchCommand modern;DoomInputPeekMatchCommand(&modern);
    DoomXbandCommand commands[2]={{0}};
    for(unsigned actor=0;actor<2;actor++)commands[actor].native=inputs[actor];
    commands[local].yaw=modern.yaw;commands[local].weapon=modern.weapon;
    commands[local].flags=modern.modern?DOOM_XBAND_COMMAND_MODERN:0;
    const char *dm_test=getenv("DOOM_XBAND_TEST_DM_ROUND");
    if(dm_test && !strcmp(dm_test,"1") && state->mode==DOOM_XBAND_DEATHMATCH && !r.dm_rounds) {
        const char *hidden=getenv("DOOM_XBAND_NO_UI"),*scene=getenv("DOOM_XBAND_TEST_EXIT_SCENE");
        if(hidden && !strcmp(hidden,"1") && scene && !strcmp(scene,"1") && (!r.link || local==1))commands[1].native.joy|=0x80;
    }
    const char *dm_frag=getenv("DOOM_XBAND_TEST_DM_FRAG");
    if(dm_frag && !strcmp(dm_frag,"1") && state->mode==DOOM_XBAND_DEATHMATCH && !r.dm_rounds) {
        const char *hidden=getenv("DOOM_XBAND_NO_UI"),*scene=getenv("DOOM_XBAND_TEST_MUTUAL_VIEW");
        if(hidden && !strcmp(hidden,"1") && scene && !strcmp(scene,"1") && (!r.link || local==0))commands[0].native.joy|=0x4000;
    }
    const char *finale_test=state->mode==DOOM_XBAND_COOPERATIVE?getenv("DOOM_XBAND_TEST_COOP_FINALE"):NULL;
    if(finale_test && !strcmp(finale_test,"1") && g_snes->ram[0x6d1]==25 && (!r.link || local==0)) {
        const char *hidden=getenv("DOOM_XBAND_NO_UI");
        if(hidden && !strcmp(hidden,"1"))commands[0].native.joy|=0x4000;
    }
    const char *transition_test=state->mode==DOOM_XBAND_COOPERATIVE?getenv("DOOM_XBAND_TEST_COOP_TRANSITION"):NULL;
    const char *post_test=transition_test?getenv("DOOM_XBAND_TEST_COOP_ACTIONS"):NULL;
    const char *test_no_ui=transition_test?getenv("DOOM_XBAND_NO_UI"):NULL;
    const char *test_exit=transition_test?getenv("DOOM_XBAND_TEST_EXIT_SCENE"):NULL;
    unsigned test_controls=state->mode==DOOM_XBAND_COOPERATIVE && transition_test && !strcmp(transition_test,"1") &&
        test_no_ui && !strcmp(test_no_ui,"1") && test_exit && !strcmp(test_exit,"1");
    const char *test_path=test_controls?getenv("DOOM_XBAND_TEST_COOP_PATH"):NULL;
    DoomXbandStart test_start;unsigned trigger=test_controls?CoopTestRoutePoint(g_snes->ram[0x6d1],test_path,&test_start):0;
    unsigned test_actor=test_controls && CoopTestHumanExit()?0:1;
    if(trigger && (!r.link || local==test_actor)) {
        if(trigger==52){commands[test_actor].native.mouse_y=1920;if(before%12==0)commands[test_actor].native.joy|=0x80;}
        else commands[test_actor].native.joy|=0x80;
    }
    if(test_controls && g_snes->ram[0x6d1]==1 && post_test && !strcmp(post_test,"1")) {
        for(unsigned actor=0;actor<2;actor++)if(!r.link || local==actor) {
            if(before>=30 && before<45)commands[actor].native.mouse_y=1920;
            if(before>=60 && before<110)commands[actor].native.joy|=0x4000;
        }
    }
    if(r.link) {
        if(DoomNativeMenuActive())commands[local]=(DoomXbandCommand){0};
        int queued=DoomXbandLinkCommand(r.link,&commands[local]);
        if(queued==2)DoomInputCommitMatchCommand();
        if(queued<0 || DoomXbandLinkAdvance(r.link)<0){Fault("network-world-failed");return;}
    } else {
        if(r.bot_enabled) {
            if(!r.bot.ticks) {
                const char *path=getenv("DOOM_XBAND_BOT_SNAPSHOT");
                if(path && *path) {
                    uint8_t *wire=malloc(DOOM_XBAND_SIMULATION_WIRE_SIZE);
                    if(wire && DoomXbandSimulationSave(r.simulation,wire,DOOM_XBAND_SIMULATION_WIRE_SIZE)) {
                        FILE *f=fopen(path,"wb");if(f){fwrite(wire,1,DOOM_XBAND_SIMULATION_WIRE_SIZE,f);fclose(f);}
                    }
                    free(wire);
                }
            }
            if(!DoomXbandNativeBotThink(&r.bot,WorldCore(),state,&r.level,
                    DoomXbandSimulationPickups(r.simulation),local^1,&commands[local^1])){Fault("native-bot-failed");return;}
            r.bot_visible+=r.bot.visible;r.bot_fire+=r.bot.fired;
        }
        if(!DoomXbandSimulationCommands(r.simulation,commands,3)){Fault("fixed-world-failed");return;}
        DoomInputCommitMatchCommand();
    }
    if(World()->ticks!=before) {
        /* Render from each completed fixed tick, rather than waiting for
         * retail's three-strip CPU/GSU display handshake. Co-op and DM share
         * this path; movement, collisions and network commands stay native. */
        const SuperFx *view=r.link?DoomXbandLinkView(r.link,r.options.animated_marines):
            DoomXbandSimulationView(r.simulation,local,r.options.animated_marines);
        if(!view){Fault("fixed-presentation-failed");return;}
        DoomRendererSetMatchView(view);
    }
    if(World()->ticks!=before && World()->ticks%120==0) {
        LogState("fixed-world-tick",World(),WorldCore());
    }
    if(World()->ticks!=before && test_controls && g_snes->ram[0x6d1]==1 && post_test && !strcmp(post_test,"1")) {
        const DoomXbandEngineState *live=World();const SuperFx *core=WorldCore();
        for(unsigned actor=0;actor<2;actor++) {
            const DoomXbandPlayerContext *player=&live->players[actor];
            unsigned x=Word(core,player->object+8),y=Word(core,player->object+12);
            unsigned ammo=player->player_weapon[52]|(unsigned)player->player_weapon[53]<<8;
            if(before>=30 && before<60)r.coop_test_moved[actor]|=x!=r.coop_test_x[actor] || y!=r.coop_test_y[actor];
            if(before>=60 && before<120)r.coop_test_fired[actor]|=ammo<r.coop_test_ammo[actor];
            r.coop_test_ammo[actor]=ammo;r.coop_test_x[actor]=x;r.coop_test_y[actor]=y;
        }
        if(live->ticks>=120 && !r.coop_test_logged) {
            r.coop_test_logged=1;FILE *log=fopen("xband-engine-probe.log","a");
            if(log){fprintf(log,"coop-post-transition-actions moved=%u,%u fired=%u,%u\n",r.coop_test_moved[0],r.coop_test_moved[1],r.coop_test_fired[0],r.coop_test_fired[1]);fclose(log);}
        }
    }
}
void DoomXbandRuntimeShutdown(void) {
    if(World())LogState("fixed-world-shutdown",World(),WorldCore());
    if(r.active && Fixed()) {
        FILE *f=fopen("xband-engine-probe.log","a");
        if(f){fprintf(f,"sound-transfer enabled=%u forwarded=%llu muted=%llu\n",r.options.sound_effects!=0,
            (unsigned long long)r.sound_forwarded,(unsigned long long)r.sound_muted);fclose(f);}
    }
    if(r.bot_enabled) {
        FILE *f=fopen("xband-engine-probe.log","a");
        if(f){fprintf(f,"bot-summary ticks=%u visible=%u firing_inputs=%u routed_ticks=%u following_ticks=%u use_inputs=%u escort_ticks=%u yield_ticks=%u scout_ticks=%u hazard_stops=%u abandoned_goals=%u\n",r.bot.ticks,r.bot_visible,r.bot_fire,r.bot.routed_ticks,r.bot.following_ticks,r.bot.use_count,r.bot.escort_ticks,r.bot.yield_ticks,r.bot.scout_ticks,r.bot.hazard_stops,r.bot.abandoned_goals);fclose(f);}
    }
    DropWorld();
    DoomXbandBusDetach(&r.bus);
    if(r.fx) {
        if(r.active)Log("shutdown");
        superfx_set_pc_hook(r.fx,0x8184,NULL,NULL);superfx_set_pc_hook(r.fx,0xd61f,NULL,NULL);
        superfx_set_pc_hook(r.fx,0x91ef,NULL,NULL);superfx_set_pc_hook(r.fx,0x854d,NULL,NULL);
        superfx_set_pc_hook(r.fx,0x8929,NULL,NULL);superfx_set_pc_hook(r.fx,0x892c,NULL,NULL);
        superfx_set_pc_hook(r.fx,0x854f,NULL,NULL);
        superfx_set_pc_hook(r.fx,0xd50f,NULL,NULL);
    }
    memset(&r,0,sizeof(r));
}
void DoomXbandRuntimeReset(void){DoomXbandRuntimeShutdown();}
void DoomXbandRuntimeBeforeFrame(void) {
    if(r.coop_phase==5)r.coop_ending_fields++;
    if(DoomXbandRuntimeMultiplayer() && !ArmObjectLoad()) {
        Fault("unsupported-multiplayer-object-loader");return;
    }
    if(r.dm_phase && r.link && !r.fault && !r.closed) {
        DoomXbandLinkPump(r.link,DoomXbandUdpNow());
        unsigned status=DoomXbandLinkStatus(r.link);
        if(status==DOOM_XBAND_LINK_FAILED || status==DOOM_XBAND_LINK_CLOSED){Fault("deathmatch-transition-link-failed");return;}
    }
    if(r.dm_phase){DeathmatchAdvance();if(r.dm_phase>=2)return;}
    if(DoomXbandPregameHold())return;
    const char *probe=getenv("DOOM_XBAND_ENGINE_PROBE");
    if(!probe || strcmp(probe,"1"))return;
    SuperFx *fx=g_snes && g_snes->cart?g_snes->cart->superfx:NULL;
    if(fx!=r.fx){DropWorld();memset(&r,0,sizeof(r));}
    if(!r.fx) {
        static const uint8_t draw[]={0x3d,0xaf,0xd7,0x01,0xa0,0x18};
        if(!DoomXbandEngineSupported(fx) || fx->rom[0x54d]!=0x9b || fx->rom[0x54e]!=1 ||
           memcmp(fx->rom+0x53da,draw,sizeof(draw)))return;
        r.fx=fx;
        if(!superfx_set_pc_hook(fx,0x8184,Player,NULL) || !superfx_set_pc_hook(fx,0xd61f,Sectors,NULL) ||
           !superfx_set_pc_hook(fx,0x91ef,Damage,NULL) || !superfx_set_pc_hook(fx,0x854d,DamageReturn,NULL) ||
           !superfx_set_pc_hook(fx,0x8929,Target,NULL) || !superfx_set_pc_hook(fx,0x892c,Target,NULL)) {
            DoomXbandRuntimeShutdown();return;
        }
        if(!superfx_set_pc_hook(fx,0x854f,Weapons,NULL)){DoomXbandRuntimeShutdown();return;}
        if(!superfx_set_pc_hook(fx,0xd50f,FixedMisc,NULL)){DoomXbandRuntimeShutdown();return;}
        Log("probe-armed");
    }
    if(r.link && !r.fault && !r.closed) {
        DoomXbandLinkPump(r.link,DoomXbandUdpNow());unsigned status=DoomXbandLinkStatus(r.link);
        uint64_t round=DoomXbandLinkRound(r.link);
        if(round!=r.link_round){r.link_round=round;RoundRestarted();}
        if(!r.round_confirmed && DoomXbandLinkRoundConfirmed(r.link)){r.round_confirmed=1;LogState("round-confirmed",World(),WorldCore());}
        if(status!=r.link_status) {
            r.link_status=status;
            if(status==DOOM_XBAND_LINK_PLAYING)DoomXbandPregamePlaying();
            FILE *f=fopen("xband-link.log","a");
            if(f){fprintf(f,"state=%u error=%u elapsed_ms=%llu\n",status,(unsigned)DoomXbandLinkFailure(r.link),
                (unsigned long long)(DoomXbandUdpNow()-r.link_began));fclose(f);}
            if(status==DOOM_XBAND_LINK_PLAYING)snes_osd_push(World()->mode==DOOM_XBAND_COOPERATIVE?"Cooperative campaign connected":"Deathmatch connected",3000);
        }
        if(r.coop_phase>=4 && (status==DOOM_XBAND_LINK_CLOSED || status==DOOM_XBAND_LINK_FAILED)){r.closed=1;return;}
        if(status==DOOM_XBAND_LINK_CLOSED) {
            r.closed=1;DoomInputSetMatchMode(0);
            if(World())LogState("network-peer-closed",World(),WorldCore());else Log("network-peer-closed");
            NoticeFailure();
        } else if(status==DOOM_XBAND_LINK_FAILED)Fault("network-link-failed");
        else if(status<DOOM_XBAND_LINK_PLAYING && DoomXbandUdpNow()-r.notice_at>=1000) {
            snes_osd_push("Waiting for the other player to start...",1500);r.notice_at=DoomXbandUdpNow();
        }
    }
    if(r.coop_phase<4 && (r.fault || r.closed) && DoomXbandUdpNow()-r.notice_at>=2000)NoticeFailure();
    FixedAdvance();
}
static void Setup(SuperFx *fx) {
    if(r.fault || fx->ramcl)return;
    if(r.pending && !r.active) {
        const char *chosen=getenv("DOOM_XBAND_VOTED_LEVEL");
        if(chosen && *chosen) {
            char *end;unsigned long level=strtoul(chosen,&end,10);unsigned valid=0;
            for(unsigned i=0;i<22;i++)valid|=DoomXbandVoteMap(i)->native_level==level;
            if(*end || !valid){Fault("invalid-voted-level");return;}
            if(g_snes->ram[0x6d1]!=level) {
                if(!r.map_requested && Word(fx,0x1d2)==100) {
                    Put(fx,0x1e8,(unsigned)(level<<8)|0x52);r.map_requested=1;
                    snes_osd_push("Loading the agreed multiplayer level...",3000);Log("voted-level-requested");
                }
                return;
            }
            r.map_requested=0;
        }
        DoomXbandSettingsRead(DOOM_XBAND_SETTINGS_FILE,&r.options);
        /* Both seats have committed the host's mod set before gameplay.
         * Offline matches commit the player's normal Mods selection. */
        r.mirror=snes_mod_runtime_feature_enabled_c("doom.mirror","mirror-mode")!=0;
        r.unused_faces=snes_mod_runtime_feature_enabled_c("doom.faces","status-faces")!=0;
        const char *animated=getenv("DOOM_XBAND_PROBE_ANIMATED");
        if(animated)r.options.animated_marines=!strcmp(animated,"1");
        unsigned mode=RequestedMode();
        if(!DoomXbandLevelRead(fx,&r.level) ||
           (mode==DOOM_XBAND_DEATHMATCH?r.level.deathmatch_count<2:(r.level.player_mask&3)!=3) ||
           !(mode==DOOM_XBAND_COOPERATIVE?DoomXbandLevelFreshCoopPlayer(fx,&r.fresh):DoomXbandPlayerCapture(fx,&r.fresh)) || Word(fx,0x1d2)!=100)return;
        {
            unsigned expected=0,allocated=0;
            if(!DoomXbandLevelMultiplayerAudit(fx,object_load_skill,mode,&expected,&allocated) || expected!=allocated) {
                Fault("multiplayer-object-allocation-failed");return;
            }
            FILE *audit=fopen("xband-engine-probe.log","a");
            if(audit){fprintf(audit,"%s-object-audit skill=%u expected=%u allocated=%u\n",mode?"coop":"deathmatch",object_load_skill,expected,allocated);
                if(mode==DOOM_XBAND_COOPERATIVE) {
                    unsigned monsters=0;
                    for(unsigned p=0x5a8e;p<0x6966;p+=38)if(Word(fx,p)!=65535 && fx->ram[p+5]>=6 && fx->ram[p+5]<=14 &&
                       (fx->ram[p+4]&0x20) && (int16_t)Word(fx,p+32)>0)monsters++;
                    fprintf(audit,"coop-difficulty level=%u difficulty=%u spawn_mask=%u monsters=%u\n",g_snes->ram[0x6d1],Word(fx,0),object_load_skill,monsters);
                }
                fclose(audit);}
        }
        const char *start_option=getenv("DOOM_XBAND_PROBE_START");unsigned preferred=0;
        if(start_option) {
            char *end;unsigned long value=strtoul(start_option,&end,10);
            if(!*start_option || *end || (mode==DOOM_XBAND_DEATHMATCH && value>=r.level.deathmatch_count)){Fault("bad-probe-start");return;}
            preferred=(unsigned)value;
        }
        const char *view_option=getenv("DOOM_XBAND_PROBE_VIEW");unsigned view=0;
        const char *role=getenv("DOOM_XBAND_UDP_ROLE");
        if(role && *role) {
            if(strcmp(role,"host") && strcmp(role,"guest")){Fault("bad-network-role");return;}
            view=!strcmp(role,"guest");
        }
        if(view_option) {
            if(strcmp(view_option,"0") && strcmp(view_option,"1")){Fault("bad-probe-view");return;}
            unsigned selected=(unsigned)(view_option[0]-'0');
            if(role && *role && selected!=view){Fault("network-view-role-mismatch");return;}
            view=selected;
        }
        const char *pad=getenv("DOOM_XBAND_PROBE_PAD2");
        if(pad) {
            char *end;unsigned long value=strtoul(pad,&end,0);
            if(!*pad || *end || value>4095){Fault("bad-probe-pad");return;}
            r.override_pad=1;r.pad_override=(uint16_t)value;
        }
        const char *exit_test=getenv("DOOM_XBAND_TEST_EXIT_SCENE");
        unsigned exit_scene=exit_test && !strcmp(exit_test,"1");
        const char *mutual_test=getenv("DOOM_XBAND_TEST_MUTUAL_VIEW");
        unsigned mutual_scene=mutual_test && !strcmp(mutual_test,"1");
        if(exit_scene || mutual_scene) {
            const char *no_ui=getenv("DOOM_XBAND_NO_UI");
            DoomXbandStart test_start;const char *path=getenv("DOOM_XBAND_TEST_COOP_PATH");
            if(!no_ui || strcmp(no_ui,"1") || (mutual_scene?g_snes->ram[0x6d1]!=0:!CoopTestRoutePoint(g_snes->ram[0x6d1],path,&test_start))){Fault("invalid-exit-test-scene");return;}
        }
        uint8_t *backup=malloc(65536);if(!backup){Fault("setup-allocation-failed");return;}
        memcpy(backup,fx->ram,65536);DoomXbandPlayerContext second;unsigned removed=0,spawn=0;
        int ready=mode==DOOM_XBAND_COOPERATIVE || DoomXbandLevelDeathmatch(fx,&removed);
        if(ready && mode==DOOM_XBAND_DEATHMATCH)ready=DoomXbandLevelDeathmatchKeys(fx,&r.fresh);
        if(ready && !exit_scene && !mutual_scene && mode==DOOM_XBAND_DEATHMATCH) {
            unsigned first=0;
            while(first<r.level.deathmatch_count &&
                  !DoomXbandLevelPlacePlayer(fx,&r.level.deathmatch[(first+preferred)%r.level.deathmatch_count],&r.fresh))first++;
            ready=first<r.level.deathmatch_count;
            if(ready)preferred=(first+preferred)%r.level.deathmatch_count;
        }
        if(ready) {
            const char *fire=getenv("DOOM_XBAND_PROBE_RETURN_FIRE");r.return_fire=fire && !strcmp(fire,"1");
            if(mutual_scene) {
                DoomXbandStart close={(int16_t)(Word(fx,r.fresh.object+8)+8),(int16_t)(Word(fx,r.fresh.object+12)+56),0xc000};
                ready=DoomXbandLevelAddPlayer(fx,&close,&second);
                if(ready)Put(fx,r.fresh.object+20,0x4000);
            } else if(exit_scene) {
                /* Bounded developer scene for exercising the real CPU/render
                 * lifecycle at Hangar's native exit. Ordinary launches never
                 * use this spawn; native Use must still activate the line. */
                DoomXbandStart exit_start;const char *path=getenv("DOOM_XBAND_TEST_COOP_PATH");
                ready=CoopTestRoutePoint(g_snes->ram[0x6d1],path,&exit_start)!=0;
                if(ready && mode==DOOM_XBAND_COOPERATIVE && CoopTestHumanExit())
                    ready=DoomXbandLevelPlacePlayer(fx,&exit_start,&r.fresh) && DoomXbandLevelAddCoopPlayer(fx,&r.level,&second);
                else if(ready)ready=DoomXbandLevelAddPlayer(fx,&exit_start,&second);
            } else if(mode==DOOM_XBAND_COOPERATIVE) {
                ready=DoomXbandLevelAddCoopPlayer(fx,&r.level,&second);
            } else {
                while(spawn<r.level.deathmatch_count &&
                      !DoomXbandLevelAddPlayer(fx,&r.level.deathmatch[(spawn+preferred)%r.level.deathmatch_count],&second))spawn++;
                ready=spawn<r.level.deathmatch_count;
            }
            if(ready)ready=DoomXbandEngineInit(&r.state,&r.fresh,&second,view);
            if(ready)r.state.mode=mode;
            if(ready)ready=CoopFinaleScene(fx);
            const char *inventory_test=getenv("DOOM_XBAND_TEST_COOP_INVENTORY");
            const char *transition_test=getenv("DOOM_XBAND_TEST_COOP_TRANSITION");
            if(ready && exit_scene && mode==DOOM_XBAND_COOPERATIVE && inventory_test && !strcmp(inventory_test,"1") &&
               transition_test && !strcmp(transition_test,"1")) {
                /* Bounded developer inventory fixture. The real switch, CPU
                 * level loader and network handoff still perform the exit. */
                DoomXbandEngineState inventory=r.state;inventory.players[0].hud[24]=11;
                for(unsigned actor=0;actor<2;actor++) {
                    DoomXbandPlayerContext *player=&inventory.players[actor];
                    unsigned health=actor?142:73,armor=actor?80:35;
                    player->hud[2]=(uint8_t)health;player->hud[4]=(uint8_t)armor;player->hud[9]=255;
                    player->player_weapon[29]=(uint8_t)actor;
                    for(unsigned ammo=0;ammo<4;ammo++) {
                        unsigned value=31+actor*32+ammo*7;
                        player->player_weapon[52+ammo*2]=(uint8_t)value;player->player_weapon[53+ammo*2]=0;
                    }
                }
                ready=DoomXbandLevelCarryCoopInventory(fx,&r.state,&inventory);
                if(ready) {
                    r.state.players[0].hud[8]=r.state.players[1].hud[8]=7;
                    ready=DoomXbandPlayerApply(fx,&r.state.players[r.state.active]);
                }
            }
            if(ready && r.return_fire) {
                unsigned address=r.state.players[view^1].object+20,angle=Word(fx,address)^0x8000;
                fx->ram[address]=(uint8_t)angle;fx->ram[address+1]=(uint8_t)(angle>>8);
            }
            if(ready)ready=DoomXbandEngineSwitch(fx,&r.state,view);
        }
        if(ready) {
            r.state.frag_limit=mode==DOOM_XBAND_DEATHMATCH?DoomXbandPregameFragLimit():0;
            r.state.pickup_rules=DoomXbandPregamePickupRules();
        }
        const char *frag_scene=getenv("DOOM_XBAND_TEST_DM_FRAG");
        if(ready && frag_scene && !strcmp(frag_scene,"1")) {
            const char *hidden=getenv("DOOM_XBAND_NO_UI");
            if(mode!=DOOM_XBAND_DEATHMATCH || !mutual_scene || !hidden || strcmp(hidden,"1") || !r.state.frag_limit)ready=0;
            else {
                r.state.players[0].frags=(uint16_t)(r.state.frag_limit-1);
                Put(fx,r.state.players[1].object+32,1); /* Actual native shot must score the last frag. */
            }
        }
        if(ready)ready=DoomXbandLevelEnablePlayerDrawing(fx);
        if(ready)ready=DoomXbandBusAttach(&r.bus,fx,&r.state);
        const char *fixed=getenv("DOOM_XBAND_FIXED_PROBE");
        if(ready && (mode==DOOM_XBAND_COOPERATIVE || (fixed && !strcmp(fixed,"1")) || (role && *role))) {
            r.simulation=DoomXbandSimulationCreate(fx,&r.state,&r.fresh);
            ready=r.simulation!=NULL;r.published_tick=UINT64_MAX;
        }
        if(ready && role && *role) {
            const char *idtext=getenv("DOOM_XBAND_UDP_ID"),*secret=getenv("DOOM_XBAND_UDP_KEY");
            uint8_t key[32]={0};uint64_t id=0;char *end=NULL;
            if(idtext && *idtext)id=strtoull(idtext,&end,16);
            int online=DoomXbandOnlineActive();
            ready=online?DoomXbandOnlineCredentials(&id,key):(id && end && !*end && secret && strlen(secret)==64);
            if(ready && !online)for(unsigned i=0;i<64;i++) {
                unsigned ch=(unsigned char)secret[i],n;
                if(ch>='0' && ch<='9')n=ch-'0';else if(ch>='a' && ch<='f')n=ch-'a'+10;
                else if(ch>='A' && ch<='F')n=ch-'A'+10;else {ready=0;break;}
                key[i/2]|=(uint8_t)(n<<(i%2?0:4));
            }
            DoomXbandLinkIO io={0};
            int pregame=DoomXbandPregameActive();
            if(ready && pregame)ready=DoomXbandPregameTransfer(&io);
            if(ready && !pregame) {
                const char *peer=getenv("DOOM_XBAND_UDP_PEER");
                r.udp=!view && (!peer || !*peer)?DoomXbandUdpListen(getenv("DOOM_XBAND_UDP_BIND"),id,key):
                    DoomXbandUdpOpen(getenv("DOOM_XBAND_UDP_BIND"),peer);
            }
            if(!pregame && !r.udp)ready=0;
            if(ready) {
                if(!pregame)io=DoomXbandUdpIO(r.udp);
                r.link=view?DoomXbandLinkGuestMode(fx,id,key,&io,2,DoomXbandUdpNow(),mode):
                    DoomXbandLinkHost(r.simulation,id,key,&io,2,DoomXbandUdpNow());
                if(r.link) {
                    if(view)DoomXbandSimulationDestroy(r.simulation);
                    r.simulation=NULL;
                    const char *lan=getenv("DOOM_XBAND_LAN_SESSION");
                    if(lan && !strcmp(lan,"1"))ready=DoomXbandLinkStartupTimeout(r.link,120000);
                    r.link_status=~0u;r.notice_at=r.link_began=DoomXbandUdpNow();
                    snes_osd_push("Waiting for the other player to start...",2000);
                } else ready=0;
            }
            memset(key,0,sizeof(key));
        }
        if(!ready){DropWorld();DoomXbandBusDetach(&r.bus);memcpy(fx->ram,backup,65536);free(backup);Fault("level-setup-failed");return;}
        if(!r.link && r.simulation) {
            r.offline_seed=malloc(DOOM_XBAND_SIMULATION_WIRE_SIZE);
            if(!r.offline_seed || !DoomXbandSimulationSave(r.simulation,r.offline_seed,DOOM_XBAND_SIMULATION_WIRE_SIZE)) {
                DropWorld();DoomXbandBusDetach(&r.bus);memcpy(fx->ram,backup,65536);free(backup);Fault("offline-round-seed-failed");return;
            }
        }
        /* Native opponent drawing must also work in private presentation
         * replays, which deliberately do not inherit gameplay PC hooks.
         * Supply the original patch's player-draw pointer via native RAM.
         * Its caller's delay slot already sets FlipWidth to zero. */
        free(backup);r.identity=Identity(fx);r.active=1;r.pending=0;
        const char *bot=getenv("DOOM_XBAND_OFFLINE_BOT");
        r.bot_enabled=!r.link && r.simulation && bot && !strcmp(bot,"1");
        if(r.bot_enabled)DoomXbandNativeBotReset(&r.bot,r.identity^0x5842414e);
        if(r.bot_enabled || (mode==DOOM_XBAND_COOPERATIVE && !r.link))DoomXbandPregamePlaying();
        Log("native-pair-ready");
        if(Fixed()){DoomInputSetMatchMode(1);Log("fixed-world-ready");}
    }
}
