/*
 * Doom — desktop host shim.
 *
 * Identity and hooks, nothing else. The host itself is the framework's
 * (snesrecomp/runner/src/desktop/host_main.h): the pre-boot launcher, ROM
 * resolution and digest checks, config.ini and keybinds.ini, the window and
 * the SDL / OpenGL presenters, audio, gamepads, the in-game save-state
 * browser and rewind filmstrip, the OSD, the pacing clock, crash handlers and
 * the post-mortem report, mod packages, Generate & rebuild, and the netplay
 * barrier when the project is built with it. A fix there reaches this
 * project on a submodule pull; nothing in this file needs to change for it.
 *
 * This file used to BE the host -- a ~700-line copy made at scaffold time --
 * so every project scaffolded before a fix kept the bug. Two ports of the
 * same game, a week apart, had different hosts.
 *
 * Nothing here ever ships a ROM. The player supplies one; the host makes
 * that easy (launcher, then positional argument, then a copy beside the
 * executable, then the rom.cfg cache, then a file picker) and checks what it
 * is handed against the digests in rom_identity.txt.
 *
 * Grow this file only with what is specific to THIS title: a custom
 * presenter (prepare_frame / draw_frame), an SPC player, a pacing rule
 * (keep_pacing_debt), a Mods provider. See SnesDesktopHostGame for the
 * complete list of hooks and what each is for.
 */

#include "host_main.h"
#include "common_rtl.h"
#include <stdio.h>
#include "game_rtl.h"
#include "doom_presentation.h"
#include "doom_debug.h"
#include "doom_input.h"
#include "doom_input_math.h"
#include "doom_renderer.h"
#if SNESRECOMP_NET
#include "snes_netplay.h"
#endif
#include "doom_cheats.h"
#include "doom_episodes.h"
#include "doom_music.h"
#include "doom_crosshair.h"
#include "doom_faces.h"
#include "doom_infighting.h"
#include "doom_editor.h"
#ifdef DOOM_DIAGNOSTIC_BUILD
#include "doom_diagnostic.h"
#endif
#include "snesrecomp_rom_identity.h"  /* generated from rom_identity.txt */

#ifndef __ANDROID__
#define SDL_MAIN_HANDLED 1
#endif
#include "desktop/sdl_compat.h"
#ifdef DOOM_XBAND_EXPERIMENT
#include "recomp_launcher.h"
#include "snes_host_lobby.h"
#include "doom_xband_local.h"
#include "doom_xband_match_ui.h"
#include "doom_xband_runtime.h"
#include "doom_xband_udp.h"
#include "doom_xband_lobby.h"
#include "doom_xband_pregame.h"
#include "doom_xband_online.h"
#include "doom_xband_settings.h"
#include "snes/ppu.h"
#include "recomp_netplay_host.h"
#endif
#ifdef __ANDROID__
/* SDLActivity loads libmain.so and dlsyms its SDL_main. */
#define main SDL_main
#endif

#ifndef SNES_GAME_VERSION
#define SNES_GAME_VERSION "dev"
#endif

static void EndFrame(const uint8_t *field, unsigned number) {
    DoomPresentationEnd(field, number);
    DoomFacesEnd(field);
    DoomDebugRecordFrame(number);
}

