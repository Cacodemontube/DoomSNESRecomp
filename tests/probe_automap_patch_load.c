#include "doom_editor_patch.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned char *read_file(const char *path,size_t *size){
 FILE *f=fopen(path,"rb");if(!f)return NULL;if(fseek(f,0,SEEK_END)){fclose(f);return NULL;}long length=ftell(f);if(length<=0){fclose(f);return NULL;}rewind(f);*size=(size_t)length;unsigned char *b=malloc(*size);if(!b||fread(b,1,*size,f)!=*size){free(b);fclose(f);return NULL;}fclose(f);return b;
}
int main(int argc,char **argv){
 if(argc!=4)return 2;
 size_t ns=0,np=0,nt=0;unsigned char *s=read_file(argv[1],&ns),*p=read_file(argv[2],&np),*expected=read_file(argv[3],&nt);if(!s||!p||!expected)return 2;
 size_t n=DoomEditorPatchTargetSize(p,np);unsigned char *out=malloc(n);if(!out)return 2;memset(out,0x5a,n);char error[256];int ok=DoomEditorPatchApply(s,ns,p,np,out,error,sizeof(error));
 if(!ok){for(size_t i=0;i<n;i++)if(out[i]!=0x5a){fprintf(stderr,"FAIL nontransactional patch refusal\n");return 1;}fprintf(stderr,"Patch refused transactionally: %s\n",error);return 1;}
 if(n!=nt||memcmp(out,expected,n)){fprintf(stderr,"FAIL reconstructed target differs\n");return 1;}
 puts("PASS actual patch loader, exact target reconstruction. Gameplay separate.");free(out);free(expected);free(p);free(s);return 0;
}
