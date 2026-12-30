/* Doom (USA), Reality engine presentation renderer.
 *
 * The optimized wide, high-resolution path reconstructs the complete world
 * from one camera, retaining the native three-view path as the fallback.
 * The original game builds its world in three 72-pixel strips. Capture just
 * before its BSP traversal, then replay the complete geometry/trace/draw
 * chain against private cartridge RAM for each camera. The side cameras see
 * actual additional level geometry; ray reprojection combines them into one
 * rectilinear view. The native CPU/GSU and beam driver still run unchanged.
 *
 * Address/structure reference: Randy Linden's original DOOM-FX source,
 * https://github.com/RandalLinden/DOOM-FX/tree/master/source
 * (rlbsp.a, rlbuild.a, rldraw.a, rlram7.a, rle.i, mkrlpixscale.c).
 * Retail addresses are checked against the loaded ROM before installing a
 * hook; the released source's later build has different function addresses.
 */
#include "doom_renderer.h"
#include "doom_projection.h"
#include "doom_shading.h"
#include "doom_sky.h"
#include "doom_weapon.h"
#include "doom_weapon_sprite.h"
#include "doom_resolution.h"
#include "doom_world_palette.h"
#include "doom_automap.h"
#include "doom_editor_patch.h"
#include "doom_music.h"
#include "doom_input.h"
#include "doom_crosshair.h"
#include "snes/saveload.h"

#include "common_cpu_infra.h"
#include "snes/snes.h"
#include "snes/ppu.h"
#include "snes/superfx.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>
#ifndef DOOM_RENDERER_SYNCHRONOUS
#include "desktop/sdl_compat.h"
#if SNESRECOMP_SDL3
typedef SDL_Semaphore DoomSemaphore;
#define DoomWaitSemaphore SDL_WaitSemaphore
#define DoomSignalSemaphore SDL_SignalSemaphore
#define DoomTryWaitSemaphore SDL_TryWaitSemaphore
#else
typedef SDL_sem DoomSemaphore;
#define DoomWaitSemaphore SDL_SemWait
#define DoomSignalSemaphore SDL_SemPost
#define DoomTryWaitSemaphore(p) (SDL_SemTryWait(p) == 0)
#endif
#endif

#if (defined(DOOM_DIAGNOSTIC_BUILD) || defined(DOOM_REPLAY_PROFILE)) && !defined(DOOM_RENDERER_SYNCHRONOUS)
#define DOOM_PROFILE_RENDERER 1
static double RendererMilliseconds(void)
{
    return (double)SDL_GetPerformanceCounter() * (1000.0 / SDL_GetPerformanceFrequency());
}
#endif

/* Opt-in inclusive host wall times. Keep measurement outside worker jobs;
 * private replay and all joins finish before these scopes close. */
#ifndef DOOM_RENDERER_SYNCHRONOUS
static double RenderPhaseStart(void) {
    static int enabled=-1;
    if(enabled<0) {
        const char *value=getenv("DOOM_RENDER_PHASE_TIMING");
        enabled=value && !strcmp(value,"1");
    }
    return enabled ? (double)SDL_GetPerformanceCounter()/SDL_GetPerformanceFrequency() : 0;
}
static void RenderPhaseEnd(unsigned stage,double start) {
    static double total[2],maximum[2];static unsigned count[2];
    if(!start)return;
    double elapsed=((double)SDL_GetPerformanceCounter()/SDL_GetPerformanceFrequency()-start)*1000;
    total[stage]+=elapsed;if(elapsed>maximum[stage])maximum[stage]=elapsed;
    if(++count[stage]%120==0)
        fprintf(stderr,"[doom-render-phase] stage=%s count=%u mean_ms=%.6f max_ms=%.6f\n",
            stage?"world-raster":"view-replay",count[stage],total[stage]/count[stage],maximum[stage]);
}
#else
static double RenderPhaseStart(void){return 0;}
static void RenderPhaseEnd(unsigned stage,double start){(void)stage;(void)start;}
#endif

enum {
    kBsp = 0xb9fe,
    kBuildB = 0xc811, kBuildC = 0xc80a,
    kDrawA = 0xe4f4, kDrawB = 0xe4eb, kDrawC = 0xe4e2,
    kMiscA = 0xe50d, kMiscB = 0xe528, kMiscC = 0xe549,
    kViewX = 0x22, kViewY = 0x24, kViewZ = 0x26, kViewAngle = 0x28,
    kMessageCount = 0x20,
    kAutoMap = 0x1e6,
    kMapA = 0xe9d7, kMapB = 0xe9ce, kMapC = 0xe9c5,
    kMapLine = 0xeb41, kTextPlot = 0xe5ad, kMapScale = 0x68,
    kLevelIdentity = 0x7c, /* EMBSP, far pointer to the level BSP. */
    kSectorCount = 0x9a,
    kSectorData = 0x3080, kSectorSize = 14, kMaxSectors = 205,
    kObjects = 0x5a8e, kObjectSize = 38, kMaxObjects = 100,
    kNativeViewX = DOOM_VIEW_X, kNativeViewY = DOOM_VIEW_Y,
    kOverlayHeight = 240,
    kGsuGo = 1 << 5,
    kMaxHistoryAge = 120,
    kWallLightScale = 0xcd2c, kObjectLightScale = 0xd425,
    kFloorPlot = 0xe357, kObjectPlotUnique = 0xe478,
    kObjectPlotRepeat = 0xe4c3, kSkyPlot = 0xe3b5,
    kMinPixX = 0x0a, kLightAdjust = 0xce, kSlopeYInverse = 0x200,
    kScaleTableRom = 0x198655, kColorMapsRom = 0x1cde00,
};

typedef struct Camera {
    int16_t x, y, z;
    uint16_t angle;
} Camera;

typedef struct RenderInputs {
    SuperFx snapshot;
    const uint8_t *ram, *previous_ram;
    bool has_previous, interpolation, snapshot_map, metadata;
    unsigned resolution_scale;
    bool native_sprites;
    bool widescreen;
    unsigned reduced_build;
} RenderInputs;

typedef struct RenderJob {
    RenderInputs inputs;
    Camera camera;
    double fraction;
    int yaw;
    uint8_t *picture, *ram;
    uint16_t *floors;
    uint8_t *objects;
    uint8_t *messages;
    uint8_t *message_buffer;
    uint8_t *floor_used;
    DoomResolutionScene *resolution_scene;
    unsigned third;
    bool host_world;
    uint64_t instructions;
#ifdef DOOM_PROFILE_RENDERER
    double profile_total, profile_build, profile_draw, profile_metadata, profile_decode;
#endif
    bool success;
    char diagnostic[512];
} RenderJob;

#ifndef DOOM_RENDERER_SYNCHRONOUS
typedef struct RenderWorker {
    SDL_Thread *thread;
    DoomSemaphore *request, *done;
    bool shutdown;
    RenderJob job;
    bool raster;
    uint8_t *dst;
    size_t pitch;
    unsigned width,scale,first,last;
} RenderWorker;
#endif

typedef struct RenderState {
    SuperFx *fx;
    const uint8_t *rom_identity, *ram_identity;
    SuperFx snapshot;
    uint8_t *ram, *previous_ram, *work_ram, *presented_ram;
    uint8_t *side_ram[2];
#ifndef DOOM_RENDERER_SYNCHRONOUS
    RenderWorker workers[2];
    bool workers_unavailable;
#endif
    unsigned resolution_scale;
    bool async_timeline;
    bool triplet_timeline;
    bool triplet_presented;
    bool match_view, mirror;
    bool look_enabled;
    double horizon_offset, requested_horizon_offset, captured_horizon_offset;
    DoomResolutionScene resolution_scenes[3];
    DoomResolutionScene geometry_scene;
    bool geometry_ready;
    uint8_t *resolution_cache;
    size_t resolution_cache_capacity;
    bool resolution_cache_valid;
    unsigned resolution_cache_width, resolution_cache_scale;
    double resolution_cache_horizon;
    uint32_t resolution_cache_palettes[DOOM_VIEW_HEIGHT][256];
    bool resolution_cache_rows[DOOM_VIEW_HEIGHT];
    bool transparent_map_requested, native_overlay, native_map_always, transparent_map, map_hooks, map_recording, map_pending_valid, snapshot_map;
    unsigned map_third, map_interval, map_object, map_object_edge;
    int map_background,map_rotates;
    DoomMapFrame map_pending, map_current, map_previous, map_presented;
    uint8_t pictures[3][DOOM_VIEW_WIDTH * DOOM_VIEW_HEIGHT];
    uint8_t object_pixels[3][DOOM_VIEW_WIDTH * DOOM_VIEW_HEIGHT];
    uint8_t message_pixels[DOOM_VIEW_WIDTH * DOOM_VIEW_HEIGHT];
    /* Sector texture pointers identify solid floors/ceilings; the two sky
     * sentinels identify the original panorama chosen by the private GSU. */
    uint16_t floors[3][DOOM_VIEW_WIDTH * DOOM_VIEW_HEIGHT];
    uint8_t floor_used[3][kMaxSectors];
    uint8_t floor_colors[2][kMaxSectors][DOOM_VIEW_HEIGHT][2];
    uint32_t palettes[DOOM_VIEW_HEIGHT][256];
    DoomWorldPaletteCache world_palette_cache;
    bool visible_rows[DOOM_VIEW_HEIGHT];
    uint8_t map_picture[kPpuBufWidth], map_x[kPpuBufWidth];
    uint8_t map_y[DOOM_VIEW_HEIGHT][kPpuBufWidth];
    unsigned map_width;
    bool map_wide;
    uint32_t weapon[kPpuBufWidth * kOverlayHeight];
    uint32_t menu_text[256 * kOverlayHeight], menu_objects[256 * kOverlayHeight];
    DoomWeaponMotion weapon_motion;
    int weapon_anchor_x, weapon_anchor_y;
    uint64_t weapon_artwork;
    bool weapon_pose_seen, weapon_translucent;
    DoomWeaponTile weapon_tiles[96];
    DoomWeaponTile menu_weapon_tiles[96];
    unsigned menu_weapon_count,menu_weapon_palette_mask;
    uint32_t menu_hud[256 * (224-kNativeViewY-DOOM_VIEW_HEIGHT)];
    bool menu_hud_valid;
    unsigned scene_brightness;
    unsigned weapon_tile_count, weapon_layout_address;
    uint32_t weapon_palette[DOOM_VIEW_HEIGHT][128];
    unsigned weapon_palette_mask;
    Ppu *overlay_ppu;
    unsigned configured_width;
    bool widescreen, interpolation, hook_installed, supported;
    bool has_snapshot, has_previous, has_presented, cached, scene_motion;
    bool cached_resolution_scene;
    unsigned field, captured_field, interval, generation;
    double interpolation_start, presented_time;
    unsigned cached_generation;
    Camera previous, current, cached_camera;
    uint64_t cached_scene_key;
    DoomRendererStats stats;
} RenderState;

static RenderState s;
/* These overlays no longer exist in native menu scratch tiles. Keep a
 * paused snapshot's last complete HUD/weapon until configuration resumes. */
static struct {
    bool pending,hud_valid;
    uint32_t level;
    unsigned count,mask;
    uint32_t hud[256 * (224-kNativeViewY-DOOM_VIEW_HEIGHT)];
    DoomWeaponTile tiles[96];
} loaded_pause;
static uint64_t texture_cache_epoch;
static void StopWorkers(void);
static void StopAsyncRenderer(void);
static void InvalidateAsyncPicture(void);
static void StopTripletRenderer(void);
static void InvalidateTripletPicture(void);
static bool NativeMenu(void);
#ifndef DOOM_RENDERER_SYNCHRONOUS
static bool AsyncRequested(void);
static bool TripletRequested(void);
#endif

/* Two physical cores benefit from one raster worker plus the caller.
 * Keep the original three-way policy when topology is unavailable or the
 * process has a different physical-core count. Geometry workers are intact. */
#ifndef DOOM_RENDERER_SYNCHRONOUS
#ifdef _WIN32
#include <windows.h>
#endif
static unsigned ResolutionRasterParts(void) {
    static unsigned cached;
    if (cached) return cached;
    cached = 3;
#ifdef _WIN32
    DWORD bytes = 0;
    DWORD_PTR process_mask = 0, system_mask = 0;
    if (GetProcessAffinityMask(GetCurrentProcess(), &process_mask, &system_mask) &&
        !GetLogicalProcessorInformation(NULL, &bytes) && GetLastError() == ERROR_INSUFFICIENT_BUFFER &&
        bytes && bytes % sizeof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION) == 0) {
        SYSTEM_LOGICAL_PROCESSOR_INFORMATION *info = malloc(bytes);
        if (info) {
            if (GetLogicalProcessorInformation(info, &bytes)) {
                unsigned cores = 0;
                for (unsigned i = 0; i < bytes / sizeof(*info); i++)
                    if (info[i].Relationship == RelationProcessorCore &&
                        (info[i].ProcessorMask & process_mask))
                        cores++;
                if (cores == 2) cached = 2;
#ifdef DOOM_DIAGNOSTIC_BUILD
                fprintf(stderr, "[doom-raster-policy] parts=%u physical_cores=%u affinity=%llx\n", cached,
                        cores, (unsigned long long)process_mask);
#endif
            }
            free(info);
        }
    }
#endif
    return cached;
}

#endif
static unsigned ResolutionRasterSplit(unsigned first,unsigned last,unsigned part,
                                     bool wide,unsigned scale,unsigned parts)
{
    unsigned quantum=wide && scale==1 ? 2 : 1;
    unsigned groups=(last-first+quantum-1)/quantum;
    unsigned offset=groups*part/parts*quantum;
    return first+(offset<last-first ? offset : last-first);
}

static void DrawResolutionRange(uint8_t *dst,size_t pitch,unsigned width,unsigned scale,
                                unsigned first,unsigned last,bool wide);

static uint16_t ReadWord(const uint8_t *ram, unsigned address)
{
    return ram[address] | ((uint16_t)ram[address + 1] << 8);
}
static unsigned CameraObject(const uint8_t *ram)
{
    unsigned object=ReadWord(ram,0x18c);
    return object>=kObjects && object<kObjects+kMaxObjects*kObjectSize &&
        (object-kObjects)%kObjectSize==0 && ram[object+5]==0 ? object : kObjects;
}

static void WriteWord(uint8_t *ram, unsigned address, uint16_t value)
{
    ram[address] = (uint8_t)value;
    ram[address + 1] = (uint8_t)(value >> 8);
}

static Camera ReadCamera(const uint8_t *ram)
{
    Camera c = {(int16_t)ReadWord(ram, kViewX),
                (int16_t)ReadWord(ram, kViewY),
                (int16_t)ReadWord(ram, kViewZ),
                ReadWord(ram, kViewAngle)};
    return c;
}

static bool SupportedRom(const SuperFx *fx)
{
    /* The normal desktop ROM identity check also verifies the whole digest.
     * These signatures prevent an unsupported revision/mod from entering a
     * private replay at an unrelated instruction. */
    static const uint8_t bsp[] = {
        0xfa, 0xc0, 0x9a, 0xf9, 0x80, 0x71, 0xf0, 0x44, 0xba, 0x39,
        0xd9, 0xd9, 0x3d, 0xa8, 0x40, 0xa0, 0x5d, 0x3f, 0xdf,
        0x3d, 0xa0, 0x14,
    };
    static const uint8_t builds[] = {
        0xa3, 0x48, 0xa4, 0x6c, 0x05, 0x0c, 0x01,
        0xa3, 0x24, 0xa4, 0x48, 0x05, 0x05, 0x01,
        0xa3, 0x00, 0xa4, 0x24,
    };
    static const uint8_t draws[] = {
        0xf1, 0x51, 0xe1, 0xf2, 0xc5, 0xe9, 0x05, 0x10, 0x01,
        0xf1, 0x57, 0xe1, 0xf2, 0xce, 0xe9, 0x05, 0x07, 0x01,
        0xf1, 0x5d, 0xe1, 0xf2, 0xd7, 0xe9, 0xa0, 0x01,
    };
    static const uint8_t wall_light[] = {0xe3, 0x0a, 0x10, 0xd9, 0x49, 0x9f};
    static const uint8_t object_light[] = {0xea, 0xea, 0xb9, 0x6a, 0x29, 0x09};
    static const uint8_t floor_plot[] = {0x4e, 0x4c, 0xb4, 0x4e, 0x3c, 0x4c};
    static const uint8_t object_plot[] = {0x4c, 0xec, 0x09};
    static const uint8_t sky_plot[] = {0x4c, 0x3c, 0x4c, 0xb8, 0x3f, 0xdf};
    static const uint8_t text_plot[] = {
        0xdf,0xde,0x4c,0xdf,0xde,0x4c,0xdf,0xde,0x4c,0xdf,0xde,0x4c,
        0xdf,0xde,0x4c,0xdf,0xde,0x4c,0xdf,0xde,0x4c,0xdf,0xde,0x4c};
    return fx && fx->rom && fx->ram && (fx->rom_size == 0x200000 || fx->rom_size == 0x400000) &&
        fx->ram_size >= 0x10000 &&
        memcmp(fx->rom + kBsp - 0x8000, bsp, sizeof(bsp)) == 0 &&
        memcmp(fx->rom + kBuildC - 0x8000, builds, sizeof(builds)) == 0 &&
        memcmp(fx->rom + kDrawC - 0x8000, draws, sizeof(draws)) == 0 &&
        memcmp(fx->rom + kWallLightScale - 0x8000, wall_light,
               sizeof(wall_light)) == 0 &&
        memcmp(fx->rom + kObjectLightScale - 0x8000, object_light,
               sizeof(object_light)) == 0 &&
        memcmp(fx->rom + kFloorPlot - 0x8000, floor_plot,
               sizeof(floor_plot)) == 0 &&
        memcmp(fx->rom + kObjectPlotUnique - 0x8000, object_plot,
               sizeof(object_plot)) == 0 &&
        memcmp(fx->rom + kObjectPlotRepeat - 0x8000, object_plot,
               sizeof(object_plot)) == 0 &&
        memcmp(fx->rom + kSkyPlot - 0x8000, sky_plot, sizeof(sky_plot)) == 0 &&
        memcmp(fx->rom+0x65ab,text_plot,sizeof(text_plot))==0;
}

