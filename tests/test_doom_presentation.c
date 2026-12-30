#include "doom_presentation.h"
#include "doom_renderer.h"
#include "doom_video.h"

#define SDL_MAIN_HANDLED 1
#include "common_cpu_infra.h"
#include "common_rtl.h"
#include "desktop/config.h"
#include "mod_runtime.h"
#include "snes/cart.h"
#include "snes/ppu.h"
#include "snes/superfx.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expression) do { if (!(expression)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expression); \
    exit(1); \
} } while (0)

Config g_config;
static bool transition_pending, fake_world;
bool DoomRendererTransitionPending(void) { return transition_pending; }
static Snes machine;
static Cart cart;
static SuperFx fx;
static Ppu ppu;
Snes *g_snes = &machine;
Ppu *g_ppu = &ppu;

static bool wide_enabled, fps_enabled, resolution_enabled,transparent_enabled,configured_transparent;
static const char *resolution_option = "2";
static unsigned configured_resolution;
static const char *aspect_option = "Fit", *fps_option = "Auto";
static unsigned registered_plugins, registered_reset, configure_calls;
static unsigned reset_calls, begin_calls, end_calls, draw_calls;
static bool configured_wide, configured_interpolation;
static unsigned configured_width, ended_number;
static float drawn_alpha;
static SNESModActivationCallback plugin_callbacks[6], reset_callback;
static bool fit_enabled;
static bool mirror_enabled, configured_mirror;
static unsigned mirrored_frames;
void DoomRendererSetMirror(bool enabled) { configured_mirror=enabled; }
bool DoomRendererMirrorActive(void) { return configured_mirror; }
void DoomRendererMirrorWorld(uint8_t *dst,size_t pitch,unsigned width,unsigned scale) {
    CHECK(dst && pitch>=width*scale*4 && configured_mirror);
    mirrored_frames++;
}

int DoomInputLookEnabled(void) { return 0; }
static bool music_busy;
int DoomMusicBusy(void) { return music_busy; }
int DoomNativeMenuActive(void) { return 0; }
double DoomInputPitch(void) { return 0; }
void DoomRendererSetLook(bool enabled, double offset) { CHECK(!enabled && offset == 0); }
void DoomRendererSetTransparentMap(bool enabled) { configured_transparent=enabled; }
bool DoomRendererAutomapOverlay(void) { return false; }
bool DoomRendererDrawAutomap(uint8_t *dst,size_t pitch,unsigned width,unsigned scale,float alpha,bool world) {
    (void)dst;(void)pitch;(void)width;(void)scale;(void)alpha;(void)world;return false;
}

/* Exercise the production adapter against the actual framework contracts.
 * The runtime itself is replaced only at its public query/registration API. */
int snes_mod_register_presentation_plugin(const char *id,
                                          SNESModActivationCallback callback) {
    CHECK(callback);
    unsigned index;
    if (!strcmp(id, "doom.presentation.widescreen")) index = 0;
    else if (!strcmp(id, "doom.presentation.fps")) index = 1;
    else if (!strcmp(id, "doom.presentation.resolution")) index = 2;
    else if (!strcmp(id, "doom.presentation.automap")) index = 3;
    else if (!strcmp(id, "doom.mirror.world")) index = 4;
    else if (!strcmp(id, "doom.gameplayfit.viewport")) index = 5;
    else { CHECK(0 && "unexpected presentation plugin id"); return 0; }
    CHECK(!plugin_callbacks[index]);
    plugin_callbacks[index] = callback;
    registered_plugins++;
    return 1;
}

int snes_mod_register_reset_callback(SNESModActivationCallback callback) {
    CHECK(callback && !reset_callback);
    reset_callback = callback;
    registered_reset++;
    return 1;
}

int snes_mod_runtime_feature_enabled_c(const char *package, const char *feature) {
    if (package && !strcmp(package,"doom.gameplayfit")) {
        CHECK(!strcmp(feature, "fit-gameplay"));
        return fit_enabled;
    }
    if (package && !strcmp(package,"doom.mirror")) {
        CHECK(!strcmp(feature,"mirror-mode"));
        return mirror_enabled;
    }
    CHECK(package && !strcmp(package, "doom.presentation"));
    CHECK(feature);
    if (!strcmp(feature, "widescreen")) return wide_enabled;
    if (!strcmp(feature, "render-resolution")) return resolution_enabled;
    if (!strcmp(feature, "transparent-automap")) return transparent_enabled;
    CHECK(!strcmp(feature, "presentation-fps"));
    return fps_enabled;
}

