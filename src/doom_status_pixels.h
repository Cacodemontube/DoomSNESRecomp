#pragma once
#include <stdint.h>
#include <string.h>

/* Shared by the face expressions and the XBAND frag panel. */
static inline uint32_t DoomStatusColor(unsigned rgb,const uint8_t *brightness) {
    return 0xff000000u | (uint32_t)brightness[rgb&31]<<16 |
        (uint32_t)brightness[(rgb>>5)&31]<<8 | brightness[(rgb>>10)&31];
}
static inline unsigned DoomStatusPixel(unsigned lo,unsigned hi,unsigned x) {
    unsigned bit=7-x;
    return ((lo>>bit)&1) | ((lo>>(bit+8))&1)<<1 |
        ((hi>>bit)&1)<<2 | ((hi>>(bit+8))&1)<<3;
}
static inline int DoomStatusBrightness(const uint16_t *vram,const uint16_t *cgram,
                          const uint8_t *field,uint8_t out[32]) {
    if(!vram || !cgram || !field || !out)return 0;
    /* The unmodified top two BG2 status rows contain no number/face sprites
     * in these 96 columns. Their pixels identify the native fade exactly.
     * At presentation time PPU registers/tables already describe blanking
     * below the status bar, so reading brightnessMult then makes FRAG black. */
    unsigned best=0,best_count=0;
    for(unsigned brightness=0;brightness<=15;brightness++) {
        uint8_t table[32];for(unsigned i=0;i<32;i++)table[i]=(uint8_t)(((i<<3)|(i>>2))*brightness/15);
        unsigned matches=0;
        for(unsigned y=0;y<2;y++)for(unsigned x=0;x<96;x++) {
            unsigned a=0x6540+(x/8)*16+y;
            unsigned color=DoomStatusPixel(vram[a],vram[a+8],x%8);
            uint32_t actual;memcpy(&actual,field+((167+y)*256+20+x)*4,4);
            matches+=(actual&0xffffff)==(DoomStatusColor(cgram[color],table)&0xffffff);
        }
        if(matches>best_count){best=brightness;best_count=matches;}
    }
    if(best_count<128)return 0;
    for(unsigned i=0;i<32;i++)out[i]=(uint8_t)(((i<<3)|(i>>2))*best/15);
    return 1;
}
