# Host and platform integration

## Plugin contract and routing

Build an audio effect, not a MIDI-only effect or instrument. Accept mono or stereo audio input and produce mono/stereo audio output as validated by the wrapper. Analyze selected input L or R (L by default); do not average stereo channels blindly because opposite polarity can cancel. Support at least mono→mono and stereo→stereo; enable mono→stereo only if the actual host/wrapper negotiation works and is tested. Extra/unsupported layouts are rejected clearly.

Inside a DAW the host owns device selection and microphone permission. The plugin receives the track's routed audio; it must not open another audio device. Standalone owns an audio device manager and offers input/output selection, permission/error recovery and manual timing. Pass incoming MIDI through unchanged only if a later MIDI-input/output configuration explicitly supports it; initial builds advertise no MIDI dependency.

With Monitor Off, input is captured/analyzed but not passed to the output. Internal preview still renders to output. With Monitor On, selected input is gain-smoothed and routed to outputs with headroom, then mixed with preview. Clearly document this voice-tool behavior for users inserting it on existing audio. No permanent processing latency is reported solely because post-capture analysis takes time; report actual audio-path latency if one is introduced.

Host bypass may bypass the callback or change input routing. Bypass is never a reliable capture mode. Stop/flag an active take if the host stops delivering expected data or resets preparation; exact detection may be delayed until callbacks resume. Do not guess missing samples from wall-clock time.

## Timing availability