static void Capture(SuperFx *fx, uint32_t pc, void *context)
{
    (void)pc;
    (void)context;
    bool automap=ReadWord(fx->ram,kAutoMap)!=0;
    /* Multiplayer publishes completed simulation ticks separately. The
     * retail strip-transfer loop can reach this hook later with an older
     * copy; accepting it would rewind the camera between fresh ticks. */
    if(s.match_view && fx==s.fx && !automap)return;
    if (!(s.widescreen || s.interpolation || s.resolution_scale > 1 || s.look_enabled || s.transparent_map || DoomRendererMirrorActive() || DoomRotationsEnabled()) || !s.ram ||
        (automap && !s.transparent_map))
        return;

    const unsigned now = s.field + 1;
    /* The BSP and first automap strip can observe the same native tick.
     * A second capture has gap=0 and would discard world interpolation. */
    if(automap && s.snapshot_map && s.has_snapshot && s.captured_field==now)return;
    if(!s.has_snapshot || memcmp(s.ram+kLevelIdentity,fx->ram+kLevelIdentity,4)) {
        s.resolution_cache_valid=false;
        s.resolution_cache_width=0; /* Retained void pixels belong to one level. */
    }
    s.captured_horizon_offset=s.requested_horizon_offset;
    if(!s.interpolation)s.horizon_offset=s.captured_horizon_offset;
    const Camera camera = ReadCamera(fx->ram);
    const unsigned gap = now - s.captured_field;
    const int dx = (int)camera.x - s.current.x;
    const int dy = (int)camera.y - s.current.y;
    const int dz = (int)camera.z - s.current.z;
    const int da = (int16_t)(uint16_t)(camera.angle - s.current.angle);
    const bool continuity = s.has_snapshot && gap > 0 && gap <= 60 &&
        automap==s.snapshot_map &&
        abs(dx) <= 256 && abs(dy) <= 256 && abs(dz) <= 128 &&
        abs(da) <= 0x4000 &&
        memcmp(s.ram + kLevelIdentity, fx->ram + kLevelIdentity, 4) == 0;
    if (!continuity) {
        InvalidateAsyncPicture();
        s.weapon_motion = (DoomWeaponMotion){0};
        s.menu_weapon_count=0;s.menu_hud_valid=false;
    }

    if (continuity) {
        /* Synchronous rendering rebases variable native intervals at the
         * displayed pose. A worker may still publish an older in-flight job
         * after this capture: rebasing at its last displayed pose then makes
         * the next request move backwards. Keep async endpoints on the native
         * timeline instead, including objects and moving sector heights. */
        const bool from_presented = s.interpolation && s.has_presented &&
            !(s.async_timeline && !automap);
        memcpy(s.previous_ram, from_presented
            ? s.presented_ram : s.ram, fx->ram_size);
        s.previous = from_presented
            ? s.cached_camera : s.current;
        s.interval = gap;
        /* A displayed endpoint belongs to its actual presentation time.
         * Starting its new ramp at the capture instead repeats a fraction
         * of a frame at every native update. With 60Hz display vs 60.099Hz
         * simulation that fraction drifts slowly, producing speed pulses
         * despite a steady picture counter. Native endpoints keep their
         * existing delayed timeline; displayed endpoints advance by the
         * full time since the last displayed pose. */
        s.interpolation_start = from_presented ? s.presented_time : now;
    }
    s.scene_motion = false;
    if (continuity) {
        unsigned count = ReadWord(fx->ram, kSectorCount);
        if (count <= kMaxSectors)
            for (unsigned i = 0; i < count; i++) {
                const unsigned a = kSectorData + i * kSectorSize + 2;
                if (memcmp(s.previous_ram + a, fx->ram + a, 4))
                    s.scene_motion = true;
            }
        const unsigned camera_object=CameraObject(fx->ram);
        for (unsigned i = 0; i < kMaxObjects; i++) {
            const unsigned a = kObjects + i * kObjectSize;
            if(a==camera_object)continue;
            if (ReadWord(fx->ram, a) != 0xffff &&
                ReadWord(s.previous_ram, a) != 0xffff &&
                (memcmp(s.previous_ram + a + 6, fx->ram + a + 6, 10) ||
                 memcmp(s.previous_ram + a + 20, fx->ram + a + 20, 2)))
                s.scene_motion = true;
        }
    }
    s.has_previous = continuity;
    s.current = camera;
    s.snapshot = *fx;
    memcpy(s.ram, fx->ram, fx->ram_size);
    s.snapshot.ram = s.ram;
    s.snapshot.presentation = NULL;
    s.snapshot.pc_hooks = NULL;
    s.snapshot.pc_hook_count = s.snapshot.pc_hook_cap = 0;
    s.snapshot.enhancement_mode = kSuperFxEnhancement_PresentationReplay;
    s.snapshot_map=automap;
    s.captured_field = now;
    s.has_snapshot = true;
    s.cached = false;
    s.generation++;
    s.stats.captures++;
}

void DoomRendererSetMatchView(const SuperFx *view) {
    s.match_view=view!=NULL;
    /* Local display state can lead the delayed shared input. A prepared 3D
     * view must not supersede a map capture from the local display core. */
    if(!view || !s.supported || !s.ram || ReadWord(view->ram,kAutoMap) ||
       ReadWord(s.fx->ram,kAutoMap))return;
    Capture((SuperFx *)view,kBsp,NULL);
    if(s.has_snapshot) {
        /* SimulationView stops just before BSP, with GO cleared. Restart
         * only our private replay; never run or edit the shared world. */
        s.snapshot.r[15].data=kBsp;s.snapshot.r[15].modified=false;
        s.snapshot.pipeline=1;s.snapshot.pipeline_pc=UINT32_MAX;
        s.snapshot.sfr|=kGsuGo;
    }
}

static bool MapActive(void) {
    return s.fx && s.supported && (s.native_map_always || ReadWord(s.fx->ram,kAutoMap)!=0) &&
        (!g_snes || !g_snes->ram || (g_snes->ram[0x2c]&0x40));
}
static void CaptureMapBegin(SuperFx *fx,uint32_t pc,void *context) {
    (void)pc;(void)context;
    memset(&s.map_pending,0,sizeof(s.map_pending));
    s.map_pending_valid=MapActive();s.map_recording=s.map_pending_valid;s.map_third=0;s.map_object=s.map_object_edge=0;
    if(!s.map_pending_valid)return;
    Camera camera=ReadCamera(fx->ram);
    s.map_pending.pose=(DoomMapPose){camera.x,camera.y,s.map_rotates?camera.angle:0,ReadWord(fx->ram,kMapScale)/32768.0};
    s.map_pending.background=(uint8_t)s.map_background;s.map_pending.has_background=true;
    s.map_pending.level=ReadWord(fx->ram,kLevelIdentity)|(ReadWord(fx->ram,kLevelIdentity+2)<<16);
    if(s.transparent_map)Capture(fx,pc,context);
}
static void CaptureMapStrip(SuperFx *fx,uint32_t pc,void *context) {
    (void)fx;(void)context;s.map_recording=false;s.map_third=pc==kMapB ? 1 : 2;
}
static void CaptureMapArrow(SuperFx *fx,uint32_t pc,void *context) {
    (void)pc;(void)context;
    s.map_object=(uint16_t)(superfx_reg(fx,0)-8);s.map_object_edge=0;
}
static void CaptureMapLine(SuperFx *fx,uint32_t pc,void *context) {
    (void)pc;(void)context;
    if(!s.map_recording || s.map_pending.count>=DOOM_MAP_LINES)return;
    s.map_pending.lines[s.map_pending.count++]=(DoomMapLine){
        (int16_t)superfx_reg(fx,2),(int16_t)superfx_reg(fx,3),
        (int16_t)superfx_reg(fx,7),(int16_t)superfx_reg(fx,8),fx->colr,
        (uint8_t)s.map_object_edge++,(uint16_t)s.map_object,
        s.map_object+5<fx->ram_size ? fx->ram[s.map_object+5] : 0};
}
static void CaptureMapText(SuperFx *fx,uint32_t pc,void *context) {
    (void)pc;(void)context;
    unsigned x=superfx_reg(fx,1),y=superfx_reg(fx,2);
    if(s.map_pending_valid && fx->colr && x<72 && y<144)
        s.map_pending.text[y*216+s.map_third*72+x]=fx->colr;
}
static void CaptureMapEnd(SuperFx *fx,uint32_t pc,void *context) {
    (void)fx;(void)pc;(void)context;
    if(!s.map_pending_valid)return;
    unsigned now=s.field+1,gap=now-s.map_current.field;
    bool continuity=s.map_current.valid && s.map_current.level==s.map_pending.level && gap && gap<=60 &&
        fabs(s.map_pending.pose.x-s.map_current.pose.x)<=256 &&
        fabs(s.map_pending.pose.y-s.map_current.pose.y)<=256;
    s.map_previous=continuity ? s.map_presented.valid ? s.map_presented : s.map_current : s.map_pending;
    s.map_interval=continuity ? gap : 0;
    s.map_current=s.map_pending;s.map_current.field=now;s.map_current.valid=true;
    s.map_pending_valid=s.map_recording=false;
}
typedef struct DoomMapHook {unsigned pc;SuperFxPcHook *callback;} DoomMapHook;
static const DoomMapHook map_hooks[]={
    {kMapA,CaptureMapBegin},{kMapB,CaptureMapStrip},{kMapC,CaptureMapStrip},
    {kMapLine,CaptureMapLine},{0xed47,CaptureMapArrow},{kTextPlot,CaptureMapText},
    {kTextPlot+3,CaptureMapText},{kTextPlot+6,CaptureMapText},{kTextPlot+9,CaptureMapText},
    {kTextPlot+12,CaptureMapText},{kTextPlot+15,CaptureMapText},{kTextPlot+18,CaptureMapText},
    {kTextPlot+21,CaptureMapText},{kMiscC,CaptureMapEnd}};
static void ConfigureMapHooks(SuperFx *fx,bool enabled) {
    if(enabled && !s.map_hooks) {
        const uint8_t begin[]={0xf2,0x0d,0xe5,0xf1,0x80,0x08};
        const uint8_t line[]={0x2b,0x1e,0x3d,0xa0,0x11,0x22,0x60,0x27,0x60};
        const uint8_t arrow[]={0x1d,0x40,0x3e,0x54,0x1a,0x40};
        if(memcmp(fx->rom+(kMapA&0x7fff),begin,sizeof(begin)) ||
           memcmp(fx->rom+(kMapLine&0x7fff),line,sizeof(line)) ||
           memcmp(fx->rom+0x6d47,arrow,sizeof(arrow)))return;
        unsigned i;
        for(i=0;i<sizeof(map_hooks)/sizeof(*map_hooks);i++)
            if(!superfx_set_pc_hook(fx,map_hooks[i].pc,map_hooks[i].callback,NULL))break;
        if(i<sizeof(map_hooks)/sizeof(*map_hooks)) {
            while(i--)superfx_set_pc_hook(fx,map_hooks[i].pc,NULL,NULL);
            return;
        }
        s.map_hooks=true;
    } else if(!enabled && s.map_hooks) {
        for(unsigned i=0;i<sizeof(map_hooks)/sizeof(*map_hooks);i++)
            superfx_set_pc_hook(fx,map_hooks[i].pc,NULL,NULL);
        s.map_hooks=false;
        s.map_current.valid=s.map_presented.valid=s.map_pending_valid=false;
    }
}

/* Explicit local diagnostic: observe the automap allocation without changing
 * authoritative state. One entry/exit pair per process, no per-frame dumps. */
static void ProbeAutomapWorkspace(SuperFx *fx,uint32_t pc,void *context)
{
    (void)context;static unsigned seen,active;unsigned strip=pc==0xeaa3?ReadWord(fx->ram,0x0a):active;if(strip>72||strip%36)return;if(pc==0xeaa3)active=strip;unsigned bit=1u<<((strip/36)*2+(pc==0xeaa3?0:1));
    const char *dir=getenv("DOOM_AUTOMAP_WORKSPACE_PROBE");
    if(!dir||!*dir||(seen&bit))return;
    seen|=bit;char path[4096];const char *name=pc==0xeaa3?"map-entry":"map-exit";
    if(snprintf(path,sizeof(path),"%s/%s-%u.ram",dir,name,strip)>=(int)sizeof(path))return;
    FILE *f=fopen(path,"wb");if(f){fwrite(fx->ram,1,fx->ram_size,f);fclose(f);}
    if(snprintf(path,sizeof(path),"%s/%s-%u.json",dir,name,strip)>=(int)sizeof(path))return;
    f=fopen(path,"w");if(!f)return;
    fprintf(f,"{\"sfr\":%u,\"pbr\":%u,\"rombr\":%u,\"rambr\":%u,\"scbr\":%u,\"scmr\":%u,\"colr\":%u,\"por\":%u,\"cbr\":%u,\"ramaddr\":%u,\"r\":[",fx->sfr,fx->pbr,fx->rombr,fx->rambr,fx->scbr,fx->scmr,fx->colr,fx->por,fx->cbr,fx->ramaddr);
    for(unsigned r=0;r<16;r++)fprintf(f,"%s%u",r?",":"",fx->r[r].data);
    fprintf(f,"]}\n");fclose(f);
}
void DoomRendererConfigure(SuperFx *fx, bool widescreen, bool interpolation,
                           unsigned width)
{
    if (fx != s.fx || (fx && (fx->rom != s.rom_identity ||
                             fx->ram != s.ram_identity))) {
        /* A previous cartridge can already have been destroyed. Never
         * dereference its pointer here; session reset handles history. */
        StopWorkers();
        StopAsyncRenderer();
        texture_cache_epoch++;
        free(s.side_ram[0]); free(s.side_ram[1]);
        s.side_ram[0] = s.side_ram[1] = NULL;
        free(s.ram);
        free(s.previous_ram);
        free(s.work_ram);
        free(s.presented_ram);
        s.ram = s.previous_ram = s.work_ram = s.presented_ram = NULL;
        s.fx = fx;
        s.rom_identity = fx ? fx->rom : NULL;
        s.ram_identity = fx ? fx->ram : NULL;
        s.supported = SupportedRom(fx);
        int native_mode=s.supported?DoomEditorRomAutomapOverlay(fx->rom,fx->rom_size):0;
        s.native_overlay=native_mode!=0;s.native_map_always=native_mode==2;
        s.map_background=129;s.map_rotates=1;
        if(s.supported)DoomEditorRomAutomapSettings(fx->rom,fx->rom_size,&s.map_background,&s.map_rotates);
        s.transparent_map=s.transparent_map_requested || s.native_overlay;
        /* Super FX reset can preserve hook slots while cartridge/session
         * replacement invalidates our registration flags. Remove our map
         * observers from the new live core before deciding to rearm them. */
        if(fx && s.supported)for(unsigned i=0;i<sizeof(map_hooks)/sizeof(*map_hooks);i++)
            superfx_set_pc_hook(fx,map_hooks[i].pc,NULL,NULL);
        for (unsigned i = 0; i < 3; i++) memset(&s.resolution_scenes[i], 0, sizeof(s.resolution_scenes[i]));
        s.hook_installed = false;
        s.map_hooks=false;s.map_current.valid=s.map_presented.valid=s.map_pending_valid=false;
        s.has_snapshot = s.has_previous = s.has_presented = s.cached = false;
        s.weapon_motion = (DoomWeaponMotion){0};
        s.weapon_tile_count = 0;
    }
    if (s.widescreen != widescreen || s.interpolation != interpolation ||
        s.configured_width != width) {
        StopAsyncRenderer();
        s.cached = false;
        s.weapon_motion = (DoomWeaponMotion){0};
        s.weapon_tile_count = 0;
    }
    s.widescreen = widescreen;
    s.interpolation = interpolation;
#ifndef DOOM_RENDERER_SYNCHRONOUS
    bool triplet_timeline=TripletRequested() && widescreen && interpolation && s.resolution_scale>1 &&
        !s.match_view && !NativeMenu() && !DoomMusicBusy();
    if(triplet_timeline!=s.triplet_timeline) {
        s.triplet_timeline=triplet_timeline;s.has_previous=s.cached=false;
    }
    s.async_timeline = interpolation &&
        ((AsyncRequested() && !widescreen && s.resolution_scale<=1) ||
         triplet_timeline);
#else
    s.async_timeline = false;
#endif
    s.horizon_offset=interpolation ? s.requested_horizon_offset : s.captured_horizon_offset;
    s.configured_width = width;
    /* Install the line/text observers only while the native map is open;
     * extra per-instruction hook lookups must not tax normal 3D gameplay. */
    ConfigureMapHooks(fx,s.supported && ReadWord(fx->ram,kAutoMap)!=0 &&
        (interpolation || s.resolution_scale>1 || s.transparent_map || DoomRendererMirrorActive()));
    if(fx&&s.supported&&getenv("DOOM_AUTOMAP_WORKSPACE_PROBE")){
        superfx_set_pc_hook(fx,0xeaa3,ProbeAutomapWorkspace,NULL);
        superfx_set_pc_hook(fx,0xeaaf,ProbeAutomapWorkspace,NULL);
    }

    if (!s.supported || !(widescreen || interpolation || s.resolution_scale > 1 || s.look_enabled || s.transparent_map || DoomRendererMirrorActive() || DoomRotationsEnabled())) {
        if (s.hook_installed) {
            superfx_set_pc_hook(fx, kBsp, NULL, NULL);
            s.hook_installed = false;
        }
        /* Enabling a feature again must capture a fresh gameplay generation. */
        s.has_snapshot = s.has_previous = s.has_presented = s.cached = false;
        return;
    }
    if (!s.ram) {
        s.ram = malloc(fx->ram_size);
        s.previous_ram = malloc(fx->ram_size);
        s.work_ram = malloc(fx->ram_size);
        s.presented_ram = malloc(fx->ram_size);
        if (!s.ram || !s.previous_ram || !s.work_ram || !s.presented_ram) {
            free(s.ram); free(s.previous_ram); free(s.work_ram);
            free(s.presented_ram);
            s.ram = s.previous_ram = s.work_ram = s.presented_ram = NULL;
            s.stats.failures++;
            return;
        }
    }
    if (!s.hook_installed)
        s.hook_installed = superfx_set_pc_hook(fx, kBsp, Capture, NULL);
    /* A fresh process can restore an already-paused level: no native BSP
     * task will run until the menu closes. Rebuild only the private scene
     * from its saved level RAM, without advancing the authentic GSU. */
    if(!s.has_snapshot && g_snes && g_snes->ram &&
       ReadWord(g_snes->ram,0x2d)==8 && ReadWord(g_snes->ram,0x2f)==8 &&
       ReadWord(fx->ram,kSectorCount)>0 && ReadWord(fx->ram,kSectorCount)<=kMaxSectors) {
        Capture(fx,kBsp,NULL);
        if(s.has_snapshot) {
            s.snapshot.r[15].data=(uint16_t)kBsp;
            s.snapshot.r[15].modified=false;
            s.snapshot.pipeline=1;s.snapshot.pipeline_pc=UINT32_MAX;
            s.snapshot.sfr|=kGsuGo;
        }
    }
    if(loaded_pause.pending) {
        if(s.has_snapshot && g_snes && g_snes->ram &&
           ReadWord(g_snes->ram,0x2d)==8 && ReadWord(g_snes->ram,0x2f)==8 &&
           loaded_pause.level==(ReadWord(fx->ram,kLevelIdentity)|
                               (uint32_t)ReadWord(fx->ram,kLevelIdentity+2)<<16)) {
            s.menu_hud_valid=loaded_pause.hud_valid;
            if(s.menu_hud_valid)memcpy(s.menu_hud,loaded_pause.hud,sizeof(s.menu_hud));
            s.menu_weapon_count=loaded_pause.count;s.menu_weapon_palette_mask=loaded_pause.mask;
            memcpy(s.menu_weapon_tiles,loaded_pause.tiles,loaded_pause.count*sizeof(*loaded_pause.tiles));
        }
        loaded_pause.pending=false;
    }
}

