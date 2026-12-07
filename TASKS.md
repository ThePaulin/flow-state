# Implementation task board

Checked items require implementation and acceptance evidence. Link each completed milestone to its build/test report in `docs/validation/`.

## M0 — Foundation

- [x] Inspect current repository, instructions, compiler, CMake, SDKs and existing work.
- [x] Select compatible JUCE/test dependencies and pin exact immutable revisions; record license origins.
- [x] Create platform-aware CMake targets `VoiceMidiCore`, `VoiceMidiTests`, `VoiceMidi` (VST3 + Standalone initially).
- [x] Choose and record stable local plugin/manufacturer/bundle IDs; disable global plugin auto-copy.
- [x] Add explicit sample/seconds/quarter-note units, note/clip contracts and validation.
- [x] Add bar-duration and sample↔beat conversions with 120 BPM/4-bar, 3/4 and boundary tests.
- [x] Add major/minor scale utilities with all-root tests.
- [x] Create a simple honest editor and processor bus-layout negotiation.
- [x] Run available build/tests and document exact commands, versions, artifact paths and unavailable checks.

Evidence: [M0 validation](docs/validation/M0.md), including the initial Debug build, 4/4 suites, 3/3 UBSan suites and Standalone window. Later AU, sanitizer and hosted Windows build evidence supersedes those historical limitations: see [M7](docs/validation/M7.md), [working ASan/UBSan](docs/validation/SANITIZERS.md) and [Windows CI](docs/validation/WINDOWS_CI.md). Real DAW workflows on both platforms remain pending.

## M1 — Capture

- [x] Implement preallocated two-slot ownership and bounded commands/status.
- [x] Add selected-input meter and independent smoothed monitor path.
- [x] Copy callback-local optional host timing into a plain snapshot.
- [x] Implement next-bar arm, exact sub-block copy, stop/end and manual/count-in fallback.
- [x] Handle partial takes, seek/loop/tempo/meter/rate changes and suspended callbacks.
- [x] Preserve previous accepted result on cancellation/failure; enforce capture limits.
- [x] Exercise irregular callbacks, missing timing and zero allocation/deallocation in the callback.

Evidence: [M1 validation](docs/validation/M1.md). Available-platform tests and Standalone meter smoke pass; DAW routing and listening remain untested.

## M2 — Transcription

- [x] Implement source-preserving preparation and anti-aliased analysis resampling with delay mapping.
- [x] Add YIN lag/CMND/interpolation, energy gating and diagnostic confidence.
- [x] Add stable segmentation, repeated-note detection, rest preservation and velocity estimates.
- [x] Add worker cancellation, take/revision validation and old-result preservation.
- [x] Generate deterministic signal fixtures and calculate synthetic pitch/note metrics.
- [x] Add offline annotation/prediction scoring with fixed maximum one-to-one pitch/onset/offset matching, held-out/category/permission metadata checks and no synthetic vocal acceptance. Fifteen focused tests and the Release CTest integration pass; see `docs/VOCAL_EVALUATION.md`.
- [ ] Acquire/annotate permissioned vocal fixtures; reserve held-out singers/phrases.

Evidence: [M2 validation](docs/validation/M2.md). Synthetic and editor-independent integration pass; full M2 exit gate remains pending vocal evaluation (user confirmed no dataset yet).

## M3 — Melody workflow

- [x] Build immutable source/edit/rendered clip pipeline and bounded undo commands.
- [x] Add manual key selection, tentative ranked suggestions and scale-fit locks.
- [x] Implement strength-controlled quantization, collision rules and visible repair warnings.
- [x] Build piano roll with move/resize/delete/split/velocity plus keyboard alternatives and atomic group move/resize/delete.
- [x] Implement bounded synth preview, sample-accurate event bank, loop and panic/stop handling.
- [x] Add versioned state load/save and editor-independent recall without source audio.
- [x] Verify stale jobs, malformed state, undo and no-stuck-note lifecycle behavior.

Evidence: [M3 validation](docs/validation/M3.md). Native synthetic editing and automated component workflow observed; host keyboard/screen-reader behavior remains unvalidated.