int snes_mod_runtime_feature_option_value_c(const char *package,
    const char *feature, const char *option, char *out, uint32_t capacity) {
    CHECK(package && !strcmp(package, "doom.presentation"));
    CHECK(feature && option && out);
    const char *value;
    if (!strcmp(feature, "widescreen")) {
        CHECK(!strcmp(option, "aspect"));
        value = aspect_option;
    } else if (!strcmp(feature, "render-resolution")) {
        CHECK(!strcmp(option, "scale"));
        value = resolution_option;
    } else {
        CHECK(!strcmp(feature, "presentation-fps") && !strcmp(option, "fps"));
        value = fps_option;
    }
    CHECK(capacity > strlen(value));
    strcpy(out, value);
    return 1;
}

void DoomRendererConfigure(SuperFx *core, bool wide, bool interpolation,
                           unsigned width) {
    CHECK(core == &fx);
    configured_wide = wide;
    configured_interpolation = interpolation;
    configured_width = width;
    configure_calls++;
}

void DoomRendererSetResolution(unsigned scale) { configured_resolution = scale; }
void DoomRendererDrawMessages(uint8_t *dst,size_t pitch,unsigned width,unsigned scale) {
    (void)dst;(void)pitch;(void)width;(void)scale;
}
void DoomRendererDrawMenu(uint8_t *dst,size_t pitch,unsigned width,unsigned scale) {
    (void)dst;(void)pitch;(void)width;(void)scale;
}
void DoomRendererRememberHud(const uint8_t *field) {(void)field;}
bool DoomRendererDrawResolution(uint8_t *dst, size_t pitch, unsigned width, unsigned scale) {
    (void)dst; (void)pitch; (void)width; (void)scale; return true;
}
void DoomRendererPreparePpu(Ppu *source) {
    CHECK(source == g_ppu);
    begin_calls++;
}

void DoomRendererEndSimFrame(unsigned number) {
    ended_number = number;
    end_calls++;
}

void DoomRendererReset(void) { reset_calls++; }

void DoomRendererGetStats(DoomRendererStats *out) {
    CHECK(out);
    *out = (DoomRendererStats){0};
}

enum { GUARD_BYTES = 64, GUARD_VALUE = 0xa5, ROW_PADDING_PIXELS = 7 };
static const uint8_t *expected_field;
static unsigned expected_width;
static size_t expected_pitch;

static void CheckSeed(const uint8_t *dst, size_t pitch, unsigned width,
                      unsigned height) {
    CHECK(expected_field && width == expected_width && pitch == expected_pitch);
    CHECK(height == DOOM_HEIGHT);
    const unsigned extra = (width - DOOM_STOCK_WIDTH) / 2;
    for (unsigned y = 0; y < height; ++y) {
        const uint8_t *row = dst + y * pitch;
        CHECK(!memcmp(row + extra * 4,
                       expected_field + y * DOOM_STOCK_WIDTH * 4,
                       DOOM_STOCK_WIDTH * 4));
        for (unsigned x = 0; x < extra * 4; ++x) CHECK(row[x] == 0);
        for (unsigned x = (extra + DOOM_STOCK_WIDTH) * 4; x < width * 4; ++x)
            CHECK(row[x] == 0);
        for (size_t x = width * 4; x < pitch; ++x) CHECK(row[x] == GUARD_VALUE);
    }
}

bool DoomRendererDraw(Ppu *source, uint8_t *dst, size_t pitch,
                      unsigned width, unsigned height, float alpha) {
    CHECK(source == g_ppu);
    /* Native pixels must already exist before the renderer overlays world
     * geometry; returning false must retain that centered fallback. */
    CheckSeed(dst, pitch, width, height);
    drawn_alpha = alpha;
    draw_calls++;
    return fake_world;
}

