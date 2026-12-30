/* Standalone host-state regressions; supply a user-owned Doom (USA) ROM.
 * The replay and overlay boundaries are stubbed, so this verifies lifecycle,
 * timing and raster policy without advancing any native game execution. */
#define DOOM_RENDERER_SYNCHRONOUS 1
#include "../src/doom_renderer.c"
#include "fixtures/doom_resolution_draw_reference.inc"
static bool music_busy;
int DoomMusicBusy(void) { return music_busy; }
int DoomNativeMenuActive(void) { return 0; }
static bool test_pointer;
int DoomInputMenuPointer(double *x,double *y) { if(x)*x=100;if(y)*y=70;return test_pointer; }

#include <stdio.h>
#include <time.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "Check failed: %s, line %u\n", #condition, __LINE__); \
        abort(); \
    } \
} while (0)

Snes *g_snes;
static void CheckSkySpriteOcclusion(void) {
    DoomResolutionScene *scene=calloc(1,sizeof(*scene));
    uint8_t *rom=calloc(1,0x200000);CHECK(scene && rom);
    scene->view_z=0;scene->sectors[0]=0x80;
    WriteWord(scene->sectors,4,32);
    scene->sectors[14]=0x80;WriteWord(scene->sectors,18,128);
    uint32_t palettes[144][256];bool visible[144];
    for(unsigned y=0;y<144;y++) { visible[y]=true;
        for(unsigned c=0;c<256;c++)palettes[y][c]=0xff000000u|c;
    }
    /* A one-column opaque native sprite, colored independently of sky. */
    WriteWord(rom,0x1a1002,0);rom[0x1a1004]=0x41;
    memset(rom+0x10000,7,128);rom[0x1cde07]=99;
    uint32_t pictures[2][448]={0};double depths[288];
    for(unsigned scale=1;scale<=2;scale++)for(unsigned cached=0;cached<2;cached++)for(int look=-12;look<=12;look+=12) {
        scene->plane_scale=0;scene->horizon_offset=look;
        if(cached) { scene->count=2;scene->segments[0].near_sector=0;scene->segments[1].near_sector=1;DoomResolutionPreparePlanes(scene,scale); }
        for(unsigned i=0;i<288;i++)depths[i]=INFINITY;
        DoomResolutionPlane(scene,rom,0,true,0,0,0,0,0,60*scale,scale,
            (uint8_t*)pictures[0],4,palettes,visible,depths);
        unsigned y=(40+look)*scale;
        CHECK(isfinite(depths[y]) && depths[y]>32 && depths[y]<256);
        uint32_t sky=pictures[0][y+23*scale];
        double near_sky_depth=depths[y];
        DoomResolutionPlane(scene,rom,1,true,0,0,0,0,0,60*scale,scale,
            (uint8_t*)pictures[0],4,palettes,visible,depths);
        CHECK(depths[y]==near_sky_depth); /* farther sky cannot erase the nearer ceiling clip */
        scene->sprite_count=1;scene->sprites[0]=(DoomResolutionSprite){
            .identity=1,.width=1,.height=128,.image=0x1000,.map=0xde,
            .screen_left=108,.depth=256,.bottom=0};
        DoomResolutionSprites(scene,rom,0x200000,0,1,0,scale,(uint8_t*)pictures[0],4,palettes,visible,depths);
        CHECK(pictures[0][y+23*scale]==sky); /* far enemy stays hidden */
        scene->sprites[0].depth=32;
        DoomResolutionSprites(scene,rom,0x200000,0,1,0,scale,(uint8_t*)pictures[0],4,palettes,visible,depths);
        CHECK(pictures[0][y+23*scale]==palettes[40][99]); /* near enemy stays visible */
        DoomResolutionPlane(scene,rom,0,true,0,0,0,0,0,60*scale,scale,
            (uint8_t*)pictures[1],4,palettes,visible,NULL);
        CHECK(pictures[1][y+23*scale]==sky); /* depth never changes sky color */
    }
    /* Looking up can expose rows above the first native sky scanline.
     * The address right before it would wrap into the opposite edge. */
    for (unsigned scale=1;scale<=4;scale++) {
        uint32_t column[224*4]={0};
        scene->horizon_offset=42;scene->plane_scale=0;
        rom[DoomSkyRomOffset(0,108,0,0)]=3;
        rom[DoomSkyRomOffset(0,108,(unsigned)-1,0)]=77;
        DoomResolutionPlane(scene,rom,0,true,0,0,0,0,0,43*scale,scale,
            (uint8_t*)column,4,palettes,visible,NULL);
        for(unsigned y=0;y<43*scale;y++)CHECK(column[23*scale+y]==palettes[y/scale][3]);
    }
    /* E1M1: a low outdoor ceiling seen through the room beyond the stairs.
     * Its height extrapolates to a distance of ~130 on row 40, but this
     * ray only enters that sector at 320. A marine at 192 is in front. */
    for (unsigned u=0;u<8;u++) {
        WriteWord(rom,0x1a1002+u*3,0);
        rom[0x1a1004+u*3]=0x41;
    }
    scene->count=2;
    scene->segments[0]=(DoomResolutionSegment){.x1=-256,.x2=256,.z1=640,.z2=640,
        .flags=0x20,.near_sector=0,.ceiling_height=32,.floor_height=-32};
    scene->segments[1]=(DoomResolutionSegment){.x1=-256,.x2=256,.z1=320,.z2=320,
        .near_sector=1,.far_sector=0,.ceiling_height=128,.floor_height=-32};
    for(unsigned cached=0;cached<2;cached++)for(unsigned scale=1;scale<=4;scale++)
    for(int look=-24;look<=24;look+=12) {
        uint32_t column[224*4]={0};double z[144*4];
        scene->horizon_offset=look;scene->plane_scale=0;scene->rays_ready=false;
        if(cached){DoomResolutionPrepareRays(scene);DoomResolutionPreparePlanes(scene,scale);}
        DoomResolutionRasterColumn(scene,rom,0x200000,0,0,0,1,0,scale,
            (uint8_t*)column,4,palettes,visible,z);
        unsigned y=(40+look)*scale, at=y+23*scale;
        CHECK(z[y]==320);
        uint32_t sky=column[at];
        scene->sprites[0]=(DoomResolutionSprite){.width=8,.height=128,.image=0x1000,
            .map=0xde,.screen_left=107,.depth=384,.bottom=0};
        DoomResolutionSprites(scene,rom,0x200000,0,1,0,scale,(uint8_t*)column,4,palettes,visible,z);
        CHECK(column[at]==sky && z[y]==320);
        scene->sprites[0].depth=192;
        DoomResolutionSprites(scene,rom,0x200000,0,1,0,scale,(uint8_t*)column,4,palettes,visible,z);
        CHECK(column[at]==palettes[40][99] && z[y]==192);
    }
    free(scene);free(rom);puts("Sky ceiling: distant sprites occluded, near sprites and sky colors preserved");
}
static unsigned registrations, replay_attempts, overlay_bindings;
typedef struct PauseStream {
    SaveLoadInfo sli;
    uint8_t bytes[65536];
    size_t position;
    bool load;
} PauseStream;
static void PauseTransfer(SaveLoadInfo *sli,void *data,size_t size) {
    PauseStream *stream=(PauseStream *)sli;
    CHECK(size<=sizeof(stream->bytes)-stream->position);
    if(stream->load)memcpy(data,stream->bytes+stream->position,size);
    else memcpy(stream->bytes+stream->position,data,size);
    stream->position+=size;
}

bool superfx_set_pc_hook(SuperFx *fx, uint32_t pc, SuperFxPcHook *hook,
                        void *context)
{
    (void)context;
    if(pc!=kBsp) {
        bool found=false;
        for(unsigned i=0;i<sizeof(map_hooks)/sizeof(*map_hooks);i++)found|=pc==map_hooks[i].pc;
        CHECK(found);return true;
    }
    fx->pc_hook_count = hook != NULL;
    registrations += hook != NULL;
    return true;
}

bool superfx_replay_snapshot(const SuperFx *source, uint8_t *private_ram,
                             SuperFx *result)
{
    CHECK(source->ram != private_ram);
    *result = *source;
    result->ram = private_ram;
    replay_attempts++;
    return false; /* Exercise the bounded native fallback on guard failure. */
}

bool superfx_replay_snapshot_with_hooks(const SuperFx *source,
                                        uint8_t *private_ram, SuperFx *result,
                                        const SuperFxReplayPcHook *hooks,
                                        unsigned hook_count)
{
    (void)hooks; (void)hook_count;
    return superfx_replay_snapshot(source, private_ram, result);
}

uint16_t superfx_reg(const SuperFx *fx, unsigned n) { return fx->r[n].data; }
bool superfx_replay_snapshot_with_history(const SuperFx *source,
                                          uint8_t *private_ram, SuperFx *result,
                                          const SuperFxReplayPcHook *hooks,
                                          unsigned hook_count, bool history)
{
    (void)history;
    return superfx_replay_snapshot_with_hooks(source, private_ram, result, hooks, hook_count);
}
void superfx_set_reg(SuperFx *fx, unsigned n, uint16_t value)
{
    fx->r[n].data = value;
    fx->r[n].modified = true;
}

void PpuClearOverlayCaptures(Ppu *ppu) {
    memset(ppu->overlayCaptures,0,sizeof(ppu->overlayCaptures));
}

bool PpuBindOverlaySurface(Ppu *ppu, PpuOverlaySource source,
                           uint8_t *pixels, size_t pitch)
{
    (void)ppu;
    CHECK((source == kPpuOverlaySource_Obj || source == kPpuOverlaySource_Bg2) && pixels != NULL);
    CHECK(pitch == kPpuBufWidth * sizeof(uint32_t) || pitch == 256*4);
    overlay_bindings++;
    return true;
}

