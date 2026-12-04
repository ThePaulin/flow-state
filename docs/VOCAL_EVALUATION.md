# Offline transcription evaluation

The permissioned vocal set is still pending. `Tools/evaluate_notes.py` implements the fixed note-scoring protocol now, without reading audio or calling a service. It is a Python standard-library development tool, not a plugin runtime dependency. Python 3.13.14 was used for validation.

## Try the generated fixture

```sh
python3 Tools/evaluate_notes.py Tests/Fixtures/scoring/manifest.json --output /private/tmp/voice-midi-score.json
python3 Tests/Integration/ScorerTests.py
```

The checked-in fixture contains six ground-truth notes and actual raw predictions from `VoiceMidiAnalyze --synthetic`. It is explicitly synthetic. Its measured pitch/onset and offset-aware F1 are 1.0, with median onset absolute error 0.002949 seconds. Review eligibility is **false**. These are generated-tone results, not vocal accuracy. See [recorded result](validation/measurements/2026-12-03-scorer-synthetic.json).

## Prepare a real local dataset

Follow `TESTING.md`: at least 30 permissioned vocal phrases from five singers, targeting 4–16 notes per phrase, with hum/vowel/syllable, register, repeated-note, leap and dynamics coverage. Use pseudonymous singer/phrase/reviewer IDs. Keep at least 20% of singers and phrases untouched by threshold tuning; the scorer requires singer-disjoint development and held-out groups. Empty silence/noise controls remain in metrics but cannot inflate these minimum counts or category coverage.

Keep the recording-to-phrase-ID and permission records locally; private audio belongs outside version control, for example under ignored `PrivateTakes/`. Analyze only recordings whose use is authorized. The scorer checks permission metadata and the existence of its local record; it does not read that record's contents, authenticate consent, identify singers or verify annotation truth. Eligibility means the declared inputs meet automated checks and should be reviewed, not that a product or dataset is certified.

Create a CSV of intended MIDI pitch and audible onset/offset **in clip-local seconds**, without removing leading rests or compensating worker wall time:

```csv
id,start_seconds,end_seconds,midi,ambiguous
1,0.2,0.7,60,false
2,1.1,1.6,64,true
```

`id` and `ambiguous` are optional; absent IDs are assigned before sorting. Required columns are `start_seconds,end_seconds,midi`. Extra named columns such as velocity/confidence are accepted and ignored. Duplicate headers/IDs, overlapping monophonic notes, invalid/nonfinite times, noninteger/out-of-range pitches and oversized inputs fail explicitly. The limit is 4,096 notes per file, 0–120 seconds, 2 MiB per input and 1,000 phrases per manifest. No input is silently truncated.

Use two independent listeners, adjudicate disagreements over a semitone or 30 ms, and retain a flag for unresolved acoustic ambiguity. Ambiguous references and all predictions, including low-confidence ones, remain in the primary scores. The report separately counts ambiguous/matched-ambiguous references.

Generate predictions from the raw analyzer, before editing, scale fitting, quantization, speed or harmony:

```sh
build-release/VoiceMidiAnalyze PrivateTakes/p001.wav PrivateTakes/p001.frames.csv
```

Use the resulting `p001.frames.csv.notes.csv` as the prediction file. Each vocal phrase needs its own prediction path; repeated paths are flagged as a protocol issue. Keep analysis build/settings provenance with the local dataset and freeze it before scoring held-out phrases. The report records hashes of the manifest/reference/prediction bytes and omits their private filesystem paths.

## Manifest

Paths resolve relative to the manifest, or may be explicit absolute local paths. This incomplete example deliberately has no confirmed permission/review/hold-out attestation; replace those values only after documenting actual work:

```json
{
  "schema_version": 1,
  "dataset_kind": "permissioned_vocal",
  "prediction_stage": "raw",
  "held_out_untouched": false,
  "phrases": [
    {
      "id": "p001",
      "singer_id": "s01",
      "split": "development",
      "condition": "clean",
      "tags": ["hum", "mid_register", "repeated_notes"],
      "reference": "annotations/p001.csv",
      "prediction": "predictions/p001.frames.csv.notes.csv",
      "permission": {
        "confirmed": false,
        "record": "consent/s01.txt",
        "redistribution_allowed": false
      },
      "annotation": {
        "reviewers": [],
        "adjudicated": false
      }
    }
  ]
}
```

`split` is `development` or `held_out`; `condition` is `clean` or `challenging`. Available tags are `hum`, `vowel`, `syllables`, `low_register`, `mid_register`, `high_register`, `repeated_notes`, `leaps`, `dynamics`. The protocol checks require this category coverage across nonempty phrases. Two distinct pseudonymous reviewer IDs and `adjudicated: true` document the annotation pass. A permissioned-vocal manifest without confirmed use/redistribution status and an existing local permission record is rejected before that phrase is scored. The redistribution boolean records a constraint; the tool never publishes or copies recordings.

## Scoring and interpretation

- Primary matches require exact integer pitch and onset error ≤50 ms. A deterministic breadth-first augmenting-path algorithm finds maximum one-to-one cardinality. Notes sort by onset/end/pitch/ID; candidate ties order by onset error, offset error and reference index. This rule is reproducible and does not claim global minimum onset error among equally sized matchings.
- Offset-aware matching is independently recomputed with offset tolerance `max(50 ms, 20% reference duration)`. Filtering the first matching would give incorrect results in ambiguous cases. A 1e-12-second numerical boundary tolerance covers floating-point representation only.
- Precision/recall/F1 are micro-aggregated from note counts. Empty denominators are JSON `null`, not perfect scores. Median onset error uses the primary matched pairs. Clean/challenging, development/held-out, clean held-out, per-singer and per-tag summaries remain separate.
- Octave substitutions match remaining unmatched predictions/references within the onset window at a nonzero multiple of 12 semitones. Octave-related false positives also identify unmatched predictions related to any reference, including already matched references. Neither diagnostic rescues the primary exact-pitch score.
- Split candidates are references overlapped by multiple same-pitch predictions; merge candidates are predictions overlapping multiple same-pitch references. Positive interval overlap is used. These are review candidates, not definitive segmentation judgments; boundary errors can also create overlaps.

`review.clean_targets_met` applies the existing clean F1 ≥0.85 and median onset error ≤30 ms goals. Held-out clean targets are also reported separately. `eligible_for_vocal_acceptance_review` requires permissioned-vocal data, all declared protocol checks, and the aggregate clean targets. It never becomes true for synthetic data. It does not hide a weak held-out singer/register: inspect those reports and offset/octave/split/merge results before recording acceptance. A scorer result never marks repository milestones or release status automatically.

Reports write only to the explicit destination, through a sibling temporary file and atomic replacement. Evaluation/write failures preserve a prior report. The destination cannot overwrite a referenced manifest, annotation, prediction or permission record. No network, audio I/O, model or API key is involved.
