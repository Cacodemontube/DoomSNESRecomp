/* Replay a captured failing presentation camera against the real GSU core.
 * Compile with superfx.c; arguments are a user-owned ROM and a same-build
 * DOOM_RENDER_FAILURE_DUMP fixture. Every pass must finish at its expected
 * build/draw STOP and preserve the captured core and RAM byte-for-byte. */
#ifndef DOOM_REPLAY_PARALLEL
#define DOOM_RENDERER_SYNCHRONOUS 1
#endif
#include "../src/doom_renderer.c"
int DoomMusicBusy(void) { return 0; }
int DoomNativeMenuActive(void) { return 0; }
int DoomInputMenuPointer(double *x,double *y) { (void)x;(void)y;return 0; }
void PpuClearOverlayCaptures(Ppu *ppu) { (void)ppu; }
#include "../src/doom_sky.h"

#include <stdio.h>
#include <time.h>

Snes *g_snes;
#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "Check failed: %s, line %u\n", #condition, __LINE__); \
        exit(1); \
    } \
} while (0)

#ifdef DOOM_SINGLE_VIEW_PROBE
#include "doom_single_view_probe.inc"
#endif

#ifndef DOOM_RENDERER_SYNCHRONOUS
typedef struct FrozenJobTest {
    RenderJob job;
    DoomSemaphore *release;
} FrozenJobTest;

static int RunFrozenJobTest(void *opaque)
{
    FrozenJobTest *test=opaque;
    DoomWaitSemaphore(test->release);
    ExecuteRenderJob(&test->job);
    return 0;
}

static void CheckFrozenTriplet(Camera camera,double fraction)
{
    const unsigned size=s.snapshot.ram_size,rom_size=s.snapshot.rom_size;
    uint8_t *ram=malloc(size),*previous=malloc(size),*rom=malloc(rom_size);
    uint8_t *reference_ram=malloc(3*size),*worker_ram=malloc(3*size);
    AsyncPicture *reference=calloc(3,sizeof(*reference));
    AsyncPicture *actual=calloc(3,sizeof(*actual));
    DoomSemaphore *release=SDL_CreateSemaphore(0);
    CHECK(ram && previous && rom && reference_ram && worker_ram && reference && actual && release);
    memcpy(ram,s.ram,size);memcpy(previous,s.previous_ram,size);
    memcpy(rom,s.snapshot.rom,rom_size);
    s.resolution_scale=2;s.widescreen=true;
    RenderInputs inputs=CurrentRenderInputs();
    inputs.ram=inputs.snapshot.ram=ram;inputs.previous_ram=previous;
    inputs.snapshot.rom=rom;inputs.native_sprites=true;inputs.widescreen=true;
    const int yaws[]={0,-0x2000,0x2000};
    FrozenJobTest tests[3]={0};SDL_Thread *threads[3];uint64_t expected_instructions[3];
    for(unsigned view=0;view<3;view++) {
        RenderJob expected={0};
        expected.inputs=inputs;expected.camera=camera;expected.fraction=fraction;expected.yaw=yaws[view];
        BindAsyncOutputs(&expected,&reference[view],reference_ram+view*size);
        if(view)expected.messages=expected.message_buffer=NULL;
        ExecuteRenderJob(&expected);CHECK(expected.success);
        expected_instructions[view]=expected.instructions;
        tests[view].job=expected;
        tests[view].job.instructions=0;tests[view].job.third=0;tests[view].job.success=false;
        BindAsyncOutputs(&tests[view].job,&actual[view],worker_ram+view*size);
        if(view)tests[view].job.messages=tests[view].job.message_buffer=NULL;
        tests[view].release=release;
        threads[view]=SDL_CreateThread(RunFrozenJobTest,"frozen-view-test",&tests[view]);
        CHECK(threads[view]);
    }
    /* No worker can start until its live counterparts are invalid. Keep
     * changing live RAM and ROM while it runs, as native simulation/mod
     * changes could. Only immutable captured inputs are legal job reads. */
    memset(s.ram,0xa5,size);memset(s.previous_ram,0x5a,size);
    memset((uint8_t *)s.snapshot.rom,0x3c,rom_size);
    for(unsigned view=0;view<3;view++)DoomSignalSemaphore(release);
    for(unsigned step=0;step<16;step++) {
        memset(s.ram,step,size);memset(s.previous_ram,255-step,size);
        SDL_Delay(1);
    }
    for(unsigned view=0;view<3;view++)SDL_WaitThread(threads[view],NULL);
    memcpy(s.ram,ram,size);memcpy(s.previous_ram,previous,size);
    memcpy((uint8_t *)s.snapshot.rom,rom,rom_size);
    for(unsigned view=0;view<3;view++) {
        CHECK(tests[view].job.success);
        CHECK(tests[view].job.instructions==expected_instructions[view]);
        CHECK(!memcmp(reference_ram+view*size,worker_ram+view*size,size));
        CHECK(!memcmp(&reference[view],&actual[view],sizeof(*reference)));
    }
    puts("Frozen triplet: 3 concurrent complete views match serial RAM, pixels and geometry metadata while live RAM/ROM change");
    SDL_DestroySemaphore(release);
    free(ram);free(previous);free(rom);free(reference_ram);free(worker_ram);free(reference);free(actual);
}

