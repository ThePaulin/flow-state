# Decisions and assumptions

Status: initial implementation defaults, 2026-12-03. Revisit based on evidence. These are proposed choices supplied by this starter pack, not answers inferred from the user's silence.

## User-established requirements

The user wants a DAW plugin that records humming or singing for a set number of bars, converts the idea to MIDI, fits it to a matching key and project tempo, offers quantization, exports a draggable MIDI clip, and supports creative edits including harmonies, inversions, close/open voicings and half/double speed.

## Default decisions

| ID | Decision | Reason / consequence |
|---|---|---|
| A01 | Working name Voice-to-MIDI | Placeholder branding; choose stable plugin IDs before distributing builds. |
| A02 | JUCE, C++20, CMake | Shared native plugin/Standalone code and portable core tests; verify and pin a compatible revision during kickoff. |
| A03 | macOS Apple Silicon + Windows x64 | Manageable initial test matrix. Intel macOS, Linux and Windows ARM are deferred. |
| A04 | VST3 and Standalone first; AU next | VST3 serves many DAWs; Logic Pro requires the AU path. Standalone is a development and fallback surface. |
| A05 | Audio-effect plugin with mono/stereo input and output | Capture comes from the host audio bus; no direct microphone device access inside the plugin. Stereo analysis uses selected L or R, default L. |
| A06 | Post-capture analysis plus opt-in live monophonic MIDI | User request on 2026-12-07 adds live output. Detection runs on a bounded streaming worker with causal delay; polyphony remains deferred. |
| A07 | Independently implement a YIN baseline | Interpretable local DSP without an inference runtime; alternative algorithms require benchmark evidence. |
| A08 | Constant tempo and meter per take | Exact short clips are tractable; stop and mark a partial take if tempo/meter changes or transport jumps. Full tempo-map recording is deferred. |
| A09 | 1/2/4/8/16 bars, 3/4 or 4/4, 40–240 BPM | Four bars, 4/4 is default. Maximum planned take is 96 s; absolute capture cap is 120 s. Other meters are later work. |
| A10 | 44.1/48/88.2/96 kHz capture, float processing | Test these rates first. Unsupported device rates show a clear error rather than silently misinterpreting time. |
| A11 | Major/natural minor only initially | Ranked key suggestions plus manual choice; tonal ambiguity stays visible. More scales follow later. |
| A12 | Scale fit Off/On; rhythm strength 0–100% | MIDI 1.0 notes are discrete; do not present a pitch-strength control that implies continuous tuning without pitch bends. |
| A13 | Internal simple synth; `.mid` export primary | Captured clips keep reliable audition/export. Live MIDI additionally advertises effect MIDI output; destination routing depends on the host. |
| A14 | MIDI 1.0, 960 PPQ, Type 1 export | One conductor track plus separate named note tracks. Also offer Type 0 single-track export as a compatibility option. |
| A15 | Non-destructive transformation graph | Raw notes stay intact. Manual edits are stored before musical transforms; undo changes the source edit/settings rather than baking output. |
| A16 | In-memory audio only in v1; notes/settings persist | Avoid large/fragile DAW state. Reopening preserves the composition but cannot re-transcribe the original voice. Explain this before reset/close. |
| A17 | Internal input monitor Off by default | Recording still works; audition produces audio separately. Explicit monitor control with gain smoothing and headphones guidance. Host monitoring is outside plugin control. |
| A18 | No runtime internet, account, telemetry or AI API | Local processing and private capture. Development dependency downloads are separate. |
| A19 | Commercial intent undecided | Do not assume a free framework means unrestricted closed-source distribution. Check exact pinned licenses before shipping. |
| A20 | Linear musical time scaling changes clip length | Half speed doubles beat duration and bars; double speed halves them. It does not change host tempo or MIDI pitches. |

## Bounded defaults

Per instance: capture ≤120 s mono float32 at host rate (about 46.1 MB decimal at 96 kHz), two reusable capture slots (about 92.2 MB), and worker scratch with measured peak memory. Reserve slots off the audio thread before enabling Record; fail gracefully on allocation failure. Initial total instance memory target ≤192 MiB at 96 kHz, measured with one analysis job. At most one analysis job per instance; a new request cancels/replaces it safely.