## M4 — MIDI handoff

- [x] Write SMF Type 1/0 at 960 PPQ with optional tempo/key/meter and intended end tick.
- [x] Add independent parse/round-trip checks and same-tick ordering tests.
- [x] Prepare current-revision files asynchronously; gate drag until ready.
- [x] Add native external copy drag, safe temporary-file lifetime and Save MIDI fallback.
- [x] Test file failures, cancelled dialogs, multiple instances and lazy host reads.
- [ ] Record real DAW drag/import and trailing-rest/tempo behavior.

Evidence: [M4 validation](docs/validation/M4.md). Thirteen independently parsed synthetic files; native Save/Cancel and copy-drag initiation pass. Full M4 gate requires an actual DAW import.

## M5 — Core MVP completion

- [x] Add half/double speed including scaled clip length/rests/effective grid.
- [x] Implement reversible source-edit mapping from processed display coordinates.
- [x] Add descriptive controls, keyboard actions, recovery text, level/velocity adjustments and honest reanalysis availability.
- [ ] Complete native focus/screen-reader/high-contrast/DPI accessibility validation.
- [x] Measure 20-run synthetic Release analysis, cancellation, ten-minute callbacks, eight-instance stress and peak headless memory.
- [ ] Evaluate held-out vocal accuracy and full DAW memory/callback behavior; native editor measurements are tracked separately below.
- [ ] Complete the core requirement IDs and an end-to-end producer walkthrough.

Evidence: [M5 validation](docs/validation/M5.md), [acceptance matrix](docs/validation/ACCEPTANCE.md). Synthetic timing/performance targets pass in the measured scope. Vocal/producer/accessibility gates remain open; the core MVP is not declared complete.

## M6 — Creative v1

- [x] Add scale-degree third/sixth voices with explicit out-of-scale handling.
- [x] Add triad-per-note mode, root/first/second inversion and drop-2 voicing.
- [x] Add bounded register mapping, voice mute/solo and All/Melody/Generated export.
- [x] Test deterministic examples, state recall, note limits, shared preview input and exact independently parsed creative exports.
- [ ] Compare creative audition to actual imported DAW voices in a listening workflow.

Evidence: [M6 validation](docs/validation/M6.md). Core/editor/export implementation checks pass; inherited real-host/listening validation remains.

## M7 — Release hardening

- [x] Build macOS Release AU and probe the actual AU/VST3 wrappers locally, including the zero-frame regression.
- [ ] Record actual Logic Pro capture, MIDI import and project recall.
- [x] Run available macOS Debug/Release VST3/Standalone builds and core/integration checks.
- [x] Run pinned pluginval 1.0.2 level-5 VST3 validation including GUI tests; exit 0.
- [x] Run Apple's strict AU validator 1.10.0 against the discovered Release component; exit 0. Remove the unchanged task-owned temporary validation copy afterward.
- [x] Run Windows x64 Debug/Release full VST3/Standalone/tool builds and automated tests: hosted run #4 passes 10/10 suites in each configuration. See `docs/validation/WINDOWS_CI.md` for exact commit, toolchain, logs and remaining host limits.
- [ ] Run Windows DAW loading/routing/import/recall workflows. Separate Steinberg SDK validator remains optional additional coverage beyond the passing pluginval/AU checks.
- [x] Publish an honest observed matrix without advertising untested hosts/platforms.
- [ ] Complete the required real DAW/version matrix before a supported release.
- [x] Stress repeated queued capture/Stop/restore, concurrent save, failed replacements, instance isolation and worker destruction.
- [x] Record exact third-party origins, local stable identity and the guarded JUCE AU correction.
- [ ] Resolve final distribution identity and compatible release licensing choices.
- [x] Write local-build/routing/troubleshooting docs reflecting observed behavior and explicit host limitations.
- [ ] Prepare signed distribution artifacts only when release scope/accounts are resolved.
- [x] Add native versioned installer targets for Windows/macOS/Linux under `release/<system>/`, deriving names/metadata from the plugin version; generate and inspect the macOS ARM64 0.1.0 package and pass 11/11 Release suites, including component staging and Debug-package rejection. See `docs/validation/INSTALLERS.md`.
- [x] Produce/verify the Windows x64 installer and validate static MSVC runtime linkage on a native runner; silent install/reinstall/uninstall, byte-identical installed binaries, runtime import inspection and 11/11 suites pass in native run `47799452153`. Commit versioned binaries/checksums under `release/windows/`. See `docs/validation/INSTALLERS.md`.
- [x] Produce/verify Linux x64 `.deb` and `.sh` installers; archive inspection, Debian installation/removal, byte-identical installed binaries and 11/11 suites pass in native run `47799452153`. Commit versioned binaries/checksums under `release/linux/`. See `docs/validation/INSTALLERS.md`.
- [x] Verify clean-runner macOS ARM64 `.pkg` generation, extraction and strict Standalone/VST3/AU bundle signatures after final VST3 manifest signing; 11/11 suites pass in native run `47799452153`. Commit the verified package/checksum under `release/macos/`.
- [ ] Optional Linux ARM64 package validation: the local attempt failed during JUCE tool compilation after host disk exhaustion. No ARM64 Linux binary/package is claimed; use a machine with adequate free disk before advertising it.

