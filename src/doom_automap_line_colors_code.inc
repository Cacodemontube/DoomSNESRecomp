#include "doom_automap_line_colors_template.inc"
static int LineColorsLooksInstalled(const uint8_t*b){const uint8_t prefix[]={0x21,0xbb,0xf0},tail[]={0xab,0x5f,0x3d,0x9b,1,1};return !memcmp(b+0x6b01,prefix,3)&&!memcmp(b+0x6b06,tail,6);}
static unsigned LineColorsPayload(const uint8_t*b){
 if(!LineColorsLooksInstalled(b))return 0;
 unsigned p=0x1f0000+Word16(b+0x6b04);if(p<0x1f0010||p>0x200000-256)return 0;
 const uint8_t*h=b+p-16;if(memcmp(h,"DSTENG01",8)||Word16(h+8)!=21||Word16(h+10)!=256||Word16(h+12)!=31||Word16(h+14)!=1)return 0;
 const uint8_t context[]={0x94,0xff,0x41,0xeb,0x4e,0x2d,0x3e,0x5c,0xec,9,5,0xda,0xff,0xb0,0xea,1};if(memcmp(b+0x6b2d,context,sizeof(context)))return 0;
 unsigned colors[5];for(unsigned i=0;i<5;i++)colors[i]=b[p+248+i];uint8_t code[256],bridge[44];line_colors_code_expected(code,p,colors);line_colors_bridge_expected(bridge,p,colors);return !memcmp(b+p,code,sizeof(code))&&!memcmp(b+0x6b01,bridge,sizeof(bridge))?p:0;
}
static int LineColorsValid(const uint8_t*b){
 if(!LineColorsLooksInstalled(b)){uint8_t original[44];memcpy(original,line_colors_native,44);const unsigned fields[]={0x6b08,0x6b0f,0x6b18,0x6b26,0x6b2c};for(unsigned i=0;i<5;i++)original[fields[i]-0x6b01]=b[fields[i]];return !memcmp(b+0x6b01,original,44);}
 unsigned count=0,allocation=0;for(unsigned h=0x1f0000;h<=0x200000-272;h++)if(b[h]=='D'&&!memcmp(b+h,"DSTENG01",8)&&Word16(b+h+8)==21){count++;allocation=h+16;}
 return count==1&&LineColorsPayload(b)==allocation;
}
static int LineColorsChangedValid(const uint8_t*s,const uint8_t*t){if(!memcmp(s+0x6b01,t+0x6b01,44)&&!LineColorsLooksInstalled(s)&&!LineColorsLooksInstalled(t))return 1;return LineColorsValid(s)&&LineColorsValid(t);}
static int LineColorsOwnedRange(const uint8_t*b,unsigned start,unsigned size){unsigned p=LineColorsPayload(b);return p&&size&&start>=p-16&&start<p+256&&size<=p+256-start;}
