# Sanitizer startup diagnosis and working validation

Date: 2026-12-03. Apple Silicon/macOS 26.6.1 (25G76).

## Isolated failure

The Xcode-selected Apple Clang 17.0.0 (`clang-1700.6.4.2`, Xcode 26.3/SDK 26.2) ASan runtime stalls before test output, even outside the execution sandbox. The existing 30-second Core.timing timeout remains an accurate historical result.

To distinguish application code from runtime startup, an empty `int main() { return 0; }` was compiled with `xcrun clang++ -fsanitize=address,undefined` and run alongside the core timing test. Both remained live after eight seconds and were sampled for one second, then terminated by their owning diagnostic process. No unrelated process was sampled or stopped.

Both stacks show early libSystem malloc initialization entering ASan shadow-memory setup. Its dyld shared-cache traversal enters a Swift implementation that copies a block and allocates, reentering ASan initialization and waiting on its own static spin mutex. The empty program demonstrates this does not require project code. See [empty-program sample](measurements/2026-12-03-asan-empty-sample.txt) and [core sample](measurements/2026-12-03-asan-core-sample.txt). The related [LLVM runtime correction](https://github.com/llvm/llvm-project/pull/182943) adopts another dyld-header lookup path. The local diagnosis comes from the observed stacks; no claim is made that this project patches the vendor runtime.

## Working installed toolchain

The separately installed Command Line Tools compiler reports **Apple Clang 21.0.0 (`clang-2100.1.1.101`)**. Its matching SDK is `MacOSX26.5.sdk`. An explicit sysroot is necessary; the first direct compiler probe without one could not locate libc++. With that sysroot, the empty sanitized program exits 0. No compiler, SDK, system setting or sanitizer library was installed or modified.

Current project core tests were configured in a separate directory, leaving Release/Debug plugin builds and performance-reference compiler unchanged:

```sh
cmake -S . -B build-sanitizers-clt21 \
  -DCMAKE_BUILD_TYPE=Debug -DVOICE_MIDI_BUILD_PLUGIN=OFF \
  -DVOICE_MIDI_BUILD_TOOLS=OFF -DBUILD_TESTING=ON -DVOICE_MIDI_SANITIZERS=ON \
  -DCMAKE_C_COMPILER=/Library/Developer/CommandLineTools/usr/bin/clang \
  -DCMAKE_CXX_COMPILER=/Library/Developer/CommandLineTools/usr/bin/clang++ \
  -DCMAKE_OSX_SYSROOT=/Library/Developer/CommandLineTools/SDKs/MacOSX26.5.sdk
cmake --build build-sanitizers-clt21 -j 4
ctest --test-dir build-sanitizers-clt21 --output-on-failure
```

Run in a native environment that permits sanitizer memory inspection. All **8/8** timing/scale/clip/capture/DSP/workflow/MIDI/parser suites pass with combined ASan/UBSan and no diagnostics. See the [complete final log](measurements/2026-12-03-asan-clt21-tests.txt) for elapsed times. The newer compiler also identified two implicit numeric conversions; explicit casts now document the existing promotion in preview transport comparison and frame-to-seconds reattack timing, without changing the algorithms.

This validates the portable core, including worker/cancellation/slot and group-state tests. It does not instrument JUCE wrappers, plugin GUI, real DAWs, Windows or hardware audio. The original Clang 17 runtime remains unsuitable for ASan on this machine; use the tested newer toolchain for these suites.

## Current history and scorer follow-up

After adding the offline scorer and memory-saving immutable history chunks/selected-ID storage, combined ASan/UBSan passes **9/9 suites**, with no diagnostics: [current log](measurements/2026-12-03-history-asan-tests.txt). Seven C++ suites are instrumented; the two Python scorer/parser suites are independent integrations. Lossless 64-step undo/redo tests compare serialized notes and all session metadata across chunk boundaries, deletion, branch and clear operations. The state schema remains 3.

The installed CLT 21 ThreadSanitizer also starts correctly on a tiny threaded probe. A separate build avoids combining incompatible sanitizer runtimes:

```sh
cmake -S . -B build-tsan-clt21 -DCMAKE_BUILD_TYPE=Debug \
  -DVOICE_MIDI_BUILD_PLUGIN=OFF -DVOICE_MIDI_BUILD_TOOLS=OFF \
  -DBUILD_TESTING=ON -DVOICE_MIDI_SANITIZERS=OFF \
  -DCMAKE_C_COMPILER=/Library/Developer/CommandLineTools/usr/bin/clang \
  -DCMAKE_CXX_COMPILER=/Library/Developer/CommandLineTools/usr/bin/clang++ \
  -DCMAKE_OSX_SYSROOT=/Library/Developer/CommandLineTools/SDKs/MacOSX26.5.sdk \
  '-DCMAKE_CXX_FLAGS=-fsanitize=thread -fno-omit-frame-pointer'
cmake --build build-tsan-clt21 -j 4
ctest --test-dir build-tsan-clt21 --output-on-failure
```

**9/9 pass**, 26.54 seconds, with no race diagnostics: [ThreadSanitizer log](measurements/2026-12-03-tsan-tests.txt). This includes the 100,000-message concurrent SPSC exercise and the core capture/slot, worker/cancellation and history/state checks. The final history oracle also varies onset/offset, confidence and group selection across chunk boundaries; it passes under both runtimes. It instruments the seven C++ suites, not JUCE wrappers or the native editor. A passing run is evidence for the exercised interleavings; it is not proof of race freedom or a leak-detection guarantee.