bool PpuSetOverlayCapture(Ppu *ppu, PpuOverlaySource source,
                          int x, int y, int width, int height, uint8_t flags)
{
    (void)ppu; (void)x; (void)y; (void)width; (void)height; (void)flags;
    CHECK(source == kPpuOverlaySource_Obj || source == kPpuOverlaySource_Bg2);
    return true;
}

bool PpuSetOverlayOamRange(Ppu *ppu, uint8_t first, uint8_t count)
{
    (void)ppu;
    CHECK((first == 32 && count == 96) || (first == 0 && count == 128) || (first == 124 && count == 4));
    return true;
}

static void SetCamera(SuperFx *fx, int x, unsigned angle, int floor)
{
    WriteWord(fx->ram, kViewX, (uint16_t)x);
    WriteWord(fx->ram, kViewAngle, (uint16_t)angle);
    WriteWord(fx->ram, kSectorData + 2, (uint16_t)floor);
}

static void SetBrightness(Ppu *ppu, unsigned brightness)
{
    ppu->inidisp = (uint8_t)brightness;
    for (unsigned i = 0; i < 32; i++)
        ppu->brightnessMult[i] = ((i << 3) | (i >> 2)) * brightness / 15;
}

static void DecodeThirdScalar(const SuperFx *fx, uint8_t *picture, unsigned third)
{
    for (unsigned y = 0; y < DOOM_VIEW_HEIGHT; y++)
        for (unsigned x = 0; x < 72; x++) {
            unsigned address = ((unsigned)fx->scbr << 10) +
                ((x / 8) * 20 + y / 8) * 64 + (y & 7) * 2;
            unsigned color = 0;
            for (unsigned plane = 0; plane < 8; plane++)
                color |= ((fx->ram[(address + (plane / 2) * 16 +
                    (plane & 1)) & fx->ram_mask] >> (7 - (x & 7))) & 1) << plane;
            picture[y * DOOM_VIEW_WIDTH + third * 72 + x] = (uint8_t)color;
        }
}

static void CheckPlanarDecode(bool benchmark)
{
    SuperFx fx = {0};
    fx.ram_size = 65536;
    fx.ram_mask = fx.ram_size - 1;
    fx.ram = malloc(fx.ram_size);
    uint8_t actual[DOOM_VIEW_WIDTH * DOOM_VIEW_HEIGHT];
    uint8_t expected[sizeof(actual)];
    CHECK(fx.ram);
    for (unsigned value = 0; value < 256; value++) {
        uint64_t expanded = SpreadPlaneBits((uint8_t)value);
        for (unsigned bit = 0; bit < 8; bit++)
            CHECK(((expanded >> (bit * 8)) & 255) == ((value >> bit) & 1));
    }
    uint32_t random = 0x12345678;
    for (unsigned i = 0; i < fx.ram_size; i++) {
        random = random * 1664525u + 1013904223u;
        fx.ram[i] = (uint8_t)(random >> 24);
    }
    /* Include buffer bases that wrap RAM, every strip, and guard bytes in
     * neighbouring strips. The oracle decodes individual hardware bits. */
    for (unsigned base = 0; base < 256; base += 17) {
        fx.scbr = (uint8_t)base;
        for (unsigned third = 0; third < 3; third++) {
            memset(actual, 0xa5, sizeof(actual));
            memset(expected, 0xa5, sizeof(expected));
            DecodeThirdScalar(&fx, expected, third);
            DecodeThird(&fx, actual, third);
            CHECK(memcmp(actual, expected, sizeof(actual)) == 0);
        }
    }
    if (benchmark) {
        /* Indirect volatile calls keep both complete decodes in the timed
         * workload even with LTO. Alternate order; verify outside timing. */
        for (unsigned pair = 0; pair < 6; pair++) {
            double ms[2];
            for (unsigned order = 0; order < 2; order++) {
                unsigned variant = order ^ (pair & 1);
                void (*volatile decode)(const SuperFx *, uint8_t *, unsigned) =
                    variant ? DecodeThird : DecodeThirdScalar;
                clock_t start = clock();
                for (unsigned frame = 0; frame < 2000; frame++)
                    for (unsigned third = 0; third < 3; third++)
                        decode(&fx, actual, third);
                ms[variant] = 1000.0 * (clock() - start) / CLOCKS_PER_SEC;
                for (unsigned third = 0; third < 3; third++)
                    DecodeThirdScalar(&fx, expected, third);
                CHECK(memcmp(actual, expected, sizeof(actual)) == 0);
            }
            printf("decode pair %u: scalar=%.3f ms packed=%.3f ms (2000 frames)\n",
                   pair + 1, ms[0], ms[1]);
        }
    }
    free(fx.ram);
}

static void CheckMultiplayerCameraObject(void) {
    uint8_t *ram=calloc(3,65536);CHECK(ram);
    uint8_t *now=ram,*before=ram+65536,*work=ram+131072;
    const unsigned guest=kObjects+kObjectSize;
    WriteWord(now,0x18c,guest);WriteWord(before,0x18c,guest);
    WriteWord(before,kObjects+8,100);WriteWord(now,kObjects+8,200);
    WriteWord(before,guest+8,300);WriteWord(now,guest+8,400);
    memcpy(work,now,65536);
    RenderInputs inputs={0};inputs.ram=now;inputs.previous_ram=before;inputs.has_previous=inputs.interpolation=true;
    CHECK(CameraObject(now)==guest);
    InterpolateObjects(work,0.5,&inputs);
    CHECK(ReadWord(work,kObjects+8)==150 && ReadWord(work,guest+8)==400);
    WriteWord(now,0x18c,kObjects);CHECK(CameraObject(now)==kObjects);
    WriteWord(now,0x18c,guest+1);CHECK(CameraObject(now)==kObjects);
    free(ram);
    puts("Multiplayer camera: guest view preserves/interpolates the host marine and excludes its own selected body");
}
static void CheckProjectileInterpolation(void) {
    uint8_t *ram=calloc(5,65536),*rom=calloc(1,8192);CHECK(ram&&rom);
    uint8_t *now=ram,*before=ram+65536,*work=ram+131072,*seed=ram+196608,*oldseed=ram+262144;
    unsigned object=kObjects+kObjectSize,fixed=kObjects+kMaxObjects*kObjectSize;
    for(unsigned i=0;i<kMaxObjects;i++)WriteWord(now,kObjects+i*kObjectSize,0xffff);
    WriteWord(now,kSectorCount,2);WriteWord(now,0x7c,0x1000);now[0x7e]=0x40;
    WriteWord(now,0x82,0x8000);WriteWord(rom,0x1006,0xffff);
    WriteWord(rom,0x1010,0x8004);WriteWord(rom,0x101a,0x8000);rom[3]=0;rom[7]=1;
    WriteWord(now,kSectorData+kSectorSize+12,object);
    WriteWord(now,object,fixed);WriteWord(now,object+2,0);
    WriteWord(now,fixed,0);WriteWord(now,fixed+2,object);
    now[object+4]=0x81;now[object+5]=64;now[object+22]=1;
    WriteWord(now,object+8,40);WriteWord(now,object+12,16);WriteWord(now,object+14,24);
    WriteWord(now,object+28,0x4444);
    memcpy(before,now,65536);before[object+4]=0x80;before[object+22]=0;
    WriteWord(before,object+8,(uint16_t)-40);WriteWord(before,object+12,0);WriteWord(before,object+14,8);
    memcpy(seed,now,65536);memcpy(oldseed,before,65536);
    RenderInputs inputs={0};inputs.ram=now;inputs.previous_ram=before;
    inputs.snapshot.rom=rom;inputs.snapshot.rom_size=8192;inputs.has_previous=inputs.interpolation=true;
    for(unsigned step=0;step<8;step++) {
        memcpy(work,now,65536);InterpolateObjects(work,step/8.0,&inputs);
        int x=-40+(int)step*10;unsigned sector=x<0 ? 0 : 1;
        CHECK((int16_t)ReadWord(work,object+8)==x && work[object+22]==sector);
        CHECK(ReadWord(work,kSectorData+sector*kSectorSize+12)==object);
        CHECK(ReadWord(work,object+2)==0);
        if(!sector)CHECK(ReadWord(work,kSectorData+kSectorSize+12)==fixed && ReadWord(work,fixed+2)==0);
    }
    CHECK(!memcmp(now,seed,65536)&&!memcmp(before,oldseed,65536));
    memcpy(work,now,65536);InterpolateObjects(work,1,&inputs);CHECK(!memcmp(work,now,65536));
    s.ram=now;s.previous_ram=before;s.snapshot=inputs.snapshot;
    s.has_previous=s.interpolation=s.scene_motion=true;
    uint64_t key=SceneKey(0.125);CHECK(SceneKey(0.25)!=key && SceneKey(0.75)!=key);
    /* Reject freed/reused slots, impact transitions, teleports and bad lists. */
    before[object+5]=65;memcpy(work,now,65536);InterpolateObjects(work,0.25,&inputs);CHECK(!memcmp(work,now,65536));before[object+5]=64;
    WriteWord(before,object+28,0x5555);memcpy(work,now,65536);InterpolateObjects(work,0.25,&inputs);CHECK(!memcmp(work,now,65536));WriteWord(before,object+28,0x4444);
    WriteWord(before,object+8,(uint16_t)-400);memcpy(work,now,65536);InterpolateObjects(work,0.25,&inputs);CHECK(!memcmp(work,now,65536));WriteWord(before,object+8,(uint16_t)-40);
    WriteWord(now,kSectorData+kSectorSize+12,fixed);memcpy(work,now,65536);InterpolateObjects(work,0.25,&inputs);CHECK(!memcmp(work,now,65536));memcpy(now,seed,65536);
    WriteWord(before,object,0xffff);memcpy(work,now,65536);InterpolateObjects(work,0.25,&inputs);CHECK(!memcmp(work,now,65536));memcpy(before,oldseed,65536);
    inputs.interpolation=false;memcpy(work,now,65536);InterpolateObjects(work,0.25,&inputs);CHECK(!memcmp(work,now,65536));
    s.ram=s.previous_ram=NULL;s.snapshot=(SuperFx){0};s.has_previous=s.interpolation=s.scene_motion=false;
    free(rom);free(ram);
    puts("Projectile interpolation: continuous portal crossing, coherent private lists, cache keys and native endpoints pass");
}
static void CheckInterpolationClock(SuperFx *fx) {
    const float phases[]={0,0.125f,0.5f,0.875f,1};
    for(unsigned phase=0;phase<sizeof(phases)/sizeof(*phases);phase++) {
        DoomRendererReset();DoomRendererConfigure(fx,true,true,342);
        int last=0;
        for(unsigned field=1;field<=241;field++) {
            s.field=field-1;
            if((field-1)%6==0) {
                SetCamera(fx,((field-1)/6)*96,((field-1)/6)*192,0);
                Capture(fx,kBsp,NULL);
            }
            s.field=field;
            int position=s.has_previous ? InterpolateCoordinate(s.previous.x,s.current.x,
                WorldFraction(phases[phase])) : s.current.x;
            unsigned angle=s.has_previous ? DoomInterpolateAngle(s.previous.angle,s.current.angle,
                WorldFraction(phases[phase])) : s.current.angle;
            /* A 16-unit/field native walk must stay 16 units/field across
             * every capture boundary, independently of refresh phase. */
            if(field>=8) {
                CHECK(position-last==16);
                CHECK((uint16_t)(angle-s.cached_camera.angle)==32);
            }
            last=position;s.cached_camera=s.current;s.cached_camera.x=position;
            s.cached_camera.angle=angle;
            s.has_presented=true;s.presented_time=PresentationTime(phases[phase]);
        }
    }
    DoomRendererReset();
    registrations=0;
    puts("Interpolation clock: constant native walking has no capture-boundary speed pulse at five refresh phases");
}

