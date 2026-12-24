#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "doom_xband_lobby.h"
#include "doom_xband_settings.h"
#include "platform/rnet_platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int boot_pending,owned_launch;
static const DoomXbandRoomRule *lan_rule;
const DoomXbandRoomRule *DoomXbandLobbyRule(void) {return lan_rule;}
static int offline_direct_pending;
static unsigned offline_direct_level;
static unsigned voted_level,voted;
int DoomXbandLobbyBeginVote(DoomXbandVote *v) {
    uint8_t bytes[12];if(!v || rnet_os_random_bytes(bytes,sizeof(bytes)))return 0;
    uint64_t nonce=0;uint32_t random=0;
    for(unsigned i=0;i<8;i++)nonce|=(uint64_t)bytes[i]<<(i*8);
    for(unsigned i=0;i<4;i++)random|=(uint32_t)bytes[8+i]<<(i*8);
    return DoomXbandVoteBegin(v,nonce,random);
}
int DoomXbandLobbySetLevel(unsigned level){if(!DoomXbandVoteMap(level))return 0;voted_level=level;voted=1;return 1;}
int DoomXbandLobbyCreate(char *out,size_t capacity) {
    DoomXbandSettings options={0};
    if(!DoomXbandSettingsRead(DOOM_XBAND_SETTINGS_FILE,&options))return -1;
    return DoomXbandLobbyCreateMode(out,capacity,options.cooperative!=0);
}
int DoomXbandLobbyCreateMode(char *out,size_t capacity,unsigned cooperative) {
    uint8_t bytes[40];if(cooperative>1 || !out || capacity<(voted?88u:85u) || rnet_os_random_bytes(bytes,sizeof(bytes)))return -1;
    unsigned id=0,key=0;for(unsigned i=0;i<40;i++){if(i<8)id|=bytes[i];else key|=bytes[i];}
    if(!id || !key){memset(bytes,0,sizeof(bytes));return -1;}
    memcpy(out,cooperative?(voted?"DXC2":"DXC1"):(voted?"DXL2":"DXL3"),4);
    for(unsigned i=0;i<40;i++){out[4+i*2]="0123456789abcdef"[bytes[i]>>4];out[5+i*2]="0123456789abcdef"[bytes[i]&15];}
    out[84]=0;if(voted)snprintf(out+84,capacity-84,":%02x",voted_level);
    memset(bytes,0,sizeof(bytes));return 0;
}
static int Refuse(char *error,size_t capacity,const char *message){if(error && capacity)snprintf(error,capacity,"%s",message);return 0;}
int DoomXbandLobbyValidate(const RecompLauncherCNetplayLaunch *l,char *error,size_t capacity) {
    if(!l || !l->enabled || l->is_spectator || l->host_spectates || l->lobby_kind || l->force_input_relay || l->transport_host ||
       l->player_count!=2 || l->max_slots!=2 || l->local_slot<0 || l->local_slot>1)
        return Refuse(error,capacity,"Native multiplayer requires a two-player LAN room without spectators.");
    if(!memchr(l->lan_launch_data,0,sizeof(l->lan_launch_data)) ||
       !(((!memcmp(l->lan_launch_data,"DXL3",4) || !memcmp(l->lan_launch_data,"DXC1",4)) && strlen(l->lan_launch_data)==84) ||
         (!memcmp(l->lan_launch_data,"DXC2",4) && strlen(l->lan_launch_data)==87) ||
         (!memcmp(l->lan_launch_data,"DXL2",4) && (strlen(l->lan_launch_data)==84 || strlen(l->lan_launch_data)==87))))
        return Refuse(error,capacity,"Incompatible multiplayer session. Both players need the same version of DoomSNESRecomp.");
    const DoomXbandRoomRule *rule=DoomXbandRuleForVariant(l->session_variant);
    if(!rule || rule->cooperative!=(!memcmp(l->lan_launch_data,"DXC",3)))
        return Refuse(error,capacity,"The room's game mode and launch settings disagree. Recreate the room using the same build.");
    unsigned id=0,key=0;
    for(unsigned i=4;i<84;i++) {
        unsigned c=(unsigned char)l->lan_launch_data[i];
        if(!((c>='0' && c<='9') || (c>='a' && c<='f')))
            return Refuse(error,capacity,"The native match credentials are invalid. Create a new LAN match.");
        if(i<20)id|=c!='0';else key|=c!='0';
    }
    if(!id || !key)return Refuse(error,capacity,"The native match credentials are empty. Create a new LAN match.");
    if(l->lan_launch_data[84]) {
        const char *p=l->lan_launch_data+85;char *end;unsigned long level=strtoul(p,&end,16);
        if(l->lan_launch_data[84]!=':' || end!=p+2 || level>=22)return Refuse(error,capacity,"The selected multiplayer level is invalid.");
    }
    if(!memchr(l->bind_hostport,0,sizeof(l->bind_hostport)) || !memchr(l->peer_hostport,0,sizeof(l->peer_hostport)))
        return Refuse(error,capacity,"The LAN endpoint is invalid.");
    char host[128];rnet_u16 port;
    if(rnet_os_parse_hostport(l->bind_hostport,host,sizeof(host),&port) || (!l->peer_hostport[0] && !port) ||
       (l->peer_hostport[0] && (rnet_os_parse_hostport(l->peer_hostport,host,sizeof(host),&port) || !port)))
        return Refuse(error,capacity,"The LAN endpoint is invalid.");
    if(error && capacity)error[0]=0;
    return 1;
}
static int Set(const char *name,const char *value) {
#ifdef _WIN32
    return !_putenv_s(name,value);
#else
    return !setenv(name,value,1);
#endif
}
int DoomXbandLobbyApply(const RecompLauncherCNetplayLaunch *l,char *error,size_t capacity) {
    if(!DoomXbandLobbyValidate(l,error,capacity))return 0;
    offline_direct_pending=0;
    char id[17];memcpy(id,l->lan_launch_data+4,16);id[16]=0;
    char key[65];memcpy(key,l->lan_launch_data+20,64);key[64]=0;
    unsigned selected=l->lan_launch_data[84]?(unsigned)strtoul(l->lan_launch_data+85,NULL,16):0;
    char level[8];snprintf(level,sizeof(level),"%u",DoomXbandVoteMap(selected)->native_level);
    int ok=Set("DOOM_XBAND_OFFLINE_BOT","0") && Set("DOOM_XBAND_ENGINE_PROBE","0") && Set("DOOM_XBAND_FIXED_PROBE","1") &&
        Set("DOOM_XBAND_MODE",!memcmp(l->lan_launch_data,"DXC",3)?"coop":"deathmatch") &&
        Set("DOOM_XBAND_UDP_ROLE",l->peer_hostport[0]?"guest":"host") &&
        Set("DOOM_XBAND_UDP_BIND",l->bind_hostport) && Set("DOOM_XBAND_UDP_PEER",l->peer_hostport) &&
        Set("DOOM_XBAND_UDP_ID",id) && Set("DOOM_XBAND_UDP_KEY",key) && Set("DOOM_XBAND_VOTED_LEVEL",level) &&
        Set("DOOM_XBAND_PROBE_VIEW",l->peer_hostport[0]?"1":"0") &&
        Set("DOOM_XBAND_PROBE_START","1") && Set("DOOM_XBAND_PROBE_RETURN_FIRE","0") &&
        Set("DOOM_XBAND_ENGINE_PROBE","1") && Set("DOOM_XBAND_LAN_SESSION","1") &&
        Set("DOOM_XBAND_INGAME_VOTE",(!memcmp(l->lan_launch_data,"DXL3",4) || !memcmp(l->lan_launch_data,"DXC1",4))?"1":"0");
    if(!ok){Set("DOOM_XBAND_ENGINE_PROBE","0");return Refuse(error,capacity,"Could not configure the native LAN engine.");}
    lan_rule=DoomXbandRuleForVariant(l->session_variant);
    boot_pending=owned_launch=1;
    return 1;
}
int DoomXbandLobbyOffline(unsigned selected,char *error,size_t capacity) {
    return DoomXbandLobbyOfflineMode(selected,0,error,capacity);
}
int DoomXbandLobbyOfflineMode(unsigned selected,unsigned mode,char *error,size_t capacity) {
    const DoomXbandMapChoice *map=DoomXbandVoteMap(selected);
    if(!map || mode>1)return Refuse(error,capacity,"Choose a valid multiplayer mode and starting level.");
    DoomXbandLobbyShutdown();
    const char *network[]={"DOOM_XBAND_UDP_ROLE","DOOM_XBAND_UDP_BIND","DOOM_XBAND_UDP_PEER","DOOM_XBAND_UDP_ID","DOOM_XBAND_UDP_KEY","DOOM_XBAND_PROBE_VIEW","DOOM_XBAND_PROBE_PAD2"};
    for(unsigned i=0;i<sizeof(network)/sizeof(*network);i++)if(!Set(network[i],""))return Refuse(error,capacity,"Could not clear the previous match configuration.");
    char level[8];snprintf(level,sizeof(level),"%u",map->native_level);
    owned_launch=1;
    DoomXbandSettings options={0};
    if(!DoomXbandSettingsRead(DOOM_XBAND_SETTINGS_FILE,&options))return Refuse(error,capacity,"Could not read multiplayer preferences.");
    if(!Set("DOOM_XBAND_ENGINE_PROBE","1") || !Set("DOOM_XBAND_FIXED_PROBE","1") ||
       !Set("DOOM_XBAND_MODE",mode?"coop":"deathmatch") ||
       !Set("DOOM_XBAND_PROBE_START","1") || !Set("DOOM_XBAND_PROBE_RETURN_FIRE","0") ||
       !Set("DOOM_XBAND_VOTED_LEVEL",level) || !Set("DOOM_XBAND_OFFLINE_BOT","1") ||
       !Set("DOOM_XBAND_INGAME_VOTE",options.offline_vote?"1":"0")) {
        DoomXbandLobbyShutdown();return Refuse(error,capacity,"Could not configure the offline match.");
    }
    boot_pending=1;offline_direct_pending=!options.offline_vote;offline_direct_level=map->native_level;
    if(error && capacity)error[0]=0;return 1;
}
int DoomXbandLobbyTakeOfflineDirect(unsigned *native_level) {
    if(!native_level || !owned_launch || !offline_direct_pending)return 0;
    *native_level=offline_direct_level;offline_direct_pending=boot_pending=0;return 1;
}
const char *DoomXbandLobbyStartupScript(void) {
    if(!boot_pending)return NULL;
    boot_pending=0;
    FILE *file=fopen("xband-lan-boot.txt","w");if(!file)return NULL;
    int ok=fputs("wait 400\npress start 1\nwait 150\npress start 1\nwait 150\npress a 1\nwait 150\npress a 1\n",file)>=0;
    if(fclose(file))ok=0;
    return ok?"xband-lan-boot.txt":NULL;
}
int DoomXbandLobbyOwnsLaunch(void) {return owned_launch;}
void DoomXbandLobbyShutdown(void) {
    lan_rule=NULL;
    boot_pending=offline_direct_pending=0;offline_direct_level=0;voted=voted_level=0;
    if(!owned_launch)return;
    owned_launch=0;
    const char *names[]={"DOOM_XBAND_ENGINE_PROBE","DOOM_XBAND_FIXED_PROBE","DOOM_XBAND_LAN_SESSION","DOOM_XBAND_UDP_ROLE",
        "DOOM_XBAND_UDP_BIND","DOOM_XBAND_UDP_PEER","DOOM_XBAND_UDP_ID","DOOM_XBAND_UDP_KEY","DOOM_XBAND_PROBE_VIEW",
        "DOOM_XBAND_PROBE_START","DOOM_XBAND_PROBE_RETURN_FIRE","DOOM_XBAND_VOTED_LEVEL","DOOM_XBAND_OFFLINE_BOT","DOOM_XBAND_INGAME_VOTE","DOOM_XBAND_MODE"};
    for(unsigned i=0;i<sizeof(names)/sizeof(names[0]);i++)Set(names[i],"");
}
