/* Original cache-fill timing oracle. */
static uint8_t read_opcode_reference(SuperFx *f, uint16_t a) {
  uint16_t off = (uint16_t)(a - f->cbr);
  if (off < 512) {
    if (!f->cache_valid[off >> 4]) {
      uint16_t dp = off & 0xfff0;
      uint32_t sp = ((uint32_t)f->pbr << 16) | ((f->cbr + dp) & 0xfff0);
      for (unsigned n = 0; n < 16; n++) {
        step_clocks(f, f->clsr ? 5 : 6);
        f->cache[dp++] = gsu_read(f, sp++);
      }
      f->cache_valid[off >> 4] = true;
    } else step_clocks(f, f->clsr ? 1 : 2);
    return f->cache[off];
  }
  if (f->pbr <= 0x5f) {
    sync_rom(f);
    step_clocks(f, f->clsr ? 5 : 6);
    return gsu_read(f, ((uint32_t)f->pbr << 16) | a);
  }
  sync_ram(f);
  step_clocks(f, f->clsr ? 5 : 6);
  return gsu_read(f, ((uint32_t)f->pbr << 16) | a);
}
