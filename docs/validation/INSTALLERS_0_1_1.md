# Development installers 0.1.1 — 2026-12-07

The rebuilt **0.1.1** installers contain the Live MIDI extension and mono-input/stereo-output routing fix. Version metadata comes solely from `project(VoiceMidi VERSION 0.1.1)`; plugin IDs, existing parameter IDs/order and state schema are unchanged. Older 0.1.0 installers remain available under their original filenames.

All packages were built from source **3342e08f4da234579c8b767e7af8bf387c56d786** on the existing pinned native workflow: [successful run 47896295865](https://github.com/ThePaulin/flow-state/actions/runs/47896295865). The release source was pushed to `main` before CI; the subsequent artifact commit changes packages and evidence/docs only, using `[skip ci]` to avoid rebuilding identical plugin sources.

| Platform | Committed packages | Observed validation |
|---|---|---|
| Windows x64 / Server 2022 | `release/windows/Voice-to-MIDI-0.1.1-windows-x64.exe` | 12/12 Release tests; silent install, reinstall and uninstall; exact installed app/plugin hashes; no dynamic MSVC runtime imports |
| macOS ARM64 / macOS 15, Xcode 26.3 | `release/macos/Voice-to-MIDI-0.1.1-macos-arm64.pkg` | 12/12 Release tests; actual package extraction; expected component receipts, paths, version and executable permissions; exact app/VST3/AU payloads and strict bundle signatures |
| Linux x64 / Ubuntu 22.04 | `release/linux/Voice-to-MIDI-0.1.1-linux-x64.deb` and `.sh` | 12/12 Release tests under Xvfb; actual archive payload/version/dependency/permission checks; Debian install/removal and byte-identical installed app/plugin |

Every installer has a neighboring SHA-256 sidecar. After downloading the six workflow artifacts (packages plus evidence for each platform), local collection independently checked each package's checksum, version/architecture metadata, exact source commit and zero-failure/zero-skipped 12-test XML before retaining the files. The Linux `.sh` retains executable mode in Git. Text evidence and checksum sidecars are normalized to LF line endings; installer bytes are unchanged. No local system-wide installation or audio-device access was performed.

## Retained evidence

- [Package sizes, hashes, source and test counts](measurements/2026-12-07-installer-0.1.1-native-results.json)
- [Native job/step conclusions and artifact provenance](measurements/2026-12-07-installer-0.1.1-workflow.json)
- Test XML: [Windows](measurements/2026-12-07-installer-0.1.1-windows-tests.xml), [macOS](measurements/2026-12-07-installer-0.1.1-macos-tests.xml), [Linux](measurements/2026-12-07-installer-0.1.1-linux-tests.xml)
- Runner/tool/source records: [Windows](measurements/2026-12-07-installer-0.1.1-windows-environment.txt), [macOS](measurements/2026-12-07-installer-0.1.1-macos-environment.txt), [Linux](measurements/2026-12-07-installer-0.1.1-linux-environment.txt)
- Installed Windows [PE runtime-import inspection](measurements/2026-12-07-installer-0.1.1-windows-imports.txt)
- Native package-version metadata for each platform is alongside these files with the `2026-12-07-installer-0.1.1-<platform>-installer-version.json` names.

The 12 suites include causal Live MIDI synthetic behavior at four rates, processor event/channel/offset and lifecycle/overload checks, offline DSP, state/transform/MIDI round trips, independent Python parsing/scoring and packaging staging/Release rejection. These are synthetic implementation checks, not a permissioned vocal benchmark. The workflow's checked-in inspection/lifecycle steps define the package checks; their successful job conclusions are preserved in the workflow receipt.

## Try the release

Use the [install/update/remove instructions](../../release/README.md). Close hosts and the Standalone before updating, install the matching 0.1.1 package and rescan/reload the plugin in your DAW. Follow [Live MIDI routing](../USER_GUIDE.md#live-midi-directly-to-an-instrument-track): enable source audio monitoring, enable Live MIDI, select this instance's event output as another instrument/MIDI track's input, then arm and record that destination track. Confirm the recorded notes/rests, Stop/bypass behavior and project reload in the actual host.

The next smallest acceptance slice remains the user's Cubase 15/Windows track-assignment/direct-recording check with this installer. Packaging success does not establish a supported DAW/device matrix. No Windows ARM64, macOS Intel/universal or Linux ARM64 package is claimed. Packages remain unsigned development builds; macOS bundles use ad-hoc signatures, with no Developer ID/notarization or new strict Apple auval run. No GitHub Release, installer signing or commercial licensing decision was added.
