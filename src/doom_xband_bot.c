#include "doom_xband_bot.h"
#include <string.h>
#include <stdlib.h>
static int Valid(const DoomBotObservation *o) {
    return o && o->walls && o->width>0 && o->width<=32 && o->height>0 && o->height<=32;
}
static int Open(const DoomBotObservation *o,int x,int y) {
    return Valid(o) && x>=0 && y>=0 && x<(int)o->width && y<(int)o->height && !o->walls[y*o->width+x];
}
void DoomBotReset(DoomBotState *s,uint32_t seed) {
    memset(s,0,sizeof(*s));s->seed=seed?seed:1;s->goal_x=s->last_x=-1;
}
static uint32_t Random(DoomBotState *s) {
    s->seed^=s->seed<<13;s->seed^=s->seed>>17;s->seed^=s->seed<<5;return s->seed;
}
int DoomBotCanSee(const DoomBotObservation *o) {
    if(!Valid(o) || !o->enemy_visible || !o->enemy_alive || !Open(o,o->x,o->y) || !Open(o,o->enemy_x,o->enemy_y))return 0;
    int x=o->x,y=o->y,dx=abs(o->enemy_x-x),dy=-abs(o->enemy_y-y);
    int sx=x<o->enemy_x?1:-1,sy=y<o->enemy_y?1:-1,err=dx+dy;
    for(;;) {
        if(!Open(o,x,y))return 0;
        if(x==o->enemy_x && y==o->enemy_y)return 1;
        int e=err*2,nx=x,ny=y;
        if(e>=dy){err+=dy;nx+=sx;}if(e<=dx){err+=dx;ny+=sy;}
        /* A diagonal ray cannot pass between touching solid corners. */
        if(nx!=x && ny!=y && (!Open(o,nx,y) || !Open(o,x,ny)))return 0;
        x=nx;y=ny;
    }
}
static unsigned Bearing(int dx,int dy) {
    unsigned ax=(unsigned)abs(dx),ay=(unsigned)abs(dy),a;
    if(!ax && !ay)return 0;
    a=ax>=ay ? (ay*8192)/(ax?ax:1) : 16384-(ax*8192)/(ay?ay:1);
    return dy>=0 ? (dx>=0?a:32768-a) : (dx>=0?65536-a:32768+a);
}
static int Distance(int x,int y,int ex,int ey){int dx=x-ex,dy=y-ey;return dx*dx+dy*dy;}
DoomBotDecision DoomBotThink(DoomBotState *s,const DoomBotObservation *o) {
    DoomBotDecision d;memset(&d,0,sizeof(d));d.packet.target=1;d.packet.joy_timing=3;
    d.next_x=o?o->x:0;d.next_y=o?o->y:0;d.mode=DoomBotBlocked;
    if(!s || !Valid(o) || !Open(o,o->x,o->y))return d;
    d.packet.weapon_sync=o->sync&0xff00;s->tick++;
    if(o->health<=0){s->mode=d.mode=DoomBotDead;return d;}
    if(o->x==s->last_x && o->y==s->last_y)s->stuck++;else s->stuck=0;
    s->last_x=o->x;s->last_y=o->y;
    int visible=DoomBotCanSee(o);
    if(visible){s->seen_x=o->enemy_x;s->seen_y=o->enemy_y;s->memory=120;}
    else if(s->memory>0)s->memory--;
    int parent[DOOM_BOT_MAX_CELLS],distance[DOOM_BOT_MAX_CELLS],queue[DOOM_BOT_MAX_CELLS];
    unsigned cells=o->width*o->height;
    for(unsigned i=0;i<cells;i++){parent[i]=-1;distance[i]=-1;}
    int start=o->y*o->width+o->x,head=0,tail=0;queue[tail++]=start;distance[start]=0;
    static const int steps[4][2]={{1,0},{0,1},{-1,0},{0,-1}};
    while(head<tail) {
        int at=queue[head++],x=at%(int)o->width,y=at/(int)o->width;
        /* Deterministic alternative ordering unsticks repeated collisions. */
        for(int k=0;k<4;k++) {
            int dir=(k+(s->stuck>12?2:0))%4,nx=x+steps[dir][0],ny=y+steps[dir][1];
            if(!Open(o,nx,ny))continue;
            int next=ny*(int)o->width+nx;
            if(distance[next]>=0)continue;
            parent[next]=at;distance[next]=distance[at]+1;queue[tail++]=next;
        }
    }
    int goal=start;
    if(s->memory>0 && (o->health<25 || o->ammo<=0)) {
        int best=Distance(o->x,o->y,s->seen_x,s->seen_y);
        for(int i=0;i<tail;i++) {
            int at=queue[i],score=Distance(at%(int)o->width,at/(int)o->width,s->seen_x,s->seen_y);
            if(score>best){best=score;goal=at;}
        }
        d.mode=DoomBotRetreat;
    }else if(s->memory>0) {
        int best=Distance(o->x,o->y,s->seen_x,s->seen_y);
        for(int i=0;i<tail;i++) {
            int at=queue[i],score=Distance(at%(int)o->width,at/(int)o->width,s->seen_x,s->seen_y);
            if(score<best){best=score;goal=at;}
        }
        d.mode=DoomBotHunt;
        if(visible && Distance(o->x,o->y,o->enemy_x,o->enemy_y)<=9){goal=start;d.mode=DoomBotAttack;}
    }else {
        int at=Open(o,s->goal_x,s->goal_y)?s->goal_y*(int)o->width+s->goal_x:-1;
        if(at<0 || distance[at]<=0 || s->stuck>24)at=queue[Random(s)%(unsigned)tail];
        goal=at;s->goal_x=at%(int)o->width;s->goal_y=at/(int)o->width;d.mode=DoomBotPatrol;
    }
    d.path_length=distance[goal];
    int hop=goal;
    while(parent[hop]>=0 && parent[hop]!=start)hop=parent[hop];
    d.next_x=hop%(int)o->width;d.next_y=hop/(int)o->width;
    if(tail==1 && goal==start && d.mode!=DoomBotAttack)d.mode=DoomBotBlocked;
    unsigned desired=Bearing(d.next_x-o->x,d.next_y-o->y);
    if(d.mode==DoomBotAttack)desired=Bearing(o->enemy_x-o->x,o->enemy_y-o->y);
    unsigned raw=(desired-o->heading)&65535u;int error=raw>32767?(int)raw-65536:(int)raw;
    if(error>900)d.packet.joy_timing|=0x0100;else if(error< -900)d.packet.joy_timing|=0x0200;
    if(hop!=start && abs(error)<8192)d.packet.joy_timing|=0x0800;
    if(visible && o->ammo>0 && d.mode==DoomBotAttack && abs(error)<=1800 && s->tick%5==0) {
        d.fire=1;d.packet.joy_timing|=0x4000;d.packet.target=o->target_object;
    }
    s->mode=d.mode;return d;
}
const char *DoomBotModeName(DoomBotMode m) {
    static const char *names[]={"Patrol","Hunt","Attack","Retreat","Blocked","Dead"};
    return (unsigned)m<6?names[m]:"Unknown";
}
