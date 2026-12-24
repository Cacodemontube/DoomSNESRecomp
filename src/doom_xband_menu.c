#include "doom_xband_menu.h"
#include "doom_xband_vote.h"
#include <string.h>
#include <limits.h>
static unsigned U16(const uint8_t *p){return p[0]|(unsigned)p[1]<<8;}
typedef struct Bits {const uint8_t *src;size_t position;unsigned word,failed;} Bits;
static unsigned Read(Bits *b,unsigned count) {
    unsigned value=0;
    while(count--) {
        unsigned bit=b->word&1;b->word>>=1;
        if(!b->word) {
            if(b->position<8){b->failed=1;return 0;}
            b->position-=2;unsigned word=U16(b->src+b->position);
            bit=word&1;b->word=0x8000|(word>>1);
        }
        value=(value<<1)|bit;
    }
    return value;
}
static int Rlc(const uint8_t *src,size_t size,uint8_t *out,size_t length) {
    if(size<8)return 0;
    size_t total=U16(src+4)+4;if(total>size || total<8 || total%2)return 0;
    Bits bits={src,total-2,U16(src+total-2),0};size_t position=length;
    if(!bits.word)return 0;
    while(position) {
        unsigned count,offset=0,literal=1;
        if(!Read(&bits,1)) {
            if(Read(&bits,1)){count=2;offset=Read(&bits,8);literal=0;}
            else count=Read(&bits,3)+1;
        } else {
            unsigned type=Read(&bits,2);
            if(type<2){count=type+3;offset=Read(&bits,type+9);literal=0;}
            else if(type==2){count=Read(&bits,8)+5;offset=Read(&bits,12);literal=0;}
            else count=Read(&bits,8)+9;
        }
        if(bits.failed || count>position)return 0;
        if(!literal) {
            if(!offset || offset>length-position)return 0;
            while(count--){position--;out[position]=out[position+offset];}
        } else {
            while(count--){unsigned byte=Read(&bits,8);if(bits.failed)return 0;out[--position]=(uint8_t)byte;}
        }
    }
    return !bits.failed;
}
static int Eclipse(const uint8_t *src,size_t size,uint8_t *out,size_t length) {
    if(size<6 || (src[4]!=1 && src[4]!=2))return 0;
    uint8_t linear[1280];size_t position=length,input=5;unsigned stagger=src[4];
    while(input<size) {
        unsigned code=src[input++],count,offset=0,kind=0,value=0;
        if(!code) {
            if(position)return 0;
            if(stagger==1)memcpy(out,linear,length);
            else {
                size_t evens=(length+1)/2;
                for(size_t i=0;i<evens;i++)out[i*2]=linear[i];
                for(size_t i=0;i<length/2;i++)out[i*2+1]=linear[evens+i];
            }
            return 1;
        }
        if(code&0x80) {
            if(input>=size)return 0;
            count=((code>>3)&15)+3;offset=(((code&7)<<8)|src[input++])+1;kind=1;
        } else if(code&0x40){count=(code&63)+1;kind=2;}
        else if(code&0x20) {
            if(stagger==1){count=1;offset=(code&31)+1;kind=1;}
            else {count=(code&31)+3;kind=3;if(input>=size)return 0;value=src[input++];}
        } else {count=(code&31)+2;if(input>=size)return 0;value=src[input++];}
        if(count>position)return 0;
        size_t halfway=(length+1)/2;
        if(stagger==2 && position>halfway && count>position-halfway)return 0;
        if(kind==1) {
            if(offset>length-position)return 0;
            while(count--){position--;linear[position]=linear[position+offset];}
        } else if(kind==2) {
            if(count>size-input)return 0;
            position-=count;memcpy(linear+position,src+input,count);input+=count;
        } else while(count--){linear[--position]=(uint8_t)value;if(kind==3)value--;}
    }
    return 0;
}
int DoomXbandMenuDecode(const uint8_t *src,size_t size,uint8_t *out,size_t capacity,size_t *written) {
    if(!src || !out || !written || size<4)return 0;
    unsigned type=U16(src),length=U16(src+2);uint8_t next[1280];
    if(!length || length>sizeof(next) || length>capacity)return 0;
    int ok=type==4?Rlc(src,size,next,length):(type==8 || type==12)?Eclipse(src,size,next,length):0;
    if(!ok)return 0;memcpy(out,next,length);*written=length;return 1;
}
static uint32_t Color(unsigned color) {
    unsigned r=color&31,g=(color>>5)&31,b=(color>>10)&31;
    return 0xff000000u|((r<<3)|(r>>2))<<16|((g<<3)|(g>>2))<<8|((b<<3)|(b>>2));
}
int DoomXbandMenuLoad(const uint8_t *rom,size_t size,DoomXbandMenuArt *out) {
    enum {Font=2037006,Palette=1839960,Skulls=2074711,Digits=1702877};
    if(!rom || !out || size<Font+58*64 || size<Palette+512 || size<Skulls+164 || size<Digits+980)return 0;
    DoomXbandMenuArt next;size_t decoded=0;
    if(!DoomXbandMenuDecode(rom+Skulls,164,next.skulls,sizeof(next.skulls),&decoded) || decoded!=256 ||
       !DoomXbandMenuDecode(rom+Digits,980,next.digits,sizeof(next.digits),&decoded) || decoded!=1280)return 0;
    memcpy(next.font,rom+Font,sizeof(next.font));
    for(unsigned i=0;i<256;i++)next.palette[i]=Color(U16(rom+Palette+i*2));
    *out=next;return 1;
}
static const unsigned row_y[22]={7,16,25,35,44,54,63,73,82,92,101,110,119,129,138,148,157,167,176,186,195,204};
static void Put(uint32_t *dst,unsigned x,unsigned y,uint32_t color){if(x<256 && y<224)dst[y*256+x]=color;}
static void Text(const DoomXbandMenuArt *art,uint32_t *dst,unsigned x,unsigned y,const char *text) {
    for(;*text;text++,x+=8) {
        unsigned ch=(uint8_t)*text;if(ch>='a' && ch<='z')ch-=32;if(ch<33 || ch>90)continue;
        const uint8_t *glyph=art->font+(ch-33)*64;
        for(unsigned dy=0;dy<8;dy++)for(unsigned dx=0;dx<8;dx++) {
            unsigned pixel=glyph[dy*8+dx];if(pixel)Put(dst,x+dx,y+dy,art->palette[pixel]);
        }
    }
}
static void Sprite(const DoomXbandMenuArt *art,uint32_t *dst,const uint8_t *tiles,unsigned columns,
                   unsigned tile_x,unsigned palette,unsigned x,unsigned y) {
    for(unsigned dy=0;dy<16;dy++)for(unsigned dx=0;dx<16;dx++) {
        unsigned a=((dy/8)*columns+tile_x+dx/8)*32+(dy%8)*2,pixel=0;
        for(unsigned plane=0;plane<4;plane++)pixel|=((tiles[a+(plane/2)*16+plane%2]>>(7-dx%8))&1)<<plane;
        if(pixel)Put(dst,x+dx,y+dy,art->palette[palette+pixel]);
    }
}
static void LevelNames(const DoomXbandMenuArt *art,uint32_t *dst,unsigned matrix) {
    uint8_t plane[256*224]={0};
    /* xbmenus.a prints 22 names at Mode7 tile column8,row1. Its zoom writes
     * M7A=D+6 and M7D=D, increasing $20..$da on entry and reversing on exit.
     * Sampling this plane reproduces the off-right enlargement/cropping;
     * scaling the completed UI would wrongly move skulls, bars and timer. */
    for(unsigned row=0;row<22;row++) {
        const char *text=DoomXbandVoteMap(row)->name;unsigned x=64,y=8+row*8;
        for(;*text;text++,x+=8) {
            unsigned ch=(uint8_t)*text;if(ch>='a' && ch<='z')ch-=32;if(ch<33 || ch>90)continue;
            const uint8_t *glyph=art->font+(ch-33)*64;
            for(unsigned dy=0;dy<8;dy++)for(unsigned dx=0;dx<8;dx++)
                if(x+dx<256 && y+dy<224)plane[(y+dy)*256+x+dx]=glyph[dy*8+dx];
        }
    }
    for(unsigned y=0;y<224;y++)for(unsigned x=0;x<256;x++) {
        unsigned sx=x*(matrix+6)/256,sy=y*matrix/256;
        unsigned pixel=plane[sy*256+sx];if(pixel)dst[y*256+x]=art->palette[pixel];
    }
}
int DoomXbandMenuDraw(const DoomXbandMenuArt *art,const DoomXbandMenuView *view,
                     uint8_t *dst,size_t pitch,unsigned width,unsigned height) {
    if(!art || !view || !dst || (uintptr_t)dst%_Alignof(uint32_t) || pitch%4 || pitch/4>INT_MAX ||
       width>pitch/4 || view->choices[0]>=22 || view->choices[1]>=22 || view->seconds>15 ||
       (view->matrix && (view->matrix<32 || view->matrix>218)))return 0;
    unsigned scale=height/224;if(scale<1 || scale>4 || height!=224*scale || width%scale || width/scale<256)return 0;
    uint32_t frame[256*224];for(unsigned i=0;i<256*224;i++)frame[i]=0xff000000u;
    if(view->blank) { /* Native music setup precedes the first zoom frame. */ }
    else if(view->completed) {
        Text(art,frame,60,72,"CAMPAIGN COMPLETE");
        Text(art,frame,48,96,"THANK YOU FOR PLAYING");
        Text(art,frame,56,136,"RETURN TO LAUNCHER");
        Text(art,frame,52,152,"OR CLOSE THIS WINDOW");
    }
    else if(view->failed) {Text(art,frame,56,96,"CONNECTION LOST");Text(art,frame,56,112,"CLOSE AND REJOIN");}
    else if(view->waiting)Text(art,frame,48,104,"WAITING FOR PLAYER");
    else if(view->loading) {
        const char *name=DoomXbandVoteMap(view->choices[0])->name;
        Text(art,frame,76,88,"LOADING LEVEL");Text(art,frame,(256-(unsigned)strlen(name)*8)/2,104,name);
    }
    else {
        uint32_t bar=Color(view->choices[0]==view->choices[1]?0x0280:0x39d5);
        for(unsigned p=0;p<2;p++)for(unsigned y=row_y[view->choices[p]]+3;y<row_y[view->choices[p]]+12;y++)
            for(unsigned x=8;x<248;x++)Put(frame,x,y,bar);
        LevelNames(art,frame,view->matrix?view->matrix:218);
        for(unsigned p=0;p<2;p++)Sprite(art,frame,art->skulls,4,(unsigned)((view->milliseconds/267)&1)*2,128,20+p*24,row_y[view->choices[p]]+1);
        Sprite(art,frame,art->digits,20,(view->seconds/10)*2,224,198,191);
        Sprite(art,frame,art->digits,20,(view->seconds%10)*2,224,214,191);
    }
    unsigned center=(width/scale-256)/2;
    for(unsigned y=0;y<height;y++) {
        uint32_t *row=(uint32_t *)(dst+y*pitch);
        for(unsigned x=0;x<width;x++)row[x]=0xff000000u;
        for(unsigned x=0;x<256;x++)for(unsigned sx=0;sx<scale;sx++)row[(center+x)*scale+sx]=frame[(y/scale)*256+x];
    }
    return 1;
}
unsigned DoomXbandMenuTransition(uint64_t elapsed_ms,int exiting,int *done) {
    /* Clamp before multiplication: callers can safely pass any clock span. */
    unsigned fields=elapsed_ms>=2000?120:(unsigned)(elapsed_ms*60/1000);
    if(exiting) {
        if(done)*done=fields>=113;
        if(fields<20)return 218;
        fields-=20;return fields>=93?34:218-2*fields;
    }
    if(done)*done=fields>=94;
    return fields>=93?218:32+2*fields;
}
int DoomXbandMenuInput(DoomXbandMenuControls *c,uint16_t runner,uint64_t now,int *confirm) {
    if(!c || !confirm || c->choice>=22)return 0;*confirm=0;
    unsigned relevant=runner&((1u<<4)|(1u<<5)|0x30b);
    if(!c->armed){if(!relevant)c->armed=1;c->previous=runner;return 0;}
    unsigned edges=runner&~c->previous;c->previous=runner;
    if(edges&0x30b){*confirm=1;return 1;}
    unsigned direction=(runner&(1u<<4)) && !(runner&(1u<<5))?1:
        (runner&(1u<<5)) && !(runner&(1u<<4))?2:0;
    if(!direction){c->direction=0;return 0;}
    if(direction!=c->direction){c->direction=direction;c->repeat_at=now+300;}
    else {if(now<c->repeat_at)return 0;c->repeat_at=now+100;}
    c->choice=(c->choice+(direction==1?21:1))%22;return 1;
}
