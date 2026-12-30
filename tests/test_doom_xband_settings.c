#include "doom_xband_settings.h"
#include "doom_rotations.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);exit(1);}}while(0)
int main(int argc,char **argv) {
    CHECK(argc==2);
    /* Every combination must stay independent of all private preferences. */
    const int limits[]={0,5,10,20};
    uint64_t seen=0;
    for(unsigned flags=0;flags<=DOOM_XBAND_PICKUP_MASK;flags++)
    for(int mode=0;mode<2;mode++)for(int d=0;d<5;d++)for(int i=0;i<4;i++) {
        DoomXbandSettings prefs={0,0,0,mode,d,limits[i],0,flags};
        int id=DoomXbandSettingsVariant(&prefs);
        const DoomXbandRoomRule *rule=DoomXbandRuleForVariant(id);
        CHECK(rule && rule->label && rule->label[0] && rule->cooperative==mode);
        CHECK(rule->frag_limit==(mode?0:limits[i]) && rule->coop_difficulty==(mode?d:2));
        CHECK(rule->pickup_rules==flags);
        if(!mode && !i)CHECK(id==DOOM_XBAND_MODE_COUNT*(int)flags);
        if(mode && d==2)CHECK(id==1+DOOM_XBAND_MODE_COUNT*(int)flags);
        seen|=UINT64_C(1)<<id;
        prefs.sound_effects=prefs.animated_marines=prefs.offline_vote=prefs.sprite_rotations=1;
        if(mode)prefs.frag_limit=limits[(i+1)%4];
        else prefs.coop_difficulty=(d+1)%5;
        CHECK(DoomXbandSettingsVariant(&prefs)==id);
    }
    CHECK(seen==(UINT64_C(1)<<DOOM_XBAND_RULE_COUNT)-1 && !DoomXbandRuleForVariant(-1));
    CHECK(!DoomXbandRuleForVariant(DOOM_XBAND_RULE_COUNT) && DoomXbandSettingsVariant(NULL)==-1);
    DoomXbandSettings bad={0,0,0,0,5,13};
    CHECK(DoomXbandSettingsVariant(&bad)==-1);
    bad.cooperative=1;CHECK(DoomXbandSettingsVariant(&bad)==-1);
    bad=(DoomXbandSettings){0};bad.pickup_rules=4;
    CHECK(DoomXbandSettingsVariant(&bad)==-1 && !DoomXbandSettingsWrite(argv[1],&bad));
    puts("Lobby rules: 36 combinations, legacy defaults, private preferences and invalid rules passed");
    DoomXbandSettings a={1,1,1,1},b={0};
    a.sprite_rotations=1;
    CHECK(DoomXbandSettingsWrite(argv[1],&a) && DoomXbandSettingsRead(argv[1],&b));
    CHECK(b.sound_effects==1 && b.animated_marines==1 && b.offline_vote==1 && b.cooperative==1 && b.sprite_rotations==1);
    a.sprite_rotations=0;
    for(a.pickup_rules=0;a.pickup_rules<=DOOM_XBAND_PICKUP_MASK;a.pickup_rules++) {
        CHECK(DoomXbandSettingsWrite(argv[1],&a) && DoomXbandSettingsRead(argv[1],&b));
        CHECK(!b.sprite_rotations && b.animated_marines && b.pickup_rules==a.pickup_rules);
    }
    a.pickup_rules=0;
    for(int difficulty=0;difficulty<5;difficulty++) {
        a.coop_difficulty=difficulty;
        CHECK(DoomXbandSettingsWrite(argv[1],&a) && DoomXbandSettingsRead(argv[1],&b));
        CHECK(b.coop_difficulty==difficulty);
    }
    for(int i=0;i<4;i++) {
        a.frag_limit=limits[i];
        CHECK(DoomXbandSettingsWrite(argv[1],&a) && DoomXbandSettingsRead(argv[1],&b) && b.frag_limit==limits[i]);
    }
    a.frag_limit=7;CHECK(!DoomXbandSettingsWrite(argv[1],&a));a.frag_limit=0;
    a.coop_difficulty=5;CHECK(!DoomXbandSettingsWrite(argv[1],&a));
    /* Old private overrides must never compete with the host's Lobby Mods. */
    FILE *f=fopen(argv[1],"w");CHECK(f);
    fputs("MultiplayerSoundEffects = 1\nMirrorMode = 1\nUnusedFaces = 0\n",f);fclose(f);
    CHECK(DoomXbandSettingsRead(argv[1],&b) && b.sound_effects==1 && b.animated_marines==0 && !b.offline_vote && !b.cooperative && b.coop_difficulty==2);
    CHECK(!b.pickup_rules);
    char text[DOOM_XBAND_SETTINGS_SIZE];
    CHECK(DoomXbandSettingsFormat(text,&b));
    CHECK(!strstr(text,"MirrorMode") && !strstr(text,"UnusedFaces"));
    CHECK(!b.sprite_rotations && strstr(text,"SpriteRotations = 0"));
    f=fopen(argv[1],"w");CHECK(f);
    fputs("SpriteRotations = 2\n",f);fclose(f);
    CHECK(DoomXbandSettingsRead(argv[1],&b) && !b.sprite_rotations);
    for(unsigned t=0;t<100;t++)CHECK(DoomXbandMarineFrame(0,t&1,t&2,0x4000,1,t)==15);
    CHECK(DoomXbandMarineFrame(1,0,0,0,0,0)==0);
    for(unsigned step=0;step<4;step++)CHECK(DoomXbandMarineFrame(1,0,0,0,1,step*4)==step*3);
    CHECK(DoomXbandMarineFrame(1,0,0,0x4000,1,0)==12);
    CHECK(DoomXbandMarineFrame(1,0,0,0x4000,1,2)==15);
    CHECK(DoomXbandMarineFrame(1,0,1,0x4000,1,0)==18);
    CHECK(DoomXbandMarineFrame(1,1,1,0x4000,1,0)==25);
    CHECK(DoomXbandMarineMoving(0,0,1920,0) && DoomXbandMarineMoving(0,0,-1920,0));
    CHECK(DoomXbandMarineMoving(0x10,1920,0,0) && DoomXbandMarineMoving(0x20,-1920,0,0));
    CHECK(!DoomXbandMarineMoving(0,1024,0,0) && !DoomXbandMarineMoving(0,0,0,0));
    CHECK(DoomXbandMarineMoving(0,0,0,1));
    for(unsigned image=0;image<=25;image++)CHECK(DoomRotationsObjectFrameAllowed(0,image));
    CHECK(!DoomRotationsObjectFrameAllowed(0,26) && !DoomRotationsObjectFrameAllowed(1,15));
    puts("Marine settings: legacy sound preference, settings roundtrip, animation-off firing pose, native walk/fire/pain/corpse poses and player-only rotation eligibility passed");
    return 0;
}
