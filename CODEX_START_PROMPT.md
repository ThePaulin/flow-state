# Codex kickoff prompt

Copy the prompt below into Codex after placing this package at the project root. The prompt implements M0 first. The remaining documents specify the product to build in subsequent milestones.

---

You are implementing a native voice-to-MIDI DAW composition plugin in this repository. Read and follow `AGENTS.md`. Then read `README.md`, `DECISIONS_AND_ASSUMPTIONS.md`, `PRODUCT_REQUIREMENTS.md`, `ARCHITECTURE.md`, `STATE_AND_DATA.md`, `HOST_INTEGRATION.md`, `ROADMAP.md`, and `TASKS.md`. Inspect the remaining domain specifications before implementing the related behavior.

The intended product captures a fixed number of bars of monophonic humming/singing, transcribes locally, offers key suggestions/manual scale fitting and rhythmic quantization, previews editable notes, and exports a draggable MIDI file. Later milestones add half/double speed, diatonic harmony, triads, chord inversions and close/open voicings. Preserve raw source material and apply reversible edits. No runtime cloud service or API key is required.

**Your task now is to implement and verify M0 — Build foundation and musical time. Do the work, not just a plan.**

1. Inspect this repository and any existing instructions/work. Check the available C++ compiler, CMake and platform SDKs. Use the existing setup where practical; preserve unrelated user changes.
2. Choose and pin compatible JUCE and test dependencies to immutable revisions. Verify the actual JUCE CMake/API in that revision. Create portable CMake targets `VoiceMidiCore`, `VoiceMidiTests` and `VoiceMidi` with VST3 and Standalone where the platform permits. Keep AU configured as a later optional target. Record dependency origin/license without choosing a final commercial product license.
3. Establish explicit data/time units, validated note/clip contracts, quarter-note beat↔sample conversions and bar length. Implement/test the concrete four-bars-at-120-BPM/4/4 = 8 seconds case, 3/4, non-integer sample rounding, and major/natural-minor scales across all roots.
4. Create a simple processor/editor shell with valid mono/stereo audio-effect layouts, a basic status display and honest disabled placeholders for unimplemented capture/export. Record stable development IDs and disable automatic copying to global plugin folders. Do not fake pitch results or pretend an unimplemented control works.
5. Keep the core testable without a DAW. Set up the intended configure/build/CTest workflow. If dependencies cannot be downloaded or an SDK/host/GUI is unavailable, implement and run every independent check that remains possible; identify the exact blocked step and its remedy.
6. Run the available configure/build/tests and a Standalone/test-host smoke check when possible. Record actual commands, compiler/SDK/dependency versions, resulting artifact paths and observed failures in `docs/validation/M0.md`. Never claim another OS or host was tested without evidence.
7. Update `TASKS.md` accurately. End with what was built, how to run it, checks actually passed/failed/unavailable, and the next smallest M1 task.

Do not implement the whole roadmap in one pass. Do not add model runtimes, cloud APIs, polyphonic input, commercial licensing flows or elaborate UI styling to M0. Continue through ordinary reversible implementation decisions without asking me to choose each detail. Ask only if a missing decision genuinely blocks progress, and make the choice concrete.

---

## Continuation prompt

Use this after reviewing a completed milestone:

---

Continue this voice-to-MIDI plugin project. Read `AGENTS.md`, the latest validation evidence, `TASKS.md`, `ROADMAP.md` and the specifications relevant to the earliest incomplete milestone. Check the current repository/build state and preserve my work.

Implement the next smallest complete vertical slice within that milestone, including meaningful tests and a manual verification path. Fix failures introduced by your changes. Keep audio callbacks bounded and real-time safe, all runtime processing local, source notes preserved, and output revisions consistent across UI, preview and MIDI export.

Run available checks, update task/evidence documents, and report actual behavior plus remaining limitations. Do not claim unavailable OS/DAW checks. Proceed with reversible implementation choices; do not stop at a plan.

---