Maximum 4,096 raw melody notes, 16,384 rendered notes across four voices, 32,768 preview events plus bounded control events, 64 undo commands, 8 MiB serialized plugin state. Check caps before expensive processing. The transformed clip may be as long as 192 s after half-speed conversion of a 96 s take; this does not require a larger capture buffer.

## Choices that can wait

Brand/manufacturer identity, commercial license, signing accounts, supported OS minimums, supported DAW version ranges, pricing, additional modes/scales and any future ML model. Choose local development IDs once and record them; decide release identity before external distribution. Do not block the first local build on branding or sales decisions.

## Installer scope — 2026-12-06

- User explicitly requested Windows, macOS and Linux installers under each system's
  directory in `release/`, versioned from the latest plugin version. This overrides
  the earlier installer/Linux deferral for packaging work. The plugin version is
  still `0.1.0`; packaging does not change plugin IDs, parameter IDs or state schema.
- CMake's project version supplies package filenames, package versions and installed
  metadata. Native CPack generators produce Windows x64 NSIS `.exe`, macOS `.pkg`,
  and Linux x64/arm64 `.deb` plus `.sh`. Architecture is recorded explicitly.
- Keep packages as unsigned development artifacts, with existing local macOS ad-hoc
  bundle signatures. No product license, signing account or supported DAW/OS matrix
  is chosen by this implementation. Preserve notices; no automatic public release.
- Native Linux packaging is additional build coverage. A Linux installer is not
  evidence of microphone, desktop accessibility or Linux DAW compatibility.
- Link the MSVC runtime statically into each Windows binary to avoid requiring a
  separate VC runtime installation for a VST3 loaded from another host process.
  Full native Windows validation must cover this change.

## How to revise a decision

Record date, problem, alternatives, evidence, outcome and affected specs. Change behavior and its tests together. A short benchmark can justify replacing YIN; an unmeasured accuracy claim cannot. Do not broaden a milestone because a framework makes another feature easy.

## M0 implementation record — 2026-12-03

- A02 resolved for local development: JUCE 8.0.17-security at `dabd5ad13cd869cba41046947fffc8e5ce5cd662`, C++20, CMake ≥3.22 (3.31.6 used). CTest plus a project-owned assertion harness adds no test-library dependency. Exact licenses/origins are in `THIRD_PARTY_NOTICES.md`.
- Stable local identity: company `Flow State Development`, manufacturer `Flst` (`0x466c7374`), plugin `Vtmi` (`0x56746d69`), bundle `dev.flowstate.voicemidi`, product `Voice-to-MIDI`, version `0.1.0`. Preserve these IDs for local sessions. Release identity and distribution licensing are still open.
- VST3 and Standalone are configured; AU is opt-in via `VOICE_MIDI_ENABLE_AU` and unvalidated. No global plugin copying, automatable parameters or persisted session schema is introduced in M0.
- Full Debug symbols exhausted available disk during rebuilding. This machine's validated build uses `-gline-tables-only -O0`; the project defaults retain ordinary Debug flags. This changes debug information size, not product behavior. See the M0 report for reproduction.

## Specification correction — 2026-12-03

M3 scale-fit tests exposed a contradiction: the nearest-pitch/lower-tie rule maps MIDI 60 in D major to 59, while the original example said 61. Preserve the general deterministic tie rule and correct the example to 59 (B). C-major examples remain 61→60 and 66→65. Tests and `MUSIC_THEORY_ENGINE.md` now agree.

## M3–M7 implementation record — 2026-12-03

