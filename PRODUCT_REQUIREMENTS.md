# Product requirements

## Problem and outcome

Producers can sing ideas faster than they can program MIDI. The plugin should turn one short vocal phrase into a usable, editable musical clip while leaving musical choices visible and reversible.

Primary journey: route mic audio → choose bars/tempo → record → transcribe → choose key/scale fit → adjust rhythm → audition/edit → drag MIDI to an instrument track.

## Release scope

**Core MVP (milestones M0–M5):** local monophonic capture, host/manual timing, transcription, ranked key suggestions, manual key/scale selection, adjustable rhythmic quantization, basic note editing, simple synth audition, MIDI export/drag, half/double speed, undo and saved note state.

**Creative v1 extension (M6):** diatonic third/sixth harmony, scale-based triads, explicit chord inversions, close and drop-2 open voicings, per-voice audition/export.

**Release hardening (M7):** AU workflow for Logic Pro, validated host matrix, robustness, documentation and distribution preparation. VST3/AU availability is demonstrated by build and host evidence, not implied by JUCE use.

The user's 2026-12-06 packaging request adds versioned development installers for
Windows, macOS and Linux, under `release/<system>/`. Installer metadata and filenames
derive from the current plugin version in CMake. This adds Linux packaging/build
coverage; supported hosts, signing and release acceptance still require evidence.

The 2026-12-07 user request adds opt-in live monophonic audio-to-MIDI output, selectable as another instrument/MIDI track's source in hosts that expose effect MIDI outputs. Record directly on the destination track; input audio still comes from the effect's host bus.

Deferred: polyphonic/mixed-song input, MPE/pitch bends, ARA, automatic basslines/countermelodies, chord-progression inference, melodic mirror inversion, arbitrary meter/tempo maps, cloud services and plugin marketplaces.

## Acceptance requirements

| ID | User story / required behavior | Acceptance evidence |
|---|---|---|
| CAP-01 | Capture 1, 2, 4, 8 or 16 bars of mono voice | At 120 BPM, 4/4, four bars contain exactly 8 s of samples, excluding any wait/count-in. Buffer-boundary tests pass. |
| CAP-02 | Start at a musical boundary | Host mode arms for the next bar; callbacks crossing start/end copy only the included sample interval. Manual mode offers immediate or one-bar count-in. |
| CAP-03 | Handle unavailable host timing | UI identifies missing fields and offers manual BPM/meter; it never silently claims synchronization. |
| CAP-04 | Prevent data corruption | Stop, seek, loop wrap, rate change, queue overflow and tempo/meter change produce the partial-take behavior in `HOST_INTEGRATION.md`. A previous result survives a failed new take. |
| DSP-01 | Extract one note stream from singing/humming | Meet synthetic and vocal-fixture gates in `TESTING.md`; silence produces zero notes. |
| DSP-02 | Explain uncertain results | Low-confidence regions are visible. No fabricated note on noise; show “No reliable notes” with useful retry advice. |
| KEY-01 | Suggest plausible keys | Rank up to three major/minor candidates; require user choice before enabling automatic scale fitting. Short/ambiguous phrases are labeled tentative. |
| KEY-02 | Fit notes to a selected scale | All unlocked enabled-fit output pitches belong to the chosen scale; explicit Keep pitch locks remain visibly exempt. Raw pitches remain available, and manual edits are reversible. |
| MIDI-01 | Quantize rhythm at adjustable strength | Strength 0 retains baseline timing; 100 reaches the selected straight/triplet grid within 1 export tick except explicit boundary/collision repairs. |
| MIDI-02 | Change playback speed | Half speed multiplies starts, durations and clip length by 2; double speed by 0.5. Pitch and velocity remain unchanged. |
| EDIT-01 | Repair transcription | Select, move, resize, delete and split notes; edit velocity and move by semitone/beat grid with keyboard alternatives. Undo/redo works. |
| AUD-01 | Hear the notes without another instrument | Internal synth previews the rendered clip, loops optionally, and stops cleanly on reset/transport changes. No stuck voices. |
| EXP-01 | Move output to the DAW | Exported `.mid` passes an independent parser/round-trip check and imports with correct pitches, relative timing and intended end marker. Test host handling of trailing silence explicitly. |
| EXP-02 | Drag or save the same result | External drag uses a completed file of the current revision. Save MIDI remains available if native drag is unsupported or rejected. |
| STATE-01 | Preserve the composition | Save/reload restores raw notes, edits, key, rhythm, speed, voices and view settings. Audio absence is clearly communicated. |
| CR-01 | Create scale-aware harmonies | Third/sixth voices follow scale degrees rather than fixed semitone offsets; test both major and minor. |
| CR-02 | Create chord inversions and voicings | Root/first/second inversion and close/open behavior match the deterministic examples in `MUSIC_THEORY_ENGINE.md`. |
| LIVE-01 | Stream monophonic audio as host MIDI output | Advertise an output event bus; synthetic pitch/rest tests at four supported rates and actual-wrapper on/off delivery. Verify assignment/recording in a real DAW separately. |
| LIVE-02 | Stop live notes safely | Disable/Stop, bypass, seek, input/device changes, restore and overload close notes, reject stale generations and perform no callback allocation/transcription. |
| SAFE-01 | Protect audio performance and privacy | Callback remains bounded with no blocking work; no runtime network traffic; no private recording is written without explicit save action. |

## Defaults and constraints

Four bars, 4/4, manual fallback 120 BPM, input L, monitor Off, key unset, scale fit Off, 1/16 straight grid at 50% rhythm strength, speed 1×, velocity from dynamics, melody only. Once selected, musical settings are remembered per instance. Host BPM is displayed read-only in host mode.

Capture and transformed note limits are in `DECISIONS_AND_ASSUMPTIONS.md`. Reject unsupported combinations before recording. Never silently truncate an exported composition to the original bar count after a speed change.

## Success measures

Measure time from take completion to a usable preview; target ≤2 s for a four-bar 120 BPM phrase on the declared reference machine. Initial vocal note F1 target ≥0.85 on the defined clean annotated set, with exact pitch and ±50 ms onset matching. These are engineering goals until measured, not marketing claims. Also record user correction count and the percentage of exports imported successfully in the tested host matrix.

## Recovery and accessibility

Record, Stop, Audition, Undo, Reset and Save MIDI must have keyboard access and descriptive labels. Uncertain notes need a pattern/icon as well as color. Never erase the last good take because analysis or export failed. Retake/Reset warns only when it would discard the current unsaved in-memory recording or edits; provide a clear cancel path.