static bool WeaponGameplay(const Ppu *ppu)
{
    return ppu && s.fx && s.supported &&
        (!g_snes || !g_snes->ram || (g_snes->ram[0x2c] & 0x40)) &&
        (ReadWord(s.fx->ram, kAutoMap) == 0 || s.native_overlay);
}

static bool NativeMenu(void)
{
    /* Both native IRQ phases select the in-game menu, including its skill
     * and episode pages. A captured level distinguishes it from startup. */
    return !DoomMusicBusy() && s.supported && s.has_snapshot && g_snes && g_snes->ram &&
        (DoomNativeMenuActive() ||
         (ReadWord(g_snes->ram, 0x2d) == 8 && ReadWord(g_snes->ram, 0x2f) == 8));
}

void DoomRendererSetMirror(bool enabled) {
    s.mirror = enabled;
}

bool DoomRendererMirrorActive(void) {
    return s.mirror && s.supported;
}

bool DoomRendererMirrorControls(void) {
    return DoomRendererMirrorActive() && (s.has_snapshot || MapActive()) &&
        g_snes && g_snes->ram && (g_snes->ram[0x2c] & 0x40) &&
        !NativeMenu() && !DoomMusicBusy();
}

/* The replay cache is always in native world coordinates. Reflect only the
 * completed viewport in the output surface, before weapon, text and UI.
 * The black borders and partially uploaded scanlines belong to the PPU. */
void DoomRendererMirrorWorld(uint8_t *dst, size_t pitch, unsigned width, unsigned scale) {
    if (!dst || !DoomRendererMirrorActive() || !scale || scale>4 ||
        width<256 || width>kPpuBufWidth || pitch<width*scale*4) return;
    const unsigned left=(s.widescreen ? kNativeViewX : (width-256)/2+kNativeViewX)*scale;
    const unsigned right=s.widescreen ? (width-kNativeViewX)*scale : left+DOOM_VIEW_WIDTH*scale;
    for (unsigned y=0;y<DOOM_VIEW_HEIGHT;y++) {
        if (!s.visible_rows[y]) continue;
        for (unsigned dy=0;dy<scale;dy++) {
            uint32_t *row=(uint32_t *)(dst+((kNativeViewY+y)*scale+dy)*pitch);
            for (unsigned i=left,j=right-1;i<j;++i,--j) {
                uint32_t tmp=row[i];row[i]=row[j];row[j]=tmp;
            }
        }
    }
}

void DoomRendererDrawCrosshair(uint8_t *dst,size_t pitch,unsigned width,unsigned height) {
    unsigned scale=height/224;
    if(!dst || scale<1 || scale>4 || height!=224*scale || width<256*scale ||
       width>684*scale || width%scale || pitch<width*4 || !WeaponGameplay(s.overlay_ppu) ||
       NativeMenu() || DoomNativeMenuActive() || DoomMusicBusy() || s.scene_brightness<15)return;
    const uint8_t *ram=s.fx->ram;
    DoomAimTarget target=DoomAimSelect(ram,s.fx->ram_size);
    double cx=(double)width/(2*scale),cy=23+DOOM_RES_HORIZON;
    uint32_t color=0xff00ff00; // lime green until the native rules select an enemy
    if(target.object && target.object+16<=s.fx->ram_size) {
        double depth=target.depth,x=target.x,bottom=target.bottom;
        if(s.has_presented && s.cached) {
            double dx=(int16_t)ReadWord(ram,target.object+8)-s.cached_camera.x;
            double dy=(int16_t)ReadWord(ram,target.object+12)-s.cached_camera.y;
            double a=s.cached_camera.angle*(2*3.14159265358979323846/65536);
            x=dx*sin(a)-dy*cos(a);depth=dx*cos(a)+dy*sin(a);
            bottom=(int16_t)ReadWord(ram,target.object+14)-s.cached_camera.z;
        }
        if(depth>DOOM_RES_SCREEN_PLANE) {
            cx+=x*DOOM_FOCAL/depth;
            cy+=s.horizon_offset-(bottom+target.height*0.5)*DOOM_RES_VERTICAL_FOCAL/depth;
            color=0xffff0000;
        }
    }
    int center_x=(int)lround(cx*scale),center_y=(int)lround(cy*scale);
    if (DoomRendererMirrorActive() && color==0xffff0000) center_x=(int)width-(int)scale-center_x;
    int left=(int)(width-256*scale)/2+20*scale,right=left+216*scale;
    if(s.widescreen) {left=20*scale;right=width-20*scale;}
    if(center_x<left || center_x>=right || center_y<23*(int)scale || center_y>=167*(int)scale)return;
    /* A small crisp plus, scaled with render resolution and clipped to the
     * world viewport. HUD, menus, maps and unsupported scenes get no marker. */
    for(int y=-3;y<=3;y++)for(int x=-3;x<=3;x++) {
        if(x && y)continue;
        for(unsigned sy=0;sy<scale;sy++)for(unsigned sx=0;sx<scale;sx++) {
            int px=center_x+x*(int)scale+sx,py=center_y+y*(int)scale+sy;
            if(px>=left && px<right && py>=23*(int)scale && py<167*(int)scale)
                ((uint32_t *)(dst+(size_t)py*pitch))[px]=color;
        }
    }
}

void DoomRendererSavePauseState(SaveLoadInfo *sli) {
    bool paused=NativeMenu();
    uint32_t header[5]={1,paused && s.menu_hud_valid,
        paused ? s.menu_weapon_count : 0,paused ? s.menu_weapon_palette_mask : 0,
        s.fx ? ReadWord(s.fx->ram,kLevelIdentity)|
               (uint32_t)ReadWord(s.fx->ram,kLevelIdentity+2)<<16 : 0};
    sli->func(sli,header,sizeof(header));
    if(header[1])sli->func(sli,s.menu_hud,sizeof(s.menu_hud));
    if(header[2])sli->func(sli,s.menu_weapon_tiles,header[2]*sizeof(*s.menu_weapon_tiles));
}
bool DoomRendererLoadPauseState(SaveLoadInfo *sli) {
    uint32_t header[5]={0};loaded_pause.pending=false;
    sli->func(sli,header,sizeof(header));
    if(header[0]!=1 || header[1]>1 || header[2]>96 || header[3]>255)return false;
    loaded_pause.hud_valid=header[1]!=0;loaded_pause.count=header[2];
    loaded_pause.mask=header[3];loaded_pause.level=header[4];
    if(header[1])sli->func(sli,loaded_pause.hud,sizeof(loaded_pause.hud));
    if(header[2])sli->func(sli,loaded_pause.tiles,header[2]*sizeof(*loaded_pause.tiles));
    for(unsigned i=0;i<header[2];i++)if(loaded_pause.tiles[i].palette>7)return false;
    loaded_pause.pending=header[1] || header[2];return true;
}

void DoomRendererRememberHud(const uint8_t *field)
{
    if(!field || !WeaponGameplay(s.overlay_ppu) || s.scene_brightness!=15)return;
    const uint32_t *pixels=(const uint32_t *)field;
    unsigned filled=0;
    /* Native menu setup can temporarily blank the BG2 status tiles while
     * OBJ still displays the face. Keep the last complete status bar. */
    for(unsigned y=170;y<190;y++)for(unsigned x=20;x<236;x++) {
        if(x>=100 && x<176)continue;
        filled+=(pixels[y*256+x]&0xffffff)!=0;
    }
    if(filled<512)return;
    memcpy(s.menu_hud,field+(kNativeViewY+DOOM_VIEW_HEIGHT)*256*4,sizeof(s.menu_hud));
    s.menu_hud_valid=true;
}

void DoomRendererDrawMenu(uint8_t *dst, size_t pitch, unsigned width, unsigned scale)
{
    if (!NativeMenu() || !dst || scale < 1 || scale > 4 || width < 256 ||
        pitch < width * scale * 4) return;
    unsigned center=(width-256)/2;
    if(s.menu_hud_valid)for(unsigned y=kNativeViewY+DOOM_VIEW_HEIGHT;y<224;y++) {
        for(unsigned sy=0;sy<scale;sy++) {
            uint32_t *row=(uint32_t *)(dst+(y*scale+sy)*pitch);
            for(unsigned x=0;x<256;x++) {
                uint32_t pixel=s.menu_hud[(y-kNativeViewY-DOOM_VIEW_HEIGHT)*256+x];
                if(s.scene_brightness<15) {
                    uint32_t faded=pixel&0xff000000;
                    for(unsigned shift=0;shift<24;shift+=8)
                        faded|=(((pixel>>shift)&255)*s.scene_brightness/15)<<shift;
                    pixel=faded;
                }
                for(unsigned sx=0;sx<scale;sx++)row[(center+x)*scale+sx]=pixel;
            }
        }
    }
    bool pointer=DoomInputMenuPointer(NULL,NULL);
    for(unsigned y=kNativeViewY;y<kNativeViewY+DOOM_VIEW_HEIGHT;y++) {
        if(!s.visible_rows[y-kNativeViewY])continue;
        for(unsigned x=0;x<256;x++) {
            uint32_t pixel=pointer ? 0 : s.menu_objects[y*256+x];
            if(!pixel)pixel=s.menu_text[y*256+x];
            if(!pixel)continue;
            for(unsigned sy=0;sy<scale;sy++) {
                uint32_t *row=(uint32_t *)(dst+(y*scale+sy)*pitch);
                for(unsigned sx=0;sx<scale;sx++)row[(center+x)*scale+sx]=pixel;
            }
        }
    }
}

void DoomRendererDrawMenuPointer(uint8_t *dst,size_t pitch,unsigned width,unsigned scale) {
    double x,y;
    if(!dst || width<256 || scale<1 || scale>4 || pitch<width*scale*4 ||
       !s.overlay_ppu || !DoomInputMenuPointer(&x,&y))return;
    unsigned anchor=s.overlay_ppu->oam[248],ax=anchor&255,ay=anchor>>8;
    if(ax+16>256 || ay+16>224)return;
    int left=(int)lround((x+(width-256)/2)*scale),top=(int)lround(y*scale);
    for(unsigned py=0;py<16;py++)for(unsigned px=0;px<16;px++) {
        uint32_t pixel=s.menu_objects[(ay+py)*256+ax+px];
        if(!pixel)continue;
        for(unsigned sy=0;sy<scale;sy++)for(unsigned sx=0;sx<scale;sx++) {
            int dx=left+px*scale+sx,dy=top+py*scale+sy;
            if(dx>=0 && dx<(int)(width*scale) && dy>=0 && dy<(int)(224*scale))
                ((uint32_t *)(dst+dy*pitch))[dx]=pixel;
        }
    }
}

static bool Gameplay(const Ppu *ppu)
{
    return ppu && s.fx && s.has_snapshot && s.supported &&
        (s.widescreen || s.interpolation || s.resolution_scale > 1 || s.look_enabled || s.transparent_map || DoomRendererMirrorActive() || DoomRotationsEnabled()) &&
        /* Capture runs inside the next native field, before PreparePpu and
         * EndSimFrame publish it. That pending field is fresh, not unsigned
         * history-age underflow. Other future or old snapshots stay invalid. */
        (NativeMenu() || s.captured_field == s.field + 1 ||
         s.field - s.captured_field <= kMaxHistoryAge) &&
        /* The final captured scene remains valid during the native fade.
         * Beam brightness below applies the fade at the selected resolution. */
        (DoomMusicBusy() || NativeMenu() || !g_snes || !g_snes->ram ||
         (g_snes->ram[0x2c] & 0x40) ||
         ((PPU_brightness(ppu)<15 || s.scene_brightness<15) &&
          !memcmp(s.ram+kLevelIdentity,s.fx->ram+kLevelIdentity,4))) &&
        (ReadWord(s.fx->ram, kAutoMap) == 0 || (s.transparent_map && s.snapshot_map));
}

void DoomRendererPreparePpu(Ppu *ppu)
{
    if (!ppu) return;
    /* The compositor requires isolated BG2/OBJ surfaces. The reference
     * pixel renderer does not populate them. Reapply this host policy each
     * field so a saved legacy setting cannot erase menus at startup. */
    if (s.supported) ppu->renderFlags |= kPpuRenderFlags_NewRenderer;
    if (DoomMusicBusy()) return;
    if(!MapActive())s.map_current.valid=s.map_presented.valid=s.map_pending_valid=false;
    memset(s.visible_rows, 0, sizeof(s.visible_rows));
    s.weapon_pose_seen = false;
    if(!NativeMenu()) {
        s.weapon_tile_count = 0;
        s.weapon_palette_mask = 0;
    }
    if (s.overlay_ppu != ppu) s.overlay_ppu = ppu;
    PpuClearOverlayCaptures(ppu);
    if (NativeMenu() || DoomInputMenuPointer(NULL,NULL)) {
        s.weapon_tile_count=s.menu_weapon_count;
        s.weapon_palette_mask=s.menu_weapon_palette_mask;
        memcpy(s.weapon_tiles,s.menu_weapon_tiles,s.menu_weapon_count*sizeof(*s.weapon_tiles));
        memset(s.menu_text,0,sizeof(s.menu_text));
        memset(s.menu_objects,0,sizeof(s.menu_objects));
        PpuBindOverlaySurface(ppu,kPpuOverlaySource_Bg2,(uint8_t *)s.menu_text,256*4);
        PpuBindOverlaySurface(ppu,kPpuOverlaySource_Obj,(uint8_t *)s.menu_objects,256*4);
        PpuSetOverlayCapture(ppu,kPpuOverlaySource_Bg2,0,kNativeViewY,256,DOOM_VIEW_HEIGHT,kPpuOverlayFlag_VisibleOnly);
        PpuSetOverlayCapture(ppu,kPpuOverlaySource_Obj,0,kNativeViewY,256,DOOM_VIEW_HEIGHT,kPpuOverlayFlag_VisibleOnly);
        if(DoomInputMenuPointer(NULL,NULL)) {
            PpuSetOverlayCapture(ppu,kPpuOverlaySource_Obj,0,kNativeViewY,256,DOOM_VIEW_HEIGHT,
                kPpuOverlayFlag_RemoveFromGame);
            PpuSetOverlayOamRange(ppu,124,4);
        } else PpuSetOverlayOamRange(ppu,0,128);
        /* Menu IRQs can become active before the running flag settles.
         * Preserve the full OBJ capture, including skull slots 124..127,
         * instead of rebinding it to the gameplay weapon surface below. */
        s.weapon_motion = (DoomWeaponMotion){0};
        return;
    }
    if (!WeaponGameplay(ppu)) {
        s.weapon_motion = (DoomWeaponMotion){0};
        if(!NativeMenu())s.weapon_tile_count = 0;
        return;
    }
    memset(s.weapon, 0, sizeof(s.weapon));
    PpuBindOverlaySurface(ppu, kPpuOverlaySource_Obj, (uint8_t *)s.weapon,
                          kPpuBufWidth * sizeof(uint32_t));
    PpuSetOverlayCapture(ppu, kPpuOverlaySource_Obj,
                         0, kNativeViewY, 256, DOOM_VIEW_HEIGHT, 0);
    PpuSetOverlayOamRange(ppu, 32, 96);
}

void DoomRendererEndSimFrame(unsigned number)
{
    (void)number;
    s.field++;
    const unsigned previous_weapon_field = s.weapon_motion.changed_field;
    if (WeaponGameplay(s.overlay_ppu) && s.weapon_pose_seen)
    {
        DoomWeaponCapture(&s.weapon_motion, s.weapon_anchor_x,
                          s.weapon_anchor_y, s.weapon_artwork, s.field, s.interval);
        if(s.weapon_tile_count) {
            s.menu_weapon_count=s.weapon_tile_count;
            s.menu_weapon_palette_mask=s.weapon_palette_mask;
            memcpy(s.menu_weapon_tiles,s.weapon_tiles,s.weapon_tile_count*sizeof(*s.weapon_tiles));
        }
    }
    else {
        s.weapon_motion = (DoomWeaponMotion){0};
        if(!NativeMenu())s.weapon_tile_count = 0;
    }
    if (s.weapon_motion.valid &&
        s.weapon_motion.changed_field != previous_weapon_field)
        s.stats.weapon_updates++;
}

static void RestartPrivateTask(SuperFx *fx, unsigned address)
{
    fx->r[15].data = (uint16_t)address;
    fx->r[15].modified = false;
    fx->pipeline = 1; /* STOP leaves a pipeline NOP before the next task. */
    fx->pipeline_pc = UINT32_MAX;
    fx->sfr |= kGsuGo;
    fx->enhancement_mode = kSuperFxEnhancement_PresentationReplay;
}

