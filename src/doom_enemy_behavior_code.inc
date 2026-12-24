/* Exact owned enemy programs used by native saved-patch validation. */
#include "doom_enemy_movement_code.inc"
#include "doom_enemy_behavior_expected.inc"
static unsigned EnemyBehaviorSize(const uint8_t*b){return !memcmp(b+0x1c7f,"DSTAI006",8)?976:!memcmp(b+0x1c7f,"DSTAI005",8)?752:!memcmp(b+0x1c7f,"DSTAI004",8)?1536:0;}
static int EnemyBehaviorContexts(const uint8_t*b){
 const uint8_t target[]={0x20,0xb0,9,13,0xb4,0x3e,0x73,8,8,1,0xa1,15},sleep[]={0xe0,10,7,0x2e,0x3e,0x54,0xa6,90,0x9b,0x60,0xa6,70},object[]={0x3d,0xac,0x8e};
 const uint8_t stepBefore[]={0x3e,0x56,0x3d,0xa1,0xa2,0x14,0x42},stepAfter[]={0x66,6,0x1b,0xd2,0xd2,0x42,0xab,0x38,0x21,0x5b,0x3f,0x61},cliffAfter[]={0x60,0x66,6,4,1,0xff,0x21,0xa7};
 const uint8_t poolCount[]={0x3d,0xa0,0xb9,0xa1,0x63,0x3f,0x61,7,3,0xd0,0x9b,1,0x90},pool[]={0xf2,0x68,0x5a,0xa1,0x26,0x22,0x51,0x42,0xd0,8,0xfb,0x22,0x1c,0xf1,0xb5,0x70,0xd1,0x41,0xd0,8,0xfb,0xd1,0xec,0xe1,0xbc,0x31,0xdc,0x3d,0xa0,0xba,0xd0,0x90},poolEnd[]={0xf6,6,0x6f,0xba,0x66,0x2a,8,4,0x1d};
 const uint8_t movement[]={0xa0,0,0x3f,0xdf,0x3d,0xa0,0,0x3e,0x74,0x3f,0x88,0x1e,0x52},frames[]={26,39,51,65,77,87,95,108,120};
 if(memcmp(b+0xf14,target,sizeof(target))||memcmp(b+0xf46,sleep,sizeof(sleep))||memcmp(b+0x26d0,object,sizeof(object))||memcmp(b+0x278b,stepBefore,sizeof(stepBefore))||memcmp(b+0x2796,stepAfter,sizeof(stepAfter))||memcmp(b+0x27ac,cliffAfter,sizeof(cliffAfter))||memcmp(b+0xdc2,poolCount,sizeof(poolCount))||memcmp(b+0xdd0,pool,sizeof(pool))||memcmp(b+0x1de3,poolEnd,sizeof(poolEnd)))return 0;
 if(b[0x1265]!=0&&b[0x1265]!=0x5f)return 0;for(unsigned i=0;i<sizeof(movement);i++)if(i!=1&&b[0x1264+i]!=movement[i])return 0;
 for(unsigned i=0;i<9;i++){unsigned p=0x1f0000+Word16(b+0x1fda45+i*25+6);if(p<0x1fd000||p+2>=0x1ff000||!b[p]||b[p]>=128||b[p+1]!=frames[i])return 0;}return 1;
}
static int EnemyBehaviorMovement(const uint8_t*b,unsigned behavior,unsigned size){unsigned n=0,p=EnemyMovementPayload(b,&n);return p&&(p+n<=behavior-16||behavior+size<=p-16);}
static unsigned EnemyBehaviorPayload(const uint8_t*b){
 unsigned size=EnemyBehaviorSize(b);if(!size||!EnemyBehaviorContexts(b))return 0;int compact=size!=1536;unsigned raw=Word16(b+0x1c87),ledges=compact?raw&511:raw,docile=Word16(b+0x1c89),friends=Word16(b+0x1c8b),bank=compact&&(raw&32768)?30:31,p=bank*65536+Word16(b+0x1c8d);
 if((p&65535)<16||(p&65535)+size>65536)return 0;const uint8_t*h=b+p-16;if(memcmp(h,"DSTENG01",8)||Word16(h+8)!=22||Word16(h+10)!=size||Word16(h+12)!=bank||Word16(h+14)!=1)return 0;
 const uint8_t target[]={0xff,0xef,0x9b,1},sleep[]={0xff,0xf5,0x9b,1},cliff[]={0xff,0x8f,0x9b,1},step[]={0xff,0x6f,0x9c,1};
 if(memcmp(b+0xf10,target,4)||memcmp(b+0xf42,sleep,4)||memcmp(b+0x27a8,cliff,4)||memcmp(b+0x2792,step,4)||!EnemyBehaviorMovement(b,p,size))return 0;
 uint8_t near[256],far[1536];unsigned targets[9];for(unsigned i=0;i<9;i++)targets[i]=Word16(b+p+464+i*2);int expected=size==976?EnemySpeciesExpected(near,far,p,ledges,docile,friends,targets):EnemyBehaviorExpected(near,far,p,ledges,docile,friends,compact);if(!expected||memcmp(b+0x1b8f,near,256)||memcmp(b+p,far,size))return 0;return p;
}
static int EnemyBehaviorValid(const uint8_t*b){
 unsigned p=EnemyBehaviorPayload(b);if(!p)return 0;unsigned count=0,found=0;for(unsigned h=0x1e0000;h<=0x200000-16;h++)if(b[h]=='D'&&!memcmp(b+h,"DSTENG01",8)&&Word16(b+h+8)==22){count++;found=h+16;}return count==1&&found==p;
}
static int EnemyBehaviorOwnedRange(const uint8_t*b,unsigned start,unsigned size){unsigned p=EnemyBehaviorPayload(b),n=EnemyBehaviorSize(b);return p&&size&&start>=p-16&&start<p+n&&size<=p+n-start;}
