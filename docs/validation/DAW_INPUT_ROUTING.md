# DAW input routing — 2026-12-07

The user reported no apparent live-input capture in Cubase 15 on Windows and
confirmed that Cubase's audio-track Monitor button was **off**. This is a likely
live-input routing explanation, not an observed successful retest. Cubase's
[monitoring procedure](https://www.steinberg.help/r/cubase-pro/15.0/en/cubase_nuendo/topics/recording/recording_monitoring_via_cubase_t.html)
enables that track control to process the monitor signal through effects.
Voice-to-MIDI's own Monitor switch only controls listening. It cannot enable the
host's track monitoring or open the microphone directly.

## Implementation and regression

- Routing help and tooltips distinguish Cubase's track Monitor from plugin
  Monitor, and explain L/mono versus stereo R. Empty-analysis recovery also
  points to the input meter/routing. The manual has a Cubase 15 diagnostic path.
- An independent limitation was reproduced: the processor rejected mono input
  with stereo output. The new regression first failed with
  `mono input with stereo output negotiation`. The bus contract now accepts
  mono→mono, mono→stereo and stereo→stereo. Unsupported layouts remain rejected.
  This limitation is **not established as the cause** of the user's symptom.
- Processor tests cover all three layouts at 44.1/48/88.2/96 kHz, with both input
  selections: 24 combinations. Irregular/zero callbacks preserve exact source
  samples in an interrupted take with Monitor Off and silent outputs. R on a
  mono input returns NoInput, including when a second, output-only buffer
  channel contains nonzero data. Every callback runs under the existing
  allocation/deallocation probe with zero measured new/delete.
- The actual-wrapper probe now checks mono→stereo and verifies generated input
  reaches audible monitoring as well as checking Monitor Off silence. Silence
  by itself did not establish that a wrapper delivered any input.

No plugin IDs, parameter IDs, state schema, dependency or installer changed.

## Observed local validation

macOS ARM64, Xcode Clang 17, SDK 26.2, CMake 3.31.6, Release; existing pinned JUCE.

```sh
.tools/cmake-wheel/cmake/data/bin/cmake --build build-release -j 4
.tools/cmake-wheel/cmake/data/bin/ctest --test-dir build-release --output-on-failure
.tools/cmake-wheel/cmake/data/bin/cmake --build build-host -j 4
"build-host/VoiceMidiHostProbe_artefacts/Release/VoiceMidi Host Probe.app/Contents/MacOS/VoiceMidi Host Probe" "$PWD/build-release/VoiceMidi_artefacts/Release/VST3/Voice-to-MIDI.vst3" --headless
"build-host/VoiceMidiHostProbe_artefacts/Release/VoiceMidi Host Probe.app/Contents/MacOS/VoiceMidi Host Probe" "$PWD/build-release/VoiceMidi_artefacts/Release/AU/Voice-to-MIDI.component" --headless
```

Release reconfiguration/build succeeded for Standalone, VST3, AU, tools and tests.
CTest: **11/11 passed** (6.15 seconds), including Plugin.Processor (2.93 seconds).
The host probe build succeeded. Initial sandboxed wrapper launches aborted with
exit 134 before tests; native-session launches outside the sandbox passed:

```json
{"format":"VST3","callback_cases":84,"layout_cases":12,"monitor_off_silence":true,"host_input_monitoring":true,"state_bytes":356}
{"format":"AudioUnit","callback_cases":84,"layout_cases":12,"monitor_off_silence":true,"host_input_monitoring":true,"state_bytes":415}
```

Twelve layout/rate combinations each exercise seven silence callbacks; the
additional monitoring checks run twenty 512-frame blocks per combination.
These tests use generated audio with no audio device, microphone or real DAW.
No new Windows build, Cubase run, vocal recording or updated installer is claimed.
The committed 0.1.0 installers still contain the prior code.

## Next manual check

In Cubase 15 on Windows, put the effect on the microphone's audio track and enable
the **track Monitor** button. Select L/mono; leave **plugin Monitor** Off. Confirm
the plugin's input dBFS responds, then record one bar at manual 120 BPM/4/4 with
count-in off (two seconds). Expect increasing capture samples and local analysis.
If the meter stays silent, check software versus ASIO Direct Monitoring and use
the recorded-event comparison in [the user guide](../USER_GUIDE.md).

Then test Host next bar with Cubase playback running at a steady supported tempo
and meter. Record the exact Cubase patch version, track/plugin bus layout, sample
rate, plugin meter/status and result. Test a rebuilt Windows binary separately
for mono→stereo negotiation. This is the next smallest validation slice; actual
Windows/Cubase capture and the existing broader host acceptance gates remain open.
