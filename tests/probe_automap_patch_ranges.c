#define main patch_load_probe_main
#include "probe_automap_patch_load.c"
#undef main
#include "../src/doom_editor_patch.c"
// Read-only diagnosis of the first loader stage that rejects a private fixture.
int main(int argc,char **argv){
 if(argc!=4)return 2;
 size_t ns=0,np=0,nt=0;uint8_t *source=read_file(argv[1],&ns),*patch=read_file(argv[2],&np),*candidate=read_file(argv[3],&nt),*mask=calloc(0x200000,1);
 if(!source||!patch||!candidate||!mask||ns!=0x200000||nt!=0x200000||np<76||memcmp(patch,"DSEAST7",7))return 2;
 int base=AssetOwnership(source,ns,mask);printf("Source asset ownership=%d; automap source=%d candidate=%d; live payload=%x\n",base,AutomapSectorValid(source),AutomapSectorValid(candidate),AutomapSectorPayload(candidate));
 size_t p=76;unsigned rejected=0,count=Word32(patch+72);
 for(unsigned i=0;i<count;i++){
  if(p+8>np)return 2;
  unsigned start=Word32(patch+p),n=Word32(patch+p+4);p+=8;if(!n||start>=0x200000||n>0x200000-start||n>np-p)return 2;
  if(!(AssetRange(mask,start,n)||Allowed(start,n,1)||GraphicsPointer(start,n,source)||AudioField(start,n)||(start>=0x7fdc&&start+n<=0x7fe0)||(start==0x7fd7&&n==1))){
   unsigned missing=0,first=start+n,oldff=0,newff=0;for(unsigned j=start;j<start+n;j++){if(!mask[j]){if(first==start+n)first=j;missing++;}if(source[j]==255)oldff++;if(candidate[j]==255)newff++;}
   if(rejected<18)printf("Unrecognized record %x + %u bytes: unowned%u first%x sourceFF%u targetFF%u firstBytes%02x->%02x\n",start,n,missing,first,oldff,newff,source[first],candidate[first]);rejected++;
  }
  p+=n;
 }
 printf("Rejected record ranges=%u; combined asset tables=%d. Diagnostic only; no range admission bypass.\n",rejected,CompactAssetTables(source,candidate,mask));free(mask);free(candidate);free(patch);free(source);return 0;
}
