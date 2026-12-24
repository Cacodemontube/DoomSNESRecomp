#include "doom_pause_music_template.inc"
static unsigned PauseMusicPayload(const uint8_t*b){
 unsigned p=0x1f0000+Word16(b+0x1fa756);if(p<0x1f0010||p>0x200000-96)return 0;
 const uint8_t bridge[]={0x20,(uint8_t)p,(uint8_t)(p>>8),0xea,0xea,0xea,0xea,0xea,0xea,0xea,0xea,0xea,0xea};
 if(memcmp(b+0x1fa755,bridge,sizeof(bridge)))return 0;
 const uint8_t*h=b+p-16;if(memcmp(h,"DSTENG01",8)||Word16(h+8)!=17||Word16(h+10)!=96||Word16(h+12)!=31||Word16(h+14)!=1)return 0;
 unsigned enabled=Word16(b+p+94);if(enabled>1||memcmp(b+p,enabled?pause_music_on:pause_music_off,96))return 0;
 const uint8_t native[]={0x22,0x4e,0x51,0x7e},nop[]={0xea,0xea,0xea,0xea};const uint8_t*command=enabled?nop:native;
 return memcmp(b+0x1fa44a,command,4)||memcmp(b+0x1fa65a,command,4)?0:p;
}
static int PauseMusicValid(const uint8_t*b){
 const uint8_t toggle[]={0xc8,0xc8,0xb7,0x82,0x85,0,0xb2,0,0x49,0xff,0xff,0x92,0},command[]={0x22,0x4e,0x51,0x7e};
 if(!memcmp(b+0x1fa755,toggle,sizeof(toggle)))return !memcmp(b+0x1fa44a,command,4)&&!memcmp(b+0x1fa65a,command,4);
 return PauseMusicPayload(b)!=0;
}
