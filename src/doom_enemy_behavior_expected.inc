/* Canonical behavior code reconstruction. No patch permission is granted here.
 * Matched against the managed generators before loader integration. */
#include "doom_enemy_behavior_template.inc"
typedef struct BehaviorAssembler {uint8_t code[512];unsigned n,base,labels[32],sites[128],targets[128],fixes;int valid;} BehaviorAssembler;
static void BehaviorEmit(BehaviorAssembler*c,const uint8_t*b,unsigned n){if(c->n+n>sizeof(c->code)){c->valid=0;return;}memcpy(c->code+c->n,b,n);c->n+=n;}
#define BE(...) do{const uint8_t bytes[]={__VA_ARGS__};BehaviorEmit(&c,bytes,sizeof(bytes));}while(0)
static void BehaviorPut(uint8_t*b,unsigned p,unsigned v){b[p]=(uint8_t)v;b[p+1]=(uint8_t)(v>>8);}
static void BehaviorWord(BehaviorAssembler*c,unsigned reg,unsigned value){const uint8_t b[]={(uint8_t)(0xf0+reg),(uint8_t)value,(uint8_t)(value>>8)};BehaviorEmit(c,b,3);}
static void BehaviorAddress(BehaviorAssembler*c,unsigned reg,unsigned label){if(c->fixes>=128||label>=32){c->valid=0;return;}c->sites[c->fixes]=c->n+1;c->targets[c->fixes++]=label;BehaviorWord(c,reg,0);}
static void BehaviorJump(BehaviorAssembler*c,unsigned label){BehaviorAddress(c,15,label);const uint8_t b=1;BehaviorEmit(c,&b,1);}
static void BehaviorIf(BehaviorAssembler*c,unsigned condition,unsigned label){const uint8_t b[]={(uint8_t)(condition^1),5,1};BehaviorEmit(c,b,3);BehaviorJump(c,label);}
static int BehaviorFinish(BehaviorAssembler*c){if(!c->valid)return 0;for(unsigned i=0;i<c->fixes;i++)BehaviorPut(c->code,c->sites[i],c->base+c->labels[c->targets[i]]);return 1;}
static void BehaviorRelocate(uint8_t*out,const unsigned*sites,unsigned count,unsigned pc){for(unsigned i=0;i<count;i++)BehaviorPut(out,sites[i],Word16(out+sites[i])+pc-0x1000);}
static int BehaviorNearExpected(uint8_t*out,unsigned p,unsigned ledges,unsigned docile,unsigned friends,int compact){
 memcpy(out,compact?behavior_near_compact:behavior_near_full,256);memset(out,1,96);const uint8_t entry[]={0x3d,0xa0,0x8e,0x3e,0x55,0x11,0x3d,0x40};memcpy(out,entry,8);unsigned n=8,sites[9],count=0;
 for(unsigned i=0;i<9;i++)if(ledges&(1u<<i)){const uint8_t compare[]={0xa0,(uint8_t)(i+6),0xb1,0x3f,0x60,9,0,1};memcpy(out+n,compare,8);sites[count++]=n+6;n+=8;}
 const uint8_t blocked[]={0xd2,0xd2,0x42,0xff,0xac,0xa7,0xb4},allowed[]={0xff,0xb1,0xa7,1};memcpy(out+n,blocked,7);n+=7;memcpy(out+n,allowed,4);for(unsigned i=0;i<count;i++)out[sites[i]]=(uint8_t)(n-sites[i]-1);
 if(compact){BehaviorRelocate(out,behavior_near_compact_fixups,sizeof(behavior_near_compact_fixups)/sizeof(unsigned),p&65535);for(unsigned i=0;i<sizeof(behavior_near_bank_bytes)/sizeof(unsigned);i++)out[behavior_near_bank_bytes[i]]=(uint8_t)(0x40+(p>>16));}
 else BehaviorRelocate(out,behavior_near_full_fixups,sizeof(behavior_near_full_fixups)/sizeof(unsigned),p&65535);
 BehaviorPut(out,248,ledges|(compact&&(p>>16)==30?32768:0));BehaviorPut(out,250,docile);BehaviorPut(out,252,friends);BehaviorPut(out,254,p);return 1;
}
static void BehaviorCursorExpected(uint8_t*out,unsigned p,int compact){unsigned size=compact?256:512,settings=compact?240:496;memset(out,1,size);memcpy(out,behavior_cursor_body,BehaviorCursorBody);BehaviorRelocate(out,behavior_cursor_fixups,sizeof(behavior_cursor_fixups)/sizeof(unsigned),p&65535);memcpy(out+settings,compact?"DSTCUR02":"DSTCUR01",8);BehaviorPut(out,settings+8,1);BehaviorPut(out,settings+10,BehaviorCursorCandidate);BehaviorPut(out,settings+12,BehaviorCursorBody);}
static int BehaviorDepartureExpected(uint8_t*out,unsigned p,unsigned mask,int compact){
 enum{Native,Direction,Restore,Return};BehaviorAssembler c={0};c.base=p&65535;c.valid=1;
 BE(0xb4,0x61,0xa6,25,0x3f,0x66);BehaviorIf(&c,7,Native);BE(0x3d,0xa0,0x8e,0x3e,0x55,0x16,0x3d,0x40);
 for(unsigned i=0;i<9;i++)if(mask&(1u<<i)){BE(0xa0,(uint8_t)(6+i),0xb6,0x3f,0x60);BehaviorIf(&c,9,Direction);}BehaviorJump(&c,Native);
 c.labels[Direction]=c.n;BE(0x24,0xb1,0xba,0x11,0x68,0x26,0xb5,0x21,0x9f,0xb9,0x67,0x26,0xb3,0x9f,0x51);BehaviorIf(&c,10,Restore);BE(0x21,0xb4);BehaviorJump(&c,Return);
 c.labels[Restore]=c.n;BE(0x21,0xb4,0x14,0x42);c.labels[Native]=c.n;c.labels[Return]=c.n;BehaviorWord(&c,0,0x9c77);BE(0xab,0,0x3d,0x9b,1);
 unsigned size=compact?192:512,settings=compact?176:496;if(!BehaviorFinish(&c)||c.n>settings)return 0;memset(out,1,size);memcpy(out,c.code,c.n);memcpy(out+settings,compact?"DSTDEP02":"DSTDEP01",8);BehaviorPut(out,settings+8,mask);return 1;
}
static int BehaviorRouterExpected(uint8_t*out,unsigned p,unsigned ledges,unsigned docile,unsigned friends,int compact,const unsigned*targets){
 enum{NativeSleep,Docile,Friend,Preferred,Save,Selector,Selected,None,Wake,Return,Target0,Choose=Target0+9};BehaviorAssembler c={0};c.base=p&65535;c.valid=1;
 BE(0xa0,5,0x5c,0x3d,0x40);for(unsigned i=0;i<9;i++)if((docile|friends)&(1u<<i)){BE(0xa1,(uint8_t)(i+6),0xb0,0x3f,0x61);BehaviorIf(&c,9,(docile&(1u<<i))?Docile:Friend);}
 BE(0x23,0xb3);BehaviorIf(&c,8,NativeSleep);BE(0x23,0xb2);BehaviorWord(&c,2,0x8f14);BehaviorJump(&c,Return);
 c.labels[NativeSleep]=c.n;BE(0x23,0xb2);BehaviorWord(&c,2,0x8f46);BehaviorJump(&c,Return);
 c.labels[Docile]=c.n;BE(0x23,0xb3);BehaviorIf(&c,8,Wake);BE(0xa1,34,0x21,0x5c,0xa0,0,0x31);BehaviorWord(&c,3,32767);BehaviorWord(&c,2,0);BehaviorJump(&c,Return);
 c.labels[Friend]=c.n;BE(0x23,0xb3);BehaviorIf(&c,8,Wake);BE(0xa1,34,0x21,0x5c,0x41,0x20,0xb0);BehaviorIf(&c,8,Preferred);BE(0xa1,38,0x22,0x51);BehaviorJump(&c,Save);c.labels[Preferred]=c.n;BE(0x22,0xb0);
 c.labels[Save]=c.n;BE(0xa1,34,0x21,0x5c,0xbb,0x31);
 if(!targets)BehaviorWord(&c,3,511&~friends);
 else{
  BE(0xa0,5,0x5c,0x3d,0x40);for(unsigned i=0;i<9;i++)if(friends&(1u<<i)){BE(0xa1,(uint8_t)(i+6),0xb0,0x3f,0x61);BehaviorIf(&c,9,Target0+i);}
  BehaviorWord(&c,3,0);BehaviorJump(&c,Choose);
  for(unsigned i=0;i<9;i++)if(friends&(1u<<i)){c.labels[Target0+i]=c.n;BehaviorWord(&c,3,targets[i]);BehaviorJump(&c,Choose);}c.labels[Choose]=c.n;
 }
 BehaviorAddress(&c,11,Selected);BehaviorJump(&c,Selector);c.labels[Selected]=c.n;
 BE(0x23,0xb0,0xa1,34,0x21,0x5c,0x1b,0x41,0xb3,0x31,0x23,0xb3);BehaviorIf(&c,9,None);BehaviorWord(&c,2,0x8f14);BehaviorJump(&c,Return);c.labels[None]=c.n;BehaviorWord(&c,3,32767);BehaviorWord(&c,2,0);BehaviorJump(&c,Return);
 c.labels[Wake]=c.n;BE(0x23,0xb2);BehaviorWord(&c,2,0x8f50);c.labels[Return]=c.n;BehaviorWord(&c,0,BehaviorContinuation);BE(0xa8,0,0x3d,0x98,1);
 unsigned offset=compact?288:512,settings=compact?272:496;c.labels[Selector]=offset;if(!BehaviorFinish(&c)||c.n>(targets?464:settings))return 0;memset(out,1,offset);memcpy(out,c.code,c.n);memcpy(out+settings,targets?"DSTAIR06":compact?"DSTAIR05":"DSTAIF04",8);BehaviorPut(out,settings+8,ledges);BehaviorPut(out,settings+10,docile);BehaviorPut(out,settings+12,friends);BehaviorPut(out,settings+14,BehaviorContinuation);if(targets)for(unsigned i=0;i<9;i++)BehaviorPut(out,464+i*2,targets[i]);BehaviorCursorExpected(out+offset,p+offset,compact||targets!=NULL);return 1;
}
static int EnemyBehaviorExpected(uint8_t*near,uint8_t*far,unsigned p,unsigned ledges,unsigned docile,unsigned friends,int compact){
 unsigned size=compact?752:1536,bank=p>>16;if((bank!=31&&(!compact||bank!=30))||(p&65535)<16||(p&65535)+size>65536||ledges>511||docile>511||friends>511||(docile&friends))return 0;
 BehaviorNearExpected(near,p,ledges,docile,friends,compact);if(!BehaviorRouterExpected(far,p,ledges,docile,friends,compact,NULL)||!BehaviorDepartureExpected(far+(compact?544:1024),p+(compact?544:1024),ledges,compact))return 0;
 if(compact){memcpy(far+736,"DSTAIF05",8);BehaviorPut(far,744,ledges);BehaviorPut(far,746,docile);BehaviorPut(far,748,friends);BehaviorPut(far,750,BehaviorContinuation);}return 1;
}
static int EnemySpeciesExpected(uint8_t*near,uint8_t*far,unsigned p,unsigned ledges,unsigned docile,unsigned friends,const unsigned*targets){
 unsigned bank=p>>16;if(!targets||(bank!=30&&bank!=31)||(p&65535)<16||(p&65535)+976>65536||ledges>511||docile>511||friends>511||(docile&friends))return 0;
 for(unsigned i=0;i<9;i++)if(targets[i]>511)return 0;
 BehaviorNearExpected(near,p,ledges,docile,friends,1);BehaviorPut(near,225,p+768);memcpy(near+240,"DSTAI006",8);
 if(!BehaviorRouterExpected(far,p,ledges,docile,friends,0,targets)||!BehaviorDepartureExpected(far+768,p+768,ledges,1))return 0;
 memcpy(far+960,"DSTAIF06",8);BehaviorPut(far,968,ledges);BehaviorPut(far,970,docile);BehaviorPut(far,972,friends);BehaviorPut(far,974,BehaviorContinuation);return 1;
}
#undef BE
