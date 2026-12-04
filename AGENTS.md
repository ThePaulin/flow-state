# Codex instructions — Voice-to-MIDI

## Mission and authority

Build the voice-to-MIDI composition plugin described in this repository in small, working milestones. Follow the user's current instructions and preserve their existing work. Treat all design decisions in these documents as explicit defaults, not evidence of prior user approval of a particular framework or commercial license.

Read `README.md`, `DECISIONS_AND_ASSUMPTIONS.md`, `PRODUCT_REQUIREMENTS.md`, `ARCHITECTURE.md`, and `TASKS.md` before implementation. Read the domain specification before changing its module. The requirements define product scope; the domain specifications define precise behavior. Resolve contradictions explicitly and update affected documents together.

Use the earliest incomplete milestone in `ROADMAP.md` unless the user directs otherwise. Start by inspecting files, toolchain, dependency availability and any existing instructions. Do not replace a working project with a fresh scaffold.

## Engineering boundaries

- Use C++20, JUCE and CMake unless actual project constraints require a documented change. Pin resolved dependencies to immutable revisions. Never invent an API, package version, build result or host compatibility claim.
- Keep pitch analysis, music theory, musical timing and note transformations testable outside the plugin wrapper. Inject transport and storage boundaries.
- Keep capture and preview bounded and real-time safe: no heap allocation/deallocation, blocking locks, file/network I/O, logging, UI access or transcription in `processBlock`.
- Prepare capacity off the audio thread. Use bounded command/result queues or fixed ownership slots, generation IDs and explicit backpressure. Do not assume `shared_ptr` swaps prevent destruction on the audio thread.
- Preserve source audio and raw transcription while applying reversible transformations. Never quantize an already quantized result repeatedly as a slider moves.
- Use sample indices for audio, seconds for analysis, quarter-note beats for musical data, and integer ticks only at MIDI serialization. Use named units and conversion helpers.
- Preserve stable parameter IDs, plugin IDs and state schema after their first public use. Validate host state as untrusted input with bounds and finite-value checks.
- Runtime must work locally without accounts, API keys or telemetry. Do not add cloud transcription, ML runtimes or model weights merely because they are available.
- Do not add polyphonic transcription, AAX/VST2, automatic accompaniment, subscriptions, installers or a full DAW editor to the initial milestone.

## Implementation practice

Prefer small cohesive types, RAII, explicit ownership, immutable published results, dependency injection at boundaries, and straightforward algorithms. Use `double` for musical time, `int64_t` for sample counts and range-checked MIDI values. Explain signal-processing constants in code and the corresponding spec.

Implement domain behavior before elaborate styling. UI updates use snapshots at a bounded rate. Use asynchronous file choosers and safe cancellation/lifetime handling. Analysis workers must be cancellable and must not outlive processor ownership. Editor closure must not stop or destroy processor-owned work.

Add meaningful tests for timing, pitch, transformations, MIDI round trips, state validation and concurrency hazards. Do not add tests that only restate getters or implementation details. Run checks appropriate to the milestone; fix failures introduced by the change.

Use real recordings only with permission and documented redistribution rights. Keep private takes out of version control. Use synthetic fixtures for deterministic CI. Record third-party code, model, sample and SDK origins in `THIRD_PARTY_NOTICES.md` when dependencies are introduced. Do not select a commercial product license on the user's behalf.

## Each completed slice

1. Deliver a buildable increment when the toolchain permits it, plus focused tests.
2. Run the available configure/build/tests. Record failures and unavailable checks accurately.
3. Update `TASKS.md` with checked items only when the corresponding acceptance evidence exists. Keep new discoveries as explicit tasks.
4. Document a short manual verification path and any host-specific behavior.
5. Report what changed, how to try it, actual checks/results, and the next smallest milestone. Distinguish implementation from validation.

Do not stop at a plan when implementation was requested. Continue through ordinary reversible implementation and verification. Ask the user only when their missing decision prevents safe progress; state the concrete choice and consequence.

## Milestone acceptance

A feature is not done because a class exists. Apply the acceptance criteria in `PRODUCT_REQUIREMENTS.md` and the exit gate in `ROADMAP.md`. Never claim DAW tests, Windows builds, Apple signing, performance numbers or transcription accuracy that were not observed. There is no runnable plugin in the starter pack until it has actually been implemented.
