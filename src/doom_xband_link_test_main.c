#include "doom_xband_udp.h"
#include "doom_xband_level.h"
#include "doom_xband_lobby.h"
#include "recomp_netplay_host.h"
#include "snes/superfx.h"
#include "platform/rnet_platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned Word(const uint8_t *p,unsigned a){return p[a]|(unsigned)p[a+1]<<8;}
static void Put(uint8_t *p,unsigned a,unsigned n){p[a]=(uint8_t)n;p[a+1]=(uint8_t)(n>>8);}
static int Datagram(DoomXbandLinkIO *io,uint8_t *p,size_t capacity) {
    for(unsigned i=0;i<50;i++){int n=io->receive(io->context,p,capacity);if(n)return n;rnet_os_sleep_micros(1000);}return 0;
}
static int TransportTest(void) {
    uint8_t key[32],wrong[32],packet[60]={0},buffer[DOOM_XBAND_LINK_PACKET_MAX];
    memset(key,7,sizeof(key));memset(wrong,8,sizeof(wrong));
    DoomXbandUdp *host=NULL,*guest=NULL,*other=NULL;int result=1;
#define UDP_CHECK(x) do {if(!(x)){fprintf(stderr,"UDP test line %d: %s\n",__LINE__,#x);goto done;}}while(0)
    UDP_CHECK(!DoomXbandUdpListen("127.0.0.1:0",0,key));
    uint8_t zero[32]={0};UDP_CHECK(!DoomXbandUdpListen("127.0.0.1:0",1,zero));
    host=DoomXbandUdpListen("127.0.0.1:0",123,key);UDP_CHECK(host && DoomXbandUdpPort(host) && !DoomXbandUdpConnected(host));
    char endpoint[64];snprintf(endpoint,sizeof(endpoint),"127.0.0.1:%u",DoomXbandUdpPort(host));
    guest=DoomXbandUdpOpen("127.0.0.1:0",endpoint);other=DoomXbandUdpOpen("127.0.0.1:0",endpoint);
    UDP_CHECK(guest && other && DoomXbandUdpPort(guest)!=DoomXbandUdpPort(other));
    DoomXbandLinkIO h=DoomXbandUdpIO(host),g=DoomXbandUdpIO(guest),o=DoomXbandUdpIO(other);
    for(unsigned mode=0;mode<9;mode++) {
        memset(packet,0,sizeof(packet));memcpy(packet,"DXL2",4);packet[4]=123;packet[12]=1;packet[13]=1;packet[14]=10;
        if(mode==1)packet[4]++;
        if(mode==2)packet[13]=7;
        if(mode==3)packet[12]=0;
        if(mode==4)packet[3]='1';
        if(mode==5)packet[14]=9;
        DoomXbandLinkMac(mode==0?wrong:key,packet,26,packet+26);if(mode==8)packet[57]^=1;
        size_t bytes=mode==6?57:mode==7?59:58;
        UDP_CHECK(!DoomXbandLinkGuestHello(123,key,packet,bytes));
        UDP_CHECK(!o.send(o.context,packet,bytes));UDP_CHECK(!Datagram(&h,buffer,sizeof(buffer)) && !DoomXbandUdpConnected(host));
    }
    memset(packet,0,sizeof(packet));memcpy(packet,"DXL2",4);packet[4]=123;packet[12]=1;packet[13]=1;packet[14]=10;
    DoomXbandLinkMac(key,packet,26,packet+26);UDP_CHECK(DoomXbandLinkGuestHello(123,key,packet,58));
    UDP_CHECK(!g.send(g.context,packet,58) && Datagram(&h,buffer,sizeof(buffer))==58 && DoomXbandUdpConnected(host));
    UDP_CHECK(!memcmp(packet,buffer,58));
    UDP_CHECK(!o.send(o.context,packet,58) && !Datagram(&h,buffer,sizeof(buffer))); /* No re-pinning, even with valid MAC. */
    UDP_CHECK(!h.send(h.context,packet,58) && Datagram(&g,buffer,sizeof(buffer))==58);
    UDP_CHECK(!Datagram(&o,buffer,sizeof(buffer)));result=0;
    puts("UDP acceptance: ephemeral bind, authenticated guest Hello, malformed/wrong-key rejection, permanent source pin and reciprocal delivery passed");
done:
    DoomXbandUdpClose(host);DoomXbandUdpClose(guest);DoomXbandUdpClose(other);return result;
#undef UDP_CHECK
}
static int LobbyTestLaunch(unsigned role,const char *bind,const char *peer,const char *report,RecompLauncherCNetplayLaunch *launch) {
    RecompNetplayHostHooks hooks={0};static char registry[4096];snprintf(registry,sizeof(registry),"%s.lan-room",report);
    hooks.game_name="Doom XBAND native LAN test";hooks.game_version="DXL2";
    hooks.lan_registry_path=registry;hooks.max_players=2;hooks.slot_policy=RECOMP_NETPLAY_SLOTS_HOST_FIRST;
    if(recomp_netplay_host_init(&hooks))return 0;
    recomp_netplay_host_set_lan_launch_data(DoomXbandLobbyCreate);
    const RecompLauncherCNetplayCallbacks *cb=recomp_netplay_host_callbacks();
    cb->set_player_name(cb->ctx,role?"Native Guest":"Native Host");
    RecompLauncherCSettings settings={0};char endpoint[64];
    snprintf(endpoint,sizeof(endpoint),"%s",bind);
    if(!role) {if(cb->create(cb->ctx,"Native LAN handoff",endpoint,"",&settings,1,2))return 0;}
    else {
        char room[80];snprintf(room,sizeof(room),"lan:%s",peer);int joined=-1;
        uint64_t began=DoomXbandUdpNow();
        while(joined && DoomXbandUdpNow()-began<10000){joined=cb->join(cb->ctx,room,"",endpoint);if(joined)rnet_os_sleep_micros(10000);}
        if(joined)return 0;
        cb->set_ready(cb->ctx,1);
    }
    unsigned started=0;uint64_t began=DoomXbandUdpNow(),sent=0;
    DoomXbandVote vote;DoomXbandVoteReset(&vote,role);
    const char *choice_text=getenv("DOOM_XBAND_TEST_VOTE_LEVEL");unsigned choice=choice_text?(unsigned)strtoul(choice_text,NULL,10):0;
    if(choice>=22)return 0;
    while(DoomXbandUdpNow()-began<10000) {
        cb->pump(cb->ctx);
        if(!role && !vote.nonce && cb->all_ready(cb->ctx) && !DoomXbandLobbyBeginVote(&vote))return 0;
        char packet[128];
        for(unsigned n=0;n<16 && recomp_netplay_host_lan_take_title(packet,sizeof(packet));n++)DoomXbandVoteReceive(&vote,packet);
        if(vote.nonce && !vote.local_locked)DoomXbandVoteChoose(&vote,choice,1);
        uint64_t now=DoomXbandUdpNow();DoomXbandVoteAdvance(&vote,now);
        if(now-sent>=100 && DoomXbandVotePacket(&vote,packet,sizeof(packet))) {
            if(recomp_netplay_host_lan_send_title(packet))return 0;
            sent=now;
        }
        if(!role && !started && DoomXbandVoteReady(&vote)) {
            if(!DoomXbandLobbySetLevel(vote.lottery.selected))return 0;
            if(cb->request_start(cb->ctx,&settings))return 0;
            started=1;
        }
        if(cb->launch_pending(cb->ctx) && cb->fill_launch(cb->ctx,launch)) {
            if(!vote.local_done || strlen(launch->lan_launch_data)!=87 || strtoul(launch->lan_launch_data+85,NULL,16)!=vote.lottery.selected)return 0;
            char error[256];if(!DoomXbandLobbyApply(launch,error,sizeof(error))){fprintf(stderr,"LAN handoff: %s\n",error);return 0;}
            cb->clear_launch_pending(cb->ctx);return 1;
        }
        rnet_os_sleep_micros(1000);
    }
    return 0;
}
int DoomXbandLobbyPlayTestConfigure(int *argc,char **argv) {
    for(int i=1;i<*argc;i++)if(!strcmp(argv[i],"--xband-offline-bot") || !strcmp(argv[i],"--xband-offline-coop")) {
        if(i+1>=*argc)return -1;
        char *end;unsigned long level=strtoul(argv[i+1],&end,10);char error[256];
        unsigned mode=!strcmp(argv[i],"--xband-offline-coop");
        if(!*argv[i+1] || *end || level>=22 || !DoomXbandLobbyOfflineMode((unsigned)level,mode,error,sizeof(error)))return -1;
        for(int j=i;j+2<=*argc;j++)argv[j]=argv[j+2];*argc-=2;return 1;
    }
    for(int i=1;i<*argc;i++)if(!strcmp(argv[i],"--xband-lan-play-test")) {
        if(i+2>=*argc || (strcmp(argv[i+1],"host") && strcmp(argv[i+1],"guest")) || strncmp(argv[i+2],"127.0.0.1:",10))return -1;
        unsigned role=!strcmp(argv[i+1],"guest");RecompLauncherCNetplayLaunch launch={0};
        int ok=LobbyTestLaunch(role,role?"127.0.0.1:0":argv[i+2],role?argv[i+2]:"listen","native-lan-play",&launch);
        recomp_netplay_host_shutdown();if(!ok)return -1;
        for(int j=i;j+3<=*argc;j++)argv[j]=argv[j+3];
        *argc-=3;
        if(role) {
            const char *lag=getenv("DOOM_XBAND_TEST_GUEST_DELAY_MS");
            if(lag && *lag){char *end;unsigned long ms=strtoul(lag,&end,10);if(*end || ms>30000)return -1;rnet_os_sleep_micros((unsigned)ms*1000);}
        }
        return 1;
    }
    return 0;
}
int DoomXbandLinkTestMain(int argc,char **argv) {
    if(argc==2 && !strcmp(argv[1],"--xband-udp-test"))return TransportTest();
    if(argc<2 || (strcmp(argv[1],"--xband-link-test") && strcmp(argv[1],"--xband-lobby-link-test") && strcmp(argv[1],"--xband-rematch-link-test")))return -1;
    unsigned lobby=!strcmp(argv[1],"--xband-lobby-link-test");
    unsigned rematch=!strcmp(argv[1],"--xband-rematch-link-test");
    /* Deliberately loopback-only diagnostic. The public test key below is
     * never used for a LAN/account login or advertised as a private match. */
    if(argc!=10 || (strcmp(argv[2],"host") && strcmp(argv[2],"guest")) ||
       strncmp(argv[5],"127.0.0.1:",10) || (strncmp(argv[6],"127.0.0.1:",10) &&
       (strcmp(argv[2],"host") || strcmp(argv[6],"listen"))))return 2;
    char *end;unsigned long target=strtoul(argv[8],&end,10);if(*end || !*argv[8] || target>10000)return 2;
    uint64_t id=strtoull(argv[9],&end,16);if(*end || !id)return 2;
    unsigned role=!strcmp(argv[2],"guest");int result=1;
    uint8_t *rom=malloc(0x200000),*ram=malloc(65536);SuperFx *fx=NULL;DoomXbandUdp *udp=NULL;DoomXbandLink *link=NULL;
    FILE *f=NULL;if(!rom || !ram)goto done;
    f=fopen(argv[3],"rb");if(!f)goto done;
    int valid=fread(rom,1,0x200000,f)==0x200000 && fgetc(f)==EOF;fclose(f);f=NULL;if(!valid)goto done;
    f=fopen(argv[4],"rb");if(!f)goto done;
    valid=fread(ram,1,65536,f)==65536 && fgetc(f)==EOF;fclose(f);f=NULL;if(!valid)goto done;
    fx=superfx_create(rom,0x200000,ram,65536);if(!fx || !DoomXbandEngineSupported(fx))goto done;
    uint8_t key[32];for(unsigned i=0;i<32;i++)key[i]=(uint8_t)i;
    RecompLauncherCNetplayLaunch launch={0};const char *bind=argv[5],*peer=argv[6];
    if(lobby) {
        if(!LobbyTestLaunch(role,bind,peer,argv[7],&launch))goto done;
        if(strncmp(launch.bind_hostport,"0.0.0.0:",8) && strncmp(launch.bind_hostport,"127.0.0.1:",10))goto done;
        /* Confine this diagnostic's gameplay sockets to loopback too. */
        static char local_bind[64];const char *colon=strrchr(launch.bind_hostport,':');if(!colon)goto done;
        snprintf(local_bind,sizeof(local_bind),"127.0.0.1%s",colon);bind=local_bind;peer=launch.peer_hostport;
        char idtext[17];memcpy(idtext,launch.lan_launch_data+4,16);idtext[16]=0;id=strtoull(idtext,NULL,16);
        for(unsigned i=0;i<32;i++){char hex[3]={launch.lan_launch_data[20+i*2],launch.lan_launch_data[21+i*2],0};key[i]=(uint8_t)strtoul(hex,NULL,16);}
    }
    udp=!role && (!*peer || !strcmp(peer,"listen"))?DoomXbandUdpListen(bind,id,key):DoomXbandUdpOpen(bind,peer);if(!udp)goto done;
    DoomXbandLinkIO io=DoomXbandUdpIO(udp);
    uint64_t began=rnet_os_monotonic_ms();
    if(role)link=DoomXbandLinkGuest(fx,id,key,&io,2,began);
    else {
        DoomXbandPlayerContext fresh,other;unsigned removed;
        if(!DoomXbandPlayerCapture(fx,&fresh) || !DoomXbandLevelDeathmatch(fx,&removed))goto done;
        DoomXbandStart close={(int16_t)(Word(ram,fresh.object+8)+8),(int16_t)(Word(ram,fresh.object+12)+56),0xc000};
        if(rematch)close=(DoomXbandStart){2944,-4768,0x8000};
        if(!DoomXbandLevelAddPlayer(fx,&close,&other))goto done;
        Put(ram,fresh.object+20,0x4000);
        DoomXbandEngineState state;if(!DoomXbandEngineInit(&state,&fresh,&other,0))goto done;
        DoomXbandSimulation *sim=DoomXbandSimulationCreate(fx,&state,&fresh);if(!sim)goto done;
        link=DoomXbandLinkHost(sim,id,key,&io,2,began);if(!link)DoomXbandSimulationDestroy(sim);
    }
    if(!link)goto done;
    uint64_t next=began,finished=0;
    while(rnet_os_monotonic_ms()-began<45000) {
        uint64_t now=rnet_os_monotonic_ms();DoomXbandLinkPump(link,now);
        const DoomXbandEngineState *s=DoomXbandLinkWorld(link);
        if(s && s->ticks==target && (!rematch || DoomXbandLinkRound(link)==1) && (target || DoomXbandLinkRoundConfirmed(link))) {
            if(!finished)finished=now;
            if(now-finished>=(target?1500u:20000u) || (DoomXbandLinkStatus(link)==DOOM_XBAND_LINK_CLOSED &&
               (target || (now-finished>=19000 && DoomXbandLinkRoundConfirmed(link))))){result=0;break;}
        }
        if(DoomXbandLinkStatus(link)>=DOOM_XBAND_LINK_CLOSED)break;
        if(rematch && !DoomXbandLinkRound(link) && DoomXbandLinkRoundConfirmed(link))DoomXbandLinkRequestRematch(link);
        if(now>=next && DoomXbandLinkStatus(link)==DOOM_XBAND_LINK_PLAYING && s->ticks<target && !DoomXbandEngineRoundEnded(s)) {
            next=now+50;
            DoomXbandTickInput input={s->ticks<90?0x4000:0,0,0,0};
            if(rematch && !DoomXbandLinkRound(link))input=(DoomXbandTickInput){role?0x80:0,0,0,0};
            if(DoomXbandLinkInput(link,&input)<0 || DoomXbandLinkAdvance(link)<0)break;
        }
        rnet_os_sleep_micros(1000);
    }
    f=fopen(argv[7],"w");if(!f){result=1;goto done;}
    const DoomXbandEngineState *s=DoomXbandLinkWorld(link);
    fprintf(f,"{\"role\":%u,\"result\":%d,\"status\":%u,\"error\":%u,\"ticks\":%llu,\"crc32\":%u,\"frags\":[%u,%u],\"roundEnded\":%d,\"roundConfirmed\":%d,\"round\":%llu}\n",
        role,result,(unsigned)DoomXbandLinkStatus(link),(unsigned)DoomXbandLinkFailure(link),
        (unsigned long long)(s?s->ticks:0),DoomXbandLinkWorldCrc(link),s?s->players[0].frags:0,s?s->players[1].frags:0,
        DoomXbandEngineRoundEnded(s),DoomXbandLinkRoundConfirmed(link),(unsigned long long)DoomXbandLinkRound(link));
    fclose(f);f=NULL;
    if(!result) {
        uint8_t *world=malloc(DOOM_XBAND_SIMULATION_WIRE_SIZE);char path[4096];
        if(!world || snprintf(path,sizeof(path),"%s.world.bin",argv[7])>=(int)sizeof(path) ||
           !DoomXbandLinkSave(link,world,DOOM_XBAND_SIMULATION_WIRE_SIZE)){free(world);result=1;goto done;}
        f=fopen(path,"wb");if(!f){free(world);result=1;goto done;}
        if(fwrite(world,1,DOOM_XBAND_SIMULATION_WIRE_SIZE,f)!=DOOM_XBAND_SIMULATION_WIRE_SIZE)result=1;
        fclose(f);f=NULL;free(world);
    }
done:
    if(lobby)recomp_netplay_host_shutdown();
    if(f)fclose(f);
    DoomXbandLinkDestroy(link);DoomXbandUdpClose(udp);
    if(fx)superfx_destroy(fx);
    free(rom);free(ram);return result;
}
