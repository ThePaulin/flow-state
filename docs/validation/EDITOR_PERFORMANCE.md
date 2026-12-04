# Native editor performance — 2026-12-03

Reference: Apple M1 MacBookAir10,1, 16 GiB, macOS 26.6.1 (25G76), Release Xcode 26.3/Apple Clang 17/SDK 26.2, pinned JUCE `dabd5ad13cd869cba41046947fffc8e5ce5cd662`. Recorded power settings have low-power mode 0. Exact source/binary hashes, environment and start times: [initial tiled renderer](measurements/2026-12-03-editor-performance-receipt.json), [adaptive renderer](measurements/2026-12-03-adaptive-editor-performance-receipt.json). Each measurement's implementation files and executables remained fixed during its run. The initial drawing source is [archived and hash-verified](measurements/2026-12-03-tiled-roll.cpp.txt).

The project-owned macOS `VoiceMidiEditorBenchmark` runs the actual 1000×680 editor in a native peer with the message loop and normal 30 Hz snapshot/meter timers. A separate thread supplies generated sine input and synthetic host timing to the processor. It opens no microphone or audio device. These are native-editor observations, not a DAW, hardware-underrun, vocal-quality or accessibility test. Ordinary desktop activity remains possible; this is not a laboratory isolation claim.

During later Cocoa focus diagnosis macOS reported the console logged in with its **screen locked**. [Timestamped session observation](measurements/2026-12-03-graphical-session.json). Lock state was not recorded during the timed runs, so they establish the measured native-peer/timer workload and memory, **not verified unlocked foreground display/compositing**. The peer's `isShowing()` flag and UI ticks are not proof that a person could see it. Repeat foreground visibility/focus/accessibility checks on an unlocked desktop before closing that gate.

## Maximum-memory failure and correction

The first active-editor scenario failed the 192 MiB target: sampled whole-process physical footprint reached **257.097 MiB**. [Initial result](measurements/2026-12-03-editor-memory-initial.json). Profiling found large CoreGraphics per-rectangle display lists and graphics buffers in addition to the audio/history allocations: [allocation classes](measurements/2026-12-03-editor-initial-heap.txt), [memory regions](measurements/2026-12-03-editor-initial-vmmap.txt). Rectangle batches and compound paths alone did not meet the target; those exploratory results remain in the measurements directory.

Dense clips paint only visible software RGB tiles, each at most 1024×1024 pixels, before native composition. This avoids a full image of the scrollable 800% roll. Tile overlap fixes fractional-scale seams; native raster tests cover solid fills at dense boundaries (allowing one colour code of software rounding), partially clipped painting and minimum-width uncertainty dashes/tooltips. Drawing order and note operations remain unchanged. Small clips with at most 64 combined source/rendered notes use native drawing directly to avoid repeated image allocation/compositor copies.

Undo history now shares immutable unchanged 64-note chunks and selected-ID vectors instead of copying all 4,096 edits/selected IDs for each small velocity edit. Changed chunks remain private. Metadata and reconstructed edits preserve source lineage and exact note values; the 64-command limit and state schema 3 remain unchanged. Application-side allocation/reclamation stays outside the callback.

The unchanged stress fixture prepares both 120-second/96 kHz mono slots, 4,096 prior edits and selected IDs, 64 undo commands, the visible editor, and a complete 96-second take/analysis. Adaptive-renderer whole-process **kernel footprint peak: 193,776,256 bytes / 184.799 MiB**, below 192 MiB. No baseline subtraction is applied. [Adaptive result](measurements/2026-12-03-adaptive-editor-memory.json). The preceding tiled-only version measured **190.362 MiB** in its [final trial](measurements/2026-12-03-editor-memory-final.json); three repeats measured **184.487, 191.315 and 190.049 MiB**: [first](measurements/2026-12-03-editor-memory.json), [second](measurements/2026-12-03-editor-memory-repeat2.json), [third](measurements/2026-12-03-editor-memory-repeat3.json).

