#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "doom_xband_pregame.h"
#include "doom_xband_ballot.h"
#include "doom_xband_menu.h"
#include "doom_xband_udp.h"
#include "doom_xband_lobby.h"
#include "doom_xband_runtime.h"
#include "doom_xband_online.h"
#include "recomp_netplay_host.h"
#include "doom_xband_settings.h"
#include "common_rtl.h"
#include "common_cpu_infra.h"
#include "snes_overlay_draw.h"
#include "snes/cart.h"
#include "snes/interp_bridge.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static struct {
    DoomXbandBallot *ballot,*transport_ballot;
    DoomXbandUdp *udp;
    DoomXbandMenuArt art;
    DoomXbandMenuControls controls;
    unsigned active,failed,complete,playing,role,reported,art_ready;
    unsigned entering,entered,exiting;
    uint64_t entrance_at,exit_at,started_at;
    unsigned native_started,native_ready,native_call,native_released;
    unsigned cues[32],cue_head,cue_count,roulette_seen,roulette_choice,selected_cue,fade_cue;
    CpuState native_saved;
    unsigned offline,bot_choice,online;
    unsigned difficulty,frag_limit,pickup_rules;
    unsigned direct,direct_level,round_vote,round_release;
    DoomXbandVote local_vote,bot_vote;
} p;
static const DoomXbandVote *Vote(void){return p.offline?&p.local_vote:DoomXbandBallotVote(p.ballot);}
/* Freeze the agreed lobby rule through the vote, native map load and
 * subsequent rounds. A guest's saved preferences belong to their own games. */
static int MatchSettings(DoomXbandSettings *settings) {
    const DoomXbandRoomRule *rule=DoomXbandOnlineRule();
    if(!rule)rule=DoomXbandLobbyRule();
    if(!rule)return DoomXbandSettingsRead(DOOM_XBAND_SETTINGS_FILE,settings);
    settings->cooperative=rule->cooperative;
    settings->coop_difficulty=rule->coop_difficulty;
    settings->frag_limit=rule->frag_limit;
    settings->pickup_rules=rule->pickup_rules;
    return 1;
}
static int SetBallotRules(DoomXbandBallot *ballot,unsigned limit) {
    return DoomXbandBallotSetDifficulty(ballot,p.difficulty) &&
        DoomXbandBallotSetFragLimit(ballot,limit) &&
        DoomXbandBallotSetPickupRules(ballot,p.pickup_rules);
}
unsigned DoomXbandPregamePickupRules(void) {
    if(p.active)return p.ballot?DoomXbandBallotPickupRules(p.ballot):p.pickup_rules;
    DoomXbandSettings settings={0};
    return MatchSettings(&settings)?settings.pickup_rules:0;
}
unsigned DoomXbandPregameDifficulty(void){
    if(p.active)return p.difficulty;
    DoomXbandSettings settings={0};
    return MatchSettings(&settings)?(unsigned)settings.coop_difficulty:2;
}
unsigned DoomXbandPregameFragLimit(void){
    if(p.active)return p.ballot?DoomXbandBallotFragLimit(p.ballot):p.frag_limit;
    DoomXbandSettings settings={0};
    return MatchSettings(&settings)?(unsigned)settings.frag_limit:0;
}
static int Connected(void){return p.offline || DoomXbandBallotConnected(p.ballot);}
static int Choose(unsigned choice,int confirm){return p.offline?DoomXbandVoteChoose(&p.local_vote,choice,confirm):DoomXbandBallotChoose(p.ballot,choice,confirm);}
static unsigned Seconds(void) {
    if(!p.offline)return DoomXbandBallotSeconds(p.ballot);
    uint64_t elapsed=p.entering?DoomXbandUdpNow()-p.entrance_at:0;
    return elapsed>=15000?0:(unsigned)((15000-elapsed+999)/1000);
}
static void OfflinePump(uint64_t now) {
    char packet[DOOM_XBAND_VOTE_PACKET_SIZE];
    if(p.entered && !p.bot_vote.local_locked && now-p.entrance_at>=2500)
        DoomXbandVoteChoose(&p.bot_vote,p.bot_choice,1);
    if(p.entered && !p.local_vote.local_locked && !Seconds())Choose(p.controls.choice,1);
    for(unsigned i=0;i<2;i++) {
        if(!DoomXbandVotePacket(&p.local_vote,packet,sizeof(packet)) || !DoomXbandVoteReceive(&p.bot_vote,packet) ||
           !DoomXbandVotePacket(&p.bot_vote,packet,sizeof(packet)) || !DoomXbandVoteReceive(&p.local_vote,packet)) {p.failed=1;return;}
        DoomXbandVoteAdvance(&p.local_vote,now);DoomXbandVoteAdvance(&p.bot_vote,now);
    }
}
/* Retail reset's hot path initializes the SPC without the legal/logo code.
 * At RAGE, run the native intermission loader and WaitVBlank while the host
 * presents the XBAND ballot. No game code or temporary stub is written. */
