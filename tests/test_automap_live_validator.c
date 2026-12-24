#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned Word16(const uint8_t*p){return p[0]|p[1]<<8;}
#include "../src/doom_automap_sector_code.inc"
static unsigned Word32(const uint8_t*p){return Word16(p)|(Word16(p+2)<<16);}
int main(int argc,char **argv){
 if(argc!=4)return 2;
 FILE *f=fopen(argv[1],"rb");uint8_t *rom=malloc(0x200000);if(!f||!rom||fread(rom,1,0x200000,f)!=0x200000)return 2;fclose(f);
 unsigned p=AutomapSectorPayload(rom);if(!p||!AutomapSectorLive(rom,p)||!AutomapSectorValid(rom)){fprintf(stderr,"Canonical ROM rejected\n");return 1;}
 unsigned length=Word16(rom+p-6),checks=0;
 if(!AutomapSectorOwnedRange(rom,p-16,length+16)||AutomapSectorOwnedRange(rom,p-17,1)||AutomapSectorOwnedRange(rom,p+length,1)||AutomapSectorOwnedRange(rom,p,length+1))return 1;
 for(unsigned i=p-16;i<p+length;i++){
  rom[i]^=1;if(AutomapSectorPayload(rom)||AutomapSectorOwnedRange(rom,p,1)){fprintf(stderr,"Accepted mutation at%x\n",i);return 1;}rom[i]^=1;checks++;
 }
 for(unsigned i=0x6aa3;i<0x6aaf;i++){rom[i]^=1;if(AutomapSectorValid(rom)){fprintf(stderr,"Accepted bridge mutation%x\n",i);return 1;}rom[i]^=1;checks++;}
 for(unsigned i=0x5578;i<0x5586;i++){rom[i]^=1;if(AutomapSectorValid(rom)){fprintf(stderr,"Accepted timing bridge mutation%x\n",i);return 1;}rom[i]^=1;checks++;}
 for(unsigned n=0;n<40;n++){unsigned i=0x558e + n*2;rom[i]^=1;if(AutomapSectorValid(rom)){fprintf(stderr,"Accepted timing table mutation%x\n",i);return 1;}rom[i]^=1;checks++;}
 f=fopen(argv[2],"rb");if(!f)return 2;unsigned samples=0;uint8_t header[12],actual[AUTOMAP_LIVE_CODE_SIZE],expected[AUTOMAP_LIVE_CODE_SIZE];
 while(fread(header,1,12,f)==12){
  unsigned address=Word32(header),enabled=Word32(header+4),workspace=Word32(header+8);if(fread(actual,1,sizeof(actual),f)!=sizeof(actual))return 2;
  if(workspace==0x9de2)AutomapLiveExpected_9de2(expected,address,enabled);else if(workspace==0xa22a)AutomapLiveExpected_a22a(expected,address,enabled);else return 1;
  if(memcmp(actual,expected,sizeof(actual))){fprintf(stderr,"Native reconstruction mismatch%x\n",address);return 1;}samples++;
 }
 fclose(f);if(samples!=24)return 1;
 f=fopen(argv[3],"rb");if(!f||fread(rom,1,0x200000,f)!=0x200000)return 2;fclose(f);
 if(!AutomapSectorValid(rom)||AutomapSectorPayload(rom)||AutomapSectorOwnedRange(rom,p,1))return 1;
 printf("PASS live runtime validator: canonical ROM, %u code/header/bridge byte corruptions rejected, exact ownership bounds, %u independent generated relocation/workspace/mode reconstructions, retail unchanged. Not full patch-loader/gameplay proof.\n",checks,samples);
 free(rom);return 0;
}