static void CheckMirrorViewport(void) {
    SuperFx view={0};
    s.supported=true;
    for(unsigned scale=1;scale<=4;scale++)for(unsigned wide=0;wide<=1;wide++) {
        unsigned width=wide ? 342 : 256, stride=width*scale+7;
        size_t count=(size_t)stride*scale*224;
        uint32_t *pixels=malloc(count*4);CHECK(pixels);
        for(size_t n=0;n<count;n++)pixels[n]=(uint32_t)n;
        memset(s.visible_rows,1,sizeof(s.visible_rows));s.visible_rows[7]=false;
        s.widescreen=wide;
        DoomRendererSetMirror(true);
        DoomRendererMirrorWorld((uint8_t *)pixels,stride*4,width,scale);
        for(unsigned y=0;y<224*scale;y++)for(unsigned x=0;x<stride;x++) {
            bool inside=y/scale>=23 && y/scale<167 && y/scale!=30 &&
                x>=20*scale && x<(width-20)*scale;
            CHECK(pixels[y*stride+x]==y*stride+(inside ? width*scale-1-x : x));
        }
        DoomRendererMirrorWorld((uint8_t *)pixels,stride*4,width,scale);
        DoomRendererSetMatchView(&view);
        CHECK(DoomRendererMirrorActive());
        DoomRendererMirrorWorld((uint8_t *)pixels,stride*4,width,scale);
        for(unsigned y=0;y<224*scale;y++)for(unsigned x=0;x<stride;x++) {
            bool inside=y/scale>=23 && y/scale<167 && y/scale!=30 &&
                x>=20*scale && x<(width-20)*scale;
            CHECK(pixels[y*stride+x]==y*stride+(inside ? width*scale-1-x : x));
        }
        DoomRendererMirrorWorld((uint8_t *)pixels,stride*4,width,scale);
        DoomRendererSetMirror(false);
        CHECK(!DoomRendererMirrorActive() && !DoomRendererMirrorControls());
        DoomRendererMirrorWorld((uint8_t *)pixels,stride*4,width,scale);
        for(size_t n=0;n<count;n++)CHECK(pixels[n]==n);
        DoomRendererSetMatchView(NULL);
        CHECK(!DoomRendererMirrorActive());
        free(pixels);
    }
    memset(s.visible_rows,0,sizeof(s.visible_rows));
    s.widescreen=s.supported=false;
}

