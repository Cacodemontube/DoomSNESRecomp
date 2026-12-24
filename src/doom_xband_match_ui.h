#pragma once
/* One SDL event loop, with a second window owned by the launcher.
 * Called only from the desktop thread. */
#ifdef __cplusplus
extern "C" {
#endif
int DoomXbandMatchUiActive(void);
int DoomXbandMatchUiEvent(const void *event);
void DoomXbandMatchUiFrame(void *game_window);
int DoomXbandMatchUiFocused(void);
void DoomXbandMatchUiRaise(void);
void DoomXbandMatchUiClose(void);
#ifdef __cplusplus
}
#endif
