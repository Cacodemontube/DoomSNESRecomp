#include "doom_native_upscale.h"
#include "doom_presentation.h"
#include "doom_projection.h"
#include "doom_renderer.h"
#include "doom_rotations.h"
#include "doom_video.h"
#ifdef DOOM_DIAGNOSTIC_BUILD
#include "doom_diagnostic.h"
#endif
#include "doom_input.h"
#include "doom_music.h"

#include "common_cpu_infra.h"
#include "common_rtl.h"
#include "desktop/config.h"
#include "mod_runtime.h"
#include "snes/cart.h"

#include <string.h>
#include <math.h>

static DoomVideoSettings settings;
static DoomViewport viewport = {256, 0, 4.0 / 3.0};
static uint8_t resolution_base[DOOM_MAX_WIDTH * DOOM_HEIGHT * 4];
static bool transparent_map;
static bool fit_gameplay, level_picture;
static unsigned last_level_field;
enum { kGameplayHeight = DOOM_VIEW_HEIGHT + DOOM_STATUS_HEIGHT };
static bool mirror_requested, multiplayer, multiplayer_mirror;
static uint8_t music_field[DOOM_STOCK_WIDTH * DOOM_HEIGHT * 4];
static uint8_t music_picture[DOOM_MAX_WIDTH * 4 * DOOM_HEIGHT * 4 * 4];
static bool music_field_valid, music_picture_valid;
static unsigned music_width, music_height;
static uint8_t transition_picture[DOOM_MAX_WIDTH * 4 * DOOM_HEIGHT * 4 * 4];
static bool transition_valid;
static unsigned presentation_field, transition_field, transition_width, transition_height;

/* Read the selection before window creation, too: the host probes the rate
 * before plugin activation to select its pacing and VSync policy. The normal
 * package provider remains responsible for editing and persisting options. */
static void ReadSettings(void) {
    char value[32];
    DoomVideoDefaults(&settings);
    fit_gameplay = snes_mod_runtime_feature_enabled_c("doom.gameplayfit", "fit-gameplay") != 0;
    mirror_requested=snes_mod_runtime_feature_enabled_c("doom.mirror","mirror-mode")!=0;
    transparent_map=snes_mod_runtime_feature_enabled_c("doom.presentation","transparent-automap")!=0;
    settings.widescreen = snes_mod_runtime_feature_enabled_c(
        "doom.presentation", "widescreen") != 0;
    settings.resolution_enabled = snes_mod_runtime_feature_enabled_c(
        "doom.presentation", "render-resolution") != 0;
    if (snes_mod_runtime_feature_option_value_c("doom.presentation", "render-resolution",
                                               "scale", value, sizeof(value)) &&
        (!strcmp(value, "2") || !strcmp(value, "3") || !strcmp(value, "4")))
        settings.resolution_scale = (unsigned)(value[0] - '0');
    settings.fps_enabled = snes_mod_runtime_feature_enabled_c(
        "doom.presentation", "presentation-fps") != 0;
    if (snes_mod_runtime_feature_option_value_c("doom.presentation", "widescreen",
                                               "aspect", value, sizeof(value)))
        DoomParseAspect(value, &settings.aspect);
    if (snes_mod_runtime_feature_option_value_c("doom.presentation", "presentation-fps",
                                               "fps", value, sizeof(value)))
        DoomParseFps(value, &settings.fps);
}

SNES_MOD_CONSTRUCTOR(RegisterDoomPresentation) {
    snes_mod_register_presentation_plugin("doom.presentation.widescreen", ReadSettings);
    snes_mod_register_presentation_plugin("doom.presentation.fps", ReadSettings);
    snes_mod_register_presentation_plugin("doom.presentation.resolution", ReadSettings);
    snes_mod_register_presentation_plugin("doom.presentation.automap", ReadSettings);
    snes_mod_register_presentation_plugin("doom.mirror.world", ReadSettings);
    snes_mod_register_presentation_plugin("doom.gameplayfit.viewport", ReadSettings);
    snes_mod_register_reset_callback(ReadSettings);
}

void DoomPresentationReset(void) {
    music_field_valid=music_picture_valid=false;
    transition_valid=false;presentation_field=0;
    level_picture=false;last_level_field=0;
    DoomRendererReset();
}

void DoomPresentationSetMultiplayer(int active,int local_mirror) {
    /* A native XBAND view can be reflected locally. Other netplay, voting
     * and loading supply no local projection and keep their original UI. */
    bool next=active && local_mirror;
    if (multiplayer != (active != 0) || multiplayer_mirror != next) {
        multiplayer = active != 0;
        multiplayer_mirror=next;
        transition_valid = music_picture_valid = false;
        if (multiplayer) DoomRendererSetMirror(next);
    }
}

