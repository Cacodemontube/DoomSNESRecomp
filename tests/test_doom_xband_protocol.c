#include "doom_xband_protocol.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);return 1;} } while(0)
/* Independent instruction-by-instruction 65816 arithmetic model. */
static uint16_t Oracle(DoomXbandPacket p) {
    unsigned c=p.joy_timing&1,a=p.joy_timing/2;
    unsigned sum=a+0x524c+c;c=sum>=65536;a=sum%65536;
    a^=p.target;
    unsigned next=a&1;a=a/2+c*32768;c=next;
    return (uint16_t)(a-p.weapon_sync-(c?0:1));
}
int main(void) {
    DoomXbandPacket p={0,0,0},out={123,456,789};uint8_t bytes[8];
    const uint8_t zero[]={0,0,0,0,0,0,0x25,0x29};
    DoomXbandEncode(bytes,&p);CHECK(!memcmp(bytes,zero,8));
    for(unsigned n=0;n<65536;n++) {
        p=(DoomXbandPacket){(uint16_t)n,(uint16_t)(n*17u),(uint16_t)(n^0x9a35)};
        CHECK(DoomXbandChecksum(&p)==Oracle(p));
        DoomXbandEncode(bytes,&p);CHECK(DoomXbandDecode(&out,bytes,8));
        CHECK(out.joy_timing==p.joy_timing && out.target==p.target && out.weapon_sync==p.weapon_sync);
        if(n%1024==0)for(unsigned bit=0;bit<64;bit++) {
            bytes[bit/8]^=1u<<(bit%8);
            CHECK(!DoomXbandDecode(&out,bytes,8));
            bytes[bit/8]^=1u<<(bit%8);
        }
    }
    p=out;CHECK(!DoomXbandDecode(&out,bytes,7));CHECK(!memcmp(&p,&out,sizeof(p)));
    CHECK(!DoomXbandDecode(&out,bytes,9));CHECK(!DoomXbandDecode(NULL,bytes,8));
    for(unsigned n=0;n<10000;n++) {
        p=DoomXbandBotPacket(n,0x5600);out=DoomXbandBotPacket(n,0x5600);
        CHECK(!memcmp(&p,&out,sizeof(p)));CHECK((p.joy_timing&15)==3 && p.target==1);
        DoomXbandEncode(bytes,&p);CHECK(DoomXbandDecode(&out,bytes,8));
    }
    puts("XBAND: checksum oracle, 65536 packet roundtrips, corruption rejection and deterministic input bot passed");return 0;
}