static void NormalizeWallLighting(SuperFx *fx, uint32_t pc, void *context)
{
    (void)pc;
    const RenderJob *job = context;
    const unsigned scale_address = superfx_reg(fx, 9);
    if (scale_address + 7 >= fx->ram_size) return;
    /* plwScale/ScaleF are consumed only by lighting at this point. Geometry
     * has already been traced; the texture stage replaces these with bank
     * and texture-address fields before drawing (rltracew4.a/rltracew5.a). */
    const double source_x = fx->ram[scale_address + 6] * 2;
    const unsigned scale = DoomNormalizeLightingScale(superfx_reg(fx, 3),
        ReadWord(fx->ram, scale_address + 1),
        DoomLightingScaleRatio(source_x, job->yaw * (DOOM_SIDE_YAW / 0x2000)));
    superfx_set_reg(fx, 3, scale >> 15);
    WriteWord(fx->ram, scale_address + 1, scale & 0x7fff);
}

static void NormalizeObjectLighting(SuperFx *fx, uint32_t pc, void *context)
{
    (void)pc;
    const RenderJob *job = context;
    const unsigned object = (uint16_t)(superfx_reg(fx, 11) - 1);
    if (object + 8 >= fx->ram_size) return;
    const int depth = (int16_t)ReadWord(fx->ram, object);
    const int x = (int16_t)ReadWord(fx->ram, object + 6);
    const double yaw = job->yaw * (DOOM_SIDE_YAW / 0x2000);
    const double common_depth = depth * cos(yaw) - x * sin(yaw);
    if (depth <= 0 || common_depth <= 0) return;
    const unsigned scale = DoomNormalizeLightingScale(superfx_reg(fx, 3),
        superfx_reg(fx, 2), depth / common_depth);
    /* Keep the object group's geometry scale in RAM untouched. These two
     * registers survive only through its colour-map calculation. */
    superfx_set_reg(fx, 2, scale & 0x7fff);
    superfx_set_reg(fx, 3, scale >> 15);
}

#ifdef DOOM_SINGLE_VIEW_PROBE
static void SingleViewObserveNativeLight(SuperFx *fx,int yaw);
static void SingleViewObjectLightHook(SuperFx *fx,uint32_t pc,void *context) {
    const RenderJob *job=context;
    if(job->yaw)NormalizeObjectLighting(fx,pc,context);
    SingleViewObserveNativeLight(fx,job->yaw);
}
#endif

static void RecordFloorPixel(SuperFx *fx, uint32_t pc, void *context)
{
    (void)pc;
    RenderJob *job = context;
    /* Sky uses a different plot loop. Invulnerability uses the special map
     * at FE00 and must keep its original remapped colours. */
    if (superfx_reg(fx, 9) == 0xfe00) return;
    const unsigned pointer = superfx_reg(fx, 11);
    if (pointer < 2 || pointer > fx->ram_size) return;
    const uint16_t texture = ReadWord(fx->ram, pointer - 2);
    if (texture < kSectorData || texture >= kSectorData + kMaxSectors * kSectorSize)
        return;
    const unsigned component = (texture - kSectorData) % kSectorSize;
    if (component != 8 && component != 9) return;
    const unsigned x = superfx_reg(fx, 1), y = superfx_reg(fx, 2);
    if (x + 1 >= 72 || y >= DOOM_VIEW_HEIGHT || job->third >= 3) return;
    const unsigned offset = y * DOOM_VIEW_WIDTH + job->third * 72 + x;
    job->floors[offset] = job->floors[offset + 1] = texture;
    job->floor_used[(texture - kSectorData) / kSectorSize] |= 1u << (component - 8);
}

static void MaskObjectPixel(SuperFx *fx, uint32_t pc, void *context)
{
    (void)pc;
    RenderJob *job = context;
    if (!fx->colr && !(fx->por & 1)) return;
    const unsigned x = superfx_reg(fx, 1), y = superfx_reg(fx, 2);
    if (x >= 72 || y >= DOOM_VIEW_HEIGHT || job->third >= 3) return;
    const unsigned offset = y * DOOM_VIEW_WIDTH + job->third * 72 + x;
    job->floors[offset] = 0;
    if (job->objects) job->objects[offset] = 1;
    /* The second PLOT is the conditional branch's delay-slot instruction,
     * so it executes even for the final pixel in the object strip. */
    if (x + 1 < 72) {
        job->floors[offset + 1] = 0;
        if (job->objects) job->objects[offset + 1] = 1;
    }
}

static void RecordMessagePixel(SuperFx *fx, uint32_t pc, void *context)
{
    (void)pc;
    RenderJob *job=context;
    unsigned x=superfx_reg(fx,1),y=superfx_reg(fx,2);
    if(job->messages && fx->colr && x<72 && y<DOOM_VIEW_HEIGHT && job->third<3) {
        job->messages[y*DOOM_VIEW_WIDTH+job->third*72+x]=fx->colr;
        /* RLText loads each glyph pixel separately with transparency on.
         * Suppress its PLOT on this private replay only. The underlying
         * world stays intact for pitch and reflection, then the HUD pass
         * draws the captured glyph once in screen coordinates. */
        fx->colr = 0;
    }
}

static void RecordSkyPixel(SuperFx *fx, uint32_t pc, void *context)
{
    (void)pc;
    RenderJob *job = context;
    const unsigned x = superfx_reg(fx, 1), y = superfx_reg(fx, 2);
    if (x + 1 >= 72 || y >= DOOM_VIEW_HEIGHT || job->third >= 3) return;
    /* R5 is the sky address OR-mask computed by the original episode logic.
     * Preserve that decision rather than imposing a host episode mapping. */
    const unsigned sky = superfx_reg(fx, 5) & 0x4000
        ? kDoomSky2Surface : kDoomSky1Surface;
    if (job->resolution_scene) job->resolution_scene->sky2 = sky == kDoomSky2Surface;
    const unsigned offset = y * DOOM_VIEW_WIDTH + job->third * 72 + x;
    job->floors[offset] = job->floors[offset + 1] = (uint16_t)sky;
}

static void FinishHostGeometryBuild(SuperFx *fx,uint32_t pc,void *context) {
    (void)pc;(void)context;
    /* BSP, vertices and native visible lists are complete. The following
     * native-resolution strip trace is replaced by the host rasterizer. */
    superfx_hook_redirect(fx,0xc833); /* STOP at c833 retires with prefetched PC c835. */
}
static bool RunPrivateTask(RenderJob *job, SuperFx *source, SuperFx *result,
                           unsigned stop_pc)
{
    source->enhancement_mode = kSuperFxEnhancement_PresentationReplay;
    const uint64_t before = source->instruction_count;
    *result = *source; /* Invalid-input rejection can leave result untouched. */
#ifdef DOOM_PROFILE_RENDERER
    const unsigned entry = source->r[15].data;
    const double replay_start = RendererMilliseconds();
#endif
    bool completed;
    if(job->inputs.reduced_build>1 && stop_pc==0xc835) {
        const SuperFxReplayPcHook hooks[]={{0xc818,FinishHostGeometryBuild,job}};
        completed=superfx_replay_snapshot_with_history(source,job->ram,result,hooks,1,false);
    } else if (job->yaw || job->floors || job->messages) {
        const bool draw = source->r[15].data == kDrawA ||
            source->r[15].data == kDrawB || source->r[15].data == kDrawC ||
            source->r[15].data == kMiscA || source->r[15].data == kMiscB || source->r[15].data == kMiscC;
        const SuperFxReplayPcHook build_hooks[] = {
            {kWallLightScale, NormalizeWallLighting, job},
#ifdef DOOM_SINGLE_VIEW_PROBE
            {kObjectLightScale, SingleViewObjectLightHook, job},
#else
            {kObjectLightScale, NormalizeObjectLighting, job},
#endif
        };
        const SuperFxReplayPcHook draw_hooks[] = {
            {kFloorPlot, RecordFloorPixel, job},
            {kObjectPlotUnique, MaskObjectPixel, job},
            {kObjectPlotRepeat, MaskObjectPixel, job},
            {kSkyPlot, RecordSkyPixel, job},
            {0xe5ad, RecordMessagePixel, job},
            {0xe5b0, RecordMessagePixel, job},
            {0xe5b3, RecordMessagePixel, job},
            {0xe5b6, RecordMessagePixel, job},
            {0xe5b9, RecordMessagePixel, job},
            {0xe5bc, RecordMessagePixel, job},
            {0xe5bf, RecordMessagePixel, job},
            {0xe5c2, RecordMessagePixel, job},
        };
        /* Native 4:3 replay can need text without any surface metadata.
         * In that case the floor and object hooks have no output buffers. */
        const unsigned first = job->floors ? 0 : 4;
        const unsigned count = sizeof(draw_hooks)/sizeof(draw_hooks[0]) - first;
#ifdef DOOM_SINGLE_VIEW_PROBE
        completed = superfx_replay_snapshot_with_history(source, job->ram, result,
            draw ? draw_hooks + first : job->yaw ? build_hooks : build_hooks+1,
            draw ? count : job->yaw ? 2 : 1, false);
#else
        completed = superfx_replay_snapshot_with_history(source, job->ram, result,
            draw ? draw_hooks + first : job->yaw ? build_hooks : NULL,
            draw ? count : job->yaw ? 2 : 0, false);
#endif
    } else {
        completed = superfx_replay_snapshot_with_history(source, job->ram, result,
                                                         NULL, 0, false);
    }
#ifdef DOOM_PROFILE_RENDERER
    const double replay_elapsed = RendererMilliseconds() - replay_start;
    if (entry == kDrawA || entry == kDrawB || entry == kDrawC ||
        entry == kMiscA || entry == kMiscB || entry == kMiscC)
        job->profile_draw += replay_elapsed;
    else job->profile_build += replay_elapsed;
#endif
    /* A missing engine callback can jump to the ROM's zero-page STOP. GO
     * clearing alone does not prove that the geometry or picture finished. */
    const bool ok = completed && result->pbr == 0 &&
        result->r[15].data == stop_pc;
    const uint64_t executed = result->instruction_count >= before
        ? result->instruction_count - before : 0;
    job->instructions += executed;
    if (!ok) {
        const Camera camera = ReadCamera(job->ram);
        snprintf(job->diagnostic, sizeof(job->diagnostic),
            "[doom-replay-failed] field=%u captured=%u "
            "entry=%02x:%04x pipeline=%08x stop=%02x:%04x expected=%04x sfr=%04x "
            "instructions=%llu camera=%d,%d,%d,%04x sectors=%u "
            "pending=%04x/%02x/%u automap=%u\n",
            s.field, s.captured_field, source->pbr, source->r[15].data,
            source->pipeline_pc, result->pbr, result->r[15].data, stop_pc, result->sfr,
            (unsigned long long)executed, camera.x, camera.y, camera.z,
            camera.angle, ReadWord(job->ram, kSectorCount), source->ramar,
            source->ramdr, source->ramcl, ReadWord(job->ram, kAutoMap));
    }
    return ok;
}

static uint64_t SpreadPlaneBits(uint8_t plane)
{
    /* Put each plane bit in its own byte, without a table or shared mutable
     * initialization. All eight pixels then share one load per bitplane. */
    uint64_t bits = plane;
    bits = (bits | (bits << 28)) & UINT64_C(0x0000000f0000000f);
    bits = (bits | (bits << 14)) & UINT64_C(0x0003000300030003);
    return (bits | (bits << 7)) & UINT64_C(0x0101010101010101);
}

static void DecodeThird(const SuperFx *fx, uint8_t *picture, unsigned third)
{
    /* 8bpp GSU pixels, SCMR height=160: tile columns are 20 tiles apart.
     * Each A/B/C draw reuses native columns 0..71 in this same buffer. */
    const unsigned base = (unsigned)fx->scbr << 10;
    for (unsigned y = 0; y < DOOM_VIEW_HEIGHT; y++) {
        for (unsigned x = 0; x < DOOM_VIEW_WIDTH / 3; x += 8) {
            const unsigned tile = (x / 8) * 20 + y / 8;
            const unsigned address = base + tile * 64 + (y & 7) * 2;
            uint64_t colors = 0;
            for (unsigned plane = 0; plane < 8; plane++)
                colors |= SpreadPlaneBits(fx->ram[(address + (plane / 2) * 16 +
                                   (plane & 1)) & fx->ram_mask]) << plane;
            uint8_t *out = picture + y * DOOM_VIEW_WIDTH + third * 72 + x;
            /* Explicit byte order works on either host endian, and requires
             * no alignment from the destination framebuffer. */
            for (unsigned pixel = 0; pixel < 8; pixel++)
                out[pixel] = (uint8_t)(colors >> ((7 - pixel) * 8));
        }
    }
}

static int16_t InterpolateCoordinate(int16_t previous, int16_t current,
                                     double fraction)
{
    return (int16_t)lround(previous + ((int)current - previous) * fraction);
}

static void InterpolateSectors(uint8_t *work_ram, double fraction, const RenderInputs *inputs)
{
    if (!inputs->has_previous || !inputs->interpolation || fraction >= 1) return;
    /* Heights may change independently of the camera (doors and lifts).
     * Use the same presentation time for both endpoints of every opening. */
    unsigned count = ReadWord(inputs->ram, kSectorCount);
    if (count > kMaxSectors) return;
    for (unsigned sector = 0; sector < count; sector++) {
        const unsigned address = kSectorData + sector * kSectorSize;
        for (unsigned component = 2; component <= 4; component += 2) {
            const int16_t previous = (int16_t)ReadWord(inputs->previous_ram,
                                                     address + component);
            const int16_t current = (int16_t)ReadWord(inputs->ram,
                                                    address + component);
            if (abs((int)current - previous) <= 128)
                WriteWord(work_ram, address + component,
                          (uint16_t)InterpolateCoordinate(previous, current,
                                                          fraction));
        }
    }
}

/* Native BSP point-side query, on immutable map data. Presentation can cross
 * a portal without leaving a projectile linked to the wrong sector. */
static const uint8_t *PresentationMapBytes(const uint8_t *rom,size_t size,
                                          unsigned bank,unsigned address,unsigned count) {
    if(bank>=0x60 || address>65535 || count>65536-address ||
       (bank<0x40 && count>0x8000-(address&0x7fff)))return NULL;
    unsigned offset=DoomResolutionRomAddress(bank,address);
    return offset<=size && count<=size-offset ? rom+offset : NULL;
}
static bool PresentationPointSector(const uint8_t *ram,const uint8_t *rom,size_t size,
                                    int16_t x,int16_t y,unsigned *sector) {
    if(!rom)return false;
    unsigned count=ReadWord(ram,kSectorCount),base=ReadWord(ram,0x7c),node=ReadWord(ram,0x80);
    unsigned bank=ram[0x7e],areas=ReadWord(ram,0x82);
    if(!count || count>kMaxSectors || node>=0x8000)return false;
    for(unsigned visits=0;visits<4096;visits++) {
        const uint8_t *p=PresentationMapBytes(rom,size,bank,(base+node)&65535,28);
        if(!p)return false;
        int16_t dy=(int16_t)((uint16_t)y-ReadWord(p,0));
        int16_t dx=(int16_t)((uint16_t)x-ReadWord(p,4));
        uint32_t side=(uint32_t)((int32_t)(int16_t)ReadWord(p,2)*dy)-
                      (uint32_t)((int32_t)(int16_t)ReadWord(p,6)*dx);
        node=ReadWord(p,(side>>31)?26:16);
        if(node&0x8000) {
            p=PresentationMapBytes(rom,size,bank,(areas+node)&65535,4);
            if(!p || p[3]>=count)return false;
            *sector=p[3];return true;
        }
    }
    return false;
}
static bool ProjectileType(unsigned type) {return type>=64 && type<=68;}
static bool InterpolatedObjectPose(const uint8_t *now,const uint8_t *before,
    const SuperFx *snapshot,unsigned object,double fraction,int16_t pose[3],unsigned *sector) {
    if(ReadWord(now,object)==0xffff || ReadWord(before,object)==0xffff ||
       now[object+5]!=before[object+5])return false;
    bool projectile=ProjectileType(now[object+5]);
    unsigned flags=now[object+4]^before[object+4];
    /* The native first-flight speed flag is not an allocation change. A new
     * projectile state (impact/explosion), however, is a hard endpoint. */
    if((flags & (projectile ? ~1u : ~0u)) ||
       (projectile && ReadWord(now,object+28)!=ReadWord(before,object+28)))return false;
    bool crossing=now[object+22]!=before[object+22];
    if(crossing && !projectile)return false;
    static const unsigned offsets[]={8,12,14};
    for(unsigned j=0;j<3;j++) {
        int16_t a=(int16_t)ReadWord(before,object+offsets[j]);
        int16_t b=(int16_t)ReadWord(now,object+offsets[j]);
        if(projectile && abs((int)b-a)>256)return false;
        pose[j]=abs((int)b-a)<=256 ? InterpolateCoordinate(a,b,fraction) : b;
    }
    *sector=now[object+22];
    return !crossing || PresentationPointSector(now,snapshot->rom,snapshot->rom_size,
                                               pose[0],pose[1],sector);
}
static bool PresentationLinkedObject(unsigned object) {
    unsigned fixed=kObjects+kMaxObjects*kObjectSize;
    return (object>=kObjects && object<fixed && (object-kObjects)%kObjectSize==0) ||
           (object>=fixed && object<fixed+180*8 && (object-fixed)%8==0);
}
static bool RelinkPresentationObject(uint8_t *ram,unsigned object,unsigned sector) {
    unsigned count=ReadWord(ram,kSectorCount),old=ram[object+22];
    if(sector==old)return true;
    if(!count || count>kMaxSectors || sector>=count || old>=count)return false;
    unsigned next=ReadWord(ram,object),previous=ReadWord(ram,object+2);
    unsigned old_head=kSectorData+old*kSectorSize+12;
    unsigned new_head=kSectorData+sector*kSectorSize+12,head=ReadWord(ram,new_head);
    if(next==object || previous==object || head==object ||
       (next && (!PresentationLinkedObject(next) || ReadWord(ram,next+2)!=object)) ||
       (previous && !PresentationLinkedObject(previous)) ||
       ReadWord(ram,previous ? previous : old_head)!=object ||
       (head && (!PresentationLinkedObject(head) || ReadWord(ram,head+2)!=0)))return false;
    WriteWord(ram,previous ? previous : old_head,next);
    if(next)WriteWord(ram,next+2,previous);
    WriteWord(ram,object,head);WriteWord(ram,object+2,0);
    if(head)WriteWord(ram,head+2,object);
    WriteWord(ram,new_head,object);ram[object+22]=(uint8_t)sector;
    return true;
}
static void InterpolateObjects(uint8_t *work_ram,double fraction,const RenderInputs *inputs)
{
    if(!inputs->has_previous || !inputs->interpolation || fraction>=1)return;
    const unsigned camera_object=CameraObject(inputs->ram);
    for(unsigned i=0;i<kMaxObjects;i++) {
        unsigned object=kObjects+i*kObjectSize,sector;int16_t pose[3];
        if(object==camera_object || !InterpolatedObjectPose(inputs->ram,inputs->previous_ram,
            &inputs->snapshot,object,fraction,pose,&sector))continue;
        /* Only the private replay's lists and pose are changed. Never move a
         * native object or interpolate an unchecked sector membership. */
        if(!RelinkPresentationObject(work_ram,object,sector))continue;
        WriteWord(work_ram,object+8,(uint16_t)pose[0]);
        WriteWord(work_ram,object+12,(uint16_t)pose[1]);
        WriteWord(work_ram,object+14,(uint16_t)pose[2]);
        WriteWord(work_ram,object+20,DoomInterpolateAngle(ReadWord(inputs->previous_ram,object+20),
                                                       ReadWord(inputs->ram,object+20),fraction));
    }
}