static void ConfigureRenderer(void) {
    bool mirror = multiplayer ? multiplayer_mirror : mirror_requested;
    if (mirror != DoomRendererMirrorActive()) transition_valid = music_picture_valid = false;
    DoomRendererSetMirror(mirror);
    DoomRendererSetLook(DoomInputLookEnabled(), DoomInputPitch());
    DoomRendererSetTransparentMap(transparent_map);
    DoomRendererSetResolution(settings.resolution_enabled ? settings.resolution_scale : 1);
    if (g_snes && g_snes->cart)
        DoomRendererConfigure(g_snes->cart->superfx, settings.widescreen,
                              settings.fps_enabled && settings.interpolate,
                              (unsigned)viewport.width);
}

void DoomPresentationBeforeFrame(void) {
    ReadSettings();
#ifdef DOOM_DIAGNOSTIC_BUILD
    DoomDiagnosticVideo(&settings);
#endif
    ConfigureRenderer();
}

void DoomPresentationPrepare(int drawable_w, int drawable_h, int *width, int *height) {
    ReadSettings();
    viewport = DoomCalculateViewport(&settings, drawable_w, drawable_h);
    unsigned scale = settings.resolution_enabled ? settings.resolution_scale : 1;
    *width = viewport.width * scale;
    *height = DOOM_HEIGHT * scale;
    ConfigureRenderer();
}

void DoomPresentationBegin(unsigned number) {
    (void)number;
    DoomRendererPreparePpu(g_ppu);
}

void DoomPresentationEnd(const uint8_t *field, unsigned number) {
    presentation_field=number;
    /* Use the game's engine flag and both menu IRQs, even when no enhanced
     * renderer is running. RLMain clears the running bit before draining the
     * last GSU job and fading out over 16 fields. Keep that fade at one size. */
    const uint8_t *ram = g_snes ? g_snes->ram : NULL;
    bool running = ram && (ram[0x2c] & 0x40);
    bool paused = ram && ram[0x2d] == 8 && !ram[0x2e] && ram[0x2f] == 8 && !ram[0x30];
    if (running || paused || DoomNativeMenuActive() || (level_picture && DoomMusicBusy())) {
        last_level_field = number;
        level_picture = true;
    } else if (!ram || number - last_level_field > 24) {
        level_picture = false;
    }
    if(field && !DoomMusicBusy()) {
        memcpy(music_field,field,sizeof(music_field));
        music_field_valid=true;
        music_picture_valid=false;
    }
    DoomRendererEndSimFrame(number);
#ifdef DOOM_DIAGNOSTIC_BUILD
    DoomDiagnosticSimulationWork();
#endif
    if (number % 120 == 0 && getenv("DOOM_RENDER_STATS")) {
        DoomRendererStats stats;
        DoomRendererGetStats(&stats);
        fprintf(stderr, "[doom-render] field=%u supported=%d captured=%llu "
                "passes=%llu cached=%llu failures=%llu interval=%u "
                "weapon_updates=%llu weapon_interpolated=%llu weapon_offset=%d,%d weapon_tiles=%u weapon_fallbacks=%llu weapon_translucent=%d resolution=%u segments=%u rotations=%d "
                "async_accepted=%llu async_stale=%llu async_reused=%llu\n",
                number, stats.supported, (unsigned long long)stats.captures,
                (unsigned long long)stats.camera_passes,
                (unsigned long long)stats.cache_hits,
                (unsigned long long)stats.failures, stats.snapshot_interval,
                (unsigned long long)stats.weapon_updates,
                (unsigned long long)stats.weapon_interpolated_presentations,
                stats.weapon_offset_x, stats.weapon_offset_y,
                stats.weapon_tiles, (unsigned long long)stats.weapon_layout_fallbacks,
                stats.weapon_translucent, stats.resolution_scale, stats.resolution_segments,DoomRotationsEnabled(),
                (unsigned long long)stats.async_accepted,(unsigned long long)stats.async_stale,
                (unsigned long long)stats.async_reused);
    }
}