static uint64_t PublishedWorldDigest(void)
{
    uint64_t hash=UINT64_C(14695981039346656037);
    const uint8_t *parts[]={s.work_ram,(const uint8_t *)s.resolution_scenes,
        (const uint8_t *)&s.cached_camera};
    const size_t sizes[]={s.snapshot.ram_size,sizeof(s.resolution_scenes),sizeof(s.cached_camera)};
    for(unsigned part=0;part<3;part++)for(size_t i=0;i<sizes[part];i++)
        hash=(hash^parts[part][i])*UINT64_C(1099511628211);
    return hash;
}
static void WarmupTripletTest(Camera camera,double fraction,uint64_t key)
{
    CHECK(RenderViews(camera,fraction,true));
    s.cached=true;s.cached_camera=camera;s.cached_scene_key=key;
    s.cached_generation=s.generation;s.cached_resolution_scene=true;
    memcpy(s.presented_ram,s.work_ram,s.snapshot.ram_size);
    SeedTriplet(camera,key);
    CHECK(triplet_renderer.have_picture);
}
static void CompleteTripletTest(void)
{
    for(unsigned i=0;i<3;i++) {
        TripletWorker *worker=&triplet_renderer.workers[i];
        if(!worker->completed)DoomWaitSemaphore(worker->done);
        worker->completed=true;
    }
    /* White-box lifecycle tests control result eligibility independently
     * of slow test machines. Runtime freshness is measured in gameplay. */
    triplet_renderer.started=TripletNow();
}
static void CheckTripletLifecycle(Camera camera,double fraction)
{
    CHECK(TripletRequested());
    s.resolution_scale=2;s.widescreen=s.interpolation=true;s.generation=10;
    s.presented_ram=malloc(s.snapshot.ram_size);CHECK(s.presented_ram);
    uint64_t key=SceneKey(fraction);
    CHECK(!RenderTriplet(camera,fraction,key));
    CHECK(triplet_renderer.ready && triplet_renderer.verify && !triplet_renderer.busy);
    WarmupTripletTest(camera,fraction,key);
    uint64_t accepted=s.stats.async_accepted,before=PublishedWorldDigest();
    Camera moved=camera;moved.x+=8;moved.angle+=64;
    DoomSemaphore *gate=SDL_CreateSemaphore(0);CHECK(gate);
    triplet_renderer.workers[2].test_gate=gate;
    CHECK(RenderTriplet(moved,fraction,key+1) && triplet_renderer.busy);
    for(unsigned i=0;i<2;i++) {
        DoomWaitSemaphore(triplet_renderer.workers[i].done);
        triplet_renderer.workers[i].completed=true;
    }
    triplet_renderer.started=TripletNow();
    CHECK(RenderTriplet(moved,fraction,key+1));
    CHECK(s.stats.async_accepted==accepted && PublishedWorldDigest()==before);
    DoomSignalSemaphore(gate);CompleteTripletTest();
    CHECK(RenderTriplet(moved,fraction,key+1));
    CHECK(!triplet_renderer.busy && s.stats.async_accepted==accepted+1);
    CHECK(!memcmp(&s.cached_camera,&moved,sizeof(moved)) && s.cached_generation==10);
    for(unsigned i=0;i<3;i++)CHECK(TripletScenesEqual(&s.resolution_scenes[i],&triplet_renderer.workers[i].output->scene));
    CHECK(!memcmp(s.work_ram,triplet_renderer.workers[0].work,s.snapshot.ram_size));
    triplet_renderer.workers[2].test_gate=NULL;SDL_DestroySemaphore(gate);

    /* An invalidated level/generation must never replace a newer warmup. */
    accepted=s.stats.async_accepted;before=PublishedWorldDigest();
    moved.y+=8;CHECK(RenderTriplet(moved,fraction,key+2) && triplet_renderer.busy);
    InvalidateTripletPicture();s.generation+=2;CompleteTripletTest();
    uint64_t stale=s.stats.async_stale;
    CHECK(!RenderTriplet(moved,fraction,key+2));
    CHECK(s.stats.async_accepted==accepted && s.stats.async_stale==stale+1);
    CHECK(PublishedWorldDigest()==before);
    WarmupTripletTest(moved,fraction,key+2);

    /* Stop must release a worker held before execution, and free only
     * after joining all owners of its captured inputs. */
    gate=SDL_CreateSemaphore(0);CHECK(gate);
    triplet_renderer.workers[2].test_gate=gate;
    moved.angle+=64;CHECK(RenderTriplet(moved,fraction,key+3) && triplet_renderer.busy);
    StopTripletRenderer();SDL_DestroySemaphore(gate);
    CHECK(!triplet_renderer.ready && !triplet_renderer.busy && !triplet_renderer.rom);

    /* Partial thread creation also has to join already-created workers. */
    triplet_test_fail_worker=2;
    CHECK(!EnsureTripletRenderer() && triplet_renderer.unavailable);
    for(unsigned i=0;i<3;i++)CHECK(!triplet_renderer.workers[i].thread);
    triplet_test_fail_worker=-1;StopTripletRenderer();

    CHECK(EnsureTripletRenderer());WarmupTripletTest(moved,fraction,key+3);
    gate=SDL_CreateSemaphore(0);CHECK(gate);
    triplet_renderer.workers[2].test_gate=gate;
    moved.angle+=64;CHECK(RenderTriplet(moved,fraction,key+4));
    triplet_renderer.started=TripletNow()-1;
    CHECK(!RenderTriplet(moved,fraction,key+4));
    CHECK(!TripletRequested() && !triplet_renderer.busy && !triplet_renderer.ready);
    SDL_DestroySemaphore(gate);triplet_retry_at=0;

    /* A verification failure must reject the entire triplet before any
     * center/side scene is copied into visible host state. */
    CHECK(EnsureTripletRenderer());WarmupTripletTest(moved,fraction,key+4);
    moved.angle+=64;CHECK(RenderTriplet(moved,fraction,key+5));CompleteTripletTest();
    before=PublishedWorldDigest();accepted=s.stats.async_accepted;
    triplet_renderer.workers[1].output->pixels[0]^=1;
    uint64_t mismatches=s.stats.async_mismatches;
    CHECK(!RenderTriplet(moved,fraction,key+5));
    CHECK(s.stats.async_mismatches==mismatches+1 && s.stats.async_accepted==accepted);
    CHECK(PublishedWorldDigest()==before && !TripletRequested());
    StopTripletRenderer();StopWorkers();
    free(s.side_ram[0]);free(s.side_ram[1]);s.side_ram[0]=s.side_ram[1]=NULL;
    free(s.presented_ram);s.presented_ram=NULL;
    puts("Triplet lifecycle: warmup, atomic 3-view publication, epoch rejection, gated shutdown, partial creation, timeout and mismatch rejection passed");
}
static void CheckTripletLead(void)
{
    CHECK(TripletRequested());
    const char *enabled=getenv("DOOM_TRIPLET_LEAD");CHECK(enabled && !strcmp(enabled,"1"));
    s.resolution_scale=2;s.widescreen=s.interpolation=s.has_previous=true;
    s.current=ReadCamera(s.ram);s.previous=ReadCamera(s.previous_ram);s.interval=6;s.generation=50;
    s.presented_ram=malloc(s.snapshot.ram_size);CHECK(s.presented_ram);
    const double bases[]={0.2,0.95,0.1};
    for(unsigned test=0;test<3;test++) {
        CHECK(EnsureTripletRenderer() && triplet_renderer.verify);
        Camera desired=s.previous;
        double base=bases[test];
        desired.x=InterpolateCoordinate(s.previous.x,s.current.x,base);
        desired.y=InterpolateCoordinate(s.previous.y,s.current.y,base);
        desired.z=InterpolateCoordinate(s.previous.z,s.current.z,base);
        desired.angle=DoomInterpolateAngle(s.previous.angle,s.current.angle,base)&0xffc0;
        WarmupTripletTest(desired,base,SceneKey(base));
        triplet_renderer.latency_estimate=0.025;
        s.generation++;
        if(test==2) {
            triplet_renderer.generation=s.generation;
            triplet_renderer.last_fraction=0.8;
        }
        CHECK(RenderTriplet(desired,base,SceneKey(base)) && triplet_renderer.busy);
        double selected=triplet_renderer.workers[0].job.fraction;
        CHECK(selected>=base && selected<=1 && triplet_renderer.job_lead_ms>0);
        if(test==1)CHECK(selected==1);
        if(test==2)CHECK(selected>=0.8);
        for(unsigned view=1;view<3;view++) {
            CHECK(triplet_renderer.workers[view].job.fraction==selected);
            CHECK(!memcmp(&triplet_renderer.workers[0].job.camera,
                &triplet_renderer.workers[view].job.camera,sizeof(Camera)));
        }
        Camera requested=triplet_renderer.workers[0].job.camera;
        uint64_t accepted=s.stats.async_accepted,verified=s.stats.async_verified;
        CompleteTripletTest();CHECK(RenderTriplet(desired,base,SceneKey(base)));
        CHECK(s.stats.async_accepted==accepted+1 && s.stats.async_verified==verified+3);
        CHECK(!memcmp(&s.cached_camera,&requested,sizeof(requested)));
        StopTripletRenderer();
    }
    StopWorkers();free(s.side_ram[0]);free(s.side_ram[1]);s.side_ram[0]=s.side_ram[1]=NULL;
    free(s.presented_ram);s.presented_ram=NULL;
    puts("Triplet lead: 9 complete views match serial output; shared bounded fractions, endpoint clamping and monotonic same-generation requests passed");
}
#endif

