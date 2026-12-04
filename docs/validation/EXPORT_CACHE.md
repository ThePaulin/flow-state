# Export cache cleanup regression — 2026-12-04

Review during Windows validation found that JUCE's default `File::replaceWithText` converts newlines to CRLF on every platform. The worker wrote its owner marker with that default but accepted only an LF header during cleanup. Old drag-retained files therefore failed ownership recognition and could accumulate instead of being pruned after seven days.

An isolated filesystem test reproduces the issue: the legacy CRLF case fails before the correction ([original result](measurements/2026-12-04-export-cache-before-fix.txt)). Cleanup now accepts both LF and existing CRLF headers; new markers explicitly use LF. Process ID bounds, process-liveness checks, seven-day retention, symbolic-link exclusions and 128-directory/128-file bounds remain in force. No source recording, user-saved MIDI, state schema or audio callback behavior changes.

The maintenance function accepts an injected cache root, clock and process-liveness query. Tests use a new UUID-named temporary directory and synthetic files, never the real export cache. They exercise old LF/CRLF ownership, active owners, recent directories/files, unknown ownership/unrelated files and both 128-entry bounds. An actual worker-produced marker is also checked for LF bytes; the existing lazy-read lifetime and Save/failure tests remain.

The corrected processor integration executable exits 0 on macOS Release: [result](measurements/2026-12-04-export-cache-after-fix.txt). Windows Debug/Release validation is being run separately; see [Windows CI](WINDOWS_CI.md). This filesystem regression does not close the real DAW drag/import gate.
