/* Native automap sector graph validation. Word16 and string functions supplied
 * by the patch loader. All offsets refer to the supported 2 MiB engine. */
#include "doom_automap_sector_template.inc"
#include "doom_automap_live_template.inc"
#include "doom_automap_live_v3_template.inc"
#include "doom_automap_live_v4_template.inc"
static int AutomapSectorLive(const uint8_t*b,unsigned p){return Word16(b+p-6)==AUTOMAP_LIVE_CODE_SIZE||Word16(b+p-6)==AUTOMAP_LIVE_V3_CODE_SIZE||Word16(b+p-6)==AUTOMAP_LIVE_V4_CODE_SIZE;}
static int AutomapTimingTableValid(const uint8_t*b){
 const uint8_t bank[]={0xa0,0,0x3f,0xdf};if(memcmp(b+0x5574,bank,sizeof(bank)))return 0;
 for(unsigned n=0;n<40;n++)if(Word16(b+0x558e + n*2)!=n*256/3)return 0;
 return 1;
}
static int AutomapTimingNative(const uint8_t*b){
 const uint8_t code[]={0xb7,0x57,0xf1,0x8e,0xd5,0x1e,0x51,0xef,0xde,0x3d,0xef,0x3e,0xa0,4};
 return AutomapTimingTableValid(b)&&!memcmp(b+0x5578,code,sizeof(code));
}
static int AutomapTimingLinked(const uint8_t*b,unsigned p){
 unsigned target=p+(Word16(b+p+88)==3?AUTOMAP_LIVE_V3_TIMING_OFFSET:Word16(b+p+88)==4?AUTOMAP_LIVE_V4_TIMING_OFFSET:AUTOMAP_LIVE_TIMING_OFFSET);
 const uint8_t bridge[]={0xf0,(uint8_t)target,(uint8_t)(target>>8),0xa8,0x5e,0x3d,0x98,1,1,1,1,1,1,1};
 return AutomapTimingTableValid(b)&&!memcmp(b+0x5578,bridge,sizeof(bridge));
}
static unsigned AutomapSectorPayload(const uint8_t*b){
 unsigned p=0x1e0000+Word16(b+0x6aa4);
 if(p<0x1e0010||p>0x1f0000-2976)return 0;
 const uint8_t bridge[]={0xf0,(uint8_t)p,(uint8_t)(p>>8),0xa8,0x5e,0x3d,0x98,1,1,1,1,1};
 if(memcmp(b+0x6aa3,bridge,sizeof(bridge)))return 0;
 const uint8_t*h=b+p-16;
 if(memcmp(h,"DSTENG01",8)||Word16(h+8)!=15||Word16(h+12)!=30||Word16(h+14)!=1)return 0;
 if(AutomapSectorLive(b,p)){
  unsigned old3=Word16(b+p+88)==3,old4=Word16(b+p+88)==4,size=old3?AUTOMAP_LIVE_V3_CODE_SIZE:old4?AUTOMAP_LIVE_V4_CODE_SIZE:AUTOMAP_LIVE_CODE_SIZE;
  if(Word16(b+p-6)!=size||p+size>0x1f0000||memcmp(b+p+80,old3?"DSTAML03":old4?"DSTAML04":"DSTAML05",8)||Word16(b+p+88)!=(old3?3:old4?4:5)||Word16(b+p+94)>(old3||old4?0u:1u)||!AutomapTimingLinked(b,p))return 0;
  unsigned enabled=Word16(b+p+90),workspace=Word16(b+p+92);if(enabled>1)return 0;
  uint8_t expected[((unsigned)AUTOMAP_LIVE_CODE_SIZE>(unsigned)AUTOMAP_LIVE_V3_CODE_SIZE?AUTOMAP_LIVE_CODE_SIZE:AUTOMAP_LIVE_V3_CODE_SIZE)>AUTOMAP_LIVE_V4_CODE_SIZE?((unsigned)AUTOMAP_LIVE_CODE_SIZE>(unsigned)AUTOMAP_LIVE_V3_CODE_SIZE?AUTOMAP_LIVE_CODE_SIZE:AUTOMAP_LIVE_V3_CODE_SIZE):AUTOMAP_LIVE_V4_CODE_SIZE];
  if(workspace==0x9de2){if(old3)AutomapLiveV3Expected_9de2(expected,p,enabled);else if(old4)AutomapLiveV4Expected_9de2(expected,p,enabled);else if(Word16(b+p+94))AutomapLiveExpected_9de2_fast(expected,p,enabled);else AutomapLiveExpected_9de2(expected,p,enabled);}
  else if(workspace==0xa22a){if(old3)AutomapLiveV3Expected_a22a(expected,p,enabled);else if(old4)AutomapLiveV4Expected_a22a(expected,p,enabled);else if(Word16(b+p+94))AutomapLiveExpected_a22a_fast(expected,p,enabled);else AutomapLiveExpected_a22a(expected,p,enabled);}
  else return 0;
  return memcmp(expected,b+p,size)?0:p;
 }
 if(Word16(h+10)!=2976||!AutomapTimingNative(b))return 0;
 unsigned enabled=Word16(b+p+394);if(enabled>1)return 0;
 uint8_t expected[2976];AutomapSectorExpected(expected,p,enabled);
 memcpy(expected+256,b+p+256,108);
 return memcmp(expected,b+p,sizeof(expected))?0:p;
}
static int AutomapSectorStreamValid(const uint8_t*b,unsigned p,unsigned length,unsigned sectors){
 if(!length||!sectors||sectors>205)return 0;
 unsigned at=0,records=0;
 while(at<length){unsigned count=b[p+at++];if(!count)return at==length;
  if(count<3||count>32||++records>512||1+count*4>length-at)return 0;
  if(b[p+at++]>=sectors)return 0;
  at+=count*4;
 }
 return 0;
}
static int AutomapSectorValid(const uint8_t*b){
 const uint8_t native[]={0x3d,0xa9,0x42,0x3d,0xad,0x43,0xfa,0x74,0x4d,0x3d,0xac,0x48};
 if(!memcmp(b+0x6aa3,native,sizeof(native)))return AutomapTimingNative(b);
 unsigned p=AutomapSectorPayload(b);if(!p||b[0x6aaf]!=2)return 0;
 const uint8_t reset[]={0xf0,0xe2,0x9d,0x3e,0xa0,0x78,0x60,0x3e,0xa0,0x77},range[]={0xf8,0x8c,0x9d,0xfe,0x50,0x9d,0x3d,0xaa,0x82},color[]={0xfb,0x8c,0x9d,0x3d,0xac,0x78};
 if(memcmp(b+0x4e1c,reset,sizeof(reset))||memcmp(b+0x4f86,range,sizeof(range))||memcmp(b+0x5081,color,sizeof(color)))return 0;
 const unsigned colors[]={0x6b0f,0x6b18,0x6b26,0x6b2c,0x6d19};
 for(unsigned i=0;i<5;i++)if(b[colors[i]-1]!=0xa0)return 0;
 if(b[0x6b2d]!=0x94||b[0x6b31]!=0x4e||b[0x6d1a]!=0x4e||b[0x6a60]!=0xa0||b[0x6a61]!=0x4a||b[0x6a62]!=0x3f||b[0x6a67]!=3)return 0;
 const uint8_t rotate[]={0x3d,0xa0,0x14},fixed[]={0xf0,0,0};
 if(memcmp(b+0x6a64,rotate,3)&&memcmp(b+0x6a64,fixed,3))return 0;
 if(AutomapSectorLive(b,p))return 1; /* No cached per-map geometry blocks. */
 unsigned starts[27],sizes[27],blocks=0;
 for(unsigned slot=0;slot<27;slot++){
  unsigned entry=p+256+slot*4,word=Word16(b+entry),bank=b[entry+2];
  if(!word&&!bank&&!b[entry+3])continue;
  if(bank<0x40||bank>=0x60||b[entry+3])return 0;
  unsigned far=(bank-0x40)*65536+word;if(far<16)return 0;
  unsigned header=far-16;if(header+16>0x200000)return 0;
  const uint8_t*h=b+header;unsigned length=Word16(h+10),size=length+16;
  if(!length||length>65519||header+size>0x200000||(header&65535)+size>65536)return 0;
  if(memcmp(h,"DSTENG01",8)||Word16(h+8)!=16||Word16(h+12)!=(header>>16)||Word16(h+14)!=1)return 0;
  if(!(header+size<=p-16||header>=p+2976))return 0;
  if(!AutomapSectorStreamValid(b,far,length,Word16(b+0x1f35d2+slot*2)))return 0;
  int seen=0;for(unsigned i=0;i<blocks;i++){if(starts[i]==header){if(sizes[i]!=size)return 0;seen=1;}else if(!(header+size<=starts[i]||header>=starts[i]+sizes[i]))return 0;}
  if(!seen){starts[blocks]=header;sizes[blocks++]=size;}
 }
 return 1;
}
static int AutomapSectorOwnedRange(const uint8_t*b,unsigned start,unsigned size){
 if(!size||!AutomapSectorValid(b))return 0;
 unsigned p=AutomapSectorPayload(b);if(!p)return 0;
 unsigned length=Word16(b+p-6);
 if(start>=p-16&&start<p+length&&size<=p+length-start)return 1;
 if(AutomapSectorLive(b,p))return 0;
 for(unsigned slot=0;slot<27;slot++){unsigned e=p+256+slot*4,bank=b[e+2];if(!bank)continue;unsigned far=(bank-0x40)*65536+Word16(b+e),header=far-16,end=far+Word16(b+header+10);if(start>=header&&start<end&&size<=end-start)return 1;}
 return 0;
}




