#define main patch_probe_main
#include "probe_automap_patch_load.c"
#undef main
#include "sha256.h"
static void put32(uint8_t*p,unsigned v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(i*8));}
static void checksum(uint8_t*b){b[0x7fdc]=b[0x7fdd]=255;b[0x7fde]=b[0x7fdf]=0;unsigned sum=0;for(unsigned i=0;i<0x200000;i++)sum=(sum+b[i])&65535;b[0x7fde]=(uint8_t)sum;b[0x7fdf]=(uint8_t)(sum>>8);sum^=65535;b[0x7fdc]=(uint8_t)sum;b[0x7fdd]=(uint8_t)(sum>>8);}
static uint8_t *encode(const uint8_t*source,const uint8_t*target,size_t*length){
 uint8_t *patch=malloc(0x200000*9+76);if(!patch)return NULL;memcpy(patch,"DSEAST7\0",8);sha256_compute(source,0x200000,patch+8);sha256_compute(target,0x200000,patch+40);size_t pos=76;unsigned count=0;
 for(unsigned i=0;i<0x200000;){if(source[i]==target[i]){i++;continue;}unsigned start=i;while(i<0x200000&&source[i]!=target[i])i++;put32(patch+pos,start);put32(patch+pos+4,i-start);pos+=8;memcpy(patch+pos,target+start,i-start);pos+=i-start;count++;}
 put32(patch+72,count);*length=pos;return patch;
}
int main(int argc,char **argv){
 if(argc!=3)return 2;
 size_t ns=0,nt=0;uint8_t *source=read_file(argv[1],&ns),*target=read_file(argv[2],&nt),*bad=malloc(0x200000),*out=malloc(0x200000);if(!source||!target||!bad||!out||ns!=0x200000||nt!=ns)return 2;
 unsigned p=0x1e0000+(target[0x6aa4]|target[0x6aa5]<<8);size_t np;uint8_t *patch=encode(source,target,&np);char error[256];if(!patch||!DoomEditorPatchApply(source,ns,patch,np,out,error,sizeof(error))||memcmp(out,target,nt)){fprintf(stderr,"Canonical patch failed: %s\n",error);return 1;}free(patch);
 const unsigned offsets[]={0x6aa3,p-16,p+200,p+92,0xefd80,0x5578,0x5585,0x5577,0x558e,0x55dc};
 for(unsigned t=0;t<sizeof(offsets)/sizeof(offsets[0]);t++){
  memcpy(bad,target,nt);bad[offsets[t]]^=1;checksum(bad);patch=encode(source,bad,&np);if(!patch)return 2;memset(out,0x5a,nt);
  if(DoomEditorPatchApply(source,ns,patch,np,out,error,sizeof(error))){fprintf(stderr,"Accepted semantic corruption%x\n",offsets[t]);return 1;}
  for(unsigned i=0;i<nt;i++)if(out[i]!=0x5a)return 1;
  free(patch);
 }
 puts("PASS full live automap asset patch: exact target; modified hook/owner/code/workspace/loader rejected even with recomputed source/target hashes and ROM checksum; output unchanged on every refusal. Gameplay separate.");free(out);free(bad);free(target);free(source);return 0;
}

