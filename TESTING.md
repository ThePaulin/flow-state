# Testing and validation

All thresholds below are initial release goals. Current implementation/validation scope is recorded in [the acceptance matrix](docs/validation/ACCEPTANCE.md) and M0–M7 reports under `docs/validation/`. Synthetic DSP/performance, local wrappers, pluginval and strict AU validation have evidence; permissioned vocal and real DAW workflows remain pending. Save actual results without turning missing checks into passes.

## Test layers and tools

Use CTest to run deterministic C++ core tests. Select and pin a modest test framework or a small assertion harness; avoid introducing several frameworks. Use a separate independent SMF parser in development for export interoperability. Offline Python tools are allowed for fixture creation/annotation/evaluation, but are not runtime dependencies.

Add tests with behavior, not getter coverage. First test pure timing/scales/transforms, then DSP fixtures, processor lifecycle/state, and real hosts. Run ASan/UBSan on supported standalone/core builds; use TSAN where feasible for ownership/queue harnesses. A clean sanitizer run is evidence, not proof of real-time safety. Inspect callback paths and instrument allocation/deallocation explicitly.

## Deterministic unit and integration cases

| Area | Required checks |
|---|---|
| Capture timing | 1/4/16 bars; 3/4 and 4/4; 40/120/240 BPM; 44.1/48/88.2/96 kHz; start/end inside blocks; exact planned frame count |
| Block handling | 0, 1, 32, 64, 127, 128, 256, 512, 1,024, and irregular block sizes; no assumption of a fixed callback size |
| Transport | Null playhead, missing optional fields, stopped host, negative preroll PPQ, seek, loop wrap, BPM/meter change, suspended callbacks, device reset |
| Capture capacity | Allocation failure, full queue/slots, max duration, cancellation while finalizing; old take survives |
| DSP | Silence, DC, clipped/NaN/Inf input, tone range edges, harmonic-rich tones, octave jumps, vibrato, slides, repeated same-pitch notes, breath gaps |
| Scale/key | All 12 roots × two modes, tie direction, relative-key ambiguity, insufficient notes, out-of-scale locks, no post-correction key feedback loop |
| Rhythm | Strength 0/0.5/1, straight/triplet grids, midpoint ties, collisions, clipping at end, very short notes, repeated rebuild idempotence |
| Speed | Half/double inverse within floating tolerance; scales clip length and rests, preserves pitch/velocity |
| Creative | Major/minor diatonic third/sixth, explicit triad/inversion/drop-2 examples, register overflow, unique voices and export selection |
| MIDI | Type 0/1, 960 PPQ, note-off before retrigger, positive duration, no hanging notes, EOT at clip length, optional tempo/key/meter metadata |
| State | Round trip with no editor, missing audio, oversized/corrupt/unknown schema, invalid references/IDs, NaN/Inf, note limits and cancellation during restore |
| Revision safety | New edit/load/take during analysis/export; stale results never replace current notes/file |
| Preview | Loop, stop, seek, bank swap, editor close, voice stealing; no stuck voice or wrong event offsets |

## Pitch and note accuracy protocol

Generate deterministic tones/harmonic stacks with exact f0 and onset labels. Exclude at least one full analysis window around ground-truth boundaries for steady-frame accuracy metrics. Initial clean synthetic gate: ≥99% valid voiced interior frames within 25 cents across 65–1,200 Hz, with octave-error rate reported separately. Silence produces zero finalized notes; a documented noise-only suite must not yield stable melody notes.

Build a permissioned vocal fixture set of at least 30 phrases from at least five different singers, mixing hums/vowels/short syllables, registers, repeated notes, leaps and dynamics. Target 4–16 notes per phrase. Keep singer identities out of report filenames. At least 20% of singers/phrases must be held out from threshold tuning; split by singer where the set permits. Record licenses/consent and whether audio can be checked into the repository. Private fixtures may stay local while summary metrics remain shareable.

Annotate intended MIDI pitch, audible onset and offset; use two listeners and adjudicate disagreements greater than a semitone or 30 ms. Report label ambiguity separately rather than treating intention as an acoustically certain truth.

A predicted note matches at most one reference note when integer pitch is exact and onset error ≤50 ms. Choose a deterministic maximum one-to-one matching. Compute micro precision, recall and F1 across phrases; unmatched predictions are false positives and missed notes false negatives. Initial clean vocal target: F1 ≥0.85; median matched onset absolute error ≤30 ms. Also report F1 including offset tolerance `max(50 ms, 20% reference duration)`, octave errors, repeated-note splits/merges and per-singer results. Do not hide poor registers in a single average.

