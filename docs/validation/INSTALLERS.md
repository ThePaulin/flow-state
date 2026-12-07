# Development installer validation — 2026-12-07

**Current release: 0.1.1.** Updated Windows x64, macOS ARM64 and Linux x64
installers, including Live MIDI, pass 12/12 suites on each native runner. See the
[0.1.1 release validation](INSTALLERS_0_1_1.md). The remainder of this report
preserves the original 0.1.0 packaging implementation and historical evidence.

The user requested Windows, macOS and Linux installers under `release/<system>/`,
versioned from the current plugin. `project(VoiceMidi VERSION 0.1.0)` is the single
version source. Plugin IDs and state schema are unchanged. Packaging is implemented
for all three platforms. The committed macOS ARM64, Windows x64 and Linux x64
installers come from [successful native run 47799452153](https://github.com/ThePaulin/flow-state/actions/runs/47799452153),
source `200d30beee92d503fd357be22ab683580a90ac86`. All three jobs pass 11/11
suites and their platform-specific package checks. All downloaded hashes were
rechecked locally before retaining the binaries and checksums in `release/`.

| Check | Observed result |
|---|---|
| macOS Release configure/build | Pass, existing Xcode/Clang 17 toolchain and pinned JUCE |
| macOS CTest | 11/11 pass, including the new staging/Release guard test |
| macOS native CI | 11/11 pass on macOS 15 ARM64 with Xcode 26.3; actual `.pkg` extraction and all strict bundle signatures pass |
| macOS ARM64 `.pkg` | Generated in `release/macos/`, with SHA-256 sidecar |
| Actual `.pkg` extraction | Pass; exact app/VST3/AU files, expected system paths, notices, executable modes and version `0.1.0` |
| Extracted bundle signatures | `codesign --verify --deep --strict` passes for Standalone, VST3 and AU; ad-hoc only |
| Package receipt IDs | Stable `dev.flowstate.voicemidi.installer.<component>`, version `0.1.0` |
| Debug package attempt | Rejected with the required Release diagnostic |
| Workflow syntax | YAML/Bash syntax checks pass; native Windows/Linux jobs execute successfully |
| Windows x64 installer | Generated; 11/11 suites, silent install/reinstall/uninstall and installed binary hash checks pass |
| Windows runtime dependencies | `dumpbin /DEPENDENTS` finds no dynamic MSVC runtime imports in the installed Standalone or VST3 |
| Linux ARM64 build | Failed during `juceaide` compilation from host disk exhaustion; no plugin or installer produced |
| Linux x64 installer | `.deb` and `.sh` generated; 11/11 suites, exact archive payload checks, Debian install/removal and installed binary comparisons pass |
| Global install/DAW/device workflow | Windows/Linux installation checks ran on disposable native runners; no local global install or DAW/device workflow was performed |
| Distribution signing/notarization | Not performed; no certificates/accounts or product license selected |

## Implementation

`cmake/Packaging.cmake` installs only named product components, includes docs and
third-party texts, and configures CPack NSIS/productbuild/DEB/STGZ. Windows uses a
stable version-independent registry key for upgrade discovery, Program Files for
the app and Common Files/VST3 for the plugin. MSVC runtime linkage is static and
the actual installed PE imports were checked on Windows. macOS installs into Applications and standard
system plugin paths. Linux packages use `/usr` for Debian, or a user-selected prefix
for the self-extracting archive. Linux explicitly selects named components to avoid
including JUCE SDK install rules in monolithic packages.

`cmake --build <Release build> --config Release --target installers` builds enabled
formats, runs CPack, and copies final packages plus checksums into `release/windows`,
`release/macos` or `release/linux`. Work directories remain inside ignored builds.
Package filenames include the version and actual configured architecture; successive
plugin versions therefore have distinct filenames. Verified packages and checksums
are retained in Git under the platform release directories. The native workflow
also uploads Actions artifacts, without publishing a GitHub Release.

`Tests/Integration/PackagingTests.py` stages components into a temporary root and
compares source/staged bundles byte for byte, checks required notices/version metadata
and rejects a Debug packaging configuration. `Tools/verify_installers.py` independently
expands the actual `.pkg`, `.deb` or `.sh` and verifies versions, payload paths,
checksums and executable permissions. On macOS it also checks bundle versions and
strict signatures. Linux inspection checks Debian architecture/dependencies. The
Windows workflow installs/reinstalls/uninstalls on a disposable hosted runner,
compares installed app/plugin hashes and checks PE imports. The Linux job installs
and removes the actual Debian package on its disposable runner. These Windows/Linux
checks pass in [native run 47798250850](https://github.com/ThePaulin/flow-state/actions/runs/47798250850)
at source `08b71552bd863c3724bbd23c8dab57c73116aed1`; the overall run failed only
the macOS signature inspection described below.

## Native CI follow-up

The user authorized CI and commit/push on 2026-12-07. The first native run
`47796955650` passed Windows and Linux builds, 11/11 suites each, Windows silent
installation/reinstallation/removal, and Linux archive checks. Its macOS job failed
because the default Xcode 16.4 standard library lacks C++20 `jthread`/`stop_token`.
The workflow now selects installed Xcode 26.3 explicitly.

The second completed run `47798250850` passed the additional Windows runtime-import
inspection and Linux Debian install/removal checks. Its macOS build/tests passed,
but strict extracted VST3 signature verification failed. JUCE's earlier signature
check precedes regeneration of `moduleinfo.json`; VST3 now joins Standalone/AU in
the final explicit ad-hoc signing step after all resources exist. Local relinking,
package extraction, strict signatures and all 11 tests pass with the correction.
The failed CI inspection also exposed swallowed subprocess stderr; verification
now includes command output in failure diagnostics. A CPack NSIS path-escaping
warning in the first run was corrected with `CPACK_VERBATIM_VARIABLES`.

Hosted source/image/tool versions, test XML, runtime imports, job logs and installer
hashes are retained in `measurements/`. Linux ARM64 remains unbuilt; x64 packages
do not imply ARM64 support. Installer success does not establish DAW compatibility.

The final run `47799452153` at `200d30beee92d503fd357be22ab683580a90ac86`
passes all three native jobs, including strict Standalone/VST3/AU signatures after
macOS package extraction, Windows silent install/reinstall/removal and PE imports,
and Linux `.deb`/`.sh` payload checks plus actual Debian install/removal. Exact file
sizes, hashes, source provenance and test counts are in
`measurements/2026-12-07-installer-native-results.json`. Package archives remain
unsigned; macOS bundle signatures are ad-hoc. No DAW/device compatibility is claimed.
The final commit adds only these generated artifacts, their checksums and validation
documentation; its `[skip ci]` marker avoids rebuilding unchanged plugin sources.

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
These real-host checks remain open. The next product slice is a real-host
capture/export/recall workflow using an installed build. Developer ID/Authenticode signing and public release
licensing remain separate work.

Primary packaging references: [CPack NSIS](https://cmake.org/cmake/help/v3.31/cpack_gen/nsis.html),
[CPack DEB](https://cmake.org/cmake/help/v3.31/cpack_gen/deb.html),
[CPack productbuild](https://cmake.org/cmake/help/v3.31/cpack_gen/productbuild.html),
and [CPack component installation implementation](https://github.com/Kitware/CMake/blob/v3.31.6/Source/CPack/cmCPackGenerator.cxx).
