#ifndef DOOM_NATIVE_UPSCALE_H
#define DOOM_NATIVE_UPSCALE_H
/* Exact nearest-neighbor base-frame enlargement. SSE2 is optional. */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#if defined(__SSE2__) && !defined(NATIVE_UPSCALE_FORCE_SCALAR)
#include <emmintrin.h>
#endif
#ifndef NATIVE_UPSCALE_ATTR
#define NATIVE_UPSCALE_ATTR
#endif
static NATIVE_UPSCALE_ATTR void UpscaleNativeFrame(uint8_t *out,size_t out_pitch,
 const uint8_t *in,size_t in_pitch,unsigned width,unsigned height,unsigned scale) {
#if defined(__SSE2__) && !defined(NATIVE_UPSCALE_FORCE_SCALAR)
 if(scale==2) {
  for(unsigned y=0;y<height;y++) {
   const uint32_t *source=(const uint32_t *)(in+y*in_pitch);
   uint8_t *row=out+(size_t)y*2*out_pitch;
   unsigned x=0;
   for(;x+4<=width;x+=4) {
    __m128i pixels=_mm_loadu_si128((const __m128i *)(source+x));
    _mm_storeu_si128((__m128i *)(row+(size_t)x*8),_mm_unpacklo_epi32(pixels,pixels));
    _mm_storeu_si128((__m128i *)(row+(size_t)x*8+16),_mm_unpackhi_epi32(pixels,pixels));
   }
   for(;x<width;x++) {
    uint64_t pair=(uint64_t)source[x]|((uint64_t)source[x]<<32);
    memcpy(row+(size_t)x*8,&pair,sizeof(pair));
   }
   memcpy(row+out_pitch,row,(size_t)width*8);
  }
  return;
 }
#endif
 for(unsigned y=0;y<height;y++) {
  uint32_t *row=(uint32_t *)(out+(size_t)y*scale*out_pitch);
  const uint32_t *source=(const uint32_t *)(in+(size_t)y*in_pitch);
  for(unsigned x=0;x<width;x++)
   for(unsigned sx=0;sx<scale;sx++)row[x*scale+sx]=source[x];
  for(unsigned sy=1;sy<scale;sy++)
   memcpy((uint8_t *)row+sy*out_pitch,row,(size_t)width*scale*4);
 }
}

#endif