static uint64_t SceneKey(double fraction)
{
    /* Compare the actual integer coordinates consumed by the original GSU,
     * so a faster display can reuse a picture between subpixel changes. */
    uint64_t key = 1469598103934665603ull;
    if (!s.scene_motion || !s.has_previous || !s.interpolation) return key;
    unsigned count = ReadWord(s.ram, kSectorCount);
    if (count > kMaxSectors) count = 0;
    for (unsigned i = 0; i < count; i++) {
        for (unsigned component = 2; component <= 4; component += 2) {
            const unsigned a = kSectorData + i * kSectorSize + component;
            const int16_t before = (int16_t)ReadWord(s.previous_ram, a);
            const int16_t now = (int16_t)ReadWord(s.ram, a);
            const uint16_t value = abs((int)now - before) <= 128
                ? (uint16_t)InterpolateCoordinate(before, now, fraction)
                : (uint16_t)now;
            key = (key ^ value) * 1099511628211ull;
        }
    }
    const unsigned camera_object=CameraObject(s.ram);
    for(unsigned i=0;i<kMaxObjects;i++) {
        unsigned object=kObjects+i*kObjectSize,sector;int16_t pose[3];
        if(object==camera_object || !InterpolatedObjectPose(s.ram,s.previous_ram,&s.snapshot,
            object,fraction,pose,&sector))continue;
        for(unsigned j=0;j<3;j++)key=(key^(uint16_t)pose[j])*1099511628211ull;
        key=(key^sector)*1099511628211ull;
        key=(key^DoomInterpolateAngle(ReadWord(s.previous_ram,object+20),
                                    ReadWord(s.ram,object+20),fraction))*1099511628211ull;
    }
    return key;
}

static void SaveReplayFailure(const RenderJob *job)
{
    static bool written;
    const char *path = getenv("DOOM_RENDER_FAILURE_DUMP");
#ifdef DOOM_DIAGNOSTIC_BUILD
    static bool snapshot_written;
    const char *capture=getenv("DOOM_RENDER_SNAPSHOT_DUMP");
    if(capture && *capture) {
        const char *field=getenv("DOOM_RENDER_SNAPSHOT_FIELD");
        if(snapshot_written || job->yaw || s.field<(unsigned)(field ? strtoul(field,NULL,10) : 1500))return;
        path=capture;
        snapshot_written=true;
    }
#endif
    if (written || !path || !*path) return;
    FILE *file = fopen(path, "wb");
    if (!file) return;
    /* Local, same-build diagnostic fixture. Pointer values are replaced by
     * the replay probe; no authentic game memory is ever loaded from it. */
    const uint32_t size = sizeof(SuperFx);
    fwrite("DOOMRPL1", 1, 8, file);
    fwrite(&size, sizeof(size), 1, file);
    fwrite(&job->inputs.snapshot, sizeof(job->inputs.snapshot), 1, file);
    fwrite(job->inputs.ram, 1, job->inputs.snapshot.ram_size, file);
    fwrite(job->inputs.has_previous ? job->inputs.previous_ram : job->inputs.ram,
           1, job->inputs.snapshot.ram_size, file);
    fwrite(&job->camera, sizeof(job->camera), 1, file);
    fwrite(&job->fraction, sizeof(job->fraction), 1, file);
    fwrite(&job->yaw, sizeof(job->yaw), 1, file);
    fwrite(&job->inputs.has_previous, sizeof(job->inputs.has_previous), 1, file);
    fclose(file);
    written = true;
}

static bool NeedsResolutionScene(void)
{
    /* A level native-resolution view already contains the complete world.
     * Geometry, UVs and pixel masks are needed only for a host raster pass.
     * Keep vertical look armed without collecting them until pitch changes. */
    return s.resolution_scale > 1 || s.widescreen || DoomRotationsEnabled() ||
        (s.look_enabled && s.horizon_offset != 0);
}

static RenderInputs CurrentRenderInputs(void)
{
    return (RenderInputs){s.snapshot, s.ram, s.previous_ram, s.has_previous,
        s.interpolation, s.snapshot_map, NeedsResolutionScene(), s.resolution_scale};
}

static void PrepareRenderJob(RenderJob *job)
{
    job->inputs = CurrentRenderInputs();
    unsigned view = job->picture == s.pictures[0] ? 0 : job->picture == s.pictures[1] ? 1 : 2;
    if (!job->yaw) job->message_buffer = s.message_pixels;
    if (job->inputs.metadata) {
        job->resolution_scene = &s.resolution_scenes[view];
        job->floors = s.floors[view]; job->floor_used = s.floor_used[view];
        job->objects = s.object_pixels[view];
        if (!job->yaw) job->messages = job->message_buffer;
    }
}

#ifndef DOOM_DIRECT_HOST_GEOMETRY_DEFAULT
#define DOOM_DIRECT_HOST_GEOMETRY_DEFAULT 0
#endif
static bool DirectGeometryEnabled(void) {
    const char *setting=getenv("DOOM_DIRECT_HOST_GEOMETRY");
    return setting ? !strcmp(setting,"1") : DOOM_DIRECT_HOST_GEOMETRY_DEFAULT!=0;
}
/* Only the reduced centre job can take this path. RenderViews excludes
 * live multiplayer, menus and automap, and retries the original three
 * cameras when the scene cannot be reconstructed completely. */
static bool PrepareHostGeometry(RenderJob *job, const SuperFx *snapshot, SuperFx *result) {
    const Camera camera = job->camera;
    const int yaw = job->yaw;
    if (job->inputs.reduced_build > 1 && DirectGeometryEnabled() && job->inputs.widescreen &&
        job->inputs.resolution_scale > 1 && !yaw && !job->inputs.snapshot_map && job->resolution_scene &&
        snapshot->ram_size >= 0x10000 && snapshot->rom_size >= 0x200000) {
        static const uint8_t sine_start[] = {0x00, 0x00, 0xc9, 0x00, 0x92, 0x01, 0x5b, 0x02};
        static const uint8_t cosine_start[] = {0xff, 0x7f, 0xff, 0x7f, 0xfd, 0x7f, 0xfa, 0x7f};
        static const uint8_t rotation_sine[] = {0xf0, 0xd1, 0xe4, 0x1e, 0x51, 0xef, 0xde, 0x3d};
        static const uint8_t rotation_cosine[] = {0xf0, 0xd1, 0xe6, 0x1e, 0x51, 0xef, 0xde, 0x15};
        if (!memcmp(snapshot->rom + 0xae4d1, sine_start, sizeof(sine_start)) &&
            !memcmp(snapshot->rom + 0xae6d1, cosine_start, sizeof(cosine_start)) &&
            !memcmp(snapshot->rom + 0x3c7b, rotation_sine, sizeof(rotation_sine)) &&
            !memcmp(snapshot->rom + 0x3c87, rotation_cosine, sizeof(rotation_cosine))) {
            unsigned off = (0x200 - ((camera.angle >> 6) << 1)) & 0x7fe;
            WriteWord(job->ram, 0x0e, ReadWord(snapshot->rom, 0xae4d1 + off));
            WriteWord(job->ram, 0x10, ReadWord(snapshot->rom, 0xae6d1 + off));
            *result = *snapshot;
            result->ram = job->ram;
            DoomResolutionScene *scene = job->resolution_scene;
            scene->count = scene->sprite_count = 0;
            scene->rays_ready = false;
            scene->ray_limit = 1.125;
            scene->plane_scale = 0;
            scene->view_z = camera.z;
            scene->light_adjust = job->ram[0x67];
            scene->invulnerable = ReadWord(job->ram, 0x40) != 0;
            scene->sky2 = (ReadWord(job->ram, 0x7a) & 2) != 0;
            memcpy(scene->sectors, job->ram + kSectorData, sizeof(scene->sectors));
            return true;
        }
    }
    return false;
}

static void ExecuteRenderJob(RenderJob *job)
{
#ifdef DOOM_PROFILE_RENDERER
    const double job_start = RendererMilliseconds();
#endif
    const Camera camera = job->camera;
    const double fraction = job->fraction;
    const int yaw = job->yaw;
    /* Inputs and outputs are explicit so workers never read live state. */
#ifdef DOOM_RENDERER_SYNCHRONOUS
    if (!job->inputs.ram) PrepareRenderJob(job); /* Standalone replay probes. */
#endif
    if (job->message_buffer) {
        memset(job->message_buffer, 0, DOOM_VIEW_WIDTH * DOOM_VIEW_HEIGHT);
        /* Level, native-resolution cameras normally skip all PLOT hooks. */
        if (!yaw && ReadWord(job->inputs.ram, kMessageCount))
            job->messages = job->message_buffer;
    }
    if (job->resolution_scene) {
        job->resolution_scene->count = 0;
        job->resolution_scene->sprite_count = 0;
        memset(job->objects, 0, DOOM_VIEW_WIDTH * DOOM_VIEW_HEIGHT);
    }
    SuperFx source = job->inputs.snapshot, result;
    if(job->inputs.reduced_build>1) {
        static const uint8_t build_stop[]={0x3d,0x98,0x01,0x00,0x01,0x00};
        if(source.rom_size<0x4836 || memcmp(source.rom+0x4830,build_stop,sizeof(build_stop)))
            job->inputs.reduced_build=0;
    }
    if(job->inputs.snapshot_map)RestartPrivateTask(&source,kBsp);
    if (job->floors) {
        memset(job->floors, 0, DOOM_VIEW_WIDTH * DOOM_VIEW_HEIGHT * sizeof(uint16_t));
        memset(job->floor_used, 0, kMaxSectors);
    }
    memcpy(job->ram, job->inputs.ram, source.ram_size);
    if(job->inputs.snapshot_map)WriteWord(job->ram,kAutoMap,0);
    InterpolateSectors(job->ram, fraction, &job->inputs);
    InterpolateObjects(job->ram, fraction, &job->inputs);
    WriteWord(job->ram, kViewX, (uint16_t)camera.x);
    WriteWord(job->ram, kViewY, (uint16_t)camera.y);
    WriteWord(job->ram, kViewZ, (uint16_t)camera.z);
    /* The single-player engine assumes its own player is at the view origin.
     * A camera between native endpoints can otherwise see the newer player
     * object and enter the unused multiplayer player-sprite callback (NULL
     * in the retail cartridge), stopping the build before floors are valid.
     * Keep that private player at its own presentation camera; world objects
     * and authentic simulation state remain independent. */
    unsigned camera_object=CameraObject(job->ram);
    WriteWord(job->ram, camera_object + 8, (uint16_t)camera.x);
    WriteWord(job->ram, camera_object + 12, (uint16_t)camera.y);
    /* Positive screen yaw turns right; guest angles increase to the left. */
    WriteWord(job->ram, kViewAngle, (uint16_t)(camera.angle - yaw));
    if (yaw)
        WriteWord(job->ram, kMessageCount, 0); /* Keep messages on main view. */
    if (!PrepareHostGeometry(job, &source, &result)) {
        if (!RunPrivateTask(job, &source, &result, 0xc835)) goto done;
        if (job->resolution_scene) {
#ifdef DOOM_PROFILE_RENDERER
            const double metadata_start = RendererMilliseconds();
#endif
            DoomResolutionCapture(job->resolution_scene, job->ram, result.ram_size,
                                  camera.z, result.rom, result.rom_size);
            if(job->inputs.resolution_scale<=1)
                DoomResolutionCaptureUv(job->resolution_scene, job->ram, result.ram_size, result.rom, result.rom_size);
            DoomResolutionCaptureSpritesMode(job->resolution_scene, job->ram, result.ram_size, result.rom, result.rom_size, !job->inputs.native_sprites);
#ifdef DOOM_PROFILE_RENDERER
            job->profile_metadata += RendererMilliseconds() - metadata_start;
#endif
        }
    }

    /* High-resolution walls, planes and objects are sampled by the host.
     * Retain native BUILD and message/face stages, but avoid drawing the
     * same world a second time at 216x144. The override is a test oracle. */
    static const uint8_t misc_a[]={0x3d,0xa0,0x10,0xe0,0x0b,0x0d,0x01};
    static const uint8_t misc_b[]={0x3d,0xa0,0x10,0xe0,0x0b,0x0e,0x01};
    static const uint8_t misc_c[]={0x3d,0xa0,0x10,0xe0,0x0b,0x19,0xd0};
    /* Host-rendered widescreen retains the same native-draw test oracle.
     * All BSP/BUILD and miscellaneous message/face tasks remain unchanged. */
    const char *wide_host=getenv("DOOM_WIDE_HOST_DRAW");
    bool host_world=(job->inputs.resolution_scale>1 ||
        (job->inputs.widescreen && (!wide_host || !strcmp(wide_host,"1")))) && job->resolution_scene &&
        (!getenv("DOOM_HIGHRES_NATIVE_DRAW") || job->inputs.reduced_build) &&
        !memcmp(result.rom+(kMiscA&0x7fff),misc_a,sizeof(misc_a)) &&
        !memcmp(result.rom+(kMiscB&0x7fff),misc_b,sizeof(misc_b)) &&
        !memcmp(result.rom+(kMiscC&0x7fff),misc_c,sizeof(misc_c));
    job->host_world=host_world;
    if(host_world)job->resolution_scene->sky2=(ReadWord(job->ram,0x7a)&2)!=0;

    static const unsigned tasks[] = {kDrawA, kBuildB, kDrawB,
                                     kBuildC, kDrawC};
    static const unsigned stops[] = {0xe528, 0xc835, 0xe549, 0xc835, 0xe570};
    for (unsigned i = 0; i < sizeof(tasks) / sizeof(tasks[0]); i++) {
        /* The host samples the full recovered world and its own complete
         * sprite list. B/C only trace the other native-resolution strips;
         * their message/face tasks below are still run independently. */
        if(host_world && job->inputs.reduced_build &&
           (tasks[i]==kBuildB || tasks[i]==kBuildC))continue;
        source = result;
        /* The replay API requires source RAM and destination RAM to be
         * distinct. Registers/cache stay in source; the RAM seed is the
         * immutable capture while the private working RAM keeps each job's
         * writes for the following job. */
        source.ram = (uint8_t *)job->inputs.ram;
        const bool draw=tasks[i]==kDrawA || tasks[i]==kDrawB || tasks[i]==kDrawC;
        unsigned task=host_world && draw ? tasks[i]==kDrawA ? kMiscA : tasks[i]==kDrawB ? kMiscB : kMiscC : tasks[i];
        RestartPrivateTask(&source, task);
        if (!RunPrivateTask(job, &source, &result, stops[i])) goto done;
        if (job->resolution_scene && (tasks[i] == kBuildB || tasks[i] == kBuildC)) {
#ifdef DOOM_PROFILE_RENDERER
            const double metadata_start = RendererMilliseconds();
#endif
            if(job->inputs.resolution_scale<=1)DoomResolutionCaptureUv(job->resolution_scene, job->ram, result.ram_size, result.rom, result.rom_size);
            DoomResolutionCaptureSpritesMode(job->resolution_scene, job->ram, result.ram_size, result.rom, result.rom_size, !job->inputs.native_sprites);
#ifdef DOOM_PROFILE_RENDERER
            job->profile_metadata += RendererMilliseconds() - metadata_start;
#endif
        }
        if (draw) {
#ifdef DOOM_PROFILE_RENDERER
            const double decode_start = RendererMilliseconds();
#endif
            if(!host_world)DecodeThird(&result, job->picture, job->third);
#ifdef DOOM_PROFILE_RENDERER
            job->profile_decode += RendererMilliseconds() - decode_start;
#endif
            job->third++;
        }
    }
    job->success = true;
done:
#ifdef DOOM_PROFILE_RENDERER
    job->profile_total = RendererMilliseconds() - job_start;
#endif
    return;
}

static void MergeRenderJob(const RenderJob *job)
{
    /* Worker results, metrics and diagnostic files are published only after
     * all private cameras have joined. No worker writes renderer history. */
    s.stats.replay_instructions += job->instructions;
    if(getenv("DOOM_RENDER_PHASE_TIMING")) {
        static unsigned jobs,host_jobs;
        jobs++;host_jobs+=job->host_world;
        if(jobs%360==0)fprintf(stderr,"[doom-host-draw] jobs=%u bypassed=%u\n",jobs,host_jobs);
    }

#ifdef DOOM_PROFILE_RENDERER
    s.stats.profile_jobs++;
    s.stats.profile_job_ms += job->profile_total;
    s.stats.profile_build_ms += job->profile_build;
    s.stats.profile_draw_ms += job->profile_draw;
    s.stats.profile_metadata_ms += job->profile_metadata;
    s.stats.profile_decode_ms += job->profile_decode;
#ifdef DOOM_REPLAY_PROFILE
    if(s.stats.profile_jobs%360==0) {
        double jobs=(double)s.stats.profile_jobs;
        fprintf(stderr,"[doom-replay-profile] jobs=%llu total_ms=%.6f build_ms=%.6f draw_ms=%.6f metadata_ms=%.6f decode_ms=%.6f\n",
            (unsigned long long)s.stats.profile_jobs,s.stats.profile_job_ms/jobs,
            s.stats.profile_build_ms/jobs,s.stats.profile_draw_ms/jobs,
            s.stats.profile_metadata_ms/jobs,s.stats.profile_decode_ms/jobs);
    }
#endif

#endif
    if (job->success) s.stats.camera_passes++;
    else {
        if (getenv("DOOM_RENDER_STATS") && s.stats.failures < 32)
            fputs(job->diagnostic, stderr);
        SaveReplayFailure(job);
    }
}