enum { NativeReset=0x4effcd,NativeHot=0x4effea,NativeRage=0x5ffaaf,
       NativeLevel=0x5ffabc,NativeSong=0x4efeb4,NativeWait=0x52ff73,NativeCommand=0x5c316e };
static void NativeLog(const char *event) {
    FILE *f=fopen("xband-vote.log","a");if(f){fprintf(f,"native-boot %s elapsed_ms=%llu\n",event,
        (unsigned long long)(DoomXbandUdpNow()-p.started_at));fclose(f);}
}
static void Cue(unsigned command,unsigned parameter) {
    if(p.cue_count==32){p.failed=1;return;}
    p.cues[(p.cue_head+p.cue_count++)%32]=command|(parameter<<8);
}
static void NativeCall(CpuState *cpu,unsigned entry,unsigned a,unsigned y) {
    p.native_saved=*cpu;p.native_call=entry;
    unsigned ret=(NativeRage-1)&65535;
    cpu_write8(cpu,0,cpu->S--,NativeRage>>16);
    cpu_write8(cpu,0,cpu->S--,ret>>8);cpu_write8(cpu,0,cpu->S--,ret);
    cpu->A=a;cpu->Y=y;cpu->D=0;cpu->DB=0;
    cpu->P&=~(CPU_P_M|CPU_P_X|CPU_P_D);cpu_p_to_mirrors(cpu);
    interp_bridge_pre_opcode_redirect(entry);
}
static void NativeHook(CpuState *cpu,uint32_t pc) {
    if(!p.active || p.native_released)return;
    /* A fault must never fall through RAGE into the single-player title.
     * Finish this guest field in the harmless native vblank loop; the host
     * holds subsequent fields and displays the connection failure screen. */
    if(p.failed) {
        if(pc==NativeRage)NativeCall(cpu,NativeWait,0,0);
        return;
    }
    if(pc==NativeReset) {
        NativeLog("skip-logos");
        interp_bridge_pre_opcode_redirect(NativeHot);return;
    }
    if(pc!=NativeRage)return;
    if(p.native_call) {
        if(cpu->S!=p.native_saved.S){
            p.failed=1;NativeLog("return-stack-failed");NativeCall(cpu,NativeWait,0,0);return;
        }
        if(p.native_call==NativeCommand && (cpu->P&CPU_P_C)) {
            p.failed=1;NativeLog("sound-command-failed");NativeCall(cpu,NativeWait,0,0);return;
        }
        if(p.native_call==NativeSong){p.native_ready=1;NativeLog("intermission-ready");}
        cpu->A=p.native_saved.A;cpu->X=p.native_saved.X;cpu->Y=p.native_saved.Y;
        cpu->D=p.native_saved.D;cpu->DB=p.native_saved.DB;cpu->PB=p.native_saved.PB;
        cpu->P=p.native_saved.P;cpu->emulation=p.native_saved.emulation;
        cpu->host_return_valid=p.native_saved.host_return_valid;cpu_p_to_mirrors(cpu);
        p.native_call=0;
    }
    if(!p.native_started) {
        p.native_started=1;
        if(p.direct){p.native_ready=1;NativeLog("offline-driver-ready");}
        else {NativeCall(cpu,NativeSong,0x0301,0);return;}
    }
    if(p.cue_count) {
        unsigned cue=p.cues[p.cue_head];p.cue_head=(p.cue_head+1)%32;p.cue_count--;
        FILE *f=fopen("xband-vote.log","a");if(f){fprintf(f,"native-cue command=%u parameter=%u\n",cue&255,cue>>8);fclose(f);}
        NativeCall(cpu,NativeCommand,cue&255, cue>>8);return;
    }
    if(p.complete && p.native_ready && (!p.round_vote || p.round_release)) {
        if(p.ballot) {
            p.difficulty=DoomXbandBallotDifficulty(p.ballot);
            p.pickup_rules=DoomXbandBallotPickupRules(p.ballot);
        }
        /* RestoreVars ran before the ballot and may have used the guest's
         * own preference. Set the agreed native value before any level
         * allocation, not only when the shared world seed arrives later. */
        const char *mode=getenv("DOOM_XBAND_MODE");
        if(mode && !strcmp(mode,"coop")) {
            cpu_write8(cpu,0x70,0,(uint8_t)p.difficulty);
            cpu_write8(cpu,0x70,1,0);
        }
        cpu->A=p.direct?p.direct_level:DoomXbandVoteMap(Vote()->lottery.selected)->native_level;
        cpu->D=0;cpu->DB=0;cpu->P&=~(CPU_P_M|CPU_P_D);
        cpu_p_to_mirrors(cpu);p.native_released=1;
        NativeLog("direct-level-entry");
        interp_bridge_pre_opcode_redirect(NativeLevel);return;
    }
    NativeCall(cpu,NativeWait,0,0);
}
static int NativeSupported(void) {
    Cart *cart=g_snes?g_snes->cart:NULL;
    static const uint8_t reset[]={0xc2,0x20,0xad,0x2e,0x07,0xc9,0x52,0x41};
    static const uint8_t hot[]={0x22,0x6d,0xfd,0x4e,0x22,0x95,0xff,0x50};
    static const uint8_t rage[]={0x22,0x90,0x7f,0x40,0x22,0x57,0xef,0x5f,0xc2,0x20,0xa9,0,0,0x8d,0xd1,0x06};
    static const uint8_t wait[]={8,0xe2,0x20,0x2c,0x12,0x42,0x30,0xfb,0x2c,0x12,0x42,0x10,0xfb,0x28,0x6b};
    static const uint8_t song[]={0x8d,0xbf,6,0x22,0xcf,0xfe,0x4e,0xac,0xbf,6,0xa9,6,0};
    static const uint8_t command[]={0xa2,0,0x28,0xe2,0x20};
    return cart && cart->rom && cart->romSize>=0x200000 &&
        !memcmp(cart->rom+NativeReset-0x400000,reset,sizeof(reset)) &&
        !memcmp(cart->rom+NativeHot-0x400000,hot,sizeof(hot)) &&
        !memcmp(cart->rom+NativeRage-0x400000,rage,sizeof(rage)) &&
        !memcmp(cart->rom+NativeWait-0x400000,wait,sizeof(wait)) &&
        !memcmp(cart->rom+NativeSong-0x400000,song,sizeof(song)) &&
        !memcmp(cart->rom+NativeCommand-0x400000,command,sizeof(command)) &&
        interp_bridge_add_pre_opcode_hook(NativeReset,NativeHook) &&
        interp_bridge_add_pre_opcode_hook(NativeRage,NativeHook);
}
static int Set(const char *name,const char *value) {
#ifdef _WIN32
    return !_putenv_s(name,value);
#else
    return !setenv(name,value,1);
#endif
}
void DoomXbandPregameNotifyReturn(void) {
    if(p.active && !p.offline && !p.playing)
        DoomXbandBallotReturn(p.transport_ballot?p.transport_ballot:p.ballot);
}
int DoomXbandPregamePeerReturned(void) {
    return DoomXbandBallotPeerReturned(p.transport_ballot?p.transport_ballot:p.ballot);
}
void DoomXbandPregameShutdown(void) {
    DoomXbandBallotDestroy(p.ballot);DoomXbandBallotDestroy(p.transport_ballot);DoomXbandUdpClose(p.udp);memset(&p,0,sizeof(p));
}
const char *DoomXbandPregameStartup(void) {
    const char *enabled=getenv("DOOM_XBAND_INGAME_VOTE");
    unsigned direct_level=0;
    unsigned voting=enabled && !strcmp(enabled,"1");
    unsigned direct=!voting && DoomXbandLobbyTakeOfflineDirect(&direct_level);
    if(!voting && !direct)return DoomXbandLobbyStartupScript();
    DoomXbandPregameShutdown();p.active=1;p.reported=~0u;p.started_at=DoomXbandUdpNow();
    DoomXbandSettings settings={0};
    if(!MatchSettings(&settings))p.failed=1;
    p.difficulty=(unsigned)settings.coop_difficulty;p.frag_limit=(unsigned)settings.frag_limit;
    p.pickup_rules=settings.pickup_rules;
    p.direct=direct;p.direct_level=direct_level;p.complete=direct;
    const char *offline=getenv("DOOM_XBAND_OFFLINE_BOT");p.offline=offline && !strcmp(offline,"1");
    p.online=!p.offline && DoomXbandOnlineActive();if(p.online)p.role=DoomXbandOnlineRole();
    const char *role=getenv("DOOM_XBAND_UDP_ROLE"),*idtext=getenv("DOOM_XBAND_UDP_ID"),
        *secret=getenv("DOOM_XBAND_UDP_KEY"),*peer=getenv("DOOM_XBAND_UDP_PEER");
    uint8_t key[32]={0};char *end=NULL;uint64_t id=idtext?strtoull(idtext,&end,16):0;
    int valid=role && (!strcmp(role,"host") || !strcmp(role,"guest")) && id && end && !*end && secret && strlen(secret)==64;
    if(valid)for(unsigned i=0;i<64;i++) {
        unsigned ch=(unsigned char)secret[i],n;
        if(ch>='0' && ch<='9')n=ch-'0';else if(ch>='a' && ch<='f')n=ch-'a'+10;
        else if(ch>='A' && ch<='F')n=ch-'A'+10;else{valid=0;break;}
        key[i/2]|=(uint8_t)(n<<(i%2?0:4));
    }
    p.art_ready=g_snes && g_snes->cart && DoomXbandMenuLoad(g_snes->cart->rom,g_snes->cart->romSize,&p.art);
    int supported=p.art_ready && NativeSupported();
    if(!supported)valid=0;
    if(p.direct) {
        p.offline=1; /* Native boot only: no ballot, sockets or intermission song. */
    } else if(p.offline && supported) {
        DoomXbandVoteReset(&p.bot_vote,1);
        if(!DoomXbandLobbyBeginVote(&p.local_vote))p.failed=1;
        else p.bot_choice=p.local_vote.random%DOOM_XBAND_LEVEL_COUNT;
    } else if(valid && !p.offline && !p.online) {
        p.role=!strcmp(role,"guest");
        DoomXbandLinkIO io={0};
        if(recomp_netplay_host_lan_match_active()) {
            io.send=recomp_netplay_host_lan_match_send;
            io.receive=recomp_netplay_host_lan_match_receive;
        } else {
            p.udp=!p.role && (!peer || !*peer)?DoomXbandUdpListenAuthenticated(getenv("DOOM_XBAND_UDP_BIND"),id,key,DoomXbandBallotGuestPacket):
                DoomXbandUdpOpen(getenv("DOOM_XBAND_UDP_BIND"),peer);
            if(p.udp)io=DoomXbandUdpIO(p.udp);
        }
        if(io.receive){p.ballot=DoomXbandBallotCreate(p.role,id,key,&io,DoomXbandUdpNow());
            if(p.ballot && !p.role && !SetBallotRules(p.ballot,p.frag_limit))p.failed=1;}
    }
    memset(key,0,sizeof(key));p.failed|=(p.offline || p.online)?!supported:!p.ballot;
    FILE *log=fopen("xband-vote.log","a");if(log){fprintf(log,"ingame-start role=%u failed=%u direct=%u level=%u\n",p.role,p.failed,p.direct,p.direct_level);fclose(log);}
    return NULL; /* Native boot runs only the driver and ballot wait loop. */
}
void DoomXbandPregameBeforeFrame(void) {
    if(!p.active || p.failed)return;
    if(p.direct)return; /* Selected level's native initialization loads its music. */
    if(p.online) {
        DoomXbandOnlinePump();
        const char *error=DoomXbandOnlineError();
        if(error){p.failed=1;FILE *log=fopen("xband-vote.log","a");if(log){fprintf(log,"online-failed %s\n",error);fclose(log);}return;}
        if(!p.ballot) {
            uint64_t id;uint8_t key[32];
            if(!DoomXbandOnlineCredentials(&id,key))return;
            DoomXbandLinkIO io=DoomXbandOnlineIO();p.ballot=DoomXbandBallotCreate(p.role,id,key,&io,DoomXbandUdpNow());
            if(p.ballot && !p.role && !SetBallotRules(p.ballot,p.frag_limit))p.failed=1;
            memset(key,0,sizeof(key));if(!p.ballot){p.failed=1;return;}
        }
    }
    /* Exchange the ballot only once this machine can present it with music.
     * This also prevents a slow native upload from consuming the vote timer. */
    if(!p.native_ready) {
        if(!p.offline && !p.round_vote)DoomXbandBallotPollReturn(p.ballot);
        return;
    }
    uint64_t now=DoomXbandUdpNow();
    if(p.offline)OfflinePump(now);else {DoomXbandBallotPump(p.ballot,now);p.failed=DoomXbandBallotFailed(p.ballot);}
    if(p.failed)return;
    if(!p.entering && p.native_ready && Connected()) {
        p.entering=1;p.entrance_at=now;
    }
    if(p.entering && !p.entered) {
        int done;DoomXbandMenuTransition(now-p.entrance_at,0,&done);p.entered=done;
    }
    const DoomXbandVote *v=Vote();
    if(v->animating && !v->local_done) {
        unsigned choice=DoomXbandVoteLotteryFrame(&v->lottery,now-v->began,NULL);
        if(!p.roulette_seen || p.roulette_choice!=choice)Cue(4,5); /* itemup_eff */
        p.roulette_seen=1;p.roulette_choice=choice;
    }
    if(v->local_done && !p.selected_cue){p.selected_cue=1;Cue(4,3);} /* swtchn_eff */
    const char *automatic=getenv(p.round_vote?"DOOM_XBAND_TEST_ROUND_VOTE_LEVEL":"DOOM_XBAND_TEST_VOTE_LEVEL");
    if(!automatic || !*automatic)automatic=getenv("DOOM_XBAND_TEST_VOTE_LEVEL");
    if(automatic && *automatic && p.entered && !v->local_locked && Connected()) {
        char *end;unsigned long choice=strtoul(automatic,&end,10);
        if(!*end && choice<22)Choose((unsigned)choice,1);
    }
    if(!p.complete && (p.offline?DoomXbandVoteReady(&p.local_vote):DoomXbandBallotComplete(p.ballot))) {
        if(!p.exiting){p.exiting=1;p.exit_at=now;}
        if(!p.fade_cue && now-p.exit_at>=334){p.fade_cue=1;Cue(36,0x0201);}
        int done;DoomXbandMenuTransition(now-p.exit_at,1,&done);
        if(done) {
            char level[8];snprintf(level,sizeof(level),"%u",DoomXbandVoteMap(v->lottery.selected)->native_level);
            if(!Set("DOOM_XBAND_VOTED_LEVEL",level)){p.failed=1;return;}
            p.complete=1;
        }
    }
    unsigned progress=v->locked|(v->animating<<2)|(v->local_done<<3)|(v->remote_done<<4)|(p.complete<<5);
    if(progress!=p.reported) {
        p.reported=progress;
        FILE *f=fopen("xband-vote.log","a");if(f) {
            fprintf(f,"ingame-vote role=%u choices=%u,%u confirmed=%u animating=%u local_done=%u remote_done=%u boot=%u selected=%u\n",
                p.role,v->choices[0],v->choices[1],v->locked,v->animating,v->local_done,v->remote_done,p.complete,v->lottery.selected);fclose(f);
        }
    }
}
uint32_t DoomXbandPregameInput(uint32_t inputs) {
    if(!p.active || p.playing)return inputs;
    if(p.failed)return 0;
    if(!p.complete) {
        const DoomXbandVote *v=Vote();int confirm;
        if(p.entered && !p.exiting && !v->local_locked && Connected() &&
           DoomXbandMenuInput(&p.controls,(uint16_t)inputs,DoomXbandUdpNow(),&confirm)) {
            unsigned previous=v->local_choice;
            if(Choose(p.controls.choice,confirm) && previous!=p.controls.choice)Cue(4,5);
        }
        return 0;
    }
    if(DoomXbandRuntimeGameplayActive())return inputs;
    return inputs&0xc0000000u;
}
int DoomXbandPregameHold(void){return p.active && (!p.complete || p.failed);}
int DoomXbandPregameGuestHold(void){return p.active && p.failed;}
int DoomXbandPregameDraw(uint8_t *dst,size_t pitch,unsigned width,unsigned height) {
    if(DoomXbandRuntimeCampaignComplete()) {
        if(!p.art_ready && g_snes && g_snes->cart)p.art_ready=DoomXbandMenuLoad(g_snes->cart->rom,g_snes->cart->romSize,&p.art);
        DoomXbandMenuView complete={0};complete.completed=1;
        return p.art_ready?DoomXbandMenuDraw(&p.art,&complete,dst,pitch,width,height):0;
    }
    if(!p.active || p.playing)return 0;
    if(!p.art_ready) {
        if(!dst || pitch%4 || (uintptr_t)dst%_Alignof(uint32_t) || width<256 || height<224 || pitch/4<width)return 0;
        for(unsigned y=0;y<height;y++)for(unsigned x=0;x<width;x++)((uint32_t *)(dst+y*pitch))[x]=0xff000000u;
        snes_ovl_draw_text((uint32_t *)dst,(int)(pitch/4),(int)height,(int)(width/2)-84,(int)(height/2)-8,"MATCH COULD NOT START",0xffff3030u,1);
        return 1;
    }
    DoomXbandMenuView view={{0,0},15,0,p.failed,DoomXbandUdpNow(),p.complete};
    if(p.direct){view.blank=!p.failed;return DoomXbandMenuDraw(&p.art,&view,dst,pitch,width,height);}
    view.blank=!p.failed && (!p.native_ready || (!p.entering && Connected()));
    view.waiting=!Connected();
    if(p.entering && !p.entered)view.matrix=DoomXbandMenuTransition(view.milliseconds-p.entrance_at,0,NULL);
    if(p.exiting && !p.complete)view.matrix=DoomXbandMenuTransition(view.milliseconds-p.exit_at,1,NULL);
    const DoomXbandVote *v=Vote();
    if(v) {
        view.choices[0]=v->choices[0];view.choices[1]=v->choices[1];view.choices[v->role]=v->local_choice;
        if(v->animating) {
            int done;unsigned selected=DoomXbandVoteLotteryFrame(&v->lottery,view.milliseconds-v->began,&done);
            view.choices[0]=view.choices[1]=selected;
        }
        view.seconds=Seconds();view.waiting=!Connected();
    }
    return DoomXbandMenuDraw(&p.art,&view,dst,pitch,width,height);
}
int DoomXbandPregameActive(void){return p.active!=0;}
int DoomXbandPregameVisible(void){return (p.active && !p.playing) || DoomXbandRuntimeCampaignComplete();}
int DoomXbandPregameTransfer(DoomXbandLinkIO *out) {
    if(!out || !p.active || p.failed || !p.complete || p.offline)return 0;
    *out=DoomXbandBallotTransfer(p.ballot);return out->receive!=NULL;
}
void DoomXbandPregamePlaying(void) {
    if(p.active && !p.playing){p.playing=1;DoomXbandBallotPlaying(p.ballot);}
}

