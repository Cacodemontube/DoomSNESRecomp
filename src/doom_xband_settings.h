#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* The host chooses these independently for either game mode. */
enum {
    DOOM_XBAND_RESPAWN_ITEMS = 1,
    DOOM_XBAND_WEAPONS_STAY = 2,
    DOOM_XBAND_PICKUP_MASK = DOOM_XBAND_RESPAWN_ITEMS | DOOM_XBAND_WEAPONS_STAY
};
typedef struct DoomXbandSettings {
    int sound_effects,animated_marines,offline_vote,cooperative,coop_difficulty,frag_limit;
    int sprite_rotations; /* Private to this player. Independent of single-player Mods. */
    unsigned pickup_rules;
} DoomXbandSettings;
#define DOOM_XBAND_SETTINGS_FILE "xband.ini"
enum { DOOM_XBAND_SETTINGS_SIZE=512 };
int DoomXbandSettingsFormat(char out[DOOM_XBAND_SETTINGS_SIZE],const DoomXbandSettings *settings);
int DoomXbandSettingsRead(const char *path,DoomXbandSettings *out);
int DoomXbandSettingsWrite(const char *path,const DoomXbandSettings *settings);

/* One opaque room variant travels in LAN and online lobby updates and again
 * at launch. Only the active rule is shared. Sound, sprites, offline voting
 * and the preference for the other game mode stay on this machine. */
typedef struct DoomXbandRoomRule {
    int cooperative, frag_limit, coop_difficulty;
    const char *label;
    unsigned pickup_rules;
} DoomXbandRoomRule;
enum {
    DOOM_XBAND_MODE_COUNT = 9,
    DOOM_XBAND_RULE_COUNT = DOOM_XBAND_MODE_COUNT * (DOOM_XBAND_PICKUP_MASK + 1)
};
const DoomXbandRoomRule *DoomXbandRuleForVariant(int variant);
int DoomXbandSettingsVariant(const DoomXbandSettings *settings);
/* Native frontal PLAYA/B/C/D, E/F firing, G pain and N corpse images.
 * Directional replacements remain the rotation mod's presentation job. */
unsigned DoomXbandMarineFrame(int animated,int dead,int hurt,unsigned joy,int moving,uint64_t tick);
/* Native pad conversion stores forward/back in mouse_y and strafe speed in
 * mouse_x; yaw alone must not animate a walk. Include input when native
 * friction has already cleared the instantaneous velocity at render time. */
int DoomXbandMarineMoving(unsigned joy,int16_t mouse_x,int16_t mouse_y,int velocity);
#ifdef __cplusplus
}
#endif
