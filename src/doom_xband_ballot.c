#include "doom_xband_ballot.h"
#include "doom_xband_settings.h"
#include <stdlib.h>
#include <string.h>
enum { Header=16,Mac=32,PacketMax=Header+DOOM_XBAND_VOTE_PACKET_SIZE+Mac };
struct DoomXbandBallot {
    DoomXbandVote vote;
    DoomXbandLinkIO io;
    uint64_t id,now,created,started,last_tx,last_rx;
    uint8_t key[32];
    unsigned role,connected,sent,transferred,playing,failed,peer_returned;
    unsigned difficulty,difficulty_received,frag_limit,pickup_rules;
};
static uint64_t U64(const uint8_t *p){uint64_t n=0;for(unsigned i=0;i<8;i++)n|=(uint64_t)p[i]<<(i*8);return n;}
static void W64(uint8_t *p,uint64_t n){for(unsigned i=0;i<8;i++)p[i]=(uint8_t)(n>>(i*8));}
static int Authenticate(uint64_t id,const uint8_t key[32],unsigned role,const uint8_t *p,size_t size) {
    if(!id || !key || !p || size<Header+Mac+4 || size>=PacketMax || memcmp(p,"DXV1",4) ||
       U64(p+4)!=id || p[12]!=role || p[13]!=3 || (p[15]&7)>4 ||
       (p[15]>>5)>DOOM_XBAND_PICKUP_MASK || p[14]!=size-Header-Mac)return 0;
    uint8_t mac[32];DoomXbandLinkMac(key,p,size-Mac,mac);
    unsigned difference=0;for(unsigned i=0;i<32;i++)difference|=mac[i]^p[size-Mac+i];
    return !difference && !memchr(p+Header,0,size-Header-Mac);
}
int DoomXbandBallotGuestPacket(uint64_t id,const uint8_t key[32],const uint8_t *p,size_t size) {
    return Authenticate(id,key,1,p,size) && ((p[14]==4 && !memcmp(p+Header,"DVH1",4)) ||
        (p[14]>5 && !memcmp(p+Header,"DVO1:",5)));
}
DoomXbandBallot *DoomXbandBallotCreate(unsigned role,uint64_t id,const uint8_t key[32],
                                     const DoomXbandLinkIO *io,uint64_t now) {
    if(role>1 || !id || !key || !io || !io->send || !io->receive)return NULL;
    unsigned nonzero=0;for(unsigned i=0;i<32;i++)nonzero|=key[i];if(!nonzero)return NULL;
    DoomXbandBallot *b=calloc(1,sizeof(*b));if(!b)return NULL;
    b->role=role;b->id=id;b->io=*io;b->now=b->created=b->last_rx=now;b->difficulty=2;memcpy(b->key,key,32);
    DoomXbandVoteReset(&b->vote,role);
    if(!role) {
        uint32_t random=0;for(unsigned i=0;i<4;i++)random|=(uint32_t)key[i]<<(i*8);
        DoomXbandVoteBegin(&b->vote,id,random);
    }
    return b;
}
void DoomXbandBallotDestroy(DoomXbandBallot *b){if(b){memset(b,0,sizeof(*b));free(b);}}
int DoomXbandBallotSetDifficulty(DoomXbandBallot *b,unsigned difficulty) {
    if(!b || b->role || b->sent || b->connected || difficulty>4)return 0;
    b->difficulty=difficulty;return 1;
}
unsigned DoomXbandBallotDifficulty(const DoomXbandBallot *b){return b?b->difficulty:2;}
int DoomXbandBallotSetFragLimit(DoomXbandBallot *b,unsigned limit) {
    if(!b || b->role || b->sent || b->connected || (limit!=0 && limit!=5 && limit!=10 && limit!=20))return 0;
    b->frag_limit=limit;return 1;
}
unsigned DoomXbandBallotFragLimit(const DoomXbandBallot *b){return b?b->frag_limit:0;}
int DoomXbandBallotSetPickupRules(DoomXbandBallot *b,unsigned rules) {
    if(!b || b->role || b->sent || b->connected || rules>DOOM_XBAND_PICKUP_MASK)return 0;
    b->pickup_rules=rules;return 1;
}
unsigned DoomXbandBallotPickupRules(const DoomXbandBallot *b){return b?b->pickup_rules:0;}
static void SendText(DoomXbandBallot *b,const char *text) {
    unsigned length=(unsigned)strlen(text);uint8_t packet[PacketMax]={0};
    memcpy(packet,"DXV1",4);W64(packet+4,b->id);packet[12]=(uint8_t)b->role;packet[13]=3;packet[14]=(uint8_t)length;
    unsigned finish=b->frag_limit==5?1:b->frag_limit==10?2:b->frag_limit==20?3:0;
    packet[15]=(uint8_t)(b->difficulty|(finish<<3)|(b->pickup_rules<<5));
    memcpy(packet+Header,text,length);DoomXbandLinkMac(b->key,packet,Header+length,packet+Header+length);
    if(b->io.send(b->io.context,packet,Header+length+Mac))b->failed=1;
}
/* The gameplay link has its own goodbye, but it doesn't exist during the
 * first vote. Use the same authenticated ballot envelope for early exits.
 * Repeat this final datagram because the departing peer cannot retry later. */