bool PpuBindOverlaySurface(Ppu *ppu, PpuOverlaySource source,
                           uint8_t *pixels, size_t pitch)
{
    (void)ppu; (void)source; (void)pixels; (void)pitch;
    return true;
}
bool PpuSetOverlayCapture(Ppu *ppu, PpuOverlaySource source,
                          int x, int y, int width, int height, uint8_t flags)
{
    (void)ppu; (void)source; (void)x; (void)y;
    (void)width; (void)height; (void)flags;
    return true;
}
bool PpuSetOverlayOamRange(Ppu *ppu, uint8_t first, uint8_t count)
{
    (void)ppu; (void)first; (void)count;
    return true;
}

typedef struct SkyLoopResult {
    unsigned calls, mask;
} SkyLoopResult;

static void FinishSkyRow(SuperFx *fx, uint32_t pc, void *context)
{
    (void)pc;
    SkyLoopResult *row = context;
    row->calls++;
    row->mask = superfx_reg(fx, 5);
    /* E3B8 follows LOOP and its second-PLOT delay slot. The original DrawA
     * epilogue flushes the pixel cache, then stops at E528. */
    superfx_hook_redirect(fx, 0xe520);
}

static void CheckNativeSkyLoop(void)
{
    /* This oracle executes the retail sky instructions, not a second copy of
     * the host address formula. Cover every row (including the Y>=128 column
     * borrow), both actual R5 texture masks, odd horizontal pan phases, and
     * pairs at negative/world coordinates beyond the native viewport. */
    static const uint16_t angles[] = {0, 0x0040, 0xffc0, 0x4000};
    static const int world_starts[] = {-72, 0, 72, 144, 216};
    uint8_t *ram = malloc(s.snapshot.ram_size);
    uint8_t *picture = malloc(sizeof(s.pictures[0]));
    CHECK(ram && picture);
    uint64_t pixels = 0;
    for (unsigned sky = 0; sky < 2; sky++) {
        for (unsigned a = 0; a < sizeof(angles) / sizeof(angles[0]); a++) {
            for (unsigned strip = 0; strip < sizeof(world_starts) / sizeof(world_starts[0]); strip++) {
                for (unsigned y = 0; y < DOOM_VIEW_HEIGHT; y++) {
                    SuperFx source = s.snapshot, result;
                    source.pbr = source.rambr = 0;
                    source.scbr = 1;
                    source.scmr = 0x1f; /* native 8bpp, 160-row tile columns */
                    source.por = 1; /* draw index zero as an opaque sky pixel */
                    source.sfr = kGsuGo;
                    source.sreg = source.dreg = 0;
                    source.ramcl = source.romcl = 0;
                    memset(source.pixel, 0, sizeof(source.pixel));
                    memset(source.cache_valid, 0, sizeof(source.cache_valid));
                    superfx_set_reg(&source, 1, 0);
                    superfx_set_reg(&source, 2, (uint16_t)y);
                    superfx_set_reg(&source, 12, 36);
                    RestartPrivateTask(&source, 0xe375);
                    memcpy(ram, s.ram, source.ram_size);
                    WriteWord(ram, kMinPixX, (uint16_t)(world_starts[strip] / 2));
                    WriteWord(ram, kViewAngle, angles[a]);
                    /* Retail E39E/E39F shifts twice: EMNUM bit1 selects SKY2.
                     * Verify the resulting R5 rather than assuming selection. */
                    WriteWord(ram, 0x7a, sky ? 2 : 0);
                    SkyLoopResult row = {0};
                    const SuperFxReplayPcHook hook = {0xe3b8, FinishSkyRow, &row};
                    CHECK(superfx_replay_snapshot_with_hooks(&source, ram, &result, &hook, 1));
                    CHECK(result.pbr == 0 && result.r[15].data == 0xe528);
                    CHECK(row.calls == 1 && row.mask == (sky ? 0xc000u : 0x8000u));
                    DecodeThird(&result, picture, 0);
                    for (unsigned x = 0; x < 72; x++) {
                        const int world_x = world_starts[strip] + (int)x;
                        const unsigned offset = DoomSkyRomOffset(angles[a], world_x, y, sky);
                        const unsigned native = picture[y * DOOM_VIEW_WIDTH + x];
                        if (s.snapshot.rom[offset] != native) {
                            fprintf(stderr, "Sky mismatch sky=%u angle=%04x worldX=%d y=%u "
                                    "ROM=%05x expected=%u native=%u R5=%04x\n",
                                    sky + 1, angles[a], world_x, y, offset,
                                    s.snapshot.rom[offset], native, row.mask);
                            CHECK(s.snapshot.rom[offset] == native);
                        }
                        pixels++;
                    }
                }
            }
        }
    }
    printf("Native sky loop oracle: %llu pixels, 0 differences; SKY1/SKY2, "
           "angles0000/0040/FFC0/4000, worldX-72..287, all144 rows\n",
           (unsigned long long)pixels);
    free(picture);
    free(ram);
}

