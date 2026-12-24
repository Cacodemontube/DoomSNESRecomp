/* Cache-fetch optimization must preserve the complete GSU state, including
 * cache contents, pending transfer completion order and clock credit. */
#include "../snesrecomp/runner/src/snes/superfx.c"
#include "fixtures/superfx_opcode_cache_reference.inc"
#include <time.h>
#define CHECK(x) do { if(!(x)) {fprintf(stderr,"line %d bank=%u base=%04x speed=%u pending=%u line=%u: %s\n",__LINE__,bank,cbr,speed,pending,line,#x);exit(1);} } while(0)
int main(int argc,char **argv) {
  uint8_t *rom=malloc(0x200000),*ram=malloc(0x20000),*other=malloc(0x20000);
  if(!rom || !ram || !other)return 1;
  uint32_t random=0x789abcde;
  for(unsigned i=0;i<0x200000;i++){random=random*1664525u+1013904223u;rom[i]=(uint8_t)(random>>24);}
  for(unsigned i=0;i<0x20000;i++){random=random*1664525u+1013904223u;ram[i]=(uint8_t)(random>>24);}
  SuperFx *base=superfx_create(rom,0x200000,ram,0x20000);
  if(!base)return 1;
  const unsigned bases[]={0,0x7ff0,0x8000,0xfff0};
  unsigned checked=0;
  for(unsigned bank=0;bank<128;bank++)for(unsigned bi=0;bi<4;bi++)
  for(unsigned speed=0;speed<2;speed++)for(unsigned pending=0;pending<7;pending++)
  for(unsigned line=0;line<33;line++) {
    unsigned cbr=bases[bi];SuperFx actual=*base;actual.pbr=bank;actual.cbr=cbr;
    actual.clsr=speed;actual.sfr=SFR_G|SFR_R;actual.clock_credit=10000;
    /* Include a pending ROM read from the very RAM byte being written. */
    actual.rombr=0x70;actual.rambr=0;actual.ramar=0x1234;actual.ramdr=0x42;
    actual.r[14].data=0x1234;
    actual.romcl=pending==0 ? 0 : pending==1 ? 2 : pending==2 ? 10 : pending==3 ? 0 : 6;
    actual.ramcl=pending==0 ? 0 : pending==1 ? 10 : pending==2 ? 2 : pending==3 ? 6 : pending==4 ? 0 : 6;
    if(pending==6 && line<32)actual.cache_valid[line]=true;
    else if(line&1)actual.cache_valid[(line-1)&31]=true;
    SuperFx expected=actual;expected.ram=other;memcpy(other,ram,0x20000);
    uint16_t address=(uint16_t)(cbr+line*16+(bank&15));
    uint8_t got=read_opcode(&actual,address),want=read_opcode_reference(&expected,address);
    expected.ram=ram;
    CHECK(got==want);CHECK(memcmp(&actual,&expected,sizeof(actual))==0);
    CHECK(memcmp(ram,other,0x20000)==0);
    checked++;
  }
  printf("GSU opcode cache: %u bank/wrap/speed/transfer/cache cases match full state and RAM\n",checked);
  if(argc==2 && !strcmp(argv[1],"--benchmark")) {
    for(unsigned mode=0;mode<2;mode++) {
      uint32_t sink=0;
      SuperFx fx=*base;fx.pbr=0;fx.cbr=0x8000;fx.clsr=1;fx.romcl=fx.ramcl=0;
      clock_t start=clock();
      for(unsigned i=0;i<4000000;i++) {
        uint16_t address=0x8000|(i&511);fx.cache_valid[(i&511)>>4]=false;
        sink+=mode ? read_opcode_reference(&fx,address) : read_opcode(&fx,address);
      }
      printf("%s ROM-cache misses: %.3f ms clock_credit=%lld checksum=%u\n",
          mode ? "reference" : "bulk",1000.0*(clock()-start)/CLOCKS_PER_SEC,(long long)fx.clock_credit,sink);
    }
  }
  superfx_destroy(base);free(rom);free(ram);free(other);return 0;
}
