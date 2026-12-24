#pragma once
#include <stdint.h>
#include <stddef.h>

void DoomFacesReset(void);
void DoomFacesEnd(const uint8_t *field);
void DoomFacesDraw(uint8_t *dst,size_t pitch,unsigned width,unsigned height);
