# Architecture

## System shape

Use a native JUCE audio-effect wrapper around a mostly framework-independent C++ core. Run captured-clip transcription after capture on one processor-owned worker; an additional joined worker handles the opt-in live stream. Build both Standalone and plugin targets from the same application layer. Do not use a web UI, Python runtime, network service or model runtime in the plugin process.

```text
Host audio + transport
    → bounded capture controller / fixed audio slots
    → completed immutable take
    → background analysis: preparation → pitch → segmentation
    → raw notes + candidate keys
    → source edits → scale fit → rhythm → speed → voices → validate
    → immutable rendered clip
       ├─ piano-roll snapshot
       ├─ bounded audition schedule → synth → host audio output
       └─ MIDI writer → prepared temporary file → external drag / Save
```

The diagram describes dependencies, not work performed in the audio callback. Only capture, meters, transport snapshotting, audition rendering, bounded live-stream copying and MIDI event dispatch belong there.

## Repository layout

M0 establishes Core, Theory, Plugin, UI, Tests and CMake files. Capture, DSP, MIDI, State, fixtures and tools are created as their milestones are implemented:

```text
CMakeLists.txt
CMakePresets.json
Source/
  Core/          # units, notes, clips, validation, transform pipeline
  Capture/       # state machine, sample windows, transport continuity
  DSP/           # resampler, YIN, voicing, segmentation
  Theory/        # scales, key scoring, harmony and voicing
  Midi/          # export adapter and preview scheduling
  State/         # schema, migration, immutable snapshots
  Plugin/        # processor, parameters, host adaptation
  UI/            # editor, piano roll, commands, accessibility
Tests/
  Unit/
  Integration/
  Fixtures/      # synthetic and legally redistributable small fixtures
Tools/           # offline fixture generation/evaluation, not runtime dependencies
cmake/
  Packaging.cmake # native CPack installers, named components and version metadata
release/         # windows/, macos/, linux/ generated installer destinations
docs/validation/
THIRD_PARTY_NOTICES.md
```

Create `VoiceMidiCore`, `VoiceMidiTests` and a `VoiceMidi` JUCE plugin target as initial target names. Portable DSP/theory/time code must not depend on `AudioProcessor` or editor widgets. Adapt JUCE MIDI serialization and GUI at the boundary.

## Module contracts

| Module | Inputs | Outputs / contract |
|---|---|---|
| CaptureController | Validated config, audio, callback-local transport | Fixed-slot mono samples and capture metadata; no transcription |
| AudioPreprocessor | Finished take, original sample rate | Analysis-rate audio with explicit sample/time mapping |
| PitchTracker | Analysis audio, range, cancellation token | Ordered pitch frames with f0/voicing diagnostics |
| NoteSegmenter | Pitch frames and envelope | Raw notes in seconds plus confidence and provenance |
| KeyEstimator | Uncorrected note pitches/durations | Ranked scores; never claims a certain key |
| ClipBuilder | Raw notes + capture timebase | Clip-local quarter-note positions, original rests retained |
| TransformPipeline | Clip, source edits and settings | New rendered clip + repair warnings; pure deterministic operations |
| PreviewEngine | Validated bounded event bank | Internal synth audio; sample-position event dispatch |
| MidiExporter | Rendered clip + export profile | Validated complete `.mid` or a typed error |
| SessionStore | Domain snapshot | Versioned bounded serialized state without source audio |

Typed errors should distinguish `NoInput`, `NoReliableNotes`, `CapacityExceeded`, `UnsupportedTiming`, `InterruptedTake`, `Cancelled`, `InvalidState`, `ExportFailed` and `StaleResult`. Do not turn an expected empty take into an exception escaping into the host.

## Thread and memory ownership

**Audio callback:** owns the capture write index, capture state transitions and active preview cursor/voices. Reads only bounded command records and prepublished configuration. Copies selected input to preallocated mono storage. Publishes fixed-size status/transport records and completed-slot IDs through SPSC queues. Reads playhead information only during the callback. A queue full condition returns a defined busy/error state; no retries that spin or block.

**Application control service and message thread:** a processor-owned `jthread` polls application work at 30 Hz and detects missing callbacks. A recursive application mutex serializes service work and all UI command producers; the audio callback never acquires it. This keeps the capture queue single-producer even when UI and service endpoints submit. Editor widgets only exist on the message thread and poll immutable snapshots at 30 Hz. Neither analysis nor publication requires an editor or GUI timer. Destruction joins the service before destroying workers or capture slots.

