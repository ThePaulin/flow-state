# Live MIDI extension — 2026-12-07

Implemented: optional monophonic live audio-to-MIDI, advertised host event output, a Live MIDI header switch, channel-1 notes, and instructions for assigning that output to a destination instrument/MIDI track. Input comes from the effect's selected host audio channel, independently of Monitor/bar capture. Captured-clip transformations do not alter the live stream. No system virtual MIDI device or cloud/model dependency is added.

## Observed validation

| Check | Actual result | Scope |
|---|---|---|
| macOS ARM64 Release configure/full build | Pass | Standalone, VST3, AU and tools; local ad-hoc signatures |
| Release CTest | 12/12 pass, 9.44 s | [JUnit](measurements/2026-12-07-live-midi-release-tests.xml) |
| CLT 21 ASan/UBSan core | 10/10 pass, 27.50 s, no diagnostics | [JUnit](measurements/2026-12-07-live-midi-asan-tests.xml); no JUCE wrapper instrumentation |
| CLT 21 ThreadSanitizer core | 10/10 pass, 40.59 s, no race diagnostics | [JUnit](measurements/2026-12-07-live-midi-tsan-tests.xml); exercised queue/worker interleavings only |
| Actual VST3 wrapper | Pass | 84 callback cases across 12 layout/rate combinations; synthetic 220 Hz → MIDI 57 on/off through host event bus |
| Actual AU wrapper | Pass | Same layouts/rates and synthetic live note pair through AU MIDI-output callback, process-local AU registration |
| Native editor integration app | Exit 0 | New assertions: accessible Live MIDI toggle, enable, close/reopen preserving runtime mode and Escape disabling. Existing native Cocoa/focus/capture/edit/preview/recall checks also pass; [app output](measurements/2026-12-07-live-midi-editor.json) |
| pluginval 1.0.2, level 5 | Exit 0 | Actual rebuilt VST3: GUI, editor during processing, four-rate/five-block audio/automation, state and buses; separate Steinberg validator skipped for absent path |
| Windows/Linux live build and DAW destination recording | Not run | Earlier installer CI does not validate this extension |
| Real vocal latency/accuracy and producer workflow | Not run | Synthetic signals only; no permissioned vocal take was collected |

[Wrapper output](measurements/2026-12-07-live-midi-wrappers.json) and [artifact hashes/AU identity](measurements/2026-12-07-live-midi-artifacts.json) describe these rebuilt local bundles. Existing versioned installers are unchanged and do not contain Live MIDI. No DAW was present in the available `/Applications` inventory. These results do not establish Cubase, Logic or any DAW's input-menu/recording compatibility.

The first Release test run found the old `producesMidi()==false` classification assertion; it was updated to the new output contract and the complete suite rerun successfully. Initial sandbox wrapper launches aborted before tests because the macOS GUI host needs a native session; native-session launches then passed for both formats. No plugin was globally installed or microphone opened.

## Focused behavior covered

- Continuous causal resampling at 44.1/48/88.2/96 kHz; two known harmonic tones produce correct pitches and intervening releases with bounded synthetic detection times. Invalid NaN/Inf input stays unvoiced; quarter-semitone vibrato does not chatter.
- Processor integration runs paced synthetic input without an editor. MIDI offsets stay inside positive buffers, channel is 1, and held tones do not retrigger. Silence, disable, bypass, host seek, selected input, device re-prepare, valid state restore and Reset release the sent note; re-enable/recovery ignores stale generations.
- An oversized callback saturates bounded live input storage, releases the actual outgoing note and reports overload; the stream recovers without replaying old notes. Zero-size callbacks defer MIDI safely.
- Callback new/delete probes remain zero through active output, host-buffer swaps, bypass and overload. MIDI buffer capacities are prepared/replenished off the callback; no detector, thread join, lock, file access or notification occurs there.
- Existing offline DSP/transforms/state/MIDI/parser/packaging suites remain passing. Schema 3 and plugin IDs are unchanged; `liveMidiEnabled` is appended after the existing four parameters and defaults Off. Restore/Reset disables it; host automation may explicitly enable it again.

## Reproduction

Use the README CMake path setup. Configure/build Release normally, then:

```sh
ctest --test-dir build-release --output-on-failure
cmake --build build-host -j 4
"build-host/VoiceMidiHostProbe_artefacts/Release/VoiceMidi Host Probe.app/Contents/MacOS/VoiceMidi Host Probe" "$PWD/build-release/VoiceMidi_artefacts/Release/VST3/Voice-to-MIDI.vst3" --headless
"build-host/VoiceMidiHostProbe_artefacts/Release/VoiceMidi Host Probe.app/Contents/MacOS/VoiceMidi Host Probe" "$PWD/build-release/VoiceMidi_artefacts/Release/AU/Voice-to-MIDI.component" --headless
build-release/VoiceMidiEditorTests
```

GUI-framework probes/editor tests need a native graphical login session even with `--headless`. Sanitizer builds use the existing CLT 21 commands in [SANITIZERS.md](SANITIZERS.md). Pluginval used the recorded M7 command: level 5, seed 123456, timeout 30000, rates 44100/48000/88200/96000, blocks 32/127/128/512/1024 against the rebuilt VST3. It does not establish a new strict Apple auval result.

## Manual destination-recording gate

Follow [the user guide](../USER_GUIDE.md#live-midi-directly-to-an-instrument-track). Load the rebuilt VST3, enable source audio-track monitoring, select the actual input and confirm meter response. Enable Live MIDI. On a separate instrument/MIDI track, select this instance as MIDI input, monitor/record-arm it, start host Record and sing single notes with rests. Stop Live MIDI and replay the recorded part; verify pitch, rest lengths, onset placement and no stuck/doubled note. Check Stop/Escape, bypass, seek/loop, editor close/reopen and project reload with that routing. Record OS/DAW/version/format and the exact input-menu label.

The causal ~93 ms analysis window, persistence and 50 ms worker allowance add detector delay; host/device buffers add more. There is no claim of zero latency or measured vocal onset accuracy. Live mode does not backdate events or automatically compensate recorded clips. Hosts that suppress callbacks cannot receive a closing note until processing resumes. Some hosts may not expose an audio effect's MIDI output for cross-track recording; AU event delivery does not imply Logic track routing. Standalone is not an OS MIDI input. Use file export as the fallback where the host offers no route.

Next smallest acceptance slice: test the rebuilt VST3's input-menu discovery and direct MIDI recording in the user's Cubase 15/Windows setup, including a short permissioned vocal phrase. Rebuild native Windows binaries before using the old installer for this check.

## Installer follow-up — 0.1.1

Native release run [47896295865](https://github.com/ThePaulin/flow-state/actions/runs/47896295865), source `3342e08f4da234579c8b767e7af8bf387c56d786`, now builds Live MIDI for Windows x64, Linux x64 and macOS ARM64. All three pass 12/12 suites, including the streaming detector/processor checks and packaging. Versioned 0.1.1 installers and checksums are committed under `release/<system>/`; 0.1.0 remains the older build. This supersedes the initial no-Windows/Linux-build and unchanged-installer observations above. See [installer evidence](INSTALLERS_0_1_1.md). Cubase input-menu discovery/direct recording, other real DAWs and vocal usability remain unverified.
