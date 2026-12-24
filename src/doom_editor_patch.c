#include "doom_editor_patch.h"
#include "sha256.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct Range { unsigned start,size; } Range;
static unsigned AssetBlobSize(const uint8_t *b,size_t size,unsigned p);
static int GraphicsBlobValid(const uint8_t *b,size_t size,unsigned p);
static unsigned EnemyBehaviorSize(const uint8_t *b);
static unsigned EnemyBehaviorPayload(const uint8_t *b);
static int EnemyBehaviorValid(const uint8_t *b);
static int EnemyBehaviorOwnedRange(const uint8_t *b,unsigned start,unsigned size);
static const Range ranges[]={
#include "doom_editor_ranges.inc"
    {0x1f3314,0x252}, /* geometry pointer/count tables, excludes BSP far pointers */
    {0x1f35d2,0x1b0}, /* sector counts and B pointers, excludes sector far pointers */
};
static uint32_t Word32(const uint8_t *p) {return p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static unsigned Word16(const uint8_t *p){return p[0]|p[1]<<8;}
static unsigned FarAddress(const uint8_t *p){return (p[0]|p[1]<<8|p[2]<<16)&0x3fffff;}
static int MapStorage(unsigned start,unsigned size){for(unsigned i=0;i+2<sizeof(ranges)/sizeof(ranges[0]);i++)if(start>=ranges[i].start&&start<ranges[i].start+ranges[i].size&&size<=ranges[i].start+ranges[i].size-start)return 1;return 0;}
static int AudioField(unsigned start,unsigned size){
    static const Range fields[]={{0xed652,0x1544},{0xeeb96,96},{0x1f3782,54},{0xefdd7,3},{0xefdec,3},{0xefe01,3},{0xefe0f,3},{0xefe14,3},{0xefe1c,3},{0xefd71,2},{0xefd74,1},{0x1fef6b,2},{0x1f5811,2},{0xeff28,2}};
    for(unsigned i=0;i<sizeof(fields)/sizeof(fields[0]);i++)if(start>=fields[i].start&&start<fields[i].start+fields[i].size&&size<=fields[i].start+fields[i].size-start)return 1;return 0;
}
static int CpuBankValid(unsigned bank,int expanded){return (bank>=0x40&&bank<=0x5f)||(expanded&&((bank>=0x60&&bank<=0x7d)||(bank>=0xe0&&bank<=0xfd)));}
static int DataStorage(unsigned start,unsigned size,int expanded){return MapStorage(start,size)||(expanded&&start>=0x200000&&start<0x3e0000&&size<=0x3e0000-start);}
int DoomEditorRomCompatible(const uint8_t *rom,size_t size){
    static const unsigned offsets[]={0xefd80,0x1fa000},lengths[]={48,64};
    static const char *hashes[]={"43a8e09cbf2726e2e3e44ff952a0cb8b61f598f6e59fa882fc8c5f0672c5dca7","8bbd982d199a09e9d405cbcb92b9c016317d483875bbd85992598166f4b06b74"};
    if(!rom||(size!=0x200000&&size!=0x400000))return 0;
    for(unsigned i=0;i<2;i++){uint8_t digest[32];char hex[65];sha256_compute(rom+offsets[i],lengths[i],digest);for(unsigned n=0;n<32;n++)snprintf(hex+n*2,3,"%02x",digest[n]);if(strcmp(hex,hashes[i]))return 0;}return 1;
}
size_t DoomEditorPatchTargetSize(const uint8_t *patch,size_t size){return patch&&size>=76&&(!memcmp(patch,"DSEMOD5\0",8)||!memcmp(patch,"DSEMOD6\0",8))?0x400000:0x200000;}
static int AudioSceneSongsValid(const uint8_t *b){
    const unsigned fields[]={0x1fef6b,0x1f5811,0xeff28};
    for(unsigned i=0;i<3;i++){unsigned p=fields[i];if(b[p-1]!=0xa9||b[p+2]!=0x22||b[p+3]!=0xb4||b[p+4]!=0xfe||b[p+5]!=0x4e||b[p]>=19||b[p+1]>=48)return 0;}
    return 1;
}
static int AudioTablesValid(const uint8_t *source,const uint8_t *candidate,int expanded){
    if(!AudioSceneSongsValid(candidate))return 0;
    if(memcmp(source+0xed652,candidate+0xed652,0x1544)){
        static const char expected[]="ba4f920586267d9e804d4355a51f9b1d5e6a25f6b1f1fbd80063ded95fb18450";
        uint8_t digest[32];char hex[65];sha256_compute(candidate+0xed652,0x1544,digest);
        for(unsigned n=0;n<32;n++)snprintf(hex+n*2,3,"%02x",digest[n]);if(strcmp(hex,expected)&&strcmp(hex,"27a27cf46e6c5d955fe18bec0651613b80352420b10bc3bdaa4b24b2a080bcdd")&&strcmp(hex,"1ebfd8d907a28879c652be0ee438d3f735141c6c34317e1ad5d26c4706c3222f"))return 0;
    }
    unsigned lists=FarAddress(candidate+0xefdd7),chunks=FarAddress(candidate+0xefe14);
    /* Reordering existing songs needs no new SPC uploads. Stock lists/chunks
     * are outside converted-map storage; accept them only when their tables,
     * loader operands and every referenced payload remain byte-identical. */
    if(lists==0xeebf6&&chunks==0xef572&&FarAddress(source+0xefdd7)==lists&&FarAddress(source+0xefe14)==chunks&&
       !memcmp(source+0xeeb96,candidate+0xeeb96,0xefd6d-0xeeb96)&&!memcmp(source+0xefd70,candidate+0xefd70,0xb0)){
        int same=1;for(unsigned id=0;id<371;id++){const uint8_t *entry=source+chunks+id*5;unsigned encoded=Word16(entry+3),n=(encoded&32768)?(encoded&32767)+2:encoded,address=FarAddress(entry);if(address>=0x200000||n>0x200000-address||memcmp(source+address,candidate+address,n)){same=0;break;}}
        if(same){for(unsigned map=0;map<27;map++)if(candidate[0x1f3783+map*2]>=48||candidate[0x1f3782+map*2]>=19)return 0;return 1;}
    }
    if(FarAddress(candidate+0xefdec)!=lists||FarAddress(candidate+0xefe01)!=lists||FarAddress(candidate+0xefe0f)!=chunks+3||FarAddress(candidate+0xefe1c)!=chunks+2||!DataStorage(lists,2428,expanded)||!DataStorage(chunks,512*5,expanded))return 0;
    unsigned original_chunks=FarAddress(source+0xefe14);
    for(unsigned id=0;id<371;id++) {
        const uint8_t *old=source+original_chunks+id*5,*now=candidate+chunks+id*5;
        if(!memcmp(old,now,5))continue;
        unsigned encoded=Word16(old+3),bytes=(encoded&0x8000)?(encoded&32767)+2:encoded;
        unsigned before=FarAddress(old),after=FarAddress(now);
        if(encoded!=Word16(now+3)||before+bytes>(expanded?0x400000u:0x200000u)||!DataStorage(after,bytes,expanded)||memcmp(source+before,candidate+after,bytes))return 0;
    }
    for(unsigned module=0;module<48;module++){
        unsigned p=lists+Word16(candidate+0xeeb96+module*2);int complete=0;
        for(unsigned group=0;group<256;group++){
            if(!DataStorage(p,2,expanded))return 0;unsigned apu=Word16(candidate+p);p+=2;if(!apu){complete=1;break;}
            if(apu<0x1ee0)return 0;int terminated=0;
            for(unsigned count=0;count<512;count++){
                if(!DataStorage(p,2,expanded))return 0;unsigned id=Word16(candidate+p);p+=2;if(id&0x8000){terminated=1;break;}if(id>=512)return 0;
                const uint8_t *entry=candidate+chunks+id*5;unsigned address=FarAddress(entry),encoded=Word16(entry+3),length=encoded;
                if(id>=371){if((encoded&0x8000)||!encoded||!DataStorage(address,encoded,expanded))return 0;}
                if(address>=(expanded?0x400000u:0x200000u)||!encoded)return 0;if(encoded&0x8000){if(address+2>(expanded?0x400000u:0x200000u))return 0;length=Word16(candidate+address);}if(length>65536-apu)return 0;apu+=length;
            }if(!terminated)return 0;
        }if(!complete)return 0;
    }
    unsigned turbo=Word16(candidate+0xefd71)|((candidate[0xefd74]&63)<<16);
    if(turbo!=0xefcb1){if(!DataStorage(turbo,6,expanded)||Word16(candidate+turbo)!=4||Word16(candidate+turbo+2)!=642||!DataStorage(turbo,Word16(candidate+turbo+4)+4,expanded))return 0;}
    for(unsigned map=0;map<27;map++)if(candidate[0x1f3783+map*2]>=48||candidate[0x1f3782+map*2]>=19)return 0;
    return 1;
}
static void GraphicDataMask(const uint8_t *source,size_t length,uint8_t *mask) {
    unsigned chunks=FarAddress(source+0xefe14);
    if(chunks+371*5<=length)for(unsigned id=0;id<371;id++) {
        const uint8_t *entry=source+chunks+id*5;unsigned address=FarAddress(entry),encoded=Word16(entry+3),size=(encoded&32767)+2;
        if((encoded&0x8000)&&address>=0x10000&&address+size<0xed652)memset(mask+address,1,size);
    }
    for(unsigned sprite=0;sprite<2;sprite++) {
        unsigned root=sprite?0x1a8000:0x1b0000,base=sprite?0x1d0:0x7e;
        for(unsigned id=sprite?0:2;id<(sprite?232:63);id++) {
            unsigned header=root+base+Word16(source+root+id*2);
            if(header+2>=length)continue;
            unsigned height=source[header]&(sprite?255:254),width=source[header+1]+(sprite?0:1);if(!height)height=256;
            if(header+2+width*3>length)continue;
            for(unsigned x=0;x<width;x++) {
                const uint8_t *ptr=source+header+2+x*3;unsigned bank=ptr[2];
                unsigned start=bank<64?(bank&63)*32768+(Word16(ptr)&32767):(bank&63)*65536+Word16(ptr),p=start,y=0;int ended=0;
                while(y<height&&p+2<length) {
                    int value=source[p++];if(sprite&&value){y++;continue;}
                    int run=(int8_t)(sprite?source[p++]:value);if(!run){ended=sprite;break;}
                    y+=(unsigned)(run<0?-run:run);p+=run<0?1:sprite?0:(unsigned)run;
                }
                if(sprite&&y>=height&&p+1<length&&source[p]==0&&source[p+1]==0)p+=2;
                if((y>=height||ended)&&start<0x200000&&p<=0x200000)memset(mask+start,1,p-start);
            }
        }
    }
}
static int GraphicDataAllowed(const uint8_t *mask,unsigned start,unsigned size) {
    if(start>=0x200000||size>0x200000-start)return 0;
    for(unsigned i=0;i<size;i++)if(!mask[start+i])return 0;return 1;
}
typedef struct PickupField {unsigned p,opcode,width,max,negative;} PickupField;
static const PickupField pickup_fields[]={
 {0x3231,0xa4,1,127,0},{0x3236,0xa4,1,127,0},{0x323f,0xf1,2,16383,0},
 {0x3257,0xa4,1,127,0},{0x325c,0xa4,1,127,0},{0x3265,0xa1,1,127,0},
 {0x327c,0xa4,1,127,0},{0x3281,0xa4,1,127,0},{0x328a,0xa1,1,127,0},
 {0x32a3,0xa4,1,127,0},{0x32a8,0xa4,1,127,0},{0x32b1,0xf1,2,16383,0},
 {0x3213,0xa4,1,127,0},{0x321a,0xa4,1,127,0},{0x3221,0xa4,1,127,0},{0x3228,0xa4,1,127,0},
 {0x32dd,0xa4,1,128,1},{0x32e5,0xa4,1,128,1},{0x32ea,0xa1,1,127,0},
 {0x32d4,0xa4,1,128,1},{0x32d6,0xf1,2,32767,0},{0x32c9,0xa4,1,128,1},{0x32cb,0xf1,2,32767,0},
 {0x3301,0xa4,1,127,0},{0x3303,0xf1,2,32767,0},{0x330a,0xa4,1,127,0},{0x3310,0xf4,2,32767,0}
};
#include "doom_automap_clear.inc"
#include "doom_inventory_code.inc"
#include "doom_jump_code.inc"
#include "doom_enemy_projectile_queue_code.inc"
#include "doom_enemy_timing_fields.inc"
#include "doom_automap_line_colors_code.inc"
#include "doom_gravity_code.inc"
#include "doom_menu_code.inc"
#include "doom_momentum_code.inc"
#include "doom_automap_enemies_code.inc"
#include "doom_automap_overlay_code.inc"
#include "doom_weapon_cycle_code.inc"
#include "doom_weapon_fire_bob_code.inc"
#include "doom_automap_sector_code.inc"
#include "doom_pause_music_code.inc"
#include "doom_crouch_code.inc"
#include "doom_pickup_rewards_code.inc"
#include "doom_pickup_magnet_code.inc"
#include "doom_player_boost_code.inc"
#include "doom_player_boost_links.inc"
#include "doom_view_bob_code.inc"
#include "doom_projectile_speed_code.inc"
#include "doom_environment_fields.inc"
int DoomEditorRomAutomapSettings(const uint8_t *rom,size_t size,int *background,int *rotates){const uint8_t native[]={0x3d,0xa0,0x14},fixed[]={0xf0,0,0};if(!DoomEditorRomCompatible(rom,size)||!AutomapClearValid(rom)||(memcmp(rom+0x6a64,native,3)&&memcmp(rom+0x6a64,fixed,3)))return 0;if(background)*background=!memcmp(rom+0x69e9,automap_clear_original,119)?129:rom[0x69e9+115];if(rotates)*rotates=rom[0x6a64]==0x3d;return 1;}
int DoomEditorRomAutomapOverlay(const uint8_t *rom,size_t size){if(!DoomEditorRomCompatible(rom,size)||!AutomapOverlayValid(rom)||rom[0x63f7]!=0xf0)return 0;return Word16(rom+AutomapOverlayPayload(rom)+94);}
static const unsigned boost_hook_ranges[][2]={{0x3fa,8},{0xa2f,8},{0xba9,8},{0xc01,8},{0x11d7,10},{0xd60,14},{0x10de,11},{0xda6,6}};
static int BoostNativeHooks(const uint8_t*b){
 const uint8_t move[]={0xf0,0x2f,0xa4,0x94,0xff,0x81,0x92,1},launch[]={0x94,0xff,0x3d,0x8d,1,0xa0,0,0x3f},random[]={0xa0,0x40,0x3f,0xdf,0xa0,2,0x1e,0x3d,0x40,0x2e},queue[]={0x37,0xd7,0xd7,0xbc,0x3e,0x58,0x40,0x37,0xd7,0xd7,0xbc},zero[14]={0};
 return !memcmp(b+0x3fa,move,8)&&!memcmp(b+0xa2f,zero,8)&&!memcmp(b+0xba9,launch,8)&&!memcmp(b+0xc01,zero,8)&&!memcmp(b+0x11d7,random,10)&&!memcmp(b+0xd60,zero,14)&&!memcmp(b+0x10de,queue,11)&&!memcmp(b+0xda6,zero,6);
}
static int GraphicsPointer(unsigned start,unsigned size,const uint8_t *source) {
    if(EnvironmentField(start,size))return 1;
    if(start>=0x554&&start<0x560&&size<=0x560-start)return 1;{unsigned p=WeaponFireBobPayload(source);if(p&&start>=p-16&&start<p+128&&size<=p+128-start)return 1;}
    if((start>=0x33c&&start<0x34a&&size<=0x34a-start)||(start>=0x1fa7e4&&start<0x1fa7f5&&size<=0x1fa7f5-start))return 1;{unsigned p=WeaponCyclePayload(source);if(p&&start>=p-16&&start<p+128&&size<=p+128-start)return 1;}
    if(EnemyBehaviorOwnedRange(source,start,size))return 1;
    {const unsigned sites[]={0x1fa44a,0x1fa65a,0x1fa755},lengths[]={4,4,13};for(unsigned i=0;i<3;i++)if(start>=sites[i]&&start<sites[i]+lengths[i]&&size<=sites[i]+lengths[i]-start)return 1;unsigned p=PauseMusicPayload(source);if(p&&start>=p-16&&start<p+96&&size<=p+96-start)return 1;}
    if(start>=0x6aa3&&start<0x6aaf&&size<=0x6aaf-start)return 1;
    /* Admitted only with canonical linked timing code/table by sector validation. */
    if(start>=0x5578&&start<0x5586&&size<=0x5586-start)return 1;
    if(AutomapSectorOwnedRange(source,start,size))return 1;
    if(JumpOwnedRange(source,start,size))return 1;
    if(EnemyTimingField(start,size))return 1;
    if((start>=0x6b01&&start<0x6b2d&&size<=0x6b2d-start)||LineColorsOwnedRange(source,start,size))return 1;
    /* Enemy projectile dispatch and pickup attraction occupy adjacent hooks.
     * SavePatch can coalesce their changed bytes into one record. Both hooks
     * remain independently checked by EnemyQueueValid / EnginePickupsValid. */
    if((start>=0x1a10&&start<0x1a41&&size<=0x1a41-start)||EnemyQueueOwnedRange(source,start,size))return 1;
    if(CrouchHookRange(start,size)||CrouchOwnedRange(source,start,size))return 1;
    for(unsigned i=0;i<sizeof(boost_hook_ranges)/sizeof(boost_hook_ranges[0]);i++){unsigned p=boost_hook_ranges[i][0],n=boost_hook_ranges[i][1];if(start>=p&&start<p+n&&size<=p+n-start)return 1;}
    {unsigned payload=PlayerBoostPayload(source);if(payload&&start>=payload-16&&start<payload+4608&&size<=payload+4608-start)return 1;}
    if(start>=0x2c5e&&start<0x2c79&&size<=0x2c79-start)return 1;
    if(EnginePickupsValid(source)&&EngineMagnetPayload(source)){unsigned p=EngineMagnetPayload(source)-16;if(start>=p&&start<p+4624&&size<=p+4624-start)return 1;}
    if(start>=0x2c02&&start<0x2c1e&&size<=0x2c1e - start)return 1;
    if(EnginePickupsValid(source)&&EngineRewardsPayload(source)){unsigned p=EngineRewardsPayload(source)-16;if(start>=p&&start<p+1552&&size<=p+1552-start)return 1;}
    {const unsigned sites[]={0x481c,0x64fe,0x2ce,0x65e,0x6b1,0x1c04f5};for(unsigned i=0;i<6;i++)if(start>=sites[i]&&start<sites[i]+3&&size<=sites[i]+3-start)return 1;}
    if(start>=0x63f7&&start<0x6400&&size<=0x6400-start)return 1;
    if(AutomapOverlayValid(source)&&source[0x63f7]==0xf0){unsigned p=AutomapOverlayPayload(source)-16;if(start>=p&&start<p+112&&size<=p+112-start)return 1;}
    if(start>=0x6d2e&&start<0x6d42&&size<=0x6d42-start)return 1;
    if(AutomapEnemiesValid(source)&&source[0x6d2e]==0xf0){unsigned p=AutomapEnemiesPayload(source)-16;if(start>=p&&start<p+176&&size<=p+176-start)return 1;}
    if((start==0x1fa269||start==0x1fa26e||start==0x1c0169)&&size==1)return 1;
    if(start==0x1ff01e&&size==1)return 1;
    if((start>=0xb43&&start<0xb51&&size<=0xb51-start)||(start>=0xc6b&&start<0xc76&&size<=0xc76-start))return 1;
    {const unsigned hooks[]={0xb6d,0x1b4e,0x1337};for(unsigned i=0;i<3;i++)if(start>=hooks[i]&&start<hooks[i]+13&&size<=hooks[i]+13-start)return 1;}
    if(source[0xb6d]==0x24&&ProjectileSpeedValid(source)){unsigned p=0x1f0000+Word16(source+0xb70)-16;if(start>=p&&start<p+528&&size<=p+528-start)return 1;}
    if(start>=0x55ef&&start<0x55fc&&size<=0x55fc-start)return 1;
    if(source[0x55ef]==0x24&&ViewBobValid(source)){unsigned p=0x1f0000+Word16(source+0x55f2)-16;if(start>=p&&start<p+272&&size<=p+272-start)return 1;}
    if(start>=0x416&&start<0x426&&size<=0x426-start)return 1;
    if(MomentumValid(source)&&CoastingPayload(source)){unsigned p=CoastingPayload(source)-16;if(start>=p&&start<p+112&&size<=p+112-start)return 1;}
    if(start>=0x416&&start<0x418&&size<=0x418-start)return 1;
    if((start==0x42b||start==0x432||start==0x43b||start==0x441||start==0x42e)&&size==1)return 1;
    if((start>=0x1fa910&&start<0x1fa944&&size<=0x1fa944-start)||(start>=0x1fa7b6&&start<0x1fa7c2&&size<=0x1fa7c2-start))return 1;
    if(MenuValid(source)&&MenuPayload(source)){unsigned p=MenuPayload(source)-16;if(start>=p&&start<p+272&&size<=p+272-start)return 1;}
    if((start==0x48b||start==0x67d||start==0x680)&&size==1)return 1;
    if(start>=0x12bd&&start<0x12c8&&size<=0x12c8-start)return 1;
    if(source[0x12bd]==0x24&&GravityValid(source)){unsigned p=0x1f0000+Word16(source+0x12c0)-16;if(start>=p&&start<p+144&&size<=p+144-start)return 1;}
    if(start==0x1ba&&size==1)return 1;
    static const unsigned powerup_timers[]={0x33bb,0x33ec,0x33f8,0x3400,0x3417};
    for(unsigned i=0;i<5;i++)if(start>=powerup_timers[i]&&start<powerup_timers[i]+2&&size<=powerup_timers[i]+2-start)return 1;
    if(source[0x1ffae3]==0x20&&InventoryValid(source)){unsigned p=0x1f0000+Word16(source+0x1ffae4)-16;if(start>=p&&start<p+144&&size<=p+144-start)return 1;}
    if(start>=0x1ffae3&&start<0x1ffae6&&size<=0x1ffae6-start)return 1;
    static const unsigned turning_fields[]={0x1c0952,0x1c0957,0x1c095d,0x1c0962,0x1c09a4,0x1c09b7};
    for(unsigned i=0;i<6;i++)if(start>=turning_fields[i]&&start<turning_fields[i]+2&&size<=turning_fields[i]+2-start)return 1;
    static const Range movement_fields[]={{0x1c092c,2},{0x1c096c,2},{0x1c0972,2},{0x3b3,1},{0x3b8,1},{0x1c097c,1},{0x3b1,1}};
    for(unsigned i=0;i<7;i++)if(start>=movement_fields[i].start&&start<movement_fields[i].start+movement_fields[i].size&&size<=movement_fields[i].start+movement_fields[i].size-start)return 1;
    static const unsigned player_sounds[]={0x544,0x3a5,0x2c58,0x356c,0x3567};
    for(unsigned i=0;i<5;i++)if(start==player_sounds[i]&&size==1)return 1;
    if(start>=0x69e9&&start<0x6a60&&size<=0x6a60-start)return 1;
    static const unsigned automap_colors[]={0x6b0f,0x6b18,0x6b26,0x6b2c,0x6d19};
    for(unsigned i=0;i<5;i++)if(start==automap_colors[i]&&size==1)return 1;
    if(start>=0x6a64&&start<0x6a67&&size<=0x6a67-start)return 1;
    for(unsigned i=0;i<sizeof(pickup_fields)/sizeof(pickup_fields[0]);i++){const PickupField *f=&pickup_fields[i];if(start>=f->p&&start<f->p+f->width&&size<=f->p+f->width-start)return 1;}
    if((start>=0xf10&&start<0xf14&&size<=0xf14-start)||(start>=0xf42&&start<0xf46&&size<=0xf46-start))return 1;
    if((start>=0x1b8f&&start<0x1c8f&&size<=0x1c8f-start)||(start>=0x27a8&&start<0x27ac&&size<=0x27ac-start))return 1;
    if(start>=0x2792&&start<0x2796&&size<=0x2796-start)return 1;
    static const Range attacks[]={{0x1fdc4d,2},{0x1fdcb1,2},{0x1fdd13,4},{0x1fdd75,2},{0x1fddc6,4},{0x1fde1d,2},{0x1fde7f,4},{0x1fdee1,4},{0x1fdeee,4},{0x1fdf4e,4},{0x1fdf59,4}};
    for(unsigned i=0;i<sizeof(attacks)/sizeof(attacks[0]);i++)if(start>=attacks[i].start&&start<attacks[i].start+attacks[i].size&&size<=attacks[i].start+attacks[i].size-start)return 1;
    if(start==0x1265&&size==1)return 1; /* _RLMoveObject2 ROMB immediate */
    for(unsigned enemy=0;enemy<9;enemy++){
        unsigned p=0x1fda45+enemy*25;
        if((start>=p&&start<p+4&&size<=p+4-start)||(start==p+8&&size==1)||(start>=p+11&&start<p+25&&size<=p+25-start))return 1;
    }
    static const unsigned weapon_sounds[]={0xbc4,0xbf9,0xc1a,0xbdc,0x659,0xbe9,0x755,0xa10,0xa24,0xa48};
    for(unsigned i=0;i<10;i++)if(start==weapon_sounds[i]&&size==1)return 1;
    static const unsigned projectile_operands[]={0xa16,0xa2a,0xa4e};
    for(unsigned i=0;i<3;i++)if(start>=projectile_operands[i]&&start<projectile_operands[i]+2&&size<=projectile_operands[i]+2-start)return 1;
    for(unsigned i=0;i<6;i++){unsigned p=0x1fdb26+i*27+13;if(start>=p&&start<p+2&&size<=p+2-start)return 1;}
    static const unsigned weapon_damage[]={0xbc1,0xbcd,0xbd9,0xbe6,0xbf6,0xc17};
    for(unsigned i=0;i<6;i++)if(start>=weapon_damage[i]&&start<weapon_damage[i]+2&&size<=weapon_damage[i]+2-start)return 1;
    static const unsigned weapon_first[]={0x7c6,0x7f6,0x81a,0x862,0x880,0x89e,0x8d4,0x8fe};
    static const unsigned weapon_count[]={5,3,8,2,2,6,4,4};
    for(unsigned w=0;w<8;w++)for(unsigned j=0;j<weapon_count[w];j++)if(start==weapon_first[w]+j*6+2&&size==1)return 1;
    static const unsigned engine_fields[]={0x1ffac0,0x1ffb08,0x1ffac9,0x1ffad8,0x1ffade};
    for(unsigned i=0;i<5;i++)if(start>=engine_fields[i]&&start<engine_fields[i]+2&&size<=engine_fields[i]+2-start)return 1;
    if(start>=0x1f37b8&&start<0x1f38dc&&size<=0x1f38dc-start)return 1;
    if(start>=0x1f150e&&start<0x1f238e&&size<=0x1f238e - start)return 1;
    static const Range weapon_tiles[]={{0x1df63f,2496},{0x1f649d,6272},{0x1ecaed,6656},{0x1f238e,3488},{0x1fb468,5056},{0x1f4b66,3232},{0x1f649d,3200},{0x1fb468,2592}};
    static const unsigned hud_pointers[]={0x1f5d84,0x1ff08f,0x1ff5f3,0x1fa3cc,0x1fa3ec,0x1fa1a0,0x1fa1c0,0x1fa1b0};
    for(unsigned i=0;i<sizeof(weapon_tiles)/sizeof(weapon_tiles[0]);i++)if(start>=weapon_tiles[i].start&&start<weapon_tiles[i].start+weapon_tiles[i].size&&size<=weapon_tiles[i].start+weapon_tiles[i].size-start)return 1;
    for(unsigned i=0;i<sizeof(hud_pointers)/sizeof(hud_pointers[0]);i++)if(start>=hud_pointers[i]&&start<hud_pointers[i]+3&&size<=hud_pointers[i]+3-start)return 1;
    if(start>=0x1f5ec6&&start<0x1f649d&&size<=0x1f649d-start)return 1;
    if(start>=0x1ff0a8&&start<0x1ff19e&&size<=0x1ff19e - start)return 1;
    if(start>=0x1ff603&&start<0x1ff66f&&size<=0x1ff66f-start)return 1;
    /* Both native 128x128 sky panoramas are raw, bottom-up columns. */
    if(start>=0x8000 && start<0x10000 && size<=0x10000-start)return 1;
    for(unsigned screen=0;screen<5;screen++) {
        const unsigned tables[]={0xeff89,0x1ff03d,0x1f5d94,0x1f5dd6,0x1f5e18};unsigned table=tables[screen],count=screen?4:3;
        for(unsigned row=0;row<count;row++) {
            unsigned entry=table+row*16;
            if(start>=entry && start<entry+6 && size<=entry+6-start)return 1;
            if(start>=entry+10 && start<entry+12 && size<=entry+12-start)return 1;
        }
    }
    for(unsigned sprite=0;sprite<2;sprite++) {
        unsigned root=sprite?0x1a8000:0x1b0000,count=sprite?232:63,base=sprite?0x1d0:0x7e;
        for(unsigned id=0;id<count;id++) {
            unsigned header=root+base+source[root+id*2]+(source[root+id*2+1]<<8);
            unsigned first=header+2,end=first+(source[header+1]+(sprite?0:1))*3;
            if(start>=first && start<end && size<=end-start)return 1;
        }
    }
    return 0;
}
static int Allowed(unsigned start,unsigned size,int campaign) {
    for(unsigned i=0;i<sizeof(ranges)/sizeof(ranges[0]);i++)
        if(start>=ranges[i].start && start<ranges[i].start+ranges[i].size && size<=ranges[i].start+ranges[i].size-start)return 1;
    /* Converter campaigns can alias E1M1 to an allocated native slot and
     * change only these verified retail routing/checksum fields. Editor
     * patches retain their original, narrower permissions. */
    static const Range campaign_ranges[]={
        {0x7fdc,4},{0x1f32a8,4},{0x1f3566,4},
        {0x1ffbc6,27},{0x1ffb4e,1},{0x1ffb55,1},
    };
    if(campaign)for(unsigned i=0;i<sizeof(campaign_ranges)/sizeof(campaign_ranges[0]);i++)
        if(start>=campaign_ranges[i].start && start<campaign_ranges[i].start+campaign_ranges[i].size && size<=campaign_ranges[i].start+campaign_ranges[i].size-start)return 1;
    return 0;
}
static int Fail(char *error,size_t cap,const char *message) {if(error && cap)snprintf(error,cap,"%s",message);return 0;}
#include "doom_enemy_movement_code.inc"
static int MovementValid(const uint8_t *source,const uint8_t *candidate){
    static const uint8_t code[]={0xa0,0,0x3f,0xdf,0x3d,0xa0,0,0x3e,0x74,0x3f,0x88,0x1e,0x52};
    int changed=source[0x1265]!=candidate[0x1265];
    for(unsigned e=0;e<9;e++)if(memcmp(source+0x1fda47+e*25,candidate+0x1fda47+e*25,2))changed=1;
    if(!changed&&candidate[0x1265]!=0x5f)return 1;
    for(unsigned i=0;i<sizeof(code);i++)if(i!=1&&(source[0x1264+i]!=code[i]||candidate[0x1264+i]!=code[i]))return 0;
    if(candidate[0x1265]==0){for(unsigned e=0;e<9;e++){unsigned p=Word16(candidate+0x1fda47+e*25);if(p!=0x9b8f&&p!=0x9bcf&&p!=0x9c0f&&p!=0x9c4f)return 0;}return 1;}
    if(candidate[0x1265]!=0x5f)return 0;
    return EnemyMovementPayload(candidate,NULL)!=0;
}
#include "doom_enemy_behavior_code.inc"
#include "doom_enemy_docile_template.inc"
static int DocileHooksValid(const uint8_t*b,unsigned mask){
    const uint8_t native[]={0xa0,34,0x5c,0x40},target[]={0xff,0xef,0x9b,1},sleep[]={0xff,0xf5,0x9b,1};
    const uint8_t targetTail[]={0x20,0xb0,9,13,0xb4,0x3e,0x73,8,8,1,0xa1,15},sleepTail[]={0xe0,10,7,0x2e,0x3e,0x54,0xa6,90,0x9b,0x60,0xa6,70};
    return !memcmp(b+0xf10,mask?target:native,4)&&!memcmp(b+0xf42,mask?sleep:native,4)&&!memcmp(b+0xf14,targetTail,sizeof(targetTail))&&!memcmp(b+0xf46,sleepTail,sizeof(sleepTail));
}
static int LedgeCode(const uint8_t *b){
    int docileFormat=!memcmp(b+0x1c7f,"DSTAI002",8);unsigned docile=docileFormat?Word16(b+0x1c89):0;
    if((!docileFormat&&memcmp(b+0x1c7f,"DSTLDG01",8))||Word16(b+0x1c87)>511||docile>511||(docileFormat&&!docile))return 0;
    unsigned mask=Word16(b+0x1c87),p=8,branches[9],count=0;uint8_t code[256];memset(code,1,sizeof(code));const uint8_t entry[]={0x3d,0xa0,0x8e,0x3e,0x55,0x1e,0x3d,0x40};memcpy(code,entry,8);
    for(unsigned e=0;e<9;e++)if(mask&(1u<<e)){uint8_t compare[]={0xa1,(uint8_t)(e+6),0xbe,0x61,0x09,0,0x01};memcpy(code+p,compare,7);branches[count++]=p+5;p+=7;}
    const uint8_t blocked[]={0xd2,0xd2,0x42,0xff,0xac,0xa7,0xb4};memcpy(code+p,blocked,7);p+=7;unsigned allowed=p;const uint8_t pass[]={0xff,0xb1,0xa7,0x01};memcpy(code+p,pass,4);for(unsigned i=0;i<count;i++)code[branches[i]]=(uint8_t)(allowed-branches[i]-1);
    memcpy(code+240,"DSTLDG01",8);code[248]=(uint8_t)mask;code[249]=(uint8_t)(mask>>8);code[250]=1;memset(code+251,0,5);
    if(docileFormat){DocileExpected(code+96,docile);memcpy(code+240,"DSTAI002",8);code[250]=(uint8_t)docile;code[251]=(uint8_t)(docile>>8);code[252]=1;memset(code+253,0,3);}
    const uint8_t hook[]={0xff,0x8f,0x9b,1};return !memcmp(b+0x1b8f,code,256)&&!memcmp(b+0x27a8,hook,4)&&DocileHooksValid(b,docile);
}
static int LedgesValid(const uint8_t *source,const uint8_t *b){
    const uint8_t nativeStep[]={0xb4,0x61,0xa6,25};
    if(EnemyBehaviorSize(source)||EnemyBehaviorSize(b)){
        const uint8_t *images[]={source,b};
        for(unsigned i=0;i<2;i++){
            const uint8_t *image=images[i];if(EnemyBehaviorSize(image)){if(!EnemyBehaviorValid(image))return 0;continue;}
            if(!EnemyBehaviorContexts(image)||memcmp(image+0x2792,nativeStep,4)||!LedgesValid(image,image))return 0;
            if(!memcmp(image+0x1c7f,"DSTLDG01",8)||!memcmp(image+0x1c7f,"DSTAI002",8)){if(image[0x1265]!=0x5f||!MovementValid(image,image))return 0;continue;}
            const uint8_t nativeCliff[]={0xd2,0xd2,0x42,0xb4};if(memcmp(image+0x27a8,nativeCliff,4))return 0;
            const int speeds[]={8,16,10,20,16,32,20,40},cosine[]={10000,9239,7071,3827,0,-3827,-7071,-9239,-10000,-9239,-7071,-3827,0,3827,7071,9239},sine[]={0,3827,7071,9239,10000,9239,7071,3827,0,-3827,-7071,-9239,-10000,-9239,-7071,-3827};
            for(unsigned table=0;table<8;table++)for(unsigned angle=0;angle<16;angle++){unsigned p=0x1b8f+table*32+angle*2;if(image[p]!=(uint8_t)(speeds[table]*cosine[angle]/10000)||image[p+1]!=(uint8_t)(speeds[table]*sine[angle]/10000))return 0;}
        }return 1;
    }
    if(memcmp(source+0x2792,nativeStep,4)||memcmp(b+0x2792,nativeStep,4))return 0;
    if(!memcmp(source+0x1b8f,b+0x1b8f,256)&&!memcmp(source+0x27a8,b+0x27a8,4)&&memcmp(b+0x1c7f,"DSTLDG01",8)&&memcmp(b+0x1c7f,"DSTAI002",8))return DocileHooksValid(source,0)&&DocileHooksValid(b,0);
    if(!LedgeCode(b)||b[0x1265]!=0x5f)return 0;
    const uint8_t tail[]={0x60,0x66,0x06,0x04,0x01,0xff,0x21,0xa7},object[]={0x3d,0xac,0x8e};if(memcmp(source+0x27ac,tail,8)||memcmp(b+0x27ac,tail,8)||memcmp(source+0x26d0,object,3)||memcmp(b+0x26d0,object,3))return 0;
    if(!memcmp(source+0x1c7f,"DSTLDG01",8)||!memcmp(source+0x1c7f,"DSTAI002",8))return LedgeCode(source);
    if(!DocileHooksValid(source,0))return 0;
    const uint8_t native[]={0xd2,0xd2,0x42,0xb4};if(memcmp(source+0x27a8,native,4))return 0;
    const int speeds[]={8,16,10,20,16,32,20,40},cosine[]={10000,9239,7071,3827,0,-3827,-7071,-9239,-10000,-9239,-7071,-3827,0,3827,7071,9239},sine[]={0,3827,7071,9239,10000,9239,7071,3827,0,-3827,-7071,-9239,-10000,-9239,-7071,-3827};
    for(unsigned table=0;table<8;table++)for(unsigned angle=0;angle<16;angle++){unsigned p=0x1b8f+table*32+angle*2;if(source[p]!=(uint8_t)(speeds[table]*cosine[angle]/10000)||source[p+1]!=(uint8_t)(speeds[table]*sine[angle]/10000))return 0;}return 1;
}
/* Compacted and ordinary exports both permit canonical helpers in bounded
 * retail map storage; asset ownership adds separately verified packed ranges. */
static int TextStorage(unsigned address,unsigned length,int expanded,const uint8_t *owned){if(!owned||MapStorage(address,length))return DataStorage(address,length,expanded);if(address>=0x200000||length>0x200000-address)return 0;for(unsigned i=0;i<length;i++)if(!owned[address+i])return 0;return 1;}
static int TextValid(const uint8_t *source,const uint8_t *candidate,int expanded,const uint8_t *owned){
    if(!EnvironmentChangesValid(source,candidate))return 0;
    if(!WeaponFireBobValid(source)||!WeaponFireBobValid(candidate))return 0;{unsigned p=WeaponFireBobPayload(candidate),old=WeaponFireBobPayload(source);if(old&&!p)return 0;if(p&&!TextStorage(p-16,144,expanded,owned)&&old!=p)return 0;}
    if(!WeaponCycleValid(source)||!WeaponCycleValid(candidate))return 0;{unsigned p=WeaponCyclePayload(candidate),old=WeaponCyclePayload(source);if(old&&!p)return 0;if(p&&!TextStorage(p-16,144,expanded,owned)&&old!=p)return 0;}
    {unsigned p=EnemyBehaviorPayload(candidate),old=EnemyBehaviorPayload(source);if(EnemyBehaviorSize(source)&&!p)return 0;if(p&&!TextStorage(p-16,EnemyBehaviorSize(candidate)+16,expanded,owned)&&!(old==p&&EnemyBehaviorSize(source)>=EnemyBehaviorSize(candidate)))return 0;}
    if(!EnemyTimingValid(source,candidate)||!LineColorsChangedValid(source,candidate))return 0;
    {unsigned p=LineColorsPayload(candidate);if(LineColorsPayload(source)&&!p)return 0;if(p&&!TextStorage(p-16,272,expanded,owned)&&LineColorsPayload(source)!=p)return 0;}
    if(!EnemyQueueValid(source)||!EnemyQueueValid(candidate))return 0;
    {unsigned p=EnemyQueuePayload(candidate);if(EnemyQueuePayload(source)&&!p)return 0;if(p&&!TextStorage(p-16,1040,expanded,owned)&&EnemyQueuePayload(source)!=p)return 0;}
    if(!JumpValid(source)||!JumpValid(candidate)||(JumpEnabled(source)&&CrouchPayload(source))||(JumpEnabled(candidate)&&CrouchPayload(candidate)))return 0;
    {unsigned p=JumpAllocation(candidate);if(JumpAllocation(source)&&!p)return 0;if(p&&!TextStorage(p-16,2064,expanded,owned)&&JumpAllocation(source)!=p)return 0;}
    if(!CrouchValid(source)||!CrouchValid(candidate))return 0;
    {unsigned p=CrouchAllocation(candidate);if(CrouchAllocation(source)&&!p)return 0;if(p&&!TextStorage(p-16,5136,expanded,owned)&&CrouchAllocation(source)!=p)return 0;}
    if(!PauseMusicValid(source)||!PauseMusicValid(candidate))return 0;
    {unsigned p=PauseMusicPayload(candidate);if(p&&!TextStorage(p-16,112,expanded,owned)&&PauseMusicPayload(source)!=p)return 0;}
    if(!AutomapSectorValid(source)||!AutomapSectorValid(candidate))return 0;
    {unsigned p=AutomapSectorPayload(candidate);if(p){
        unsigned graphSize=Word16(candidate+p-6)+16;
        if(!TextStorage(p-16,graphSize,expanded,owned)&&!AutomapSectorOwnedRange(source,p-16,graphSize))return 0;
        if(!AutomapSectorLive(candidate,p))for(unsigned slot=0;slot<27;slot++){unsigned e=p+256+slot*4,bank=candidate[e+2];if(!bank)continue;unsigned far=(bank-0x40)*65536+Word16(candidate+e),header=far-16,size=Word16(candidate+header+10)+16;if(!TextStorage(header,size,expanded,owned)&&!AutomapSectorOwnedRange(source,header,size))return 0;}
    }}
    if(source[0x1fa269]!=candidate[0x1fa269]||source[0x1fa26e]!=candidate[0x1fa26e]||source[0x1c0169]!=candidate[0x1c0169]){const unsigned fields[]={0x1fa269,0x1fa26e,0x1c0169};for(unsigned i=0;i<3;i++){unsigned p=fields[i];if(source[p-1]!=0xa9||candidate[p-1]!=0xa9||candidate[p+1]!=0x8d||Word16(candidate+p+2)!=(i?0x3037:0x3039))return 0;}if(candidate[0x1fa269]>1||(candidate[0x1fa26e]&~32)!=128||(candidate[0x1c0169]&~32)!=0||((candidate[0x1fa26e]^candidate[0x1c0169])&32))return 0;}
    if(source[0x1ff01e]!=candidate[0x1ff01e]||candidate[0x1ff01e]==0x80){const uint8_t title_loop[]={0xad,0xf4,6,0xd0,0xfb,0xa2,0x67,1,0xad,0xf4,6,0xd0,4,0xcb,0xca,0x10,0xf7};for(unsigned i=0;i<sizeof(title_loop);i++)if(i==15?((source[0x1ff00f+i]!=0x10&&source[0x1ff00f+i]!=0x80)||(candidate[0x1ff00f+i]!=0x10&&candidate[0x1ff00f+i]!=0x80)):(source[0x1ff00f+i]!=title_loop[i]||candidate[0x1ff00f+i]!=title_loop[i]))return 0;}
    if(source[0x48b]!=candidate[0x48b]||source[0x67d]!=candidate[0x67d]||source[0x680]!=candidate[0x680]){unsigned cycle=candidate[0x67d]+1;if(candidate[0x48b]>126||(candidate[0x48b]&1)||candidate[0x48a]!=0xa1||candidate[0x492]!=0x3e||candidate[0x493]!=0xa0||candidate[0x494]!=0x1a||(cycle!=16&&cycle!=32&&cycle!=64&&cycle!=128)||candidate[0x680]!=2048/cycle||candidate[0x67c]!=0xa1||candidate[0x67e]!=0x71||candidate[0x67f]!=0xa1||candidate[0x681]!=0x11||candidate[0x682]!=0x3d||candidate[0x683]!=0x81)return 0;}
    if(!ProjectileSpeedValid(source)||!ProjectileSpeedValid(candidate))return 0;
    if(candidate[0xb6d]==0x24){unsigned p=0x1f0000+Word16(candidate+0xb70)-16;int reused=source[0xb6d]==0x24&&Word16(source+0xb70)==Word16(candidate+0xb70);for(unsigned i=0;i<528;i++)if(owned?(!owned[p+i]&&!MapStorage(p+i,1)):!reused&&!DataStorage(p+i,1,expanded))return 0;}
    if(!ViewBobValid(source)||!ViewBobValid(candidate))return 0;
    if(candidate[0x55ef]==0x24){unsigned p=0x1f0000+Word16(candidate+0x55f2)-16;int reused=source[0x55ef]==0x24&&Word16(source+0x55f2)==Word16(candidate+0x55f2);for(unsigned i=0;i<272;i++)if(owned?(!owned[p+i]&&!MapStorage(p+i,1)):!reused&&!DataStorage(p+i,1,expanded))return 0;}
    unsigned sourceBoost=PlayerBoostPayload(source),candidateBoost=PlayerBoostPayload(candidate);
    if(!EnginePickupsValid(source)||!EnginePickupsValid(candidate))return 0;
    if(sourceBoost||candidateBoost){if((!sourceBoost&&!BoostNativeHooks(source))||(!candidateBoost&&!BoostNativeHooks(candidate)))return 0;}
    else for(unsigned i=0;i<sizeof(boost_hook_ranges)/sizeof(boost_hook_ranges[0]);i++)if(memcmp(source+boost_hook_ranges[i][0],candidate+boost_hook_ranges[i][0],boost_hook_ranges[i][1]))return 0;
    if(candidateBoost){unsigned p=candidateBoost-16;int reused=sourceBoost==candidateBoost;for(unsigned i=0;i<4624;i++)if(owned?(!owned[p+i]&&!MapStorage(p+i,1)):!reused&&!DataStorage(p+i,1,expanded))return 0;}
    if(EngineMagnetPayload(candidate)){unsigned p=EngineMagnetPayload(candidate)-16;int reused=EngineMagnetPayload(source)==p+16;for(unsigned i=0;i<4624;i++)if(owned?(!owned[p+i]&&!MapStorage(p+i,1)):!reused&&!DataStorage(p+i,1,expanded))return 0;}

    if(EngineRewardsPayload(candidate)){unsigned p=EngineRewardsPayload(candidate)-16;int reused=source[0x2c02]==0x24&&Word16(source+0x2c05)==Word16(candidate+0x2c05);for(unsigned i=0;i<1552;i++)if(owned?(!owned[p+i]&&!MapStorage(p+i,1)):!reused&&!DataStorage(p+i,1,expanded))return 0;}
    if(!AutomapOverlayValid(source)||!AutomapOverlayValid(candidate))return 0;
    if(candidate[0x63f7]==0xf0){unsigned p=AutomapOverlayPayload(candidate)-16;int reused=source[0x63f7]==0xf0&&Word16(source+0x63f8)==Word16(candidate+0x63f8);for(unsigned i=0;i<112;i++)if(owned?(!owned[p+i]&&!MapStorage(p+i,1)):!reused&&!DataStorage(p+i,1,expanded))return 0;}
    if(!AutomapEnemiesValid(source)||!AutomapEnemiesValid(candidate))return 0;
    if(candidate[0x6d2e]==0xf0){unsigned p=AutomapEnemiesPayload(candidate)-16;int reused=source[0x6d2e]==0xf0&&Word16(source+0x6d2f)==Word16(candidate+0x6d2f);for(unsigned i=0;i<176;i++)if(owned?(!owned[p+i]&&!MapStorage(p+i,1)):!reused&&!DataStorage(p+i,1,expanded))return 0;}
    if(!MomentumValid(source)||!MomentumValid(candidate))return 0;
    if(CoastingPayload(candidate)){unsigned p=CoastingPayload(candidate)-16;int reused=CoastingPayload(source)==CoastingPayload(candidate);for(unsigned i=0;i<112;i++)if(owned?(!owned[p+i]&&!MapStorage(p+i,1)):!reused&&!DataStorage(p+i,1,expanded))return 0;}
    if(!MenuValid(source)||!MenuValid(candidate))return 0;
    if(MenuPayload(candidate)){unsigned p=MenuPayload(candidate)-16;int reused=MenuPayload(source)==MenuPayload(candidate);for(unsigned i=0;i<272;i++)if(owned?(!owned[p+i]&&!MapStorage(p+i,1)):!reused&&!DataStorage(p+i,1,expanded))return 0;}
    if(!GravityValid(source)||!GravityValid(candidate))return 0;
    if(candidate[0x12bd]==0x24&&!JumpPayload(candidate)){unsigned p=0x1f0000+Word16(candidate+0x12c0)-16;int reused=source[0x12bd]==0x24&&Word16(source+0x12c0)==Word16(candidate+0x12c0);for(unsigned i=0;i<144;i++)if(owned?(!owned[p+i]&&!MapStorage(p+i,1)):!reused&&!DataStorage(p+i,1,expanded))return 0;}
    if(source[0x1ba]!=candidate[0x1ba]||candidate[0x1ba]==5){const uint8_t falling[]={0xa0,0x22,0x3d,0xa2,0xc6,0x52,0x11,0x40,0xa0,0x0e,0x52,0x40,0x21,0x60,6,5,1,0xff,0x96,0x82,1};for(unsigned i=0;i<sizeof(falling);i++)if(i==14?((source[0x1ac+i]!=6&&source[0x1ac+i]!=5)||(candidate[0x1ac+i]!=6&&candidate[0x1ac+i]!=5)):(source[0x1ac+i]!=falling[i]||candidate[0x1ac+i]!=falling[i]))return 0;}
    static const unsigned powerup_timers[]={0x33bb,0x33ec,0x33f8,0x3400,0x3417},powerup_counters[]={0x1f,0x1e,0xf5,0x20,0x21};
    for(unsigned i=0;i<5;i++){unsigned p=powerup_timers[i],v=Word16(candidate+p);if(Word16(source+p)==v)continue;if(!v||v>32767||source[p-1]!=0xf0||candidate[p-1]!=0xf0||candidate[p+2]!=0x3e||candidate[p+3]!=0xa0||candidate[p+4]!=powerup_counters[i])return 0;}
    if(!InventoryValid(source)||!InventoryValid(candidate))return 0;
    if(candidate[0x1ffae3]==0x20){unsigned p=0x1f0000+Word16(candidate+0x1ffae4)-16;int reused=source[0x1ffae3]==0x20&&Word16(source+0x1ffae4)==Word16(candidate+0x1ffae4);for(unsigned i=0;i<144;i++)if(owned?(!owned[p+i]&&!MapStorage(p+i,1)):!reused&&!DataStorage(p+i,1,expanded))return 0;}
    static const unsigned turning_fields[]={0x1c0952,0x1c0957,0x1c095d,0x1c0962,0x1c09a4,0x1c09b7};
    int turning_changed=0;for(unsigned i=0;i<6;i++)if(Word16(source+turning_fields[i])!=Word16(candidate+turning_fields[i]))turning_changed=1;
    if(turning_changed){for(unsigned i=0;i<6;i++)if(source[turning_fields[i]-1]!=0xa0||candidate[turning_fields[i]-1]!=0xa0)return 0;unsigned cap=Word16(candidate+0x1c095d),step=Word16(candidate+0x1c0962),run=Word16(candidate+0x1c09a4);if(!cap||cap>8192||!step||step>8192||!run||run>8192||Word16(candidate+0x1c0952)!=((65536-cap)&65535)||Word16(candidate+0x1c0957)!=((65536-step)&65535)||Word16(candidate+0x1c09b7)!=((65536-run)&65535))return 0;}
    if(memcmp(source+0x1c092c,candidate+0x1c092c,2)||memcmp(source+0x1c096c,candidate+0x1c096c,2)||memcmp(source+0x1c0972,candidate+0x1c0972,2)||source[0x3b3]!=candidate[0x3b3]||source[0x3b8]!=candidate[0x3b8]||source[0x1c097c]!=candidate[0x1c097c]||source[0x3b1]!=candidate[0x3b1]){
        unsigned forward=Word16(candidate+0x1c0972);if(!forward||forward>8192||Word16(candidate+0x1c092c)!=forward||Word16(candidate+0x1c096c)!=((65536-forward)&65535)||!candidate[0x3b3]||candidate[0x3b3]>127||!candidate[0x3b8]||candidate[0x3b8]>127)return 0;
        const unsigned inputs[]={0x1c092c,0x1c096c,0x1c0972};for(unsigned i=0;i<3;i++)if(candidate[inputs[i]-1]!=0xa0||source[inputs[i]-1]!=0xa0)return 0;
        if((candidate[0x1c097c]!=0x29&&candidate[0x1c097c]!=9)||(candidate[0x3b1]!=0x71&&candidate[0x3b1]!=0xc1)||((candidate[0x1c097c]==9)!=(candidate[0x3b1]==0xc1))||Word16(candidate+0x1c097d)!=((CrouchPayload(candidate)||JumpEnabled(candidate))&&candidate[0x1c097c]==0x29?0:0x8000)||candidate[0x3ae]!=0xf1||Word16(candidate+0x3af)!=((CrouchPayload(candidate)||JumpEnabled(candidate))&&candidate[0x1c097c]==0x29?0:0x8000)||candidate[0x3b2]!=0xa1||candidate[0x3b7]!=0xa1)return 0;
    }
    static const unsigned player_sounds[]={0x544,0x3a5,0x2c58,0x356c,0x3567};
    for(unsigned i=0;i<5;i++){unsigned p=player_sounds[i];if(source[p]==candidate[p])continue;if(source[p-1]!=0xa3||candidate[p-1]!=0xa3||candidate[p]>=107)return 0;}
    if(memcmp(source+0x69e9,candidate+0x69e9,119)&&(!AutomapClearValid(source)||!AutomapClearValid(candidate)))return 0;
    static const unsigned automap_colors[]={0x6b0f,0x6b18,0x6b26,0x6b2c,0x6d19};
    for(unsigned i=0;i<5;i++){unsigned p=automap_colors[i];if(source[p]!=candidate[p]&&(source[p-1]!=0xa0||candidate[p-1]!=0xa0))return 0;}
    if(memcmp(source+0x6a64,candidate+0x6a64,3)){const uint8_t rotate[]={0x3d,0xa0,0x14},fixed[]={0xf0,0,0};if((memcmp(source+0x6a64,rotate,3)&&memcmp(source+0x6a64,fixed,3))||(memcmp(candidate+0x6a64,rotate,3)&&memcmp(candidate+0x6a64,fixed,3)))return 0;}
    for(unsigned i=0;i<sizeof(pickup_fields)/sizeof(pickup_fields[0]);i++){const PickupField *f=&pickup_fields[i];if(!memcmp(source+f->p,candidate+f->p,f->width))continue;unsigned raw=f->width==1?candidate[f->p]:Word16(candidate+f->p),value=f->negative?256-raw:raw;if(source[f->p-1]!=f->opcode||candidate[f->p-1]!=f->opcode||value<1||value>f->max)return 0;}
    if(!MovementValid(source,candidate))return 0;
    if(!LedgesValid(source,candidate))return 0;
    static const unsigned attack_calls[]={0x1fdc4d,0x1fdcb1,0x1fdd13,0x1fdd75,0x1fddc6,0x1fde1d,0x1fde7f,0x1fdee1,0x1fdeee,0x1fdf4e,0x1fdf59};
    static const unsigned attack_enemy[]={0,1,2,3,4,5,6,7,7,8,8};
    for(unsigned i=0;i<11;i++){unsigned p=attack_calls[i],call=Word16(candidate+p-2),count=call==0x90a5?2:1;if(candidate[p-3]!=0x81||(call!=0x9092&&call!=0x90a5)||memcmp(source+p-3,candidate+p-3,3))return 0;
        for(unsigned n=0;n<count;n++)if(memcmp(source+p+n*2,candidate+p+n*2,2)){unsigned action=Word16(candidate+p+n*2);if(action!=0x99a2&&action!=0x99cd&&action!=0x99f5&&action!=0x99fe&&action!=0x9a04&&action!=0x9a0a)return 0;unsigned sound=action==0x99a2?17:action==0x99cd?19:0;if(sound){unsigned value=Word16(candidate+0x1fda45+attack_enemy[i]*25+sound);if(value<0xd78c||value>0xd82e||(value-0xd78c)%6)return 0;}}
    }
    /* DoomFX objdata2.a: nine 25-byte enemy records. Only scalar health,
     * pain probability and damage operands are editable here; state, sound
     * and movement pointers retain their separate validation requirements. */
    for(unsigned enemy=0;enemy<9;enemy++){
        unsigned p=0x1fda45+enemy*25;
        if(memcmp(source+p,candidate+p,2)&&Word16(candidate+p)>32767)return 0;
        for(unsigned field=11;field<=13;field+=2){unsigned damage=Word16(candidate+p+field),mask=damage&255;if(memcmp(source+p+field,candidate+p+field,2)&&(damage>32767||(mask&(mask+1))))return 0;}
        for(unsigned field=15;field<=23;field+=2)if(memcmp(source+p+field,candidate+p+field,2)){
            unsigned sound=Word16(candidate+p+field);if(sound<0xd78c||sound>0xd82e||(sound-0xd78c)%6)return 0;
            unsigned table=sound&32767;if(candidate[table]!=128||candidate[table+2]!=208||candidate[table+4]!=255||candidate[table+1]>=107||candidate[table+3]>=107||candidate[table+5]>=107)return 0;
        }
    }
    static const unsigned engine_fields[]={0x1ffac0,0x1ffb08,0x1ffac9,0x1ffad8,0x1ffade};
    static const unsigned engine_ram[]={0x6db,0x6db,0x6d3,0x6df,0x6e1};
    static const unsigned weapon_sounds[]={0xbc4,0xbf9,0xc1a,0xbdc,0x659,0xbe9,0x755,0xa10,0xa24,0xa48};
    for(unsigned i=0;i<10;i++){
        unsigned p=weapon_sounds[i];if(source[p]==candidate[p])continue;
        if(source[p-1]!=0xa3||candidate[p-1]!=0xa3||candidate[p]>=107)return 0;
    }
    static const unsigned projectile_operands[]={0xa16,0xa2a,0xa4e};
    for(unsigned i=0;i<3;i++){
        unsigned p=projectile_operands[i],v=Word16(candidate+p);if(Word16(source+p)==v)continue;
        if(source[p-1]!=0xf7||candidate[p-1]!=0xf7||v<0xdb26||v>0xdbad||(v-0xdb26)%27)return 0;
    }
    for(unsigned i=0;i<6;i++){
        unsigned p=0x1fdb26+i*27,v=Word16(candidate+p+13),mask=v&255;if(Word16(source+p+13)==v)continue;
        if(v>32767||(mask&(mask+1))||memcmp(source+p,candidate+p,13)||memcmp(source+p+15,candidate+p+15,12))return 0;
    }
    static const unsigned weapon_damage[]={0xbc1,0xbcd,0xbd9,0xbe6,0xbf6,0xc17};
    for(unsigned i=0;i<6;i++){
        unsigned p=weapon_damage[i],v=Word16(candidate+p),mask=v&255;
        if(Word16(source+p)==v)continue;
        if(source[p-1]!=0xf4||candidate[p-1]!=0xf4||v>32767||(mask&(mask+1)))return 0;
    }
    static const unsigned weapon_first[]={0x7c6,0x7f6,0x81a,0x862,0x880,0x89e,0x8d4,0x8fe};
    static const unsigned weapon_count[]={5,3,8,2,2,6,4,4};
    for(unsigned w=0;w<8;w++)for(unsigned j=0;j<weapon_count[w];j++){
        unsigned p=weapon_first[w]+j*6;
        if(source[p+2]==candidate[p+2])continue;
        unsigned ready=weapon_first[w]-(w==3?12:6),next=(j+1==weapon_count[w]?ready:p+6)|0x8000;
        if(Word16(candidate+0x764+w*10+6)!=(weapon_first[w]|0x8000)||!candidate[p+2]||candidate[p+2]>127||Word16(candidate+p+4)!=next||memcmp(source+p,candidate+p,2)||memcmp(source+p+3,candidate+p+3,3))return 0;
    }
    int engine_changed=0;
    for(unsigned i=0;i<5;i++)if(memcmp(source+engine_fields[i],candidate+engine_fields[i],2)){
        unsigned p=engine_fields[i],value=Word16(candidate+p);engine_changed=1;
        if(candidate[p-1]!=0xa9||candidate[p+2]!=0x8d||Word16(candidate+p+3)!=engine_ram[i])return 0;
        if(i<2&&(!value||value>999))return 0;
        if(i==2&&value>400)return 0;
        if(i==3&&((value&255)||!(value>>8)))return 0;
        if(i==4&&(value>14||(value&1)))return 0;
    }
    if(engine_changed){unsigned weapon=Word16(candidate+0x1ffade),mask=candidate[0x1ffad9];if(weapon>14||(weapon&1)||!(mask&(1u<<(weapon/2))))return 0;}
    /* DoomFX rllevels.a EMNames: 27 zero-terminated strings, 27 columns
     * in the retail useID2 display (no episode/map prefix). */
    if(memcmp(source+0x1f37b8,candidate+0x1f37b8,292)){
        unsigned p=0x1f37b8;
        for(unsigned slot=0;slot<27;slot++){
            unsigned n=0;
            while(p<0x1f38dc&&candidate[p]){if(candidate[p]<32||candidate[p]>90||++n>27)return 0;p++;}
            if(p>=0x1f38dc)return 0;p++;
        }
    }
    static const unsigned starts[]={0x1f5ec6,0x1f609b,0x1f628a,0x1f649d};
    for(unsigned e=0;e<3;e++){
        unsigned p=starts[e],end=starts[e+1];int done=0;
        while(p<end){unsigned c=candidate[p++];if(c==255){done=1;break;}if(c==0){if(end-p<2)return 0;unsigned v=Word16(candidate+p);p+=2;if(v<0x7800||v>=0x7b80)return 0;}else if(c<32||c>126)return 0;}
        if(!done)return 0;
    }
    for(unsigned i=0;i<41;i++){
        unsigned p=0x1ff0a8+i*6;if(!memcmp(source+p,candidate+p,6))continue;
        unsigned dest=Word16(candidate+p),page=Word16(source+p)>=0x7400?0x7400:0x7000;
        unsigned length=candidate[p+5],address=FarAddress(candidate+p+2);
        if(dest<page||dest>=page+28*32||!length||length>32-(dest%32)||!TextStorage(address,length,expanded,owned))return 0;
        for(unsigned n=0;n<length;n++)if(candidate[address+n]<32||candidate[address+n]>126)return 0;
    }
    for(unsigned i=0;i<18;i++){
        unsigned p=0x1ff603+i*6;if(!memcmp(source+p,candidate+p,6))continue;
        unsigned dest=Word16(candidate+p),length=candidate[p+5],address=FarAddress(candidate+p+2);
        if(dest<0x2000||dest>=0x2380||!length||length>32-(dest%32)||!CpuBankValid(candidate[p+4],expanded)||address+length>(expanded?0x400000u:0x200000u))return 0;
        unsigned before=FarAddress(source+p+2);
        if(!TextStorage(address,length,expanded,owned)&&(address!=before||length!=source[p+5]))return 0;
        for(unsigned n=0;n<length;n++)if(candidate[address+n]<32||candidate[address+n]>129)return 0;
    }return 1;
}
static int GraphicsTransfersValid(const uint8_t *source,const uint8_t *candidate,int expanded) {
    static const unsigned pointers[]={0x1f5d84,0x1ff08f,0x1ff5f3,0x1fa3cc,0x1fa3ec,0x1fa1a0,0x1fa1c0,0x1fa1b0};
    static const unsigned lengths[]={3168,3168,3168,3456,1280,12288,2048,192};
    for(unsigned i=0;i<sizeof(pointers)/sizeof(pointers[0]);i++){
        unsigned p=pointers[i];if(!memcmp(source+p,candidate+p,3))continue;
        unsigned address=FarAddress(candidate+p),length=lengths[i];
        size_t limit=expanded?0x400000u:0x200000u;
        if(!CpuBankValid(candidate[p+2],expanded)||address+6>limit||Word16(candidate+address+2)!=length)return 0;
        unsigned stored=AssetBlobSize(candidate,limit,address);
        if(!stored||!GraphicsBlobValid(candidate,limit,address)||!DataStorage(address,stored,expanded)||(address&65535)+stored>65536)return 0;
    }
    if((memcmp(source+0x1f5d84,candidate+0x1f5d84,3)||memcmp(source+0x1ff08f,candidate+0x1ff08f,3)||memcmp(source+0x1ff5f3,candidate+0x1ff5f3,3))&&(memcmp(candidate+0x1f5d84,candidate+0x1ff08f,3)||memcmp(candidate+0x1f5d84,candidate+0x1ff5f3,3)))return 0;
    for(unsigned screen=0;screen<5;screen++)for(unsigned row=0;row<(screen?4u:3u);row++) {
        const unsigned tables[]={0xeff89,0x1ff03d,0x1f5d94,0x1f5dd6,0x1f5e18};unsigned entry=tables[screen]+row*16;
        if(!memcmp(source+entry,candidate+entry,12))continue;
        unsigned flags=candidate[entry]|candidate[entry+1]<<8;
        unsigned expected=(source[entry]|source[entry+1]<<8)&~0x4000u;
        unsigned bank=candidate[entry+4],offset=candidate[entry+2]|candidate[entry+3]<<8;
        unsigned length=candidate[entry+10]|candidate[entry+11]<<8;
        if((flags&~0x4000u)!=expected || !CpuBankValid(bank,expanded) || candidate[entry+5])return 0;
        unsigned address=(bank&63)*65536+offset,allowed=0;
        if(!(flags&0x4000)){
            size_t limit=expanded?0x400000u:0x200000u;
            if(address+6>limit||!Word16(candidate+address+2)||(Word16(candidate+address+2)&1))return 0;
            length=AssetBlobSize(candidate,limit,address);
            if(!GraphicsBlobValid(candidate,limit,address))return 0;
        }
        if(!length || ((flags&0x4000)&&(length&1)) || offset+length>65536)return 0;
        for(unsigned i=0;i+2<sizeof(ranges)/sizeof(ranges[0]);i++)
            if(address>=ranges[i].start && address<ranges[i].start+ranges[i].size && length<=ranges[i].start+ranges[i].size-address)allowed=1;
        if(!allowed&&!(expanded&&address>=0x200000&&address+length<=0x3e0000))return 0;
    }
    return 1;
}
#include "doom_asset_compact.inc"
int DoomEditorPatchApply(const uint8_t *source,size_t source_size,
    const uint8_t *patch,size_t patch_size,uint8_t *target,char *error,size_t cap) {
    static const uint8_t retail[32]={0xd4,0x5e,0x26,0xeb,0x10,0xc3,0x23,0xec,0xd4,0x80,0xe5,0xf2,0x32,0x6b,0x22,0x3e,
        0x29,0x26,0x4c,0x3a,0xdd,0xe6,0x7f,0x48,0xf0,0xd2,0x79,0x11,0x28,0xe5,0x19,0xe8};
    uint8_t digest[32];
    if(!source || !target || source==target || (source_size!=0x200000&&source_size!=0x400000) || !patch || patch_size<76 || patch_size>16*1024*1024)return Fail(error,cap,"Invalid editor patch header or ROM size.");
    if(!memcmp(patch,"DSEAST7\0",8))return CompactAssetApply(source,source_size,patch,patch_size,target,error,cap);
    int rebased=!memcmp(patch,"DSEMOD6\0",8),expanded=rebased||!memcmp(patch,"DSEMOD5\0",8);size_t target_size=DoomEditorPatchTargetSize(patch,patch_size);int audio=expanded||!memcmp(patch,"DSEAUD4\0",8);
    int graphics=audio || !memcmp(patch,"DSEGFX3\0",8);
    int campaign=rebased||(!expanded && (graphics || !memcmp(patch,"DSECNV2\0",8)));
    if(!expanded && !campaign && memcmp(patch,"DSEMAP1\0",8))return Fail(error,cap,"Unknown level/campaign patch format.");
    sha256_compute(source,source_size,digest);
    if(memcmp(digest,patch+8,32)||(!rebased&&(source_size!=0x200000||memcmp(digest,retail,32)))||(rebased&&!DoomEditorRomCompatible(source,source_size)))return Fail(error,cap,"Editor patch requires its exact compatible base ROM.");
    uint32_t count=Word32(patch+72),previous_end=0;size_t pos=76;
    if(count>source_size)return Fail(error,cap,"Invalid editor record count.");
    uint8_t *graphic_mask=graphics?calloc(0x200000,1):NULL;
    if(graphics&&!graphic_mask)return Fail(error,cap,"Unable to allocate graphics validation.");
    if(graphic_mask)GraphicDataMask(source,source_size,graphic_mask);
    for(uint32_t i=0;i<count;i++) {
        if(patch_size-pos<8){free(graphic_mask);return Fail(error,cap,"Truncated editor record.");}
        uint32_t start=Word32(patch+pos),size=Word32(patch+pos+4);pos+=8;
        if(!size || start<previous_end || start>=target_size || size>target_size-start || size>patch_size-pos || (!(expanded?((start>=0x200000&&start<0x3e0000&&size<=0x3e0000-start)||(start>=0x7fdc&&start+size<=0x7fe0)||(start==0x7fd7&&size==1)||(rebased&&Allowed(start,size,1))):Allowed(start,size,campaign)) && !(graphics && (GraphicsPointer(start,size,source)||GraphicDataAllowed(graphic_mask,start,size))) && !(audio && AudioField(start,size)))){free(graphic_mask);return Fail(error,cap,"Editor patch contains an invalid or non-level range.");}
        previous_end=start+size;pos+=size;
    }
    free(graphic_mask);
    if(pos!=patch_size)return Fail(error,cap,"Editor patch contains trailing data.");
    /* Even a failed target hash must leave caller output untouched. */
    uint8_t *candidate=malloc(target_size);if(!candidate)return Fail(error,cap,"Unable to allocate editor ROM image.");
    memset(candidate,255,target_size);memcpy(candidate,source,source_size);pos=76;
    for(uint32_t i=0;i<count;i++) {uint32_t start=Word32(patch+pos),size=Word32(patch+pos+4);pos+=8;memcpy(candidate+start,patch+pos,size);pos+=size;}
    sha256_compute(candidate,target_size,digest);
    if(memcmp(digest,patch+40,32)) {free(candidate);return Fail(error,cap,"Editor patch checksum does not match.");}
    if(graphics && !GraphicsTransfersValid(source,candidate,expanded)) {free(candidate);return Fail(error,cap,"Invalid native graphics transfer.");}
    if(graphics && !TextValid(source,candidate,expanded,NULL)){free(candidate);return Fail(error,cap,"Invalid native engine properties, movement data or text.");}
    int audio_changed=memcmp(source+0xed652,candidate+0xed652,0x1544)||memcmp(source+0xeeb96,candidate+0xeeb96,96)||memcmp(source+0x1f3782,candidate+0x1f3782,54)||memcmp(source+0xefd70,candidate+0xefd70,0xb0)||memcmp(source+0x1fef6b,candidate+0x1fef6b,2)||memcmp(source+0x1f5811,candidate+0x1f5811,2)||memcmp(source+0xeff28,candidate+0xeff28,2);
    if(audio && (!expanded||audio_changed) && !AudioTablesValid(source,candidate,expanded)) {free(candidate);return Fail(error,cap,"Invalid native audio tables, SPC ranges or song assignments.");}
    if(campaign && (!graphics || memcmp(source+0x1ffbc6,candidate+0x1ffbc6,27) || source[0x1ffb4e]!=candidate[0x1ffb4e] || source[0x1ffb55]!=candidate[0x1ffb55])) {
        int alias=0;
        for(unsigned slot=0;slot<27;slot++)
            if(!memcmp(candidate+0x1f32a8,source+0x1f32a8+slot*4,4) &&
               !memcmp(candidate+0x1f3566,source+0x1f3566+slot*4,4) &&
               (source[0x1f33b6+slot*2] || source[0x1f33b7+slot*2]))alias=1;
        unsigned checksum=0;for(size_t i=0;i<target_size;i++)checksum=(checksum+candidate[i])&65535;
        unsigned expected=candidate[0x7fde]|candidate[0x7fdf]<<8;
        unsigned complement=candidate[0x7fdc]|candidate[0x7fdd]<<8;
        int route_ok=1;for(unsigned i=0;i<27;i++)if(candidate[0x1ffbc6+i]>27)route_ok=0;
        if(!alias || !route_ok || candidate[0x1ffb4e]!=255 || candidate[0x1ffb55]!=255 || checksum!=expected || (expected^complement)!=65535) {
            free(candidate);return Fail(error,cap,"Invalid campaign alias, route, difficulty gate or ROM checksum.");
        }
    }
    if(expanded){unsigned sum=0;for(size_t i=0;i<target_size;i++)sum=(sum+candidate[i])&65535;if(candidate[0x7fd7]!=12||Word16(candidate+0x7fde)!=sum||(Word16(candidate+0x7fdc)^sum)!=65535){free(candidate);return Fail(error,cap,"Invalid expanded ROM header or checksum.");}}memcpy(target,candidate,target_size);free(candidate);if(error && cap)error[0]=0;return 1;
}
