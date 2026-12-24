#pragma once
#include <stdbool.h>
#include <stdint.h>

/* DoomSNESconv NativeFaceControllerCode and NativeFaceEventHolds. The
 * original GetItem table is pain. The second pickup table is the grin. */
typedef enum DoomFaceEvent {
    DOOM_FACE_IDLE, DOOM_FACE_PAIN, DOOM_FACE_OUCH, DOOM_FACE_GRIN, DOOM_FACE_RAMPAGE
} DoomFaceEvent;

typedef struct DoomFaceState {
    uint32_t level;
    unsigned object, health, arms, fire_ticks, remaining, face;
    DoomFaceEvent event;
    bool initialized;
} DoomFaceState;

static inline unsigned DoomFaceBand(unsigned health) {
    return (health<=80)+(health<=60)+(health<=40)+(health<=20);
}

/* Read the cartridge's expression and duration, including custom timings.
 * The controller only upgrades the retail ten-tick placeholders. */
static inline void DoomFaceChoose(DoomFaceState *s,const uint8_t *rom,DoomFaceEvent event) {
    unsigned table=event==DOOM_FACE_GRIN ? 0x68ca : event==DOOM_FACE_OUCH ? 0x68d9 : 0x68bb;
    const uint8_t *entry=rom+table+3*DoomFaceBand(s->health);
    if(entry[0]>62 || (entry[0]&1) || !entry[1] || entry[2]!=255) {
        s->event=DOOM_FACE_IDLE;s->remaining=0;return;
    }
    s->event=event;s->face=entry[0]/2;
    s->remaining=entry[1]==10 ? (event==DOOM_FACE_GRIN ? 120 : 60) : entry[1];
}

/* Advance once per simulated field, never once per interpolated picture.
 * No player object, game timer or shared multiplayer state is modified. */
static inline void DoomFaceTick(DoomFaceState *s,const uint8_t *rom,uint32_t level,
                                unsigned object,unsigned health,unsigned arms,
                                bool invulnerable,bool firing) {
    if(!s->initialized || s->object!=object || s->level!=level || !health ||
       !s->health || invulnerable) {
        *s=(DoomFaceState){.level=level,.object=object,.health=health,.arms=arms,.initialized=true};
        return;
    }
    unsigned acquired=arms & ~s->arms;
    unsigned damage=s->health>health ? s->health-health : 0;
    s->health=health;s->arms=arms;
    if(!firing)s->fire_ticks=0;
    else if(s->fire_ticks<120)++s->fire_ticks;
    if(s->remaining && --s->remaining==0)s->event=DOOM_FACE_IDLE;
    if(acquired) DoomFaceChoose(s,rom,DOOM_FACE_GRIN);
    else if(s->event!=DOOM_FACE_GRIN) {
        if(damage>20) DoomFaceChoose(s,rom,DOOM_FACE_OUCH);
        else if(s->event!=DOOM_FACE_OUCH) {
            if(damage) DoomFaceChoose(s,rom,DOOM_FACE_PAIN);
            else if(s->event!=DOOM_FACE_PAIN) {
                if(s->fire_ticks>=120) DoomFaceChoose(s,rom,DOOM_FACE_RAMPAGE);
                else s->event=DOOM_FACE_IDLE;
            }
        }
    }
}
