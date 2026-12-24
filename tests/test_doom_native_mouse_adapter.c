#define SDL_MAIN_HANDLED 1
#include "desktop/sdl_compat.h"
#include <stdio.h>
#include <stdlib.h>
static SDL_Window*focus;
static unsigned captures,releases;
static SDL_Window*TestFocus(void){return focus;}
#if SNESRECOMP_SDL3
static bool TestCapture(SDL_Window*w,bool on){(void)w;if(on)captures++;else releases++;return true;}
#else
static int TestCapture(SDL_bool on){if(on)captures++;else releases++;return 0;}
#endif
#define SDL_GetKeyboardFocus TestFocus
#if SNESRECOMP_SDL3
#define SDL_SetWindowRelativeMouseMode TestCapture
#else
#define SDL_SetRelativeMouseMode TestCapture
#endif
#include "../src/doom_native_mouse.c"
static bool mirror_controls;
bool DoomRendererMirrorControls(void){return mirror_controls;}
Snes*g_snes;
static unsigned checks;
#define CHECK(x) do{checks++;if(!(x)){fprintf(stderr,"FAIL line%d %s\n",__LINE__,#x);return 1;}}while(0)
static void Put(uint8_t*b,unsigned p,unsigned v){b[p]=v;b[p+1]=v>>8;}
static int SelectionChecks(SuperFx*fx){
 uint8_t*r=fx->rom;unsigned address=0x1f0000+word(r,0x1f9f56)-560,p=address+16;uint8_t saved[48];memcpy(saved,r+address,48);
 unsigned sizes[]={0,799,800,801,1919,1920,1921,1983,1984,1985,3103,3104,3105,65535};
 for(unsigned version=0;version<=34;version++)for(unsigned n=0;n<sizeof(sizes)/sizeof(sizes[0]);n++)for(unsigned look=0;look<=8;look++)for(unsigned active=0;active<2;active++){
  memcpy(r+address,saved,48);Put(r,address+10,sizes[n]);Put(r,p+18,sizes[n]);Put(r,p+8,version);Put(r,p+10,active?0:4);Put(r,p+26,(version==3||version==7||version==11||version==15||version==19||version==23||version==27||version==31)?0x4529:0);Put(r,p+28,look);Put(r,p+30,0);
  int wanted=active&&(version==1||version==3||version==5||version==7||version==9||version==11||version==13||version==15||version==17||version==19||version==21||version==23||version==25||version==27||version==29||version==31)&&sizes[n]==(((version>=13&&version<=16)||(version>=21&&version<=24)||version>=29)?1984:version>=9?1920:version>=5?3104:800)&&address<=0x200000-sizes[n]-16&&(version>=5?(look<=7&&(look&3)!=0):look==0);
  CHECK(Requested()==wanted);
 }
 memcpy(r+address,saved,48);CHECK(Requested());unsigned version=word(r,p+8);
 for(unsigned nibble=0;nibble<4;nibble++){Put(r,p+8,((version-1)/4)*4+3);Put(r,p+26,13u<<(nibble*4));CHECK(!Requested());memcpy(r+address,saved,48);}
 Put(r,p+30,1);CHECK(!Requested());memcpy(r+address,saved,48);unsigned bytes=fx->rom_size;fx->rom_size=0x1fffff;CHECK(!Requested());fx->rom_size=bytes;fx->rom=0;CHECK(!Requested());fx->rom=r;
 unsigned entry=word(r,0x1f9f56);Put(r,0x1f9f56,0xffff);CHECK(!Requested());Put(r,0x1f9f56,entry);CHECK(Requested());return 0;
}
static uint8_t*Load(const char*path){FILE*f=fopen(path,"rb");uint8_t*b=malloc(0x200000);if(!f||!b||fread(b,1,0x200000,f)!=0x200000)exit(2);fclose(f);return b;}
static unsigned Header(Snes*s){joypad_auto_read(s);return joypad_auto_read_reg_addr(s,0x421a)|(unsigned)joypad_auto_read_reg_addr(s,0x421b)<<8;}
static unsigned Motion(Snes*s){unsigned v=0;for(int i=0;i<16;i++)v=(v<<1)|joypad_read_port(s,1);return v;}
static int Button(unsigned type,unsigned button){SDL_Event event;memset(&event,0,sizeof(event));event.type=type;event.button.button=(uint8_t)button;return DoomNativeMouseEvent(&event);}
static int DemoSelectionChecks(SuperFx*fx,const char*path){
 uint8_t*saved=fx->rom,*r=Load(path);fx->rom=r;CHECK(Requested());DoomNativeMouseBeforeFrame();CHECK(DoomNativeMousePort()==2);
 unsigned owner=0x1f0000+word(r,0x1ff018)-80;CHECK(!memcmp(r+owner+16,"DSTDEM01",8));
 unsigned fields[]={8,10,12,14,16,24,26,28,30,32,36,37,40,44,48,60,64};
 for(unsigned i=0;i<sizeof(fields)/sizeof(fields[0]);i++){unsigned at=owner+fields[i];r[at]^=1;CHECK(!Requested());r[at]^=1;CHECK(Requested());}
 r[owner+64]^=1;DoomNativeMouseBeforeFrame();CHECK(DoomNativeMousePort()==0&&!joypad_get_mouse(1));r[owner+64]^=1;DoomNativeMouseBeforeFrame();CHECK(DoomNativeMousePort()==2);
 fx->rom=saved;DoomNativeMouseBeforeFrame();free(r);return 0;
}
/* Only the metadata read by Requested is needed for the SDL/serial checks.
 * The existing file-based path can also exercise real converter output. */
