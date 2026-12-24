#include "../src/doom_editor_patch.c"
int main(void){
 uint8_t b[]={8,0,3,0,1,1,42,0,99};
 if(AssetBlobSize(b,sizeof(b),0)!=8||!GraphicsBlobValid(b,sizeof(b),0))return 1;
 b[8]=0;if(AssetBlobSize(b,sizeof(b),0)!=8)return 1;b[8]=99;
 if(AssetBlobSize(b,7,0)!=7||AssetBlobSize(b,6,0))return 1;
 b[7]=99;if(AssetBlobSize(b,sizeof(b),0)!=7)return 1;
 b[7]=0;b[0]=12;b[4]=2;b[5]=32;if(AssetBlobSize(b,sizeof(b),0)!=8||!GraphicsBlobValid(b,sizeof(b),0))return 1;
 b[4]=3;if(AssetBlobSize(b,sizeof(b),0))return 1;
 b[4]=1;b[2]=0;if(AssetBlobSize(b,sizeof(b),0))return 1;
 b[2]=3;b[5]=0;if(AssetBlobSize(b,sizeof(b),0))return 1;
 puts("PASS actual Eclipse asset extent: exactly one optional zero terminator, older unterminated stream, no following nonzero ownership, kinds8/12, both stagger modes, truncation/invalid/incomplete guards.");return 0;
}
