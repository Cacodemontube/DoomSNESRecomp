#include "../src/doom_single_view.inc"
typedef struct SingleViewLightTrace {
    unsigned valid,bright,dark,range,scale_integer,scale_fraction,sector,sector_light;
} SingleViewLightTrace;
static SingleViewLightTrace single_view_lights[3][280];
static void SingleViewObserveNativeLight(SuperFx *fx,int yaw) {
    unsigned node=(uint16_t)(superfx_reg(fx,11)-1);
    if(node+18>fx->ram_size)return;
    unsigned identity=ReadWord(fx->ram,node+4);
    if(!SingleViewSpritePointer(identity))return;
    unsigned index=identity<0x6966?(identity-0x5a8e)/38:100+(identity-0x6966)/8;
    if(index>=280)return;
    unsigned sector=ReadWord(fx->ram,node+16);
    single_view_lights[yaw<0?1:yaw>0?2:0][index]=(SingleViewLightTrace){1,
        superfx_reg(fx,7),superfx_reg(fx,5),superfx_reg(fx,6),superfx_reg(fx,3),superfx_reg(fx,2),sector,
        sector+1<fx->ram_size?fx->ram[sector+1]:999};
}