int DoomPresentationDraw(uint8_t *dst, size_t pitch, const uint8_t *field,
                         int width, int height, double alpha) {
    /* Weapon opacity is corrected even with display enhancements disabled. */
    /* The stock field is always 256 wide. The generic copy fallback uses
     * output width as source stride, which is inappropriate for a custom
     * compositor. Menus and unsupported scenes stay centered and unstretched. */
    unsigned scale = settings.resolution_enabled ? settings.resolution_scale : 1;
    if (!dst || !field || width < DOOM_STOCK_WIDTH * (int)scale ||
        width > DOOM_MAX_WIDTH * (int)scale || height != DOOM_HEIGHT * (int)scale ||
        width % scale || pitch < (size_t)width * 4) return 0;
    bool music_busy=DoomMusicBusy() && music_field_valid;
    if(music_busy && music_picture_valid && music_width==(unsigned)width && music_height==(unsigned)height) {
        for(int y=0;y<height;y++)memcpy(dst+y*pitch,music_picture+(size_t)y*width*4,(size_t)width*4);
#ifdef DOOM_DIAGNOSTIC_BUILD
        DoomDiagnosticPicture(dst,pitch,width,height,presentation_field);
#endif
        return 1;
    }
    if(music_busy)field=music_field;
    uint8_t *output = dst;
    size_t output_pitch = pitch;
    width /= scale;
    height /= scale;
    if (scale > 1) { dst = resolution_base; pitch = (size_t)width * 4; }
    const int extra = (width - DOOM_STOCK_WIDTH) / 2;
    for (int y = 0; y < height; ++y) {
        uint8_t *row = dst + (size_t)y * pitch;
        memset(row, 0, (size_t)width * 4);
        memcpy(row + (size_t)extra * 4, field + (size_t)y * DOOM_STOCK_WIDTH * 4,
               DOOM_STOCK_WIDTH * 4);
    }
    float weight = (float)DoomPresentationAlpha(&settings, alpha);
    DoomRendererRememberHud(field);
    bool tilted = DoomInputLookEnabled() && DoomRendererLookOffset() != 0;
    bool mirror = DoomRendererMirrorActive();
    bool world = (settings.widescreen || settings.fps_enabled || settings.resolution_enabled || DoomRotationsEnabled() || tilted || mirror || DoomRendererAutomapOverlay()) &&
        DoomRendererDraw(g_ppu, dst, pitch, (unsigned)width, (unsigned)height, weight);
    if (scale == 1) {
        if (world && mirror) DoomRendererMirrorWorld(dst, pitch, width, 1);
        if (!world || DoomInputLookEnabled() || mirror) DoomRendererDrawWeapon(g_ppu, dst, pitch, width, height, weight, world);
    } else {
        UpscaleNativeFrame(output,output_pitch,dst,pitch,(unsigned)width,(unsigned)height,scale);
        if (world) DoomRendererDrawResolution(output, output_pitch, width, scale);
        if (world && mirror) DoomRendererMirrorWorld(output, output_pitch, width, scale);
        DoomRendererDrawWeapon(g_ppu, output, output_pitch, width * scale, height * scale, weight, world);
    }
    if(world)DoomRendererDrawMessages(output,output_pitch,width,scale);
    bool map=DoomRendererDrawAutomap(output,output_pitch,width,scale,weight,world);
    if(world)DoomRendererDrawMenu(output,output_pitch,width,scale);
    /* Native framebuffer scratch can bleed through its one-row top border
     * during uploads. That border belongs to the black frame, not the world. */
    if(world)for(unsigned y=22*scale;y<23*scale;y++)
        memset(output+y*output_pitch,0,(size_t)width*scale*4);
    DoomRendererDrawMenuPointer(output,output_pitch,width,scale);
    /* Native mode flags change before their next complete raster/GSU frame.
     * Bridge that short handoff with the last enhanced picture, instead of
     * briefly displaying a centered native-resolution field. */
    unsigned output_width=width*scale, output_height=height*scale;
    if(!world && !map && transition_valid && DoomRendererTransitionPending() &&
       presentation_field-transition_field<=12 &&
       transition_width==output_width && transition_height==output_height) {
        for(unsigned y=0;y<output_height;y++)
            memcpy(output+y*output_pitch,transition_picture+(size_t)y*output_width*4,output_width*4);
    } else if(world || map) {
        transition_width=output_width;transition_height=output_height;
        transition_field=presentation_field;transition_valid=true;
        for(unsigned y=0;y<output_height;y++)
            memcpy(transition_picture+(size_t)y*output_width*4,output+y*output_pitch,output_width*4);
    }
    if(music_busy) {
        music_width=width*scale;music_height=height*scale;
        for(unsigned y=0;y<music_height;y++)
            memcpy(music_picture+(size_t)y*music_width*4,output+y*output_pitch,music_width*4);
        music_picture_valid=true;
    }
#ifdef DOOM_DIAGNOSTIC_BUILD
    DoomDiagnosticPicture(output,output_pitch,width*scale,height*scale,presentation_field);
#endif
    return 1;
}
/* The game draws 216x144 plus the 32-row status bar inside the 256x224
 * field. Widescreen expands the world symmetrically inside the same border. */