int DoomXbandPregameRoundVote(DoomXbandLink *link,unsigned local_view,unsigned frag_limit) {
    if(local_view>1 || !p.art_ready || !p.native_released ||
       (frag_limit!=0 && frag_limit!=5 && frag_limit!=10 && frag_limit!=20))return 0;
    DoomXbandBallot *next=NULL;
    if(link) {
        DoomXbandLinkIO io;uint64_t id;uint8_t key[32];
        if(!DoomXbandLinkRoundBallot(link,&io,&id,key))return 0;
        next=DoomXbandBallotCreate(local_view,id,key,&io,DoomXbandUdpNow());memset(key,0,sizeof(key));
        if(!next)return 0;
        if(!local_view && !SetBallotRules(next,frag_limit)) {
            DoomXbandBallotDestroy(next);return 0;
        }
    }
    if(!p.transport_ballot)p.transport_ballot=p.ballot;
    else DoomXbandBallotDestroy(p.ballot);
    p.ballot=next;p.offline=!link;p.role=local_view;p.online=0;p.direct=0;
    p.frag_limit=frag_limit;p.round_vote=1;p.round_release=0;
    p.failed=p.complete=p.playing=p.entering=p.entered=p.exiting=0;
    p.native_started=p.native_ready=p.native_call=p.native_released=0;
    p.cue_head=p.cue_count=p.roulette_seen=p.roulette_choice=p.selected_cue=p.fade_cue=0;
    memset(&p.controls,0,sizeof(p.controls));
    p.reported=~0u;p.started_at=DoomXbandUdpNow();
    if(p.offline) {
        DoomXbandVoteReset(&p.bot_vote,1);
        if(!DoomXbandLobbyBeginVote(&p.local_vote)){p.failed=1;return 0;}
        p.bot_choice=p.local_vote.random%DOOM_XBAND_LEVEL_COUNT;
    }
    NativeLog("round-vote-reentry");return 1;
}
int DoomXbandPregameRoundSelection(unsigned *level) {
    if(!level || !p.round_vote || !p.complete || p.failed)return 0;
    *level=DoomXbandVoteMap(Vote()->lottery.selected)->native_level;return 1;
}
void DoomXbandPregameRoundRelease(void){if(p.round_vote && p.complete && !p.failed)p.round_release=1;}