static uint8_t *MouseFixture(int enabled) {
 uint8_t *r=calloc(1,0x200000);
 if(!r)exit(2);
 if(!enabled)return r;
 const unsigned owner=0x1f4000, p=owner+16, turn=0x1f2000;
 r[0x1f9f55]=0x4c;Put(r,0x1f9f56,owner-0x1f0000+560);
 memcpy(r+owner,"DSTENG01",8);Put(r,owner+8,53);Put(r,owner+10,800);Put(r,owner+12,31);
 memcpy(r+p,"DSTMSE01",8);Put(r,p+8,1);Put(r,p+18,800);Put(r,p+20,0x8e8);
 memcpy(r+0x228,"\x23\xb8\xf0",3);Put(r,0x22b,turn-0x1f0000+48);
 memcpy(r+turn,"DSTENG01",8);Put(r,turn+8,30);
 memcpy(r+turn+16,"DSTCIR01",8);Put(r,turn+24,2);Put(r,turn+30,8);
 return r;
}
int main(int argc,char**argv){
 if(argc!=1&&argc!=3&&argc!=4)return 2;
 uint8_t *on=argc==1?MouseFixture(1):Load(argv[1]);
 uint8_t *off=argc==1?MouseFixture(0):Load(argv[2]),ram[0x20000]={0};
 SuperFx fx={0};Cart cart={0};Snes machine={0};fx.rom=on;fx.rom_size=0x200000;fx.ram=ram;fx.ram_size=sizeof(ram);cart.superfx=&fx;machine.cart=&cart;machine.ram=ram;g_snes=&machine;focus=(SDL_Window*)(uintptr_t)1;joypad_reset_state();
 if(SelectionChecks(&fx))return 1;DoomNativeMouseBeforeFrame();CHECK(DoomNativeMousePort()==2&&joypad_get_mouse(1)&&!joypad_get_mouse(0));CHECK(!Button(SDL_MOUSEBUTTONDOWN,SDL_BUTTON_LEFT)&&!DoomNativeMouseCaptured());
 ram[0x286a]=0x22;ram[0x286c]=0x67;ram[0x286d]=0x7e;CHECK(Button(SDL_MOUSEBUTTONDOWN,SDL_BUTTON_LEFT)&&DoomNativeMouseCaptured()&&captures==1);CHECK((Header(&machine)&0xc0)==0);Motion(&machine);
 SDL_Event event;memset(&event,0,sizeof(event));event.type=SDL_MOUSEMOTION;event.motion.xrel=1.5f;event.motion.yrel=-2.25f;CHECK(DoomNativeMouseEvent(&event));CHECK(DoomNativeMouseMotion(.5,.25));CHECK((Header(&machine)&0xc0)==0);CHECK(Motion(&machine)==0x8202);CHECK(Button(SDL_MOUSEBUTTONUP,SDL_BUTTON_LEFT));CHECK(Button(SDL_MOUSEBUTTONDOWN,SDL_BUTTON_LEFT));CHECK((Header(&machine)&0xc0)==0x40);Motion(&machine);CHECK(Button(SDL_MOUSEBUTTONDOWN,SDL_BUTTON_RIGHT));CHECK((Header(&machine)&0xc0)==0xc0);Motion(&machine);
 mirror_controls=true;
 CHECK(DoomNativeMouseMotion(2,-3));Header(&machine);CHECK(Motion(&machine)==0x8382);
 mirror_controls=false;
 CHECK(DoomNativeMouseMotion(100,50));
#if SNESRECOMP_SDL3
 event.type=SDL_EVENT_WINDOW_FOCUS_LOST;
#else
 event.type=SDL_WINDOWEVENT;event.window.event=SDL_WINDOWEVENT_FOCUS_LOST;
#endif
 DoomNativeMouseEvent(&event);CHECK(!DoomNativeMouseCaptured()&&releases==1);CHECK((Header(&machine)&0xc0)==0);CHECK((Motion(&machine)&0x7f7f)==0);
 CHECK(Button(SDL_MOUSEBUTTONDOWN,SDL_BUTTON_LEFT));event.type=SDL_KEYDOWN;
#if SNESRECOMP_SDL3
 event.key.key=SDLK_ESCAPE;
#else
 event.key.keysym.sym=SDLK_ESCAPE;
#endif
 CHECK(DoomNativeMouseEvent(&event)&&!DoomNativeMouseCaptured());CHECK(!DoomNativeMouseMotion(3,4));
 CHECK(Button(SDL_MOUSEBUTTONDOWN,SDL_BUTTON_LEFT));DoomNativeMouseSuspended(1);CHECK(!DoomNativeMouseCaptured()&&!Button(SDL_MOUSEBUTTONDOWN,SDL_BUTTON_LEFT));DoomNativeMouseSuspended(0);CHECK(!DoomNativeMouseCaptured());CHECK(Button(SDL_MOUSEBUTTONDOWN,SDL_BUTTON_LEFT));CHECK(!DoomNativeMouseMotion(NAN,0)&&!DoomNativeMouseMotion(0,INFINITY));CHECK(DoomNativeMouseMotion(1e20,-1e20));Header(&machine);CHECK(Motion(&machine)==0xff7f);
 focus=0;DoomNativeMouseBeforeFrame();CHECK(!DoomNativeMouseCaptured());joypad_mouse_feed(1,7,-8,1);DoomNativeMouseBeforeFrame();CHECK((Header(&machine)&0xc0)==0x40);CHECK(Motion(&machine)==0x8807);focus=(SDL_Window*)(uintptr_t)1;CHECK(Button(SDL_MOUSEBUTTONDOWN,SDL_BUTTON_LEFT));fx.rom=off;DoomNativeMouseBeforeFrame();CHECK(DoomNativeMousePort()==0&&!DoomNativeMouseCaptured()&&!joypad_get_mouse(1));CHECK(!DoomNativeMouseEvent(&event));
 fx.rom=on;DoomNativeMouseBeforeFrame();CHECK(DoomNativeMousePort()==2);on[0x1f9f55]^=1;DoomNativeMouseBeforeFrame();CHECK(DoomNativeMousePort()==0&&!joypad_get_mouse(1));on[0x1f9f55]^=1;DoomNativeMouseBeforeFrame();CHECK(DoomNativeMousePort()==2);DoomNativeMouseReset();CHECK(!DoomNativeMouseCaptured());if(argc==4&&DemoSelectionChecks(&fx,argv[3]))return 1;
 free(on);free(off);
 printf("PASS %u native mouse adapter checks with %s and simulated SDL input.\n",checks,argc==1?"test metadata":"converter ROMs");
 return 0;
}
