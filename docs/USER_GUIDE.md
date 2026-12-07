# Local development guide

This build is a local monophonic composition prototype. Vocal accuracy and real DAW compatibility remain under validation. It needs no account, API key, model download or runtime internet.

## Start and route

Build using the README. Open the Standalone app, then Options → Audio/MIDI Settings to choose an available input/output device. macOS may request microphone permission. Monitor defaults Off; the input meter and capture still work. Use headphones and conservative input/output gain before enabling Monitor. No private vocal take has been made or committed by the agent.

For a DAW that can load the local VST3/AU artifact, insert this **audio effect** on an audio track receiving your microphone. Enable that track's input/processing according to the host. The plugin reads the track bus and does not independently open a microphone. Audition emits internal synth audio. Enable **Live MIDI** for a separate stream of raw detected notes to host MIDI output, or export a captured clip as a file. No global plugin folder is populated automatically. AU builds are opt-in and Logic Pro remains untested.

## Live MIDI directly to an instrument track

1. Insert the rebuilt **VST3** on the audio track receiving your voice. Enable the source track's input monitoring/processing and confirm the plugin meter responds. Select L / mono or the actual R input. Plugin Monitor may stay Off.
2. Turn **Live MIDI** on in the plugin header. Sing one clear note at a time. Live output uses MIDI channel 1 and the detected raw pitch/velocity; key fitting, quantization, speed and harmony controls shape captured clips only.
3. On a separate instrument/MIDI track, choose this **Voice-to-MIDI instance's MIDI output** as Input Routing (the exact label depends on the host), load/route to the instrument, enable destination input monitoring and record-arm it. Select the specific instance to avoid other controllers or feedback.
4. Press the DAW's Record and sing. The destination records incoming MIDI directly; the plugin's Record button is for the existing bar-capture workflow and is not required. Replay the destination MIDI to verify notes and rests. Turn source Live MIDI off when replaying the recorded part to avoid doubled notes.
5. **Stop**, **Escape** (when the editor receives the key), or disabling **Live MIDI** releases the outgoing note. Restore/Reset turns Live MIDI off; enable it explicitly next session. Closing the editor leaves streaming running.

For **Cubase 15**, use the receiving track's Inspector **Input Routing** to look for the effect instance; Steinberg documents [setting the MIDI input](https://www.steinberg.help/r/cubase-pro/15.0/en/cubase_nuendo/topics/recording/recording_setting_the_midi_input_t.html). The source audio track must receive live input through its inserts (see the Cubase monitoring steps below). This new build advertises MIDI output; actual Cubase/Windows discovery and direct recording are still unverified. After replacing a plugin build, reload/rescan it if the host retains old capabilities. Use the 0.1.1 installers for Live MIDI and mono-input/stereo-output routing. The older 0.1.0 installers predate these features.

The detector listens through a ~93 ms causal window and requires several stable hops, then reserves 50 ms for worker scheduling. Device/host buffers add further delay; this is not zero-latency tracking and MIDI cannot be backdated into an already recorded timeline. Check the recorded placement and adjust the destination clip/track offset by ear if needed. Quiet/noisy/unpitched sounds may not trigger; rapid same-pitch syllables without a quiet gap may join. Vocal accuracy has not been measured yet.

Only hosts exposing effect MIDI output can offer this route. The local VST3 and AU wrapper probes exercise event delivery, not DAW recording. Logic/AU cross-track recording remains unverified; an AU audio effect need not appear as a MIDI input. Standalone does not create a virtual system MIDI port for another DAW. If your destination has no plugin MIDI input, use captured MIDI drag/Save and record the host/version for further routing work.

## Capture, shape and listen

### Cubase 15 on Windows: live microphone input

1. Route the microphone's device port to a mono input bus in **Studio → Audio
   Connections → Inputs**, then select that bus as a mono audio track's Input
   Routing. Insert Voice-to-MIDI on that audio track.
2. Enable the audio track's speaker-shaped **Monitor** button. Selecting an input
   or hearing the interface's direct monitor is not sufficient evidence that the
   insert receives audio. See Steinberg's [Monitoring via Cubase](https://www.steinberg.help/r/cubase-pro/15.0/en/cubase_nuendo/topics/recording/recording_monitoring_via_cubase_t.html).