void DoomXbandBallotReturn(DoomXbandBallot *b) {
    if(!b || b->peer_returned)return;
    for(unsigned i=0;i<3;i++)SendText(b,"DVR1");
}
int DoomXbandBallotPeerReturned(const DoomXbandBallot *b){return b && b->peer_returned;}
static void Send(DoomXbandBallot *b) {
    if(b->failed || b->playing || (b->sent && b->now-b->last_tx<100))return;
    char text[DOOM_XBAND_VOTE_PACKET_SIZE];
    if(b->role && !b->vote.nonce)memcpy(text,"DVH1",5);
    else if(!DoomXbandVotePacket(&b->vote,text,sizeof(text)))return;
    SendText(b,text);
    b->sent=1;b->last_tx=b->now;
}
static void Receive(DoomXbandBallot *b,const uint8_t *packet,size_t size) {
    if(!Authenticate(b->id,b->key,b->role^1,packet,size))return;
    if(packet[14]==4 && !memcmp(packet+Header,"DVR1",4)){b->peer_returned=1;return;}
    if(b->role) {
        static const unsigned limits[]={0,5,10,20};
        unsigned difficulty=packet[15]&7,limit=limits[(packet[15]>>3)&3],rules=packet[15]>>5;
        if(b->difficulty_received && (b->difficulty!=difficulty || b->frag_limit!=limit ||
                                      b->pickup_rules!=rules)){b->failed=1;return;}
        b->difficulty=difficulty;b->frag_limit=limit;b->pickup_rules=rules;b->difficulty_received=1;
    }
    char text[DOOM_XBAND_VOTE_PACKET_SIZE];unsigned length=packet[14];
    memcpy(text,packet+Header,length);text[length]=0;
    if(!b->role && !strcmp(text,"DVH1")) {
        /* A delayed greeting must not reset the timer or confirmed votes. */
    } else if(!DoomXbandVoteReceive(&b->vote,text))return;
    if(!b->connected){b->connected=1;b->started=b->now;}
    b->last_rx=b->now;
}
static int ProxySend(void *context,const uint8_t *data,size_t size) {
    DoomXbandBallot *b=context;return b->io.send(b->io.context,data,size);
}
static int ProxyReceive(void *context,uint8_t *data,size_t capacity) {
    DoomXbandBallot *b=context;
    for(unsigned n=0;n<32;n++) {
        int size=b->io.receive(b->io.context,data,capacity);if(size<=0)return size;
        if(size>=4 && !memcmp(data,"DXV1",4)){Receive(b,data,(size_t)size);continue;}
        return size;
    }
    return 0;
}
static void Drain(DoomXbandBallot *b,int loading) {
    if(!b || b->transferred || b->failed || b->peer_returned)return;
    uint8_t packet[DOOM_XBAND_LINK_PACKET_MAX];
    for(unsigned n=0;n<32;n++) {
        int size=b->io.receive(b->io.context,packet,sizeof(packet));
        if(size<0){b->failed=1;return;}if(!size)break;
        // Greetings and votes repeat. During native startup only process a
        // goodbye so the ballot clock cannot start before the menu is ready.
        if(loading && (size!=Header+4+Mac || memcmp(packet+Header,"DVR1",4)))continue;
        Receive(b,packet,(size_t)size);
        if(b->peer_returned)return;
    }
}
void DoomXbandBallotPollReturn(DoomXbandBallot *b){Drain(b,1);}
void DoomXbandBallotPump(DoomXbandBallot *b,uint64_t now) {
    if(!b || b->failed)return;
    if(now<b->now){b->failed=1;return;}b->now=now;
    Drain(b,0);
    if(b->failed || b->peer_returned)return;
    if(b->connected && !b->vote.local_locked && now-b->started>=15000)
        DoomXbandVoteChoose(&b->vote,b->vote.local_choice,1);
    DoomXbandVoteAdvance(&b->vote,now);
    if(!b->playing && ((!b->connected && now-b->created>120000) ||
       (b->connected && !DoomXbandBallotComplete(b) && now-b->last_rx>15000)))b->failed=1;
    Send(b);
}
int DoomXbandBallotChoose(DoomXbandBallot *b,unsigned choice,int confirm) {
    return b && !b->failed && b->connected && DoomXbandVoteChoose(&b->vote,choice,confirm);
}
const DoomXbandVote *DoomXbandBallotVote(const DoomXbandBallot *b){return b?&b->vote:NULL;}
int DoomXbandBallotComplete(const DoomXbandBallot *b) {
    return b && !b->failed && (b->role?b->vote.local_done:DoomXbandVoteReady(&b->vote));
}
int DoomXbandBallotFailed(const DoomXbandBallot *b){return !b || b->failed;}
int DoomXbandBallotConnected(const DoomXbandBallot *b){return b && b->connected;}
unsigned DoomXbandBallotSeconds(const DoomXbandBallot *b) {
    if(!b || !b->connected)return 15;
    uint64_t elapsed=b->now-b->started;return elapsed>=15000?0:(unsigned)((15000-elapsed+999)/1000);
}
DoomXbandLinkIO DoomXbandBallotTransfer(DoomXbandBallot *b) {
    if(!DoomXbandBallotComplete(b))return (DoomXbandLinkIO){0};
    b->transferred=1;return (DoomXbandLinkIO){b,ProxySend,ProxyReceive};
}
void DoomXbandBallotPlaying(DoomXbandBallot *b){if(b)b->playing=1;}
