# Windows hosted build validation

The project now has a [Windows x64 workflow](../../.github/workflows/windows.yml) for Debug and Release, using the hosted `windows-2022` image and Visual Studio 2022 CMake generator. It configures the full VST3/Standalone/tools/test targets and runs CTest, including the Python integrations. Both GitHub actions are pinned to verified immutable revisions recorded in [third-party notices](../../THIRD_PARTY_NOTICES.md).

## Scope and evidence

**Passing result:** [run #4](https://github.com/ThePaulin/flow-state/actions/runs/47389301017), commit `a2e5f0efcbdc31c6291a20083b677aba71214843`, completes successfully. Both full builds and **10/10 CTest suites per configuration** pass, with zero failures/skips. The native editor test executable is built but not run by CTest.

| Configuration | Build/test evidence | Preserved machine-readable evidence |
|---|---|---|
| Debug | [Job log](measurements/2026-12-04-windows-final-debug-job.txt), [CTest summary](measurements/2026-12-04-windows-final-debug-tests.txt) | [Environment](measurements/2026-12-04-windows-final-debug-environment.json), [JUnit](measurements/2026-12-04-windows-final-debug-test-results.xml), [binary hashes](measurements/2026-12-04-windows-final-debug-binary-hashes.json) |
| Release | [Job log](measurements/2026-12-04-windows-final-release-job.txt), [CTest summary](measurements/2026-12-04-windows-final-release-tests.txt) | [Environment](measurements/2026-12-04-windows-final-release-environment.json), [JUnit](measurements/2026-12-04-windows-final-release-test-results.xml), [binary hashes](measurements/2026-12-04-windows-final-release-binary-hashes.json) |

Observed toolchain: Windows Server 2022 (10.0.20348), image `20261129.381.1`, MSVC **19.44.35230.0**, Windows SDK **10.0.26100.0**, CMake **3.31.6**, Python **3.12.10**, pinned JUCE `dabd5ad13cd869cba41046947fffc8e5ce5cd662`. Both evidence ZIPs were downloaded through the GitHub connector and SHA-256 verified against the job output/artifact metadata before preserving their environment, JUnit, CTest and binary-hash files. [Run/digest receipt](measurements/2026-12-04-windows-final-receipt.json). The initial failures below remain as diagnostic history; they do not describe the final run.

## Failures and corrections

The [first run](https://github.com/ThePaulin/flow-state/actions/runs/47385161944), commit `d6176bb218ea6b88dde76fa899c81db0e078f325`, configured successfully but its Debug build failed: the Windows SDK's function-like `max` macro expanded `std::numeric_limits<int>::max()` in export-cache owner validation. [Original Debug job log](measurements/2026-12-04-windows-initial-debug-job.txt). `ExportWorker.cpp` now defines `NOMINMAX` before its own Windows SDK include, preserving the numeric bound and all cache/lifetime behavior. The second run got past that source file.

The first Release build failed on the same expression: [Release job log](measurements/2026-12-04-windows-initial-release-job.txt). The [second run](https://github.com/ThePaulin/flow-state/actions/runs/47386284205), commit `031fe0cfe560ee370ad52ff5e78710ac9a84300b`, passed that source file and exposed the same SDK macro conflict in the benchmark tool, plus a linker mismatch between the native editor test's JUCE `WinMain` entry point and its console subsystem. [Second Debug log](measurements/2026-12-04-windows-second-debug-job.txt). The tool now also defines `NOMINMAX`, and the native editor test uses the Windows GUI subsystem. A successful build of that test executable will not imply a physical keyboard/DAW accessibility pass.

The [third run](https://github.com/ThePaulin/flow-state/actions/runs/47387619441), commit `5ded466e6548ba5aa9f00021b1e8f5e120b11e94`, built all targets in both configurations and passed 9/10 tests. The new cache fixture stopped at directory timestamp setup: [Debug](measurements/2026-12-04-windows-third-debug-job.txt), [Release](measurements/2026-12-04-windows-third-release-job.txt). Inspection of pinned JUCE's Windows `File::setFileTimesInternal` shows it opens with `FILE_ATTRIBUTE_NORMAL`, without the directory backup-semantics flag. The fixture now uses `std::filesystem::last_write_time` for both files and directories. No cleanup assertions were skipped or relaxed.

The [fourth run](https://github.com/ThePaulin/flow-state/actions/runs/47389301017) passes all builds and tests after that fixture correction. The regression assertions now execute successfully on Windows as well as macOS.

## Limits

The workflow preserves environment, configure/build/test logs, JUnit results and development binary SHA-256 values in separate Debug/Release evidence artifacts for 14 days. Product binaries are not uploaded. A green result establishes only the build and automated-test scope that ran; Windows DAW loading, routing, drag/import, listening, accessibility, hardware timing and project recall still require manual validation. The benchmark tool is built, not used to claim Windows callback CPU or memory performance. No signing, installer, commercial license or supported-host claim follows from CI.

## Reproduce

Open an x64 Visual Studio development shell with CMake and Python available, then run from the source directory:

```powershell
cmake -S . -B build-windows -G "Visual Studio 17 2022" -A x64 -DBUILD_TESTING=ON
cmake --build build-windows --config Debug --parallel 2
ctest --test-dir build-windows -C Debug --output-on-failure
cmake --build build-windows --config Release --parallel 2
ctest --test-dir build-windows -C Release --output-on-failure
```

On GitHub, open this repository's Actions page and select **Windows x64 build**. Source/workflow pushes to `main` and pull requests trigger it; documentation-only pushes do not. **Run workflow** permits an explicit repeat. Record a failed check accurately and inspect its first compiler/test error before retrying.