static bool RenderCameraInto(Camera camera, double fraction, int yaw,
                              uint8_t *picture, uint8_t *ram, bool wide)
{
    RenderJob job = {0};
    job.camera = camera; job.fraction = fraction; job.yaw = yaw;
    job.picture = picture; job.ram = ram;
    if (yaw
#ifdef DOOM_SINGLE_VIEW_PROBE
        || getenv("DOOM_SINGLE_VIEW_NATIVE_ORACLE")
#endif
    ) {
        const unsigned view = picture == s.pictures[1] ? 1 : 2;
        const unsigned capture_view=yaw ? view : 0;
        job.floors = s.floors[capture_view];
        job.floor_used = s.floor_used[capture_view];
    }
    PrepareRenderJob(&job);
    job.inputs.widescreen=wide;
    ExecuteRenderJob(&job);
    MergeRenderJob(&job);
    return job.success;
}

static bool RenderCamera(Camera camera, double fraction, int yaw,
                          uint8_t *picture, bool wide)
{
    return RenderCameraInto(camera, fraction, yaw, picture, s.work_ram, wide);
}

#if defined(DOOM_SINGLE_VIEW_EXPERIMENT) || defined(DOOM_SINGLE_VIEW_PROBE)
#include "doom_single_view.inc"
#endif

#if defined(DOOM_SINGLE_VIEW_EXPERIMENT) || defined(DOOM_SINGLE_VIEW_PROBE)
static bool RenderSingleViewCamera(Camera camera,double fraction,unsigned reduced) {
    RenderJob job={0};job.camera=camera;job.fraction=fraction;
    job.picture=s.pictures[0];job.ram=s.work_ram;
    PrepareRenderJob(&job);job.inputs.widescreen=true;job.inputs.reduced_build=reduced;
    ExecuteRenderJob(&job);MergeRenderJob(&job);return job.success;
}
#endif

#ifndef DOOM_RENDERER_SYNCHRONOUS
static int RenderWorkerMain(void *context)
{
    RenderWorker *worker = context;
    for (;;) {
        DoomWaitSemaphore(worker->request);
        if (worker->shutdown) return 0;
        if(worker->raster)
            DrawResolutionRange(worker->dst,worker->pitch,worker->width,worker->scale,
                                worker->first,worker->last,s.widescreen && worker->width>256);
        else ExecuteRenderJob(&worker->job);
        DoomSignalSemaphore(worker->done);
    }
}

static void StopWorkers(void)
{
    for (unsigned i = 0; i < 2; i++)
        if (s.workers[i].thread) {
            s.workers[i].shutdown = true;
            DoomSignalSemaphore(s.workers[i].request);
        }
    for (unsigned i = 0; i < 2; i++) {
        RenderWorker *worker = &s.workers[i];
        if (worker->thread) SDL_WaitThread(worker->thread, NULL);
        if (worker->request) SDL_DestroySemaphore(worker->request);
        if (worker->done) SDL_DestroySemaphore(worker->done);
        memset(worker, 0, sizeof(*worker));
    }
    s.workers_unavailable = false;
}

static bool EnsureWorkers(void)
{
    if (s.workers_unavailable) return false;
    if (s.workers[0].thread && s.workers[1].thread) return true;
    for (unsigned i = 0; i < 2; i++) {
        RenderWorker *worker = &s.workers[i];
        worker->request = SDL_CreateSemaphore(0);
        worker->done = SDL_CreateSemaphore(0);
        if (worker->request && worker->done)
            worker->thread = SDL_CreateThread(RenderWorkerMain,
                i == 0 ? "doom-left-view" : "doom-right-view", worker);
        if (!worker->thread) {
            StopWorkers();
            s.workers_unavailable = true;
            return false;
        }
    }
    return true;
}
#else
static void StopWorkers(void) {}
#endif

static bool RenderViews(Camera camera, double fraction, bool wide)
{
    s.resolution_cache_valid=false;
    s.geometry_ready=false;
    bool center_already_rendered=false;
#ifdef DOOM_SINGLE_VIEW_EXPERIMENT
    const char *reference=getenv("DOOM_THREE_VIEW_REFERENCE");
    if(wide && s.resolution_scale>1 && s.configured_width>=256 && !s.match_view &&
       !s.snapshot_map && !NativeMenu() && !DoomMusicBusy() &&
       !(reference && !strcmp(reference,"1"))) {
        DoomResolutionSprite native_center[28];unsigned native_count=0;
        const char *reduced_setting=getenv("DOOM_SINGLE_VIEW_REDUCED_BUILD");
        unsigned reduced=reduced_setting ? (unsigned)strtoul(reduced_setting,NULL,10) : 2;
        if(reduced>2 || getenv("DOOM_HIGHRES_NATIVE_DRAW"))reduced=0;
        memset(s.resolution_scenes[0].sprites,0,sizeof(s.resolution_scenes[0].sprites));
        center_already_rendered=RenderSingleViewCamera(camera,fraction,reduced);
        if(center_already_rendered) {
            native_count=s.resolution_scenes[0].sprite_count;
            if(native_count>28)center_already_rendered=false;
            else memcpy(native_center,s.resolution_scenes[0].sprites,native_count*sizeof(*native_center));
        }
        if(center_already_rendered &&
           SingleViewCollectSprites(&s.resolution_scenes[0],s.work_ram,s.snapshot.rom,
               s.snapshot.rom_size,(s.configured_width-2.0*kNativeViewX)/2)) {
            s.resolution_scenes[1].count=s.resolution_scenes[2].count=0;
            s.resolution_scenes[1].sprite_count=s.resolution_scenes[2].sprite_count=0;
            DoomResolutionMergeViews(&s.geometry_scene,s.resolution_scenes,s.work_ram,
                s.snapshot.rom,s.snapshot.rom_size);
            unsigned unsupported=0;
            s.stats.recovered_edges=DoomResolutionRecoverEdgesChecked(&s.geometry_scene,
                s.resolution_scenes,s.work_ram,s.snapshot.rom,s.snapshot.rom_size,&unsupported);
            if(s.geometry_scene.count>=DOOM_RES_SEGMENTS)unsupported++;
#ifdef DOOM_DIAGNOSTIC_BUILD
            if(getenv("DOOM_SINGLE_VIEW_TEST_FORCE_FALLBACK"))unsupported++;
#endif
            if(!unsupported) {
                /* The native source puts LightAdjust at $67, immediately
                 * before AutoMapScale. Keep its lighting with this camera. */
                s.geometry_scene.light_adjust=s.work_ram[0x67];
                DoomResolutionPrepareRays(&s.geometry_scene);
                s.geometry_ready=true;s.stats.single_view_passes++;return true;
            }
        }
        /* Unsupported assets/capacity stay on the complete reference path;
         * never publish a partially discovered world. */
        s.stats.single_view_fallbacks++;s.geometry_ready=false;
        if(reduced)center_already_rendered=false; /* reference needs all native strip records */
        for(unsigned i=0;i<3;i++)memset(s.resolution_scenes[i].sprites,0,sizeof(s.resolution_scenes[i].sprites));
        if(center_already_rendered) {
            s.resolution_scenes[0].sprite_count=native_count;
            memcpy(s.resolution_scenes[0].sprites,native_center,native_count*sizeof(*native_center));
        }
    }
#endif
    if (!NeedsResolutionScene()) {
        for (unsigned i = 0; i < 3; i++) {
            s.resolution_scenes[i].count = 0;
            s.resolution_scenes[i].sprite_count = 0;
        }
    }
    if (!wide) {
        s.resolution_scenes[1].count=s.resolution_scenes[2].count=0;
        s.resolution_scenes[1].sprite_count=s.resolution_scenes[2].sprite_count=0;
        return RenderCamera(camera, fraction, 0, s.pictures[0], false);
    }
    for (unsigned i = 0; i < 2; i++) {
        if (!s.side_ram[i]) s.side_ram[i] = malloc(s.snapshot.ram_size);
        if (!s.side_ram[i]) return false;
    }
#ifndef DOOM_RENDERER_SYNCHRONOUS
    if (EnsureWorkers()) {
        /* Native execution and capture stay on the host thread. These jobs
         * share immutable ROM/endpoints and own disjoint GSU/RAM/pictures.
         * Every join completes before the host can run another native field. */
        for (unsigned i = 0; i < 2; i++) {
            RenderJob *job = &s.workers[i].job;
            s.workers[i].raster=false;
            memset(job, 0, sizeof(*job));
            job->camera = camera; job->fraction = fraction;
            job->yaw = i == 0 ? -0x2000 : 0x2000;
            job->picture = s.pictures[i + 1]; job->ram = s.side_ram[i];
            job->floors = s.floors[i + 1];
            job->floor_used = s.floor_used[i + 1];
            PrepareRenderJob(job);
            job->inputs.widescreen=wide;
            DoomSignalSemaphore(s.workers[i].request);
        }
        RenderJob center = {0};
        center.camera = camera; center.fraction = fraction;
        center.picture = s.pictures[0]; center.ram = s.work_ram;
        PrepareRenderJob(&center);
        center.inputs.widescreen=wide;
#ifdef DOOM_DIAGNOSTIC_BUILD
        if(getenv("DOOM_RENDER_SNAPSHOT_DUMP"))SaveReplayFailure(&center);
#endif
        if(!center_already_rendered)ExecuteRenderJob(&center);
        else center.success=true;
        for (unsigned i = 0; i < 2; i++) DoomWaitSemaphore(s.workers[i].done);
        if(!center_already_rendered)MergeRenderJob(&center);
        bool success = center.success;
        for (unsigned i = 0; i < 2; i++) {
            MergeRenderJob(&s.workers[i].job);
            success &= s.workers[i].job.success;
        }
        return success;
    }
#endif
    /* Platforms without worker resources retain the same isolated renderer. */
    return (center_already_rendered || RenderCamera(camera, fraction, 0, s.pictures[0], wide)) &&
        RenderCameraInto(camera, fraction, -0x2000, s.pictures[1], s.side_ram[0], wide) &&
        RenderCameraInto(camera, fraction, 0x2000, s.pictures[2], s.side_ram[1], wide);
}

#include "doom_async_renderer.inc"
#include "doom_async_triplet.inc"

static bool ColorWindowAt(const Ppu *ppu, unsigned x)
{
    const unsigned flags = GET_WINDOW_FLAGS(ppu, 5);
    bool a = (flags & kWindow1Enabled) &&
        x >= ppu->window1left && x <= ppu->window1right;
    bool b = (flags & kWindow2Enabled) &&
        x >= ppu->window2left && x <= ppu->window2right;
    if ((flags & (kWindow1Enabled | kWindow1Inversed)) ==
        (kWindow1Enabled | kWindow1Inversed)) a = !a;
    if ((flags & (kWindow2Enabled | kWindow2Inversed)) ==
        (kWindow2Enabled | kWindow2Inversed)) b = !b;
    if ((flags & (kWindow1Enabled | kWindow2Enabled)) ==
        (kWindow1Enabled | kWindow2Enabled)) {
        switch ((ppu->wbgobjlog >> 10) & 3) {
        case 0: return a || b;
        case 1: return a && b;
        case 2: return a != b;
        default: return a == b;
        }
    }
    return a || b;
}

static bool WindowCondition(unsigned mode, bool inside)
{
    return mode == 3 || (mode == 1 && !inside) || (mode == 2 && inside);
}

void DoomRendererObserveLine(const Ppu *ppu, unsigned line, void *context)
{
    (void)context;
    if (DoomMusicBusy()) return;
    if ((!Gameplay(ppu) && !WeaponGameplay(ppu) && !NativeMenu() && !(s.map_hooks && MapActive())) || line <= kNativeViewY ||
        line > kNativeViewY + DOOM_VIEW_HEIGHT) return;
    const unsigned row = line - 1 - kNativeViewY;
    s.visible_rows[row] = !PPU_forcedBlank(ppu) && PPU_mode(ppu) == 3 &&
        (ppu->screenEnabled[0] & 1);
    if (!s.visible_rows[row]) return;
    s.scene_brightness=PPU_brightness(ppu);
    if (WeaponGameplay(ppu) && row == 0 && (ppu->oam[64] >> 8) != 0) {
        /* Slot 32 anchors the game's weapon tile group. Read its actual
         * scanout position instead of the visible bounding box: Doom hides
         * lower tiles at the HUD edge, which changes coverage while bobbing.
         * Track tile layout, not positions. New artwork is always drawn from
         * the current native overlay, without blending animation frames. */
        s.weapon_anchor_x = ppu->oam[64] & 255;
        if (ppu->highOam[8] & 1) s.weapon_anchor_x -= 256;
        s.weapon_anchor_y = ppu->oam[64] >> 8;
        /* Doom's invisibility path clears OBJ priority and toggles it back
         * near expiry. Follow the actual displayed mode, including blinking. */
        s.weapon_translucent = (ppu->oam[65] & 0x3000) == 0;
        uint64_t hash = UINT64_C(14695981039346656037);
        for (unsigned slot = 32; slot < 128; slot++) {
            const unsigned attr = ppu->oam[slot * 2 + 1];
            /* Empty slots use bank-zero tile 0, which aliases the changing
             * world framebuffer. They are not part of the weapon artwork. */
            if ((attr & 0x1f00) != (ppu->oam[65] & 0x1f00)) continue;
            hash = (hash ^ (attr & 0xcfff)) * UINT64_C(1099511628211);
            hash = (hash ^ ((ppu->highOam[slot >> 2] >>
                             ((slot & 3) * 2)) & 2)) * UINT64_C(1099511628211);
        }
        s.weapon_artwork = hash;
        s.weapon_pose_seen = true;
        unsigned count = 0;
        while (count < 96) {
            unsigned slot = 32 + count;
            if ((ppu->oam[slot * 2] >> 8) == 224 ||
                (ppu->oam[slot * 2 + 1] & 0x1ff) !=
                    ((ppu->oam[65] + count) & 0x1ff) ||
                ((ppu->highOam[slot >> 2] >> ((slot & 3) * 2)) & 2))
                break;
            count++;
        }
        const uint8_t *ram = g_snes ? g_snes->ram : NULL;
        unsigned layout = DoomWeaponFindLayout(ram, 0x20000,
            s.weapon_layout_address, ppu->oam, ppu->highOam, count,
            kNativeViewY + DOOM_VIEW_HEIGHT);
        if (layout != UINT_MAX) {
            s.weapon_layout_address = layout;
            const int first_x = (int16_t)ReadWord(ram, layout);
            const int first_y = (int16_t)ReadWord(ram, layout + 2);
            for (unsigned i = 0; i < count; i++) {
                unsigned address = layout + i * 6;
                unsigned attr = ppu->oam[(32 + i) * 2 + 1];
                DoomWeaponTile *tile = &s.weapon_tiles[i];
                tile->palette = (attr >> 9) & 7;
                s.weapon_palette_mask |= 1u << tile->palette;
                tile->x = s.weapon_anchor_x + (int16_t)ReadWord(ram, address) - first_x;
                tile->y = s.weapon_anchor_y + (int16_t)ReadWord(ram, address + 2) - first_y - 1;
                unsigned base = (attr & 0x100) ? PPU_objTileAdr2(ppu) : PPU_objTileAdr1(ppu);
                DoomWeaponDecodeTile(tile->pixels, PpuRenderVram(ppu), base, attr);
            }
            s.weapon_tile_count = count;
        } else if (count) {
            s.stats.weapon_layout_fallbacks++;
        }
    }
    for (unsigned palette = 0; palette < 8; palette++) {
        if (!(s.weapon_palette_mask & (1u << palette))) continue;
        for (unsigned i = 0; i < 16; i++) {
            unsigned color = ppu->cgram[128 + palette * 16 + i];
            s.weapon_palette[row][palette * 16 + i] = 0xff000000u |
                (uint32_t)ppu->brightnessMult[color & 31] << 16 |
                (uint32_t)ppu->brightnessMult[(color >> 5) & 31] << 8 |
                ppu->brightnessMult[(color >> 10) & 31];
        }
    }

    /* The guest ends each completed field in forced blank. Observe the
     * beam's display state instead of the post-VBlank register image, so
     * world colours follow the same brightness, palette and fades as PPU
     * scanout. Side-view backgrounds have the same colour-window treatment
     * as the centre of the native world viewport. The weapon remains an
     * independently resolved native OBJ overlay. */
    DoomRotationsPalette(ppu->cgram);
    const bool inside = ColorWindowAt(ppu, 128);
    const bool clip = WindowCondition(PPU_clipMode(ppu), inside);
    const bool math = !WindowCondition(PPU_preventMathMode(ppu), inside) &&
        (PPU_mathEnabled(ppu) & 1);
    const bool half = math && PPU_halfColor(ppu) && !PPU_addSubscreen(ppu);
    DoomWorldPaletteResolve(&s.world_palette_cache,ppu->cgram,ppu->brightnessMult,
        ppu->fixedColor,clip,math,half,PPU_subtractColor(ppu),s.palettes[row]);
}