static void WriteSceneImage(const char *prefix, const char *suffix,
                           const uint32_t *pixels, unsigned width)
{
    char path[1024];
    CHECK(snprintf(path, sizeof(path), "%s%s", prefix, suffix) < (int)sizeof(path));
    FILE *file = fopen(path, "wb");
    CHECK(file);
    CHECK(fprintf(file, "P6\n%u 224\n255\n", width) > 0);
    for (unsigned p = 0; p < width * 224; p++) {
        const uint8_t rgb[] = {(uint8_t)(pixels[p] >> 16),
            (uint8_t)(pixels[p] >> 8), (uint8_t)pixels[p]};
        CHECK(fwrite(rgb, 1, 3, file) == 3);
    }
    CHECK(fclose(file) == 0);
}

static void ExportSkyScene(Camera camera, const char *cgram_path,
                           const char *prefix)
{
    const unsigned width = 682, center_x = width / 2 - DOOM_VIEW_WIDTH / 2;
    uint8_t cgram[512];
    FILE *file = fopen(cgram_path, "rb");
    CHECK(file && fread(cgram, 1, sizeof(cgram), file) == sizeof(cgram));
    CHECK(fgetc(file) == EOF && fclose(file) == 0);
    /* This diagnostic uses the captured, undamaged E1M1 CGRAM at native
     * brightness15 with no fixed-color adjustment. Every source/expected
     * pixel shares this palette; no ROM imagery is embedded in the test. */
    for (unsigned y = 0; y < DOOM_VIEW_HEIGHT; y++) {
        s.visible_rows[y] = true;
        for (unsigned i = 0; i < 256; i++) {
            const unsigned color = ReadWord(cgram, i * 2);
            uint32_t rgb = 0xff000000u;
            for (unsigned c = 0; c < 3; c++) {
                const unsigned value = (color >> (c * 5)) & 31;
                rgb |= ((value << 3) | (value >> 2)) << (16 - c * 8);
            }
            s.palettes[y][i] = rgb;
        }
    }
    s.interpolation = false;
    RenderJob native = {0};
    native.camera = camera; native.fraction = 1;
    native.picture = s.pictures[0]; native.ram = s.work_ram;
    PrepareRenderJob(&native);
    native.floors = s.floors[0]; native.floor_used = s.floor_used[0];
    ExecuteRenderJob(&native);
    CHECK(native.success);
    uint32_t *expected_center = calloc(width * 224, sizeof(uint32_t));
    uint32_t *present = calloc(width * 224, sizeof(uint32_t));
    uint32_t *oracle = calloc(width * 224, sizeof(uint32_t));
    uint32_t *mask = calloc(width * 224, sizeof(uint32_t));
    CHECK(expected_center && present && oracle && mask);
    for (unsigned y = 0; y < DOOM_VIEW_HEIGHT; y++)
        for (unsigned x = 0; x < DOOM_VIEW_WIDTH; x++)
            expected_center[(y + kNativeViewY) * width + center_x + x] =
                s.palettes[y][s.pictures[0][y * DOOM_VIEW_WIDTH + x]];
    s.fx = &s.snapshot;
    s.has_snapshot = s.supported = s.widescreen = true;
    s.current = camera;
    s.presented_ram = malloc(s.snapshot.ram_size);
    CHECK(s.presented_ram);
    Ppu ppu = {0};
    CHECK(DoomRendererDraw(&ppu, (uint8_t *)present, width * 4, width, 224, 0));
    unsigned sky_pixels[2] = {0};
    for (unsigned y = 0; y < DOOM_VIEW_HEIGHT; y++) {
        for (unsigned x = kNativeViewX; x < width - kNativeViewX; x++) {
            const unsigned picture = s.map_picture[x];
            const unsigned offset = s.map_y[y][x] * DOOM_VIEW_WIDTH + s.map_x[x];
            const unsigned surface = s.floors[picture][offset];
            if (surface != kDoomSky1Surface && surface != kDoomSky2Surface) continue;
            const unsigned position = (y + kNativeViewY) * width + x;
            const unsigned raw = s.snapshot.rom[DoomSkyRomOffset(camera.angle,
                (int)x - (int)center_x, y, surface == kDoomSky2Surface)];
            oracle[position] = s.palettes[y][raw];
            mask[position] = 0xffffffffu;
            sky_pixels[picture != 0]++;
        }
    }
    for (unsigned y = 0; y < DOOM_VIEW_HEIGHT; y++) {
        const unsigned offset = (y + kNativeViewY) * width + center_x;
        CHECK(memcmp(expected_center + offset, present + offset,
                     DOOM_VIEW_WIDTH * sizeof(uint32_t)) == 0);
    }
    WriteSceneImage(prefix, ".ppm", present, width);
    WriteSceneImage(prefix, ".native.ppm", expected_center, width);
    WriteSceneImage(prefix, ".sky-oracle.ppm", oracle, width);
    WriteSceneImage(prefix, ".sky-mask.ppm", mask, width);
    printf("Private sky scene %d,%d,%d,%04x: native sky=%u side sky=%u pixels; "
           "native center unchanged; output=%s.ppm\n", camera.x, camera.y,
           camera.z, camera.angle, sky_pixels[0], sky_pixels[1], prefix);
    StopWorkers();
    free(s.presented_ram);
    s.presented_ram = NULL;
    free(expected_center); free(present); free(oracle); free(mask);
}

