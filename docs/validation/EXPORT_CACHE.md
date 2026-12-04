# Export cache cleanup regression — 2026-12-04

Review during Windows validation found that JUCE's default `File::replaceWithText` converts newlines to CRLF on every platform. The worker wrote its owner marker with that default but accepted only an LF header during cleanup. Old drag-retained files therefore failed ownership recognition and could accumulate instead of being pruned after seven days.

An isolated filesystem test reproduces the issue: the legacy CRLF case fails before the correction ([original result](measurements/2026-12-04-export-cache-before-fix.txt)). Cleanup now accepts both LF and existing CRLF headers; new markers explicitly use LF. Process ID bounds, process-liveness checks, seven-day retention, symbolic-link exclusions and 128-directory/128-file bounds remain in force. No source recording, user-saved MIDI, state schema or audio callback behavior changes.

The maintenance function accepts an injected cache root, clock and process-liveness query. Tests use a new UUID-named temporary directory and synthetic files, never the real export cache. They exercise old LF/CRLF ownership, active owners, recent directories/files, unknown ownership/unrelated files and both 128-entry bounds. An actual worker-produced marker is also checked for LF bytes; the existing lazy-read lifetime and Save/failure tests remain.

The corrected processor integration executable exits 0 on macOS Release: [result](measurements/2026-12-04-export-cache-after-fix.txt). Windows Debug/Release results are recorded separately in [Windows CI](WINDOWS_CI.md). This filesystem regression does not close the real DAW drag/import gate.

The complete macOS Release build succeeds, including Standalone, VST3, AU and development tools. All [10 CTest suites pass](measurements/2026-12-04-export-cache-release-tests.txt). The rebuilt product bundles pass strict ad-hoc signature verification and have a [new artifact receipt](measurements/2026-12-04-export-cache-artifacts.json). The December 3 pluginval/strict-auval and timed-performance results remain evidence for their separately hashed builds; those checks have not been relabeled as new runs of these binaries.

Windows CI exposed a fixture portability issue: JUCE's Windows file timestamp setter cannot age directories. The fixture now uses the standard filesystem API with a UTF-8 path for files and directories, preserving the same age/liveness/ownership assertions. The revised macOS Release suite also passes [10/10](measurements/2026-12-04-export-cache-portable-release-tests.txt). This changes test setup only; the product correction remains the same.

The corrected Windows [Debug and Release runs](WINDOWS_CI.md) now each pass all ten suites, including the actual filesystem cleanup and writer-marker checks. No assertions are skipped. This closes the cleanup regression across the observed macOS/Windows environments; real DAW drag/import remains pending.
