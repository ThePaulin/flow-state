# Native accessibility bridge — 2026-12-03

This is a macOS Cocoa integration check of the task's own editor, not a complete VoiceOver, keyboard, high-contrast or native-DPI certification.

## Observed behavior and fixes

The native test traverses the actual NSView accessibility tree and verifies primary controls are reachable with button roles, expected names, enabled states and nonempty native frames. The C++ handler's existence alone is not the acceptance evidence. The test uses the pinned JUCE native handle only to identify the corresponding object in the Cocoa-advertised tree.

A regression reproduced stale action names: the visible Audition button changed to Stop audition while its native accessibility title stayed Audition. [Pre-fix failure](measurements/2026-12-03-native-action-name-failure.txt). The editor now updates Stop/Audition titles when their text changes, including Cancel analysis and Stop audition. The post-fix native tree/action test passes through the actual audition workflow.

Uncertain source notes now include `[?] Uncertain (score …)` in the note selector. A generated-note state with score 0.60 is restored, displayed in a real native test window, queried through Cocoa's actual accessibility value, then cleared before the capture workflow. Its value contains both Uncertain and 0.60. This gives keyboard/assistive users the diagnostic information without hovering; it does not calibrate that score as a probability. Source audio is not used by this fixture.

The complete component workflow, native tree/actions and uncertainty value pass: [result](measurements/2026-12-03-native-accessibility-editor.json). The same result explicitly reports **`native_keyboard_focus: false`, `native_focus_status: desktop_locked`**. It does not turn unavailable focus into a pass.

## Environment limitation

Bare and document-window fixtures could not acquire OS keyboard focus. A read-only CoreGraphics session query found the console logged in with **screen locked**: [timestamped observation](measurements/2026-12-03-graphical-session.json). The user has been asked whether to unlock or keep focus pending. No unlock, password entry, VoiceOver/accessibility setting change, keyboard injection, other-app inspection or microphone access was attempted.

On an unlocked desktop the harness requests normal app/window activation asynchronously, then checks C++ keyboard focus reaches the Cocoa focused element, traversal skips disabled primary actions, and Cocoa focus returns to the intended component. Those branches remain unvalidated here. Other native controls, screen-reader reading order/announcements, focus outlines, high contrast and all OS/host DPI combinations still need their manual pass.

## Reproduce

Build the Release `VoiceMidiEditorTests` target and run `build-release/VoiceMidiEditorTests` in a native graphical login session. It creates normal document-window fixtures and generated input, without an audio device. A locked desktop is recorded as unavailable for physical focus while native tree/value/action checks continue. Unlock the desktop and rerun to attempt the physical-focus branch; inspect the JSON rather than treating exit 0 as proof that every optional native check ran.

For the remaining manual pass, verify Tab/Shift-Tab and keyboard numerical entry at 100/125/150/200% host scales, readable focus in high contrast, uncertainty announced from the selector, and Stop audition/Cancel analysis names while those actions are active. Repeat in each real DAW because host shortcut interception is separate from this own-window Cocoa check.

## Unlocked-desktop follow-up — 2026-12-04

After the goal resumed, the console was logged in and no lock flag was reported. The existing native workflow was rebuilt and rerun without changing the product. It exits 0 and now reports **`native_keyboard_focus: true`, `native_focus_status: passed`**: [new result](measurements/2026-12-04-native-accessibility-editor.json).

This executes the previously unavailable branch with a key native window: programmatic keyboard focus on Record is exposed as the Cocoa focused element, JUCE focus traversal skips disabled primary actions to Reset, and Cocoa focus assignment returns to Record. Tree/action names, uncertainty value, capture with the editor closed, editing, audition and state recall also pass. This does not validate physical Tab key delivery, VoiceOver announcements, high-contrast appearance, every OS/host DPI combination or DAW shortcut interception. Those parts of the accessibility gate remain open.
