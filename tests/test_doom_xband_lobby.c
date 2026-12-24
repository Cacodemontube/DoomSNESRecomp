#include "doom_xband_lobby.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);exit(1);}}while(0)
/* Tests choose a mode explicitly; the user's launcher preference is separate. */
static int Create(char *out,size_t capacity){return DoomXbandLobbyCreateMode(out,capacity,0);}
int main(void) {
    RecompLauncherCNetplayLaunch l={0};char error[256],other[128];
    CHECK(!Create(l.lan_launch_data,sizeof(l.lan_launch_data)));
    CHECK(!memcmp(l.lan_launch_data,"DXL3",4));
    CHECK(!Create(other,sizeof(other)) && strcmp(other,l.lan_launch_data));
    CHECK(Create(other,84)<0 && Create(NULL,128)<0);
    l.enabled=1;l.max_slots=l.player_count=2;l.occupied_mask=3;
    strcpy(l.bind_hostport,"127.0.0.1:27777");
    CHECK(DoomXbandLobbyValidate(&l,error,sizeof(error)) && !error[0]);
    CHECK(DoomXbandLobbyApply(&l,error,sizeof(error)));
    CHECK(!strcmp(getenv("DOOM_XBAND_INGAME_VOTE"),"1"));
    CHECK(!strcmp(getenv("DOOM_XBAND_UDP_ROLE"),"host") && !strcmp(getenv("DOOM_XBAND_ENGINE_PROBE"),"1"));
    CHECK(!strncmp(getenv("DOOM_XBAND_UDP_ID"),l.lan_launch_data+4,16) && strlen(getenv("DOOM_XBAND_UDP_ID"))==16);
    CHECK(!strcmp(getenv("DOOM_XBAND_UDP_KEY"),l.lan_launch_data+20));
    const char *boot=DoomXbandLobbyStartupScript();CHECK(boot);
    FILE *file=fopen(boot,"r");CHECK(file);char line[256];unsigned presses=0;
    while(fgets(line,sizeof(line),file)) {CHECK(!strstr(line,"quit") && !strstr(line,"force"));presses+=!strncmp(line,"press ",6);}
    fclose(file);CHECK(presses && !DoomXbandLobbyStartupScript());
    strcpy(l.bind_hostport,"0.0.0.0:0");strcpy(l.peer_hostport,"127.0.0.1:27777");l.local_slot=1;
    CHECK(DoomXbandLobbyApply(&l,error,sizeof(error)) && !strcmp(getenv("DOOM_XBAND_UDP_ROLE"),"guest"));
    RecompLauncherCNetplayLaunch good=l;
    for(int i=0;i<DOOM_XBAND_RULE_COUNT;++i) {
        const DoomXbandRoomRule *rule=DoomXbandRuleForVariant(i);
        l=good;l.session_variant=i;
        CHECK(!DoomXbandLobbyCreateMode(l.lan_launch_data,sizeof(l.lan_launch_data),rule->cooperative));
        CHECK(DoomXbandLobbyApply(&l,error,sizeof(error)) && DoomXbandLobbyRule()==rule);
        CHECK(!strcmp(getenv("DOOM_XBAND_MODE"),rule->cooperative?"coop":"deathmatch"));
        l.session_variant=!rule->cooperative;
        CHECK(!DoomXbandLobbyApply(&l,error,sizeof(error)) && DoomXbandLobbyRule()==rule);
        l.session_variant=DOOM_XBAND_RULE_COUNT;
        CHECK(!DoomXbandLobbyApply(&l,error,sizeof(error)) && DoomXbandLobbyRule()==rule);
        DoomXbandLobbyShutdown();CHECK(!DoomXbandLobbyRule());
    }
    l=good;CHECK(DoomXbandLobbyApply(&l,error,sizeof(error)));
    for(unsigned mode=0;mode<10;mode++) {
        l=good;
        if(mode==0)l.enabled=0;
        if(mode==1)l.player_count=3;
        if(mode==2)l.is_spectator=1;
        if(mode==3)l.lan_launch_data[0]=0;
        if(mode==4)l.lan_launch_data[20]='z';
        if(mode==5)memset(l.lan_launch_data+4,'0',16);
        if(mode==6)memset(l.lan_launch_data+20,'0',64);
        if(mode==7)memset(l.lan_launch_data,'1',sizeof(l.lan_launch_data));
        if(mode==8)strcpy(l.peer_hostport,"127.0.0.1:0");
        if(mode==9)l.force_input_relay=1;
        CHECK(!DoomXbandLobbyApply(&l,error,sizeof(error)) && error[0]);
        CHECK(!strcmp(getenv("DOOM_XBAND_UDP_ROLE"),"guest"));
    }
    l=good;CHECK(DoomXbandLobbySetLevel(9) && !DoomXbandLobbySetLevel(22));
    CHECK(!Create(l.lan_launch_data,sizeof(l.lan_launch_data)) && strlen(l.lan_launch_data)==87);
    CHECK(DoomXbandLobbyApply(&l,error,sizeof(error)) && !strcmp(getenv("DOOM_XBAND_VOTED_LEVEL"),"11") && strlen(getenv("DOOM_XBAND_UDP_KEY"))==64);
    strcpy(l.lan_launch_data+84,":ff");CHECK(!DoomXbandLobbyValidate(&l,error,sizeof(error)));
    DoomXbandLobbyShutdown();CHECK(!getenv("DOOM_XBAND_ENGINE_PROBE") || !*getenv("DOOM_XBAND_ENGINE_PROBE"));
    CHECK(!DoomXbandLobbyStartupScript());
    CHECK(!DoomXbandLobbyOffline(22,error,sizeof(error)));
    CHECK(DoomXbandLobbyOffline(14,error,sizeof(error)) && !error[0]);
    CHECK(!strcmp(getenv("DOOM_XBAND_OFFLINE_BOT"),"1") && !strcmp(getenv("DOOM_XBAND_VOTED_LEVEL"),"18"));
    CHECK(!getenv("DOOM_XBAND_UDP_ROLE") || !*getenv("DOOM_XBAND_UDP_ROLE"));
    unsigned direct_level=999;CHECK(!DoomXbandLobbyTakeOfflineDirect(NULL));
    if(!strcmp(getenv("DOOM_XBAND_INGAME_VOTE"),"0")) {
        CHECK(DoomXbandLobbyTakeOfflineDirect(&direct_level) && direct_level==18);
        CHECK(!DoomXbandLobbyTakeOfflineDirect(&direct_level) && !DoomXbandLobbyStartupScript());
    } else CHECK(!DoomXbandLobbyTakeOfflineDirect(&direct_level));
    CHECK(!DoomXbandLobbyOfflineMode(0,2,error,sizeof(error)));
    CHECK(DoomXbandLobbyOfflineMode(0,1,error,sizeof(error)));
    CHECK(!strcmp(getenv("DOOM_XBAND_MODE"),"coop") && !strcmp(getenv("DOOM_XBAND_OFFLINE_BOT"),"1"));
    CHECK(!getenv("DOOM_XBAND_UDP_ROLE") || !*getenv("DOOM_XBAND_UDP_ROLE"));
    l=good;CHECK(DoomXbandLobbyApply(&l,error,sizeof(error)) && !strcmp(getenv("DOOM_XBAND_OFFLINE_BOT"),"0"));
    CHECK(!DoomXbandLobbyTakeOfflineDirect(&direct_level));
    DoomXbandLobbyShutdown();CHECK(!getenv("DOOM_XBAND_OFFLINE_BOT") || !*getenv("DOOM_XBAND_OFFLINE_BOT"));
    CHECK(!getenv("DOOM_XBAND_INGAME_VOTE") || !*getenv("DOOM_XBAND_INGAME_VOTE"));
    l=good;memcpy(l.lan_launch_data,"DXL2",4);
    CHECK(DoomXbandLobbyApply(&l,error,sizeof(error)) && !strcmp(getenv("DOOM_XBAND_INGAME_VOTE"),"0"));
    DoomXbandLobbyShutdown();
    l=good;
    CHECK(!DoomXbandLobbyCreateMode(l.lan_launch_data,sizeof(l.lan_launch_data),1));
    CHECK(!DoomXbandLobbyValidate(&l,error,sizeof(error))); /* Settled room mode must agree. */
    l.session_variant=1;
    CHECK(!memcmp(l.lan_launch_data,"DXC1",4) && DoomXbandLobbyApply(&l,error,sizeof(error)));
    CHECK(!strcmp(getenv("DOOM_XBAND_MODE"),"coop") && !strcmp(getenv("DOOM_XBAND_INGAME_VOTE"),"1"));
    CHECK(DoomXbandLobbySetLevel(9));
    CHECK(!DoomXbandLobbyCreateMode(l.lan_launch_data,sizeof(l.lan_launch_data),1));
    CHECK(!memcmp(l.lan_launch_data,"DXC2",4) && DoomXbandLobbyApply(&l,error,sizeof(error)));
    CHECK(!strcmp(getenv("DOOM_XBAND_MODE"),"coop") && !strcmp(getenv("DOOM_XBAND_VOTED_LEVEL"),"11"));
    CHECK(!strcmp(getenv("DOOM_XBAND_INGAME_VOTE"),"0"));
    l.lan_launch_data[84]=0;CHECK(!DoomXbandLobbyValidate(&l,error,sizeof(error)));
    CHECK(DoomXbandLobbyCreateMode(other,sizeof(other),2)<0);
    DoomXbandLobbyShutdown();CHECK(!getenv("DOOM_XBAND_MODE") || !*getenv("DOOM_XBAND_MODE"));
    puts("Native LAN launch: DXL3 in-game vote, legacy developer launch, fresh credentials, host/guest configuration and malformed/spectator rejection passed");
    return 0;
}
