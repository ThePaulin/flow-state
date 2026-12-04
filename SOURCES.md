# Primary references and dependency verification

Prepared 2026-12-03. These are design references. M0 now pins JUCE 8.0.17-security at `dabd5ad13cd869cba41046947fffc8e5ce5cd662`; exact archive/tool hashes and license origins are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Build/API validation uses that checkout. Links to `master` below remain background references, not build pins. Later DSP/workflow behavior remains unimplemented.

## Framework and host APIs

- [JUCE repository](https://github.com/juce-framework/JUCE): select and record an immutable compatible revision during M0.
- [JUCE CMake API](https://github.com/juce-framework/JUCE/blob/master/docs/CMake%20API.md): official plugin target/format flags and identity configuration. Verify these against the pinned checkout.
- [JUCE AudioProcessor](https://docs.juce.com/master/classjuce_1_1AudioProcessor.html): host processor lifecycle and callback API.
- [JUCE PositionInfo](https://docs.juce.com/master/classjuce_1_1AudioPlayHead_1_1PositionInfo.html): host timing fields are optional. Our explicit manual fallback and steady-tempo policy are design decisions based on that constraint.
- [JUCE AudioPlayHead](https://docs.juce.com/develop/classjuce_1_1AudioPlayHead.html): playhead queries are callback-context operations. Use the API provided by the pinned revision.
- [JUCE MidiFile](https://docs.juce.com/master/classjuce_1_1MidiFile.html): Standard MIDI File reading/writing and ticks-per-quarter setup. Our 960 PPQ, track layout and metadata defaults are product choices.
- [JUCE DragAndDropContainer](https://docs.juce.com/master/classjuce_1_1DragAndDropContainer.html): external asynchronous file drag APIs. The design uses a prepared `.mid`; native drag initiation does not prove DAW import success.
- [Steinberg VST3 SDK](https://github.com/steinbergmedia/vst3sdk): official format source and license reference. Verify the actual SDK revision included by JUCE, rather than assuming a separate current SDK is used.

## Signal processing and musical heuristics

- de Cheveigné, A. and Kawahara, H. (2002), **YIN, a fundamental frequency estimator for speech and music**, JASA 111(4), 1917–1930. [Primary paper PDF](https://www.ee.columbia.edu/~dpwe/e6820/papers/deChevK02-yin.pdf); [bibliographic record](https://pubmed.ncbi.nlm.nih.gov/12002874/). Reference for the YIN difference/normalization/candidate approach. The gating, note segmentation, timing defaults and product accuracy targets in this pack are engineering proposals requiring independent evaluation.
- Krumhansl, C. L. and Kessler, E. J. (1982), **Tracing the dynamic changes in perceived tonal organization in a spatial representation of musical keys**, Psychological Review 89(4), 334–368. [Primary paper PDF](https://static1.1.sqspcdn.com/static/f/221758/23618809/1380667475290/KrumhanslKessler1982TracingPerceviedTonalOrg-SpatialRep-Keys.pdf); [bibliographic record](https://pubmed.ncbi.nlm.nih.gov/7134332/). Reference for tonal profiles. Applying profile correlation to a short hummed melody and interpreting a score gap are heuristic design choices, not evidence of reliable key certainty.
- [Toiviainen and Krumhansl, 2003, primary paper PDF](https://users.jyu.fi/~ptoiviai/pdf/ToivKrumhPercep2003.pdf): research application of the K-K profiles and tonal context; useful for verifying profile values and the limits of static histogram approaches.

No model weights or audio samples are bundled. JUCE/SDK sources are fetched into ignored build/dependency directories; preserved license records live under `docs/licenses/`. Read a paper to implement an algorithm; do not copy repository code without its exact license and required notices.

## Licensing and release checklist for implementation

The current [JUCE license file](https://github.com/juce-framework/JUCE/blob/master/LICENSE.md) describes framework modules under AGPLv3/commercial alternatives. The current [VST3 SDK repository](https://github.com/steinbergmedia/vst3sdk) identifies an MIT license. These references do not establish the license of an older SDK bundled with a chosen JUCE revision, nor decide the product's distribution terms.

During M0 record exact dependency revisions and their license files in `THIRD_PARTY_NOTICES.md`. Before distribution resolve commercial/open-source intent, required notices, plugin identity and applicable framework/SDK terms. Keep model/sample licenses separate if those are introduced later. No paid subscription or license purchase is required by this documentation task.

## Validation evidence to collect

Actual compiler/CMake/SDK/JUCE versions; platform artifacts; callback allocation/CPU/memory measurements; permitted vocal dataset provenance and metrics; MIDI parser results; DAW/OS/format/version observations; and explicit Not tested entries. [M0 validation](docs/validation/M0.md) records the initial build/test environment and artifacts; later metrics and host coverage remain outstanding.
