#include "doom_jump_template.inc"
#include "doom_jump_gravity_template.inc"
static int GravityValid(const uint8_t*b);
static void GravityExpected(uint8_t*out,int amount);
static int JumpContextValid(const uint8_t*b){
 const uint8_t prefix[]={0xef,0x3e,0x74,8,0x15},tail[]={0xb1,0x66,0x3f,0x62,6,2,0x20,0xb2,0x90,0x9b,1};
 const uint8_t count[]={0x3d,0xa0,0xb9,0xa1,0x63,0x3f,0x61,7,3,0xd0,0x9b,1,0x90};
 const uint8_t pool[]={0xf2,0x68,0x5a,0xa1,0x26,0x22,0x51,0x42,0xd0,8,0xfb,0x22,0x1c,0xf1,0xb5,0x70,0xd1,0x41,0xd0,8,0xfb,0xd1,0xec,0xe1,0xbc,0x31,0xdc,0x3d,0xa0,0xba,0xd0,0x90};
 const uint8_t end[]={0xf6,6,0x6f,0xba,0x66,0x2a,8,4,0x1d};
 return !memcmp(b+0x12b8,prefix,sizeof(prefix))&&!memcmp(b+0x12c8,tail,sizeof(tail))&&!memcmp(b+0xdc2,count,sizeof(count))&&!memcmp(b+0xdd0,pool,sizeof(pool))&&!memcmp(b+0x1de3,end,sizeof(end));
}
static int JumpBodyAt(const uint8_t*b,unsigned p){
 if(p<0x1f0010||p>0x200000-2048||!JumpContextValid(b))return 0;
 const uint8_t*h=b+p-16;if(memcmp(h,"DSTENG01",8)||Word16(h+8)!=19||Word16(h+10)!=2048||Word16(h+12)!=31||Word16(h+14)!=1)return 0;
 int metadata=!memcmp(b+p+2032,"DSTJMP02",8),gravity=metadata?(int16_t)Word16(b+p+2040):16,enabled=metadata?b[p+2043]:1;
 if(gravity< -127||gravity>127||enabled>1)return 0;
 uint8_t code[2048];if(enabled){if(!jump_gravity_expected(code,p,gravity))return 0;}
 else{memset(code,1,sizeof(code));GravityExpected(code,gravity);memcpy(code+2032,"DSTJMP02",8);code[2040]=(uint8_t)gravity;code[2041]=(uint8_t)((unsigned)gravity>>8);code[2042]=1;code[2043]=0;}
 return !memcmp(b+p,code,sizeof(code));
}
static unsigned JumpPayload(const uint8_t*b){
 if(b[0x12bd]!=0x24)return 0;
 unsigned p=0x1f0000+Word16(b+0x12c0);if(!JumpBodyAt(b,p))return 0;
 uint8_t hook[11];jump_hook_0_expected(hook,p);return memcmp(b+0x12bd,hook,sizeof(hook))?0:p;
}
static int JumpEnabled(const uint8_t*b){unsigned p=JumpPayload(b);return p&&(memcmp(b+p+2032,"DSTJMP02",8)||b[p+2043]==1);}
static unsigned JumpAllocation(const uint8_t*b){
 unsigned found=0;
 for(unsigned h=0x1f0000;h<=0x200000-2064;h++)if(b[h]=='D'&&!memcmp(b+h,"DSTENG01",8)&&Word16(b+h+8)==19){if(found||!JumpBodyAt(b,h+16))return 0;found=h+16;}
 return found;
}
static int JumpValid(const uint8_t*b){
 unsigned p=JumpAllocation(b),live=JumpPayload(b);
 if(live)return p==live;
 for(unsigned h=0x1f0000;h<=0x200000-2064;h++)if(b[h]=='D'&&!memcmp(b+h,"DSTENG01",8)&&Word16(b+h+8)==19)return p&&GravityValid(b);
 return 1;
}
static int JumpOwnedRange(const uint8_t*b,unsigned start,unsigned size){unsigned p=JumpAllocation(b);return p&&size&&start>=p-16&&start<p+2048&&size<=p+2048-start;}
