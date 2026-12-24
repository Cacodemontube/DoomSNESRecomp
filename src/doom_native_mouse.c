#include "doom_native_mouse.h"
#include "doom_renderer.h"
#include "snes/snes.h"
#include "snes/superfx.h"
#include "snes/joypad.h"
#define SDL_MAIN_HANDLED 1
#include "desktop/sdl_compat.h"
#include <math.h>
#include <string.h>
extern Snes *g_snes;
static int port=-1,suspended;
static SDL_Window *captured;
static unsigned buttons,blocked;
static double remainder_x,remainder_y;
static unsigned word(const uint8_t*b,unsigned p){return b[p]|(unsigned)b[p+1]<<8;}
/* A demo is the outer WRAM loader. Follow its bounded saved predecessor for
 * desktop device selection; the native CPU still executes the actual hooks. */
static unsigned LoaderEntry(const uint8_t*r){
 unsigned entry=word(r,0x1f9f56);
 if(r[0x1ff017]!=0x22||r[0x1ff01a]!=0x5f)return entry;
 int owner=0x1f0000+(int)word(r,0x1ff018)-80;
 if(owner<0x1f0000||owner>0x200000-96)return entry;
 unsigned p=(unsigned)owner+16;
 if(memcmp(r+p,"DSTDEM01",8))return entry;
 unsigned bytes=word(r,(unsigned)owner+10)+16,record=word(r,p+14);
 if(memcmp(r+owner,"DSTENG01",8)||word(r,owner+8)!=60||word(r,owner+12)!=31||word(r,owner+14)!=1||bytes<96||bytes>0x200000-(unsigned)owner||word(r,p+8)!=1||word(r,p+10)!=1||word(r,p+12)!=1||record<4||record>4096||(record&3)||word(r,p+16)!=bytes-96||r[p+20]!=0x4c)return 0;
 uint32_t hash=2166136261u;for(unsigned i=0;i<48;i++)hash=(hash^r[p+i])*16777619u;
 if(hash!=(uint32_t)(word(r,p+48)|word(r,p+50)<<16))return 0;
 return word(r,p+21);
}
/* This is hardware selection, not executable-code authorization. The tools
 * validate complete owned code before compiling; bound every host-side read. */
