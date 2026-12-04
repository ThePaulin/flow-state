# Acceptance evidence — 2026-12-03

Implementation is distinct from full product acceptance. No permissioned vocal dataset exists yet (confirmed by user). Hosted Windows x64 Debug/Release builds and 10/10 automated tests now pass in each configuration; [exact evidence](WINDOWS_CI.md). No real DAW workflow is validated on either platform. Vocal, host, remaining accessibility/foreground and release-decision gates stay open.

| Requirement | Evidence | Remaining |
|---|---|---|
| CAP-01/02 | Exact 8-second capture, 3/4, all bar counts/rates, irregular boundaries, manual/count-in/host-next-bar core tests | Real microphone/DAW alignment/listening |
| CAP-03/04 | Missing fields, stop/seek/loop/BPM/meter/rate/suspension, backpressure and old-result preservation; coherent read-only actual host BPM/meter, Manual fallback and editor recovery | Host routing/transport-specific behavior |
| DSP-01 | 672/672 clean synthetic harmonic interior frames ≤25 cents, zero octaves; synthetic phrases | Permissioned 30 phrases/5 singers; held-out F1/onset/offset gate |
| DSP-02 | Silence/DC/seeded noise zero stable notes; uncertainty markers; failed replacement preserves prior take | Vocal confidence calibration and noisy/challenging set |
| KEY-01/02 | Ranked raw-profile suggestions, all roots/modes, ambiguity, lower ties and pitch locks; UI | Producer feedback on useful suggestions |
| MIDI-01/02 | Six grids/strengths/idempotence/collisions; all rates and preserved rests/pitch/velocity | Real host interpretation/listening |
| EDIT-01 | Pure transforms/64 lossless undo, component gestures/shortcuts/group undo, Cocoa control roles/names/states/uncertainty and December 4 native keyboard/Cocoa focus traversal | Physical key delivery, host shortcut interception and full screen-reader audit; sustained foreground performance unverified |
| AUD-01 | Sample offsets/loop/panic/voice stealing tests; native start/stop; editor PCM test | Listening and hardware/DAW behavior |
| EXP-01 | 13 independent SMF fixtures, JUCE parse, exact saved bytes/EOT | Real DAW import and trailing-rest/tempo handling |
| EXP-02 | Current-revision/profile gate, native copy drag initiation, Save/Cancel/failure and lazy-file lifetime | Actual external DAW drop acceptance |
| STATE-01 | Schema 3 group/primary roundtrip, v1/v2 migration fixtures, fuzz/semantic rejection, editor-independent recall | Real DAW project recall/duplication; legacy v1 meter ambiguity documented |
| CR-01/02 | Major/minor degree/triad/drop-2/register/mute/solo examples, 12,288-note bound, exact exported role data, editor UI/preview | Musical listening/DAW comparison |
| SAFE-01 | Callback allocation probes, inspected callback, native editor ten-minute/maximum-memory plus headless 8-instance observations, local-only runtime, CLT 21 ASan/UBSan and separate TSAN 9/9 | Full DAW memory/host stress, all DPI/window/history variants and native accessibility remain pending |

## Milestone gates

- M0/M1: implemented and available-platform evidence recorded; real routing remains a matrix item.
- M2: implementation/synthetic acceptance pass; **vocal gate pending**.
- M3: implemented and core/editor/state/preview checks pass; broader host/accessibility evidence remains.
- M4: implementation/native initiation/Save/parser checks pass; **real DAW import gate pending**.
- M5: speed/velocity/recovery, headless and reference native-peer/timer targets pass; **vocal/unlocked-foreground/accessibility/producer gate pending**. See [performance scope/failures](EDITOR_PERFORMANCE.md) and [Cocoa evidence](NATIVE_ACCESSIBILITY.md).
- M6: implemented, deterministic/editor/export checks pass; real listening/import remains inherited validation.
- M7: macOS builds/local wrapper regression/lifecycle stress and pluginval VST3 level 5 plus strict Apple AU validation have passing evidence; Windows x64 full Debug/Release builds and 10/10 tests each now pass. **Real DAW/platform-host matrix, accessibility and release gates remain pending**.

The next smallest acceptance task is obtaining permissioned vocal fixtures following `TESTING.md`, without committing private recordings. Independent next tasks are real DAW import/routing/recall on macOS and Windows, and accessibility/scaling/foreground verification. Do not check all milestones complete or advertise a release before those results exist.
