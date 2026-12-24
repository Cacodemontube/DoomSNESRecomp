/* Compare prepared compact intersections with the retained original kernel. */
#include <stdio.h>
#include <inttypes.h>
#include "doom_resolution.h"
static uint32_t random_state = 0x75b3921fu;
static uint32_t Next(void) {
    uint32_t x = random_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return random_state = x;
}
static double Coordinate(void) {
    return ((int)(Next() % 32769) - 16384) / 8.0;
}
int main(void) {
    DoomResolutionScene *scene = calloc(1, sizeof(*scene));
    if (!scene) return 2;
    DoomResolutionHit reference[DOOM_RES_SEGMENTS], actual[DOOM_RES_SEGMENTS];
    uint64_t comparisons = 0;
    for (unsigned c = 0; c < 2048; c++) {
        scene->count = (c % 1024 == 0) ? DOOM_RES_SEGMENTS : 1 + Next() % 128;
        scene->rays_ready = false;
        scene->ray_limit = 1.125;
        for (unsigned i = 0; i < scene->count; i++) {
            DoomResolutionSegment *s = &scene->segments[i];
            s->x1 = Coordinate();
            s->z1 = Coordinate();
            s->x2 = Coordinate();
            s->z2 = Coordinate();
            s->flags = (uint16_t)Next();
            if ((i & 15) == 0) {
                s->x2 = s->x1;
                s->z2 = s->z1;
            }
            if ((i & 31) == 1) {
                s->z1 = 0;
                s->z2 = 0;
            }
        }
        DoomResolutionPrepareRays(scene);
        for (unsigned q = 0; q < 64; q++) {
            /* The endpoints stay fixed while blocking flags change. */
            if (q == 32)
                for (unsigned j = 0; j < scene->count; j++) scene->segments[j].flags ^= 1;
            double ray = ((int)(Next() % 8193) - 4096) / 1024.0;
            const double ratios[] = {1, 0.5, 1.25, 0, -1};
            double ratio = ratios[q % 5];
            for (unsigned stop = 0; stop < 2; stop++) {
                for (unsigned indexed = 0; indexed < 2; indexed++) {
                    scene->rays_ready = indexed != 0;
                    unsigned nr =
                        DoomResolutionCollectHitsUnprepared(scene, ray, ratio, reference, stop != 0);
                    unsigned na = DoomResolutionCollectHits(scene, ray, ratio, actual, stop != 0);
                    if (nr != na) {
                        fprintf(stderr, "count differs c=%u q=%u indexed=%u stop=%u\n", c, q, indexed, stop);
                        return 1;
                    }
                    for (unsigned h = 0; h < nr; h++)
                        if (reference[h].segment != actual[h].segment ||
                            memcmp(&reference[h].depth, &actual[h].depth, sizeof(double))) {
                            fprintf(stderr, "hit differs c=%u q=%u h=%u\n", c, q, h);
                            return 1;
                        }
                    comparisons++;
                }
            }
        }
    }
    free(scene);
    printf("Exact hit ordering/depth: %" PRIu64 " comparisons passed\n", comparisons);
    return 0;
}