**Workers:** separate processor-owned cancellable analysis, coalescing composition/state preparation, and export/save services operate on immutable captured slots or copied sessions. Each publishes generation/revision-tagged results. A successful transcription is first rendered/serialized, then published as a coherent composition, and only then finalizes retained audio ownership. Failed/cancelled candidates preserve the accepted result. Reset/load uses an explicit capture acknowledgement so a queued Record cannot survive restoration. Newer actions obsolete earlier work. No worker outlives the processor's slots; editor closure has no effect on worker ownership.

Use two reusable audio slots with explicit `Free → Writing → Frozen → Retained/Reading → Free` ownership. Audio cannot write a Frozen/Reading/Retained slot. Keep the previous accepted take retained until a replacement succeeds. If no slot is free, disable recording with a useful Busy state. Slot retirement/reuse requires an acknowledgement from every reader. Never free a slot from `processBlock`.

Preview uses two fixed event banks. Build an inactive bank off the callback, send its slot ID, switch at a callback boundary, and acknowledge retirement of the old bank before rebuilding it. Do not mutate an active bank. Issue All Notes Off before switching schedules. Handle command floods by coalescing replaceable settings off the audio thread; Record/Stop commands must not be silently dropped.

Avoid GUI `AsyncUpdater`/message posting from the callback unless the pinned implementation is proven safe; default to message-thread polling of bounded atomic status/meter values at 30 Hz. Audio never traverses a `ValueTree`. `shared_ptr` reclamation is not a real-time ownership strategy by itself.

## State machines and cancellation

```text
Idle → Armed → Recording → Finalizing → Analyzing → Ready
                   └─ stop/interruption → PartialReadyForAnalysis
Any non-idle state → safe cancellation → previous Ready or Idle
Recoverable failure → Error status + previous accepted result preserved
```

`Finalizing` seals the sample count and metadata without allocation, then hands ownership off. A partial take requires an explicit Keep/Analyze or Discard action. Analysis cancellation checks at bounded frame intervals and before publishing. Destruction signals cancellation and joins workers on a non-audio lifecycle path; the callback must already be quiesced before buffers are freed.

## Parameters and automation

Stable version-1 parameter IDs are `monitorEnabled`, `monitorGainDb`, `previewGainDb` and `quantizeStrength`. The live extension appends `liveMidiEnabled`; it is opt-in/runtime-only in schema 3. Capture length, key/mode, speed, harmony, editing and commands are application state, not host automation parameters. Parameter changes during capture affect only monitoring/preview and the independently rebuilt accepted composition; capture config is frozen at arm time. Transform automation is sampled/coalesced by the application and rebuilds results asynchronously; never run transforms on the callback.

## Dependencies and identity

At kickoff, inspect the actual compiler/CMake/SDK, select a compatible JUCE revision, and record exact pins. Use vendored/submodule or pinned FetchContent with an offline reuse path; never float on `master`. Keep plugin format list platform-aware. Set stable local development bundle/manufacturer/plugin IDs and disable automatic copying into global plugin folders. Resolve release identity before external builds.

JUCE exposes CMake plugin flags; keep audio-effect classification and no MIDI input; advertise MIDI output for the requested live extension. Confirm bus layouts and each wrapper in the pinned version. See [official CMake documentation](https://github.com/juce-framework/JUCE/blob/master/docs/CMake%20API.md).

Packaging uses CPack NSIS (Windows x64), productbuild (macOS), and DEB/STGZ
(Linux x64/arm64). The `installers` target depends on the actual Standalone/VST3
and enabled AU targets, rejects non-Release configurations, and copies only final
packages plus SHA-256 sidecars into the platform release directory. Runtime code
does not depend on packaging tools. Named install components keep JUCE development
SDK files outside the payload. MSVC runtime linkage is static so plugin loading
does not rely on runtime DLLs installed beside the Standalone. Packaging tests stage
files into temporary roots; native CI can install/remove on disposable runners.

The live path uses `LiveMidiEngine`: audio → fixed SPSC audio chunks → causal resampling/YIN worker → generation-tagged decisions → bounded audio-side scheduler → host MIDI output. The worker does not touch composition/capture storage or editor state. Audio-side MIDI buffers have explicit ready/returned ownership; the existing control service replenishes their storage. See `DSP_ENGINE.md` and `MIDI_ENGINE.md` for queue capacities, delay, overload and retirement policy. No pitch detection occurs in `processBlock`.
