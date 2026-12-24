#ifndef DOOM_WORLD_PALETTE_H
#define DOOM_WORLD_PALETTE_H
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
typedef struct DoomWorldPaletteCache {
    bool valid;
    unsigned flags, fixed_color;
    uint16_t cgram[256];
    uint8_t brightness[32];
    uint32_t colors[256];
} DoomWorldPaletteCache;
static inline bool DoomWorldPaletteResolve(DoomWorldPaletteCache *cache, const uint16_t cgram[256],
                                           const uint8_t brightness[32], unsigned fixed_color, bool clip,
                                           bool math, bool half, bool subtract, uint32_t output[256]) {
    unsigned flags = (clip ? 1u : 0) | (math ? 2u : 0) | (half ? 4u : 0) | (subtract ? 8u : 0);
    bool hit = cache->valid && cache->flags == flags && cache->fixed_color == fixed_color &&
               !memcmp(cache->cgram, cgram, sizeof(cache->cgram)) &&
               !memcmp(cache->brightness, brightness, sizeof(cache->brightness));
    if (!hit) {
        for (unsigned i = 0; i < 256; i++) {
            const unsigned color = cgram[i];
            uint32_t pixel = 0xff000000u;
            for (unsigned component = 0; component < 3; component++) {
                int value = clip ? 0 : (color >> (component * 5)) & 31;
                if (math) {
                    const int other = (fixed_color >> (component * 5)) & 31;
                    value += subtract ? -other : other;
                    if (value < 0) value = 0;
                    if (half) value /= 2;
                    if (value > 31) value = 31;
                }
                pixel |= (uint32_t)brightness[value] << (16 - component * 8);
            }
            cache->colors[i] = pixel;
        }
        memcpy(cache->cgram, cgram, sizeof(cache->cgram));
        memcpy(cache->brightness, brightness, sizeof(cache->brightness));
        cache->flags = flags;
        cache->fixed_color = fixed_color;
        cache->valid = true;
    }
    memcpy(output, cache->colors, sizeof(cache->colors));
    return hit;
}
#endif
