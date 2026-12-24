#pragma once
#include <stdint.h>
#include <stddef.h>
#include "doom_video.h"
int DoomDiagnosticBegin(void);
void DoomDiagnosticVideo(const DoomVideoSettings *settings);
void DoomDiagnosticFinish(int exit_code);
void DoomDiagnosticSimulationWork(void);
void DoomDiagnosticInputEvent(const void *event);
void DoomDiagnosticPicture(const uint8_t *pixels, size_t pitch, unsigned width, unsigned height, unsigned field);
