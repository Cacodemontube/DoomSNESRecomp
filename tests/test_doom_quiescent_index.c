#include "qpc_index.h"
#include <stdio.h>
static uint32_t seed = 1234567;
static unsigned Next(void) {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return seed;
}
int main(void) {
    for (unsigned round = 0; round < 128; round++) {
        InterpQpcIndex q;
        q.initialized = 0;
        uint64_t valid = 0;
        unsigned pcs[64];
        for (unsigned step = 0; step < 4096; step++) {
            unsigned pc = (round & 1) ? (Next() & 65535) : ((Next() & 7) * 64 + (round & 63));
            uint64_t expected = 0;
            for (unsigned i = 0; i < 64; i++)
                if ((valid & (UINT64_C(1) << i)) && ((pcs[i] & 63) == (pc & 63)))
                    expected |= UINT64_C(1) << i;
            uint64_t actual = InterpQpcCandidates(&q, pc) & valid;
            if (actual != expected) return 1;
            for (unsigned i = 0; i < 64; i++)
                if (expected & (UINT64_C(1) << i)) {
                    if (InterpQpcPopFirst(&actual) != i) return 2;
                }
            if (actual) return 3;
            if (step % 5 == 0) continue; /* Original fast-path holes retain old history. */
            unsigned slot = step & 63;
            uint64_t bit = UINT64_C(1) << slot;
            if (valid & bit) InterpQpcRemove(&q, pcs[slot], bit);
            pcs[slot] = pc;
            valid |= bit;
            InterpQpcAdd(&q, pc, bit);
        }
    }
    puts("524288 lazy bucket queries/holes/wraps/ascending index sequences exact");
    return 0;
}
