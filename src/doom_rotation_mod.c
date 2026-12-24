#include "doom_rotations.h"
#include "mod_runtime.h"
#include "desktop/sdl_compat.h"
#include <stdio.h>
#ifdef DOOM_XBAND_EXPERIMENT
#include "doom_xband_runtime.h"
#include "recomp_launcher.h"

/* Do this at the final handoff as well as for the local Play buttons. Quick
 * windows and direct launches can bypass the room, and a saved single-player
 * selection can refer to an IWAD that has since been moved. */
void DoomXbandPrepareRotations(void) {
    const RecompLauncherCModProvider *mods=snes_mod_runtime_launcher_provider_c();
    if(!mods || !mods->feature_enable || !snes_mod_runtime_begin_temporary_c())return;
    DoomXbandSettings settings={0};
    RecompLauncherCModResource wad={0};
    int enabled=DoomXbandSettingsRead(DOOM_XBAND_SETTINGS_FILE,&settings) &&
        settings.sprite_rotations && mods->feature_resource_get &&
        mods->feature_resource_get(mods->ctx,"doom.rotations","pc-rotations",0,&wad) &&
        wad.verified && wad.path[0];
    if(settings.sprite_rotations && !enabled)
        fprintf(stderr,"XBAND: local Doom IWAD unavailable, using frontal sprites.\n");
    mods->feature_enable(mods->ctx,"doom.rotations","pc-rotations",enabled);
}
#endif
static void Activate(void) {
    char wad[4096],directory[4096],error[512];
    DoomRotationsClear();
    if(!snes_mod_runtime_resource_path_c("doom.rotations","pc-rotations","doom-wad",wad,sizeof(wad)))return;
    const char *base=SDL_GetBasePath();
    int n=snprintf(directory,sizeof(directory),"%sassets/pc-rotations",base?base:"./");
    if(n<0 || n>=(int)sizeof(directory) || !DoomRotationsImport(wad,directory,error,sizeof(error))) {
        const char *why=n<0 || n>=(int)sizeof(directory)?"The build directory path is too long":error;
#ifdef DOOM_XBAND_EXPERIMENT
        /* A local file or cache error must never hold up the other player. */
        if(DoomXbandRuntimeMultiplayer()) {
            fprintf(stderr,"XBAND: using frontal sprites. %s\n",why);
            return;
        }
#endif
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,"PC enemy rotations",why,NULL);
    }
}
SNES_MOD_CONSTRUCTOR(RegisterDoomRotations) {
    snes_mod_register_presentation_plugin("doom.rotations.pc",Activate);
    snes_mod_register_reset_callback(DoomRotationsClear);
}
