#include "doom_xband_navigation.h"
#include "doom_xband_level.h"
#include "snes/superfx.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
static unsigned Word(const SuperFx *f,unsigned a){return superfx_ram_peek(f,a)|(unsigned)superfx_ram_peek(f,a+1)<<8;}
static unsigned U16(const uint8_t *p){return p[0]|(unsigned)p[1]<<8;}
static const uint8_t *Rom(const SuperFx *f,unsigned bank,unsigned address,unsigned size) {
    if(bank<0x40 || bank>=0x60 || address>65535 || size>65536-address)return NULL;
    unsigned offset=((bank-0x40)<<16)|address;
    return offset<=f->rom_size && size<=f->rom_size-offset?f->rom+offset:NULL;
}
static uint32_t Identity(const SuperFx *f){return Word(f,0x7c)|(uint32_t)superfx_ram_peek(f,0x7e)<<16;}
int DoomXbandNavigationUseLine(const SuperFx *f,int x,int y,unsigned angle,unsigned *out) {
    if(!out || !DoomXbandEngineSupported(f))return 0;
    unsigned count=Word(f,0x90),bank=superfx_ram_peek(f,0x7e);
    unsigned base=Word(f,0x86),vertices=Word(f,0x84),faces=Word(f,0x94);
    if(!count || count>1118)return 0;
    double a=(angle&65535u)*(6.2831853071795864769/65536.0);
    double rx=48*cos(a),ry=48*sin(a),best=2;unsigned chosen=0,usable=0;
    for(unsigned i=0;i<count;i++) {
        const uint8_t *line=Rom(f,bank,base+i*12,12);if(!line)return 0;
        unsigned flags=U16(line+4);
        if(!(flags&(0x800|9)))continue;
        const uint8_t *v0=Rom(f,bank,(vertices+U16(line))&65535,4),
            *v1=Rom(f,bank,(vertices+U16(line+2))&65535,4);
        if(!v0 || !v1)return 0;
        double ax=(int16_t)U16(v0),ay=(int16_t)U16(v0+2);
        double dx=(int16_t)U16(v1)-ax,dy=(int16_t)U16(v1+2)-ay;
        double denominator=rx*dy-ry*dx;
        if(fabs(denominator)<1e-9)continue;
        double t=((ax-x)*dy-(ay-y)*dx)/denominator;
        double u=((ax-x)*ry-(ay-y)*rx)/denominator;
        if(t<0 || t>1 || u<0 || u>1 || t>=best)continue;
        best=t;chosen=i;
        usable=(flags&0x800) && line[10] && (x-ax)*dy-(y-ay)*dx>=0;
        /* Do not close an already-open manual door while walking through.
         * Switch-operated doors/lifts retain their native Use behavior. */
        unsigned type=line[10];
        if(usable && (type==1 || type==26 || type==27 || type==28 ||
           (type>=31 && type<=34) || type==117 || type==118)) {
            const uint8_t *face=Rom(f,bank,faces+U16(line+8),4);
            if(!face || face[0]>=205 || face[1]>=205)return 0;
            int gap0=(int16_t)Word(f,0x3080+face[0]*14+4)-(int16_t)Word(f,0x3080+face[0]*14+2);
            int gap1=(int16_t)Word(f,0x3080+face[1]*14+4)-(int16_t)Word(f,0x3080+face[1]*14+2);
            if(gap0>=56 && gap1>=56)usable=0;
        }
    }
    if(usable){*out=chosen;return 1;}return 0;
}
int DoomXbandNavigationSafeStep(const SuperFx *f,int x,int y,int tx,int ty) {
    unsigned from;if(!DoomXbandEngineSupported(f) || x< -32768 || x>32767 || y< -32768 || y>32767 || tx< -32768 || tx>32767 || ty< -32768 || ty>32767 ||
       !DoomXbandLevelSector(f,(int16_t)x,(int16_t)y,&from) || from>=205)return 0;
    int distance=abs(tx-x)+abs(ty-y);if(distance>160)return 0;
    unsigned steps=(unsigned)distance/8+1,previous=from;
    for(unsigned i=1;i<=steps;i++) {
        unsigned to;int px=x+(tx-x)*(int)i/(int)steps,py=y+(ty-y)*(int)i/(int)steps;
        if(!DoomXbandLevelSector(f,(int16_t)px,(int16_t)py,&to) || to>=205)return 0;
        int floor=(int16_t)Word(f,0x3080+to*14+2),ceiling=(int16_t)Word(f,0x3080+to*14+4);
        if(ceiling-floor<56 || abs(floor-(int16_t)Word(f,0x3080+previous*14+2))>24 ||
           (to!=from && (superfx_ram_peek(f,0x3080+to*14)&8)))return 0;
        previous=to;
    }
    return 1;
}
int DoomXbandNavigationBuild(const SuperFx *f,DoomXbandNavigation *out) {
    if(!out || !DoomXbandEngineSupported(f))return 0;
    unsigned sectors=Word(f,0x9a),lines=Word(f,0x90),vertices=Word(f,0x8e),bank=superfx_ram_peek(f,0x7e);
    unsigned line_base=Word(f,0x86),vertex_base=Word(f,0x84),face_base=Word(f,0x94);
    if(!sectors || sectors>DOOM_XBAND_NAV_SECTORS || !lines || lines>1118 || !vertices || vertices>1056)return 0;
    DoomXbandNavigation next={0};next.identity=Identity(f);next.sectors=sectors;
    /* rlram7.a/rle.i: EMLINES is a 12-byte native linedef array. Its
     * vertices/faces are byte offsets within the shared BSP data bank. */
    for(unsigned i=0;i<lines;i++) {
        const uint8_t *line=Rom(f,bank,line_base+i*12,12);if(!line)return 0;
        unsigned flags=U16(line+4);if(flags&9)continue; /* solid/impassible */
        unsigned first=U16(line),second=U16(line+2);
        /* rllevels.a biases EMVERTEXES by -_RLVertexes. Linedefs contain
         * rotated-vertex RAM addresses, not zero-based ROM offsets. */
        const unsigned vertex_ram=0x3080+205*14;
        if(first<vertex_ram || second<vertex_ram || (first-vertex_ram)%4 || (second-vertex_ram)%4 ||
           (first-vertex_ram)/4>=vertices || (second-vertex_ram)/4>=vertices)return 0;
        const uint8_t *a=Rom(f,bank,(vertex_base+first)&65535,4),*b=Rom(f,bank,(vertex_base+second)&65535,4),
            *face=Rom(f,bank,face_base+U16(line+8),4);
        if(!a || !b || !face || face[0]>=sectors || face[1]>=sectors)return 0;
        if(face[0]==face[1])continue;
        int x1=(int16_t)U16(a),y1=(int16_t)U16(a+2),x2=(int16_t)U16(b),y2=(int16_t)U16(b+2);
        int64_t dx=x2-x1,dy=y2-y1;
        if(dx*dx+dy*dy<40*40)continue; /* marine diameter */
        DoomXbandPortal *p=&next.portals[next.count++];
        *p=(DoomXbandPortal){(int16_t)x1,(int16_t)y1,(int16_t)x2,(int16_t)y2,(uint16_t)flags,(uint16_t)i,{face[0],face[1]}};
        if(flags&16)next.door[face[0]]=next.door[face[1]]=1;
    }
    *out=next;return 1;
}
static int Passable(const SuperFx *f,const DoomXbandNavigation *n,unsigned from,unsigned to) {
    int floor0=(int16_t)Word(f,0x3080+from*14+2),floor1=(int16_t)Word(f,0x3080+to*14+2);
    int ceil0=(int16_t)Word(f,0x3080+from*14+4),ceil1=(int16_t)Word(f,0x3080+to*14+4);
    if(abs(floor1-floor0)>24 || (from!=to && (superfx_ram_peek(f,0x3080+to*14)&8)))return 0;
    int floor=floor0>floor1?floor0:floor1,ceiling=ceil0<ceil1?ceil0:ceil1;
    if(ceiling-floor>=56)return 1;
    /* A closed native door is a planned Use interaction, never permission
     * to bypass its collision. Both boundaries of that door sector remain
     * in the route; real native movement waits for its ceiling to rise. */
    if(n->door[from] && ceil0-floor0<56)ceil0=ceil1;
    if(n->door[to] && ceil1-floor1<56)ceil1=ceil0;
    ceiling=ceil0<ceil1?ceil0:ceil1;return ceiling-floor>=56;
}
int DoomXbandNavigationNext(const SuperFx *f,const DoomXbandNavigation *n,
    unsigned from,unsigned destination,DoomXbandWaypoint *out) {
    if(!out || !n || !DoomXbandEngineSupported(f) || !n->sectors || n->sectors>205 || n->count>1118 ||
       n->identity!=Identity(f) || n->sectors!=Word(f,0x9a) || from>=n->sectors || destination>=n->sectors || from==destination)return 0;
    uint16_t previous[205],via[205],queue[205];memset(previous,0xff,sizeof(previous));
    unsigned head=0,tail=1;queue[0]=(uint16_t)from;previous[from]=(uint16_t)from;
    while(head<tail && previous[destination]==65535) {
        unsigned sector=queue[head++];
        for(unsigned i=0;i<n->count;i++) {
            const DoomXbandPortal *p=&n->portals[i];
            if(p->sector[0]>=n->sectors || p->sector[1]>=n->sectors)return 0;
            unsigned to=p->sector[0]==sector?p->sector[1]:p->sector[1]==sector?p->sector[0]:205;
            if(to==205 || previous[to]!=65535 || !Passable(f,n,sector,to))continue;
            previous[to]=(uint16_t)sector;via[to]=(uint16_t)i;queue[tail++]=(uint16_t)to;
        }
    }
    if(previous[destination]==65535)return 0;
    unsigned next=destination;while(previous[next]!=from)next=previous[next];
    const DoomXbandPortal *portal=&n->portals[via[next]];
    int x=((int)portal->x1+portal->x2)/2,y=((int)portal->y1+portal->y2)/2;
    DoomXbandWaypoint point={(int16_t)x,(int16_t)y,from,next,portal->line,(portal->flags&16)!=0};
    /* Aim beyond the boundary so merely touching it cannot strand the bot
     * on the near side. BSP validation selects the actual next sector. */
    double dx=portal->x2-portal->x1,dy=portal->y2-portal->y1,length=sqrt(dx*dx+dy*dy);
    unsigned found=0;
    if(length>0)for(unsigned radius=32;radius>=4;radius/=2) {
        int nx=(int)(-dy*radius/length),ny=(int)(dx*radius/length);
        for(int sign=-1;sign<=1;sign+=2) {
            int px=x+sign*nx,py=y+sign*ny;unsigned sector;
            if(px< -32768 || px>32767 || py< -32768 || py>32767)continue;
            if(DoomXbandLevelSector(f,(int16_t)px,(int16_t)py,&sector) && sector==next) {
                point.x=(int16_t)px;point.y=(int16_t)py;found=1;break;
            }
        }
        if(found)break;
    }
    if(!found)return 0;
    if(n->door[from] || n->door[next])point.use=1;
    *out=point;return 1;
}
