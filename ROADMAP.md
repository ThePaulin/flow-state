# Implementation roadmap

Milestones are ordered by dependency, not promised dates. Build one vertical slice at a time. The original kickoff covered M0; the current user goal requests all milestones. Feature implementation has progressed through M6 and available M7 checks, while external acceptance gates remain open. See `TASKS.md` and `docs/validation/ACCEPTANCE.md`; implementation alone does not complete a milestone.

## M0 — Build foundation and musical time

Deliver pinned JUCE/CMake project, plugin/Standalone shells, plain editor, portable core tests, stable local development IDs, and a documented build path. UI contains honest placeholders for unimplemented controls, without pretending to record or transcribe. Configure platform-aware formats; AU can remain disabled until M7.

**Exit gate:** available-platform Debug build and core tests pass; Standalone opens if a GUI is available; plugin loads in a test host if available. At least timing/bar/sample conversions and scale utilities have meaningful tests. Missing SDK/GUI/host checks are identified explicitly. Record exact dependency/compiler versions.

## M1 — Reliable bar capture

Add routing meter, monitor control, capture ownership slots, host/manual timing and Armed/Recording/Partial states. Retain prior take safely. No detector is required yet; expose captured duration/diagnostics through a simple view.

**Exit gate:** four bars at 120 BPM equal 8 s; starts/ends are correct across irregular callbacks; manual fallback is visible; seek/loop/tempo change tests pass; no callback allocation/blocking. Standalone and one available VST3 host routing are exercised where possible.

## M2 — Raw audio-to-note conversion

Implement preparation/resampling, YIN baseline, voiced gating, segmentation and confidence on a cancellable worker. Add synthetic fixtures and an offline diagnostic output path. Display raw notes; a simple audition path may start here if useful for listening tests.

**Exit gate:** silence/tones/repeated notes/leaps produce expected results; synthetic metrics are measured; cancellation/stale-result tests pass; first permissioned vocal evaluation is recorded with weaknesses visible. No scale correction is used to conceal pitch-detection errors.

## M3 — Shape and edit a melody

Add raw/source/processed note views, basic source-note editing, key suggestions/manual selection, scale fit, quantization strength and undo/redo. Add internal synth audition and deterministic scheduling. Persist notes/settings with versioned state; restored sessions clearly lack voice audio.

**Exit gate:** scale/rhythm examples pass; edits and musical changes undo correctly; repeated slider changes are idempotent; playback stops cleanly; state round trip works without an editor.

## M4 — DAW handoff

Implement validated Type 1/Type 0 MIDI, metadata options, current-revision temporary export, external file drag and Save fallback. Add independent parser verification and at least one real import workflow.

**Exit gate:** note data survives export/import, trailing-rest/EOT behavior is recorded, stale revisions cannot be dragged, file lifetime is safe, and save failures preserve the clip. Native drag and MIDI file export are tested separately.

## M5 — Complete the core MVP

Add half/double speed, source-to-processed edit mapping, refined confidence/recovery UI, velocity control, accessibility and the first meaningful vocal quality pass. Confirm all core acceptance IDs in `PRODUCT_REQUIREMENTS.md`.

**Exit gate:** a person can sing, correct, audition, export and reopen a useful composition end to end. Vocal metrics/performance meet targets or explicitly documented remaining work blocks release. Core MVP is complete only through actual evidence.

## M6 — Creative v1 extension

Implement diatonic third/sixth voices and triad-per-note mode, chord inversion, close/drop-2 open voicing, register checks, per-voice mute/solo and selective export. Keep melody correction distinct from harmony generation.

**Exit gate:** deterministic examples and major/minor cases pass; all voices audition/export consistently; out-of-range or chromatic source cases produce clear behavior. No inferred progression/voice-leading claim is made.

## M7 — Platforms, hosts and release hardening

Finish AU, test Logic Pro, expand Windows/macOS DAW coverage, stress multiple instances, run validators, verify project recall and document user routing. Record dependency notices, stable release identity and compatible framework/SDK licenses. Prepare signing/notarization/installers only when distribution is in scope and required accounts exist.

The 2026-12-06 user request brings Windows/macOS/Linux development installers into
scope. Unsigned packages need no signing account; signing/notarization and supported
release acceptance remain separate. See `release/README.md` and the installer
validation report. Linux packaging does not complete the existing real-host gates.

**Exit gate:** actual build/host matrix supports the advertised platforms and formats; no unresolved critical crash, timing, stuck-note or data-loss issue; docs match behavior. Do not mark a release ready when a required host is untested; narrow the advertised set or finish testing.

## Later candidates

More scales/modes, robust tempo-map capture, additional meters, explicit source-audio sidecar persistence, better same-pitch reattack detection, alternative pitch models benchmarked against YIN, melodic mirror inversion, voice leading, accompaniment and polyphonic input. Each needs its own evidence and scope decision; they are not hidden requirements of M0.

## Requested extension — Live MIDI (2026-12-07)

Add a bounded causal worker stream, MIDI output capability, an opt-in editor control and destination-track recording instructions. Portable synthetic and processor lifecycle checks plus actual VST3/AU event-output probes validate implementation. Real DAW assignment/recording and vocal usability remain independent acceptance gates; this extension does not close M2/M4/M7 external gates.
