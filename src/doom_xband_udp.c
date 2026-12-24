#include "doom_xband_udp.h"
#include "platform/rnet_platform.h"
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <errno.h>
#endif
struct DoomXbandUdp {rnet_socket socket;struct sockaddr_in peer;uint64_t id;uint8_t key[32];unsigned port,connected;DoomXbandUdpAuthenticate *authenticate;};
static int Transient(int receiving) {
    int error=rnet_os_last_error();
#ifdef _WIN32
    return error==WSAEWOULDBLOCK || error==WSAENOBUFS || (receiving && (error==WSAEMSGSIZE || error==WSAECONNRESET));
#else
    return error==EAGAIN || error==EWOULDBLOCK || error==ENOBUFS || error==EINTR || (receiving && error==ECONNREFUSED);
#endif
}
static int Send(void *context,const uint8_t *data,size_t size) {
    DoomXbandUdp *u=context;if(!u->connected)return 0;
    int n=rnet_os_sendto(u->socket,data,size,&u->peer);
    return n==(int)size || (n<0 && Transient(0))?0:-1;
}
static int Receive(void *context,uint8_t *data,size_t capacity) {
    DoomXbandUdp *u=context;
    for(unsigned i=0;i<32;i++) {
        struct sockaddr_in from;int would_block=0;
        int n=rnet_os_recvfrom(u->socket,data,capacity,&from,&would_block);
        if(would_block)return 0;
        if(n<0){if(Transient(1))continue;return -1;}
        if(!u->connected) {
            if(from.sin_family!=AF_INET || !from.sin_port ||
               !u->authenticate(u->id,u->key,data,(size_t)n))continue;
            u->peer=from;u->connected=1;memset(u->key,0,sizeof(u->key));
        }
        if(from.sin_family==u->peer.sin_family && from.sin_port==u->peer.sin_port &&
           from.sin_addr.s_addr==u->peer.sin_addr.s_addr)return n;
    }
    return 0;
}
static DoomXbandUdp *Open(const char *bind,const char *peer,uint64_t id,const uint8_t *key,DoomXbandUdpAuthenticate *authenticate) {
    if(!bind || (!peer && (!id || !key || !authenticate)))return NULL;
    rnet_os_startup();char host[128];rnet_u16 port;struct sockaddr_in address,other;
    if(rnet_os_parse_hostport(bind,host,sizeof(host),&port) || rnet_os_resolve_sockaddr(host,port,&address))return NULL;
    if(peer && (rnet_os_parse_hostport(peer,host,sizeof(host),&port) || !port || rnet_os_resolve_sockaddr(host,port,&other)))return NULL;
    if(!peer){unsigned nonzero=0;for(unsigned i=0;i<32;i++)nonzero|=key[i];if(!nonzero)return NULL;}
    DoomXbandUdp *u=calloc(1,sizeof(*u));if(!u)return NULL;
    if(peer){u->peer=other;u->connected=1;}else{u->id=id;memcpy(u->key,key,32);u->authenticate=authenticate;}
    u->socket=rnet_os_socket_create_dgram();
    if(!rnet_os_socket_valid(u->socket)){free(u);return NULL;}
#ifdef _WIN32
    BOOL exclusive=TRUE;
    if(setsockopt(u->socket,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,(const char *)&exclusive,sizeof(exclusive)))goto fail;
#endif
    if(rnet_os_bind(u->socket,&address) || rnet_os_set_nonblocking(u->socket))goto fail;
#ifdef _WIN32
    int length=sizeof(address);
#else
    socklen_t length=sizeof(address);
#endif
    if(getsockname(u->socket,(struct sockaddr *)&address,&length))goto fail;
    u->port=ntohs(address.sin_port);
    (void)rnet_os_setsockopt_recvbuf(u->socket,256*1024);return u;
fail:
    DoomXbandUdpClose(u);return NULL;
}
DoomXbandUdp *DoomXbandUdpOpen(const char *bind,const char *peer){return Open(bind,peer,0,NULL,NULL);}
DoomXbandUdp *DoomXbandUdpListen(const char *bind,uint64_t id,const uint8_t key[32]){return Open(bind,NULL,id,key,DoomXbandLinkGuestHello);}
DoomXbandUdp *DoomXbandUdpListenAuthenticated(const char *bind,uint64_t id,const uint8_t key[32],DoomXbandUdpAuthenticate *authenticate){return Open(bind,NULL,id,key,authenticate);}
unsigned DoomXbandUdpPort(const DoomXbandUdp *u){return u?u->port:0;}
int DoomXbandUdpConnected(const DoomXbandUdp *u){return u && u->connected;}
void DoomXbandUdpClose(DoomXbandUdp *u) {if(u){rnet_os_socket_destroy(&u->socket);memset(u->key,0,sizeof(u->key));free(u);}}
DoomXbandLinkIO DoomXbandUdpIO(DoomXbandUdp *u){return (DoomXbandLinkIO){u,Send,Receive};}
uint64_t DoomXbandUdpNow(void){return rnet_os_monotonic_ms();}