No claim of performance on polyphonic recordings or singing over loud speakers follows from clean monophonic tests. Publish challenging/noisy subset results separately.

The implemented offline scorer and local manifest/annotation format are documented in [VOCAL_EVALUATION.md](docs/VOCAL_EVALUATION.md). It uses raw analyzer CSVs, deterministic maximum one-to-one matching, independently recomputed offset-aware matching, micro scores, cohort diagnostics and input hashes. Synthetic data always remains ineligible for vocal acceptance review. Its metadata checks do not authenticate consent or recording identity; review the actual permissioned dataset before recording a vocal gate result.

## Performance protocol

Declare reference machine, OS, CPU, memory, power mode, build type, sample rate, buffer size and JUCE revision. Measure Release builds after warm-up, with at least 20 repeated takes of the same four-bar 120 BPM fixture. Target median analysis completion ≤2 s and p95 ≤3 s for that 8 s take; maximum-length analysis remains cancellable, with worker cancellation target ≤100 ms.

Measure capture/preview callback work separately from worker transcription. Initial target p99.9 callback CPU time <25% of the block deadline over a ten-minute run at 48 kHz/128 samples on the reference machine (deadline ≈2.67 ms). Instrument zero callback allocations/deallocations, blocking locks, I/O and UI calls. Include meter display, repeated settings changes, preview and analysis in stress runs. Run 8 instances as a stress observation; do not promise the one-instance memory/CPU target scales unchanged.

Peak per-instance memory target ≤192 MiB at 96 kHz with two 120 s mono slots and one active analysis. Log measured memory and remaining headroom. If the initial detector misses timing/performance gates, profile first, then document algorithm/scope changes; never move analysis into the callback to hide worker time.

## Manual DAW scenario

For each target host/version available:

1. Scan/load the built format; confirm layout, resize, keyboard access and microphone routing.
2. Record a metronome-aligned four-bar phrase at 120 BPM with leading/trailing rests. Confirm the exact capture interval.
3. Try stopped transport, missing input, early Stop, loop wrap, seek and BPM change; confirm partial-take handling and old-result preservation.
4. Choose key/fit/quantization; edit a note; undo/redo; halve/double speed. Confirm clip length and audition agree.
5. Drag All voices to a MIDI/instrument track; separately Save and import the same revision. Check pitch, velocity, note timing, track names, tempo-import behavior and host treatment of trailing silence.
6. Save/reload the DAW project, close/reopen the editor, duplicate instances and change device rate. Confirm notes survive and audio-unavailable status is honest.
7. Cancel analysis/export repeatedly, remove the plugin while a worker is active, and quit/reopen the host. Confirm no crash, leaked temp file storm or stuck preview.

Record Pass/Fail/Not tested per behavior, exact versions and reproduction steps for failures. Use JUCE's test host and a pinned validator such as pluginval if available, after verifying its origin/license. AU validation belongs to the AU milestone; validator success does not replace actual DAW testing.

## Release gate

Installer validation stages named components into temporary roots, compares built
and installed bundle contents, checks plugin/package version agreement, preserves
executable permissions/signatures and rejects unexpected build/SDK payloads.
`Tools/verify_installers.py` expands actual macOS/Linux packages without installing
globally. The installer workflow additionally exercises Windows silent installation,
reinstallation, uninstallation and runtime import checks, plus Debian installation
and removal, on disposable native runners. Record actual
results in `docs/validation/INSTALLERS.md`; build/payload success does not replace
DAW/device testing. Package generation rejects non-Release configurations.

Required: portable/core and platform builds pass; fixture metrics meet agreed gates or limitations are explicitly accepted; no known crash/stuck-note/callback-blocking issues; state round trip works; exported files validate independently; primary host matrix is completed or the advertised supported list is narrowed honestly; dependency licenses and distribution identity are recorded. Signing/installers are separate packaging work after a verified local build.

## Live MIDI extension

Run `Core.liveMidi` for causal four-rate synthetic pitch/rest/vibrato/invalid-input behavior and bounded callback work. `Plugin.Processor` additionally exercises paced worker output, event offsets/channel, silence/disable/bypass/seek/input/device/restore/reset note-off behavior, overload release/recovery and callback allocation probes. Run the actual `Tools/PluginHost` VST3/AU probes to validate event-bus delivery, and native editor integration for the Live MIDI switch, reopen and Escape. Portable ASan/UBSan and ThreadSanitizer include the new streaming/queue code. See `docs/validation/LIVE_MIDI.md` for observed results and the separate real-DAW direct-recording gate. Generated tones are not vocal accuracy/latency acceptance.
