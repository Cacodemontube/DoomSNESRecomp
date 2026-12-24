#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Called before the game parses its arguments. Helpers never open a game
// window or load a ROM. A newly installed copy confirms its first presentation.
int DoomUpdateEntry(int* argc, char** argv);
void DoomUpdatePresented(void);

enum DoomUpdatePhase {
    DOOM_UPDATE_IDLE, DOOM_UPDATE_CHECKING, DOOM_UPDATE_CURRENT,
    DOOM_UPDATE_AVAILABLE, DOOM_UPDATE_DOWNLOADING, DOOM_UPDATE_VERIFYING,
    DOOM_UPDATE_READY, DOOM_UPDATE_RESTARTING, DOOM_UPDATE_INSTALLED,
    DOOM_UPDATE_ERROR
};

typedef struct DoomUpdateStatus {
    enum DoomUpdatePhase phase;
    int manual;
    int demo;
    int separate;
    int percent;
    unsigned long bytes;
    char installed[40];
    char offered[40];
    char error[320];
} DoomUpdateStatus;

void DoomUpdateCheck(int manual);
DoomUpdateStatus DoomUpdatePoll(void);
void DoomUpdateDismiss(void);
void DoomUpdateInstall(void);
int DoomUpdateCommit(void);

#ifdef __cplusplus
}
#endif