SnesDisplayViewport DoomPresentationFrameRegion(int width, int height) {
    int scale = height / DOOM_HEIGHT;
    if (!fit_gameplay || !level_picture || scale < 1 || scale > 4 ||
        height != DOOM_HEIGHT * scale || width != viewport.width * scale)
        return (SnesDisplayViewport){0};
    return (SnesDisplayViewport){DOOM_VIEW_X * scale, DOOM_VIEW_Y * scale,
            width - 2 * DOOM_VIEW_X * scale, kGameplayHeight * scale};
}

static SnesDisplayViewport FitGameplay(DoomViewport view, int w, int h) {
    /* Keep the same pixel shape as the complete field, including the small
     * rounding correction needed for even-width widescreen projections. */
    double pixel_aspect = view.aspect * DOOM_HEIGHT / view.width;
    if (!settings.widescreen) {
        int num, den;
        SnesDisplayAspect_GetPixelAspect(SnesDisplayAspect_Clamp(g_config.display_aspect), &num, &den);
        pixel_aspect = (double)num / den;
    }
    return SnesDisplayAspect_FitViewport(
        pixel_aspect * (view.width - 2 * DOOM_VIEW_X) / kGameplayHeight, w, h);
}

int DoomPresentationMapPointer(double x,double y,int window_w,int window_h,
                              double *native_x,double *native_y) {
    if(!native_x || !native_y || !isfinite(x) || !isfinite(y))return 0;
    DoomViewport view=DoomCalculateViewport(&settings,window_w,window_h);
    if (fit_gameplay && level_picture) {
        SnesDisplayViewport rect = FitGameplay(view, window_w, window_h);
        if (x < rect.x || y < rect.y || x >= rect.x + rect.width || y >= rect.y + rect.height)
            return 0;
        *native_x = DOOM_VIEW_X + (x - rect.x) * (view.width - 2 * DOOM_VIEW_X) / rect.width - view.extra;
        *native_y = DOOM_VIEW_Y + (y - rect.y) * kGameplayHeight / rect.height;
        return 1;
    }
    DoomRect rect=DoomDestination(view,window_w,window_h);
    if(rect.w<=0 || rect.h<=0 || x<rect.x || y<rect.y ||
       x>=rect.x+rect.w || y>=rect.y+rect.h)return 0;
    *native_x=(x-rect.x)*view.width/rect.w-view.extra;
    *native_y=(y-rect.y)*224/rect.h;return 1;
}

double DoomPresentationRate(double refresh) {
    ReadSettings();
    return DoomPresentationHz(&settings, refresh);
}

int DoomPresentationKeepDebt(void) {
    /* A costly camera pass may miss a deadline. Keep simulation on its
     * original clock and catch up through cached presents, as F-Zero does,
     * instead of permanently turning each missed deadline into slow motion. */
    /* A native menu is stationary. Discard old render debt so its newly
     * uploaded text reaches the screen immediately on slow machines. */
    if(DoomNativeMenuActive())return 0;
    return settings.widescreen || settings.fps_enabled || settings.resolution_enabled || transparent_map || DoomRotationsEnabled() || DoomInputLookEnabled() || DoomRendererMirrorActive();
}

int DoomPresentationWindowWidth(int width) {
    ReadSettings();
    /* Before a drawable exists, fixed ratios should still open at their
     * chosen shape. Fit starts at the original 4:3 window until resized. */
    DoomViewport initial = DoomCalculateViewport(&settings, 0, 0);
    return DoomWindowBaseWidth(settings.widescreen && settings.aspect != DOOM_ASPECT_FIT
                              ? initial.width : width);
}

void DoomPresentationViewport(int width, int height, int drawable_w, int drawable_h,
                             SnesDisplayViewport *out) {
    /* Only the cropped upload uses this shape. Modal host overlays have
     * their own full-size textures, even while a level is paused. */
    int scale = height / kGameplayHeight;
    if (fit_gameplay && level_picture && scale >= 1 && scale <= 4 &&
        height == kGameplayHeight * scale && width == (viewport.width - 2 * DOOM_VIEW_X) * scale) {
        *out = FitGameplay(viewport, drawable_w, drawable_h);
        return;
    }
    if (!settings.widescreen) {
        SnesDisplayAspect_ComputeViewport(width, height, drawable_w, drawable_h,
            SnesDisplayAspect_Clamp(g_config.display_aspect),
            g_config.ignore_aspect_ratio, false, out);
        return;
    }
    DoomRect rect = DoomDestination(viewport, drawable_w, drawable_h);
    *out = (SnesDisplayViewport){rect.x, rect.y, rect.w, rect.h};
}
