#include "doom_xband_bot.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(void) {
    uint8_t map[35]={0};DoomBotState s;
    DoomBotObservation o={map,7,5,1,1,4,1,0,100,50,1,1,0x5ab4,0x5600};
    DoomBotReset(&s,42);
    DoomBotDecision d={0};
    for(int i=0;i<5;i++)d=DoomBotThink(&s,&o);
    CHECK(d.fire && d.packet.target==0x5ab4 && (d.packet.joy_timing&0x4000));
    o.ammo=0;d=DoomBotThink(&s,&o);CHECK(!d.fire && d.mode==DoomBotRetreat);
    o.ammo=50;o.health=10;d=DoomBotThink(&s,&o);
    CHECK(!d.fire && d.mode==DoomBotRetreat && (d.next_x!=o.x || d.next_y!=o.y));
    o.health=0;d=DoomBotThink(&s,&o);CHECK(d.mode==DoomBotDead && !d.fire && d.next_x==o.x);
    o.health=100;o.enemy_x=5;for(int y=0;y<4;y++)map[y*7+3]=1;
    CHECK(!DoomBotCanSee(&o));
    DoomBotReset(&s,42);s.memory=120;s.seen_x=5;s.seen_y=1;
    int gap=0;
    for(int n=0;n<40;n++) {
        d=DoomBotThink(&s,&o);
        CHECK(!map[d.next_y*7+d.next_x]);
        CHECK(abs(d.next_x-o.x)+abs(d.next_y-o.y)<=1);
        if(o.x==3 && o.y==4)gap=1;
        if(d.mode==DoomBotAttack)break;
        o.x=d.next_x;o.y=d.next_y;
    }
    CHECK(gap && d.mode==DoomBotAttack);
    o.enemy_visible=0;DoomBotReset(&s,7);DoomBotState b=s;
    for(int n=0;n<1000;n++) {
        DoomBotDecision a=DoomBotThink(&s,&o);
        DoomBotObservation hidden=o;hidden.enemy_x=0;hidden.enemy_y=0;
        DoomBotDecision c=DoomBotThink(&b,&hidden);
        CHECK(!memcmp(&a,&c,sizeof(a)));CHECK(!a.fire);
        o.x=a.next_x;o.y=a.next_y;
    }
    memset(map,1,sizeof(map));map[8]=0;o.x=o.y=1;o.enemy_visible=1;
    DoomBotReset(&s,1);d=DoomBotThink(&s,&o);CHECK(d.mode==DoomBotBlocked && d.next_x==1 && d.next_y==1);
    o.width=33;d=DoomBotThink(&s,&o);CHECK(!d.fire && d.mode==DoomBotBlocked);
    puts("Bot: maze routing, visibility, aiming, retreat, death, confinement and deterministic hidden-target tests passed");return 0;
}
