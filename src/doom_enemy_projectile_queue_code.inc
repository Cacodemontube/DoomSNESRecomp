/* Exact reconstruction of the tools' own bounded per-enemy queue selector.
 * No executable bytes from the patch are trusted as a template. */
static void EnemyQueuePut(uint8_t*b,unsigned at,unsigned v){b[at]=(uint8_t)v;b[at+1]=(uint8_t)(v>>8);}
static int EnemyQueueDefinition(unsigned v){return !v||v==0xdb26||v==0xdb41||v==0xdb5c||v==0xdb77||v==0xdb92||v==0xdbad;}
static void EnemyQueueBridge(uint8_t*out,unsigned p){
 const uint8_t code[]={0x3d,0xa4,0xbe,0xb8,0x34,0xd4,0xd4,0xbe,0x34,0xd4,0xd4,0xb1,0x34,0x2e,0xb0,0xf0,0,0,0xa8,0x5f,0x3d,0x98,1,0xb4,0x3d,0xa4,0xbe,0xff,0x91,0x99,0xdb,1};
 memcpy(out,code,sizeof(code));EnemyQueuePut(out,16,p);
}
static const uint8_t enemy_queue_native[]={0x3d,0xa4,0xbe,0x34,0xd4,0xd4,0xbc,0x34,0xd4,0xd4,0xb1,0x34,0xd4,0xd4,0x3e,0xa4,0xbe,0xff,0x91,0x99,0xdb,0,0,0,0,0,0,0,0,0,0,0};
static int EnemyQueueContext(const uint8_t*b){
 const uint8_t carrier[]={0xf0,0x26,0xdb,0xf1,3,0x9b},birth[]={0xf6,0x80,0x26,0x46,0x2d,0xb0,9,0xf0,0xd6,0xd6,0x1a,0x46,0xd6,0xd6,0x1b,0x46,0xd6,0xd6},aim[]={0x2a,0x13,0xa0,0x22,0x5a,0x15,0x40,0xa0,0x14,0x5a,0x94,0xff,0xa5,0xb9,0x40,0x14,0x50};
 const uint8_t count[]={0x3d,0xa0,0xb9,0xa1,0x63,0x3f,0x61,7,3,0xd0,0x9b,1,0x90},pool[]={0xf2,0x68,0x5a,0xa1,0x26,0x22,0x51,0x42,0xd0,8,0xfb,0x22,0x1c,0xf1,0xb5,0x70,0xd1,0x41,0xd0,8,0xfb,0xd1,0xec,0xe1,0xbc,0x31,0xdc,0x3d,0xa0,0xba,0xd0,0x90},end[]={0xf6,6,0x6f,0xba,0x66,0x2a,8,4,0x1d};
 return !memcmp(b+0x1a0a,carrier,sizeof(carrier))&&!memcmp(b+0x1a41,birth,sizeof(birth))&&!memcmp(b+0x1b03,aim,sizeof(aim))&&!memcmp(b+0xdc2,count,sizeof(count))&&!memcmp(b+0xdd0,pool,sizeof(pool))&&!memcmp(b+0x1de3,end,sizeof(end));
}
/* Labels: restore0, species1..9, carrier10..45. Every jump is emitted
 * independently, then resolved against the actual validated destination. */
static int EnemyQueueExpected(uint8_t*out,unsigned p,const uint16_t*choices){
 unsigned at=0,labels[46]={0},fix_at[96],fix_label[96],fix_count=0;
 const unsigned carriers[]={0xdb26,0xdb41,0xdb5c,0xdb77};
 const uint8_t prefix[]={0xa1,5,0xbc,0x11,0x51,0x3d,0x10,0x41},restore[]={0x11,0x44,0xe4,0xe4,0x18,0x44,0xe4,0xe4,0x10,0x44,0xbe,0x34,0xd4,0xd4,0xbc,0x34,0xd4,0xd4,0xb1,0x34,0xd4,0xd4,0x3e,0xa4,0xbe,0x2e,0xb8,0x24,0xb0,0xf0,0x27,0x9a,0xa8,0,0x3d,0x98,0x28};
 memset(out,1,1024);memcpy(out,prefix,sizeof(prefix));at=sizeof(prefix);
 for(unsigned e=0;e<9;e++){
  if(!(choices[e*4]|choices[e*4+1]|choices[e*4+2]|choices[e*4+3]))continue;
  const uint8_t species[]={0xa1,(uint8_t)(e+6),0xb0,0x3f,0x61,9,5,1,0xff,0,0,1};memcpy(out+at,species,sizeof(species));fix_at[fix_count]=at+9;fix_label[fix_count++]=e+1;at+=sizeof(species);
  for(unsigned c=0;c<4;c++){
   unsigned selected=choices[e*4+c];if(!selected)continue;if(!EnemyQueueDefinition(selected))return 0;
   const uint8_t item[]={0xf1,0,0,0xbe,0x3f,0x61,9,5,1,0xff,0,0,1,0xfe,0,0,0xff,0,0,1};memcpy(out+at,item,sizeof(item));EnemyQueuePut(out,at+1,carriers[c]);EnemyQueuePut(out,at+14,selected);fix_at[fix_count]=at+10;fix_label[fix_count++]=10+e*4+c;fix_at[fix_count]=at+17;fix_label[fix_count++]=0;at+=sizeof(item);labels[10+e*4+c]=at;
  }
  out[at]=0xff;out[at+3]=1;fix_at[fix_count]=at+1;fix_label[fix_count++]=0;at+=4;labels[e+1]=at;
 }
 labels[0]=at;if(at+sizeof(restore)>928)return 0;memcpy(out+at,restore,sizeof(restore));
 for(unsigned i=0;i<fix_count;i++)EnemyQueuePut(out,fix_at[i],p+labels[fix_label[i]]);
 memcpy(out+928,"DSTEMP01",8);EnemyQueuePut(out,936,1);for(unsigned i=0;i<36;i++)EnemyQueuePut(out,944+i*2,choices[i]);return 1;
}
static unsigned EnemyQueuePayload(const uint8_t*b){
 unsigned p=0x1f0000+Word16(b+0x1a20);if(p<0x1f0010||p>0x200000-1024||!EnemyQueueContext(b))return 0;
 const uint8_t*h=b+p-16;if(memcmp(h,"DSTENG01",8)||Word16(h+8)!=20||Word16(h+10)!=1024||Word16(h+12)!=31||Word16(h+14)!=1)return 0;
 uint16_t choices[36];for(unsigned i=0;i<36;i++)choices[i]=(uint16_t)Word16(b+p+944+i*2);uint8_t code[1024],bridge[32];EnemyQueueBridge(bridge,p);
 return EnemyQueueExpected(code,p,choices)&&!memcmp(b+p,code,sizeof(code))&&!memcmp(b+0x1a10,bridge,sizeof(bridge))?p:0;
}
static int EnemyQueueValid(const uint8_t*b){
 unsigned count=0,allocation=0;for(unsigned h=0x1f0000;h<=0x200000-1040;h++)if(b[h]=='D'&&!memcmp(b+h,"DSTENG01",8)&&Word16(b+h+8)==20){count++;allocation=h+16;}
 if(!count)return !memcmp(b+0x1a10,enemy_queue_native,sizeof(enemy_queue_native));
 return count==1&&EnemyQueuePayload(b)==allocation;
}
static int EnemyQueueOwnedRange(const uint8_t*b,unsigned start,unsigned size){unsigned p=EnemyQueuePayload(b);return p&&size&&start>=p-16&&start<p+1024&&size<=p+1024-start;}
