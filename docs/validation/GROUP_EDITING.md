# Piano-roll group editing and state compatibility

Date: 2026-12-03. Follow-up to M3/M5, preserving the broader selection behavior in the UI specification.

## Implemented behavior

Shift or Cmd/Ctrl click toggles source-note selection. A drag on empty space lassos visible editable roots; a modifier adds to the original group. The selection is rebuilt from the initial group and current rectangle so shrinking a lasso removes notes again. Escape restores the pre-lasso selection. Cmd/Ctrl+A selects editable roots in the current view.

Dragging a selected body moves all selected source notes by the same time/pitch delta; dragging its right edge applies a uniform duration delta. Arrow/Shift-arrow nudges and piano-roll Delete act on the group. Numeric inspector, Split and the Delete note button retain an explicit primary-note target. Generated notes remain directly non-draggable. Source/processed edit mapping preserves unquantized data and inverts playback rate; drag-to-beat arithmetic now promotes pixels to double before division.

Core group commands validate every ID and resulting bound before mutating anything. Duplicate/missing IDs, illegal MIDI pitch, nonpositive duration or out-of-clip time rejects the entire command. Sorting happens once for a group move; one group gesture is one undo command. Raw transcription/audio is preserved. A changed source/settings snapshot cancels an active gesture so stale coordinates and reused note IDs cannot modify a new take or speed mapping.

## Recall and untrusted state

Schema 3 appends a bounded sorted/unique source-ID selection after the unchanged v2 prefix and keeps the existing primary field. V1/V2 files migrate their primary to a one-note group; both actual synthetic compatibility fixtures are checked in. Plugin/manufacturer/parameter identity is unchanged. Selected IDs must exist in source edits and include the primary. A persisted explicit empty group cannot have a nonzero primary. Deletion prunes selected IDs and chooses a remaining primary when appropriate.

## Observed validation

- Core tests cover group move/resize at half/normal/double rate, atomic rejection, source preservation, group Delete/Undo and canonical group-state recall.
- State tests reject duplicate/missing IDs, primary outside selection, oversized count before allocation and valid-checksum malformed selections; v1/v2 migration remains valid.
- Native-session component tests send actual JUCE MouseEvents/KeyPresses and check resulting musical data: modifier add/remove, shrinking/additive lasso, group move/resize, one-command undo, Select All/Delete, Escape restore, a reopened roll recalling all selected notes, generated-voice drag rejection, and cancellation on replacement take/speed change. This is component integration, not an OS input/DAW shortcut test. [Result](measurements/2026-12-03-group-editor-tests.json).
- Debug/Release CTest suites pass 9/9; UBSan 8/8; CLT 21 ASan/UBSan 8/8. [Release](measurements/2026-12-03-group-release-tests.txt), [Debug](measurements/2026-12-03-group-debug-tests.txt), [UBSan](measurements/2026-12-03-group-ubsan-tests.txt), [ASan/UBSan](measurements/2026-12-03-asan-clt21-tests.txt).
- Independent pluginval 1.0.2 level-5 VST3 check including GUI/state/automation returns exit 0 for the group/state-version update. [Log](measurements/2026-12-03-group-pluginval-vst3.txt).
- Maximum memory scenario at this stage includes 4,096 selected IDs in addition to 4,096 edits/64 undo commands, two capture slots and active 96-second/96 kHz analysis. Headless peak **135,988,736 bytes / 129.689 MiB**, below the 192 MiB target in that measured scope. [Result](measurements/2026-12-03-memory-group.json). Later native-editor measurements and related memory fixes are recorded separately; full DAW memory remains unmeasured.

The same native editor test now checks a three-pixel-wide uncertain note: its raster changes through a contrasting dashed outline even when text cannot fit, and hover details identify the uncertain pitch/score. An editor-owned tooltip window also makes control tooltips available at the host's scale. Tooltips clear when the underlying snapshot changes, avoiding stale take details. This closes the narrow-note uncertainty cue gap without claiming a full screen-reader/DAW accessibility audit.

The timeline now renders bar:quarter-note labels and visible selected-grid subdivisions, including triplets. Processed timing scales the effective grid with rate; bar length uses frozen source meter rather than next-take preferences. Dense minor lines and labels thin adaptively until zoom provides room. Component tooltip/raster checks cover these distinctions. A retake after audio-free recall now shows Recording/Analyzing progress instead of the idle restored-audio banner; the test stops/discards that synthetic partial take and confirms the prior composition survives.

Manual path: load the README's synthetic note fixture, choose Source view, Shift-click two notes or lasso them, move/resize, Undo once, try an invalid boundary move, then Cmd/Ctrl+A/Delete/Undo. Switch speed and verify source/processed timing; close/reopen the editor or recall saved state and confirm the group remains selected. Real DAW keyboard interception, accessibility and vocal validation remain pending.

Subsequent shared-history storage retains the same 64-command behavior while sharing unchanged immutable 64-note chunks and group-selection arrays. Current core tests compare full serialized session results through 64 Undo/Redo steps across chunk boundaries, deletion, branching and clear. Debug/Release now pass 10/10 including the offline scorer; combined ASan/UBSan and separate ThreadSanitizer pass 9/9 core/tool suites. See [current sanitizer evidence](SANITIZERS.md) and [current native workflow result](measurements/2026-12-03-editor-history-workflow.json). Schema and stable parameter/plugin IDs are unchanged.
