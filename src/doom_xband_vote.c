#include "doom_xband_vote.h"
#include <stdio.h>
#include <string.h>
static const DoomXbandMapChoice maps[]={
    {"Hangar",1,1,0},{"Nuclear Plant",1,2,1},{"Toxin Refinery",1,3,2},
    {"Command Control",1,4,3},{"Phobos Lab",1,5,4},{"Computer Station",1,7,6},
    {"Phobos Anomaly",1,8,7},{"Military Base",1,9,8},{"Deimos Anomaly",2,1,9},
    {"Refinery",2,3,11},{"Deimos Lab",2,4,12},{"Halls of the Damned",2,6,14},
    {"Tower of Babel",2,8,16},{"Fortress of Mystery",2,9,17},{"Hell Keep",3,1,18},
    {"Slough of Despair",3,2,19},{"Pandemonium",3,3,20},{"House of Pain",3,4,21},
    {"Mt. Erebus",3,6,23},{"Limbo",3,7,24},{"Dis",3,8,25},{"Warrens",3,9,26}
};
const DoomXbandMapChoice *DoomXbandVoteMap(unsigned index){return index<DOOM_XBAND_LEVEL_COUNT?maps+index:NULL;}
static unsigned Duration(unsigned steps) {
    unsigned fields=0,interval=2;
    for(unsigned remaining=steps;remaining;remaining--){fields+=interval;if(!(remaining&15))interval*=2;}
    return (fields*1000+59)/60;
}
int DoomXbandVoteResolve(unsigned first,unsigned second,uint32_t random,DoomXbandLottery *out) {
    if(!out || first>=DOOM_XBAND_LEVEL_COUNT || second>=DOOM_XBAND_LEVEL_COUNT)return 0;
    DoomXbandLottery next={{first,second},first,0,first,0};
    if(first!=second){next.start=((first+second)/2+21)%22;next.steps=44+(random&15);next.selected=(next.start+next.steps)%22;next.duration_ms=Duration(next.steps);}
    *out=next;return 1;
}
unsigned DoomXbandVoteLotteryFrame(const DoomXbandLottery *l,uint64_t elapsed,int *complete) {
    if(complete)*complete=0;
    if(!l || l->selected>=22 || l->start>=22 || l->steps>59)return 0;
    if(!l->steps || elapsed>=l->duration_ms){if(complete)*complete=1;return l->selected;}
    unsigned index=l->start,interval=2,total_fields=0;
    for(unsigned remaining=l->steps;remaining;remaining--) {
        index=(index+1)%22;total_fields+=interval;
        if(elapsed*60<(uint64_t)total_fields*1000)return index;
        if(!(remaining&15))interval*=2;
    }
    if(complete)*complete=1;
    return l->selected;
}
void DoomXbandVoteReset(DoomXbandVote *v,unsigned role){if(v){memset(v,0,sizeof(*v));v->role=role;}}
int DoomXbandVoteBegin(DoomXbandVote *v,uint64_t nonce,uint32_t random) {
    if(!v || v->role || !nonce)return 0;
    DoomXbandVoteReset(v,0);v->nonce=nonce;v->random=random;return 1;
}
int DoomXbandVoteChoose(DoomXbandVote *v,unsigned choice,int confirm) {
    if(!v || !v->nonce || v->role>1 || v->local_locked || choice>=22 || v->animating)return 0;
    v->local_choice=choice;v->local_locked=confirm!=0;
    if(!v->role){v->choices[0]=choice;if(confirm)v->locked|=1;}
    return 1;
}
int DoomXbandVotePacket(const DoomXbandVote *v,char *out,size_t capacity) {
    if(!v || !v->nonce || !out || !capacity || v->role>1)return 0;
    int n=v->role?snprintf(out,capacity,"DVO1:%016llx:%02x:%u:%u",(unsigned long long)v->nonce,v->local_choice,v->local_locked,v->local_done):
        snprintf(out,capacity,"DVB1:%016llx:%02x:%02x:%u:%08x",(unsigned long long)v->nonce,v->choices[0],v->choices[1],v->locked,v->random);
    return n>0 && (size_t)n<capacity;
}
int DoomXbandVoteReceive(DoomXbandVote *v,const char *packet) {
    if(!v || !packet || v->role>1)return 0;
    size_t length=0;while(length<DOOM_XBAND_VOTE_PACKET_SIZE && packet[length])length++;
    if(length==DOOM_XBAND_VOTE_PACKET_SIZE)return 0;
    unsigned long long nonce;unsigned a,b,mask,random;int end=0;
    DoomXbandVote next=*v;
    if(!v->role) {
        if(sscanf(packet,"DVO1:%16llx:%2x:%1u:%1u%n",&nonce,&a,&mask,&b,&end)!=4 || (size_t)end!=length ||
           !v->nonce || (uint64_t)nonce!=v->nonce || a>=22 || mask>1 || b>1)return 0;
        if((v->locked&2) && (a!=v->choices[1] || !mask))return 0;
        next.choices[1]=a;if(mask)next.locked|=2;
        if(b && mask && next.locked==3)next.remote_done=1;
    } else {
        if(sscanf(packet,"DVB1:%16llx:%2x:%2x:%1u:%8x%n",&nonce,&a,&b,&mask,&random,&end)!=5 || (size_t)end!=length ||
           !nonce || (v->nonce && v->nonce!=(uint64_t)nonce) || a>=22 || b>=22 || mask>3 ||
           (mask&v->locked)!=v->locked || (v->nonce && v->random!=random))return 0;
        if((mask&2) && (!v->local_locked || b!=v->local_choice))return 0;
        if((v->locked&1) && a!=v->choices[0])return 0;
        next.nonce=(uint64_t)nonce;next.random=random;next.choices[0]=a;next.choices[1]=b;next.locked=mask;
    }
    *v=next;return 1;
}
void DoomXbandVoteAdvance(DoomXbandVote *v,uint64_t now) {
    if(!v || v->locked!=3 || v->local_done)return;
    if(!v->animating) {
        if(!DoomXbandVoteResolve(v->choices[0],v->choices[1],v->random,&v->lottery))return;
        v->animating=1;v->began=now;
    }
    int complete=0;DoomXbandVoteLotteryFrame(&v->lottery,now>=v->began?now-v->began:0,&complete);
    v->local_done=complete!=0;
}
int DoomXbandVoteReady(const DoomXbandVote *v){return v && !v->role && v->locked==3 && v->local_done && v->remote_done;}
