# MIDI, timing and export specification

## Canonical time and note invariants

Use clip-local **quarter-note beats** as canonical musical time, starting at 0. A bar has `numerator * 4 / denominator` quarter notes: 4/4 = 4; 3/4 = 3; future 6/8 = 3. Do not confuse MIDI PPQ beats with meter-denominator beats.

At constant tempo: `beat = sampleOffset / sampleRate * bpm / 60`. Use the frozen recording tempo and exact selected sample origin. Silence before the first note remains part of the clip; never normalize the first sung onset to 0. `clipLengthBeats` retains the full captured bar interval, even when the last note ends early.

Foundation conversions reject negative/non-finite durations and unsupported tempos/rates. Duration-to-sample conversion rounds once with `floor(samples + 0.5)` (half-sample ties go later) and checks the signed 64-bit boundary before casting. At supported take lengths, sample↔beat round trips preserve sample boundaries; rounded beat durations differ by at most half a sample. Meter validation currently accepts only 3/4 and 4/4, even though the general bar formula also describes future meters.

Every rendered note has a stable source/voice identity, pitch 0–127, velocity 1–127, finite nonnegative start, finite end greater than start, and end ≤clip length. Keep double precision until export. Raw monophonic notes cannot overlap. Harmony can overlap across voices; same-pitch overlaps on the same export channel need repair.

## Deterministic transformation order

1. Raw notes → source manual edits (move/resize/delete/split/velocity/pitch locks).
2. Scale fit enabled unlocked pitches to chosen key.
3. Quantize timing against the unquantized edited source positions.
4. Apply speed factor to note starts, durations and clip length.
5. Generate selected harmony/triads, inversion and voicing.
6. Apply mute/solo/export selection; validate limits and overlap rules.

Changing a control rebuilds from step 1. Piano-roll drag operations edit source coordinates: invert the current speed multiplier and add the drag delta to the corresponding source time, rather than baking displayed quantization into source. A displayed pitch drag adds a semitone delta to source pitch; scale fit may remap it unless Keep pitch is enabled. Show a source/processed overlay and offer a source-edit view to make this predictable. Generated voices are read-only in the initial version.

## Quantization

Grid steps in quarter-note beats: 1/4 = 1, 1/8 = 0.5, 1/16 = 0.25, 1/32 = 0.125; triplet 1/8 = 1/3, triplet 1/16 = 1/6. Swing is deferred.

For step `g`, grid target is `g * floor(t/g + 0.5)`; exact midpoint ties go later. Strength `a` in [0,1] interpolates `q(t) = t + a*(target - t)`.

Default mode: quantize onset and preserve original duration. Optional end-quantize applies the same interpolation independently to the source end. Clamp to clip bounds, then enforce minimum duration `min(1/960 beat, available clip space)` with a positive end. If there is no positive space, reject the note with a warning. On a per-voice ordered monophonic stream, trim each earlier end to the next start when needed. If two onsets collapse to the same time and cannot both retain positive durations, keep the higher-confidence source note (tie: earlier source ID), mark the dropped event and surface the repair. Explicit manual overlaps in the source melody are resolved by this same rule.

Example: at g=0.25, onset 0.13 maps to 0.25 at 100%, 0.19 at 50%, 0.13 at 0%. Grid strength zero must preserve source timing before necessary validity/overlap repairs. Do not repeatedly apply this formula to previous outputs. Warnings must distinguish quantization repairs from transcription errors.

## Half and double speed

Define speed selection as playback-rate multiplier `r ∈ {0.5,1,2}`. Time multiplier `k=1/r`: scale starts, durations and clip length by k. Half speed doubles all musical times; double speed halves them. A four-bar phrase becomes eight or two bars respectively. No audio stretching, MIDI transposition or change to the DAW tempo occurs. Quantization happens before speed scaling, so grid spacing scales with the musical phrase; display the effective grid.

## Preview scheduling

Compile the rendered clip to a bounded sorted event bank off the audio thread. Internal audition uses the current host BPM while valid and constant, otherwise the manual/current preview BPM; note beat positions are unchanged. A tempo change during preview stops audition in v1, without modifying the clip. Host-synced preview starts on the next bar when transport is moving; manual preview starts on the next callback. No callback means audition cannot run; show host guidance.

At constant BPM, map beats to sample offsets with double precision and a monotonic 64-bit sample clock. Schedule only events within `[blockStart, blockEnd)` using sample offsets; never use GUI timers for musical note timing. Same-time event ordering is note-offs before note-ons, then channel/pitch/ID. At loop wrap dispatch closing note-offs and then start events. Stop, seek, reset, bank replacement, device reset and destruction silence all voices. Bound polyphony (initial 16 voices with deterministic oldest-voice stealing) and report if preview exceeds it.

