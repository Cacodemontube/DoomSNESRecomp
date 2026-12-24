#include "doom_xband_vote.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static void Exchange(DoomXbandVote *host,DoomXbandVote *guest,unsigned now) {
    char h[96],g[96];CHECK(DoomXbandVotePacket(host,h,sizeof(h)));
    /* Drop every third snapshot and fourth offer; both current states retry. */
    if(now%3)DoomXbandVoteReceive(guest,h);
    if(guest->nonce){CHECK(DoomXbandVotePacket(guest,g,sizeof(g)));if(now%4)DoomXbandVoteReceive(host,g);}
}
int main(void) {
    unsigned native[27]={0};
    for(unsigned level=0;level<22;level++) {
        const DoomXbandMapChoice *m=DoomXbandVoteMap(level);CHECK(m && m->name && *m->name && m->native_level<27 && !native[m->native_level]++);
        CHECK(m->native_level==(m->episode-1)*9+m->map-1);
        DoomXbandLottery l;CHECK(DoomXbandVoteResolve(level,level,123,&l));int done=0;
        CHECK(!l.steps && l.selected==level && DoomXbandVoteLotteryFrame(&l,0,&done)==level && done);
    }
    CHECK(!DoomXbandVoteMap(22));
    for(unsigned random=0;random<16;random++) {
        DoomXbandLottery l;CHECK(DoomXbandVoteResolve(0,21,random,&l));
        CHECK(l.steps==44+random && l.start==9 && l.selected==(9+44+random)%22);
        unsigned changes=0,previous=99;
        for(unsigned ms=0;ms<=l.duration_ms;ms++) {
            int done=0;unsigned frame=DoomXbandVoteLotteryFrame(&l,ms,&done);CHECK(frame<22 && done==(ms==l.duration_ms));
            if(frame!=previous){changes++;previous=frame;}
        }
        CHECK(changes==l.steps && previous==l.selected);
    }
    for(unsigned same=0;same<2;same++) {
        DoomXbandVote host,guest;DoomXbandVoteReset(&host,0);DoomXbandVoteReset(&guest,1);
        CHECK(DoomXbandVoteBegin(&host,1234,7));char stale[96];
        CHECK(DoomXbandVotePacket(&host,stale,sizeof(stale)) && DoomXbandVoteReceive(&guest,stale));
        CHECK(DoomXbandVoteChoose(&host,3,1) && DoomXbandVoteChoose(&guest,same?3:17,1));
        CHECK(!DoomXbandVoteChoose(&host,4,1));
        for(unsigned now=1;now<15000 && !DoomXbandVoteReady(&host);now++) {
            Exchange(&host,&guest,now);DoomXbandVoteAdvance(&host,now);DoomXbandVoteAdvance(&guest,now);
        }
        CHECK(DoomXbandVoteReady(&host) && guest.local_done && host.lottery.selected==guest.lottery.selected);
        DoomXbandVote snapshot=guest;CHECK(!DoomXbandVoteReceive(&guest,stale) && !memcmp(&snapshot,&guest,sizeof(guest)));
        CHECK(!DoomXbandVoteReceive(&guest,"DVB1:0000000000000000:00:00:3:00000000"));
    }
    puts("Voting: 22 retail maps, unanimous choices, original 44..59-step slowing lottery, lost/reordered messages, immutable confirmations and both-player completion passed");return 0;
}