static void Reset(void) {
    DoomFacesReset();
#ifdef DOOM_XBAND_EXPERIMENT
    DoomXbandRuntimeReset();
    DoomXbandPregameShutdown();
#endif
    DoomCheatsReset(); DoomInputReset(); DoomMusicReset(); DoomPresentationReset();
}
static void Shutdown(void) {
    DoomFacesReset();
#ifdef DOOM_XBAND_EXPERIMENT
    DoomXbandRuntimeShutdown();
    DoomXbandPregameShutdown();
    DoomXbandLobbyShutdown();
    DoomXbandOnlineShutdown();
    DoomXbandMatchUiClose();
#endif
    DoomCheatsSetMultiplayer(0);
    DoomEditorShutdown(); DoomEpisodesShutdown(); DoomCheatsShutdown(); DoomInfightingShutdown(); DoomInputShutdown(); DoomPresentationReset();
}
static void BeforeFrame(void) {
    int multiplayer=0,local_mirror=0;
#if SNESRECOMP_NET
    multiplayer=snes_netplay_active();
#endif
#ifdef DOOM_XBAND_EXPERIMENT
    DoomXbandPregameBeforeFrame();
    multiplayer=multiplayer || DoomXbandRuntimeMultiplayer() || DoomXbandPregameActive();
    local_mirror=DoomXbandRuntimeMirror();
#endif
    DoomCheatsSetMultiplayer(multiplayer);
    DoomPresentationSetMultiplayer(multiplayer,local_mirror);
    DoomEditorBeforeFrame(); DoomEpisodesBeforeFrame(); DoomCheatsBeforeFrame(); DoomInfightingBeforeFrame(); DoomInputBeforeFrame(); DoomDebugApplyRequests(); DoomPresentationBeforeFrame();
#ifdef DOOM_XBAND_EXPERIMENT
    DoomXbandRuntimeBeforeFrame();
#endif
}
static int InputEvent(const void *event) {
    DoomCheatsEvent(event);return DoomInputEvent(event);
}
static uint32_t FilterInput(uint32_t inputs) {
    if (DoomRendererMirrorControls()) inputs=DoomMirrorPad(inputs);
#ifdef DOOM_XBAND_EXPERIMENT
    if(DoomXbandMatchUiFocused())inputs&=0xc0000000u;
    inputs=DoomXbandRuntimeFilterInput(inputs);
    inputs=DoomXbandPregameInput(inputs);
    /* The original XBAND patch removes the single-player pause menu. Keep
     * Start available for the title/menu boot sequence until the world exists. */
    return DoomXbandRuntimeGameplayActive()?inputs&~((1u<<3)|(1u<<15)):inputs;
#else
    return inputs;
#endif
}
#ifdef DOOM_XBAND_EXPERIMENT
static int XbandCreateLanData(char *out,size_t capacity) {
    const RecompLauncherCNetplayCallbacks *np=recomp_netplay_host_callbacks();
    if(!np || !np->session_variant_get)return -1;
    const DoomXbandRoomRule *rule=DoomXbandRuleForVariant(np->session_variant_get(np->ctx));
    return rule?DoomXbandLobbyCreateMode(out,capacity,(unsigned)rule->cooperative):-1;
}
static void XbandConfigureLauncher(struct RecompLauncherCGameInfo *info) {
    static RecompNetplaySessionVariant variants[DOOM_XBAND_RULE_COUNT];
    if(!info->in_session) {
        DoomXbandSettings settings={0};
        DoomXbandSettingsRead(DOOM_XBAND_SETTINGS_FILE,&settings);
        for(int i=0;i<DOOM_XBAND_RULE_COUNT;i++) {
            variants[i].value=i;
            variants[i].label=DoomXbandRuleForVariant(i)->label;
        }
        (void)recomp_netplay_host_set_session_variants(variants,DOOM_XBAND_RULE_COUNT,
                                                      DoomXbandSettingsVariant(&settings));
    }
    recomp_netplay_host_set_lan_launch_data(XbandCreateLanData);
    const char *legacy=getenv("DOOM_XBAND_LEGACY_LAUNCHER_VOTE");
    recomp_netplay_host_keep_lan_chat(!info->in_session && !(legacy && !strcmp(legacy,"1")));
#if defined(SNESRECOMP_HAS_GENERATED_CODE) && !defined(SNESRECOMP_SETUP_HOST)
    /* This isolated binary already contains generated code. Discovering the
     * parent's absent default src/gen must not force a rebuild of this
     * experiment with different options. ROM selection stays on dashboard. */
    info->needs_setup=0;
    info->prepare_required_before_continue=0;
    info->setup_wizard_supported=0;
#else
    (void)info;
#endif
}
/* Controller netplay alone cannot replace Doom's two-player game patch.
 * Refuse every launch route, including direct/environment netplay. */
