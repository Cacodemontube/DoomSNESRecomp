#ifndef DOOM_WALL_ROWS_H
#define DOOM_WALL_ROWS_H
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
/* Published once per raster job before releasing the workers. Pointer
 * equality also excludes partial row masks used by the native view. */
static const uint32_t (*doom_wall_rows_palettes)[256];
static const bool *doom_wall_rows_visible;
static const uint32_t *doom_wall_rows_common;
static void DoomWallRowsEnd(void) {
    doom_wall_rows_palettes = NULL;
    doom_wall_rows_visible = NULL;
    doom_wall_rows_common = NULL;
}
static bool DoomWallRowsBegin(const uint32_t palettes[144][256], const bool visible[144]) {
    DoomWallRowsEnd();
    if (!palettes || !visible) return false;
    for (unsigned y = 0; y < 144; y++)
        if (!visible[y]) return false;
    for (unsigned y = 1; y < 144; y++)
        if (memcmp(palettes[0], palettes[y], sizeof(palettes[0]))) return false;
    doom_wall_rows_palettes = palettes;
    doom_wall_rows_visible = visible;
    doom_wall_rows_common = palettes[0];
    return true;
}
static inline const uint32_t *DoomWallRowsResolve(const uint32_t palettes[144][256],
                                                  const bool visible[144]) {
    return palettes == doom_wall_rows_palettes && visible == doom_wall_rows_visible ? doom_wall_rows_common
                                                                                    : NULL;
}
#endif