- State uses an equivalent bounded little-endian binary format rather than proposed JSON. Schema 2 separates frozen raw meter/BPM from next-take preferences; schema 1 migrates with its documented meter ambiguity. No audio/paths persist. Exact contract is in `STATE_AND_DATA.md`.
- Stable parameter IDs/version 1: `monitorEnabled`, `monitorGainDb`, `previewGainDb`, `quantizeStrength`. Preserve IDs/schema compatibility. Product local IDs remain unchanged; no distribution identity/license decision is inferred.
- Three processor-owned workers handle analysis, composition/state and file export. A joined 30 Hz control service serializes application/UI commands; no message Timer controls processor lifetime. Capture Reset/Arm acknowledgements guard queued work during restore.
- Triad root is a stable role and participates in inversion/common register shifts. Melody/Generated export refers to voiced root/generated chord roles. Source notes remain unchanged. Harmony-only generation never changes melody octave. See theory examples and M6 evidence.
- Native minimum size is 800×620 to retain primary actions. Host scale factors and piano-roll zoom are separate. Single-note repair is implemented; broader multi-selection remains explicit work. Native accessibility/DPI validation remains open.
- JUCE AU zero-frame cache regression was reproduced and corrected by the guarded local patch recorded in notices/M7. Dependency archive/pin remains immutable. Both actual wrappers pass the local probe; this is not Logic/DAW approval.
- User confirmed no permissioned vocal dataset yet; keep vocal quality pending. Available feature/performance work proceeds independently, while full M2/M4/M5/M7 gates and real-host creative listening remain open.

## Selection and sanitizer follow-up — 2026-12-03

- Modifier/lasso multiple selection now complements primary-note inspection. Group move/resize/delete is atomic and undoable as one command; a changed composition cancels stale gestures. Schema 3 appends selected IDs while retaining v1/v2 reads and stable plugin/parameter IDs. Existing schema-2 prefixes and migration fixtures remain covered.
- ASan's Xcode/Clang 17 startup stall is reproduced by an empty program and isolated to runtime initialization. Installed CLT 21 with SDK 26.5 starts correctly and passes the current eight combined ASan/UBSan core suites. Product/performance-reference builds remain on the recorded Xcode/Clang 17 toolchain. No system compiler, runtime shim or SDK was installed/modified; details are in `docs/validation/SANITIZERS.md`.
- Strict Apple AU validation requires a discoverable physical component here: the valid temporary symlink was not discovered, while a uniquely named physical copy was. The unchanged validation copy was removed. Complete local Standalone/AU bundles are now ad-hoc signed after linking; this is distinct from Developer ID/notarized distribution. No existing component, registrar process or cache was replaced/deleted. See `docs/validation/AU_VALIDATION.md`.
- Clarify the Reset wording: replacement recording preserves the accepted composition until success, while confirmed Reset deliberately clears it and retained audio. Saved MIDI remains intact. This resolves the prior UI paragraph's contradiction with the destructive Reset dialog/state contract.

## DAW input routing follow-up — 2026-12-07

- A05 now explicitly includes mono input with stereo output, alongside mono→mono
  and stereo→stereo. Processor source-preservation tests and actual local VST3/AU
  wrapper negotiation/monitoring pass. Mono still has only L input; output-only R
  is unavailable for capture. Windows/Cubase validation remains pending.
- The Cubase 15 user confirmed track Monitor was off when live capture appeared
  unavailable. Clarify the host's track monitoring versus A17's plugin listening
  switch. No device access or automatic host-monitor control is added. See
  [routing evidence](docs/validation/DAW_INPUT_ROUTING.md).

## Live MIDI extension — 2026-12-07

The current request supersedes earlier live-output deferrals. Keep the effect identity and audio buses; add MIDI output, no MIDI input, MIDI channel 1, raw monophonic pitches/velocity. Live uses selected L/R, independently of Monitor and bar capture. Scale/rhythm/speed/creative edits still apply to captured clips. Live mode is opt-in, defaults Off and is disabled on project state restore/Reset; it is not serialized in schema 3. Append parameter `liveMidiEnabled` without changing existing IDs/order. Host automation may explicitly re-enable it.

Resampling/YIN run on a processor-owned worker. Bounded queues, generation rejection, fixed scheduling allowance and overload release take priority over late catch-up. No account/model/runtime dependency is added. This adds detector delay to MIDI, not to the audio monitor path. AU/VST3 event delivery and real DAW track routing are distinct acceptance checks. No virtual system MIDI port is created; Standalone is not advertised as an OS MIDI input.
