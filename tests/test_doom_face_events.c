#include "doom_face_events.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if(!(x)) { fprintf(stderr,"face event line %d: %s\n",__LINE__,#x); exit(1); } } while(0)
static uint8_t rom[0x6900];
static DoomFaceState s;
static void Tick(unsigned health,unsigned arms,bool god,bool fire) {
    DoomFaceTick(&s,rom,55,0x5a8e,health,arms,god,fire);
}
static void Start(unsigned health) {
    memset(&s,0,sizeof(s));
    Tick(health,3,false,false);
    CHECK(s.event==DOOM_FACE_IDLE);
}
int main(void) {
    const unsigned tables[]={0x68bb,0x68ca,0x68d9}, first[]={7,2,12};
    for(unsigned i=0;i<3;i++)for(unsigned band=0;band<5;band++) {
        uint8_t *p=rom+tables[i]+band*3;
        p[0]=2*(first[i]+band);p[1]=10;p[2]=255;
    }
    for(unsigned health=1;health<=200;health++) {
        unsigned b=health>80 ? 0 : (100-health)/20;
        Start(health+20);Tick(health,3,false,false);
        CHECK(s.event==DOOM_FACE_PAIN && s.face==7+b && s.remaining==60);
        Start(health+21);Tick(health,3,false,false);
        CHECK(s.event==DOOM_FACE_OUCH && s.face==12+b && s.remaining==60);
        Start(health+21);Tick(health,7,false,false);
        CHECK(s.event==DOOM_FACE_GRIN && s.face==2+b && s.remaining==120);
        Start(health);
        for(unsigned n=1;n<120;n++)Tick(health,3,false,true);
        CHECK(s.event==DOOM_FACE_IDLE);
        Tick(health,3,false,true);CHECK(s.event==DOOM_FACE_RAMPAGE && s.face==7+b);
        Tick(health,3,false,false);CHECK(s.event==DOOM_FACE_IDLE && !s.fire_ticks);
    }
    Start(100);Tick(79,3,false,false);Tick(78,3,false,false);
    CHECK(s.event==DOOM_FACE_OUCH && s.remaining==59);
    Tick(70,7,false,false);Tick(20,7,false,false);
    CHECK(s.event==DOOM_FACE_GRIN && s.remaining==119);
    for(int n=0;n<118;n++)Tick(20,7,false,false);
    CHECK(s.event==DOOM_FACE_GRIN && s.remaining==1);
    Tick(20,7,false,false);CHECK(s.event==DOOM_FACE_IDLE);
    Start(100);
    for(int i=0;i<3;i++) {
        for(int n=0;n<119;n++)Tick(100,3,false,true);
        CHECK(s.event==DOOM_FACE_IDLE);
        Tick(100,3,false,false);
    }
    for(int n=0;n<180;n++)Tick(100,3,false,true);
    CHECK(s.event==DOOM_FACE_RAMPAGE);
    Tick(95,3,false,true);CHECK(s.event==DOOM_FACE_PAIN);
    for(int n=0;n<60;n++)Tick(95,3,false,true);
    CHECK(s.event==DOOM_FACE_RAMPAGE);
    Tick(70,3,false,true);CHECK(s.event==DOOM_FACE_OUCH);
    Tick(70,7,true,true);CHECK(s.event==DOOM_FACE_IDLE && !s.fire_ticks);
    Tick(70,7,false,true);CHECK(s.event==DOOM_FACE_IDLE);
    Tick(15,15,false,true);CHECK(s.event==DOOM_FACE_GRIN);
    Tick(0,15,false,true);CHECK(s.event==DOOM_FACE_IDLE && !s.fire_ticks);
    Tick(100,31,false,true);CHECK(s.event==DOOM_FACE_IDLE);
    DoomFaceTick(&s,rom,56,0x5a8e,60,63,false,false);CHECK(s.event==DOOM_FACE_IDLE);
    DoomFaceTick(&s,rom,56,0x5ab4,40,127,false,false);CHECK(s.event==DOOM_FACE_IDLE);
    rom[0x68bc]=17;Start(100);Tick(90,3,false,false);
    CHECK(s.event==DOOM_FACE_PAIN && s.remaining==17);
    rom[0x68bb]=128;Start(100);Tick(90,3,false,false);CHECK(s.event==DOOM_FACE_IDLE);
    puts("Face events, health bands, priorities, custom holds and resets passed.");
    return 0;
}
