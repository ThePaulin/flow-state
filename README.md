# Voice-to-MIDI

Documentation edition: 2026-12-03. Working product name: **Voice-to-MIDI**.

Hum or sing a short musical idea, capture a fixed number of bars, turn it into editable notes, fit it to a chosen scale and rhythm, audition, then drag or save a Standard MIDI File. Optional diatonic thirds/sixths and triads provide explicit inversion and drop-2 voicing.

The M0–M6 feature path is implemented. macOS Standalone/VST3/AU development artifacts build; hosted Windows x64 Debug/Release VST3/Standalone builds and 10/10 automated tests each now pass. This is **not a release-ready or vocally validated product**. Synthetic tests, measured Release performance, state recall, editing, audition and independent MIDI parsing have passing evidence. Permissioned singing fixtures, a producer walkthrough, real DAW workflows on macOS/Windows, Logic Pro, remaining accessibility validation and distribution choices remain open. See the [acceptance matrix](docs/validation/ACCEPTANCE.md), [task board](TASKS.md) and [M7 evidence](docs/validation/M7.md).

## Development workflow

1. Keep `AGENTS.md` at the project root and preserve existing work.
2. Read [the assumptions](DECISIONS_AND_ASSUMPTIONS.md), [roadmap](ROADMAP.md), [task list](TASKS.md) and latest validation report.
3. Follow the earliest incomplete acceptance gate. M2 vocal evaluation is pending: the user confirmed no dataset exists yet. Independent feature implementation has continued through M6 and available M7 checks.
4. After each slice, run available checks and update the task list and validation evidence before advancing.

No API key, cloud service, model download, or paid inference endpoint is required. Development dependencies may need an initial network download; runtime processing is local.

## Product assumptions

- JUCE with C++20 and CMake; plain native desktop UI.
- macOS Apple Silicon and Windows x64 first. VST3 plus Standalone for development; AU for Logic Pro after the core workflow works.
- Plugin is an **audio effect** accepting voice from the host's audio input bus. It does not open the microphone independently inside the DAW.
- Monophonic humming/singing, post-recording transcription, constant tempo during a take; optional Live MIDI streams raw notes to host MIDI output.
- Local YIN-based pitch tracking as the first baseline; evaluate recordings before changing algorithms.
- Host synchronization when timing is available, manual tempo fallback when it is not.
- Manual key selection plus ranked major/minor suggestions; short melodies do not uniquely determine a key.
- MIDI file export and built-in audition serve captured clips. Enable **Live MIDI** to route the effect's MIDI output to another instrument/MIDI track and record there. See [live routing](docs/USER_GUIDE.md#live-midi-directly-to-an-instrument-track); actual DAW routing remains unvalidated.
- The source recording is retained in memory for this instance but is not embedded in the DAW project in v1. Notes and musical settings do survive project reload.

See [the decision register](DECISIONS_AND_ASSUMPTIONS.md) for the full contract and tradeoffs.

## Files and reading order

| File | Purpose |
|---|---|
| [AGENTS.md](AGENTS.md) | Persistent development instructions and completion rules |
| [PRODUCT_REQUIREMENTS.md](PRODUCT_REQUIREMENTS.md) | Scope, user stories and acceptance criteria |
| [ARCHITECTURE.md](ARCHITECTURE.md) | Modules, thread ownership and proposed repository layout |
| [DSP_ENGINE.md](DSP_ENGINE.md) | Signal preparation, YIN, note segmentation and confidence |
| [MUSIC_THEORY_ENGINE.md](MUSIC_THEORY_ENGINE.md) | Key suggestions, scale fitting, harmonies and inversions |
| [MIDI_ENGINE.md](MIDI_ENGINE.md) | Musical time, quantization, speed, scheduling and file export |
| [UI_UX.md](UI_UX.md) | Screens, controls, interactions and recovery states |
| [STATE_AND_DATA.md](STATE_AND_DATA.md) | Data contracts, persistence, bounds and undo |
| [HOST_INTEGRATION.md](HOST_INTEGRATION.md) | Audio buses, transport, routing and platform behavior |
| [TESTING.md](TESTING.md) | Automated, listening, performance and DAW verification |
| [ROADMAP.md](ROADMAP.md) | Ordered milestones and exit gates |
| [TASKS.md](TASKS.md) | Small actionable implementation slices |
| [CODEX_START_PROMPT.md](CODEX_START_PROMPT.md) | Copyable kickoff and continuation prompts |
| [DECISIONS_AND_ASSUMPTIONS.md](DECISIONS_AND_ASSUMPTIONS.md) | Explicit defaults, constraints and unresolved release choices |
| [SOURCES.md](SOURCES.md) | Primary technical references and verification notes |

## Build and try

Versioned development installers are generated into `release/windows/`,
`release/macos/`, and `release/linux/`. Their version comes from the plugin's
`project(... VERSION ...)` declaration. See [installer build/install instructions](release/README.md)
and [observed packaging validation](docs/validation/INSTALLERS.md). After a Release
build, use `cmake --build build-release --config Release --target installers`.
The native `Installers` Actions workflow prepares Windows, macOS and Linux artifacts;
it does not publish a GitHub Release or establish supported DAW compatibility.

