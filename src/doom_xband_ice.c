#include "doom_xband_ice.h"
#include "ice/rnet_ice_internal.h"
#include "auth/rnet_sha256.h"
#include <stdlib.h>
#include <string.h>
struct DoomXbandIce {
    RNetIceAgent *agent;
    DoomXbandIceSignal *emit;
    void *context;
    unsigned role,local_valid,remote_valid,failed;
    char credentials[2][2][256]; /* local/remote, username/password */
};
static int Credentials(const char *sdp,char out[2][256]) {
    unsigned found=0;char next[2][256]={{0}};
    for(const char *line=sdp;*line;) {
        const char *end=strchr(line,'\n');if(!end)end=line+strlen(line);
        size_t size=(size_t)(end-line);if(size && line[size-1]=='\r')size--;
        const char *prefix[2]={"a=ice-ufrag:","a=ice-pwd:"};
        for(unsigned i=0;i<2;i++) {
            size_t length=strlen(prefix[i]);
            if(size>=length && !memcmp(line,prefix[i],length)) {
                size_t n=size-length;
                if((found&(1u<<i)) || !n || n>=256)return 0;
                memcpy(next[i],line+length,n);next[i][n]=0;found|=1u<<i;
            }
        }
        line=*end?end+1:end;
    }
    if(found!=3)return 0;
    memcpy(out,next,sizeof(next));return 1;
}
static void Emit(const RNetSignal *signal,void *context) {
    DoomXbandIce *ice=context;
    if(signal->type==RNET_SIGNAL_LOCAL_SDP) {
        if(!memchr(signal->text,0,sizeof(signal->text)) || !Credentials(signal->text,ice->credentials[0])) {ice->failed=1;return;}
        ice->local_valid=1;
    }
    ice->emit(signal,ice->context);
}
static int Connected(const DoomXbandIce *ice) {
    RNetIceState state=DoomXbandIceState(ice);
    return state==RNET_ICE_STATE_CONNECTED || state==RNET_ICE_STATE_COMPLETED;
}
static int Send(void *context,const uint8_t *data,size_t size) {
    DoomXbandIce *ice=context;
    if(!ice || !data || !size || size>DOOM_XBAND_LINK_PACKET_MAX ||
       DoomXbandIceState(ice)==RNET_ICE_STATE_FAILED)return -1;
    /* The ballot/link retries unreliable datagrams while ICE gathers. */
    if(!Connected(ice))return 0;
    return rnet_ice_agent_send(ice->agent,data,size)==(int)size?0:-1;
}
static int Receive(void *context,uint8_t *data,size_t capacity) {
    DoomXbandIce *ice=context;
    if(!ice || !data || !capacity || DoomXbandIceState(ice)==RNET_ICE_STATE_FAILED)return -1;
    /* The ICE queue currently stores at most 2048 bytes. Read a complete
     * entry before applying the title bound: never turn a truncated datagram
     * into a valid-looking authenticated packet. Bound draining per frame. */
    uint8_t packet[65536];
    for(unsigned i=0;i<32;i++) {
        size_t size=0;
        if(rnet_ice_agent_recv(ice->agent,packet,sizeof(packet),&size) || !size)return 0;
        if(size>DOOM_XBAND_LINK_PACKET_MAX || size>capacity)continue;
        memcpy(data,packet,size);return (int)size;
    }
    return 0;
}
DoomXbandIce *DoomXbandIceOpen(const RNetIceConfig *config,DoomXbandIceSignal *emit,void *context) {
    if(!config || !emit || (config->force_relay &&
       (!config->turn_host || !*config->turn_host || !config->turn_port)))return NULL;
    DoomXbandIce *ice=calloc(1,sizeof(*ice));if(!ice)return NULL;
    ice->emit=emit;ice->context=context;ice->role=config->controlling?0:1;
    ice->agent=rnet_ice_agent_create(config,Emit,ice);
    if(!ice->agent || rnet_ice_agent_start_gathering(ice->agent)) {DoomXbandIceClose(ice);return NULL;}
    return ice;
}
void DoomXbandIceClose(DoomXbandIce *ice){if(ice){rnet_ice_agent_destroy(ice->agent);memset(ice,0,sizeof(*ice));free(ice);}}
void DoomXbandIcePump(DoomXbandIce *ice){if(ice)rnet_ice_agent_poll(ice->agent);}
int DoomXbandIcePushSignal(DoomXbandIce *ice,const RNetSignal *signal) {
    if(!ice || !signal || !memchr(signal->text,0,sizeof(signal->text)) ||
       (signal->type!=RNET_SIGNAL_REMOTE_SDP && signal->type!=RNET_SIGNAL_REMOTE_CANDIDATE &&
        signal->type!=RNET_SIGNAL_GATHERING_DONE))return 0;
    if(signal->type==RNET_SIGNAL_REMOTE_SDP) {
        if(!Credentials(signal->text,ice->credentials[1]))return 0;
        ice->remote_valid=1;
    }
    rnet_ice_agent_push_signal(ice->agent,signal);return 1;
}
RNetIceState DoomXbandIceState(const DoomXbandIce *ice){return ice && !ice->failed?rnet_ice_agent_state(ice->agent):RNET_ICE_STATE_FAILED;}
void DoomXbandIcePath(const DoomXbandIce *ice,char *out,size_t capacity) {
    if(!out || !capacity)return;
    out[0]=0;
    if(!ice)return;
    rnet_ice_agent_selected_info(ice->agent,out,capacity,NULL,0,NULL,0);
}
DoomXbandLinkIO DoomXbandIceIO(DoomXbandIce *ice){return (DoomXbandLinkIO){ice,Send,Receive};}
int DoomXbandIceMatch(const DoomXbandIce *ice,uint32_t session,uint64_t *id,uint8_t key[32]) {
    if(!ice || !session || !id || !key || !Connected(ice) || !ice->local_valid || !ice->remote_valid)return 0;
    const char *domain="DoomSNESRecomp XBAND ICE match v1";
    uint8_t wire_session[4];for(unsigned i=0;i<4;i++)wire_session[i]=(uint8_t)(session>>(8*i));
    rnet_sha256_ctx hash;uint8_t digest[32];rnet_sha256_init(&hash);
    rnet_sha256_update(&hash,(const uint8_t *)domain,strlen(domain));
    rnet_sha256_update(&hash,wire_session,sizeof(wire_session));
    for(unsigned role=0;role<2;role++)for(unsigned field=0;field<2;field++) {
        const char *credential=ice->credentials[role^ice->role][field];
        uint8_t length=(uint8_t)strlen(credential);
        rnet_sha256_update(&hash,&length,1);rnet_sha256_update(&hash,(const uint8_t *)credential,length);
    }
    rnet_sha256_final(&hash,key);
    /* Domain separation keeps the public match identifier from exposing a
     * prefix of the authentication key used by the ballot/native link. */
    rnet_sha256_init(&hash);rnet_sha256_update(&hash,key,32);
    rnet_sha256_final(&hash,digest);uint64_t value=0;
    for(unsigned i=0;i<8;i++)value|=(uint64_t)digest[i]<<(8*i);
    *id=value?value:1;memset(digest,0,sizeof(digest));return 1;
}
