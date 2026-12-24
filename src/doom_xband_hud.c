#include "doom_xband_hud.h"
#include "doom_status_pixels.h"
#include "snes_overlay_draw.h"
#include <limits.h>
#include <stdio.h>
#include <string.h>
static const uint8_t status_frag[640]={
#include "doom_xband_statusfrag.inc"
};
int DoomXbandHudBrightness(const uint16_t *vram,const uint16_t *cgram,
                          const uint8_t *field,uint8_t out[32]) {
    return DoomStatusBrightness(vram,cgram,field,out);
}
int DoomXbandHudCaptureArt(const uint16_t *vram,const uint16_t *cgram,
                         const uint8_t *brightness,DoomXbandHudArt *out) {
    if(!vram || !cgram || !brightness || !out)return 0;
    /* _XBInitStatusBar replaces five tiles in each of four BG2 rows. */
    for(unsigned y=0;y<32;y++)for(unsigned x=0;x<40;x++) {
        unsigned a=((y/8)*5+x/8)*32+(y%8)*2;
        unsigned lo=status_frag[a]|(unsigned)status_frag[a+1]<<8;
        unsigned hi=status_frag[a+16]|(unsigned)status_frag[a+17]<<8;
        out->panel[y*40+x]=DoomStatusColor(cgram[DoomStatusPixel(lo,hi,x%8)],brightness);
    }
    /* Retail _RLInitStatusBar scatters 16x16 digits through OBJ VRAM.
     * Read the player's loaded tiles, including any replacement digit art.
     * Palette 6 is the same red OBJ palette used by ammo/health/armor. */
    for(unsigned digit=0;digit<10;digit++)for(unsigned y=0;y<16;y++)for(unsigned x=0;x<16;x++) {
        unsigned tile=((0xcc+digit*2)+0x10)&0x1ee;
        unsigned base=0x6000+tile*16;
        unsigned a=base+(y/8)*0x100+(x/8)*16+y%8;
        unsigned pixel=DoomStatusPixel(vram[a],vram[a+8],x%8);
        out->digits[digit][y*16+x]=pixel?DoomStatusColor(cgram[224+pixel],brightness):0;
    }
    return 1;
}
int DoomXbandHudText(const DoomXbandHud *hud,char *out,size_t capacity) {
    if(!hud || hud->local_view>1 || hud->round_ended>1 || hud->rematch_ready>3 || !out || !capacity || hud->frags[0]>32767 || hud->frags[1]>32767)return 0;
    int n=snprintf(out,capacity,"FRAGS YOU %u : %u FOE",hud->frags[hud->local_view],hud->frags[hud->local_view^1]);
    return n>=0 && (size_t)n<capacity;
}
int DoomXbandHudResultText(const DoomXbandHud *hud,char *out,size_t capacity) {
    char score[48];if(!DoomXbandHudText(hud,score,sizeof(score)) || !hud->round_ended || !out || !capacity)return 0;
    unsigned you=hud->frags[hud->local_view],foe=hud->frags[hud->local_view^1];
    int n=snprintf(out,capacity,"ROUND OVER - %s",you==foe?"DRAW":you>foe?"YOU WIN":"YOU LOSE");
    return n>=0 && (size_t)n<capacity;
}
int DoomXbandHudRematchText(const DoomXbandHud *hud,char *out,size_t capacity) {
    char result[48];if(!DoomXbandHudResultText(hud,result,sizeof(result)) || !out || !capacity)return 0;
    const char *message=(hud->rematch_ready&1)?(hud->rematch_ready==3?"STARTING REMATCH":"WAITING FOR OPPONENT"):
        hud->rematch_ready==2?"FOE READY - FIRE":"FIRE: SAME-MAP REMATCH";
    int n=snprintf(out,capacity,"%s",message);return n>=0 && (size_t)n<capacity;
}
static void Blit(uint8_t *dst,size_t pitch,unsigned scale,unsigned left,unsigned top,
                 const uint32_t *source,unsigned width,unsigned height) {
    for(unsigned y=0;y<height;y++)for(unsigned x=0;x<width;x++) {
        uint32_t color=source[y*width+x];if(!color)continue;
        for(unsigned sy=0;sy<scale;sy++) {
            uint32_t *row=(uint32_t *)(dst+((top+y)*scale+sy)*pitch);
            for(unsigned sx=0;sx<scale;sx++)row[(left+x)*scale+sx]=color;
        }
    }
}
void DoomXbandHudDraw(const DoomXbandHud *hud,const DoomXbandHudArt *art,uint8_t *dst,size_t pitch,unsigned width,unsigned height) {
    if(!dst || (uintptr_t)dst%_Alignof(uint32_t) || pitch%4 || pitch/4>INT_MAX || width>pitch/4 || height>INT_MAX)return;
    char text[48];if(!DoomXbandHudText(hud,text,sizeof(text)))return;
    unsigned scale=height/224;
    if(scale<1 || scale>4 || height!=224*scale || width%scale || width/scale<256)return;
    unsigned center=(width/scale-256)/2;
    if(art) {
        unsigned score=hud->frags[hud->local_view];if(score>99)score=99;
        Blit(dst,pitch,scale,center+148,167,art->panel,40,32);
        Blit(dst,pitch,scale,center+153,171,art->digits[score/10],16,16);
        Blit(dst,pitch,scale,center+168,171,art->digits[score%10],16,16);
    }
    uint32_t *pixels=(uint32_t *)dst;int stride=(int)(pitch/4);
    if(DoomXbandHudResultText(hud,text,sizeof(text))) {
        char hint[48];if(!DoomXbandHudRematchText(hud,hint,sizeof(hint)))return;
        unsigned length=(unsigned)strlen(text),hint_length=(unsigned)strlen(hint);
        if(hint_length>length)length=hint_length;
        unsigned panel_width=(length*8+8)*scale,panel_height=28*scale;
        if(panel_width>width || panel_height>height)return;
        int x=(int)((width-panel_width)/2),y=(int)((height-panel_height)/2);
        snes_ovl_fill_rect(pixels,stride,(int)height,x,y,(int)panel_width,(int)panel_height,0xff181818u);
        snes_ovl_draw_text(pixels,stride,(int)height,x+(int)(4*scale),y+(int)(2*scale),text,0xffe8e0c0u,(int)scale);
        snes_ovl_draw_text(pixels,stride,(int)height,x+(int)(4*scale),y+(int)(16*scale),hint,0xffe8e0c0u,(int)scale);
    }
}
