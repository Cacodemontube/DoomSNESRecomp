/* Fast dispatch must preserve the full GSU state, trace and pending RAM/ROM transfers. */
#include "../snesrecomp/runner/src/snes/superfx.c"
#include "fixtures/superfx_step_reference.inc"
static unsigned random_state=0x9e3779b9u;
static unsigned Next(void){random_state=random_state*1664525u+1013904223u;return random_state;}
#define CHECK(x) do {if(!(x)){fprintf(stderr,"case=%u op=%02x alt=%u B=%u src=%u dst=%u history=%u: %s\n",checked,op,a,b,src,dst,history,#x);return 1;}}while(0)
int main(void){
 uint8_t *rom=malloc(0x200000),*seed=malloc(0x20000),*ram=malloc(0x20000),*other=malloc(0x20000);
 if(!rom || !seed || !ram || !other)return 2;
 for(unsigned i=0;i<0x200000;i++)rom[i]=Next()>>24;
 for(unsigned i=0;i<0x20000;i++)seed[i]=Next()>>24;
 SuperFx *base=superfx_create(rom,0x200000,ram,0x20000);if(!base)return 2;
 unsigned checked=0;
 for(unsigned op=0;op<256;op++) {
  if(!((op>=0x3d && op<=0x3f)||(op>=0x10 && op<=0x1f)||(op>=0xb0 && op<=0xbf)))continue;
  for(unsigned a=0;a<4;a++)for(unsigned b=0;b<2;b++)
  for(unsigned src=0;src<16;src++)for(unsigned dst=0;dst<16;dst++)
  for(unsigned history=0;history<2;history++)for(unsigned speed=0;speed<2;speed++) {
   SuperFx actual=*base;memcpy(ram,seed,0x20000);memcpy(other,seed,0x20000);
   for(unsigned reg=0;reg<16;reg++){actual.r[reg].data=Next();actual.r[reg].modified=(Next()>>16)&1;}
   for(unsigned byte=0;byte<512;byte++)actual.cache[byte]=(uint8_t)(byte*7);
   for(unsigned line=0;line<32;line++)actual.cache_valid[line]=Next()&1;
   actual.sfr=(Next()&~(SFR_ALT1|SFR_ALT2|SFR_B))|SFR_G|(a<<8)|(b?SFR_B:0);
   actual.sreg=src;actual.dreg=dst;actual.pipeline=op;actual.clsr=speed;
   const unsigned banks[]={0,0x3f,0x40,0x70};actual.pbr=banks[(Next()>>16)&3];
   actual.rombr=(Next()&1)?0x70:0;actual.rambr=(Next()>>16)&1;
   actual.cbr=(uint16_t)Next()&0xfff0;actual.clock_credit=(int)Next();
   actual.romcl=(Next()>>16)&7;actual.ramcl=(Next()>>16)&7;
   actual.ramar=Next();actual.ramdr=Next();
   actual.pipeline_pc=((uint32_t)actual.pbr<<16)|actual.r[15].data;
   actual.instruction_count=Next();
   SuperFx expected=actual;expected.ram=other;
   run_one_with_history(&actual,history);reference_step(&expected,history);
   expected.ram=ram;
   CHECK(!memcmp(&actual,&expected,sizeof(actual)));
   CHECK(!memcmp(ram,other,0x20000));checked++;
  }
 }
 printf("Fast register/prefix steps: %u complete-state/RAM/trace cases match original dispatch\n",checked);
 superfx_destroy(base);free(rom);free(seed);free(ram);free(other);return 0;
}
