# Local development guide

This build is a local monophonic composition prototype. Vocal accuracy and real DAW compatibility remain under validation. It needs no account, API key, model download or runtime internet.

## Start and route

Build using the README. Open the Standalone app, then Options → Audio/MIDI Settings to choose an available input/output device. macOS may request microphone permission. Monitor defaults Off; the input meter and capture still work. Use headphones and conservative input/output gain before enabling Monitor. No private vocal take has been made or committed by the agent.

For a DAW that can load the local VST3/AU artifact, insert this **audio effect** on an audio track receiving your microphone. Enable that track's input/processing according to the host. The plugin reads the track bus and does not independently open a microphone. Its audition emits audio, not live MIDI; export a file to an instrument/MIDI track. No global plugin folder is populated automatically. AU builds are opt-in and Logic Pro remains untested.

## Capture, shape and listen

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
| No preview | Clear mute/solo, check audition level/output routing, start callbacks and press Audition again after timing changes. |
| Drag rejected | Save MIDI then import; record exact host/version behavior. |
| Restored voice unavailable | Expected: notes/settings persist, audio does not. Record a new take to re-transcribe. |

For repeatable checks without a microphone use the README's explicit synthetic-state fixture and the development tools in M3–M7 validation reports. See `TESTING.md` before collecting any permissioned vocal dataset or claiming host compatibility.
