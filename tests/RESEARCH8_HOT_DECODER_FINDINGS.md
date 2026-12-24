# Compact CPU decoder experiment

The CPU frequency profile identifies the main FrameDone wait and weapon
updater as95.23% of generic decoder calls. This experiment separates the20
most frequent observed RAM opcodes into a compact inline switch, covering
96.78% of measured RAM opcode calls. Case bodies are copied verbatim from
the original decoder; all other opcodes retain the full original fallback.
Fetch, interrupt, bus and cycle/history logic remain unchanged. The large
fallback decoder is kept out of line.

655360 comparisons with a separately compiled, namespaced original core
match complete CPU state, exact bus access order/values, return cycles,
current-PC attribution and instruction/cycle/page counters. Tests cover
all256 opcodes,5 native/emulation width modes,8 interrupt/power/async-event
states and64 random seeds, including address/stack boundaries and optional
word-bus handlers. No framebuffer or game logic is omitted.

A fresh seven-unit PGO/LTO build generated and consumed actual profile
files. Against exact shared CPU-r3, accelerated fixed-work throughput
changes approximately+0.37%/-0.48%; native processing work changes
+0.08%/+1.31%. Process CPU changes-2.15%/0.00%. This does not establish a
useful native-work improvement, so the variant is excluded. No release
native/audio/GPU qualification was run after the performance gate failed.
These accelerated results are not gameplay FPS evidence.

The next investigation is lower-cost but equivalent quiescent register
capture; its representation must keep the original PC/bank semantics,
history slots and rewind/wrap behavior. A plan is recorded under
optimization-work/research8/RAW_REGISTER_CAPTURE_PLAN.md. CPU-r3 remains
the current shared build and the validated presentation variant stays
private. Actual VAIO/Ryzen performance remains unverified.