Evidence: [M7 validation](docs/validation/M7.md). M7 remains incomplete. Local bundles use ad-hoc development signatures; no permanent global plugin installation, Developer ID/notarized distribution or external release is claimed.

## Discovered work

Add new tasks here with a concrete failure, proposed fix and evidence needed. Do not quietly broaden the first milestone or check off unavailable validation.

- [x] Investigate Cubase 15 live-input report (user confirmed track Monitor off); clarify host/plugin Monitor controls and add mono→stereo negotiation. Exact source-capture regressions pass across three layouts/four rates, 11/11 Release suites pass, and actual local VST3/AU probes pass 12 layout/rate combinations each. See [routing evidence](docs/validation/DAW_INPUT_ROUTING.md).
- [ ] Confirm live capture in the user's Cubase 15/Windows setup with track Monitor on, then verify a rebuilt Windows plugin's mono→stereo routing and host-synchronized capture. Local synthetic tests do not establish the user's issue resolved; version 0.1.1 installers now include the routing fix.

- [x] Reproduce/fix stale export-cache owner-marker CRLF mismatch; isolated filesystem regression preserves active/recent/unowned files and enforces 128-directory/file bounds. Actual writer emits LF. See `docs/validation/EXPORT_CACHE.md`; Windows follow-up remains in CI.

