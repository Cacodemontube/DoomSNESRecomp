#include "doom_xband_grid.h"
#include "doom_xband_level.h"
#include "snes/superfx.h"
#include "crc32.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
enum { Step=16,Blocked=255,MaxCells=4000000 };
/* Immutable geometry is shared between sequential offline bot queries. Search
 * scratch is reset each time; no actor's path or decisions live in this cache. */
static struct {
    const uint8_t *rom;
    uint32_t identity,geometry;
    int x,y,w,h;
    unsigned cells;
    uint8_t *sector;
    uint32_t *parent,*queue;
} grid;
static unsigned U16(const uint8_t *p){return p[0]|(unsigned)p[1]<<8;}
static unsigned Word(const SuperFx *f,unsigned a){return superfx_ram_peek(f,a)|(unsigned)superfx_ram_peek(f,a+1)<<8;}
static int Floor16(int n){return n<0?-((-n+15)/16):n/16;}
static int Clamp(int n,int low,int high){return n<low?low:n>high?high:n;}
static void Clear(void){free(grid.sector);free(grid.parent);free(grid.queue);memset(&grid,0,sizeof(grid));}
static const uint8_t *Rom(const SuperFx *f,unsigned bank,unsigned a,unsigned size) {
    if(bank<0x40 || bank>=0x60 || a>65535 || size>65536-a)return NULL;
    unsigned offset=((bank-0x40)<<16)|a;
    return offset<=f->rom_size && size<=f->rom_size-offset?f->rom+offset:NULL;
}
static int Build(const SuperFx *f,const DoomXbandNavigation *n) {
    unsigned bank=superfx_ram_peek(f,0x7e),vertices=Word(f,0x8e),lines=Word(f,0x90);
    unsigned vbase=(Word(f,0x84)+0x3080+205*14)&65535,lbase=Word(f,0x86);
    const uint8_t *data=Rom(f,bank,0,65536);if(!data || !vertices || vertices>1056 || !lines || lines>1118)return 0;
    uint32_t geometry=crc32_compute(data,65536);
    if(grid.sector && grid.rom==f->rom && grid.identity==n->identity && grid.geometry==geometry)return 1;
    int min_x=32767,min_y=32767,max_x=-32768,max_y=-32768;
    for(unsigned i=0;i<vertices;i++) {
        const uint8_t *p=Rom(f,bank,vbase+i*4,4);if(!p)return 0;
        int x=(int16_t)U16(p),y=(int16_t)U16(p+2);
        if(x<min_x)min_x=x;if(x>max_x)max_x=x;if(y<min_y)min_y=y;if(y>max_y)max_y=y;
    }
    int origin_x=Clamp(Floor16(min_x)*16-32,-32768,32767),origin_y=Clamp(Floor16(min_y)*16-32,-32768,32767);
    int w=(Clamp(-Floor16(-max_x)*16+32,-32768,32767)-origin_x)/16+1;
    int h=(Clamp(-Floor16(-max_y)*16+32,-32768,32767)-origin_y)/16+1;
    if(w<3 || h<3 || (uint64_t)w*h>MaxCells)return 0;
    Clear();grid.cells=(unsigned)(w*h);grid.x=origin_x;grid.y=origin_y;grid.w=w;grid.h=h;
    grid.sector=malloc(grid.cells);grid.parent=malloc((size_t)grid.cells*4);grid.queue=malloc((size_t)grid.cells*4);
    if(!grid.sector || !grid.parent || !grid.queue){Clear();return 0;}
    for(int y=0;y<h;y++)for(int x=0;x<w;x++) {
        unsigned sector=0,index=(unsigned)(y*w+x);
        grid.sector[index]=x && y && x<w-1 && y<h-1 &&
            DoomXbandLevelSector(f,(int16_t)(origin_x+x*16),(int16_t)(origin_y+y*16),&sector)?(uint8_t)sector:Blocked;
    }
    for(unsigned i=0;i<lines;i++) {
        const uint8_t *line=Rom(f,bank,lbase+i*12,12);if(!line){Clear();return 0;}
        if(!(U16(line+4)&9))continue;
        const uint8_t *a=Rom(f,bank,(Word(f,0x84)+U16(line))&65535,4),
            *b=Rom(f,bank,(Word(f,0x84)+U16(line+2))&65535,4);
        if(!a || !b){Clear();return 0;}
        int ax=(int16_t)U16(a),ay=(int16_t)U16(a+2),bx=(int16_t)U16(b),by=(int16_t)U16(b+2);
        double dx=bx-ax,dy=by-ay,length=dx*dx+dy*dy;
        int left=Clamp(Floor16((ax<bx?ax:bx)-16-origin_x),0,w-1),right=Clamp(-Floor16(-((ax>bx?ax:bx)+16-origin_x)),0,w-1);
        int top=Clamp(Floor16((ay<by?ay:by)-16-origin_y),0,h-1),bottom=Clamp(-Floor16(-((ay>by?ay:by)+16-origin_y)),0,h-1);
        for(int y=top;y<=bottom;y++)for(int x=left;x<=right;x++) {
            double px=origin_x+x*16-ax,py=origin_y+y*16-ay,t=length?(px*dx+py*dy)/length:0;
            if(t<0)t=0;if(t>1)t=1;px-=t*dx;py-=t*dy;
            if(px*px+py*py<256)grid.sector[y*w+x]=Blocked;
        }
    }
    grid.rom=f->rom;grid.identity=n->identity;grid.geometry=geometry;return 1;
}
static int Locate(int x,int y,unsigned sector) {
    int gx=Clamp((int)lround((x-grid.x)/16.0),1,grid.w-2),gy=Clamp((int)lround((y-grid.y)/16.0),1,grid.h-2);
    int best=-1;int64_t distance=INT64_MAX;
    for(int dy=-2;dy<=2;dy++)for(int dx=-2;dx<=2;dx++) {
        int nx=gx+dx,ny=gy+dy;if(nx<1 || ny<1 || nx>=grid.w-1 || ny>=grid.h-1)continue;
        int at=ny*grid.w+nx;if(grid.sector[at]!=sector)continue;
        int ex=grid.x+nx*16-x,ey=grid.y+ny*16-y;int64_t d=(int64_t)ex*ex+(int64_t)ey*ey;
        if(d<distance){distance=d;best=at;}
    }
    return best;
}
static int Pass(unsigned from,unsigned to,const int *floor,const int *ceiling,const DoomXbandNavigation *n,const uint8_t *unsafe) {
    if(from==Blocked || to==Blocked || unsafe[to] || abs(floor[to]-floor[from])>24)return 0;
    if(from==to)return n->door[from] || ceiling[from]-floor[from]>=56;
    int low=floor[from]>floor[to]?floor[from]:floor[to],a=ceiling[from],b=ceiling[to];
    if(n->door[from] && a-floor[from]<56)a=b;
    if(n->door[to] && b-floor[to]<56)b=a;
    return (a<b?a:b)-low>=56;
}
int DoomXbandGridNext(const SuperFx *f,const DoomXbandNavigation *n,int x,int y,int gx,int gy,DoomXbandWaypoint *out) {
    if(!f || !n || !out || !DoomXbandEngineSupported(f) || !n->sectors || n->sectors>205 ||
       x< -32768 || x>32767 || y< -32768 || y>32767 || gx< -32768 || gx>32767 || gy< -32768 || gy>32767 ||
       n->identity!=(Word(f,0x7c)|(uint32_t)superfx_ram_peek(f,0x7e)<<16) ||
       n->sectors!=Word(f,0x9a) || !Build(f,n))return 0;
    unsigned from,to;if(!DoomXbandLevelSector(f,(int16_t)x,(int16_t)y,&from) ||
        !DoomXbandLevelSector(f,(int16_t)gx,(int16_t)gy,&to))return 0;
    int start=Locate(x,y,from),goal=Locate(gx,gy,to);if(start<0 || goal<0)return 0;
    uint8_t unsafe[205]={0};
    int floor[205],ceiling[205];for(unsigned i=0;i<n->sectors;i++){floor[i]=(int16_t)Word(f,0x3080+i*14+2);ceiling[i]=(int16_t)Word(f,0x3080+i*14+4);unsafe[i]=i!=from && (superfx_ram_peek(f,0x3080+i*14)&8);}
    memset(grid.parent,0xff,(size_t)grid.cells*4);grid.parent[start]=(uint32_t)start;
    unsigned head=0,tail=1;grid.queue[0]=(uint32_t)start;
    static const int dx[]={1,-1,0,0,1,1,-1,-1},dy[]={0,0,1,-1,1,-1,1,-1};
    while(head<tail && grid.parent[goal]==UINT32_MAX) {
        unsigned at=grid.queue[head++];int px=(int)at%grid.w,py=(int)at/grid.w;
        for(unsigned k=0;k<8;k++) {
            int nx=px+dx[k],ny=py+dy[k];if(nx<1 || ny<1 || nx>=grid.w-1 || ny>=grid.h-1)continue;
            unsigned next=(unsigned)(ny*grid.w+nx),a=grid.sector[at],b=grid.sector[next];
            if(grid.parent[next]!=UINT32_MAX || !Pass(a,b,floor,ceiling,n,unsafe))continue;
            if(k>=4 && (!Pass(a,grid.sector[py*grid.w+nx],floor,ceiling,n,unsafe) ||
                        !Pass(a,grid.sector[ny*grid.w+px],floor,ceiling,n,unsafe)))continue;
            grid.parent[next]=at;grid.queue[tail++]=next;
        }
    }
    if(grid.parent[goal]==UINT32_MAX)return 0;
    unsigned count=0,at=(unsigned)goal;
    while(at!=(unsigned)start){grid.queue[count++]=at;at=grid.parent[at];}
    if(!count){*out=(DoomXbandWaypoint){(int16_t)gx,(int16_t)gy,from,to,65535,n->door[to]};return 1;}
    unsigned chosen=grid.queue[count-1];int previous_x=(int)chosen%grid.w-start%grid.w,previous_y=(int)chosen/grid.w-start/grid.w;
    for(unsigned i=1;i<count && i<6;i++) {
        unsigned candidate=grid.queue[count-i-1];
        if((int)candidate%grid.w-(int)chosen%grid.w!=previous_x || (int)candidate/grid.w-(int)chosen/grid.w!=previous_y)break;
        chosen=candidate;
    }
    unsigned destination=grid.sector[chosen];
    *out=(DoomXbandWaypoint){(int16_t)(grid.x+(int)(chosen%grid.w)*16),(int16_t)(grid.y+(int)(chosen/grid.w)*16),from,destination,65535,n->door[from] || n->door[destination]};return 1;
}
