# UI and user experience

## Principle and layout

One window, one obvious progression: **Capture → Shape → Export**. Plain native interface, preferred 1,000×680 logical pixels, minimum 800×620 with scrollable secondary controls. JUCE's host-provided scale factor supports 100/125/150/200%; no separate persisted global scaling control is implemented. Piano-roll horizontal zoom is independent. Keep Record/Stop and Export visible when resizing. Component integration checks minimum-size primary-action geometry at those factors; native DPI and screen-reader validation remain pending.

```text
[Voice-to-MIDI]                 [Host / Manual] [120 BPM] [4/4] [4 bars]
[Input L ▾] [level meter] [Monitor Off]     [Record / Stop] [take status]
----------------------------------------------------------------------
[Source / Processed / Overlay]      [waveform / confidence summary]
[piano roll: notes, rests, bars, selection, zoom, playback cursor]
----------------------------------------------------------------------
Key [Choose ▾]  Suggestions [C major] [A minor] [G major] [Ambiguous]
Scale fit [Off/On]    Grid [1/16 ▾] [Triplet] Strength [50%]
Speed [½× | 1× | 2×]   Creative [Melody | Harmony | Triad] (M6)
[Audition] [Loop] [Preview level]     [Undo] [Redo] [Reset]
                                      [Drag MIDI] [Save MIDI…]
```

No choice of cloud provider, model, algorithm name or internal worker setting belongs in the primary flow. Advanced analysis controls can expose pitch range and sensitivity with musical explanations after the basics work.

## First-use workflow

1. In a DAW, insert on an audio track receiving the microphone and enable the track's input monitoring. Routing help and the Monitor tooltip distinguish the host's live-input routing from the plugin's listening switch; Cubase uses the track's speaker-shaped Monitor button. In Standalone, offer device/input selection and native microphone permission guidance. Input help explains that mono uses L even with stereo output.
2. Meter responds before recording. Missing input: “No input signal. Check this track's input and monitoring settings.” Record remains possible if callbacks exist, but warn after a silent take.
3. Use host BPM/meter when complete and supported. Otherwise display “Host timing unavailable — use manual tempo” with the fallback values visibly editable. Never conceal fallback behind a host icon.
   The timing row displays actual read-only host BPM/meter in Host next bar mode; disabled Manual controls retain their fallback values. Choose Manual to edit/use those values. Stopped/missing timing never claims readiness. Suspended callbacks label retained numbers Last observed host.
4. Choose bars. Host mode Record becomes “Waiting for next bar”; show the bar countdown without claiming control of the DAW transport. If stopped, show “Start your DAW to begin.” Manual mode offers one-bar count-in or immediate start.
5. During capture show recorded/target bars, level and Stop. Disable capture-config changes until this take ends. Do not disable Stop while analyzing or finalizing; make it Cancel when appropriate.
6. On success show “Analyzing…” with Cancel, then a note preview. Do not auto-choose a scale key. Show tentative suggestions that the user can audition/select.
7. Choose key, toggle scale fit, change rhythm strength, correct a few notes and audition. Half/double speed updates the displayed clip bars immediately.
8. Drag MIDI onto an instrument/MIDI track or choose Save MIDI. Display the exported revision/voice choice, not a path to the internal temporary directory.

## Piano roll and editing

Grid shows quarter-note musical time, bar numbers and the selected effective grid. MIDI note numbers are available in the inspector; allow user octave-label convention later. Source notes appear as a subdued overlay, rendered notes as solid blocks. Uncertain notes always use a contrasting dashed outline; wide notes also show `[?]`. Hover details identify pitch, source/voice and confidence score even on minimum-width notes. The tooltip window belongs to the editor and follows host scaling; new snapshots clear old details.

Dense rolls paint visible software RGB tiles of at most 1024×1024 pixels before native composition. This bounds each raster allocation independently of the full scrollable 800% zoom surface and avoids retaining thousands of native per-note drawing objects. Clips with at most 64 combined source/rendered notes use native drawing directly, avoiding repeated image allocation/compositor copies for ordinary 4–16-note phrases. Adjacent tiles overlap to avoid fractional-scale seams. Painting, image allocation and reclamation stay on the message thread. Native component checks cover the existing uncertainty pattern plus dense fractional-scale boundaries and a partially clipped viewport.

Click selects a source note; Shift or Cmd/Ctrl click toggles notes. Drag empty space to lasso, with a modifier to add to the existing selection. Shrinking a lasso updates the selection from its original baseline; Escape restores that baseline. Cmd/Ctrl+A selects editable roots in the visible source/processed view. Drag a selected body to move the group, or its right edge to resize selected durations by the same delta. Each command/drag is one undo step, and an invalid boundary/pitch/duration rejects the whole group. Generated voices cannot be dragged directly.

