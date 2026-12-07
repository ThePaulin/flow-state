# DSP and transcription specification

## Scope and contract

Input: one finished mono take at a supported host sample rate, actual included sample count, timing origin and frozen capture config. Output: pitch frames and monophonic note candidates with original sample/second positions, confidence and diagnostic flags. Captured clips analyze after recording. The separately requested live path below uses the same fixed-window YIN detector on a streaming worker.

The baseline is an independently implemented YIN detector following the [original de Cheveigné/Kawahara paper](https://www.ee.columbia.edu/~dpwe/e6820/papers/deChevK02-yin.pdf). This choice is a design hypothesis; vocal accuracy depends on preprocessing and segmentation and must be measured. Do not copy an unknown-license implementation or claim paper benchmark results as plugin results.

## Signal preparation

1. Capture selected L or R without destructive input gain processing. Store float32 source at host rate. Reject NaN/Inf samples at the boundary (replace with zero, count/report anomalies); flag clipping near full scale.
2. On the worker, subtract DC or apply a gentle ≈30 Hz high-pass. Retain untouched source samples for later analysis changes in this session.
3. Resample to 22,050 Hz using an anti-aliased implementation with a pinned, documented filter. At 44.1 kHz this is not permission to decimate without filtering. Measure/respect filter delay and map analysis times back to source time; never shift MIDI to compensate for worker wall-clock latency.
4. Analyze 2,048-sample windows with a 220-sample hop (~10 ms). Use actual hop/rate for timestamps. Pad the edges deliberately and mark padded regions; do not invent extra duration beyond the take. Store frame reference time consistently at window center after delay compensation.
5. Compute unwindowed time-domain YIN differences initially; a Hann window may be used for a separate spectral onset feature, not silently inserted into the YIN path.

Initial pitch range: 65–1,200 Hz, adjustable in the analyzer settings. At 22,050 Hz, search period bounds near `floor(fs/fmax)` through `ceil(fs/fmin)` and enough neighboring samples for interpolation. Use the available fixed comparison length so both `x[j]` and `x[j+tau]` are valid at every lag. Document that low voices/whistling outside this range require a different range and potentially a larger frame.

## YIN baseline

For every frame, compute squared differences `d(tau) = sum_j (x[j] - x[j+tau])²`. Convert to cumulative mean normalized difference:

```text
cmnd(0) = 1
cmnd(tau) = tau * d(tau) / sum(d(k), k=1..tau)
```

Guard an all-zero denominator and silence before choosing a candidate. Select the first local minimum below an initial threshold of 0.15 within the allowed lag range; interpolate its neighborhood parabolically and compute `f0 = fs / interpolatedLag`. A fallback minimum may be retained for diagnostics but does not automatically become a voiced frame. If interpolation is invalid or out of range, fall back to the integer lag or mark the frame invalid.

Use `clamp(1 - cmnd(candidate), 0, 1)` as a heuristic periodicity score, **not a calibrated probability**. Initial voiced entry requires score ≥0.80 and sufficient level for at least three hops; exit uses score <0.65 or level below gate for at least four hops. These are tunable starting points and must be evaluated together with the 0.15 candidate threshold.

Initial level gate: greater of −60 dBFS or estimated noise floor +10 dB. Estimate noise from a robust low percentile of frame levels with bounds; when there is no reliable noise-only region, use a conservative fallback. Do not assume the start of every take is silent. Add energy hysteresis of about 3 dB. Display low input/clipping advice instead of silently amplifying noise.

## Stabilization and note segmentation

Convert valid f0 to continuous MIDI pitch: `m = 69 + 12*log2(f0/440)`. Keep this continuous measurement in diagnostics; finalized MIDI note pitches are integers.

Apply a five-frame median only within voiced runs, preserving gaps. Track octave-error candidates by comparing half/double-frequency alternatives, periodicity and continuity. Do not force every octave leap to the previous note; legitimate octave jumps must survive the test set.

State machine: Unvoiced → Candidate → Active → Release. A Candidate needs roughly 30 ms stable voiced evidence. While Active, retain one note through vibrato unless the robust pitch moves ≥0.70 semitone from the active integer center for ≥40 ms. Choose the next center from the stable segment median. A downward/upward semitone change should not wait for a full semitone crossing. Parameterize these values and tune on held-out fixtures.

Split repeated notes of the same pitch when a detected reattack has an envelope dip/recovery or spectral-flux onset separated by at least 60 ms. Onset thresholds need calibration against breath consonants; an onset alone cannot turn unvoiced speech into a pitched note. Merge short dropouts ≤30 ms only when surrounding pitch agrees, energy supports continuation and there is no reattack. Keep longer gaps as rests.

Initial minimum note duration is 60 ms. Do not silently stretch shorter detections into full notes: merge only with a compatible neighbor or mark/remove as a short unreliable event. Retain reasons in diagnostics. At take boundaries allow a shorter partial note only if the user explicitly keeps an interrupted take; flag it.

Refine onset/offset using nearby envelope changes rather than assigning every onset to a window center. Backdate the state transition to the first supporting frame, not the frame at which persistence completed. Clamp final boundaries to `[0, capturedDuration]` and resolve overlaps into a single source melody stream.

## Note data and dynamics

For each raw note record ID, start/end in source samples and seconds, representative continuous MIDI pitch, rounded MIDI pitch, median periodicity, voiced coverage, RMS, and flags such as `lowConfidence`, `clipped`, `octaveSuspect`, `partial`.

Derive representative pitch from robust central voiced frames, excluding onset/offset transitions where possible. Use median RMS or loudness over the note interior for velocity. Initial map: −48 dBFS → velocity 40, −12 dBFS → 110, linear between, clamp to 1–127. Offer Fixed 100 and per-take dynamic normalization as alternatives; never emit note-on velocity zero. Preserve measured dynamics separately from chosen output velocity.

## Analysis lifecycle and failure behavior

Progress is based on frames completed, throttled to the UI. Cancellation checks occur at least every frame batch and before output publication. Every result carries take ID, settings revision and analyzer version. Reanalysis uses retained source audio; it is unavailable after restoring a v1 project without audio.

Silence/noise-only input returns a valid empty analysis with guidance. Capacity exhaustion or unsupported rate returns a typed error without replacing the last accepted clip. Never allocate analysis scratch in `processBlock`; benchmark memory, cancellation delay and completion time independently from callback CPU.

## Required diagnostic fixtures

Sine/harmonic tones, known semitone runs, octave jumps, vibrato, slides, repeated syllables at one pitch, breath gaps, low/high voices, changing gain, background noise, clipping and silence. Store frame/note outputs for offline plots and comparisons; no private recording logs by default. Gates and matching rules are in [testing](TESTING.md).

## Live stream

`LivePitchStream` is worker-only. A causal 30 Hz high-pass feeds the project-owned 129-tap Blackman sinc (256 fractional phases, cutoff 90% of analysis Nyquist). Filtering delays by 64 source samples; analysis resamples continuously to 22,050 Hz. The causal 2,048-sample (~93 ms) window advances 220 samples (~10 ms), sharing `detectPitchWindow` with offline analysis. No full-window zero padding is used for initial note entry.

Live entry uses periodicity ≥0.80 and RMS ≥0.00316 (~−50 dBFS), with three agreeing hops. Active continuation uses ≥0.65 and RMS ≥0.00224 (~−53 dBFS). A ≥0.70 semitone displacement requires four agreeing hops; four bad hops release. Rounded pitches are 0–127; velocity uses the existing −48/−12 dBFS mapping, clamped 1–127. These conservative starting constants are synthetic-tested, not calibrated vocal accuracy claims. Unlike offline segmentation, live mode does not backdate boundaries, look ahead, refine onset envelopes or infer same-pitch reattacks without a voiced gap.

The callback copies ≤256-sample chunks to a 64-slot SPSC queue (63 usable); a joined worker polls at 1 ms and publishes decisions to a 128-slot SPSC queue (127 usable). Each carries an audio-owned generation and local source-sample index. New generations clear filter/detector state. Source samples/recorded clips are never changed. An overflow or stale decision releases the sent note and restarts; no unbounded catch-up or worker notification is performed by the callback. Queue memory is fixed; worker/filter storage is prepared off the audio thread.
