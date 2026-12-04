# Strict Apple AU validation

Date: 2026-12-03. macOS 26.6.1 (25G76), Apple Silicon, built Release component version 0.1.0.

## Bundle validity and discovery

The initial `auval` attempt could not find the temporary symlinked component. A separate signature check also found that the Makefile-linked AU bundle had a stale ad-hoc signature that did not seal its generated resources. `CMakeLists.txt` now ad-hoc signs the complete local Standalone/AU bundles after linking, controlled by `VOICE_MIDI_ADHOC_SIGN_LOCAL_BUNDLES` (disable when using managed distribution signing). `codesign --verify --verbose=2` reports both valid on disk and satisfying their designated requirements. This uses no signing certificate/account, Developer ID, notarization or distribution approval.

A valid symlink was still not discovered by the AU registry after a bounded 20-second poll. A subsequent **physical bundle copy** with a unique task-owned filename in the previously empty user component directory was discovered. Registry output identified `aufx Vtmi Flst`, Flow State Development: Voice-to-MIDI, and that temporary copy's path. This distinguishes observed discovery behavior from the separate signature correction; it does not prove the original discovery failure was caused by signing alone.

Only the new validation entry was created. After validation its contents were compared against the task's recorded copy fingerprint and the unchanged copy was removed. The user component folder was then confirmed empty again. Existing plugins were never overwritten; no audio component registrar was killed, cache deleted, system plugin folder changed or microphone opened.

## Observed result

Command executed against the discovered component:

```sh
/usr/bin/auval -strict -v aufx Vtmi Flst
```

Apple AU Validation Tool **1.10.0** returned **exit 0 / AU VALIDATION SUCCEEDED**. The [complete output](measurements/2026-12-03-auval-strict.txt) records property/parameter/state, format/layout, render, maximum-frame, parameter scheduling/ramping and MIDI checks. No warning/error/failure lines were reported in the successful run. This is format conformance evidence, not Logic Pro routing, singing quality, MIDI import, DAW project recall or native editor accessibility validation.

To reproduce, build the AU, verify its complete bundle signature, and explicitly copy it to a host-visible user component directory under a unique name without replacing an existing component. Wait until `auval -l` reports that exact component path, then run the command above. Remove only the verified task-owned validation copy afterward. Build-time global auto-copy remains disabled. The project-owned local wrapper probe still provides process-local AU loading without any installation.

The group/state-3, uncertainty/tooltip, timeline and retake-status run is retained in its [binary hash receipt](measurements/2026-12-03-auval-artifact.json) and [historical artifact manifest](measurements/2026-12-03-group-artifacts.json).

The subsequent host-timing, tiled-rendering and shared-undo-history run is retained in its [receipt](measurements/2026-12-03-editor-history-auval-artifact.json) and [historical artifact manifest](measurements/2026-12-03-tiled-editor-artifacts.json).

The final dynamic-accessibility/keyboard-uncertainty build also passes strict AU validation with the same unique-copy discovery and unchanged-copy cleanup procedure. Its [current AU receipt](measurements/2026-12-03-accessible-ui-auval-artifact.json) matches the [current artifact manifest](measurements/2026-12-03-current-artifacts.json); [validator output](measurements/2026-12-03-accessible-ui-auval.txt) reports success. All three current bundles pass signature verification. No broader host/version support is inferred.