Take a callback-local host snapshot containing optional sample position, PPQ, BPM, meter, last-bar PPQ and playing state. Access JUCE playhead only from `processBlock`, then publish plain copied fields to other threads. [JUCE's timing API](https://docs.juce.com/master/classjuce_1_1AudioPlayHead_1_1PositionInfo.html) explicitly allows missing fields; the wrapper must tolerate each absent value.

Host-synced bar recording requires valid PPQ, BPM, meter, playing state and a trustworthy bar origin. Prefer host last-bar PPQ; derive bar alignment only when the host timeline origin is known and meter is stable. If that origin is unavailable, offer manual start instead of promising next-bar alignment. Sample position helps detect discontinuities; where absent, compare PPQ progression with declared tolerances.

Freeze supported BPM/meter at arm time. Manual mode exposes BPM 40–240 and 3/4 or 4/4; callbacks still supply the audio sample clock. Defaults are visibly labeled Manual, never presented as host-derived values.

The editor polls one lock-free packed 64-bit display snapshot, preserving coherent callback-observed BPM/meter and readiness. Millibpm rounding is display-only; capture uses original doubles. Missing/invalid fields clear individually, unsupported values remain identifiable within display bounds, and stopped/suspended timing never claims synchronization. Preparation/release/bypass clear old observations. See `docs/validation/HOST_TIMING_DISPLAY.md` for synthetic validation; real DAW checks remain pending.

## Bar selection and sample boundaries

At valid running-host arm time, compute next bar strictly after the command's observed musical position, using last-bar origin and `barQuarterNotes = numerator*4/denominator`. A command arriving just after a boundary waits for the following bar. For each callback crossing the planned start, compute sample offset from the current PPQ and frozen tempo, round to nearest sample, clamp to block bounds and include only samples from that offset.

Use the same absolute start boundary to compute end: `plannedSamples = round(bars * barQuarterNotes * 60 / bpm * sampleRate)`. Stop at exactly that many included samples, copying only the valid subrange of the final block. Count-in/waiting samples are excluded. In manual immediate mode start at the first callback after the command; in manual count-in mode count exactly one bar using the same sample clock.

At four bars, 4/4, 120 BPM: 16 quarter notes, 8 seconds, 384,000 samples at 48 kHz. At 16 bars, 4/4, 40 BPM: 96 seconds, below the 120-second capture cap. A partial take has actual length derived from its included samples, not the planned whole bars.

## Discontinuity policy

In host-synced mode, compare successive callback positions with expected progression; account for rounding with a tolerance of max(2 samples, 0.001 quarter note in samples). Tempo change >0.01 BPM, any supported meter change, backwards/jumped sample/PPQ position beyond tolerance, host stop, loop wrap or device/sample-rate reset ends the active take as **interrupted**. For constant-tempo capture there is no attempt to concatenate loop passes or follow an automation map. A take does not silently continue in manual mode after losing host timing.

Manual capture ignores host tempo, meter, seek and loop changes; it uses its own frozen sample-clock timeline. Device/rate reset, capacity exhaustion and explicit Stop still interrupt it.

If the interruption is at the first sample with no captured audio, cancel with explanation. Otherwise freeze the valid samples and ask Keep/Analyze or Discard. Keep uses the frozen original timebase and actual duration. The previous accepted take remains intact until replacement analysis succeeds. A stop button during recording follows the same partial-take flow; during Armed it simply cancels. Unexpected transport changes during preview stop/silence it without changing captured notes.

When a host callback itself spans an unreported mid-block tempo change, exact reconstruction is not guaranteed. The v1 contract is steady tempo; document the limitation and interrupt on the next detected change. Do not advertise tempo-automation support.

## Platform and wrapper notes

- VST3 on macOS/Windows is the first plugin target. Internal audition and MIDI files avoid reliance on host MIDI routing from an effect.
- AU is the planned Logic Pro format; validate audio-effect bus negotiation, preview, state and file drag explicitly. Do not claim Logic support from a VST3 build.
- Standalone uses manual BPM/meter and its own mic/input selection. It has no host playhead.
- Microphone permissions, app identity and native dialogs must be tested in the actual Standalone build. DAW/plugin permission behavior may differ.
- Use asynchronous native save dialogs with lifetime-safe callbacks. File drag/import is empirical per OS/DAW; Save MIDI is always the fallback.
- Disable build-time copying to global plugin folders initially. Load a development artifact through the host's configured scan path or document the manual installation step. Signing/notarization/installers come after local validation.

## Target host matrix (planned, unverified)

The 2026-12-06 installer request adds native Windows/macOS/Linux packaging. See
`release/README.md` for install/remove paths and `docs/validation/INSTALLERS.md` for
observed checks. Build-time global copying remains disabled; only running an
installer writes to those paths. Linux VST3/Standalone packaging is experimental,
with no Linux DAW/device claim. Packaging does not establish a supported release.

| Platform | Format | Host | Priority |
|---|---|---|---|
| macOS Apple Silicon | Standalone | Native device I/O | Development |
| macOS Apple Silicon | VST3 | REAPER | First integration smoke test |
| Windows x64 | VST3 | REAPER | First Windows integration |
| macOS/Windows | VST3 | Ableton Live | Core producer workflow |
| Windows x64 | VST3 | FL Studio | Routing/drag verification |
| macOS Apple Silicon | AU | Logic Pro | AU release gate |
| macOS/Windows | VST3 | Cubase | Additional release coverage |

For each available host, record exact DAW/OS/format/version, input routing, stopped/running callback behavior, capture alignment, project reload, audition, drag and file import. “Not tested” is a valid status; “supported” needs evidence. Verify other versions before expanding the advertised range.

## Current local observations — 2026-12-03

macOS Apple Silicon Debug Standalone/VST3 and Release Standalone/VST3/AU build. The local project-owned JUCE probe loads actual VST3/AU binaries and verifies finite Monitor Off output, eight mono/stereo/rate configurations, irregular/zero blocks and nonempty wrapper-state smoke. A guarded correction to the pinned JUCE AU zero-frame render cache is required and recorded in M7/notices. Independent pluginval 1.0.2 level-5 VST3 validation including editor/state/automation passes. These checks do not establish microphone routing, project recall of an edited composition in a DAW, native MIDI import or Logic compatibility. The planned host table above remains unverified; no supported distribution matrix is advertised. See `docs/validation/M7.md` for commands and exact evidence and `docs/USER_GUIDE.md` for routing/recovery.

On 2026-12-04, hosted Windows Server 2022 x64 Debug/Release full VST3/Standalone/tool builds and ten automated tests per configuration passed. Actual SDK macro/GUI entry-point failures and a timestamp-fixture issue were corrected without changing plugin identity or state schema. See `docs/validation/WINDOWS_CI.md` for the exact source commit, toolchain and preserved evidence. The native editor test is built, not run in CI. This does not validate the Windows DAW rows above or Windows hardware/performance behavior.