Captured-clip audition remains internal. The live MIDI extension below uses a separate causal sample scheduler; file serialization still operates on rendered clip notes.

## Standard MIDI File profile

Default: SMF Type 1, 960 ticks per quarter note, track 0 conductor, then Melody/Harmony or chord-voice tracks. Use channels 1–4 in user-facing notation (0–3 internally); avoid percussion channel 10. Write track names, time signature and an optional selected-key signature. Map major/minor key signatures explicitly; omit for unset/unsupported key.

Tempo metadata at tick 0 uses the frozen capture BPM (or selected export BPM), default included. Offer “omit tempo metadata” for hosts where import would change the song tempo. Note tick positions stay identical with either choice. Tempo-aware DAW import behavior is host-specific; document observed results.

Round absolute event beats once: `tick = floor(beat * 960 + 0.5)`. Enforce offTick ≥onTick+1, ≤rounded clip length, and validate capacity. If no tick remains, omit/report. Sort absolute ticks first; the serializer encodes delta times. Write note-offs before same-tick retriggers. Each track gets an End-of-Track at intended clip-end tick, preserving trailing silence in the file. Some hosts may resize imported regions to note content; record that behavior rather than claim universal region-length preservation. Do not add a dummy audible note to force duration.

Offer Type 0 with one merged track, named voices encoded via channels where possible. Some DAWs merge/split tracks or ignore names, so test both profiles. JUCE's [MidiFile API](https://docs.juce.com/master/classjuce_1_1MidiFile.html) can serialize the file; do not call its ticks-to-seconds conversion on export sequences.

## External drag and Save MIDI

Prepare a `.mid` file on a worker for each accepted rendered revision. Disable drag until that exact revision is ready. Use a unique per-instance temporary directory and descriptive filename; do not include private lyrics or filesystem paths in metadata. Validate the file before publishing its path.

Use JUCE's [native external file drag](https://docs.juce.com/master/classjuce_1_1DragAndDropContainer.html), with copying rather than moving. Keep the file after drag completion because a host may read it lazily. Default retain at least for the process session; clean only stale plugin-owned temporary files older than seven days at a later launch. Do not delete another active instance's files. Native drag initiation success is not proof that a DAW imported the file.

Cache owner markers use `VoiceMidiExportCacheV1`, an explicit LF newline and the owning process ID. Cleanup also accepts legacy CRLF markers from JUCE's default text writer. It checks directory/file age, owner liveness and symbolic-link boundaries, and visits at most 128 matching directories and 128 matching MIDI files per directory per pass. Clock, storage root and process-liveness boundaries are injectable for isolated cleanup tests; production maintenance runs on the export worker.

Save MIDI writes the same revision through a nonblocking chooser, validates the destination and writes to a sibling temporary file before rename where supported. On permission/full-disk/cancel failure, preserve the current clip and show a recoverable error. Never do filesystem work from the audio callback or wait for a file while a drag has already begun.

## Live host MIDI scheduling

Live decisions carry integer local source-sample indices, not host PPQ or SMF ticks. Add a fixed 50 ms allowance for worker jitter, then dispatch only within `[blockStart,blockEnd)`, with exact nonnegative block offsets and note-off before same-offset note-on on channel 1. A decision up to 25 ms late is emitted at offset zero; older decisions restart the stream and release the existing note. After 250 ms without a fresh decision, restart/release. The allowance is additional to causal detector/filter/persistence delay and host buffer/device delay. MIDI is never backdated; no audio latency compensation is reported because the monitor audio path is unchanged.

An audio callback inspects at most 128 decisions and emits at most 128 three-byte messages. Output uses 64 reusable JUCE MIDI buffers, pre-sized to 2,048 bytes off the callback. A buffer is borrowed from a ready SPSC queue, swapped with host MIDI storage, then returned through a second queue. The serialized control service clears/resizes returned storage. Thus arbitrary host buffer capacity does not cause `MidiBuffer::addEvent` allocation in the callback. If no buffer is available, defer a closing note-off, invalidate decisions, then recover when storage returns.

Disable/Stop/Escape, Reset/valid restore, bypass, selected input changes, transport start/stop/seek/loop and preparation invalidate the generation. Keep the last emitted pitch through release/preparation until a positive callback can deliver its note-off. If the host bypasses/suspends processing altogether it may suppress MIDI; a plugin cannot deliver events without callbacks. Resume sends the deferred release. Incoming MIDI is not passed through; the effect advertises no MIDI input. Live notes are raw, independent of the rendered composition, and are recorded by the destination track rather than added to the piano roll.
