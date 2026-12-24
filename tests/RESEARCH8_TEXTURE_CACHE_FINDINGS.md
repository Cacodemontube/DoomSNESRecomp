# Texture cache capacity research,17 December2026

The new frequency probe runs seven policy simulations on identical wall-column requests. It does not instrument native-sprite requests,which also use the existing shared thread-local decode array. The simulated miss rates are therefore wall-stream-only predictions,not actual replacement-policy cache hit rates with sprite contention. No timing claims come from this probe.

For1712599 wall requests,the simulated direct256 miss rate is14.112%;5128.548%;10243.760%;20481.104%;two-way2568.200%;four-way2566.140%. Last-column-only reuse is9.764% of requests. Candidate selection:direct1024,keeping a simple single-probe lookup and adding205824 TLS bytes per raster thread. Scene-local fallback and native sprite indexing remain256. No new scene layout or sharing between workers.

The candidate changes only TLS array capacity and the wall lookup mask when that array is active. Original full address/height keys,decoder,failure behavior and ROM-pointer/size/epoch reset conditions remain unchanged. Two unit fixtures each cover1048576 comparisons against reference/fresh decoding:wall-only and mixed sprite/wall evictions. Both exercise scene fallback and thread-local arrays,negative coordinates,heights and4 invalid/truncated cases.

Actual normal-clock2x widescreen D3D11,VSync-off/requested240,real WASAPI,two-physical/four-logical development-core ABBA tests show gameplay process CPU changes-2.513%/-5.172%,main CPU-0.968%/-4.878%,throughput+0.723%/+0.205%. Composition is mixed(-5.906%/+1.898%). All103 native camera endpoints match in each run,late audio errors0. CPU windows exclude startup/import. These are local results,not VAIO/Ryzen measurements or monitor scanout measurements.

Native108 passes. Actual full composed RGB matches20 pictures with repeated controls:10 standard and10 with owned-WAD rotations,asset import and active rotation flag verified. Interpolation/audio disabled only for image oracle. Exact package integration remains pending;all published archives/development executable remain unchanged.
