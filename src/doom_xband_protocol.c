#include "doom_xband_protocol.h"
/* xbcomm.a _XBSendPacket48 / _XBGetPacket48. Preserve both ADC and ROR
 * carry bits; a plain rotate/xor checksum is not equivalent. */
uint16_t DoomXbandChecksum(const DoomXbandPacket *p) {
    uint32_t a=(p->joy_timing>>1)+0x524cu+(p->joy_timing&1u);
    unsigned carry=a>0xffffu;
    uint16_t v=(uint16_t)a ^ p->target;
    unsigned borrow=!(v&1u);
    v=(uint16_t)((v>>1)|(carry<<15));
    return (uint16_t)(v-p->weapon_sync-borrow);
}
static void Word(uint8_t *b,uint16_t v) { b[0]=(uint8_t)v;b[1]=(uint8_t)(v>>8); }
static uint16_t Read(const uint8_t *b) { return (uint16_t)(b[0]|b[1]<<8); }
void DoomXbandEncode(uint8_t bytes[8],const DoomXbandPacket *p) {
    Word(bytes,p->joy_timing);Word(bytes+2,p->target);Word(bytes+4,p->weapon_sync);
    Word(bytes+6,DoomXbandChecksum(p));
}
int DoomXbandDecode(DoomXbandPacket *packet,const uint8_t *b,size_t size) {
    if(!packet || !b || size!=8)return 0;
    DoomXbandPacket p={Read(b),Read(b+2),Read(b+4)};
    if(Read(b+6)!=DoomXbandChecksum(&p))return 0;
    *packet=p;return 1;
}
DoomXbandPacket DoomXbandBotPacket(uint32_t tick,uint16_t sync) {
    /* SNES pad bits: walk, alternate turning direction, periodically fire.
     * Packet target=1 is the source's end-of-target-list sentinel. */
    uint16_t joy=0x0800;
    joy|=(tick/120)&1 ? 0x0100 : 0x0200;
    if(tick%60<20)joy|=0x4000;
    DoomXbandPacket p={(uint16_t)(joy|3u),1,(uint16_t)(sync&0xff00u)};
    return p;
}