bool DoomRendererDrawWeapon(Ppu *source, uint8_t *dst, size_t pitch,
                            unsigned width, unsigned height, float alpha,
                            bool world_redrawn) {
    if(world_redrawn && fake_world)return true;
    CHECK(source == g_ppu && !world_redrawn);
    if (height == DOOM_HEIGHT) CheckSeed(dst, pitch, width, height);
    else {
        unsigned scale = height / DOOM_HEIGHT;
        CHECK(scale >= 2 && scale <= 4 && width == expected_width * scale);
        unsigned extra = (expected_width - 256) / 2;
        for (unsigned y = 0; y < height; y++)
            for (unsigned x = 0; x < width; x++) {
                const uint32_t *row = (const uint32_t *)(dst + y * pitch);
                unsigned sx = x / scale;
                uint32_t expected = sx >= extra && sx < extra + 256
                    ? ((const uint32_t *)expected_field)[(y / scale) * 256 + sx - extra] : 0;
                CHECK(row[x] == expected);
            }
    }
    CHECK(alpha >= 0 && alpha <= 1);
    return true;
}

static void SetOptions(bool wide, const char *aspect, bool fps, const char *rate) {
    wide_enabled = wide;
    fps_enabled = fps;
    aspect_option = aspect;
    fps_option = rate;
    /* Both ordinary startup activation and its reset callback use the same
     * selection queries; disabling either feature restores original policy. */
    reset_callback();
    if (wide) plugin_callbacks[0]();
    if (fps) plugin_callbacks[1]();
}

static void settings_tests(void) {
    CHECK(registered_plugins == 6 && registered_reset == 1);
    int width, height;
    transparent_enabled=true;plugin_callbacks[3]();
    DoomPresentationPrepare(1920,1080,&width,&height);
    CHECK(configured_transparent && DoomPresentationKeepDebt());
    CHECK(width==256 && height==224 && !configured_interpolation);
    transparent_enabled=false;reset_callback();
    DoomPresentationBeforeFrame();CHECK(!configured_transparent);
    SetOptions(false, "21:9", false, "144");
    CHECK(DoomPresentationRate(165) == 0);
    CHECK(!DoomPresentationKeepDebt());
    DoomPresentationPrepare(1920, 1080, &width, &height);
    CHECK(width == 256 && height == 224 && configured_width == 256);
    CHECK(!configured_wide && !configured_interpolation);

    SetOptions(false, "21:9", true, "120");
    CHECK(DoomPresentationRate(0) == 120); /* Before a window exists. */
    CHECK(DoomPresentationKeepDebt());
    DoomPresentationPrepare(1920, 1080, &width, &height);
    CHECK(width == 256 && !configured_wide && configured_interpolation);

    SetOptions(true, "21:9", false, "120");
    CHECK(DoomPresentationRate(165) == 0);
    CHECK(DoomPresentationWindowWidth(256) == 560);
    CHECK(DoomPresentationKeepDebt());
    DoomPresentationPrepare(1920, 1080, &width, &height);
    CHECK(width == 448 && configured_wide && !configured_interpolation);

    SetOptions(true, "Fit", true, "Auto");
    CHECK(DoomPresentationRate(0) == 60);
    CHECK(DoomPresentationRate(NAN) == 60);
    CHECK(DoomPresentationRate(165) == 165);
    CHECK(DoomPresentationRate(500) == 360);
    CHECK(DoomPresentationWindowWidth(256) == 320);
    CHECK(DoomPresentationWindowWidth(448) == 560); /* Resize/scale regression. */
    DoomPresentationPrepare(1920, 1080, &width, &height);
    CHECK(width == 342 && configured_wide && configured_interpolation);
    DoomPresentationBeforeFrame();
    CHECK(configured_width == 342);
    CHECK(configure_calls >= 5);

    resolution_enabled = true;
    for (unsigned scale = 2; scale <= 4; scale++) {
        char option[2] = {(char)('0' + scale), 0};
        resolution_option = option;
        DoomPresentationPrepare(1920, 1080, &width, &height);
        CHECK(width == 342 * (int)scale && height == 224 * (int)scale);
        CHECK(configured_width == 342 && configured_resolution == scale);
    }
    resolution_option = "invalid";
    DoomPresentationPrepare(1920, 1080, &width, &height);
    CHECK(width == 684 && height == 448 && configured_resolution == 2);
    resolution_enabled = false;
    resolution_option = "2";
    DoomPresentationPrepare(1920, 1080, &width, &height);
    CHECK(width == 342 && height == 224 && configured_resolution == 1);
    DoomPresentationBegin(123);
    DoomPresentationEnd(NULL, 123);
    CHECK(begin_calls == 1 && end_calls == 1 && ended_number == 123);
    DoomPresentationReset();
    CHECK(reset_calls == 1);

    SnesDisplayViewport rectangle;
    DoomPresentationViewport(342, 224, 1920, 1080, &rectangle);
    CHECK(rectangle.x == 0 && rectangle.y == 0 && rectangle.width == 1920 &&
          rectangle.height == 1080);
    SetOptions(false, "Fit", false, "Auto");
    g_config.display_aspect = kSnesDisplayAspect_SquarePixels8x7;
    g_config.ignore_aspect_ratio = false;
    DoomPresentationViewport(256, 224, 1920, 1080, &rectangle);
    CHECK(rectangle.width == 1234 && rectangle.height == 1080);
    g_config.ignore_aspect_ratio = true;
    DoomPresentationViewport(256, 224, 1920, 1080, &rectangle);
    CHECK(rectangle.width == 1920 && rectangle.height == 1080);
    g_config.ignore_aspect_ratio = false;
}