static void BuildProjectionMap(unsigned width, bool wide,
                                unsigned x0, unsigned x1)
{
    if (s.map_width == width && s.map_wide == wide) return;
    for (unsigned x = x0; x < x1; x++) {
        const int relative_x = (int)x - (int)width / 2;
        unsigned picture = 0;
        double sx = relative_x + DOOM_VIEW_WIDTH / 2.0;
        double scale_y = 1;
        if (relative_x < -(int)DOOM_VIEW_WIDTH / 2 ||
            relative_x >= (int)DOOM_VIEW_WIDTH / 2) {
            picture = relative_x < 0 ? 1 : 2;
            const double yaw = relative_x < 0 ? -DOOM_SIDE_YAW : DOOM_SIDE_YAW;
            double unused;
            DoomProjectRay(relative_x, 0, yaw, &sx, &unused);
            scale_y = 1 / (cos(yaw) + relative_x / DOOM_FOCAL * sin(yaw));
        }
        int source_x = (int)floor(sx);
        if (source_x < 0) source_x = 0;
        if (source_x >= (int)DOOM_VIEW_WIDTH) source_x = DOOM_VIEW_WIDTH - 1;
        s.map_picture[x] = (uint8_t)picture;
        s.map_x[x] = (uint8_t)source_x;
        for (unsigned y = 0; y < DOOM_VIEW_HEIGHT; y++) {
            int source_y = (int)floor(DOOM_VIEW_HEIGHT / 2.0 +
                ((int)y - (int)DOOM_VIEW_HEIGHT / 2) * scale_y);
            if (source_y < 0) source_y = 0;
            if (source_y >= (int)DOOM_VIEW_HEIGHT) source_y = DOOM_VIEW_HEIGHT - 1;
            s.map_y[y][x] = (uint8_t)source_y;
        }
    }
    s.map_width = width;
    s.map_wide = wide;
}

static void BuildFloorShading(void)
{
    unsigned count = ReadWord(s.work_ram, kSectorCount);
    if (count > kMaxSectors) return;
    for (unsigned sector = 0; sector < count; sector++) {
        const unsigned used = s.floor_used[1][sector] | s.floor_used[2][sector];
        const unsigned address = kSectorData + sector * kSectorSize;
        for (unsigned ceiling = 0; ceiling < 2; ceiling++) {
            if (!(used & (1u << ceiling))) continue;
            const int height = (int16_t)ReadWord(s.work_ram,
                address + (ceiling ? 4 : 2)) - s.cached_camera.z;
            const unsigned raw_color = s.work_ram[address + 8 + ceiling];
            for (unsigned y = 0; y < DOOM_VIEW_HEIGHT; y++) {
                /* Use the native inverse-slope/scale tables in the common
                 * camera. Reprojecting pre-shaded source rows instead moves
                 * the darkness bands and warps the original checker phase. */
                unsigned distance = (abs(height) * (unsigned)ReadWord(
                    s.work_ram, kSlopeYInverse + y * 2)) >> 9;
                if (distance > 7168) distance = 7168;
                const unsigned scale_address = kScaleTableRom + distance * 3;
                const unsigned scale = s.snapshot.rom[scale_address] |
                    ((unsigned)s.snapshot.rom[scale_address + 1] << 8) |
                    ((unsigned)s.snapshot.rom[scale_address + 2] << 16);
                const unsigned row = DoomFloorLightRow(s.work_ram[address + 1],
                    s.work_ram[kLightAdjust], scale);
                for (unsigned parity = 0; parity < 2; parity++)
                    s.floor_colors[ceiling][sector][y][parity] = s.snapshot.rom[
                        kColorMapsRom + (row + parity) * 256 + raw_color];
            }
        }
    }
}

static double PresentationTime(float alpha) {
    return s.field+(isfinite(alpha) ? fmax(0,fmin(1,alpha)) : 0);
}
static double WorldFraction(float alpha) {
    return fmax(0,fmin(1,(PresentationTime(alpha)-s.interpolation_start)/s.interval));
}

bool DoomRendererDraw(Ppu *ppu, uint8_t *dst, size_t pitch,
                      unsigned width, unsigned height, float alpha)
{
    s.triplet_presented=false;
    if (!Gameplay(ppu) || !dst || width < 256 || width > kPpuBufWidth ||
        pitch < width * sizeof(uint32_t) ||
        height < kNativeViewY + DOOM_VIEW_HEIGHT)
    {
        s.has_presented = false;
        return false;
    }
    bool visible = false;
    for (unsigned y = 0; y < DOOM_VIEW_HEIGHT; y++)
        visible |= s.visible_rows[y];
    if (!visible) { s.has_presented = false; return false; }

    double fraction = 1;
    if (!NativeMenu() && s.interpolation && s.has_previous && s.interval) {
        fraction=WorldFraction(alpha);
    }
    Camera camera = s.current;
    if (fraction < 1) {
        camera.x = InterpolateCoordinate(s.previous.x, s.current.x, fraction);
        camera.y = InterpolateCoordinate(s.previous.y, s.current.y, fraction);
        camera.z = InterpolateCoordinate(s.previous.z, s.current.z, fraction);
        camera.angle = DoomInterpolateAngle(s.previous.angle, s.current.angle,
                                            fraction);
    }
    /* BSP sight rays and the rotational sine/cosine tables index angle>>6.
     * Replaying between those identical quantized poses only wastes work. */
    camera.angle &= 0xffc0;
    const uint64_t scene_key = SceneKey(fraction);
    const bool wide = s.widescreen && width > 256;
    bool used_async = false;
#ifndef DOOM_RENDERER_SYNCHRONOUS
    if (TripletRequested() && wide && s.resolution_scale>1 && !s.match_view &&
        s.interpolation && !s.snapshot_map && !NativeMenu() && !DoomMusicBusy()) {
        used_async=RenderTriplet(camera,fraction,scene_key);
        s.triplet_presented=used_async;
    } else if (AsyncRequested() && !s.widescreen && s.resolution_scale <= 1 &&
        s.interpolation && !s.snapshot_map && !NativeMenu()) {
        bool available;
        used_async = RenderAsync(camera, fraction, scene_key, &available);
        if (used_async && !available) { s.has_presented = false; return false; }
    } else InvalidateAsyncPicture();
#endif
    if (!used_async) {
    if (!(s.cached && s.cached_resolution_scene == NeedsResolutionScene() &&
          s.cached_generation == s.generation &&
          memcmp(&s.cached_camera, &camera, sizeof(camera)) == 0 &&
          s.cached_scene_key == scene_key)) {
        double phase_start=RenderPhaseStart();
        bool rendered=RenderViews(camera, fraction, wide);
        RenderPhaseEnd(0,phase_start);
        if (!rendered) {
            s.stats.failures++;
            s.has_presented = s.cached = false;
            return false;
        }
        s.cached_camera = camera;
        s.cached_scene_key = scene_key;
        s.cached_generation = s.generation;
        s.cached_resolution_scene = NeedsResolutionScene();
        s.cached = true;
        memcpy(s.presented_ram, s.work_ram, s.snapshot.ram_size);
        if (wide && s.resolution_scale<=1) BuildFloorShading();
    } else {
        s.stats.cache_hits++;
    }
#ifndef DOOM_RENDERER_SYNCHRONOUS
    if(TripletRequested() && wide && s.resolution_scale>1 && s.interpolation && !s.match_view &&
       !s.snapshot_map && !NativeMenu() && !DoomMusicBusy())SeedTriplet(camera,scene_key);
#endif
    }
    s.has_presented = true;
    s.presented_time=PresentationTime(alpha);
    if(s.snapshot_map && fraction<1)s.stats.automap_world_interpolated_presentations++;
    if(s.resolution_scale>1)return true;

    const unsigned x0 = wide ? kNativeViewX : (width - 256) / 2 + kNativeViewX;
    const unsigned x1 = wide ? width - kNativeViewX : x0 + DOOM_VIEW_WIDTH;
    BuildProjectionMap(width, wide, x0, x1);
    for (unsigned y = 0; y < DOOM_VIEW_HEIGHT; y++) {
        if (!s.visible_rows[y]) continue;
        uint32_t *line = (uint32_t *)(dst + (y + kNativeViewY) * pitch);
        for (unsigned x = x0; x < x1; x++) {
            const unsigned picture = s.map_picture[x];
            const unsigned offset = s.map_y[y][x] * DOOM_VIEW_WIDTH + s.map_x[x];
            unsigned color = s.pictures[picture][offset];
            const unsigned floor = picture ? s.floors[picture][offset] : 0;
            if (floor == kDoomSky1Surface || floor == kDoomSky2Surface) {
                /* The source cameras provide the correct world occlusion,
                 * but perspective warping their screen-space sky stretches
                 * mountain heights and shifts its phase at the joins. Use
                 * the common camera for the original panorama's artwork. */
                color = s.snapshot.rom[DoomSkyRomOffset(s.cached_camera.angle,
                    (int)x - (int)width / 2 + (int)DOOM_VIEW_WIDTH / 2,
                    y, floor == kDoomSky2Surface)];
            } else if (floor) {
                const unsigned sector = (floor - kSectorData) / kSectorSize;
                const unsigned ceiling = (floor - kSectorData) % kSectorSize - 8;
                const unsigned parity = DoomFloorDitherRow(0,
                    (int)x - (int)width / 2, y);
                color = s.floor_colors[ceiling][sector][y][parity];
            }
            line[x] = s.palettes[y][color];
        }
    }
    /* Draw the native-sized world once, including a 4:3 window selected
     * via widescreen Fit. The weapon and any reflection are composed later. */
    if (wide || DoomRotationsEnabled() || (s.look_enabled && lround(s.horizon_offset) != 0))
        DoomRendererDrawResolution(dst, pitch, width, 1);
    if (s.resolution_scale <= 1 && !s.look_enabled && !DoomRendererMirrorActive())
        DoomRendererDrawWeapon(ppu, dst, pitch, width, height, alpha, true);
    return true;
}

bool DoomRendererDrawWeapon(Ppu *ppu, uint8_t *dst, size_t pitch,
                            unsigned width, unsigned height, float alpha,
                            bool world_redrawn)
{
    const unsigned scale = height / 224;
    const unsigned logical_width = scale ? width / scale : 0;
    if ((!WeaponGameplay(ppu) && !NativeMenu() && !DoomMusicBusy()) || !dst || scale < 1 || scale > 4 ||
        height != scale * 224 || width != logical_width * scale ||
        logical_width < 256 || logical_width > kPpuBufWidth ||
        pitch < width * 4)
        return false;
    width = logical_width;
    int dx, dy;
    DoomWeaponOffset(&s.weapon_motion, s.field, alpha,
                     s.interpolation && world_redrawn, &dx, &dy);
    /* The stock picture already contains the native invisibility blend. */
    if (!world_redrawn && s.weapon_translucent) return true;
    s.stats.weapon_offset_x = dx;
    s.stats.weapon_offset_y = dy;
    if (dx || dy) s.stats.weapon_interpolated_presentations++;
    const unsigned center = (width - 256) / 2;
    if (s.weapon_tile_count) {
        /* Paint complete tiles first and clip at the final viewport boundary.
         * Native OAM has already hidden the bottom tiles; shifting its clipped
         * picture upward would expose holes instead of those missing pixels. */
        for (unsigned i = s.weapon_tile_count; i-- > 0;) {
            const DoomWeaponTile *tile = &s.weapon_tiles[i];
            for (int row = 0; row < 8; row++) {
                int y = tile->y + row + dy;
                if (y < kNativeViewY || y >= kNativeViewY + DOOM_VIEW_HEIGHT ||
                    !s.visible_rows[y - kNativeViewY]) continue;
                uint32_t *line = (uint32_t *)(dst + y * scale * pitch);
                for (int col = 0; col < 8; col++) {
                    int x = tile->x + col + dx;
                    unsigned color = tile->pixels[row * 8 + col];
                    if (!color || x < kNativeViewX ||
                        x >= kNativeViewX + DOOM_VIEW_WIDTH) continue;
                    for (unsigned sy = 0; sy < scale; sy++)
                        for (unsigned sx = 0; sx < scale; sx++) {
                            uint32_t *target = (uint32_t *)((uint8_t *)line + sy * pitch);
                            unsigned px = (center + x) * scale + sx;
                            target[px] = DoomWeaponComposite(
                                s.weapon_palette[y - kNativeViewY][tile->palette * 16 + color],
                                target[px], s.weapon_translucent);
                        }
                }
            }
        }
    } else {
        /* A frame whose precomputed layout is unavailable keeps native Y
         * clipping. Horizontal sway and opacity remain safe in this fallback. */
        for (unsigned y = kNativeViewY; y < kNativeViewY + DOOM_VIEW_HEIGHT; y++) {
            if (!s.visible_rows[y - kNativeViewY]) continue;
            uint32_t *line = (uint32_t *)(dst + y * scale * pitch);
            for (int x = kNativeViewX; x < kNativeViewX + DOOM_VIEW_WIDTH; x++) {
                int source_x = x - dx;
                if (source_x < 0 || source_x >= 256) continue;
                uint32_t weapon = s.weapon[y * kPpuBufWidth +
                                             kPpuExtraLeftRight + source_x];
                if (weapon >> 24)
                    for (unsigned sy = 0; sy < scale; sy++)
                        for (unsigned sx = 0; sx < scale; sx++) {
                            uint32_t *target = (uint32_t *)((uint8_t *)line + sy * pitch);
                            unsigned px = (center + x) * scale + sx;
                            target[px] = DoomWeaponComposite(weapon, target[px], s.weapon_translucent);
                        }
            }
        }
    }
    return true;
}
void DoomRendererReset(void)
{
    StopAsyncRenderer();
    /* Cartridge replacement can reuse the same SuperFx allocation address.
     * A fresh configuration must validate the ROM and re-register its hook. */
    StopWorkers();
    free(s.resolution_cache);s.resolution_cache=NULL;
    s.resolution_cache_capacity=0;s.resolution_cache_valid=false;
    texture_cache_epoch++;
    s.fx = NULL;
    s.rom_identity = s.ram_identity = NULL;
    s.hook_installed = s.supported = false;
    s.native_overlay=false;s.native_map_always=false;s.transparent_map=s.transparent_map_requested;
    s.match_view=s.mirror=false;
    s.map_hooks=s.snapshot_map=s.map_recording=s.map_pending_valid=false;
    s.map_current.valid=s.map_presented.valid=false;
    s.has_snapshot = s.has_previous = s.has_presented = s.cached = false;
    s.field = s.captured_field = 0;
    s.interpolation_start=s.presented_time=0;
    s.weapon_layout_address = UINT_MAX;
    s.interval = 4;
    s.generation++;
    memset(s.weapon, 0, sizeof(s.weapon));
    s.weapon_motion = (DoomWeaponMotion){0};
    s.weapon_tile_count = 0;
    s.menu_weapon_count=0;s.menu_weapon_palette_mask=0;s.menu_hud_valid=false;
    for (unsigned i = 0; i < 3; i++) memset(&s.resolution_scenes[i], 0, sizeof(s.resolution_scenes[i]));
    memset(s.visible_rows, 0, sizeof(s.visible_rows));
}

void DoomRendererGetStats(DoomRendererStats *out)
{
    if (!out) return;
    *out = s.stats;
    out->weapon_tiles = s.weapon_tile_count;
    out->resolution_scale = s.resolution_scale > 1 ? s.resolution_scale : 1;
    out->menu_active=NativeMenu();
    out->automap_lines=s.map_current.valid ? s.map_current.count : 0;
    out->automap_enemy_arrows=out->automap_projectile_arrows=0;
    if(s.map_current.valid)for(unsigned i=0;i<s.map_current.count;i++) {
        const DoomMapLine *line=&s.map_current.lines[i];
        if(line->color!=0x73 || line->edge!=0 || !line->object)continue;
        if(line->object_type>=6 && line->object_type<=14)out->automap_enemy_arrows++;
        if(line->object_type>=64 && line->object_type<=68)out->automap_projectile_arrows++;
    }
    out->automap_active=MapActive();out->automap_transparent=s.transparent_map;
    out->resolution_segments = s.resolution_scenes[0].count;
    /* Direct host geometry can leave the native centre metadata empty.
     * Report its prepared scene for diagnostics without changing drawing. */
    if(!out->resolution_segments && s.cached && s.geometry_ready)
        out->resolution_segments=s.geometry_scene.count;
    out->weapon_translucent = s.weapon_translucent;
    out->snapshot_interval = s.interval;
    out->captured_field=s.captured_field;
    out->native_x=s.current.x;out->native_y=s.current.y;out->native_z=s.current.z;
    out->native_angle=s.current.angle;
    out->scene_identity=s.has_snapshot && s.ram
        ? ReadWord(s.ram,kLevelIdentity)|((uint32_t)ReadWord(s.ram,kLevelIdentity+2)<<16) : 0;
    Camera view=s.has_presented ? s.cached_camera : s.current;
    out->view_x=view.x;out->view_y=view.y;out->view_z=view.z;out->view_angle=view.angle;
    out->side_segments[0]=s.resolution_scenes[1].count;
    out->side_segments[1]=s.resolution_scenes[2].count;
    out->supported = s.supported;
    out->has_snapshot = s.has_snapshot;
    out->look_offset=DoomRendererLookOffset();out->requested_look_offset=s.requested_horizon_offset;
    out->background_triplet=false;out->world_pose_age_ms=0;
    out->world_pose_lead_ms=out->world_pose_error_units=out->world_yaw_error_degrees=0;
#ifndef DOOM_RENDERER_SYNCHRONOUS
#if defined(DOOM_TRIPLET_RESEARCH) || defined(DOOM_REPLAY_PARALLEL)
    out->background_triplet=s.triplet_presented && TripletRequested() && triplet_renderer.have_picture &&
        s.widescreen && s.resolution_scale>1 && !NativeMenu() && !DoomMusicBusy();
    if(out->background_triplet) {
        out->world_pose_age_ms=fmax(0,1000*(TripletNow()-triplet_renderer.published_request));
        out->world_pose_lead_ms=triplet_renderer.published_lead_ms;
        out->world_pose_error_units=hypot((double)triplet_renderer.desired_camera.x-view.x,
            (double)triplet_renderer.desired_camera.y-view.y);
        out->world_yaw_error_degrees=fabs((int16_t)(uint16_t)(triplet_renderer.desired_camera.angle-view.angle))*360.0/65536;
    }
#endif
#endif
}