- [x] Diagnose the Clang 17 ASan startup stall with an empty reproducer and sampled recursion; obtain 8/8 current ASan/UBSan core suites using installed CLT 21/SDK 26.5. The older runtime remains unusable here; see `docs/validation/SANITIZERS.md`.
- [x] In M1, separate JUCE Standalone's default feedback input mute from plugin Monitor Off so capture receives real input while output remains silent; verify meter/capture independently of monitor state.
- [x] Complete current Debug rebuild/link using documented compact flags after initial disk exhaustion; ten current suites pass. Full-symbol clean build remains optional/unmeasured.
- [x] Correct D-major scale-fit example to preserve the nearest/lower-tie rule (MIDI 60→59).
- [x] Run separate CLT 21 ThreadSanitizer core checks, including SPSC ownership, worker cancellation and current history/state tests: 9/9 suites, no diagnostics; see `docs/validation/SANITIZERS.md`.
- [x] Share unchanged edit chunks/group selections across bounded undo history without changing schema or behavior; verify byte-identical 64-step undo/redo, chunk boundaries, deletion and branch/clear behavior.
- [x] Freeze raw clip meter independently of next-take settings; schema 2 migration and legacy long-clip recovery tested.
- [x] Serialize application command producers and join processor-owned control service before slot/worker destruction.
- [x] Add acknowledged Reset barrier so a queued Record cannot overwrite recalled notes.
- [x] Fix Cmd/Ctrl+Z key-code handling; automated editor Undo/Redo checks pass.
- [x] Keep processed split functional with muted root; regression test passes.
- [x] Fix pinned JUCE AU zero-frame render cache with reproducible hash guard; all original wrapper probe cases pass.
- [x] Add modifier/lasso/Cmd-Ctrl+A selection, atomic group editing and one-command undo; persist primary/group in compatible schema 3. Core and component gesture/recall tests pass.
- [x] Repair stale local AU/Standalone bundle signatures after linking; strict AU validation succeeds with a temporary physical bundle copy.
- [x] Preserve an uncertainty pattern on minimum-width notes and expose hover details through an editor-owned scaled tooltip window; raster/tooltip component checks pass.
- [x] Show bar:beat labels and the selected straight/triplet grid, scaled in Processed view and based on frozen source meter; timeline component checks pass.
- [x] Keep active retake progress visible after audio-free state recall instead of replacing it with the restored-audio banner; synthetic editor workflow passes.
- [x] Show actual read-only host BPM/meter with stopped/missing/suspended timing states; retain Manual fallback values. Coherent concurrent publication, zero callback new/delete and native synthetic editor checks pass; see `docs/validation/HOST_TIMING_DISPLAY.md`.
- [x] Measure reference-machine native-peer/editor-timer workload: adaptive renderer passes 225,000 callbacks over ten minutes (zero measured new/delete, p99.9 CPU 1.33% of deadline, kernel peak 171.893 MiB) and maximum 96-second/96 kHz analysis/history case (184.799 MiB). Initial failures and exact source/scope are recorded in `docs/validation/EDITOR_PERFORMANCE.md`.
- [ ] Verify full unlocked foreground editor/meter performance and the remaining native accessibility pass. Native Cocoa keyboard focus/traversal passes on 2026-12-04, and 422 foreground samples pass a 15-second smoke. Full timed runs are invalidated by app/key focus loss; earlier timed-run foreground visibility remains unverified. Full screen-reader/high-contrast/DAW/DPI/window/history variants remain unvalidated. See `docs/validation/EDITOR_PERFORMANCE.md`.
- [x] Rerun the native workflow after desktop unlock: actual keyboard/Cocoa focus, disabled-action traversal and Cocoa-to-component focus now pass. See `2026-12-04-native-accessibility-editor.json` and `docs/validation/NATIVE_ACCESSIBILITY.md` for scope.
- [x] Verify Cocoa tree membership, button roles/names/enabled states/native frames and dynamic action names; reproduce/fix static Stop/Audition titles. Expose low-confidence scores through the keyboard selector and verify its actual Cocoa value. The December 3 locked-desktop focus check was unavailable; the December 4 native focus rerun passes. Full accessibility remains pending. See `docs/validation/NATIVE_ACCESSIBILITY.md`.

## Requested extension — Live MIDI (2026-12-07)

- [x] Add a causal streaming detector on a joined processor-owned worker, bounded generation-tagged audio/decision queues, live note scheduling and overload release; test synthetic tones/rests/vibrato/invalid input at four rates, callback allocation and lifecycle interruptions.
- [x] Advertise MIDI output while preserving effect/plugin identity and existing parameter order; verify generated note-on/off delivery through actual VST3 and AU wrappers. Add prepared MIDI-buffer ownership so callback output cannot resize host storage.
- [x] Add accessible Live MIDI control, Stop/Escape, editor-independent streaming and explicit off-on-restore behavior; native editor integration, Release 12/12, ASan/UBSan 10/10, ThreadSanitizer 10/10 and pluginval level 5 pass. Document direct destination-track routing and causal delay. See [live validation](docs/validation/LIVE_MIDI.md).
- [x] Build and collect 0.1.1 Live MIDI installers on native Windows x64, macOS ARM64 and Linux x64 runners; 12/12 suites each, platform payload/lifecycle checks and local installer checksum verification pass. Preserve 0.1.0, retain provenance/test evidence, and commit the versioned artifacts. See [0.1.1 installer validation](docs/validation/INSTALLERS_0_1_1.md).
- [ ] Verify Cubase 15 input-menu discovery, instrument-track assignment and direct MIDI recording/replay using the 0.1.1 Windows build. Check host-specific delay, stuck-note recovery and permissioned vocal usability; actual DAW acceptance remains open.