Arrows nudge selected source notes by semitone/grid, Shift+arrows use finer time steps, and Delete removes the group. Cmd/Ctrl+Z undoes and Shift+Cmd/Ctrl+Z redoes. The inspector, its Delete note button and Split operate on the primary selected source note; Split uses its source midpoint while stopped or the preview playhead while auditioning. Primary/group selection survives editor closure and state recall. An incoming composition/settings snapshot cancels an in-flight drag so old coordinates cannot modify a new take or playback-rate mapping. Escape cancels an edit/drag/lasso or audition; it never closes the whole plugin unexpectedly.

Edits target source notes as described in `MIDI_ENGINE.md`. Show a “Keep pitch” lock for deliberate chromatic notes. Generated notes are visually distinct and read-only in v1; select their source root to change them. Velocity is editable in a compact inspector; a separate velocity lane can wait.

The keyboard note selector includes `[?] Uncertain` and the diagnostic score for notes below the same 0.9 display threshold, so uncertainty does not require hovering. This is a diagnostic score, not a calibrated probability. Stop/Audition accessibility titles follow their current Cancel analysis/Stop audition action text.

Space can start/stop internal audition only while the plugin keyboard focus is active and host conventions permit. Provide clickable controls and documented alternate shortcuts because DAWs may intercept keys. Do not promise host shortcut behavior without testing.

## Creative controls (M6)

Melody mode hides unrelated chord controls. Harmony exposes Third/Sixth and Above/Below. Triad mode exposes Root/First/Second inversion, Close/Open (drop-2), register and per-voice mute/solo. Tooltip: “Open lowers the second-highest tone of the selected inversion by an octave.” Export selector: All / Melody / Generated. Do not imply that a chord progression was inferred from a melody.

## State and error copy

| State | User-facing message / recovery |
|---|---|
| Armed, host stopped | “Start playback in your DAW; recording begins at the next bar.” Cancel available. |
| Callbacks suspended | “This host is not sending audio. Start playback or enable track processing.” |
| Partial take | “Recording stopped early. Keep and analyze this take, or discard it.” Previous accepted result remains available. |
| Tempo/loop/seek change | “The song position or tempo changed. This take ended early.” Explain constant-tempo capture. |
| Empty result | “No reliable notes found. Sing one note at a time, move closer to the mic, or adjust the pitch range.” |
| Clipping | “Input is clipping. Lower the microphone/interface gain.” |
| Ambiguous key | “Several keys fit. Choose the one that matches your song.” |
| New notes not exported yet | “Preparing MIDI…” Disable Drag until the current revision is ready. |
| Drag rejected | “Use Save MIDI, then import the file into your DAW.” |
| Restored session | “Notes restored. Original voice audio is not saved in the project.” Re-transcribe disabled. |
| Capacity exceeded | “This take or note set exceeds the limit. Try fewer bars.” Preserve previous result. |

Keep errors close to the affected controls, with one useful action. Never show internal exceptions or raw stack traces to users. Error logging, when enabled for development, excludes audio and full private file paths.

## Audio monitoring and safety

Input Monitor defaults Off. Label it separately from Audition. Monitoring gain is smoothed and bounded; preview has its own gain, default −12 dBFS headroom, short envelopes and final safety limiting. Recommend headphones when enabling microphone monitoring. Do not assume the plugin can mute the DAW's independent monitoring path.

## Accessibility and destructive actions

All controls need accessible names, state/value descriptions, visible keyboard focus and usable contrast. Do not use color alone for uncertainty or mute/solo. Allow keyboard numerical entry for tempo, note pitch, onset, duration and velocity. Group a drag into one undo step.

Retake preserves the previous accepted take until a new take is accepted. Reset explicitly clears the composition and retained audio after confirmation; saved MIDI files remain. Confirm only when an action would irreversibly discard unsaved source audio/edits; ordinary setting changes are undoable. Closing the editor keeps processor state; closing the DAW project drops raw audio under the persistence policy. Explain that policy in the recording help and restored-session banner.

## Live MIDI extension

A persistent header toggle **Live MIDI** enables raw monophonic host output without pressing Record. It has a descriptive accessible title/tooltip, remains visible at minimum width and is polled from processor state. The status explains destination routing, channel 1 and detection delay, or reports processing overload. The audio input meter and Monitor retain their roles. Stop/Escape disable live output as well as stopping audition. Captured-clip controls do not transform the live stream; no live notes are drawn as captured material. See the direct-recording path in `docs/USER_GUIDE.md`. Project restore leaves the toggle Off.