Current **0.1.1** installers are committed in those directories: Windows x64 `.exe`,
macOS ARM64 `.pkg`, and Linux x64 `.deb`/`.sh`, each with a SHA-256 sidecar.
[Native installer CI](https://github.com/ThePaulin/flow-state/actions/runs/47896295865)
passes 12/12 tests on each platform, Windows installation/reinstallation/removal,
Linux Debian installation/removal and macOS package signature inspection. These
remain unsigned development installers with real DAW/device acceptance pending.
Version 0.1.1 includes Live MIDI output and mono-input/stereo-output routing;
the older 0.1.0 packages remain available. See the [0.1.1 validation record](docs/validation/INSTALLERS_0_1_1.md).

Requires CMake ≥3.22 and a C++20 toolchain; plugin builds also require the platform SDK. JUCE is pinned to commit `dabd5ad13cd869cba41046947fffc8e5ce5cd662` (8.0.17-security) with an archive checksum and a hash-guarded local AU correction. Initial configure downloads it; an existing build or the verified `.deps/juce-dabd5ad.tar.gz` archive permits offline reuse. See [third-party origins](THIRD_PARTY_NOTICES.md).

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

On this machine CMake was unpacked locally. Before using the commands above:

```sh
export PATH="$PWD/.tools/cmake-wheel/cmake/data/bin:$PATH"
```

On a fresh machine without CMake, install it through your normal tool manager, or use `python3 -m venv .tools/venv` then `.tools/venv/bin/pip install cmake==3.31.6` and add `.tools/venv/bin` to PATH. Build output stays inside the project; plugins are not copied into global folders.

Presets: `cmake --preset debug`, `cmake --build --preset debug -j 4`, `ctest --preset debug`. Use the `core` preset to build/test without JUCE, SDK GUI libraries or a dependency download. The `sanitizers` preset adds ASan/UBSan to the core. On this machine the older Xcode/Clang 17 ASan runtime stalls even on an empty program; installed CLT 21 passes combined ASan/UBSan and separate ThreadSanitizer checks. See [working sanitizer commands and diagnosis](docs/validation/SANITIZERS.md).

Windows x64 Debug/Release builds and all ten CTest suites pass on the hosted Server 2022 runner: [successful run #4](https://github.com/ThePaulin/flow-state/actions/runs/47389301017), [preserved logs, test XML, binary hashes and local commands](docs/validation/WINDOWS_CI.md). Earlier runs failed and are retained with their fixes. The workflow runs on source changes and can be dispatched manually; it uploads validation evidence rather than release binaries. Windows real DAW/device/accessibility behavior remains unvalidated.

For macOS Release with AU:

```sh
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DVOICE_MIDI_ENABLE_AU=ON
cmake --build build-release -j 4
ctest --test-dir build-release --output-on-failure
```

Artifacts are inside `build-release/VoiceMidi_artefacts/Release/`: `Standalone/Voice-to-MIDI.app`, `VST3/Voice-to-MIDI.vst3`, and `AU/Voice-to-MIDI.component`. These are local development artifacts; nothing is installed globally. Monitor Off outputs silence while metering/capture remain active. Notes/settings persist; original voice audio remains only in this processor's memory and reanalysis is unavailable after recall.

macOS Standalone/VST3/AU bundles are ad-hoc signed locally after linking and manifest generation so bundle resources validate; this is development loading support, not Developer ID signing or notarization. Set `VOICE_MIDI_ADHOC_SIGN_LOCAL_BUNDLES=OFF` when using your own managed distribution-signing workflow. Apple's strict AU validator passes the tested Release component; its temporary validation copy was removed. See [AU evidence](docs/validation/AU_VALIDATION.md).

To review editing without using a microphone:

```sh
build-release/VoiceMidiFixture /private/tmp/voice-midi-demo.vms
"build-release/VoiceMidi_artefacts/Release/Standalone/Voice-to-MIDI.app/Contents/MacOS/Voice-to-MIDI" --state /private/tmp/voice-midi-demo.vms
```

This explicit fixture contains eight generated source notes, with no audio. Normal launches start empty. See [routing and troubleshooting](docs/USER_GUIDE.md), [performance results](docs/validation/M5.md), and [wrapper-probe commands](docs/validation/M7.md).

Offline vocal-evaluation preparation and the tested note scorer are described in [the evaluation guide](docs/VOCAL_EVALUATION.md). A generated-note example exercises the scorer while remaining explicitly ineligible for vocal acceptance; no permissioned vocal dataset is available yet.

The editor now shows actual read-only host BPM/meter and makes uncertain-note scores available in its keyboard selector. [Native-peer memory/callback results](docs/validation/EDITOR_PERFORMANCE.md) and [Cocoa accessibility checks](docs/validation/NATIVE_ACCESSIBILITY.md) record observed improvements and remaining limits. On December 4 the native keyboard/Cocoa focus branch passed after the desktop became available. Full foreground performance, physical key delivery, VoiceOver/high-contrast/DPI and real-host checks remain pending.

## Definition of usable

The release candidate can capture four bars at a steady host tempo, produce useful notes from an annotated vocal test set, let the user correct the result, audition it, export valid `.mid`, and restore notes/settings after reopening the DAW project. It must pass the recorded host matrix. See [testing](TESTING.md) for measurable gates.