static void fallback_test(unsigned width, bool wide, bool fps, double alpha) {
    const size_t pitch = (width + ROW_PADDING_PIXELS) * 4;
    const size_t bytes = pitch * DOOM_HEIGHT;
    uint8_t *guarded = malloc(bytes + GUARD_BYTES * 2);
    uint32_t *field = malloc(DOOM_STOCK_WIDTH * DOOM_HEIGHT * sizeof(*field));
    CHECK(guarded && field);
    memset(guarded, GUARD_VALUE, bytes + GUARD_BYTES * 2);
    for (unsigned y = 0; y < DOOM_HEIGHT; ++y)
        for (unsigned x = 0; x < DOOM_STOCK_WIDTH; ++x)
            field[y * DOOM_STOCK_WIDTH + x] = 0x00a00000u | (y << 8) | x;
    uint8_t *dst = guarded + GUARD_BYTES;
    expected_field = (const uint8_t *)field;
    expected_width = width;
    expected_pitch = pitch;
    SetOptions(wide, "Fit", fps, "120");
    DoomPresentationBeforeFrame();
    const unsigned before = draw_calls;
    CHECK(DoomPresentationDraw(dst, pitch, (const uint8_t *)field,
                               (int)width, DOOM_HEIGHT, alpha) == 1);
    if (wide || fps) {
        CHECK(draw_calls == before + 1);
        CHECK(drawn_alpha == (float)(fps ? alpha : 1));
        CheckSeed(dst, pitch, width, DOOM_HEIGHT);
    } else {
        CHECK(draw_calls == before);
        CheckSeed(dst, pitch, width, DOOM_HEIGHT);
    }
    for (unsigned i = 0; i < GUARD_BYTES; ++i) {
        CHECK(guarded[i] == GUARD_VALUE);
        CHECK(guarded[GUARD_BYTES + bytes + i] == GUARD_VALUE);
    }
    expected_field = NULL;
    free(field);
    free(guarded);
}