int main(int argc, char **argv)
{
    bool single_view_probe=false;
#ifdef DOOM_SINGLE_VIEW_PROBE
    single_view_probe=argc==4 && !strcmp(argv[3],"--single-view-geometry");
#endif
    CHECK(single_view_probe || argc == 3 || (argc == 4 && (!strcmp(argv[3], "--benchmark") || !strcmp(argv[3], "--projectiles") || !strcmp(argv[3], "--sweep") || !strcmp(argv[3], "--isolation") || !strcmp(argv[3], "--triplet") || !strcmp(argv[3], "--triplet-lead"))) ||
          (argc == 10 && strcmp(argv[3], "--sky-scene") == 0));
    FILE *fixture = fopen(argv[2], "rb");
    CHECK(fixture);
    char magic[8];
    uint32_t size;
    CHECK(fread(magic, 1, 8, fixture) == 8);
    CHECK(memcmp(magic, "DOOMRPL1", 8) == 0);
    CHECK(fread(&size, sizeof(size), 1, fixture) == 1);
    CHECK(size == sizeof(SuperFx));
    CHECK(fread(&s.snapshot, sizeof(s.snapshot), 1, fixture) == 1);
    const unsigned ram_size = s.snapshot.ram_size;
    CHECK(ram_size >= 0x10000 && ram_size <= 0x20000);
    CHECK(s.snapshot.rom_size == 0x200000);
    s.ram = malloc(ram_size);
    s.previous_ram = malloc(ram_size);
    s.work_ram = malloc(ram_size);
    s.snapshot.rom = malloc(s.snapshot.rom_size);
    CHECK(s.ram && s.previous_ram && s.work_ram && s.snapshot.rom);
    CHECK(fread(s.ram, 1, ram_size, fixture) == ram_size);
    CHECK(fread(s.previous_ram, 1, ram_size, fixture) == ram_size);
    Camera camera;
    double fraction;
    int yaw;
    CHECK(fread(&camera, sizeof(camera), 1, fixture) == 1);
    CHECK(fread(&fraction, sizeof(fraction), 1, fixture) == 1);
    CHECK(fread(&yaw, sizeof(yaw), 1, fixture) == 1);
    CHECK(fread(&s.has_previous, sizeof(s.has_previous), 1, fixture) == 1);
    fclose(fixture);
    FILE *rom = fopen(argv[1], "rb");
    CHECK(rom);
    CHECK(fread(s.snapshot.rom, 1, s.snapshot.rom_size, rom) == s.snapshot.rom_size);
    fclose(rom);
    s.snapshot.ram = s.ram;
    s.snapshot.pc_hooks = NULL;
    s.snapshot.pc_hook_count = s.snapshot.pc_hook_cap = 0;
    s.snapshot.presentation = NULL;
    s.snapshot.ws_pixels = s.snapshot.ws_valid = NULL;
    s.snapshot.ws_present_pixels = s.snapshot.ws_present_valid = NULL;
    s.snapshot.ws_task_state = NULL;
    s.snapshot.ws_task_ram = NULL;
    s.interpolation = true;
    const SuperFx original = s.snapshot;
    uint8_t *original_ram = malloc(ram_size);
    uint8_t *original_previous = malloc(ram_size);
    CHECK(original_ram && original_previous);
    memcpy(original_ram, s.ram, ram_size);
    memcpy(original_previous, s.previous_ram, ram_size);
#ifdef DOOM_SINGLE_VIEW_PROBE
    if(single_view_probe) {
        const char *wad=getenv("DOOM_SINGLE_VIEW_ROTATIONS_WAD");
        if(wad) {
            const char *directory=getenv("DOOM_SINGLE_VIEW_ROTATIONS_DIR");char error[512];
            CHECK(directory);
            if(!DoomRotationsImport(wad,directory,error,sizeof(error))) {
                fprintf(stderr,"Rotation fixture import: %s\n",error);CHECK(false);
            }
            CHECK(DoomRotationsEnabled());
            puts("Single-view oracle: imported enemy rotations enabled");
        }
        CheckSingleViewGeometry(camera,fraction);
        CHECK(!memcmp(&original,&s.snapshot,sizeof(original)));
        CHECK(!memcmp(original_ram,s.ram,ram_size));CHECK(!memcmp(original_previous,s.previous_ram,ram_size));
        free(original_ram);free(original_previous);free(s.ram);free(s.previous_ram);
        free(s.work_ram);free(s.snapshot.rom);return 0;
    }
#endif
    if(argc==4 && (!strcmp(argv[3],"--triplet") || !strcmp(argv[3],"--triplet-lead"))) {
#ifndef DOOM_RENDERER_SYNCHRONOUS
        if(!strcmp(argv[3],"--triplet"))CheckTripletLifecycle(camera,fraction);
        else CheckTripletLead();
        CHECK(!memcmp(&original,&s.snapshot,sizeof(original)));
        CHECK(!memcmp(original_ram,s.ram,ram_size));
        CHECK(!memcmp(original_previous,s.previous_ram,ram_size));
        free(original_ram);free(original_previous);free(s.ram);free(s.previous_ram);
        free(s.work_ram);free(s.snapshot.rom);return 0;
#else
        CHECK(false);
#endif
    }
    if(argc==4 && !strcmp(argv[3],"--isolation")) {
#ifndef DOOM_RENDERER_SYNCHRONOUS
        for(unsigned phase=0;phase<4;phase++) {
            Camera pose=camera;pose.angle=(uint16_t)(camera.angle+phase*0x4000);
            CheckFrozenTriplet(pose,phase/4.0);
        }
        CHECK(!memcmp(&original,&s.snapshot,sizeof(original)));
        CHECK(!memcmp(original_ram,s.ram,ram_size));
        CHECK(!memcmp(original_previous,s.previous_ram,ram_size));
        free(original_ram);free(original_previous);free(s.ram);free(s.previous_ram);
        free(s.work_ram);free(s.snapshot.rom);return 0;
#else
        CHECK(false);
#endif
    }
    if(argc==4 && !strcmp(argv[3],"--projectiles")) {
        /* Put a test projectile through a real map-sector boundary, then run
         * every native private BUILD/MISC stage at eight presented poses. */
        int ax=0,ay=0,bx=0,by=0;unsigned sa=0,sb=0;bool found=false;
        for(int dy=-128;dy<=128 && !found;dy+=16)
        for(int dx=-128;dx<=128 && !found;dx+=16)
        for(unsigned direction=0;direction<2 && !found;direction++) {
            int x=camera.x+dx,y=camera.y+dy,x2=x+(direction?0:16),y2=y+(direction?16:0);
            double angle=camera.angle*(2*3.14159265358979323846/65536);
            if(dx*cos(angle)+dy*sin(angle)<24 ||
               (x2-camera.x)*cos(angle)+(y2-camera.y)*sin(angle)<24)continue;
            unsigned a,b;
            if(!PresentationPointSector(s.ram,s.snapshot.rom,s.snapshot.rom_size,x,y,&a) ||
               !PresentationPointSector(s.ram,s.snapshot.rom,s.snapshot.rom_size,x2,y2,&b) || a==b)continue;
            int floor_a=(int16_t)ReadWord(s.ram,kSectorData+a*kSectorSize+2);
            int floor_b=(int16_t)ReadWord(s.ram,kSectorData+b*kSectorSize+2);
            int ceil_a=(int16_t)ReadWord(s.ram,kSectorData+a*kSectorSize+4);
            int ceil_b=(int16_t)ReadWord(s.ram,kSectorData+b*kSectorSize+4);
            if(camera.z<floor_a || camera.z<floor_b || camera.z>=ceil_a || camera.z>=ceil_b)continue;
            ax=x;ay=y;bx=x2;by=y2;sa=a;sb=b;found=true;
        }
        CHECK(found);
        unsigned object=0,body=0;
        for(unsigned i=1;i<kMaxObjects;i++) {
            unsigned p=kObjects+i*kObjectSize;
            if(ReadWord(s.ram,p)==65535 && ReadWord(s.previous_ram,p)==65535 && !object)object=p;
            if(ReadWord(s.ram,p)!=65535 && !body)body=p;
        }
        CHECK(object && body);
        uint8_t seed[kObjectSize];memcpy(seed,s.ram+body,sizeof(seed));
        for(unsigned endpoint=0;endpoint<2;endpoint++) {
            uint8_t *ram=endpoint?s.ram:s.previous_ram;unsigned sector=endpoint?sb:sa;
            unsigned head=kSectorData+sector*kSectorSize+12,first=ReadWord(ram,head);
            memcpy(ram+object,seed,sizeof(seed));WriteWord(ram,object,first);WriteWord(ram,object+2,0);
            if(first)WriteWord(ram,first+2,object);WriteWord(ram,head,object);
            WriteWord(ram,object+6,0);WriteWord(ram,object+10,0);
            WriteWord(ram,object+8,endpoint?bx:ax);WriteWord(ram,object+12,endpoint?by:ay);
            WriteWord(ram,object+14,camera.z);ram[object+22]=(uint8_t)sector;ram[object+23]=0;
        }
        s.resolution_scale=2;s.widescreen=s.interpolation=s.has_previous=true;
        const int views[]={0,-0x2000,0x2000};unsigned passes=0,visible=0;
        for(unsigned type=64;type<=68;type++) {
            unsigned visible_before=visible;
            s.ram[object+5]=s.previous_ram[object+5]=(uint8_t)type;
            memcpy(original_ram,s.ram,ram_size);memcpy(original_previous,s.previous_ram,ram_size);
            for(unsigned step=0;step<8;step++)for(unsigned view=0;view<3;view++) {
                double f=step/8.0;int x=ax+(bx-ax)*(int)step/8,y=ay+(by-ay)*(int)step/8;
                unsigned sector;CHECK(PresentationPointSector(s.ram,s.snapshot.rom,s.snapshot.rom_size,x,y,&sector));
                CHECK(RenderCamera(camera,f,views[view],s.pictures[view],true));
                CHECK((int16_t)ReadWord(s.work_ram,object+8)==x && (int16_t)ReadWord(s.work_ram,object+12)==y);
                CHECK(s.work_ram[object+22]==sector);
                for(unsigned sprite=0;sprite<s.resolution_scenes[view].sprite_count;sprite++)
                    visible+=s.resolution_scenes[view].sprites[sprite].identity==object;
                CHECK(!memcmp(original_ram,s.ram,ram_size) && !memcmp(original_previous,s.previous_ram,ram_size));
                passes++;
            }
            CHECK(visible>visible_before);
        }
        CHECK(visible>0);
        printf("Projectile native-map oracle: %u complete views, %u visible sprite captures, all five types, sector %u->%u; interpolated poses and source RAM unchanged\n",passes,visible,sa,sb);
        free(original_ram);free(original_previous);free(s.ram);free(s.previous_ram);free(s.work_ram);free(s.snapshot.rom);
        return 0;
    }
    if(argc==4 && !strcmp(argv[3],"--sweep")) {
        /* Varied valid sector heights, positions and directions exercise
         * more geometry than the single training pose. This remains a
         * captured-map replay test, not the reporter's exact live state. */
        s.resolution_scale=2;s.widescreen=true;
        const int views[]={0,-0x2000,0x2000};
        uint64_t hash=UINT64_C(14695981039346656037);
        unsigned passes=0,positions=0,max_segments=0;
        const clock_t begin=clock();
        for(int dy=-1024;dy<=1024;dy+=512)
        for(int dx=-1024;dx<=1024;dx+=512) {
            unsigned sector;
            int x=camera.x+dx,y=camera.y+dy;
            if(!PresentationPointSector(s.ram,s.snapshot.rom,s.snapshot.rom_size,x,y,&sector))continue;
            int floor=(int16_t)ReadWord(s.ram,kSectorData+sector*kSectorSize+2);
            int ceiling=(int16_t)ReadWord(s.ram,kSectorData+sector*kSectorSize+4);
            if(ceiling-floor<56)continue;
            positions++;
            for(unsigned direction=0;direction<4;direction++) {
                Camera pose={(int16_t)x,(int16_t)y,(int16_t)(floor+42),
                    (uint16_t)(camera.angle+direction*0x4000)};
                unsigned segments=0;
                for(unsigned view=0;view<3;view++) {
                    CHECK(RenderCamera(pose,fraction,views[view],s.pictures[view],true));
                    for(unsigned i=0;i<ram_size;i++)hash=(hash^s.work_ram[i])*UINT64_C(1099511628211);
                    segments+=s.resolution_scenes[view].count;passes++;
                }
                if(segments>max_segments)max_segments=segments;
            }
        }
        CHECK(positions>=8 && passes>=96);
        CHECK(!memcmp(&original,&s.snapshot,sizeof(original)));
        CHECK(!memcmp(original_ram,s.ram,ram_size));
        CHECK(!memcmp(original_previous,s.previous_ram,ram_size));
        printf("Geometry sweep: %u positions, %u complete views %.3f ms instructions=%llu private_ram=%016llx max_segments=%u\n",
            positions,passes,1000.0*(clock()-begin)/CLOCKS_PER_SEC,
            (unsigned long long)s.stats.replay_instructions,(unsigned long long)hash,max_segments);
        free(original_ram);free(original_previous);free(s.ram);free(s.previous_ram);
        free(s.work_ram);free(s.snapshot.rom);return 0;
    }
    if(argc==4) {
        /* Fixed inputs and serial private views isolate interpreter service
         * from host scheduling, audio waits and interpolation timestamps. */
        s.resolution_scale=2;s.widescreen=true;
        const int views[]={0,-0x2000,0x2000};
        const clock_t begin=clock();
        for(unsigned iteration=0;iteration<200;iteration++)
            for(unsigned view=0;view<3;view++)
                CHECK(RenderCamera(camera,fraction,views[view],s.pictures[view],true));
        unsigned hash=2166136261u;
        for(unsigned i=0;i<ram_size;i++)hash=(hash^s.work_ram[i])*16777619u;
        CHECK(memcmp(&original,&s.snapshot,sizeof(original))==0);
        CHECK(memcmp(original_ram,s.ram,ram_size)==0);
        printf("Fixed-scene benchmark: 600 complete views %.3f ms instructions=%llu private_ram=%08x segments=%u/%u/%u\n",
            1000.0*(clock()-begin)/CLOCKS_PER_SEC,(unsigned long long)s.stats.replay_instructions,
            hash,s.resolution_scenes[0].count,s.resolution_scenes[1].count,s.resolution_scenes[2].count);
        free(original_ram);free(original_previous);free(s.ram);free(s.previous_ram);
        free(s.work_ram);free(s.snapshot.rom);return 0;
    }
    if (argc == 10) {
        Camera scene = {(int16_t)strtol(argv[4], NULL, 0),
            (int16_t)strtol(argv[5], NULL, 0), (int16_t)strtol(argv[6], NULL, 0),
            (uint16_t)strtoul(argv[7], NULL, 0)};
        ExportSkyScene(scene, argv[8], argv[9]);
        CHECK(memcmp(&original, &s.snapshot, sizeof(original)) == 0);
        CHECK(memcmp(original_ram, s.ram, ram_size) == 0);
        CHECK(memcmp(original_previous, s.previous_ram, ram_size) == 0);
        return 0;
    }
    const clock_t start = clock();
    const int yaws[] = {0, -0x2000, 0x2000};
    if (yaw != 0) CHECK(RenderCamera(camera, fraction, yaw, s.pictures[0], false));
    for (unsigned i = 0; i < 3; i++) {
        CHECK(RenderCamera(camera, fraction, yaws[i], s.pictures[i], false));
        CHECK(memcmp(&original, &s.snapshot, sizeof(original)) == 0);
        CHECK(memcmp(original_ram, s.ram, ram_size) == 0);
        CHECK(memcmp(original_previous, s.previous_ram, ram_size) == 0);
        CHECK(ReadWord(s.work_ram, kObjects + 8) == (uint16_t)camera.x);
        CHECK(ReadWord(s.work_ram, kObjects + 12) == (uint16_t)camera.y);
    }
    printf("3 private camera passes completed; native state unchanged. "
        "camera=%d,%d,%d,%04x fraction=%.6f "
        "instructions=%llu milliseconds=%.3f\n", camera.x, camera.y,
        camera.z, camera.angle, fraction,
        (unsigned long long)s.stats.replay_instructions,
        (double)(clock() - start) * 1000 / CLOCKS_PER_SEC);

    /* Record native floor identity without changing its lighting. The host
     * recomputation must reproduce the completed native centre pixel exactly,
     * including the game's alternating adjacent colour maps. */
    uint8_t *native_picture = malloc(sizeof(s.pictures[0]));
    CHECK(native_picture);
    memcpy(native_picture, s.pictures[0], sizeof(s.pictures[0]));
    RenderJob native_floor = {0};
    native_floor.camera = camera; native_floor.fraction = fraction;
    native_floor.picture = s.pictures[0]; native_floor.ram = s.work_ram;
    native_floor.floors = s.floors[0]; native_floor.floor_used = s.floor_used[0];
    PrepareRenderJob(&native_floor);
    ExecuteRenderJob(&native_floor);
    CHECK(native_floor.success);
    CHECK(memcmp(native_picture, s.pictures[0], sizeof(s.pictures[0])) == 0);
    memcpy(s.floor_used[1], s.floor_used[0], sizeof(s.floor_used[0]));
    memset(s.floor_used[2], 0, sizeof(s.floor_used[2]));
    s.cached_camera = camera;
    BuildFloorShading();
    unsigned floor_count = 0, floor_differences = 0;
    unsigned sky_count[2] = {0}, sky_differences = 0;
    for (unsigned y = 0; y < DOOM_VIEW_HEIGHT; y++) {
        for (unsigned x = 0; x < DOOM_VIEW_WIDTH; x++) {
            const unsigned offset = y * DOOM_VIEW_WIDTH + x;
            const unsigned floor = s.floors[0][offset];
            if (!floor) continue;
            if (floor == kDoomSky1Surface || floor == kDoomSky2Surface) {
                const unsigned sky = floor == kDoomSky2Surface;
                const unsigned expected = s.snapshot.rom[
                    DoomSkyRomOffset(camera.angle, (int)x, y, sky)];
                sky_count[sky]++;
                sky_differences += expected != s.pictures[0][offset];
                continue;
            }
            const unsigned sector = (floor - kSectorData) / kSectorSize;
            const unsigned ceiling = (floor - kSectorData) % kSectorSize - 8;
            const unsigned parity = DoomFloorDitherRow(0, (int)x, y);
            const unsigned expected = s.floor_colors[ceiling][sector][y][parity];
            floor_count++;
            if (expected != s.pictures[0][offset]) {
                if (floor_differences < 4)
                    fprintf(stderr, "Floor mismatch x=%u y=%u sector=%u ceiling=%u "
                            "expected=%u native=%u darkness=%u adjust=%u "
                            "colors=%u/%u\n", x, y, sector, ceiling,
                            expected, s.pictures[0][offset],
                            s.work_ram[kSectorData + sector * kSectorSize + 1],
                            s.work_ram[kLightAdjust],
                            s.floor_colors[ceiling][sector][y][0],
                            s.floor_colors[ceiling][sector][y][1]);
                floor_differences++;
            }
        }
    }
    printf("Native floor lighting oracle: %u pixels, %u differences\n",
           floor_count, floor_differences);
    CHECK(floor_count > 0 && floor_differences == 0);
    printf("Native scene sky oracle: SKY1=%u SKY2=%u pixels, %u differences\n",
           sky_count[0], sky_count[1], sky_differences);
    CHECK(sky_differences == 0);
    CheckNativeSkyLoop();
    CHECK(memcmp(&original, &s.snapshot, sizeof(original)) == 0);
    CHECK(memcmp(original_ram, s.ram, ram_size) == 0);
    CHECK(memcmp(original_previous, s.previous_ram, ram_size) == 0);
    free(native_picture);
#ifdef DOOM_REPLAY_PARALLEL
    uint8_t *reference = malloc(sizeof(s.pictures));
    uint16_t *reference_floors = malloc(sizeof(s.floors));
    CHECK(reference && reference_floors);
    memcpy(reference, s.pictures, sizeof(s.pictures));
    memcpy(reference_floors, s.floors, sizeof(s.floors));
    const uint64_t parallel_start = SDL_GetPerformanceCounter();
    CHECK(RenderViews(camera, fraction, true));
    CHECK(s.workers[0].thread && s.workers[1].thread);
    CHECK(s.side_ram[0] != s.side_ram[1] && s.side_ram[0] != s.work_ram &&
          s.side_ram[1] != s.work_ram);
    CHECK(memcmp(reference, s.pictures, sizeof(s.pictures)) == 0);
    CHECK(memcmp(reference_floors, s.floors, sizeof(s.floors)) == 0);
    CHECK(memcmp(&original, &s.snapshot, sizeof(original)) == 0);
    CHECK(memcmp(original_ram, s.ram, ram_size) == 0);
    CHECK(memcmp(original_previous, s.previous_ram, ram_size) == 0);
    printf("Parallel pictures match serial pictures byte-for-byte; "
           "milliseconds=%.3f\n",
           (double)(SDL_GetPerformanceCounter() - parallel_start) * 1000 /
               SDL_GetPerformanceFrequency());
    StopWorkers();
    StopWorkers();
    CHECK(!s.workers[0].thread && !s.workers[1].thread);
    CHECK(RenderViews(camera, fraction, true));
    CHECK(s.workers[0].thread && s.workers[1].thread);
    CHECK(memcmp(reference, s.pictures, sizeof(s.pictures)) == 0);
    CHECK(memcmp(reference_floors, s.floors, sizeof(s.floors)) == 0);
    StopWorkers();
    free(reference);
    free(reference_floors);
    free(s.side_ram[0]); free(s.side_ram[1]);
#endif
    free(original_ram); free(original_previous);
    free(s.ram); free(s.previous_ram); free(s.work_ram); free(s.snapshot.rom);
    return 0;
}
