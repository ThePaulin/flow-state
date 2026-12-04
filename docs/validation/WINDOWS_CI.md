# Windows hosted build validation

The project now has a [Windows x64 workflow](../../.github/workflows/windows.yml) for Debug and Release, using the hosted `windows-2022` image and Visual Studio 2022 CMake generator. It configures the full VST3/Standalone/tools/test targets and runs CTest, including the Python integrations. Both GitHub actions are pinned to verified immutable revisions recorded in [third-party notices](../../THIRD_PARTY_NOTICES.md).

## Scope and evidence

Adding a workflow is not a successful Windows build. The [first run](https://github.com/ThePaulin/flow-state/actions/runs/47385161944), commit `d6176bb218ea6b88dde76fa899c81db0e078f325`, configured successfully but its Debug build failed: the Windows SDK's function-like `max` macro expanded `std::numeric_limits<int>::max()` in export-cache owner validation. [Original Debug job log](measurements/2026-12-04-windows-initial-debug-job.txt). `ExportWorker.cpp` now defines `NOMINMAX` before its own Windows SDK include, preserving the numeric bound and all cache/lifetime behavior. The corrected build/test result remains pending.

The first Release build failed on the same expression: [Release job log](measurements/2026-12-04-windows-initial-release-job.txt). The [second run](https://github.com/ThePaulin/flow-state/actions/runs/47386284205), commit `031fe0cfe560ee370ad52ff5e78710ac9a84300b`, passed that source file and exposed the same SDK macro conflict in the benchmark tool, plus a linker mismatch between the native editor test's JUCE `WinMain` entry point and its console subsystem. [Second Debug log](measurements/2026-12-04-windows-second-debug-job.txt). The tool now also defines `NOMINMAX`, and the native editor test uses the Windows GUI subsystem. A successful build of that test executable will not imply a physical keyboard/DAW accessibility pass.

The [third run](https://github.com/ThePaulin/flow-state/actions/runs/47387619441), commit `5ded466e6548ba5aa9f00021b1e8f5e120b11e94`, builds all targets in both configurations and passes 9/10 tests. The new cache fixture stops at directory timestamp setup: [Debug](measurements/2026-12-04-windows-third-debug-job.txt), [Release](measurements/2026-12-04-windows-third-release-job.txt). Inspection of pinned JUCE's Windows `File::setFileTimesInternal` shows it opens with `FILE_ATTRIBUTE_NORMAL`, without the directory backup-semantics flag. The fixture now uses `std::filesystem::last_write_time` for both files and directories. No cleanup assertions are skipped or relaxed; the full corrected suite remains pending.

The workflow preserves environment, configure/build/test logs, JUnit results and development binary SHA-256 values in separate Debug/Release evidence artifacts for 14 days. Product binaries are not uploaded. A green result establishes only the build and automated-test scope that ran; Windows DAW loading, routing, drag/import, listening, accessibility, hardware timing and project recall still require manual validation. No signing, installer, commercial license or supported-host claim follows from CI.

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