static int XbandNotReady(int from_lobby,char *reason,size_t cap) {
    (void)from_lobby;
    snprintf(reason,cap,"Use XBAND Multiplayer to start an online, LAN or local match. Generic controller netplay is not supported.");
    return 0;
}
static int XbandEngineNotReady(char *reason,size_t cap) { return XbandNotReady(0,reason,cap); }
#endif
static void InputSuspended(int value) { DoomCheatsSuspended(value);DoomInputSuspended(value); }

static SnesDisplayViewport FrameRegion(int width, int height) {
#ifdef DOOM_XBAND_EXPERIMENT
    if (DoomXbandPregameVisible()) return (SnesDisplayViewport){0};
#endif
    return DoomPresentationFrameRegion(width, height);
}

static int DrawFrame(uint8_t *dst, size_t pitch, const uint8_t *field,
                     int width, int height, double alpha) {
#ifdef DOOM_XBAND_EXPERIMENT
    if(DoomXbandPregameDraw(dst,pitch,(unsigned)width,(unsigned)height))return 1;
#endif
#if SNESRECOMP_TRACE
    Uint64 start = SDL_GetPerformanceCounter();
#endif
    int result = DoomPresentationDraw(dst, pitch, field, width, height, alpha);
    if(result)DoomCrosshairDraw(dst,pitch,(unsigned)width,(unsigned)height);
    if(result)DoomFacesDraw(dst,pitch,(unsigned)width,(unsigned)height);
#ifdef DOOM_XBAND_EXPERIMENT
    DoomXbandHud hud;
    if(result && DoomXbandRuntimeHud(&hud)) {
        static DoomXbandHudArt art;
        uint8_t brightness[32];
        const DoomXbandHudArt *native_art=NULL;
        if(g_ppu && DoomXbandHudBrightness(g_ppu->vram,g_ppu->cgram,field,brightness) &&
           DoomXbandHudCaptureArt(g_ppu->vram,g_ppu->cgram,brightness,&art))native_art=&art;
        DoomXbandHudDraw(&hud,native_art,dst,pitch,(unsigned)width,(unsigned)height);
    }
#endif
#if SNESRECOMP_TRACE
    DoomDebugRecordDraw(1000.0 * (double)(SDL_GetPerformanceCounter() - start) /
                        (double)SDL_GetPerformanceFrequency());
#endif
    return result;
}

static const SnesDesktopHostGame kGameHost = {
    .display_name        = "Doom",
#ifdef DOOM_DIAGNOSTIC_BUILD
    .window_title        = "Doom - diagnostic build",
#else
    .window_title        = "Doom",
#endif
    .region              = SNESRECOMP_ROM_REGION,
    .rom_file            = SNESRECOMP_ROM_FILE,
    .expected_sha256_hex = SNESRECOMP_ROM_EXPECTED_SHA256,
    .expected_crc32_hex  = SNESRECOMP_ROM_EXPECTED_CRC32,
    .game_id             = SNESRECOMP_ROM_GAME_ID,
    .build_version       = SNES_GAME_VERSION,
    .game_info           = &kGameInfo,
#ifdef DOOM_XBAND_EXPERIMENT
    .num_players         = 2, /* two input seats; network match launch is guarded */
#else
    .num_players         = 1,
#endif
    /* Battery-backed SRAM shows the launcher's SAVES panel. Leave NULL for a
     * title without one. The path is exe-relative. */
    .sram_path           = "saves/save.srm",
    .in_game_launcher    = 1,
    .on_reset            = Reset,
    .filter_guest_input  = FilterInput,
#ifdef DOOM_XBAND_EXPERIMENT
    .prepare_netplay     = XbandNotReady,
    .netplay_ready       = XbandEngineNotReady,
    .configure_launcher  = XbandConfigureLauncher,
    .hold_guest_frame = DoomXbandPregameGuestHold,
#endif
#ifdef DOOM_SNESED_TEST
    .on_rom_loaded       = DoomEditorRomLoaded,
    .prepare_netplay     = DoomEditorNetplay,
#endif
    .on_shutdown         = Shutdown,
    .before_run_frame    = BeforeFrame,
    .prepare_frame       = DoomPresentationPrepare,
    .begin_sim_frame     = DoomPresentationBegin,
    .end_sim_frame       = EndFrame,
    .draw_frame          = DrawFrame,
    .presentation_hz     = DoomPresentationRate,
    .keep_pacing_debt    = DoomPresentationKeepDebt,
    .window_base_width   = DoomPresentationWindowWidth,
    .compute_viewport    = DoomPresentationViewport,
    .frame_region        = FrameRegion,
    .keyboard_input      = DoomInputKeyboard,
    .auxiliary_input     = DoomInputAuxiliary,
    .input_event         = InputEvent,
#ifdef DOOM_DIAGNOSTIC_BUILD
    .observe_input_event = DoomDiagnosticInputEvent,
#endif
    .input_suspended     = InputSuspended,
#ifdef DOOM_XBAND_EXPERIMENT
    .startup_script      = DoomXbandPregameStartup,
    /* The compiled renderer consumes the local IWAD. No match rule, asset
     * path or simulation state depends on the player's chosen sprite set. */
    .lobby_cosmetic_allow = "doom.rotations@1.0.0;doom.gameplayfit@1.0.0",
#endif
};