int main(int argc, char **argv)
{
    CheckMirrorViewport();
    bool benchmark = argc == 2 && !strcmp(argv[1], "--benchmark-decode");
    CheckPlanarDecode(benchmark);
    CheckMultiplayerCameraObject();
    CheckProjectileInterpolation();
    CheckSkySpriteOcclusion();
    if (benchmark) return 0;
    bool benchmark_look = argc == 3 && !strcmp(argv[2], "--benchmark-look");
    if(argc!=2 && argc!=3) {
        fprintf(stderr,"Usage: %s <Doom ROM path> [--benchmark-look]\n",argv[0]);
        return 2;
    }
    SuperFx fx = {0};
    fx.rom_size = 0x200000;
    fx.rom = malloc(fx.rom_size);
    fx.ram_size = 0x10000; /* Retail cartridge RAM is 64 KiB. */
    fx.ram_mask = fx.ram_size - 1;
    fx.ram = calloc(1, fx.ram_size);
    FILE *rom = fopen(argv[1], "rb");
    CHECK(rom && fx.rom && fx.ram);
    CHECK(fread(fx.rom, 1, fx.rom_size, rom) == fx.rom_size);
    fclose(rom);
    CHECK(SupportedRom(&fx));
    CheckInterpolationClock(&fx);
    WriteWord(fx.ram, kSectorCount, 1);
    for (unsigned i = 0; i < kMaxObjects; i++)
        WriteWord(fx.ram, kObjects + i * kObjectSize, 0xffff);

    DoomRendererReset();
    DoomRendererConfigure(&fx, true, true, 342);
    CHECK(s.supported && s.hook_installed && registrations == 1);
    SetCamera(&fx, 0, 0xff00, 0);
    Capture(&fx, kBsp, NULL);
    CHECK(s.has_snapshot && !s.has_previous);
    s.field = 4;
    SetCamera(&fx, 100, 0x100, 20);
    Capture(&fx, kBsp, NULL);
    CHECK(s.interval == 4 && s.previous.x == 0);

    /* A shorter subsequent native render must start at the last displayed
     * pose, including moving sector heights, rather than jump to x=100. */
    s.has_presented = true;
    s.cached_camera = (Camera){40, 0, 0, 0xff80};
    memcpy(s.presented_ram, s.ram, fx.ram_size);
    WriteWord(s.presented_ram, kSectorData + 2, 8);
    s.field = 7;
    SetCamera(&fx, 200, 0x300, 40);
    Capture(&fx, kBsp, NULL);
    CHECK(s.interval == 3 && s.previous.x == 40);
    CHECK(ReadWord(s.previous_ram, kSectorData + 2) == 8);
    memcpy(s.work_ram, s.ram, fx.ram_size);
    RenderInputs interpolation_inputs = CurrentRenderInputs();
    InterpolateSectors(s.work_ram, 0, &interpolation_inputs);
    CHECK(ReadWord(s.work_ram, kSectorData + 2) == 8);
    CHECK(InterpolateCoordinate(s.previous.x, s.current.x, 0) == 40);
    CHECK(DoomInterpolateAngle(s.previous.angle, s.current.angle, 0) == 0xff80);
    s.has_presented = true;
    s.cached_camera.x = 160;
    s.field = 12;
    SetCamera(&fx, 260, 0x500, 60);
    Capture(&fx, kBsp, NULL);
    CHECK(s.interval == 5 && s.previous.x == 160);

    /* Rotation in place still changes the intermediate sprite view, even
     * when the camera and all object coordinates remain stationary. */
    const unsigned object = kObjects + kObjectSize;
    WriteWord(s.ram, object, 0);
    WriteWord(fx.ram, object, 0);
    WriteWord(s.ram, object + 20, 0);
    WriteWord(fx.ram, object + 20, 0x2000);
    s.has_presented = false;
    s.field += 4;
    Capture(&fx, kBsp, NULL);
    CHECK(s.scene_motion && SceneKey(0) != SceneKey(0.5));

    /* The hidden self-player angle must not defeat quantized camera caching. */
    WriteWord(s.ram, object + 20, 0x2000);
    WriteWord(s.ram, kObjects, 0);
    WriteWord(fx.ram, kObjects, 0);
    WriteWord(s.ram, kObjects + 20, 0);
    WriteWord(fx.ram, kObjects + 20, 0x100);
    s.field += 4;
    Capture(&fx, kBsp, NULL);
    CHECK(!s.scene_motion && SceneKey(0) == SceneKey(0.5));

    /* Presentation floor identity must survive transparent sprite texels,
     * then be masked for both pixels of an opaque pair, including the final
     * pixel drawn in the conditional branch's delay slot. */
    SuperFx private_fx = fx;
    private_fx.ram = s.work_ram;
    RenderJob floor_job = {0};
    floor_job.third = 1;
    floor_job.floors = s.floors[1]; floor_job.floor_used = s.floor_used[1];
    private_fx.r[1].data = 70; private_fx.r[2].data = 100;
    private_fx.r[9].data = 0xde00; private_fx.r[11].data = 0x9006;
    WriteWord(private_fx.ram, 0x9004, kSectorData + 8);
    RecordFloorPixel(&private_fx, kFloorPlot, &floor_job);
    const unsigned floor_offset = 100 * DOOM_VIEW_WIDTH + 72 + 70;
    CHECK(s.floors[1][floor_offset] == kSectorData + 8);
    CHECK(s.floors[1][floor_offset + 1] == kSectorData + 8);
    CHECK(s.floor_used[1][0] == 1);
    private_fx.por = private_fx.colr = 0;
    MaskObjectPixel(&private_fx, kObjectPlotUnique, &floor_job);
    CHECK(s.floors[1][floor_offset] == kSectorData + 8);
    private_fx.colr = 110; private_fx.r[12].data = 1;
    MaskObjectPixel(&private_fx, kObjectPlotUnique, &floor_job);
    CHECK(!s.floors[1][floor_offset] && !s.floors[1][floor_offset + 1]);
    private_fx.r[9].data = 0xfe00;
    RecordFloorPixel(&private_fx, kFloorPlot, &floor_job);
    CHECK(!s.floors[1][floor_offset]); /* Invulnerable colour map stays native. */

    /* Sky uses the same occlusion metadata as floors, with its panorama
     * selected by the authentic private episode logic. Opaque object pairs
     * must mask sky coverage, while transparent object texels retain it. */
    private_fx.r[5].data = 0x8000;
    RecordSkyPixel(&private_fx, kSkyPlot, &floor_job);
    CHECK(s.floors[1][floor_offset] == kDoomSky1Surface &&
          s.floors[1][floor_offset + 1] == kDoomSky1Surface);
    private_fx.colr = 0;
    MaskObjectPixel(&private_fx, kObjectPlotRepeat, &floor_job);
    CHECK(s.floors[1][floor_offset + 1] == kDoomSky1Surface);
    private_fx.colr = 110;
    MaskObjectPixel(&private_fx, kObjectPlotRepeat, &floor_job);
    CHECK(!s.floors[1][floor_offset] && !s.floors[1][floor_offset + 1]);
    private_fx.r[5].data = 0xc000;
    RecordSkyPixel(&private_fx, kSkyPlot, &floor_job);
    CHECK(s.floors[1][floor_offset] == kDoomSky2Surface &&
          s.floors[1][floor_offset + 1] == kDoomSky2Surface);

    /* Width changes cannot reuse a cache lacking the side cameras. */
    s.cached = true;
    DoomRendererConfigure(&fx, true, true, 256);
    CHECK(!s.cached);
    s.cached = true;
    DoomRendererConfigure(&fx, true, true, 448);
    CHECK(!s.cached);

    Ppu *ppu = calloc(1, sizeof(*ppu));
    CHECK(ppu);
    ppu->bgmode = 3;
    ppu->screenEnabled[0] = 1;
    ppu->cgram[5] = 4; /* Stock bit replication produces 33, not scaled 32. */
    SetBrightness(ppu, 15);
    /* The host prepares raster capture before EndSimFrame counts the field
     * in which the native BSP hook captured this new renderer generation. */
    CHECK(s.captured_field == s.field + 1);
    ppu->renderFlags=kPpuRenderFlags_NoSpriteLimits; /* persisted reference PPU */
    DoomRendererPreparePpu(ppu);
    CHECK(ppu->renderFlags & kPpuRenderFlags_NewRenderer);
    CHECK(ppu->renderFlags & kPpuRenderFlags_NoSpriteLimits);
    CHECK(overlay_bindings == 1);
    const unsigned pending_field = s.field;
    s.field = s.captured_field + kMaxHistoryAge + 1;
    CHECK(!Gameplay(ppu));
    s.field = pending_field - 1;
    CHECK(!Gameplay(ppu)); /* Two fields ahead is not the pending field. */
    s.field = pending_field;
    DoomRendererObserveLine(ppu, kNativeViewY + 1, NULL);
    CHECK(s.visible_rows[0] && s.palettes[0][5] == 0xff210000);
    SetBrightness(ppu, 6);
    DoomRendererObserveLine(ppu, kNativeViewY + 2, NULL);
    CHECK(s.palettes[1][5] == 0xff0d0000);

    /* Actual blank rows stay blank, while the guest's VBlank register image
     * must not disable a field that contained a visible world viewport. */
    ppu->inidisp = 0x80;
    DoomRendererObserveLine(ppu, kNativeViewY + 3, NULL);
    CHECK(!s.visible_rows[2]);
    CHECK(Gameplay(ppu));
    uint32_t *output = calloc(342 * 224, sizeof(uint32_t));
    CHECK(output);
    s.has_presented = true;
    CHECK(!DoomRendererDraw(ppu, (uint8_t *)output, 342 * 4, 342, 224, 0));
    CHECK(replay_attempts == 1 && s.stats.failures == 1);
    CHECK(!s.has_presented);

    /* A visible cache hit after a native-only transient presents the cached
     * pose again; the next capture must rebase from that actual image. */
    s.has_previous = false;
    s.cached = true;
    s.cached_generation = s.generation;
    s.cached_camera = s.current;
    s.cached_camera.angle &= 0xffc0;
    s.cached_scene_key = SceneKey(1);
    s.cached_resolution_scene = NeedsResolutionScene();
    CHECK(DoomRendererDraw(ppu, (uint8_t *)output, 342 * 4, 342, 224, 0));
    CHECK(s.has_presented && replay_attempts == 1 && s.stats.cache_hits == 1);

    /* Arming look at zero pitch needs no geometry. Moving the horizon with
     * the same camera and scene must rebuild the cache with raster metadata. */
    s.widescreen = false; s.look_enabled = true; s.horizon_offset = 0;
    s.cached_resolution_scene = false;
    CHECK(DoomRendererDraw(ppu, (uint8_t *)output, 342 * 4, 342, 224, 0));
    CHECK(replay_attempts == 1);
    s.horizon_offset = 0.25;
    CHECK(!DoomRendererDraw(ppu, (uint8_t *)output, 342 * 4, 342, 224, 0));
    CHECK(replay_attempts == 2);
    s.widescreen = true; s.look_enabled = false; s.horizon_offset = 0;
    s.cached = s.cached_resolution_scene = s.has_presented = true;

    /* Translate the resolved weapon colour and its mask together, leaving
     * the original location covered by the newly rendered world. */
    ppu->renderPitch = 256 * sizeof(uint32_t);
    ppu->renderBuffer = calloc(224, ppu->renderPitch);
    CHECK(ppu->renderBuffer);
    const unsigned gun_y = kNativeViewY;
    const unsigned gun_x = 106;
    s.weapon[gun_y * kPpuBufWidth + kPpuExtraLeftRight + gun_x] = 0xff123456;
    ((uint32_t *)(ppu->renderBuffer + gun_y * ppu->renderPitch))[gun_x] = 0xffabcdef;
    DoomWeaponCapture(&s.weapon_motion, 100, 100, 123, s.field, 6);
    int dx, dy;
    DoomWeaponOffset(&s.weapon_motion, s.field, 0, true, &dx, &dy);
    DoomWeaponCapture(&s.weapon_motion, 106, 100, 123, s.field + 6, 6);
    s.field += 6;
    CHECK(DoomRendererDraw(ppu, (uint8_t *)output, 342 * 4, 342, 224, 0));
    CHECK(output[gun_y * 342 + 43 + 100] == 0xff123456);
    CHECK(output[gun_y * 342 + 43 + gun_x] != 0xff123456);
    CHECK(s.stats.weapon_offset_x == -6);
    /* A complete hidden bottom tile remains visible when translated upward.
     * It clips at the fixed HUD boundary, rather than moving that boundary. */
    s.weapon_tile_count = 1;
    s.weapon_tiles[0].x = 100;
    s.weapon_tiles[0].y = kNativeViewY + DOOM_VIEW_HEIGHT;
    memset(s.weapon_tiles[0].pixels, 1, 64);
    for (unsigned row = 0; row < DOOM_VIEW_HEIGHT; row++) {
        s.visible_rows[row] = true;
        s.weapon_palette[row][1] = 0xff204080;
    }
    DoomWeaponCapture(&s.weapon_motion, 100, 94, 456, s.field, 6);
    DoomWeaponOffset(&s.weapon_motion, s.field, 0, true, &dx, &dy);
    DoomWeaponCapture(&s.weapon_motion, 100, 100, 456, s.field + 6, 6);
    s.field += 6;
    const unsigned edge = kNativeViewY + DOOM_VIEW_HEIGHT;
    output[edge * 342 + 43 + 100] = 0xffaabbcc; /* HUD sentinel. */
    CHECK(DoomRendererDrawWeapon(ppu, (uint8_t *)output, 342 * 4, 342, 224, 0, true));
    CHECK(output[(edge - 6) * 342 + 43 + 100] == 0xff204080);
    CHECK(output[edge * 342 + 43 + 100] == 0xffaabbcc);
    /* Invisibility affects colour only, and disabling interpolation uses the
     * native position immediately. */
    s.weapon_tiles[0].y = edge - 10;
    s.interpolation = false;
    s.weapon_translucent = true;
    output[(edge - 10) * 342 + 43 + 100] = 0xff80a0c0;
    CHECK(DoomRendererDrawWeapon(ppu, (uint8_t *)output, 342 * 4, 342, 224, 0, true));
    CHECK(output[(edge - 10) * 342 + 43 + 100] == 0xff5070a0);
    CHECK(s.stats.weapon_offset_x == 0 && s.stats.weapon_offset_y == 0);
    s.weapon_translucent = false;
    CHECK(DoomRendererDrawWeapon(ppu, (uint8_t *)output, 342 * 4, 342, 224, 0, true));
    CHECK(output[(edge - 10) * 342 + 43 + 100] == 0xff204080);
    /* A muzzle flash is a separate image and can use another OBJ palette. */
    s.weapon_tile_count = 2;
    s.weapon_tiles[1] = s.weapon_tiles[0];
    s.weapon_tiles[1].x = 116;
    s.weapon_tiles[1].palette = 2;
    for (unsigned row = 0; row < DOOM_VIEW_HEIGHT; row++)
        s.weapon_palette[row][2 * 16 + 1] = 0xffffff00;
    CHECK(DoomRendererDrawWeapon(ppu, (uint8_t *)output, 342 * 4, 342, 224, 0, true));
    CHECK(output[(edge - 10) * 342 + 43 + 116] == 0xffffff00);
    CHECK(output[(edge - 10) * 342 + 43 + 100] == 0xff204080);
    /* Low-resolution look preserves every native object pixel, including
     * duplicated columns and transparent holes, by translating whole rows.
     * A distinctive pattern detects any reconstructed scaling or filtering. */
    s.widescreen = false;s.cached = true;s.map_width = 0;
    memset(s.resolution_scenes, 0, sizeof(s.resolution_scenes));
    s.resolution_scenes[0].count = 1;
    for (unsigned y = 0; y < DOOM_VIEW_HEIGHT; y++) {
        s.visible_rows[y] = true;
        for (unsigned color = 0; color < 256; color++)
            s.palettes[y][color] = 0xff000000u | color;
        for (unsigned x = 0; x < DOOM_VIEW_WIDTH; x++)
            s.pictures[0][y * DOOM_VIEW_WIDTH + x] = (uint8_t)(y * 7 + x / 2);
    }
    for (int shift = -20; shift <= 20; shift += 20) {
        s.horizon_offset = shift;
        CHECK(DoomRendererDrawResolution((uint8_t *)output,342 * 4,342,1));
        for (unsigned y = 20; y < 124; y++)
            for (unsigned x = 0; x < DOOM_VIEW_WIDTH; x++)
                CHECK(output[(y + kNativeViewY) * 342 + 63 + x] ==
                    (0xff000000u | (uint8_t)(((int)y - shift) * 7 + x / 2)));
    }
    /* A close enemy extends above AND below the native 144 rows. Newly
     * visible rows must contain the rest of the sprite, in both orientations. */
    uint8_t *saved_pixels_rom=s.snapshot.rom;
    uint8_t *pitch_rom=calloc(1,0x200000);CHECK(pitch_rom);
    s.snapshot.rom=pitch_rom;
    for(unsigned u=0;u<8;u++) {
        WriteWord(pitch_rom,0x1a1002+u*3,0);pitch_rom[0x1a1004+u*3]=0x41;
    }
    memset(pitch_rom+0x10000,7,128);pitch_rom[0x1cde07]=99;
    s.resolution_scenes[0].sprite_count=1;
    s.resolution_scenes[0].sprites[0]=(DoomResolutionSprite){
        .width=8,.height=128,.image=0x1000,.map=0xde,.depth=64,.bottom=-64,.screen_left=100};
    for(unsigned mirror=0;mirror<2;mirror++)for(int shift=-38;shift<=38;shift+=76) {
        memset(output,0,342*224*4);s.horizon_offset=shift;DoomRendererSetMirror(mirror);
        CHECK(DoomRendererDrawResolution((uint8_t *)output,342*4,342,1));
        if(mirror)DoomRendererMirrorWorld((uint8_t*)output,342*4,342,1);
        unsigned x=63+102;
        if(mirror)x=341-x;
        unsigned edge_y=shift<0?144+shift:shift-1;
        CHECK(output[(edge_y+kNativeViewY)*342+x]==0xff000063);
        unsigned native_y=shift<0?143:0;
        CHECK(output[(native_y+shift+kNativeViewY)*342+x]==
            (0xff000000u|(uint8_t)(native_y*7+102/2)));
    }
    DoomRendererSetMirror(false);s.resolution_scenes[0].sprite_count=0;
    s.snapshot.rom=saved_pixels_rom;free(pitch_rom);
    /* A close, flat wall spans both former viewport borders. Its floor edge
     * must land on the same row using all three native visibility cameras.
     * Side geometry retains paired-column density; floor colours alternate
     * inside each pair just as the original ROM's floor plotter does. */
    s.widescreen = true;s.horizon_offset = 0;s.map_width = 0;
    memset(s.object_pixels, 0, sizeof(s.object_pixels));
    for (unsigned view = 0; view < 3; view++) {
        DoomResolutionScene *scene = &s.resolution_scenes[view];
        memset(scene, 0, sizeof(*scene));scene->count = 1;scene->view_z = 32;
        WriteWord(scene->sectors, 2, 0);WriteWord(scene->sectors, 4, 64);
        scene->sectors[8] = 200;scene->sectors[9] = 200;
        double yaw = view == 1 ? -DOOM_SIDE_YAW : view == 2 ? DOOM_SIDE_YAW : 0;
        scene->segments[0] = (DoomResolutionSegment){
            .x1=-1000*cos(yaw)-128*sin(yaw),.z1=128*cos(yaw)-1000*sin(yaw),
            .x2=1000*cos(yaw)-128*sin(yaw),.z2=128*cos(yaw)+1000*sin(yaw),
            .flags=1|0x20|0x40,.near_sector=0,.far_sector=UINT16_MAX,
            .floor_height=0,.ceiling_height=64};
    }
    for (unsigned i = 0; i < 342*224; i++) output[i] = 0xffabcdef;
    /* Exclude wall-image tables so the wall band remains explicit void;
     * the real colormap allocation remains available for plane rendering. */
    size_t saved_rom_size = s.snapshot.rom_size;
    s.snapshot.rom_size = 0x1b0000;
    /* The central camera retained this wall, but native occlusion omitted
     * it from the left visibility camera. Widescreen must still draw its
     * floor continuously across the former camera boundary. */
    s.resolution_scenes[1].count=0;
    s.geometry_ready=false;s.resolution_cache_valid=false;
    s.object_pixels[0][100 * DOOM_VIEW_WIDTH + 108] = 1;
    CHECK(DoomRendererDrawResolution((uint8_t *)output,342 * 4,342,1));
    for (unsigned x = 20; x < 322; x++) {
        CHECK(output[(104 + kNativeViewY) * 342 + x] != 0xffabcdef);
        CHECK(output[(102 + kNativeViewY) * 342 + x] == 0xff000000);
    }
    unsigned row=DoomResolutionLight(&s.resolution_scenes[0],s.resolution_scenes[0].sectors,
        32*128.0/(120.5-71.5),true);
    for (unsigned x = 20; x < 62; x += 2) {
        CHECK(output[(120+kNativeViewY)*342+x]==s.palettes[120][s.snapshot.rom[kColorMapsRom+(row+1)*256+200]]);
        CHECK(output[(120+kNativeViewY)*342+x+1]==s.palettes[120][s.snapshot.rom[kColorMapsRom+row*256+200]]);
    }
    /* Widescreen must never splice the native centre overlay into the
     * common sprite projection, on either a miss or a cache hit. */
    CHECK(s.resolution_cache_valid);
    unsigned sprite_offset=100*DOOM_VIEW_WIDTH+108;
    uint8_t original_sprite=s.pictures[0][sprite_offset];
    uint32_t cached_world=((uint32_t *)s.resolution_cache)[100*302+151];
    for(unsigned repeat=0;repeat<6;repeat++) {
        s.pictures[0][sprite_offset]=(uint8_t)(100+repeat);
        output[(100+kNativeViewY)*342+171]=0xffabcdef;
        CHECK(DoomRendererDrawResolution((uint8_t *)output,342*4,342,1));
        CHECK(output[(100+kNativeViewY)*342+171]==cached_world);
        CHECK(s.resolution_cache_valid);
        CHECK(((uint32_t *)s.resolution_cache)[100*302+151]==cached_world);
    }
    s.object_pixels[0][sprite_offset]=0;
    CHECK(DoomRendererDrawResolution((uint8_t *)output,342*4,342,1));
    CHECK(output[(100+kNativeViewY)*342+171]==cached_world);
    s.object_pixels[0][sprite_offset]=1;s.pictures[0][sprite_offset]=original_sprite;
    s.snapshot.rom_size = saved_rom_size;
    /* Exercise the complete compositor with a close native billboard across
     * each former camera join. Comparing direct sprite sampling catches a
     * centre/wing splice even if the sprite merge itself is correct. */
    uint8_t *sprite_rom=malloc(saved_rom_size);CHECK(sprite_rom);
    memcpy(sprite_rom,s.snapshot.rom,saved_rom_size);
    uint8_t *original_rom=s.snapshot.rom;s.snapshot.rom=sprite_rom;
    for(unsigned u=0;u<40;u++) {
        unsigned table=0x1a1002+u*3,address=0x10000+u*128;
        WriteWord(sprite_rom,table,address&0xffff);sprite_rom[table+2]=0x41;
        for(unsigned y=0;y<56;y++)sprite_rom[address+y]=1+(u*7+y)%96;
    }
    for(int side=-1;side<=1;side+=2) {
        s.resolution_scenes[0].sprite_count=1;
        s.resolution_scenes[0].sprites[0]=(DoomResolutionSprite){
            .identity=0x1234,.x=side*36,.depth=32,.bottom=-32,
            .screen_left=108+(side*36-20)*DOOM_FOCAL/32,
            .width=40,.height=56,.image=0x1000,.map=0xde};
        s.resolution_cache_valid=false;
        CHECK(DoomRendererDrawResolution((uint8_t*)output,342*4,342,1));
        for(unsigned x=(unsigned)(171+side*108-9);x<(unsigned)(171+side*108+9);x+=2) {
            double depth[144];for(unsigned y=0;y<144;y++)depth[y]=INFINITY;
            uint32_t expected[224]={0};
            DoomResolutionSprites(&s.geometry_scene,sprite_rom,saved_rom_size,
                (x+1-171.0)/DOOM_FOCAL,1,0,1,(uint8_t*)expected,4,
                s.palettes,s.visible_rows,depth);
            CHECK(depth[80]==32);
            CHECK(output[(80+kNativeViewY)*342+x]==expected[80+kNativeViewY]);
            CHECK(output[(80+kNativeViewY)*342+x+1]==expected[80+kNativeViewY]);
        }
    }
    s.resolution_scenes[0].sprite_count=0;s.snapshot.rom=original_rom;
    free(sprite_rom);s.resolution_cache_valid=false;
    /* Both worker policies must preserve two-pixel floor dither and ray
     * sampling at every join, including widths with an odd remainder. */
    uint32_t *split_image=malloc(342*224*4); CHECK(split_image);
    memset(output,0,342*224*4);
    DrawResolutionRange((uint8_t *)output,342*4,342,1,20,322,true);
    for (unsigned parts=2; parts<=3; parts++) {
        for (unsigned width=257; width<=684; width++) {
            unsigned previous=20;
            for (unsigned part=1; part<=parts; part++) {
                unsigned boundary=ResolutionRasterSplit(20,width-20,part,true,1,parts);
                CHECK(boundary>=previous && boundary<=width-20);
                if (part<parts) CHECK((boundary-20)%2==0);
                previous=boundary;
            }
            CHECK(previous==width-20);
        }
        memset(split_image,0,342*224*4);
        for (unsigned part=0; part<parts; part++)
            DrawResolutionRange((uint8_t *)split_image,342*4,342,1,
                ResolutionRasterSplit(20,322,part,true,1,parts),
                ResolutionRasterSplit(20,322,part+1,true,1,parts),true);
        CHECK(!memcmp(output,split_image,342*224*4));
    }
    free(split_image);
    /* Text pixels are native, opaque and centred, but never follow mouse
     * pitch or weapon motion. Scale their screen coordinates uniformly. */
    memset(s.message_pixels,0,sizeof(s.message_pixels));
    RenderJob text_job={.messages=s.message_pixels,.third=1};
    private_fx.r[1].data=5;private_fx.r[2].data=2;private_fx.colr=110;
    RecordMessagePixel(&private_fx,0xe5ad,&text_job);
    CHECK(s.message_pixels[2*DOOM_VIEW_WIDTH+77]==110);
    CHECK(private_fx.colr==0); /* the private world PLOT must be transparent */
    private_fx.colr=0;RecordMessagePixel(&private_fx,0xe5ad,&text_job);
    CHECK(s.message_pixels[2*DOOM_VIEW_WIDTH+77]==110);
    s.palettes[2][110]=0xff123456;
    for(int shift=-30;shift<=30;shift+=30) {
        s.horizon_offset=shift;
        memset(output,0,342*224*4);
        DoomRendererDrawMessages((uint8_t *)output,342*4,342,1);
        CHECK(output[(kNativeViewY+2)*342+63+77]==0xff123456);
        CHECK(output[(kNativeViewY+3)*342+63+77]==0);
    }
    /* Compare to a full raster with a clean native world. An independent
     * HUD message must never punch a hole in the translated world. */
    uint32_t *full_raster = malloc(342 * 224 * 4); CHECK(full_raster);
    const double pitches[] = {-42,-20.75,-0.25,0,0.25,20.75,42};
    s.widescreen = false; s.map_width = 0;
    for (unsigned empty = 0; empty < 2; empty++)
    for (unsigned hidden = 0; hidden < 2; hidden++)
    for (unsigned text = 0; text < 2; text++)
    for (unsigned p = 0; p < sizeof(pitches)/sizeof(*pitches); p++) {
        s.resolution_scenes[0].count = empty ? 0 : 1;
        s.horizon_offset = pitches[p];
        for (unsigned y = 0; y < DOOM_VIEW_HEIGHT; y++) {
            s.visible_rows[y] = !hidden || y % 3;
        }
        memset(s.message_pixels,0,sizeof(s.message_pixels));
        for (unsigned i = 0; i < 342 * 224; i++) output[i] = full_raster[i] = 0xff123456u + i;
        /* The native interior translates by whole rows. Its continuation
         * at either edge has to use that exact same pixel displacement. */
        s.horizon_offset = round(pitches[p]);
        CHECK(DoomRendererDrawResolutionReference((uint8_t *)full_raster,342 * 4,342,1));
        s.horizon_offset = pitches[p];
        if(text)for(unsigned y=0;y<DOOM_VIEW_HEIGHT;y+=17)
            for(unsigned x=0;x<DOOM_VIEW_WIDTH;x+=7)s.message_pixels[y*DOOM_VIEW_WIDTH+x]=110;
        CHECK(DoomRendererDrawResolution((uint8_t *)output,342 * 4,342,1));
        CHECK(!memcmp(output,full_raster,342 * 224 * 4));
    }
    if (benchmark_look) {
        s.resolution_scenes[0].count = 1; s.horizon_offset = 20.75;
        memset(s.message_pixels,0,sizeof(s.message_pixels));
        memset(s.visible_rows,1,sizeof(s.visible_rows));
        for (unsigned pair = 0; pair < 4; pair++) {
            double milliseconds[2];
            for (unsigned order = 0; order < 2; order++) {
                unsigned variant = order ^ (pair & 1);
                clock_t start = clock();
                for (unsigned run = 0; run < 1000; run++) {
                    if (variant) DoomRendererDrawResolution((uint8_t *)output,342 * 4,342,1);
                    else DoomRendererDrawResolutionReference((uint8_t *)full_raster,342 * 4,342,1);
                }
                milliseconds[variant] = 1000.0 * (clock() - start) / CLOCKS_PER_SEC;
            }
            printf("Look raster pair %u, 1000 pictures: full=%.3f ms exposed=%.3f ms\n",
                pair+1,milliseconds[0],milliseconds[1]);
        }
    }
    free(full_raster);
    free(ppu->renderBuffer);
    ppu->renderBuffer = NULL;

    /* Core/allocator reuse after reset loses its hooks even if every pointer
     * has the same numeric address. Reconfigure must still rearm capture. */
    DoomRendererReset();
    fx.pc_hook_count = 0;
    DoomRendererConfigure(&fx, true, true, 342);
    CHECK(registrations == 2 && fx.pc_hook_count == 1 && s.supported);
    DoomRendererConfigure(&fx, false, false, 256);
    CHECK(!s.hook_installed && !s.has_snapshot);
    s.palettes[0][5] = 0x12345678;
    ppu->inidisp = 0x80;
    DoomRendererObserveLine(ppu, kNativeViewY + 1, NULL);
    CHECK(s.palettes[0][5] == 0x12345678); /* Blank scanout does no palette work. */
    /* Automap scanout needs its own visibility/palette observation even
     * though native weapon capture is disabled in this mode. Native line
     * collection and a transparent-world snapshot must leave RAM intact. */
    DoomRendererSetResolution(4);DoomRendererSetTransparentMap(true);
    WriteWord(fx.ram,kAutoMap,1);WriteWord(fx.ram,kMapScale,0x2000);
    DoomRendererConfigure(&fx,false,true,256);CHECK(s.map_hooks);
    uint8_t *authentic=malloc(fx.ram_size);CHECK(authentic);
    memcpy(authentic,fx.ram,fx.ram_size);
    CaptureMapBegin(&fx,kMapA,NULL);
    fx.r[2].data=10;fx.r[3].data=20;fx.r[7].data=30;fx.r[8].data=40;fx.colr=0xe1;
    CaptureMapLine(&fx,kMapLine,NULL);
    CaptureMapStrip(&fx,kMapB,NULL);CaptureMapLine(&fx,kMapLine,NULL);
    CHECK(s.map_pending.count==1);
    CaptureMapEnd(&fx,kMiscC,NULL);
    CHECK(s.map_current.valid && s.map_current.count==1 && s.map_current.pose.zoom==0.25);
    CHECK(s.map_current.lines[0].x1==10 && s.map_current.lines[0].y2==40);
    CHECK(s.snapshot_map && s.has_snapshot && DoomRendererAutomapOverlay());
    s.field+=4;WriteWord(fx.ram,kViewX,ReadWord(fx.ram,kViewX)+8);
    Capture(&fx,kBsp,NULL);CHECK(s.has_previous && s.interval==4);
    unsigned captures=s.stats.captures;
    Camera map_previous=s.previous;
    CaptureMapBegin(&fx,kMapA,NULL);
    CHECK(s.has_previous && s.interval==4 && s.stats.captures==captures);
    CHECK(!memcmp(&map_previous,&s.previous,sizeof(map_previous)));
    memcpy(authentic,fx.ram,fx.ram_size);
    CHECK(!memcmp(authentic,fx.ram,fx.ram_size));free(authentic);
    ppu->inidisp=15;ppu->bgmode=3;ppu->screenEnabled[0]=1;
    DoomRendererObserveLine(ppu,kNativeViewY+1,NULL);
    CHECK(s.visible_rows[0] && (s.palettes[0][0xe1]>>24)==255);
    /* New missiles must not inherit the shooter's interpolation endpoints. */
    memset(s.visible_rows,1,sizeof(s.visible_rows));s.field=12;s.map_interval=4;
    s.map_current.field=12;s.map_previous.valid=true;s.map_presented.valid=false;
    s.map_previous.count=1;s.map_current.count=2;
    unsigned imp=kObjects+kObjectSize,ball=kObjects+2*kObjectSize;
    s.map_previous.lines[0]=(DoomMapLine){.x1=100,.y1=100,.x2=110,.y2=110,
        .color=0x73,.object=imp,.edge=0,.object_type=8};
    s.map_current.lines[0]=(DoomMapLine){.x1=20,.y1=20,.x2=30,.y2=30,
        .color=0x73,.object=ball,.edge=0,.object_type=64};
    s.map_current.lines[1]=(DoomMapLine){.x1=104,.y1=100,.x2=114,.y2=110,
        .color=0x73,.object=imp,.edge=0,.object_type=8};
    CHECK(DoomRendererDrawAutomap((uint8_t *)output,342*4,342,1,0,false));
    CHECK(s.map_presented.lines[0].x1==20 && s.map_presented.lines[1].x1==100);
    s.map_previous=s.map_current;s.map_current.count=1;s.map_current.lines[0]=s.map_previous.lines[1];
    s.map_current.lines[0].x1=108;s.map_current.lines[0].x2=118;
    CHECK(DoomRendererDrawAutomap((uint8_t *)output,342*4,342,1,0,false));
    CHECK(s.map_presented.lines[0].x1==104); /* Missile disappeared; imp stays matched. */
    /* Custom enemy/player colors retain object identity during interpolation. */
    s.map_previous.count=1;s.map_previous.lines[0]=s.map_current.lines[0];s.map_previous.lines[0].color=225;
    s.map_current.lines[0].color=242;s.map_current.lines[0].x1=112;s.map_current.lines[0].x2=122;
    CHECK(DoomRendererDrawAutomap((uint8_t *)output,342*4,342,1,0,false));
    CHECK(s.map_presented.lines[0].x1==108&&s.map_presented.lines[0].color==242);
    WriteWord(fx.ram,kAutoMap,0);DoomRendererPreparePpu(ppu);
    CHECK(!s.map_current.valid && !DoomRendererAutomapOverlay());
    /* Native menus retain their level snapshot beyond the normal history
     * timeout, while unrelated title/transition phases still reject it. */
    uint32_t *native_field=malloc(256*224*4);CHECK(native_field);
    s.scene_brightness=15;
    for(unsigned i=0;i<256*224;i++)native_field[i]=0xff556677;
    DoomRendererRememberHud((uint8_t *)native_field);CHECK(s.menu_hud_valid);
    memset(native_field,0,256*224*4);
    native_field[180*256+128]=0xffabcdef;
    DoomRendererRememberHud((uint8_t *)native_field);CHECK(s.menu_hud[20]==0xff556677);
    free(native_field);
    Snes machine={0};uint8_t menu_ram[64]={0};machine.ram=menu_ram;g_snes=&machine;
    WriteWord(menu_ram,0x2d,8);WriteWord(menu_ram,0x2f,8);
    s.field=s.captured_field+240;
    CHECK(NativeMenu() && Gameplay(ppu));
    s.weapon_tile_count=1;s.weapon_palette_mask=1;
    s.weapon_tiles[0]=(DoomWeaponTile){.x=25,.y=kNativeViewY,.palette=0};
    s.weapon_tiles[0].pixels[0]=1;
    s.menu_weapon_count=1;s.menu_weapon_palette_mask=1;
    s.menu_weapon_tiles[0]=s.weapon_tiles[0];
    s.weapon_tile_count=0;s.weapon_palette_mask=0; /* Menu setup transition. */
    DoomRendererPreparePpu(ppu);
    CHECK(s.weapon_tile_count==1 && s.weapon_palette_mask==1);
    DoomRendererEndSimFrame(0);CHECK(s.weapon_tile_count==1);
    DoomRendererObserveLine(ppu,kNativeViewY+1,NULL);CHECK(s.visible_rows[0]);
    s.weapon_palette[0][1]=0xff654321;
    CHECK(DoomRendererDrawWeapon(ppu,(uint8_t *)output,342*4,342,224,0,true));
    CHECK(output[kNativeViewY*342+43+25]==0xff654321);
    s.menu_text[kNativeViewY*256+10]=0xff123456;
    s.menu_objects[kNativeViewY*256+11]=0xffabcdef;
    DoomRendererDrawMenu((uint8_t *)output,342*4,342,1);
    CHECK(output[kNativeViewY*342+43+10]==0xff123456);
    CHECK(output[kNativeViewY*342+43+11]==0xffabcdef);
    CHECK(output[180*342+43+20]==0xff556677);
    uint32_t *pointer_output=calloc(342*224,4);CHECK(pointer_output);
    test_pointer=true;DoomRendererPreparePpu(ppu);
    ppu->oam[248]=64|(56<<8);s.menu_objects[56*256+64]=0xff123abc;
    DoomRendererDrawMenuPointer((uint8_t *)pointer_output,342*4,342,1);
    CHECK(pointer_output[70*342+143]==0xff123abc);
    CHECK(pointer_output[56*342+107]==0);
    test_pointer=false;free(pointer_output);

    s.scene_brightness=0;DoomRendererDrawMenu((uint8_t *)output,342*4,342,1);
    CHECK(output[180*342+43+20]==0xff000000);
    /* A fresh-process paused snapshot must retain artwork the native menu
     * already removed from its scratch tiles, across the host reset. */
    PauseStream pause_stream={.sli={.func=PauseTransfer}};
    DoomRendererSavePauseState(&pause_stream.sli);
    pause_stream.load=true;pause_stream.position=0;
    CHECK(DoomRendererLoadPauseState(&pause_stream.sli));
    WriteWord(fx.ram,kSectorCount,1);
    DoomRendererReset();DoomRendererConfigure(&fx,true,true,342);
    CHECK(s.has_snapshot && NativeMenu());
    CHECK(s.menu_hud_valid && s.menu_hud[(180-kNativeViewY-DOOM_VIEW_HEIGHT)*256+20]==0xff556677);
    CHECK(s.menu_weapon_count==1 && s.menu_weapon_palette_mask==1);
    CHECK(s.menu_weapon_tiles[0].pixels[0]==1);
    WriteWord(menu_ram,0x2d,0);CHECK(!NativeMenu());g_snes=NULL;
    g_snes=&machine;s.field=s.captured_field;
    ppu->inidisp=7;CHECK(Gameplay(ppu));
    DoomRendererPreparePpu(ppu);DoomRendererObserveLine(ppu,kNativeViewY+1,NULL);
    CHECK(s.visible_rows[0] && s.scene_brightness==7);
    /* The journal restores post-field registers after scanout. The draw
     * still uses the brightness observed on the visible beam. */
    ppu->inidisp=15;CHECK(Gameplay(ppu));
    s.scene_brightness=15;CHECK(!Gameplay(ppu));
    music_busy=true;
    CHECK(!NativeMenu() && Gameplay(ppu));
    CHECK(DoomRendererDrawWeapon(ppu,(uint8_t *)output,342*4,342,224,0,true));
    CHECK(output[kNativeViewY*342+43+25]==0xff654321);
    music_busy=false;g_snes=NULL;
    /* Empty noclip views are valid enhanced output, including an empty
     * central camera and both empty wings. Uncovered pixels never inherit
     * a magnified native frame, and cached world copies respect row masks. */
    s.cached=true;s.widescreen=true;s.geometry_ready=false;
    for(unsigned i=0;i<3;i++)memset(&s.resolution_scenes[i],0,sizeof(s.resolution_scenes[i]));
    memset(s.visible_rows,1,sizeof(s.visible_rows));
    uint32_t *void_image=malloc(684*448*4);CHECK(void_image);
    for(unsigned i=0;i<684*448;i++)void_image[i]=0xff123456;
    CHECK(DoomRendererDrawResolution((uint8_t *)void_image,684*4,342,2));
    CHECK(void_image[46*684+40]==0xff000000 && void_image[46*684+643]==0xff000000);
    CHECK(void_image[45*684+40]==0xff123456 && void_image[46*684+39]==0xff123456);
    CHECK(s.resolution_cache_valid);
    ((uint32_t *)s.resolution_cache)[0]=0xff765432;
    s.resolution_cache_valid=false;s.geometry_ready=false;
    CHECK(DoomRendererDrawResolution((uint8_t *)void_image,684*4,342,2));
    CHECK(void_image[46*684+40]==0xff765432);
    ((uint32_t *)s.resolution_cache)[0]=0xff000000;
    void_image[46*684+40]=0xffabcdef;
    CHECK(DoomRendererDrawResolution((uint8_t *)void_image,684*4,342,2));
    CHECK(void_image[46*684+40]==0xff000000);
    s.visible_rows[0]=false;void_image[46*684+40]=0xffabcdef;
    CHECK(DoomRendererDrawResolution((uint8_t *)void_image,684*4,342,2));
    CHECK(void_image[46*684+40]==0xffabcdef);
    s.horizon_offset=12;
    CHECK(DoomRendererDrawResolution((uint8_t *)void_image,684*4,342,2));
    CHECK(s.resolution_cache_horizon==12);
    s.palettes[1][0]=0xff987654;
    CHECK(DoomRendererDrawResolution((uint8_t *)void_image,684*4,342,2));
    CHECK(s.resolution_cache_palettes[1][0]==0xff987654);
    free(void_image);DoomRendererReset();CHECK(!s.resolution_cache);
    /* Original vertical look advances only at native scene capture boundaries. */
    DoomRendererConfigure(&fx,false,false,256);
    DoomRendererSetLook(true,12);DoomRendererConfigure(&fx,false,false,256);
    WriteWord(fx.ram,kAutoMap,0);Capture(&fx,kBsp,NULL);
    CHECK(DoomRendererLookOffset()==12);
    DoomRendererSetLook(true,30);CHECK(DoomRendererLookOffset()==12);
    s.field++;CHECK(DoomRendererLookOffset()==12);
    Capture(&fx,kBsp,NULL);CHECK(DoomRendererLookOffset()==30);
    DoomRendererSetLook(true,0);CHECK(DoomRendererLookOffset()==30);
    Capture(&fx,kBsp,NULL);CHECK(DoomRendererLookOffset()==0);
    DoomRendererConfigure(&fx,false,true,256);DoomRendererSetLook(true,-20);
    CHECK(DoomRendererLookOffset()==-20);
    DoomRendererConfigure(&fx,false,false,256);CHECK(DoomRendererLookOffset()==0);
    Capture(&fx,kBsp,NULL);CHECK(DoomRendererLookOffset()==-20);
    DoomRendererSetLook(false,20);CHECK(DoomRendererLookOffset()==0);
    /* Delayed worker publication must not rebase the next native interval
     * behind an in-flight camera. Exercise both turn directions and wrap. */
    for (unsigned fast = 0; fast <= 1; fast++)
    for (int direction = -1; direction <= 1; direction += 2) {
        DoomRendererReset();
        DoomRendererSetResolution(1);
        DoomRendererConfigure(&fx, false, true, 256);
        SetCamera(&fx, 0, 0xff00, 0);
        Capture(&fx, kBsp, NULL);
        s.async_timeline = true; /* Standalone fixture has no SDL worker. */
        for (unsigned step = 1; step <= 12; step++) {
            const Camera endpoint = s.current;
            WriteWord(s.ram, kSectorData + 2, step * 10);
            memcpy(s.presented_ram, s.ram, fx.ram_size);
            WriteWord(s.presented_ram, kSectorData + 2, 1);
            s.has_presented = true;
            s.cached_camera = endpoint;
            s.cached_camera.x -= direction * (fast ? 40 : 1);
            s.cached_camera.angle -= direction * 128;
            s.field += 2 + step % 5;
            SetCamera(&fx, direction * (int)step * (fast ? 100 : 2),
                      (uint16_t)(0xff00 + direction * (int)step * (fast ? 256 : 64)), 0);
            Capture(&fx, kBsp, NULL);
            CHECK(s.has_previous);
            CHECK(s.previous.x == endpoint.x && s.previous.angle == endpoint.angle);
            CHECK(ReadWord(s.previous_ram, kSectorData + 2) == step * 10);
            const int late_worker_x = endpoint.x - direction * (fast ? 20 : 1);
            CHECK(direction * (InterpolateCoordinate(s.previous.x, s.current.x, 0) - late_worker_x) >= 0);
            CHECK(direction * (int16_t)(DoomInterpolateAngle(s.previous.angle, s.current.angle, 0) -
                                       (uint16_t)(endpoint.angle - direction * 64)) >= 0);
        }
    }
    /* Every completed multiplayer tick reaches presentation independently
     * of retail's slower strip loop. A late native hook must not rewind it.
     * Both 4:3 and widescreen use the same immutable native BSP snapshot. */
    for(unsigned wide=0;wide<2;wide++) {
        DoomRendererReset();DoomRendererSetResolution(1);
        DoomRendererConfigure(&fx,wide,true,wide?342:256);
        SuperFx view=fx;view.ram=malloc(fx.ram_size);CHECK(view.ram);
        memcpy(view.ram,fx.ram,fx.ram_size);WriteWord(view.ram,kAutoMap,0);
        for(unsigned tick=0;tick<12;tick++) {
            s.field=tick*3;SetCamera(&view,tick*8,tick*128,0);
            uint8_t immutable[65536];memcpy(immutable,view.ram,65536);
            DoomRendererSetMatchView(&view);
            CHECK(!memcmp(immutable,view.ram,65536));
            CHECK(s.current.x==(int)tick*8 && s.current.angle==tick*128);
            CHECK(s.snapshot.r[15].data==kBsp && (s.snapshot.sfr&kGsuGo));
            if(tick)CHECK(s.has_previous && s.interval==3);
            uint64_t generation=s.generation;
            SetCamera(&fx,0,0,0);Capture(&fx,kBsp,NULL);
            CHECK(s.generation==generation && s.current.x==(int)tick*8);
        }
        /* Local map state can lead the authoritative multiplayer view.
         * Fresh world ticks must not replace its snapshot with a 3D one
         * while the local map remains open. */
        DoomRendererSetTransparentMap(true);s.field+=3;
        WriteWord(fx.ram,kAutoMap,1);Capture(&fx,kBsp,NULL);
        CHECK(s.snapshot_map);uint64_t map_generation=s.generation;
        s.field+=3;DoomRendererSetMatchView(&view);
        CHECK(s.snapshot_map && s.generation==map_generation);
        WriteWord(fx.ram,kAutoMap,0);s.field+=3;
        DoomRendererSetMatchView(&view);CHECK(!s.snapshot_map);
        DoomRendererSetMatchView(NULL);s.field+=3;Capture(&fx,kBsp,NULL);
        CHECK(!s.match_view && s.current.x==0);free(view.ram);
    }
    /* The crosshair uses no camera replay and never edits authentic RAM. */
    Snes *old_machine=g_snes;g_snes=NULL;
    s.fx=&fx;s.supported=true;s.overlay_ppu=ppu;s.scene_brightness=15;
    s.has_presented=false;s.horizon_offset=0;s.widescreen=false;
    WriteWord(fx.ram,kAutoMap,0);WriteWord(fx.ram,0xda,0);
    memset(output,0,342*224*4);
    DoomRendererDrawCrosshair((uint8_t*)output,342*4,342,224);
    CHECK(output[95*342+171]==0xff00ff00);
    WriteWord(fx.ram,0xda,0x1000);memset(fx.ram+0x1000,0,26);
    WriteWord(fx.ram,0x1000,128);WriteWord(fx.ram,0x1004,0x2000);
    WriteWord(fx.ram,0x1006,10);WriteWord(fx.ram,0x1008,(unsigned)-20);
    WriteWord(fx.ram,0x100a,100);WriteWord(fx.ram,0x100c,58);
    fx.ram[0x100e]=56;fx.ram[0x1014]=1;fx.ram[0x2004]=0xe0;fx.ram[0x2005]=6;
    WriteWord(fx.ram,0x1dc,2);
    uint8_t native_objects[26];memcpy(native_objects,fx.ram+0x1000,26);
    memset(output,0,342*224*4);uint64_t replays=s.stats.camera_passes;
    DoomRendererDrawCrosshair((uint8_t*)output,342*4,342,224);
    CHECK(output[87*342+(unsigned)lround(171+10*DOOM_FOCAL/128)]==0xffff0000);
    CHECK(!memcmp(native_objects,fx.ram+0x1000,26) && replays==s.stats.camera_passes);
    WriteWord(fx.ram,kAutoMap,1);memset(output,0,342*224*4);
    DoomRendererDrawCrosshair((uint8_t*)output,342*4,342,224);
    for(unsigned i=0;i<342*224;i++)CHECK(output[i]==0);
    g_snes=old_machine;
    if(argc==3&&!benchmark_look){
        uint8_t *original=fx.rom,*custom=malloc(0x200000);FILE *input=fopen(argv[2],"rb");CHECK(input&&custom);CHECK(fread(custom,1,0x200000,input)==0x200000);fclose(input);
        CHECK(!DoomEditorRomAutomapOverlay(original,fx.rom_size)&&DoomEditorRomAutomapOverlay(custom,fx.rom_size));
        DoomRendererSetTransparentMap(false);fx.rom=custom;DoomRendererConfigure(&fx,false,false,256);CHECK(s.native_overlay&&s.transparent_map&&!s.transparent_map_requested);WriteWord(fx.ram,kAutoMap,1);CHECK(WeaponGameplay(ppu));
        DoomRendererSetTransparentMap(false);CHECK(s.transparent_map);DoomRendererSetTransparentMap(true);DoomRendererSetTransparentMap(false);CHECK(s.transparent_map);
        custom[0x6a64]=0xf0;custom[0x6a65]=custom[0x6a66]=0;custom[0x69e9+115]=80;DoomRendererReset();DoomRendererConfigure(&fx,false,false,256);CHECK(s.map_background==80&&!s.map_rotates);CaptureMapBegin(&fx,kMapA,NULL);CHECK(s.map_pending.has_background&&s.map_pending.background==80&&s.map_pending.pose.angle==0);
        fx.rom=original;DoomRendererConfigure(&fx,false,false,256);CHECK(!s.native_overlay&&!s.transparent_map&&s.map_background==129&&s.map_rotates);CHECK(!WeaponGameplay(ppu));
        DoomRendererSetTransparentMap(true);CHECK(s.transparent_map);DoomRendererSetTransparentMap(false);CHECK(!s.transparent_map);
        custom[0x481c]^=0x80;CHECK(!DoomEditorRomAutomapOverlay(custom,fx.rom_size));free(custom);
        puts("PASS native-ROM overlay preference, host toggle, cartridge replacement and malformed-ROM rejection.");
    }
    DoomRendererConfigure(NULL, false, false, 256);
    free(output); free(ppu); free(fx.ram); free(fx.rom);
    puts("Doom renderer state tests passed");
    return 0;
}
