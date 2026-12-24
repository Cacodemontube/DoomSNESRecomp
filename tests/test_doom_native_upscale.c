#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "doom_native_upscale.h"
static uint32_t seed=1234567;
static uint32_t Next(void){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;}
static NATIVE_UPSCALE_ATTR void Reference(uint8_t*out,size_t op,const uint8_t*in,size_t ip,unsigned w,unsigned h,unsigned scale){
 for(unsigned y=0;y<h;y++){
  uint32_t*row=(uint32_t*)(out+(size_t)y*scale*op);
  const uint32_t*source=(const uint32_t*)(in+(size_t)y*ip);
  for(unsigned x=0;x<w;x++)for(unsigned sx=0;sx<scale;sx++)row[x*scale+sx]=source[x];
  for(unsigned sy=1;sy<scale;sy++)memcpy((uint8_t*)row+sy*op,row,(size_t)w*scale*4);
 }
}
int main(void){
 static const unsigned widths[]={1,2,3,4,5,7,8,15,16,17,255,256,257,286,320,352,368,384,448};
 static const unsigned heights[]={1,3,7,17,224};
 for(unsigned c=0;c<8192;c++){
  unsigned w=widths[Next()%(sizeof(widths)/sizeof(*widths))],h=heights[Next()%5],scale=1+(c%4);
  size_t ip=w*4+(Next()%8)*4,op=w*scale*4+(Next()%8)*4;
  size_t ib=ip*h+128,ob=op*h*scale+128;
  uint8_t*in=malloc(ib),*copy=malloc(ib),*a=malloc(ob),*b=malloc(ob);
  if(!in||!copy||!a||!b)return 10;
  for(size_t i=0;i<ib;i++)in[i]=(c%11==0)?0:(c%13==0)?255:(uint8_t)Next();
  memcpy(copy,in,ib);memset(a,0xa5,ob);memset(b,0xa5,ob);
  size_t ia=32+(Next()%4)*4,oa=32+(Next()%4)*4;
  Reference(a+oa,op,in+ia,ip,w,h,scale);
  UpscaleNativeFrame(b+oa,op,in+ia,ip,w,h,scale);
  if(memcmp(a,b,ob)||memcmp(in,copy,ib)){
   fprintf(stderr,"case%u w%u h%u scale%u input_pitch%llu output_pitch%llu offsets%llu/%llu differs\n",c,w,h,scale,(unsigned long long)ip,(unsigned long long)op,(unsigned long long)ia,(unsigned long long)oa);return 1;
  }
  free(in);free(copy);free(a);free(b);
 }
 puts("8192 exact RGBA/padding/canary/source-preservation cases; scales1..4, odd widths, pitches, aligned and unaligned SSE2 loads/stores");
 return 0;
}
