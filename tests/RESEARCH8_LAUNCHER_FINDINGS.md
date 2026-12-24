# Research8 launcher compatibility,17 December2026

Report22 logs show SDL_GL_CreateContext failed while the Windows7 VAIO launcher required OpenGL3.3 core. The new Windows launcher retries a2.1 or1.1 compatibility context and uses the pinned official ImGui1.91.9b OpenGL2 fixed-pipeline backend. Both modern and forced compatibility paths render and exit on the development PC. This is not a physical Win7/ATI driver test. Compatibility launcher rendering is capped at30Hz; the game keeps its own renderer and timing.

The controller fallback runs once after enumeration. A disconnected P1 gamepad selection becomes Keyboard. Connected pads,explicit None,other slots and bindings are preserved. The real model/bindings unit test passes19 checks.

The launcher background has a low-resolution animated plasma grid and drifting ribbons. The compatibility path uses a smaller grid. Screenshots from both paths change across time and were visually inspected. This loop ends before gameplay.

Initial tests inside the source checkout showed the existing SDK self-build wizard. Unmodified Palette-r6 showed the same behavior because SDK autowire discovers the surrounding source checkout. Extracted sibling folders open the regular ready-to-play launcher,with ROM verification and Keyboard selected. No SDK/generation changes were made.

The new launcher package retains Palette-r6 native,geometry,shader and pacing objects. Two independent renderer experiments are held separately: palette row aliasing gave mixed results;exact integer wall-coordinate wrapping is being evaluated. No claim of locked60 on the actual targets.

Exact Launcher-r7 ZIP69c9411519980d983fe69a24b37f25609a1504207913b286c761c10f19cabb9c;EXEef107ea302b483ad856297cdbabb4d2d8ad2438203d919e557cf3e3a933626b6. It matches108 native files and103 camera endpoints on both package gameplay runs. PresentedFPS60.000/60.001;both audio/report/FPS checks pass. Both modern and forced compatibility launcher-to-game handoffs pass,with SourceP1=1 and EnableGamepad1=false persisted. Published locally in dist;previous archives and development executable hash verified unchanged.

Final wall-coordinate experiment:1052672 numerical equivalence cases pass;four real-audio GPU runs match103 camera endpoints each. Throughput changes+0.212%/-1.097%,composition-0.261%/+8.807%,gameplay CPU+0.521%/-3.250%. Mixed;held privately. No additional speed gain is claimed for Launcher-r7. No full native/RGB qualification was pursued for this excluded experiment.

User requested a richer media-player-style backdrop. Replaced mesh/ribbons with a bilinear-filtered animated plasma texture:filled spiral/tunnel bands,green/violet palette,soft highlights and a lighter scanline overlay. No scrolling line mesh. Modern texture128x96 at up to30 updates/s;legacy128x64 power-of-two at up to20 updates/s,GL1.1-compatible upload/wrap state. Saved GL texture binding/unpack alignment restored;texture freed and animation state reset on close. New modern/forced-legacy screenshots at different frames render correctly and were visually inspected. Keyboard tests still pass. New source backup:launcher-before-trippy-20261217.cpp. Launcher-r7 archive retained;next package pending.

Trippy visualizer now included in the published Raster-r8 ZIP. Exact-package modern and forced compatibility launcher-to-game handoffs pass. Preview:dist/DoomSNESRecomp-Research8-Raster-r8-Launcher-Preview.png. Actual Win7/ATI driver and target hardware performance remain unverified.
