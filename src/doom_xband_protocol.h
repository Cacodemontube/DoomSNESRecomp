#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Original 8-byte packet, four little-endian 65816 words. No host structs
 * are serialized. joy_timing includes the low-nibble field duration. */
typedef struct DoomXbandPacket {
    uint16_t joy_timing, target, weapon_sync;
} DoomXbandPacket;
uint16_t DoomXbandChecksum(const DoomXbandPacket *packet);
void DoomXbandEncode(uint8_t bytes[8], const DoomXbandPacket *packet);
int DoomXbandDecode(DoomXbandPacket *packet, const uint8_t *bytes, size_t size);
/* Input-only deterministic opponent prototype. No wall clock, global RNG,
 * movement prediction or direct writes to Doom RAM. Not a gameplay bot. */
DoomXbandPacket DoomXbandBotPacket(uint32_t tick, uint16_t sync);
#ifdef __cplusplus
}
#endif