static void resolution_fallback_tests(void) {
    for (unsigned scale = 2; scale <= 4; scale++) {
        resolution_enabled = true;
        char option[2] = {(char)('0' + scale), 0};
        resolution_option = option;
        SetOptions(false, "Fit", false, "Auto");
        int w, h;
        DoomPresentationPrepare(960, 720, &w, &h);
        size_t pitch = (w + 7) * 4, bytes = pitch * h;
        uint8_t *guard = malloc(bytes + GUARD_BYTES * 2);
        uint32_t *field = malloc(256 * 224 * 4);
        CHECK(guard && field);
        memset(guard, GUARD_VALUE, bytes + GUARD_BYTES * 2);
        for (unsigned i = 0; i < 256 * 224; i++) field[i] = 0xff000000 | i;
        expected_field = (uint8_t *)field; expected_width = 256; expected_pitch = 256 * 4;
        CHECK(DoomPresentationDraw(guard + GUARD_BYTES, pitch, (uint8_t *)field, w, h, 0.5));
        for (unsigned y = 0; y < (unsigned)h; y++)
            for (size_t x = w * 4; x < pitch; x++)
                CHECK(guard[GUARD_BYTES + y * pitch + x] == GUARD_VALUE);
        for (unsigned i = 0; i < GUARD_BYTES; i++) {
            CHECK(guard[i] == GUARD_VALUE);
            CHECK(guard[GUARD_BYTES + bytes + i] == GUARD_VALUE);
        }
        free(field); free(guard);
    }
    resolution_enabled = false; resolution_option = "2"; expected_field = NULL;
}
static void wide_transition_tests(void) {
    for (unsigned scale=1;scale<=4;scale++) {
        char option[2]={(char)('0'+scale),0};
        resolution_enabled=scale>1;resolution_option=option;
        SetOptions(true,"16:9",true,"120");DoomPresentationReset();
        unsigned width=342*scale,height=224*scale;
        size_t pitch=(width+7)*4,bytes=pitch*height;
        uint8_t *guard=malloc(bytes+2*GUARD_BYTES);
        uint32_t *field=malloc(256*224*4);CHECK(guard && field);
        memset(guard,GUARD_VALUE,bytes+2*GUARD_BYTES);
        expected_field=(uint8_t *)field;expected_width=342;
        expected_pitch=scale>1 ? 342*4 : pitch;
        for(unsigned i=0;i<256*224;i++)field[i]=0xff123456;
        fake_world=true;DoomPresentationEnd((uint8_t *)field,10);
        CHECK(DoomPresentationDraw(guard+GUARD_BYTES,pitch,(uint8_t *)field,width,height,1));
        fake_world=false;transition_pending=true;
        for(unsigned i=0;i<256*224;i++)field[i]=0xff654321;
        DoomPresentationEnd((uint8_t *)field,11);
        CHECK(DoomPresentationDraw(guard+GUARD_BYTES,pitch,(uint8_t *)field,width,height,1));
        CHECK(((uint32_t *)(guard+GUARD_BYTES+pitch*100*scale))[100*scale]==0xff123456);
        DoomPresentationEnd((uint8_t *)field,23);
        CHECK(DoomPresentationDraw(guard+GUARD_BYTES,pitch,(uint8_t *)field,width,height,1));
        CHECK(((uint32_t *)(guard+GUARD_BYTES+pitch*100*scale))[100*scale]==0xff654321);
        for(unsigned y=0;y<height;y++)
            for(size_t x=width*4;x<pitch;x++)CHECK(guard[GUARD_BYTES+y*pitch+x]==GUARD_VALUE);
        for(unsigned i=0;i<GUARD_BYTES;i++) {
            CHECK(guard[i]==GUARD_VALUE);CHECK(guard[GUARD_BYTES+bytes+i]==GUARD_VALUE);
        }
        transition_pending=false;free(field);free(guard);
    }
    resolution_enabled=false;resolution_option="2";expected_field=NULL;DoomPresentationReset();
}
static void gameplay_fit_tests(void) {
    uint8_t ram[64] = {0};
    machine.ram = ram;
    int w, h;
    double x, y;
    g_config.display_aspect = kSnesDisplayAspect_Crt4x3;
    SetOptions(false, "Fit", false, "Auto");
    DoomPresentationPrepare(960, 720, &w, &h);
    ram[0x2c] = 0x7f;
    DoomPresentationEnd(NULL, 1);
    CHECK(!DoomPresentationFrameRegion(w, h).width); /* opt in separately */
    fit_enabled = true;
    plugin_callbacks[5]();
    CHECK(!DoomPresentationKeepDebt()); /* no extra world replay */
    SnesDisplayViewport r = DoomPresentationFrameRegion(w, h), out;
    CHECK(w == 256 && h == 224 && r.x == 20 && r.y == 23 && r.width == 216 && r.height == 176);
    DoomPresentationViewport(r.width, r.height, 960, 720, &out);
    CHECK(out.width == 960 && out.height == 670 && out.x == 0 && out.y == 25);
    CHECK(DoomPresentationMapPointer(480, 360, 960, 720, &x, &y));
    CHECK(x == 128 && y == 111);
    CHECK(!DoomPresentationMapPointer(480, 24, 960, 720, &x, &y));
    CHECK(!DoomPresentationMapPointer(0, 695, 960, 720, &x, &y));
    CHECK(DoomPresentationMapPointer(0, 25, 960, 720, &x, &y));
    CHECK(x == 20 && y == 23);

    /* A paused level keeps its size even without any enhanced renderer. */
    ram[0x2c] = 0xbf;
    ram[0x2d] = ram[0x2f] = 8;
    DoomPresentationEnd(NULL, 90);
    CHECK(DoomPresentationFrameRegion(w, h).height == 176);
    g_config.display_aspect = kSnesDisplayAspect_SquarePixels8x7;
    DoomPresentationViewport(r.width, r.height, 960, 720, &out);
    CHECK(out.width == 884 && out.height == 720);
    g_config.display_aspect = kSnesDisplayAspect_Crt4x3;

    SetOptions(true, "16:9", true, "60");
    for (int scale = 1; scale <= 4; ++scale) {
        resolution_enabled = scale > 1;
        resolution_option = scale == 4 ? "4" : scale == 3 ? "3" : "2";
        DoomPresentationPrepare(1920, 1080, &w, &h);
        r = DoomPresentationFrameRegion(w, h);
        CHECK(r.x == 20 * scale && r.y == 23 * scale);
        CHECK(r.width == 302 * scale && r.height == 176 * scale);
        DoomPresentationViewport(r.width, r.height, 1920, 1080, &out);
        CHECK(out.width == 1920 && out.height == 961);
        CHECK(DoomPresentationMapPointer(960, out.y + out.height * 0.5, 1920, 1080, &x, &y));
        CHECK(x == 128 && y == 111);
        /* A full host overlay still uses the original presentation policy. */
        DoomPresentationViewport(w, h, 1920, 1080, &out);
        CHECK(out.width == 1920 && out.height == 1080);
    }
    ram[0x2d] = ram[0x2f] = 0;
    DoomPresentationEnd(NULL, 106);
    CHECK(DoomPresentationFrameRegion(w, h).width); /* native level fade */
    DoomPresentationEnd(NULL, 122);
    CHECK(!DoomPresentationFrameRegion(w, h).width); /* intermission */
    ram[0x2c] = 0x7f;
    DoomPresentationEnd(NULL, 200);
    DoomPresentationReset();
    CHECK(!DoomPresentationFrameRegion(w, h).width); /* reboot to title */
    fit_enabled = resolution_enabled = false;
    resolution_option = "2";
    machine.ram = NULL;
}

