/* rlmenus.a main-menu records, initializer and native HDMA visibility block. */
static const uint8_t menu_canonical[52]={0xbf,0xd1,0x5f,0x2b,0xd2,0x5f,0x38,0xda,0x5f,0xb5,0xa7,0x47,0xa6,4,0xc1,0xa7,0,0,0,0,64,56,0xc9,0xa7,0,0,0,0,64,74,0x54,0xa7,0x34,7,0xb0,0,64,93,0x54,0xa7,0x32,7,0xf2,0,64,109,64,0,0xd5,0xa7,0,0};
static const uint8_t menu_init[12]={0xa0,32,0,0x20,0x62,0xa7,0xa0,40,0,0x4c,0x62,0xa7};
static unsigned MenuPayload(const uint8_t*b){unsigned q=Word16(b+0x1fa916);return b[0x1fa918]==0x5f&&q!=0xda38&&q>=84?0x1f0000+q-68:0;}
static int MenuValid(const uint8_t*b){
 if(!memcmp(b+0x1fa910,menu_canonical,52))return !memcmp(b+0x1fa7b6,menu_init,12);
 unsigned p=MenuPayload(b);if(p<0x1f0010||p+256>0x200000)return 0;
 const uint8_t*h=b+p-16;if(memcmp(h,"DSTENG01",8)||Word16(h+8)!=5||Word16(h+10)!=256||Word16(h+12)!=31||Word16(h+14)!=1)return 0;
 unsigned mask=b[p+64];if(mask>7)return 0;uint8_t data[256]={0},table[52]={0},init[12],states[168];
 memcpy(data,menu_canonical,52);memcpy(data+52,menu_init,12);data[64]=mask;data[65]=1;
 memset(states,0x13,sizeof(states));memset(states+127,0x11,40);const unsigned bands[]={55,92,108};for(unsigned bit=0;bit<3;bit++)if(mask&(1u<<bit))memset(states+bands[bit],0x11,16);
 unsigned out=68;for(unsigned y=0;y<168;){unsigned end=y+1;while(end<168&&states[end]==states[y]&&end-y<127)end++;data[out++]=end-y;data[out++]=states[y];y=end;}
 if(memcmp(b+p,data,256))return 0;
 memcpy(table,menu_canonical,14);table[6]=(uint8_t)(p+68);table[7]=(uint8_t)((p+68)>>8);table[8]=0x5f;
 unsigned retained[4],count=0;for(unsigned i=0;i<4;i++)if(i==1||!(mask&(1u<<(i?i-1:0)))){retained[count]=i;memcpy(table+14+count*8,menu_canonical+14+i*8,8);count++;}
 table[13]=count;memcpy(table+14+count*8,menu_canonical+46,6);if(memcmp(b+0x1fa910,table,52))return 0;
 memset(init,0xea,12);out=0;for(unsigned item=2;item<=3;item++)for(unsigned i=0;i<count;i++)if(retained[i]==item){const uint8_t code[]={0xa0,16+i*8,0,0x20,0x62,0xa7};memcpy(init+out,code,6);out+=6;}
 if(out==12)init[9]=0x4c;else init[out]=0x60;
 return !memcmp(b+0x1fa7b6,init,12);
}