3. For this routing check use monitoring through Cubase. If ASIO Direct Monitoring
   is active, temporarily disable **Direct Monitoring** for the interface in
   **Studio → Studio Setup**. Hardware monitoring is a separate path; Cubase can
   even mirror input-bus meters onto tracks in this mode. See Steinberg's
   [ASIO Direct Monitoring](https://www.steinberg.help/r/cubase-pro/15.0/en/cubase_nuendo/topics/recording/recording_asio_direct_monitoring_t.html).
4. In Voice-to-MIDI select **L / mono**. Its own input dBFS reading must respond
   while singing. The plugin's **Monitor (headphones)** may remain Off: it only
   controls listening, and does not enable Cubase's live-input routing. On a
   stereo input bus, select L or R to match the channel carrying your voice.
5. First turn **Host next bar** and **Manual bar count-in** off. Choose one bar,
   120 BPM and 4/4, then press Record and sing for two seconds. This separates
   input routing from host synchronization. Once capture works, start Cubase
   playback and enable Host next bar to test synchronized capture.

If the plugin meter stays silent, test a recorded audio event on that same track
with track Monitor off, so Cubase plays the event through the insert. If the
plugin meter responds to the event but not the live microphone, investigate the
track's live-input monitoring/routing. If it responds but capture produces no
notes, report the plugin's status text and whether the captured sample count
increases. These are diagnostic steps; Cubase 15/Windows acceptance remains open.

### General workflow

1. Confirm meter response. Select L/mono or R, 1/2/4/8/16 bars and supported 3/4 or 4/4. Manual tempo is 40–240 BPM with immediate start or one-bar count-in. Four bars at 120 BPM/4/4 records 8 seconds.
2. Host next bar requires moving transport with valid BPM, meter, PPQ and last-bar origin. Start the DAW first. If timing is unavailable use the visibly labeled manual mode. The plugin does not start host playback.
3. Record one voice. Complete takes analyze locally. Early Stop, seek/loop/tempo/meter/device interruption creates a partial take: Keep and analyze or Discard. A failed/empty replacement preserves prior notes/audio. Cancel analysis preserves the accepted composition.
4. Choose a key yourself; tentative suggestions never set it automatically. Scale fit uses nearest scale tones with lower ties. Keep pitch exempts deliberate chromatic notes. Overlay compares source and processed notes.
5. Click a source note; Shift or Cmd/Ctrl click toggles additional notes. Drag empty space to lasso (hold a modifier to add); Escape cancels the lasso. Cmd/Ctrl+A selects visible editable roots. Body/edge drags, arrows/Shift arrows and the piano-roll Delete key act on the group as one undo step. A group move/resize that would put any note outside its valid bounds is rejected as a whole. The labeled pitch/onset/duration/velocity inspector, Split and Delete note button edit the primary note. Cmd/Ctrl+Z and Shift+Cmd/Ctrl+Z undo/redo while the editor receives the keys; DAWs may intercept them, so buttons remain available.
6. Choose a straight/triplet grid and strength. Quantization always starts from editable unquantized timing. Half speed doubles output beats/bars/rests; double speed halves them. The effective grid changes with speed. Moving processed notes adds a source delta rather than baking quantization into the source.
7. Audition/Loop uses the rendered clip and internal sine synth. Stop/Escape silences it. Host audition waits for the next bar; a tempo/seek/timing change stops playback. No callbacks means no audio; start host processing. Preview is bounded to 16 voices with a visible stealing warning.

## Creative voices

With an active major/natural-minor key, choose Third/Sixth above/below or Triad per note. Chromatic/locked notes keep melody but omit generated tones with warnings. Triads offer root/first/second inversion and Open (drop-2 lowers the second-highest tone after inversion). The entire chord shifts by octaves to fit the register; it never clamps tones individually. The voiced root can move, and Melody export contains that root. Raw source notes remain available. Mute wins over Solo. Clear mute/solo recovers an accidentally silent selection.

## Export and recall

Wait for MIDI ready, then drag MIDI as a native **copy** to an instrument/MIDI track, or Save MIDI and import it separately. Drag initiation is tested; DAW acceptance is still pending. Type 1 provides named voice tracks; Type 0 merges onto channels. Export All/Melody/Generated respects mute/solo. Disable tempo metadata if your host imports it into the song tempo. Tempo handling, track merging and trailing-rest region length are host-specific and unverified here. The file's EOT retains intended duration.

Save uses the same completed revision as drag. A change during the chooser requires saving again. Cancel/file failure preserves composition; choose a writable destination on error. Drag files survive instance destruction for lazy host reads; marked stale files are cleaned conservatively after seven days when the owner process is absent.

DAW state preserves raw notes, source edits, key/rhythm/speed/voices, capture preferences, levels/monitor, loop, selected group/primary and note-view/zoom. Schema 3 reads older v1/v2 sessions. Source audio stays in memory only: closing the processor/DAW loses that recording, and recall disables Reanalyze. No hidden WAV sidecar is written. Export Type 0/metadata checkboxes are runtime profile options, not part of persisted schema 3. Reset is destructive to this in-memory composition and asks before discarding existing material; saved MIDI remains intact.

## Recovery checklist

| Symptom | Action |
|---|---|
| Meter silent | Check selected L/R, audio-track input/device permission and whether callbacks are running. |
| No reliable notes | Use a single close-mic voice with less room noise; try a shorter clear phrase. Prior accepted composition survives. Vocal tuning remains pending. |
| Input clipping | Reduce interface/microphone gain. Plugin monitoring gain cannot repair clipped input. |
| Waiting/no callbacks | Start host playback or enable track processing; use manual timing when synchronization fields are absent. |
| Partial take | Keep/Analyze actual audio or Discard; avoid tempo/meter/transport changes during capture. |
| No live MIDI | Use the rebuilt plugin, enable Live MIDI, confirm its input meter, select its event output on the destination and enable destination monitoring/record-arm. Host routing varies; Standalone is not a virtual MIDI input. |
| Live MIDI interrupted | The worker fell behind; the stream releases notes rather than replaying stale events. Reduce competing CPU load and toggle Live MIDI off/on. |
| No preview | Clear mute/solo, check audition level/output routing, start callbacks and press Audition again after timing changes. |
| Drag rejected | Save MIDI then import; record exact host/version behavior. |
| Restored voice unavailable | Expected: notes/settings persist, audio does not. Record a new take to re-transcribe. |

For repeatable checks without a microphone use the README's explicit synthetic-state fixture and the development tools in M3–M7 validation reports. See `TESTING.md` before collecting any permissioned vocal dataset or claiming host compatibility.
