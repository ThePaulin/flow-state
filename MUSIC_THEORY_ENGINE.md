# Music theory and creative transformations

## Shared rules

Use 12-tone equal temperament, A4=440 Hz. Pitch classes are integers 0–11, C=0. Support major `[0,2,4,5,7,9,11]` and natural minor `[0,2,3,5,7,8,10]` initially. Enharmonic spelling affects labels, not MIDI pitches. Avoid melodic/harmonic minor inference until specified and tested.

Operate on a new note collection. Raw transcription and manually edited source notes remain available. See [MIDI processing order](MIDI_ENGINE.md); changing key must recompute harmony rather than transpose a stale generated voice.

## Key suggestions

Build a normalized pitch-class histogram from raw, uncorrected notes weighted by reliable voiced duration × confidence. Do not estimate a key from a scale-corrected result. For the initial heuristic, score every tonic and both modes using documented rotated profile vectors:

```text
major: [6.35,2.23,3.48,2.33,4.38,4.09,2.52,5.19,2.39,3.66,2.29,2.88]
minor: [6.33,2.68,3.52,5.38,2.60,3.53,2.54,4.75,3.98,2.69,3.34,3.17]
```

Use Pearson correlation between histogram and profile with zero-variance protection. These Krumhansl–Kessler profile values are reproduced in the [Toiviainen/Krumhansl primary paper, page 2](https://users.jyu.fi/~ptoiviai/pdf/ToivKrumhPercep2003.pdf). Start with this fixed baseline; a later scale-coverage alternative requires a documented comparison on labeled tonal fixtures. Never call a heuristic score a probability.

Sort all 24 candidates by score with deterministic tie ordering (tonic ascending, major before minor). Show up to three plus the top-two score gap. Fewer than four reliable notes or three distinct pitch classes yields “Too little information”; gap <0.10 correlation units yields “Ambiguous” as an initial tunable UI rule. Relative major/minor can remain ambiguous even on longer phrases. No suggestion becomes an active key until the user chooses it. Changing source note edits can refresh suggestions on request; don't switch an existing chosen key automatically.

## Scale fitting

For each source note, choose the nearest in-range integer MIDI pitch whose pitch class belongs to the selected scale. Distance uses its edited integer pitch; continuous detected pitch remains diagnostic. Exact equidistant ties choose the lower note. Preserve timing, ID and velocity. A user “Keep pitch” lock exempts a note and shows a visible out-of-scale indicator; the all-in-scale invariant applies to unlocked fitted notes.

Example in C major: C#4 (61) → C4 (60), F#4 (66) → F4 (65), B4 (71) → B4 (71). In D major, C4 (60) → B3 (59): B3 and C#4 are equidistant, so the lower-note tie rule applies. (The starter example incorrectly chose 61; corrected during M3.) Use MIDI numbers as authority because DAWs disagree on octave labels.

Scale-fit Off retains chromatic melody pitches. Harmony/chord generation requires an active key and an unlocked in-scale source pitch; for out-of-scale/locked source notes, keep the melody and omit generated tones for that note with a visible warning. Do not secretly correct the melody to enable harmony.

## Diatonic harmony (M6)

Map each in-scale source pitch to an unbounded scale-degree index spanning octaves. An ascending diatonic third adds 2 degree steps; a sixth adds 5. Descending variants subtract those steps. Durations and starts follow the transformed melody. Generated voice velocity defaults to `round(0.8 * melodyVelocity)` clamped 1–127. Melody and generated voices retain separate IDs/tracks.

C-major melody `[60,62,64]` with Third Above produces `[64,65,67]`. A-natural-minor `[57,59,60]` with Third Above produces `[60,62,64]`. Do not implement harmony as a fixed +4 semitones.

## Chords, inversions, close/open (M6)

Triad-per-note is an explicit creative mode, not a claim to infer a progression. Treat each in-scale melody note as the root of a diatonic triad using degree offsets `[0,2,4]`. Melody-only, harmony and triad modes are mutually exclusive presets initially. The triad root doubles the melody role only once; do not export duplicate root notes.

1. Build the triad in root-position ascending close spacing.
2. Inversion 0 leaves it unchanged. Inversion 1 raises the lowest tone one octave and sorts; inversion 2 repeats once more. This preserves pitch classes.
3. Close leaves this inverted triad as-is. Open applies **drop-2**: lower the second-highest tone by one octave and sort. This is the defined initial open voicing; “open” does not mean every possible wide voicing.
4. Apply a common octave shift to the entire chord to place every tone inside the configured register, default MIDI 36–96. Select the smallest absolute octave shift; ties prefer the lower register. If no common shift fits, omit the generated chord with a warning; never clamp each tone to a boundary.

C-major root 60: close root `[60,64,67]`; close first inversion `[64,67,72]`; close second `[67,72,76]`. Drop-2 root is `[52,60,67]`; drop-2 first is `[55,64,72]`. Inversion selection refers to the close chord before drop-2, so the resulting lowest note may differ. Explain that interaction in the UI.

Provide per-voice mute/solo and All/Melody/Generated export. Do not label a monophonic melody pitch reflection as a chord inversion. Melodic inversion around an axis is explicitly deferred.

## Range and consistency

MIDI legal range is 0–127. Generated single harmony tones use the smallest octave adjustment into the configured register; if impossible, omit and report. Melody and harmony modes never change the melody octave automatically. In explicit Triad mode the root role participates in the selected inversion and common whole-chord register shift; Melody export means that voiced root, while original source remains available. On chord-range failure keep the unvoiced melody and omit generated tones. Validate every rendered note, deduplicate exact voice/pitch/start/end duplicates, and apply the same-pitch overlap rule in `MIDI_ENGINE.md`.

Basic v1 voicing is deterministic with no cross-chord voice-leading optimization. Such optimization is later work and must not silently override an explicit inversion setting. Every parameter change must produce the same result from the same source and settings, including after undo/redo and project reload.
