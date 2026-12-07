# Third-party origins

This is a local development build. The product's distribution license and commercial intent remain undecided. No model weights, vocal recordings or third-party test framework are introduced. Core tests use a project-owned assertion harness and CTest.

## JUCE

- Origin: [juce-framework/JUCE](https://github.com/juce-framework/JUCE).
- Release: [8.0.17-security](https://github.com/juce-framework/JUCE/releases/tag/8.0.17-security); CMake project version 8.0.17.
- Immutable source revision: `dabd5ad13cd869cba41046947fffc8e5ce5cd662`.
- Archive: `https://codeload.github.com/juce-framework/JUCE/tar.gz/dabd5ad13cd869cba41046947fffc8e5ce5cd662`.
- SHA-256: `302949ee39f8fce798ee2bbd30445f8f31a4ecf4643463c68c54882020e16c13` (enforced by CMake).
- Modules: AGPLv3 or JUCE commercial terms; see the preserved [license index](docs/licenses/JUCE-LICENSE.md) and [upstream pinned license](https://github.com/juce-framework/JUCE/blob/dabd5ad13cd869cba41046947fffc8e5ce5cd662/LICENSE.md). This records the alternatives without choosing the user's product license.
- The pinned license index lists embedded codec, font, Unicode, compression and platform dependencies with their individual terms. Preserve their notices when preparing distribution. FetchContent retains those files in the source tree. Optional AU/AAX/LV2/ASIO components in the source archive do not imply those formats were built or validated.
- API verification: read `docs/CMake API.md`, processor/editor headers and Standalone wrapper in this exact checkout. No floating API assumptions are needed to build.
- Local modification: `cmake/JuceAuZeroFrames.cmake` applies a minimal zero-frame AU render-cache correction to the generated JUCE wrapper source, enforcing exact original/corrected SHA-256 values. The archive remains unchanged; source modification and regression evidence are documented in `docs/validation/M7.md`. Framework licensing alternatives remain unchanged.
- The project-owned `Tools/PluginHost` uses this same pinned JUCE host API and bundled VST3 SDK. The GUI test tools open no audio devices and ship no recordings or SDK sample assets.

## Apple Audio Unit support bundled in JUCE

AU builds compile the Apple AudioUnitSDK sources already bundled in the pinned JUCE archive at `modules/juce_audio_plugin_client/AU/AudioUnitSDK`, preserving their source notices and [Apache-2.0 license](docs/licenses/AudioUnitSDK-LICENSE.txt). The wrapper probe uses macOS AudioToolbox from the installed Xcode SDK and registers the local AU only within its own process. No separate SDK, model or sample download is introduced. These origins do not imply Logic Pro validation or distribution permission beyond the recorded upstream terms.

## VST3 SDK bundled in JUCE

- Origin: Steinberg Media Technologies GmbH, bundled at `modules/juce_audio_processors_headless/format_types/VST3_SDK` in the JUCE revision above (no separately fetched SDK).
- Version observed in `pluginterfaces/vst/vsttypes.h`: **3.8.0**.
- License: MIT, copyright 2025 Steinberg; preserved in [VST3-LICENSE.txt](docs/licenses/VST3-LICENSE.txt).

## CMake / CTest (development tools)

- Origin: [Kitware CMake](https://cmake.org/); [PyPI cmake 3.31.6](https://pypi.org/project/cmake/3.31.6/).
- Downloaded wheel: `cmake-3.31.6-py3-none-macosx_10_10_universal2.whl`.
- SHA-256: `da9d4fd9abd571fd016ddb27da0428b10277010b23bb21e3678f8b9e96e1686e`.
- CMake binary license: BSD 3-clause, [preserved copyright](docs/licenses/CMake-Copyright.txt). The wheel also carries BSD/Apache license files for its packaging and dependency notices alongside the binary.
- These tools stay in ignored `.tools/` and are not plugin runtime dependencies.

## pluginval (independent development validator)

- Origin: [Tracktion/pluginval v1.0.2](https://github.com/Tracktion/pluginval/releases/tag/v1.0.2), source commit `6c4a03822836c90d6c7af1a47a63832d1b04dc1f`, published 2022-11-11. The stable pinned release is used as an additional observation, not a claim of current exhaustive host coverage.
- Official asset `pluginval_macOS.zip`, SHA-256 `a743a4546c16f4f4049dc8eee2c45c0c723693f76f82f1505ae9159649b54e6e`, 6,306,213 bytes. Universal arm64/x86_64 binary reports pluginval 1.0.2/JUCE 7.0.2. GitHub asset supplied no upstream digest; this digest records the exact downloaded HTTPS artifact.
- License: GPLv3, [preserved tagged license](docs/licenses/pluginval-LICENSE.txt). The tool remains under ignored `.tools/pluginval-1.0.2`; it is not linked into or distributed with the plugin. Its prebuilt format support does not add VST2 to this product.
- Validation results and explicit skipped checks belong in `docs/validation/M7.md` and measurement logs.

## Installed Apple development tools

Product/reference builds use Xcode 26.3, Apple Clang 17.0.0 (`clang-1700.6.4.2`) and macOS SDK 26.2. Additional core sanitizer checks use the separately installed Command Line Tools Apple Clang 21.0.0 (`clang-2100.1.1.101`) with SDK 26.5. Apple `auval` 1.10.0 supplies strict AU conformance testing, and `/usr/bin/codesign` supplies optional local ad-hoc bundle sealing. These tools/SDKs were already installed; none was downloaded, modified or included in the plugin runtime by this work. Exact scope, commands and the older sanitizer-runtime diagnosis are recorded in `docs/validation/SANITIZERS.md` and `docs/validation/AU_VALIDATION.md`.

## Installer build tools — 2026-12-06

- CPack is bundled with the recorded CMake 3.31.6 tool distribution and shares its
  preserved BSD 3-clause notice. Native packaging uses its NSIS, productbuild, DEB
  and STGZ generators. CPack is a build tool, not a plugin runtime dependency.
- macOS packages use the already installed Apple `pkgbuild` and `productbuild` tools.
  Package generation does not supply Developer ID signatures or notarization.
- Windows packaging uses the native runner's [NSIS](https://nsis.sourceforge.io/),
  observed version **3.10** on 2026-12-07 (minimum supported packaging tool version
  3.03). Its terms are documented in the [official NSIS license](https://nsis.sourceforge.io/License).
  It is a build-environment tool; no NSIS compiler is installed locally or included
  in the plugin runtime. Installer generation does not choose a product license.
- The attempted Linux ARM64 build used the official Ubuntu 22.04 image resolved to
  `ubuntu@sha256:b000e69a50ff940390233025e7a337fb8469b509e2334fa4d018ac30f3e18cdb`,
  distro GCC 11.4.0, and PyPI CMake 3.31.6. The build failed from host disk exhaustion
  during JUCE tool compilation, before a plugin/package was produced. The temporary
  container/image were removed. These build tools are not bundled into installers.
- Packages preserve the existing notices plus original FLAC, Vorbis, JPEG, PNG,
  zlib, HarfBuzz and SheenBidi license texts from the immutable JUCE source archive.
  No ML runtime, model weights or recordings are introduced.
- Native Linux x64 packaging on 2026-12-07 uses the GitHub-managed Ubuntu 22.04
  runner, GCC 11.4.0, Python 3.10.12 and CMake 3.31.6. Native Windows uses Server
  2022, MSVC 19.44.35230.0, Python 3.12.10 and CMake 3.31.6. Exact image versions,
  source revisions and observed installer checks are retained with the validation
  evidence. The macOS workflow explicitly selects installed Xcode 26.3 because the
  runner's default Xcode 16.4 lacks this project's C++20 `jthread`/`stop_token`.
  The observed macOS 15 ARM64 runner uses CMake 4.5.1 and Python 3.15.2;
  these managed build tools are not included in the plugin runtime.

## GitHub Actions (development validation and packaging)

- [actions/checkout](https://github.com/actions/checkout) at immutable commit `3d3c42e5aac5ba805825da76410c181273ba90b1` (resolved from `v7`); [MIT license at that revision](https://github.com/actions/checkout/blob/3d3c42e5aac5ba805825da76410c181273ba90b1/LICENSE).
- [actions/upload-artifact](https://github.com/actions/upload-artifact) at immutable commit `b7c566a772e6b6bfb58ed0dc250532a479d7789f` (resolved from `v6`); [MIT license at that revision](https://github.com/actions/upload-artifact/blob/b7c566a772e6b6bfb58ed0dc250532a479d7789f/LICENSE).
- These actions run on GitHub-hosted native runners; neither is linked into the product.
  Runner images are managed by GitHub, not immutable: workflows record actual image/tool
  versions. JUCE retains its immutable revision/archive digest. `windows.yml` uploads
  validation evidence; the new `installers.yml` can upload versioned development
  installers and their checksums as Actions artifacts. It does not publish a GitHub
  Release or upload private recordings. Observed packaging results are recorded in
  `docs/validation/INSTALLERS.md`.
