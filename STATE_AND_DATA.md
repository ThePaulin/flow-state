# State, data contracts and undo

## Domain model

These are conceptual contracts, not a required serialization syntax. Use explicit constructors and validators in implementation. All musical values must be finite and bounded.

`Source/Core` implements nonzero bounded IDs/revisions, finite quarter-note positions, pitch/velocity/voice/confidence bounds, note caps and nonoverlapping raw melody. Empty melodies and leading/trailing rests are valid. `Session` holds immutable raw notes and a flat editable layer with raw-source lineage; rendered overlaps are repaired deterministically. Validation and serialization belong off the audio thread.

| Type | Required fields |
|---|---|
| CaptureConfig | barCount, bpm, meter numerator/denominator, host/manual mode, selected input, sampleRate, countInBars |
| CaptureMetadata | takeId, actual frame count, planned frame/beat length, actual beat length, sample origin, host PPQ origin if available, frozen tempo/meter, interruption reason |
| PitchFrame | analysis sample/time, optional f0Hz, periodicity, RMS, voiced flag, diagnostic flags |
| RawNote | noteId, source start/end samples and seconds, continuous pitch, integer pitch, velocity source, confidence, flags |
| SourceClip | takeId, revision, captureMetadata, raw notes converted to quarter-note time, optional in-memory audio slot |
| EditLayer | keyed source-note overrides, deleted IDs, split child notes, new user notes, pitch-lock flags |
| MusicalSettings | key/mode optional, scaleFit, grid/triplet, strength, endQuantize, rateMultiplier, creative mode, interval/direction, inversion, voicing, register |
| RenderedClip | source revision, settings revision, lengthBeats, notes with source/voice IDs, repair warnings |
| PreviewBank | bankId, rendered revision, immutable bounded sorted sample/beat schedule |
| ExportArtifact | rendered revision, export profile, file path, byte count, validation status |
| SessionStateV3 | schemaVersion=3, raw source clip with frozen meter/BPM, editable layer, musical settings, next-take preferences, preview/mix settings, selected source-note group/primary and view preferences |

State excludes worker pointers, host pointers, GUI components, temporary file paths, preview voices, pending jobs and raw audio. Rebuild rendered notes and exports after load. Pitch frames are runtime diagnostics; persisted raw notes retain enough confidence information to display uncertainty without audio.

## Persistence contract

The implemented equivalent is a little-endian binary payload capped at 8 MiB. The 20-byte envelope contains eight-byte magic `VTMIDI1\0`, uint32 schema (currently 3), uint32 payload length and uint32 FNV-1a corruption checksum. The checksum is not authentication. Field order and exact widths are defined by `SessionCodec.cpp`; no pointers, struct padding or platform-native integer layout are serialized. Boolean values must be 0/1. Unknown schemas, trailing bytes, invalid enum/range/finite values, duplicate IDs and invalid raw lineage are rejected without replacing the accepted composition. Counts are checked before reserve/allocation.

Schema 2 freezes source meter separately from next-take preferences. Schema 1 migrates using its saved capture meter; if a source exceeds 48 quarter notes it must have been 4/4 among supported 16-bar captures. Shorter legacy clips with subsequently changed meter are intrinsically ambiguous because v1 did not retain that provenance. Source BPM already remains separate from next-take manual BPM. Export and output bar counts use frozen source meter.

Schema 3 preserves the entire schema-2 field prefix and appends uint32 selected-source-ID count plus uint64 IDs. The group is capped at 4,096, sorted, unique and limited to existing edit IDs; its primary must be a member, or both are empty/zero. V1/V2 migration maps their primary to a one-note group. Actual synthetic v1/v2 fixtures verify compatibility; current writes always use v3. This adds selection recall without changing plugin or parameter identity. Group move/resize/delete validates all selected notes before any mutation and commits one undo command. Inspector/Split retains a primary-note target.