int main(void) {
    machine.cart = &cart;
    cart.superfx = &fx;
    settings_tests();
    SetOptions(true,"16:9",false,"60");
    double nx,ny;
    CHECK(DoomPresentationMapPointer(960,540,1920,1080,&nx,&ny));
    CHECK(fabs(nx-128)<0.001 && fabs(ny-112)<0.001);
    SetOptions(false,"4:3",false,"60");
    CHECK(!DoomPresentationMapPointer(0,540,1920,1080,&nx,&ny));
    CHECK(!DoomPresentationMapPointer(NAN,540,1920,1080,&nx,&ny));
    resolution_fallback_tests();
    wide_transition_tests();
    fallback_test(256, false, false, 0.25);
    fallback_test(256, false, true, 0.25);
    fallback_test(342, true, false, 0.25);
    fallback_test(448, true, true, 0.25);
    fallback_test(682, true, true, 0.75);
    /* The uploader can replace native framebuffer scratch. Preserve a
     * complete presentation until it returns, including repeated draws. */
    SetOptions(false,"Fit",false,"120");DoomPresentationBeforeFrame();
    uint32_t *music_native=malloc(256*224*4),*music_output=malloc(256*224*4);
    CHECK(music_native && music_output);
    for(unsigned i=0;i<256*224;i++)music_native[i]=0xff102030;
    DoomPresentationEnd((uint8_t *)music_native,1);music_busy=true;
    uint8_t *music_reference=malloc(256*224*4);CHECK(music_reference);
    memcpy(music_reference,music_native,256*224*4);
    expected_field=music_reference;expected_width=256;expected_pitch=256*4;
    memset(music_native,0,256*224*4);
    CHECK(DoomPresentationDraw((uint8_t *)music_output,256*4,(uint8_t *)music_native,256,224,1));
    CHECK(music_output[1234]==0xff102030);
    memset(music_output,0,256*224*4);
    CHECK(DoomPresentationDraw((uint8_t *)music_output,256*4,(uint8_t *)music_native,256,224,1));
    CHECK(music_output[1234]==0xff102030);
    music_busy=false;DoomPresentationReset();
    SetOptions(false,"Fit",true,"120");
    expected_field=(uint8_t *)music_native;
    for(unsigned i=0;i<256*224;i++)music_native[i]=0xff123456;
    fake_world=true;DoomPresentationEnd((uint8_t *)music_native,10);
    CHECK(DoomPresentationDraw((uint8_t *)music_output,256*4,(uint8_t *)music_native,256,224,1));
    CHECK(music_output[22*256+100]==0);
    CHECK(music_output[21*256+100]==0xff123456);
    fake_world=false;transition_pending=true;
    for(unsigned i=0;i<256*224;i++)music_native[i]=0xff654321;
    DoomPresentationEnd((uint8_t *)music_native,11);
    CHECK(DoomPresentationDraw((uint8_t *)music_output,256*4,(uint8_t *)music_native,256,224,1));
    CHECK(music_output[1234]==0xff123456);
    DoomPresentationEnd((uint8_t *)music_native,23);
    CHECK(DoomPresentationDraw((uint8_t *)music_output,256*4,(uint8_t *)music_native,256,224,1));
    CHECK(music_output[1234]==0xff654321); /* Bounded: no frozen cutscene. */
    transition_pending=false;DoomPresentationReset();
    SetOptions(false,"Fit",false,"60");
    mirror_enabled=true;plugin_callbacks[4]();DoomPresentationBeforeFrame();
    CHECK(configured_mirror && DoomPresentationKeepDebt());
    fake_world=true;mirrored_frames=0;
    CHECK(DoomPresentationDraw((uint8_t *)music_output,256*4,(uint8_t *)music_native,256,224,1));
    CHECK(mirrored_frames==1);
    DoomPresentationSetMultiplayer(1,0);CHECK(!configured_mirror);
    plugin_callbacks[4]();DoomPresentationBeforeFrame();
    CHECK(!configured_mirror);
    CHECK(DoomPresentationDraw((uint8_t *)music_output,256*4,(uint8_t *)music_native,256,224,1));
    CHECK(mirrored_frames==1);
    mirror_enabled=false;
    DoomPresentationSetMultiplayer(1,1);DoomPresentationBeforeFrame();
    CHECK(configured_mirror && !mirror_enabled);
    CHECK(DoomPresentationDraw((uint8_t *)music_output,256*4,(uint8_t *)music_native,256,224,1));
    CHECK(mirrored_frames==2);
    DoomPresentationSetMultiplayer(1,0);DoomPresentationBeforeFrame();
    CHECK(!configured_mirror);
    mirror_enabled=true;
    DoomPresentationSetMultiplayer(0,0);DoomPresentationBeforeFrame();
    CHECK(configured_mirror && mirror_enabled);
    mirror_enabled=false;DoomPresentationBeforeFrame();CHECK(!configured_mirror);
    free(music_native);free(music_output);
    free(music_reference);expected_field=NULL;
    gameplay_fit_tests();
    puts("Doom presentation: mod queries, startup/resize policy, and guarded fallback passed");
    return 0;
}

void DoomRendererDrawMenuPointer(uint8_t *dst,size_t pitch,unsigned width,unsigned scale) { (void)dst;(void)pitch;(void)width;(void)scale; }

double DoomRendererLookOffset(void) { return 0; }
