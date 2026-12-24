#include "doom_faces.h"
#include "doom_face_events.h"
#ifdef DOOM_XBAND_EXPERIMENT
#include "doom_xband_runtime.h"
#endif
#include "doom_status_pixels.h"
#include "doom_music.h"
#include "common_cpu_infra.h"
#include "common_rtl.h"
#include "mod_runtime.h"
#include "snes/cart.h"
#include "snes/ppu.h"
#include "snes/superfx.h"

enum { FaceX=123, FaceY=167, FaceW=24, FaceH=32 };
static DoomFaceState state;
static bool enabled, visible;
static uint32_t portrait[FaceH][FaceW];

void DoomFacesReset(void) {
    state=(DoomFaceState){0};
    visible=false;
}

static void ReadFaces(void) {
    bool next=snes_mod_runtime_feature_enabled_c("doom.faces","status-faces")!=0;
    if(next!=enabled)DoomFacesReset();
    enabled=next;
}

SNES_MOD_CONSTRUCTOR(RegisterDoomFaces) {
    snes_mod_register_presentation_plugin("doom.faces.events",ReadFaces);
    snes_mod_register_reset_callback(ReadFaces);
}

static unsigned Word(const uint8_t *p) {
    return p[0]|((unsigned)p[1]<<8);
}

/* The retail IRQ uploads four strips from the player's decompressed sheet
 * in bank $7F. Read those same strips and the status bar behind the sprite.
 * Transparent pixels must reveal the bar, never the previous expression. */
static bool CapturePortrait(const uint8_t *field,const uint8_t *rom,const uint8_t *ram,
                            const Ppu *ppu,unsigned face) {
    uint8_t light[32];
    if(face>=32 || !DoomStatusBrightness(ppu->vram,ppu->cgram,field,light))return false;
    unsigned start=Word(rom+0x1c0341+face*2);
    if(start<0x902 || start+3*768+96>0x3902)return false;
    const uint8_t *art=ram+0x10000+start;
    uint32_t colors[32];
    for(unsigned i=0;i<16;i++) {
        colors[i]=DoomStatusColor(ppu->cgram[i],light);
        colors[i+16]=DoomStatusColor(ppu->cgram[128+i],light);
    }
    for(unsigned y=0;y<FaceH;y++)for(unsigned x=0;x<FaceW;x++) {
        const uint8_t *tile=art+(y/8)*768+(x/8)*32+(y%8)*2;
        unsigned pixel=DoomStatusPixel(Word(tile),Word(tile+16),x%8);
        unsigned bx=FaceX-20+x;
        unsigned bg=0x6540+((y/8)*27+bx/8)*16+y%8;
        unsigned index=pixel ? 16+pixel : DoomStatusPixel(ppu->vram[bg],ppu->vram[bg+8],bx%8);
        portrait[y][x]=colors[index]&0xffffff;
    }
    return true;
}

void DoomFacesEnd(const uint8_t *field) {
#ifdef DOOM_XBAND_EXPERIMENT
    const bool match=DoomXbandRuntimeMultiplayer()!=0;
    DoomXbandFaceSample sample;
    if(match && !DoomXbandRuntimeFace(&sample)){DoomFacesReset();return;}
#else
    const bool match=false;
#endif
    if(!enabled && !match){visible=false;return;}
    if(DoomMusicBusy() || DoomNativeMenuActive()){visible=false;return;}
    const SuperFx *fx=g_snes && g_snes->cart ? g_snes->cart->superfx : NULL;
    const uint8_t *ram=g_snes ? g_snes->ram : NULL;
    /* Guard against non-game scenes, moved HUDs and already patched face
     * controllers. Leave those pictures completely in the game's hands. */
    static const uint8_t native[]={0x3d,0xa1,0xf7,0x3d,0xa0,0x1d,0x61,0xe0,0x0b,0x03};
    if(!field || !fx || !fx->ram || fx->ram_size<0x10000 || !fx->rom ||
       fx->rom_size<0x200000 || !ram || !(ram[0x2c]&0x40) || !g_ppu ||
       g_ppu->oam[22]!=(FaceY*256+FaceX) || g_ppu->oam[23]!=0x30c0 ||
       memcmp(fx->rom+0x6889,native,sizeof(native))) {
        DoomFacesReset();return;
    }
#ifdef DOOM_XBAND_EXPERIMENT
    if(match) {
        DoomFaceTick(&state,fx->rom,sample.level,sample.object,sample.health,
                     sample.arms,sample.invulnerable,sample.firing);
        visible=state.event!=DOOM_FACE_IDLE && CapturePortrait(field,fx->rom,ram,g_ppu,state.face);
        return;
    }
#endif
    const uint8_t *p=fx->ram;
    unsigned object=Word(p+0x18c);
    if(object<0x5a8e || object>=0x5a8e + 38*100 || (object-0x5a8e)%38) {
        DoomFacesReset();return;
    }
    uint32_t level=Word(p+0x7c)|((uint32_t)Word(p+0x7e)<<16);
    int health=(int16_t)Word(p+object+32);
    DoomFaceTick(&state,fx->rom,level,object,health>0 ? (unsigned)health : 0,p[0x1d9],
                 Word(p+0x40)!=0 || Word(p+0x36)==0xe8b8,(Word(p+0x1f0)&0x4000)!=0);
    visible=state.event!=DOOM_FACE_IDLE && CapturePortrait(field,fx->rom,ram,g_ppu,state.face);
}

void DoomFacesDraw(uint8_t *dst,size_t pitch,unsigned width,unsigned height) {
    if(!visible || !dst || (uintptr_t)dst%4 || pitch%4)return;
    unsigned scale=height/224;
    if(!scale || scale>4 || height!=224*scale || width%scale || width/scale<256 ||
       width/scale>684 || pitch<width*4)return;
    unsigned left=((width/scale-256)/2+FaceX)*scale;
    for(unsigned y=0;y<FaceH;y++)for(unsigned dy=0;dy<scale;dy++) {
        uint32_t *row=(uint32_t *)(dst+((FaceY+y)*scale+dy)*pitch)+left;
        for(unsigned x=0;x<FaceW;x++)for(unsigned dx=0;dx<scale;dx++) {
            unsigned col=x*scale+dx;
            row[col]=(row[col]&0xff000000u)|portrait[y][x];
        }
    }
}