void DoomRendererSetTransparentMap(bool enabled) {
    s.transparent_map_requested=enabled;enabled|=s.native_overlay;
    if(s.transparent_map!=enabled) {
        s.transparent_map=enabled;s.cached=false;s.has_snapshot=false;
    }
}
bool DoomRendererAutomapOverlay(void) {
    return s.transparent_map && MapActive() && s.map_current.valid;
}
bool DoomRendererTransitionPending(void) {
    if(!s.supported || !s.has_snapshot || !s.fx || !g_snes || !g_snes->ram ||
       memcmp(s.ram+kLevelIdentity,s.fx->ram+kLevelIdentity,4))return false;
    bool map=MapActive();
    if(map && (s.interpolation || s.resolution_scale>1 || s.transparent_map || DoomRendererMirrorActive()) &&
       !s.map_current.valid)return true;
    if(!map && !(g_snes->ram[0x2c]&0x40) && !NativeMenu())return true;
    if(!map && !NativeMenu() &&
       (s.snapshot_map || s.field-s.captured_field>kMaxHistoryAge))return true;
    bool visible=false;for(unsigned y=0;y<144;y++)visible|=s.visible_rows[y];
    return !visible;
}
bool DoomRendererDrawAutomap(uint8_t *dst,size_t pitch,unsigned width,unsigned scale,float alpha,bool world) {
    if(!MapActive() || !s.map_current.valid || !(s.interpolation || scale>1 || s.transparent_map || DoomRendererMirrorActive()) ||
       !dst || !scale || scale>4 || width<256 || width>kPpuBufWidth || pitch<width*scale*4)return false;
    bool visible=false;for(unsigned y=0;y<144;y++)visible|=s.visible_rows[y];
    if(!visible)return false;
    double t=1;
    if(s.interpolation && s.map_interval) {
        double phase=s.field>=s.map_current.field ? s.field-s.map_current.field : 0;
        t=fmax(0,fmin(1,(phase+(isfinite(alpha) ? fmax(0,fmin(1,alpha)) : 0))/s.map_interval));
    }
    s.map_presented=s.map_current;
    s.map_presented.pose=DoomMapInterpolate(s.map_previous.pose,s.map_current.pose,t);
    if(t<1) {
        s.stats.automap_interpolated_presentations++;
        /* Match arrows by native object and edge, not their offset from the
         * end of the draw list. Projectiles can appear before their shooter. */
        int previous_line[kMaxObjects][3];memset(previous_line,0xff,sizeof(previous_line));
        for(unsigned i=0;i<s.map_previous.count;i++) {
            const DoomMapLine *line=&s.map_previous.lines[i];
            unsigned index=(unsigned)(line->object-kObjects)/kObjectSize;
            if(line->object>=kObjects && index<kMaxObjects && line->edge<3)
                previous_line[index][line->edge]=(int)i;
        }
        for(unsigned i=0;i<s.map_current.count;i++) {
            DoomMapLine *line=&s.map_presented.lines[i];
            unsigned index=(unsigned)(line->object-kObjects)/kObjectSize;
            if(line->object<kObjects || index>=kMaxObjects || line->edge>=3)continue;
            int old=previous_line[index][line->edge];if(old<0)continue;
            const DoomMapLine *before=&s.map_previous.lines[old];
            if(before->object!=line->object || before->object_type!=line->object_type)continue;
            if(fabs(line->x1-before->x1)>256 || fabs(line->y1-before->y1)>256 ||
               fabs(line->x2-before->x2)>256 || fabs(line->y2-before->y2)>256)continue;
            line->x1=before->x1+(line->x1-before->x1)*t;
            line->y1=before->y1+(line->y1-before->y1)*t;
            line->x2=before->x2+(line->x2-before->x2)*t;
            line->y2=before->y2+(line->y2-before->y2)*t;
        }
    }
    DoomMapRaster(&s.map_presented,s.map_presented.pose,dst,pitch,width,scale,
        s.transparent_map && world,DoomRendererMirrorActive(),s.palettes,s.visible_rows);
    s.stats.automap_draws++;
    return true;
}

void DoomRendererSetResolution(unsigned scale)
{
    if (scale < 1 || scale > 4) scale = 1;
    if (s.resolution_scale != scale) {
        StopAsyncRenderer();
        s.resolution_scale = scale;
        s.cached = false;
        s.has_snapshot = s.has_previous = s.has_presented = false;
        for (unsigned i = 0; i < 3; i++) s.resolution_scenes[i].count = 0;
    }
}

void DoomRendererSetLook(bool enabled, double horizon_offset)
{
    if (s.look_enabled != enabled) {
        StopAsyncRenderer();
        s.cached = false;
        s.has_snapshot = s.has_previous = s.has_presented = false;
    }
    s.look_enabled = enabled;
    s.requested_horizon_offset = enabled ? fmax(-42, fmin(42, horizon_offset)) : 0;
    /* Original cadence samples pitch with the native world, rather than
     * shifting an old camera on every 60 Hz host presentation. */
    if(s.interpolation || !s.has_snapshot || !enabled)
        s.horizon_offset=s.requested_horizon_offset;
}

double DoomRendererLookOffset(void) { return s.look_enabled ? s.horizon_offset : 0; }

void DoomRendererDrawMessages(uint8_t *dst,size_t pitch,unsigned width,unsigned scale)
{
    if(NativeMenu() || !dst || !s.cached || width<256 || !scale || scale>4)return;
    unsigned left=(width-256)/2+kNativeViewX;
    for(unsigned y=0;y<DOOM_VIEW_HEIGHT;y++) {
        if(!s.visible_rows[y])continue;
        for(unsigned x=0;x<DOOM_VIEW_WIDTH;x++) {
            unsigned color=s.message_pixels[y*DOOM_VIEW_WIDTH+x];
            if(!color)continue;
            for(unsigned dy=0;dy<scale;dy++) {
                uint32_t *row=(uint32_t *)(dst+((y+kNativeViewY)*scale+dy)*pitch);
                for(unsigned dx=0;dx<scale;dx++)row[(left+x)*scale+dx]=s.palettes[y][color];
            }
        }
    }
}

static void DrawResolutionRange(uint8_t *dst,size_t pitch,unsigned width,unsigned scale,
                                unsigned first,unsigned last,bool wide)
{
    bool exposed_rows[DOOM_VIEW_HEIGHT];
    const bool *raster_rows = s.visible_rows;
    if (scale == 1 && !wide && !DoomRotationsEnabled()) {
        /* Only the newly exposed strip needs host geometry and sprites.
         * The shifted native image already has a clean, text-free interior. */
        const int shift = (int)lround(s.horizon_offset);
        if (!shift) return;
        for (unsigned y = 0; y < DOOM_VIEW_HEIGHT; y++) {
            const int source_y = (int)y - shift;
            exposed_rows[y] = s.visible_rows[y] &&
                (source_y < 0 || source_y >= DOOM_VIEW_HEIGHT);
        }
        raster_rows = exposed_rows;
    }
    /* ROM texture columns are immutable. Keep each raster thread's cache
     * across presentations instead of decoding them again every batch. */
    static _Thread_local DoomResolutionColumn columns_cache[256];
    static _Thread_local const uint8_t *columns_rom;
    static _Thread_local size_t columns_rom_size;
    static _Thread_local uint64_t columns_epoch;
    if(columns_rom!=s.snapshot.rom || columns_rom_size!=s.snapshot.rom_size || columns_epoch!=texture_cache_epoch) {
        memset(columns_cache,0,sizeof(columns_cache));
        columns_rom=s.snapshot.rom;columns_rom_size=s.snapshot.rom_size;
        columns_epoch=texture_cache_epoch;
    }
    doom_resolution_batch_columns=columns_cache;
    unsigned columns = scale == 1 && wide ? 2 : 1;
    DoomResolutionDitherColumn dither;
    for (unsigned x = first; x < last; x += columns) {
        if(columns==2) {
            memset(dither.valid,0,sizeof(dither.valid));
            doom_resolution_dither_column=&dither;
        }
        double rx = (x + columns * 0.5) / scale - width / 2.0;
        unsigned view = 0;
        double yaw = 0;
        if (rx < -108 || rx >= 108) {
            view = rx < 0 ? 1 : 2;
            yaw = rx < 0 ? -DOOM_SIDE_YAW : DOOM_SIDE_YAW;
        }
        double sx, sy;
        DoomProjectRay(rx, 0, yaw, &sx, &sy);
        double ratio = cos(yaw) + rx / DOOM_FOCAL * sin(yaw);
        DoomResolutionScene *scene = &s.resolution_scenes[view];
        double depths[144 * 4];
        DoomResolutionScene *geometry=(wide || scale>1 || DoomRotationsEnabled()) ? &s.geometry_scene : scene;
        DoomResolutionRasterColumnRetained(geometry, s.snapshot.rom, s.snapshot.rom_size,
            s.cached_camera.angle, rx, geometry==scene ? (sx - 108) / DOOM_FOCAL : rx/DOOM_FOCAL,
            geometry==scene ? ratio : 1,
            x, scale, dst, pitch, s.palettes, raster_rows, depths,true);
        DoomResolutionSprites(wide ? &s.geometry_scene : scene, s.snapshot.rom, s.snapshot.rom_size,
            wide ? rx / DOOM_FOCAL : (sx - 108) / DOOM_FOCAL,
            wide ? 1 : ratio, x, scale, dst, pitch,
            s.palettes, raster_rows, depths);
        if (columns == 2 && x + 1 < last)
            for (unsigned y = 0; y < DOOM_VIEW_HEIGHT; y++) {
                if (!s.visible_rows[y]) continue;
                uint32_t *line = (uint32_t *)(dst + (y + kNativeViewY) * pitch);
                line[x + 1] = dither.valid[y] ? dither.other[y] : line[x];
            }
    }
    doom_resolution_batch_columns=NULL;
    doom_resolution_dither_column=NULL;
}

static bool DrawResolution(uint8_t *dst, size_t pitch,
                                unsigned width, unsigned scale)
{
    if (!dst || scale < 1 || scale > 4 || width < 256 ||
        width > 684 || pitch < width * scale * 4 || !s.cached) return false;
    bool wide = s.widescreen && width > 256;
    /* Widescreen needs the same merged visibility and recovered edges even
     * with rotations disabled. A side camera's native occlusion can omit a
     * wall that still covers rays in the common panoramic projection. */
    bool complete_world = wide || scale>1 || DoomRotationsEnabled();
    unsigned x0 = wide ? 20 : (width - 256) / 2 + 20;
    unsigned x1 = wide ? width - 20 : x0 + 216;
    /* Interpolation often presents the same quantized camera several times.
     * Reuse only the world; weapons, HUD, messages and map are composed later.
     * Beam palettes/row visibility and mouse pitch can change between guest
     * captures, so they are part of the cache identity as well. */
    size_t row_bytes=(x1-x0)*scale*4;
    if(complete_world && !getenv("DOOM_DISABLE_WORLD_CACHE") && s.resolution_cache_valid &&
       s.resolution_cache_width==width && s.resolution_cache_scale==scale &&
       s.resolution_cache_horizon==s.horizon_offset &&
       !memcmp(s.resolution_cache_palettes,s.palettes,sizeof(s.palettes)) &&
       !memcmp(s.resolution_cache_rows,s.visible_rows,sizeof(s.visible_rows))) {
        for(unsigned y=0;y<DOOM_VIEW_HEIGHT*scale;y++)
            if(s.visible_rows[y/scale])memcpy(dst+(y+kNativeViewY*scale)*pitch+x0*scale*4,
                s.resolution_cache+y*row_bytes,row_bytes);
        /* Widescreen caches sprites in the common camera too. The native
         * overlay below is used only for the original 4:3 projection. */
        goto native_overlay;
    }
    if(complete_world) {
        /* Preserve the original hall-of-mirrors effect in the output's own
         * resolution. Never seed it from the magnified native framebuffer. */
        bool history=s.resolution_cache && s.resolution_cache_capacity>=row_bytes*144*scale &&
            s.resolution_cache_width==width && s.resolution_cache_scale==scale;
        for(unsigned y=0;y<144*scale;y++)if(s.visible_rows[y/scale]) {
            uint32_t *row=(uint32_t *)(dst+(y+kNativeViewY*scale)*pitch)+x0*scale;
            if(history && s.resolution_cache_rows[y/scale])memcpy(row,s.resolution_cache+y*row_bytes,row_bytes);
            else for(unsigned x=0;x<(x1-x0)*scale;x++)row[x]=0xff000000;
        }
    }
    if(complete_world && !s.geometry_ready) {
        DoomResolutionMergeViews(&s.geometry_scene,s.resolution_scenes,s.work_ram,
            s.snapshot.rom,s.snapshot.rom_size);
        s.stats.recovered_edges=DoomResolutionRecoverEdges(&s.geometry_scene,s.resolution_scenes,s.work_ram,
            s.snapshot.rom,s.snapshot.rom_size);
        DoomResolutionPrepareRays(&s.geometry_scene);
        s.geometry_ready=true;
    }
    if(complete_world) {
        s.geometry_scene.horizon_offset=s.horizon_offset;
        DoomResolutionPreparePlanes(&s.geometry_scene,scale);
    }
    if(wide) {
        DoomResolutionMergeSprites(&s.geometry_scene,s.resolution_scenes);
        s.geometry_scene.horizon_offset=s.horizon_offset;
    }
    if (wide && scale<=1) {
        /* Sector and vertex identity identify the same native wall in all
         * visibility cameras. Prefer the central camera's texture anchor
         * and share it at both joins, including the current door position. */
        for (unsigned view=0;view<3;view++)
        for (unsigned i=0;i<s.resolution_scenes[view].count;i++) {
            DoomResolutionSegment *seg=&s.resolution_scenes[view].segments[i];
            if(seg->world_uv)continue;
            for(unsigned component=0;component<2;component++) {
                seg->phase_valid[component]=false;
                for(unsigned ref=0;ref<3 && !seg->phase_valid[component];ref++)
                for(unsigned j=0;j<s.resolution_scenes[ref].count;j++) {
                    const DoomResolutionSegment *other=&s.resolution_scenes[ref].segments[j];
                    if(seg->near_sector!=other->near_sector || seg->vertex[0]!=other->vertex[0] ||
                       seg->vertex[1]!=other->vertex[1] || seg->texture[component]!=other->texture[component])continue;
                    if(DoomResolutionWallPhase(other,component,&seg->phase_u[component],&seg->phase_v[component])) {
                        seg->phase_valid[component]=true;break;
                    }
                }
            }
        }
    }
    /* Original low detail draws pairs of columns. Sample a common flat
     * camera at that same density across the complete widescreen view,
     * rather than magnifying the side cameras' framebuffer pixels. */
    for(unsigned view=0;view<3;view++) {
        s.resolution_scenes[view].horizon_offset = complete_world ?
            s.horizon_offset : round(s.horizon_offset);
        s.resolution_scenes[view].continuous_uv=wide;
        if(s.resolution_scenes[view].count && scale<=1) {
            DoomResolutionPrepareRays(&s.resolution_scenes[view]);
            DoomResolutionPreparePlanes(&s.resolution_scenes[view],scale);
        }
    }
    /* Workers read this window only after dispatch and before the join. */
    DoomWallRowsBegin(s.palettes, s.visible_rows);
#ifndef DOOM_RENDERER_SYNCHRONOUS
    if(complete_world && !TripletBusy() && EnsureWorkers()) {
        unsigned first=x0*scale,last=x1*scale,parts=ResolutionRasterParts();
        /* Keep low-detail column pairs intact at worker boundaries. */
        for(unsigned i=0;i+1<parts;i++) {
            RenderWorker *worker=&s.workers[i];
            worker->raster=true;worker->dst=dst;worker->pitch=pitch;
            worker->width=width;worker->scale=scale;
            worker->first=ResolutionRasterSplit(first,last,i,wide,scale,parts);
            worker->last=ResolutionRasterSplit(first,last,i+1,wide,scale,parts);
            DoomSignalSemaphore(worker->request);
        }
        DrawResolutionRange(dst,pitch,width,scale,ResolutionRasterSplit(first,last,parts-1,wide,scale,parts),last,wide);
        for(unsigned i=0;i+1<parts;i++)DoomWaitSemaphore(s.workers[i].done);
    } else
#endif
        DrawResolutionRange(dst,pitch,width,scale,x0*scale,x1*scale,wide);
    DoomWallRowsEnd();
    if(complete_world) {
        size_t bytes=row_bytes*DOOM_VIEW_HEIGHT*scale;
        if(s.resolution_cache_capacity<bytes) {
            uint8_t *cache=realloc(s.resolution_cache,bytes);
            if(cache) { s.resolution_cache=cache;s.resolution_cache_capacity=bytes; }
        }
        s.resolution_cache_valid=s.resolution_cache_capacity>=bytes;
        if(s.resolution_cache_valid) {
            for(unsigned y=0;y<DOOM_VIEW_HEIGHT*scale;y++)
                memcpy(s.resolution_cache+y*row_bytes,
                    dst+(y+kNativeViewY*scale)*pitch+x0*scale*4,row_bytes);
            memcpy(s.resolution_cache_palettes,s.palettes,sizeof(s.palettes));
            memcpy(s.resolution_cache_rows,s.visible_rows,sizeof(s.visible_rows));
            s.resolution_cache_width=width;s.resolution_cache_scale=scale;
            s.resolution_cache_horizon=s.horizon_offset;
        }
    }
native_overlay:
    if (scale == 1 && !wide && !DoomRotationsEnabled()) {
        /* Low-resolution mouse look translates the native Super FX image.
         * Keep its object size, rounding, column duplication and transparent
         * texels instead of reconstructing billboards with continuous math.
         * The raster above supplies only the newly exposed edge rows. */
        BuildProjectionMap(width, wide, x0, x1);
        int shift = (int)lround(s.horizon_offset);
        for (unsigned y = 0; y < DOOM_VIEW_HEIGHT; y++) {
            int source_y = (int)y - shift;
            if (!s.visible_rows[y] || source_y < 0 || source_y >= (int)DOOM_VIEW_HEIGHT)
                continue;
            uint32_t *line = (uint32_t *)(dst + (y + kNativeViewY) * pitch);
            for (unsigned x = x0; x < x1; x++) {
                unsigned picture = s.map_picture[x];
                unsigned offset = s.map_y[source_y][x] * DOOM_VIEW_WIDTH + s.map_x[x];
                line[x] = s.palettes[y][s.pictures[picture][offset]];
            }
        }
    }
    return true;
}

bool DoomRendererDrawResolution(uint8_t *dst, size_t pitch, unsigned width, unsigned scale)
{
#ifdef DOOM_PROFILE_RENDERER
    const double start = RendererMilliseconds();
#endif
    double phase_start=RenderPhaseStart();
    const bool result = DrawResolution(dst, pitch, width, scale);
    RenderPhaseEnd(1,phase_start);
#ifdef DOOM_PROFILE_RENDERER
    s.stats.profile_raster_calls++;
    s.stats.profile_raster_ms += RendererMilliseconds() - start;
#endif
    return result;
}

