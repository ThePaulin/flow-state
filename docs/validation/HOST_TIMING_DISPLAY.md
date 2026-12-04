# Host timing display — 2026-12-03

Host next bar now shows the actual callback-observed BPM and meter read-only in the timing row. The disabled controls retain their explicitly named Manual fallback values. Switching back to Manual restores those values; host observations never change session settings or the take's frozen timebase.

The callback packs UI BPM (millibpm), meter, playing and sync availability into one lock-free 64-bit atomic word. Capture and preview continue to use the original double-precision transport. One load yields a coherent display without locks, allocation or UI access. Missing/malformed fields clear their display fields, unsupported timing remains identifiable, and stopped transport is distinguished from ready next-bar synchronization. Preparation, release and bypass clear the observation. When callbacks stop, the editor labels any retained values **Last observed host** and reports suspension rather than claiming current synchronization.

Release CTest: **10/10 pass**, including concurrent display polling while 2,000 allocation-probed callbacks alternate BPM/meter pairs; no torn combinations or callback new/delete. Synthetic playhead tests cover running/stopped, missing position/PPQ, unsupported 300 BPM/7/8, invalid fields and bypass clearing. See [test log](measurements/2026-12-03-host-display-tests.txt).

The native editor integration executable also exits 0. It constructs the actual editor with synthetic running, stopped, unsupported and absent host snapshots; checks visible readout text and preservation of Manual 120 BPM; then completes the existing capture/edit/audition/recall workflow. See [workflow result](measurements/2026-12-03-host-display-editor.json). These are project-owned synthetic host checks, not actual DAW observations.

Manual path: in a DAW, select Host next bar and compare the read-only timing row against the host transport, change BPM/meter while idle, stop playback, then choose Manual and confirm the previous fallback values. Suspend track processing and verify Last observed host plus the callback warning. Real-host routing/position behavior remains pending.
