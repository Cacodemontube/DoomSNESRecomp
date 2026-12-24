#include "doom_xband_settings.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>

/* Keep the original wire IDs for unlimited deathmatch and normal co-op.
 * IDs are stable and independent of the order of the launcher's menus. */
static const DoomXbandRoomRule room_rules[] = {
    {0,  0, 2, "Deathmatch - Unlimited"},
    {1,  0, 2, "Co-op - Hurt Me Plenty"},
    {0,  5, 2, "Deathmatch - First to 5 frags"},
    {0, 10, 2, "Deathmatch - First to 10 frags"},
    {0, 20, 2, "Deathmatch - First to 20 frags"},
    {1,  0, 0, "Co-op - I'm Too Young to Die"},
    {1,  0, 1, "Co-op - Hey, Not Too Rough"},
    {1,  0, 3, "Co-op - Ultra-Violence"},
    {1,  0, 4, "Co-op - Nightmare!"}
};
_Static_assert(sizeof(room_rules)/sizeof(room_rules[0]) == DOOM_XBAND_RULE_COUNT,
               "Register every XBAND room rule");
const DoomXbandRoomRule *DoomXbandRuleForVariant(int variant) {
    return variant>=0 && variant<DOOM_XBAND_RULE_COUNT ? &room_rules[variant] : NULL;
}
int DoomXbandSettingsVariant(const DoomXbandSettings *s) {
    if(!s)return -1;
    for(int i=0;i<DOOM_XBAND_RULE_COUNT;i++) {
        const DoomXbandRoomRule *rule=&room_rules[i];
        if(rule->cooperative==s->cooperative &&
           (s->cooperative ? rule->coop_difficulty==s->coop_difficulty :
                             rule->frag_limit==s->frag_limit))return i;
    }
    return -1;
}

int DoomXbandSettingsRead(const char *path,DoomXbandSettings *out) {
    if(!path || !out)return 0;
    DoomXbandSettings next={0};next.coop_difficulty=2;
    FILE *f=fopen(path,"r");
    /* Preserve sound, sprite and rule preferences from earlier builds.
     * Newly saved settings always take precedence over the old file. */
    if(!f && errno==ENOENT && !strcmp(path,DOOM_XBAND_SETTINGS_FILE))
        f=fopen("xband-experiment.ini","r");
    if(!f){*out=next;return 1;}
    char line[256],key[80];int value;
    while(fgets(line,sizeof(line),f))if(sscanf(line," %79[^= ] = %d",key,&value)==2) {
        if(!strcmp(key,"MultiplayerSoundEffects"))next.sound_effects=value==1;
        if(!strcmp(key,"AnimatedMarines"))next.animated_marines=value==1;
        if(!strcmp(key,"SpriteRotations"))next.sprite_rotations=value==1;
        if(!strcmp(key,"OfflineLevelVoting"))next.offline_vote=value==1;
        if(!strcmp(key,"DeathmatchFragLimit") && (value==0 || value==5 || value==10 || value==20))next.frag_limit=value;
        if(!strcmp(key,"Cooperative"))next.cooperative=value==1;
        if(!strcmp(key,"CoopDifficulty") && value>=0 && value<=4)next.coop_difficulty=value;
    }
    int ok=!ferror(f);fclose(f);if(ok)*out=next;return ok;
}
int DoomXbandSettingsFormat(char out[DOOM_XBAND_SETTINGS_SIZE],const DoomXbandSettings *s) {
    if(!out || !s ||
       DoomXbandSettingsVariant(s)<0 || s->coop_difficulty<0 || s->coop_difficulty>4 ||
       (s->frag_limit!=0 && s->frag_limit!=5 && s->frag_limit!=10 && s->frag_limit!=20))return 0;
    int n=snprintf(out,DOOM_XBAND_SETTINGS_SIZE,
        "MultiplayerSoundEffects = %d\nAnimatedMarines = %d\nSpriteRotations = %d\nOfflineLevelVoting = %d\n"
        "Cooperative = %d\nCoopDifficulty = %d\nDeathmatchFragLimit = %d\n",
        s->sound_effects!=0,s->animated_marines!=0,s->sprite_rotations!=0,s->offline_vote!=0,
        s->cooperative!=0,s->coop_difficulty,s->frag_limit);
    return n>0 && n<DOOM_XBAND_SETTINGS_SIZE;
}
int DoomXbandSettingsWrite(const char *path,const DoomXbandSettings *s) {
    char text[DOOM_XBAND_SETTINGS_SIZE];
    if(!path || !DoomXbandSettingsFormat(text,s))return 0;
    FILE *f=fopen(path,"w");if(!f)return 0;
    int ok=fputs(text,f)>=0;
    return fclose(f)==0 && ok;
}
unsigned DoomXbandMarineFrame(int animated,int dead,int hurt,unsigned joy,int moving,uint64_t tick) {
    if(!animated)return 15;
    if(dead)return 25;
    if(hurt)return 18;
    if(joy&0x4000)return 12+3*(unsigned)((tick/2)&1);
    if(moving)return 3*(unsigned)((tick/4)&3);
    return 0;
}
int DoomXbandMarineMoving(unsigned joy,int16_t x,int16_t y,int velocity) {
    return velocity || y || ((joy&0x30) && x);
}