static int Requested(void){
 SuperFx*f=g_snes&&g_snes->cart?g_snes->cart->superfx:0;if(!f||!f->rom||f->rom_size<0x200000)return 0;const uint8_t*r=f->rom;
 if(r[0x1f9f55]!=0x4c)return 0;int address=0x1f0000+(int)LoaderEntry(r)-560;
 if(address<0x1f0000||address>0x200000-816)return 0;unsigned p=(unsigned)address+16;
 unsigned version=word(r,p+8);if(version!=1&&version!=3&&version!=5&&version!=7&&version!=9&&version!=11&&version!=13&&version!=15&&version!=17&&version!=19&&version!=21&&version!=23&&version!=25&&version!=27&&version!=29&&version!=31)return 0;unsigned size=((version>=13&&version<=16)||(version>=21&&version<=24)||version>=29)?1984:version>=9?1920:version>=5?3104:800;
 if((unsigned)address>0x200000-size-16||memcmp(r+address,"DSTENG01",8)||word(r,address+8)!=53||word(r,address+10)!=size||word(r,address+12)!=31||memcmp(r+p,"DSTMSE01",8)||word(r,p+10)>3||word(r,p+18)!=size||word(r,p+20)!=0x8e8||word(r,p+30)!=0)return 0;
 unsigned look=word(r,p+28);if(version>=5){if(look>7||(look&3)==0)return 0;}else if(look!=0)return 0;
 if(version==3||version==7||version==11||version==15||version==19||version==23||version==27||version==31){unsigned actions=word(r,p+26);for(unsigned i=0;i<4;i++)if(((actions>>(i*4))&15)>12)return 0;}else if(word(r,p+26)!=0)return 0;
 if(memcmp(r+0x228,"\x23\xb8\xf0",3))return 0;int turn=0x1f0000+(int)word(r,0x22b)-48;
 if(turn<0x1f0000||turn>0x200000-560)return 0;unsigned t=(unsigned)turn+16;
 return !memcmp(r+turn,"DSTENG01",8)&&word(r,turn+8)==30&&!memcmp(r+t,"DSTCIR01",8)&&word(r,t+8)==2&&(word(r,t+14)&8)!=0;
}
static int Ready(void){return port>=0&&g_snes&&g_snes->ram&&g_snes->ram[0x286a]==0x22&&g_snes->ram[0x286c]==0x67&&g_snes->ram[0x286d]==0x7e;}
static void Release(void){
 int owned_input=captured||buttons||blocked||remainder_x!=0||remainder_y!=0;
 if(captured){
#if SNESRECOMP_SDL3
  SDL_SetWindowRelativeMouseMode(captured,false);
#else
  SDL_SetRelativeMouseMode(SDL_FALSE);
#endif
 }
 captured=0;buttons=blocked=0;remainder_x=remainder_y=0;if(owned_input&&port>=0)joypad_mouse_clear(port);
}
void DoomNativeMouseReset(void){Release();if(port>=0)joypad_mouse_clear(port);}
void DoomNativeMouseSuspended(int value){suspended=value!=0;if(suspended)Release();}
int DoomNativeMousePort(void){return port+1;}
int DoomNativeMouseCaptured(void){return captured!=0;}
void DoomNativeMouseBeforeFrame(void){int wanted=Requested()?1:-1;if(wanted!=port){Release();if(port>=0)joypad_set_mouse(port,0);port=wanted;if(port>=0){joypad_set_multitap(port,0);joypad_set_mouse(port,1);}}if(port>=0&&(suspended||!Ready()||!SDL_GetKeyboardFocus()))Release();}
int DoomNativeMouseMotion(double x,double y){
 if(!captured||suspended||!Ready()||!isfinite(x)||!isfinite(y))return 0;
 if(DoomRendererMirrorControls())x=-x;
 double sx=fmax(-32767,fmin(32767,remainder_x+x)),sy=fmax(-32767,fmin(32767,remainder_y+y));int dx=(int)sx,dy=(int)sy;remainder_x=sx-dx;remainder_y=sy-dy;joypad_mouse_feed(port,dx,dy,buttons&~blocked);return 1;
}
int DoomNativeMouseEvent(const void*opaque){const SDL_Event*event=opaque;if(!event||port<0)return 0;
#if SNESRECOMP_SDL3
 int lost=event->type==SDL_EVENT_WINDOW_FOCUS_LOST;
#else
 int lost=event->type==SDL_WINDOWEVENT&&event->window.event==SDL_WINDOWEVENT_FOCUS_LOST;
#endif
 if(lost){Release();return 0;}if(suspended||!Ready()||!SDL_GetKeyboardFocus())return 0;
 if(event->type==SDL_KEYDOWN&&SNESRECOMP_SDL_EVENT_KEY(*event)==SDLK_ESCAPE&&captured){Release();return 1;}
 if(event->type==SDL_MOUSEMOTION)return captured?DoomNativeMouseMotion(event->motion.xrel,event->motion.yrel):0;
 if(event->type!=SDL_MOUSEBUTTONDOWN&&event->type!=SDL_MOUSEBUTTONUP)return 0;
 unsigned bit=event->button.button==SDL_BUTTON_LEFT?1u:event->button.button==SDL_BUTTON_RIGHT?2u:0;
 if(!bit)return captured!=0;int down=event->type==SDL_MOUSEBUTTONDOWN;
 if(!captured&&down&&bit==1){SDL_Window*focus=SDL_GetKeyboardFocus();
#if SNESRECOMP_SDL3
  if(SDL_SetWindowRelativeMouseMode(focus,true))captured=focus;
#else
  if(SDL_SetRelativeMouseMode(SDL_TRUE)==0)captured=focus;
#endif
  if(captured){blocked=1;buttons=1;}return 1;
 }
 if(down)buttons|=bit;else{buttons&=~bit;blocked&=~bit;}if(captured)joypad_mouse_feed(port,0,0,buttons&~blocked);return captured!=0;
}