All musical controls, voice mute/solo/export selection, edit locks, capture preferences, levels/monitoring, loop, note view, selected group/primary and piano-roll zoom persist. Type 0/metadata export profile options currently live per processor instance and survive editor reopen, but are not part of session schema 3. Measured/Fixed/Normalize are undoable velocity actions using immutable measured values as their baseline.

Never embed source voice audio in v1 plugin state. On project reload, preserve notes/edits/settings and regenerate preview/export. Mark source audio unavailable, hide waveform or show a placeholder, and disable reanalysis. Optional explicit Save Source WAV can be added later; no hidden sidecar files or absolute source paths are required for recall.

Do not mark state dirty for input meters, preview cursor or analysis progress. A successful new take, source edit, musical-setting change and persisted view preference can mark state dirty according to host support.

## Host thread boundaries

Hosts may call save/load state outside the editor thread. Do not assume an editor exists. Prepare a complete immutable serialized snapshot after accepted domain changes, then make it available to `getStateInformation` without waiting for UI work or the analysis worker. Host save can return the last accepted consistent revision; pending analysis is not part of it. A setting is shown as committed only once its consistent domain/state snapshot is published.

Parse and validate a load payload outside the real-time processing path. Apply it at a safe application boundary, cancel obsolete jobs and send bounded numeric/schedule changes to the callback. If the host lifecycle requires deferred restore, hold the validated pending snapshot and apply when ready. Never synchronously invoke the message thread while the host may be waiting on it.

If state callbacks are observed on a real-time thread in a target host, document that behavior and adapt the prebuilt-copy path without allocating/building domain state in `processBlock`. Do not serialize by walking UI widgets or mutating an audio-thread-owned tree.

## Revisions and stale work

Every capture gets a unique takeId. Source edits, musical settings and export profiles carry monotonically increasing revisions. A background completion is accepted only if its input IDs/revisions still match the intended current job. Canceling, loading a project or accepting a new take invalidates earlier jobs. Old jobs must not replace the visible result or its prepared MIDI file after a newer edit.

Keep the last good accepted result and audio slot until replacement analysis succeeds. During replacement, playback/export may continue for that accepted result, clearly labeled. Accepting a new take atomically replaces its domain state and clears the old edit history. Discarding the pending take returns its slot after readers acknowledge retirement.

## Undo and reset

Undoable: source note edits, scale/key changes, quantization, speed, creative settings and voice mute/solo. Coalesce a slider gesture or note drag into one command. Initial bound 64 commands; drop oldest commands off the audio thread. Undo history is not serialized in v1; current resulting state is.

In-memory history snapshots share immutable 64-note chunks and unchanged selected-ID vectors. A changed chunk gets a private copy; undo/redo reconstructs the full edit vector before publication. Metadata, note bits, selection and source lineage remain lossless. This reduces duplicate storage for small edits in large clips without changing the 64-command bound or state schema. All comparison, allocation and reclamation remains on the serialized application side, never the audio callback.

Retake acceptance and explicit Reset are destructive boundaries for the source take and clear undo after confirmation when appropriate. Do not retain old voice recordings indefinitely as invisible undo data. Reset silences preview, cancels jobs, retires audio slots safely, removes current domain data and keeps global device preferences. User-saved MIDI/WAV files are never removed by Reset.

## Limits and validation

Enforce the caps in `DECISIONS_AND_ASSUMPTIONS.md` before rendering/export. A single malicious state must not request unbounded memory, billions of events or impractical durations. Clip length must be consistent with allowed capture length and speed; notes cannot extend beyond it. For a partial take, persist the actual captured duration, with no implied full bars. Maximum note IDs and revision overflow must have defined handling; rejecting invalid state is acceptable.

## Live mode runtime state

`liveMidiEnabled` is an appended parameter; its opt-in switch is not added to the schema-3 payload. Live decisions, generation IDs, active outgoing pitch, queues and reusable MIDI buffers are runtime-only. Valid state restore and Reset disable live mode and request a closing note-off on the next positive callback. Editor closure/reopen preserves the processor-owned switch. Host automation can explicitly enable it again. Notes sung in live mode belong to the receiving DAW track; they do not overwrite retained audio, raw notes or edits.
