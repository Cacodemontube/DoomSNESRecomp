#include "doom_crouch_template.inc"
static int CrouchBodyAt(const uint8_t*b,unsigned p){
 if(p<0x1e0010||p>0x1f0000-5120)return 0;
 const uint8_t*h=b+p-16;if(memcmp(h,"DSTENG01",8)||Word16(h+8)!=18||Word16(h+10)!=5120||Word16(h+12)!=30||Word16(h+14)!=1)return 0;
 uint8_t code[5120];crouch_code_expected(code,p);return !memcmp(b+p,code,sizeof(code));
}
static unsigned CrouchPayload(const uint8_t*b){
 if(b[0x361]!=0xf0)return 0;
 unsigned p=0x1e0000+Word16(b+0x362);if(!CrouchBodyAt(b,p))return 0;
 uint8_t hook[64];
 for(unsigned i=0;i<sizeof(crouch_hooks)/sizeof(crouch_hooks[0]);i++){crouch_hooks[i].expected(hook,p);if(memcmp(b+crouch_hooks[i].site,hook,crouch_hooks[i].length))return 0;}
 unsigned run=b[0x1c097c]==9,mask=run?32768:0;
 if(b[0x1c097c]!=(run?9:0x29)||b[0x3b1]!=(run?0xc1:0x71)||Word16(b+0x1c097d)!=mask||Word16(b+0x3af)!=mask)return 0;
 return p;
}
static unsigned CrouchAllocation(const uint8_t*b){
 unsigned live=CrouchPayload(b);if(live)return live;
 unsigned found=0;for(unsigned h=0x1e0000;h<=0x1f0000-5136;h++)if(b[h]=='D'&&!memcmp(b+h,"DSTENG01",8)&&Word16(b+h+8)==18){if(found||!CrouchBodyAt(b,h+16))return 0;found=h+16;}
 return found;
}
static int CrouchValid(const uint8_t*b){
 if(CrouchPayload(b))return 1;
 for(unsigned i=0;i<sizeof(crouch_hooks)/sizeof(crouch_hooks[0]);i++)if(memcmp(b+crouch_hooks[i].site,crouch_hooks[i].native,crouch_hooks[i].length))return 0;
 unsigned mask=JumpEnabled(b)&&b[0x1c097c]==0x29?0:32768;
 if(Word16(b+0x1c097d)!=mask||Word16(b+0x3af)!=mask)return 0;
 for(unsigned h=0x1e0000;h<=0x1f0000-5136;h++)if(b[h]=='D'&&!memcmp(b+h,"DSTENG01",8)&&Word16(b+h+8)==18)return CrouchAllocation(b)!=0;
 return 1;
}
static int CrouchOwnedRange(const uint8_t*b,unsigned start,unsigned size){
 unsigned p=CrouchAllocation(b);return p&&size&&start>=p-16&&start<p+5120&&size<=p+5120-start;
}
static int CrouchHookRange(unsigned start,unsigned size){
 if(!size)return 0;
 for(unsigned i=0;i<sizeof(crouch_hooks)/sizeof(crouch_hooks[0]);i++){unsigned p=crouch_hooks[i].site,n=crouch_hooks[i].length;if(start>=p&&start<p+n&&size<=p+n-start)return 1;}
 return (start>=0x1c097c&&start<0x1c097f&&size<=0x1c097f-start)||(start>=0x3af&&start<0x3b2&&size<=0x3b2-start);
}