Unlike earlier sampled-only reports, these use the kernel's `ledger_phys_footprint_peak` as well as current footprint, so short-lived peaks count. A 192.315 MiB failure during this refinement remains recorded in [the pre-selection-sharing result](measurements/2026-12-03-editor-memory-kernel-before-selection.json). Headroom is tight; these passing trials do not guarantee other window sizes, native DPI/host scaling, every possible 64-edit history or full-DAW process memory.

## Timed callback measurement

The first ten-minute tiled-only run passes the callback target: **225,000 callbacks**, zero measured C++ new/delete, p99.9 thread CPU **40.625 µs** (1.52% of the 2,666.67 µs deadline), wall **64.625 µs**, 53 completed takes and 527 settings changes, with nonzero preview PCM. However, whole-process kernel footprint peaked at **199.815 MiB**, above the memory budget. [Recorded result](measurements/2026-12-03-editor-callbacks.json). Callback success alone did not close the memory issue.

Using native drawing for small clips reduces a preliminary 30-second trial to **163.956 MiB**: [short adaptive trial](measurements/2026-12-03-adaptive-editor-smoke.json). The full adaptive rerun also passes:

| Check | Observed result |
|---|---|
| Native editor, 48 kHz/128 frames, 600.001 seconds | 225,000 callbacks; zero measured C++ allocations/deallocations |
| Callback p99.9 thread CPU | 35.334 µs, **1.33%** of the 2,666.67 µs deadline; below 25% target |
| Callback p99.9 wall time | 68.625 µs, including instrumentation/output-check overhead |
| Whole native process kernel footprint peak | **180,243,328 bytes / 171.893 MiB**; below 192 MiB |
| Concurrent application activity | 53 accepted capture requests and completed takes; 527 settings changes; nonzero preview PCM |
| UI activity | 15,831 timer ticks with native peer showing; timers request 30 Hz, actual delivery about 26.4 Hz |
| Refreshed eight-instance headless run | 30.0096 seconds; 90,000 callbacks; all eight complete captures; zero measured C++ new/delete |
| Eight-instance p99.9 CPU / wall | 30.542 / 50.542 µs per callback; sampled whole-process footprint 772,246,400 bytes |

Raw results: [adaptive native soak](measurements/2026-12-03-adaptive-editor-callbacks.json), [eight instances](measurements/2026-12-03-adaptive-eight-instances.json). The eight-instance tool retains its earlier sampled-footprint metric and has no editors. It does not establish eight real DAW instances, a per-instance memory scaling guarantee, hardware listening or audio-device underruns. The measured implementation/executable hashes were rechecked after completion and matched the receipt. A copy of the measured [editor implementation](measurements/2026-12-03-performance-editor.cpp.txt) preserves the exact UI version for later accessibility refinements.

The final accessibility metadata refinements have a separate [source/executable receipt](measurements/2026-12-03-accessible-ui-smoke-receipt.json). Their current-build maximum-take check passes at **185.737 MiB**: [result](measurements/2026-12-03-accessible-ui-memory.json). A **30.0009-second / 11,250-callback** regression passes with zero measured C++ new/delete, two completed takes, nonzero preview PCM, p99.9 CPU **43.334 µs** and **163.612 MiB** kernel peak: [short regression](measurements/2026-12-03-accessible-ui-callbacks-smoke.json). This does not relabel the separately hashed ten-minute baseline as a new ten-minute test of every later UI metadata change. Capture/DSP/callback and adaptive drawing implementations remain unchanged by these title/selector-name refinements. Foreground visibility remains unverified.

The harness measures 48 kHz/128-frame callbacks while the native editor/meter updates, musical settings change, preview emits nonzero PCM, and repeated generated captures are analyzed. It records callback C++ allocation/deallocation, thread CPU/wall distributions, accepted capture requests and observed completed takes. Timings include measurement overhead; the CPU target is p99.9 below 25% of the 2.66667 ms block deadline. Direct malloc, host wrappers, audio-driver scheduling and unrelated host allocations are outside the allocation counter.

