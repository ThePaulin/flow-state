# Development installers

Installer versions come from `project(VoiceMidi VERSION ...)` in `CMakeLists.txt`,
the same version used by the plugin. Current version: **0.1.1**. No separate
installer version is maintained. Filenames also identify the OS and architecture.
Each generated installer has a neighboring SHA-256 checksum file.

| Directory | Installer | Contents |
|---|---|---|
| `windows/` | `Voice-to-MIDI-<version>-windows-x64.exe` | VST3, Standalone, uninstaller, guide/notices |
| `macos/` | `Voice-to-MIDI-<version>-macos-<arch>.pkg` | VST3, Standalone, optional AU, guide/notices |
| `linux/` | `Voice-to-MIDI-<version>-linux-<arch>.deb` and `.sh` | VST3, Standalone, desktop entry, guide/notices |

Version 0.1.1 includes Live MIDI output and the mono-input/stereo-output routing fix.
Older 0.1.0 packages remain available by their versioned filenames.
Verified binaries/checksums are committed in these directories with versioned names.
Windows and Linux binaries must be built on native runners.
The `Installers` Actions workflow builds/tests all three platforms and uploads the
matching `release/<system>/` files as artifacts; it does not publish a GitHub Release.
Download each artifact into its matching local directory. Actual validation status
is recorded in `docs/validation/INSTALLERS.md`; the current 0.1.1 results are in
[`docs/validation/INSTALLERS_0_1_1.md`](../docs/validation/INSTALLERS_0_1_1.md).

These packages remain unsigned development artifacts. macOS app/plugin bundles use
local ad-hoc signatures, not Developer ID/notarization. No supported host matrix,
commercial license or external release approval is implied by packaging.

## Build

Configure and build on the target OS, run tests, then build the `installers` target.
Use the same build directory throughout:

```sh
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build-release --config Release --parallel 2
ctest --test-dir build-release -C Release --output-on-failure
cmake --build build-release --config Release --target installers
```

On macOS add `-DVOICE_MIDI_ENABLE_AU=ON` to include AU. Native architecture is the
default; use `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"` only when intentionally
building/testing both architectures. On Windows configure with Visual Studio 2022
and `-A x64`; NSIS 3.03+ must be on PATH. The MSVC runtime is linked statically into
the Standalone and VST3 so the plugin does not depend on DLLs installed beside a
different executable. Linux needs JUCE's ALSA/X11/font/OpenGL development libraries
plus `dpkg-dev` for `.deb` dependency discovery (see the workflow for the package
list). `.deb` is for Debian/Ubuntu; the `.sh` needs compatible system libraries and
is not a promise of compatibility with every Linux distribution.

Packaging rejects non-Release configurations. Only application/plugin artifacts
and documentation are included, never tests, private takes or build intermediates.
Changing the plugin version changes the next installer filenames and metadata.

## Install, update and remove

Close the Standalone and DAWs first. Save DAW projects/MIDI before upgrading.

- **Windows:** run the `.exe`. The Standalone/guide/uninstaller go under
  `C:\Program Files\Voice-to-MIDI`; VST3 goes under
  `C:\Program Files\Common Files\VST3`. Use Apps & features or the installed
  uninstaller to remove it. The installer offers to remove the previous version
  before upgrading. No user projects or saved MIDI are included in removal.
- **macOS:** open the `.pkg`. It installs `/Applications/Voice-to-MIDI.app`,
  `/Library/Audio/Plug-Ins/VST3/Voice-to-MIDI.vst3`, optional
  `/Library/Audio/Plug-Ins/Components/Voice-to-MIDI.component`, and the guide/notices
  under `/Library/Application Support/Voice-to-MIDI`. Administrator authorization
  is required. A later package replaces the same product paths. For removal, delete
  only these product paths after closing audio hosts; there is no macOS uninstaller.
  macOS may block an unsigned/unnotarized download. Review it before using the
  system's explicit open/approval mechanism; do not disable system security.
- **Linux (Debian/Ubuntu):** `sudo apt install ./Voice-to-MIDI-<version>-linux-<arch>.deb`.
  This resolves the measured shared-library dependencies and installs the app in
  `/usr/bin`, VST3 in `/usr/lib/vst3`, and docs in `/usr/share/doc/voice-to-midi`.
  Remove with `sudo apt remove voice-to-midi`.
- **Linux (user-local):** create `$HOME/.local`, then run
  `sh Voice-to-MIDI-<version>-linux-<arch>.sh --prefix="$HOME/.local" --exclude-subdir --skip-license`.
  `--skip-license` skips the development notice, not a newly granted product license.
  Ensure `$HOME/.local/bin` is on PATH and your host scans `$HOME/.local/lib/vst3`.
  Remove the installed `bin/Voice-to-MIDI`, `lib/vst3/Voice-to-MIDI.vst3`,
  `share/applications/voice-to-midi.desktop` and `share/doc/voice-to-midi` paths.

After installation, rescan plugins in the host and try the synthetic demo workflow
in the repository README. Capture, audition, MIDI import and project recall in a
real DAW still require the host-specific acceptance checks.
