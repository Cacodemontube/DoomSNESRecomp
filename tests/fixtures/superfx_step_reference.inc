/* Original instruction step, retained as an independent dispatch oracle. */
static inline void reference_step(SuperFx *f, bool history) {
  if (!(f->sfr & SFR_G)) { step_clocks(f, 6); return; }
  if (f->pc_hook_count && run_pc_hook(f)) return;
  uint8_t op=f->pipeline;
  uint64_t sequence=++f->instruction_count;
  if (history) {
    SuperFxTraceEntry *trace=&f->trace[sequence&255];
    trace->sequence=sequence;
    trace->r15=rv(f,15);
    trace->sfr=f->sfr;
    trace->pbr=f->pbr;
    trace->opcode=op;
  }
  f->pipeline_pc=((uint32_t)f->pbr<<16)|rv(f,15);
  f->pipeline=read_opcode(f,rv(f,15));
  f->r[15].modified=false;
  instruction(f,op);
  if(f->r[14].modified){ f->r[14].modified=false; update_rom_buffer(f); }
  if(f->r[15].modified) f->r[15].modified=false; else wr(f,15,rv(f,15)+1), f->r[15].modified=false;
}


