# Report22: latest CPU-r3 on the VAIO

The recorded executable SHA256 is
05efb8ff96d11efb8113041482eae8f2e134755ef8a1511d854766f3cc42ad76,
matching the shared Research8 CPU-r3 diagnostic. The user's confirmation
agrees with the executable evidence. This is actual Windows7 VAIO evidence,
not an inference from the development workstation.

Compared with report21 (Research7), presented pictures average47.170 versus
38.652 FPS, about22% higher. Native processing falls9.237 to8.118ms per
field, and capture falls1.876 to1.505ms per field. These are uncontrolled
playthrough comparisons; the22% figure is not a deterministic benchmark.
Across335 matching quantized camera buckets, average picture intervals
improve28.688 to21.731ms, while composition cost is essentially unchanged
(6.505 to6.582ms). Composition remains a useful optimization target.

The native clock averages60.100 fields/s. That does not imply smooth60FPS:
101 later world picture intervals exceed50ms. Some gaps process six native
fields in one batch, with67–71ms of native processing. Driver presentation
is under1.3ms in these examples, and audio producer wait is zero. These
bursts explain why maintained average simulation speed can still feel
uneven. The largest startup interval includes382.760ms in event processing;
its precise triggering event is not established by this report.

There are no late audio underflows, missing samples or audible drops, and
no single-view fallbacks. One early audio underrun occurs at field334.
Input-event-batch-to-composition average improves31.034 to27.087ms; this
measurement is not end-to-end input latency.

The FPS verifier originally assumed an uninterrupted64-picture history.
The report contains a legitimate visibility/reset at field1269. The verifier
now reconstructs the shorter warm-up history after that reset. All rows
pass (maximum error0.003583FPS), and a deliberately incorrect fixture is
rejected. No game counter arithmetic or timing was changed.

Analysis: optimization-work/report22/comparison.json and fps-analysis.json.
Report22 records CPU-r3. Raster-r5 was prepared later and is the current
shared diagnostic;this report does not measure Raster-r5. Research6 and
previous archives remain available. Actual Ryzen performance for these
newer candidates is still unverified.

Rechecked after the user's renewed request:the folder still contains the
same five files from the17:16–17:21 session on2026-12-16. The executable
hash again matches CPU-r3. Recomputed CSV analysis again finds47.170
presented FPS,60.100 native fields/s and101 late world intervals over50ms.
The current counter verifier passes all13808 timing rows,including one
legitimate reset(maximum reconstruction error0.003583FPS). The request
therefore confirms the existing CPU-burst/composition optimization target;
it is not new performance evidence for Raster-r5 or the private decoder.
