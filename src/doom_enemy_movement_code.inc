/* Exact owned full/shared movement tables; no new patch ranges are granted. */
#ifndef DOOM_ENEMY_MOVEMENT_CODE_INCLUDED
#define DOOM_ENEMY_MOVEMENT_CODE_INCLUDED
static unsigned EnemyMovementPayload(const uint8_t*b,unsigned*body_size){
 if(b[0x1265]!=0x5f)return 0;
 const uint8_t code[]={0xa0,0,0x3f,0xdf,0x3d,0xa0,0,0x3e,0x74,0x3f,0x88,0x1e,0x52};for(unsigned i=0;i<sizeof(code);i++)if(i!=1&&b[0x1264+i]!=code[i])return 0;
 unsigned p=0x1f0000+Word16(b+0x1fda47);if(p<0x1f0010||p>0x200000-16)return 0;const uint8_t*h=b+p-16;unsigned kind=Word16(h+8),size=Word16(h+10),count=9;
 if(memcmp(h,"DSTENG01",8)||Word16(h+12)!=31||Word16(h+14)!=1||size>0x200000-p)return 0;
 if(kind==2){if(size!=576)return 0;for(unsigned e=0;e<9;e++)if(0x1f0000+Word16(b+0x1fda47+e*25)!=p+e*64)return 0;}
 else if(kind==23){
  if(size<96||size>608||(size-32)%64)return 0;count=(size-32)/64;const uint8_t*f=b+p+size-32;if(memcmp(f,"DSTMOV01",8)||f[8]!=count)return 0;
  unsigned seen=0,next=0;for(unsigned e=0;e<9;e++){unsigned index=f[9+e];if(index>=count)return 0;if(!(seen&(1u<<index))){if(index!=next++)return 0;seen|=1u<<index;}if(0x1f0000+Word16(b+0x1fda47+e*25)!=p+index*64)return 0;}if(next!=count)return 0;
  for(unsigned i=18;i<32;i++)if(f[i])return 0;for(unsigned i=0;i<count;i++)for(unsigned j=0;j<i;j++)if(!memcmp(b+p+i*64,b+p+j*64,64))return 0;
 }else return 0;
 const int cosine[]={10000,9239,7071,3827,0,-3827,-7071,-9239,-10000,-9239,-7071,-3827,0,3827,7071,9239},sine[]={0,3827,7071,9239,10000,9239,7071,3827,0,-3827,-7071,-9239,-10000,-9239,-7071,-3827};
 for(unsigned i=0;i<count;i++)for(unsigned skill=0;skill<2;skill++){const uint8_t*t=b+p+i*64+skill*32;int speed=t[0];if(speed>127)return 0;for(unsigned d=0;d<16;d++)if(t[d*2]!=(uint8_t)(speed*cosine[d]/10000)||t[d*2+1]!=(uint8_t)(speed*sine[d]/10000))return 0;}
 if(body_size)*body_size=size;return p;
}
#endif
