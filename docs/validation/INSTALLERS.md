# Development installer validation — 2026-12-06

The user requested Windows, macOS and Linux installers under `release/<system>/`,
versioned from the current plugin. `project(VoiceMidi VERSION 0.1.0)` is the single
version source. Plugin IDs and state schema are unchanged. Packaging is implemented
for all three platforms; only the macOS ARM64 installer has been generated locally.

| Check | Observed result |
|---|---|
| macOS Release configure/build | Pass, existing Xcode/Clang 17 toolchain and pinned JUCE |
| macOS CTest | 11/11 pass, including the new staging/Release guard test |
| macOS ARM64 `.pkg` | Generated in `release/macos/`, with SHA-256 sidecar |
| Actual `.pkg` extraction | Pass; exact app/VST3/AU files, expected system paths, notices, executable modes and version `0.1.0` |
| Extracted bundle signatures | `codesign --verify --deep --strict` passes for Standalone, VST3 and AU; ad-hoc only |
| Package receipt IDs | Stable `dev.flowstate.voicemidi.installer.<component>`, version `0.1.0` |
| Debug package attempt | Rejected with the required Release diagnostic |
| Workflow syntax | YAML parsed; all Bash steps pass `bash -n`; PowerShell/native jobs have not run |
| Windows x64 installer | Not built here; native workflow prepared, pending permission to push/run CI |
| Linux ARM64 build | Failed during `juceaide` compilation from host disk exhaustion; no plugin or installer produced |
| Linux x64 installer | Not built here; native Ubuntu 22.04 workflow prepared |
| Global install/DAW/device workflow | Not run on this machine; no global plugin installation was performed |
| Distribution signing/notarization | Not performed; no certificates/accounts or product license selected |

## Implementation

`cmake/Packaging.cmake` installs only named product components, includes docs and
third-party texts, and configures CPack NSIS/productbuild/DEB/STGZ. Windows uses a
stable version-independent registry key for upgrade discovery, Program Files for
the app and Common Files/VST3 for the plugin. MSVC runtime linkage is static; this
requires native Windows validation. macOS installs into Applications and standard
system plugin paths. Linux packages use `/usr` for Debian, or a user-selected prefix
for the self-extracting archive. Linux explicitly selects named components to avoid
including JUCE SDK install rules in monolithic packages.

`cmake --build <Release build> --config Release --target installers` builds enabled
formats, runs CPack, and copies final packages plus checksums into `release/windows`,
`release/macos` or `release/linux`. Work directories remain inside ignored builds.
Package filenames include the version and actual configured architecture; successive
plugin versions therefore have distinct filenames. Generated installers are ignored
by Git. The native workflow uploads them as Actions artifacts, without publishing a
GitHub Release. No remote branch or workflow was created in this local validation.

`Tests/Integration/PackagingTests.py` stages components into a temporary root and
compares source/staged bundles byte for byte, checks required notices/version metadata
and rejects a Debug packaging configuration. `Tools/verify_installers.py` independently
expands the actual `.pkg`, `.deb` or `.sh` and verifies versions, payload paths,
checksums and executable permissions. On macOS it also checks bundle versions and
strict signatures. Linux inspection checks Debian architecture/dependencies. The
Windows workflow installs/reinstalls/uninstalls on a disposable hosted runner and
compares installed app/plugin hashes. Those Windows/Linux checks are implementation,
not passing evidence until actually run.

## Local reproduction

```sh
export PATH="$PWD/.tools/cmake-wheel/cmake/data/bin:$PATH"
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DVOICE_MIDI_ENABLE_AU=ON
cmake --build build-release --config Release --parallel 4
ctest --test-dir build-release -C Release --output-on-failure
cmake --build build-release --config Release --target installers
python3 Tools/verify_installers.py --build-dir build-release --release-dir release/macos
```

The first packaging attempts exposed an unevaluated nested JUCE artifact expression
and CPack's source-package variable overriding the local package filename. Both were
corrected before successful generation. Receipt IDs were then set explicitly to avoid
spaces from CPack's vendor-derived default. No changes to audio processing were needed.

## Linux attempt and cleanup

An existing, originally stopped Colima VM was started. Its only preconfigured host
share did not include this repository, so a task-specific container received a source
archive instead of changing VM mounts. Official Ubuntu 22.04 was resolved to immutable
digest `sha256:b000e69a50ff940390233025e7a337fb8469b509e2334fa4d018ac30f3e18cdb`.
Installed container build tools included GCC 11.4.0, CMake 3.31.6, ALSA/X11/font/OpenGL
development libraries, `dpkg-dev` and Xvfb. JUCE tool compilation reached 93% before
an input/output error; the host disk was observed at 118 MiB free. This is unavailable
build evidence, not a source compatibility pass or failure.

The source archive and task-owned CPack staging were removed. After restarting the VM
to recover Docker metadata access, only the task container and newly pulled Ubuntu
image were removed; filesystem discard reclaimed their freed blocks. Existing images
were preserved. The VM was returned to its original stopped state and the original
Docker Desktop endpoint restored. The build error excerpt is preserved alongside the
passing macOS CTest XML under `measurements/`.

## Manual path and next smallest slice

See `release/README.md` for installation, upgrade, removal and platform-specific paths.
Before installation, close DAWs and the Standalone. On a test machine, install, rescan,
open the Standalone and load the plugin in a real host, capture/audition/export, save
and reopen a project, then remove the product and confirm only its files disappear.
These real-host checks remain open. Next: run the prepared native Windows/Linux CI,
fix any observed failures, and download successful installers into their matching
local release directories. Developer ID/Authenticode signing and public release
licensing remain separate work.

Primary packaging references: [CPack NSIS](https://cmake.org/cmake/help/v3.31/cpack_gen/nsis.html),
[CPack DEB](https://cmake.org/cmake/help/v3.31/cpack_gen/deb.html),
[CPack productbuild](https://cmake.org/cmake/help/v3.31/cpack_gen/productbuild.html),
and [CPack component installation implementation](https://github.com/Kitware/CMake/blob/v3.31.6/Source/CPack/cmCPackGenerator.cxx).