#ifndef __ANDROID__
#undef main   /* desktop: keep plain main() even if SDL_main.h remapped it */
#endif
#ifdef DOOM_RELEASE_UPDATES
#include "doom_update.h"
#endif
int main(int argc, char **argv)
{
#ifdef DOOM_RELEASE_UPDATES
    int update = DoomUpdateEntry(&argc, argv);
    if (update >= 0) return update;
#endif
#ifdef DOOM_TOOLS_PREVIEW
    extern int PreviewEngineAuthorize(int argc, char **argv);
    int preview_access = PreviewEngineAuthorize(argc, argv);
    if (preview_access >= 0) return preview_access;
#endif
#ifdef DOOM_XBAND_EXPERIMENT
    int link_test=DoomXbandLinkTestMain(argc,argv);
    if(link_test>=0)return link_test;
    int local=DoomXbandLocalConfigure(&argc,argv);
    if(local)return local>0?0:1;
    if(DoomXbandLobbyPlayTestConfigure(&argc,argv)<0)return 2;
#endif
#ifdef DOOM_SNESED_TEST
    if(!DoomEditorConfigure(&argc,argv))return 2;
#endif
#ifdef DOOM_DIAGNOSTIC_BUILD
    if (!DoomDiagnosticBegin()) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Doom diagnostic build",
            "Could not create diagnostic files. Extract the build into a writable folder and try again.", NULL);
        return 1;
    }
#endif
    DoomDebugInit();
#ifdef DOOM_XBAND_EXPERIMENT
    RtlSetExternalTimelineGuard(DoomXbandRuntimeMultiplayer);
#endif
    SnesDesktopHostGame host=kGameHost;
#ifdef DOOM_TOOLS_PREVIEW
    host.window_title = "PreviewEngine";
    host.display_name = "PreviewEngine";
#endif
#ifdef DOOM_SNESED_TEST
    if(DoomEditorModifiedSha()){host.expected_sha256_hex=DoomEditorModifiedSha();host.expected_crc32_hex=DoomEditorModifiedCrc();}
#endif
    int result = snesrecomp_desktop_main(&host, argc, argv);
#ifdef DOOM_XBAND_EXPERIMENT
    RtlSetExternalTimelineGuard(NULL);
#endif
#ifdef DOOM_XBAND_EXPERIMENT
    /* GUI quit and refused starts return before the host's gameplay cleanup.
     * Notify peers and remove our LAN registration on these paths too. */
    if(DoomXbandMatchUiActive())DoomXbandMatchUiClose();
    snes_host_lobby_shutdown();
    DoomXbandLocalShutdown();
#endif
#ifdef DOOM_DIAGNOSTIC_BUILD
    DoomDiagnosticFinish(result);
#endif
    return result;
}