## Reproduce

Build Release with tools enabled, then run in a native macOS graphical login session:

```sh
build-release/VoiceMidiEditorBenchmark --memory
build-release/VoiceMidiEditorBenchmark --callbacks 600
build-release/VoiceMidiBenchmark --callbacks 30 8
```

The last command is the separately scoped **headless** eight-instance observation. Close the task-owned editor by letting its measurement finish; no system audio or accessibility setting changes are required. Real DAW routing/import/recall, full host memory, Windows and native screen-reader/high-contrast/DPI validation remain pending.

## Foreground validation follow-up — 2026-12-04

The resumed native workflow now passes actual keyboard/Cocoa focus: [result](measurements/2026-12-04-native-accessibility-editor.json). The previously optional lock flag was no longer reported; the test acquired an active key window and exercised both focus directions. This does not retroactively prove foreground visibility during the December 3 timed measurements.

The macOS benchmark now accepts `--foreground`. It uses a normal document window and requires a graphical session without a reported lock, active application, key/visible window and `NSWindowOcclusionStateVisible` on every sampled measurement UI tick. Failed startup or any failed measurement sample invalidates the run; no completion JSON is emitted. The WindowServer bit means at least part of the window is unoccluded, not a pixel-by-pixel screenshot guarantee. Native session/window queries run on the message thread, outside callback timing/allocation instrumentation.

A 15-second smoke passed **422 foreground samples**, 5,625 callbacks, zero measured C++ new/delete, nonzero preview PCM and one completed capture: [report](measurements/2026-12-04-foreground-document-smoke.json). This is a smoke check, not the required ten-minute validation.

Full runs have not passed. Startup was rejected when the window was visible/unoccluded but the application was not active/key: [diagnostic](measurements/2026-12-04-foreground-activation-failure.txt). A later bundled-app run was invalidated after focus loss. Retrying without desktop automation was also invalidated after **61 samples**, with `app_active=0, key_window=0, visible=1, unoccluded=1`: [failure](measurements/2026-12-04-foreground-isolated-failure.txt), [exact run hashes](measurements/2026-12-04-foreground-isolated-receipt.json). No successful foreground ten-minute result or foreground maximum-memory result is claimed.

A final silent-start retry, without initial process-ID output or desktop automation, exhausted its 180-second activation deadline: `app_active=0, key_window=0, visible=1, unoccluded=0`. [Startup failure](measurements/2026-12-04-foreground-quiet-failure.txt). This does not establish what caused focus loss in the other attempts. Empty JSON files from invalidated attempts were removed; their diagnostic text and run receipts remain. Further foreground retries need a desktop session that can keep the benchmark active and visible.

The tool is now a Retina-capable local app bundle at `build-release/VoiceMidiEditorBenchmark.app`, with a separate development-only bundle ID and ad-hoc signature. The existing `build-release/VoiceMidiEditorBenchmark` CLI path is preserved as a generated symlink. Product plugin identities, schemas, runtime source and artifact hashes are unchanged. Desktop automation recognized neither the former bare executable nor its name; selecting the new bundle timed out, so no screenshot or computer-use validation is claimed.

For a manual foreground retry, run `build-release/VoiceMidiEditorBenchmark --callbacks 600 --foreground` and keep that native application active, key and visible until completion. Run `--memory --foreground` separately. A task-owned `caffeinate -d -i -w <pid>` assertion was used for these attempts and ended with each process; persistent power settings were not changed. The foreground branch permits up to 180 seconds for activation before timing starts. Inspect the result fields and process exit status; an empty result file is not a pass.

The final local Release CTest rerun passes **10/10 suites**: [test log](measurements/2026-12-04-final-release-tests.txt). These tests cover the core and processor integration, not native foreground visibility. The product binaries still match the December 3 artifact receipt; this follow-up changes measurement tooling and documentation.
