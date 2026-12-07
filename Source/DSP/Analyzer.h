#pragma once
#include "Capture/CaptureController.h"
#include "Core/Clip.h"
#include <atomic>
#include <array>
#include <functional>
#include <span>
#include <stop_token>
#include <vector>
namespace voice_midi {
inline constexpr double analysisRate = 22050;
inline constexpr int analysisWindow = 2048, analysisHop = 220;
struct AnalyzerSettings { double minHz{65}, maxHz{1200}; };
struct PitchFrame {
    Seconds time;
    double frequency{}, midiPitch{}, periodicity{}, rms{};
    bool voiced{}, padded{};
};
struct PitchScratch {
    std::array<double, analysisWindow> frame{};
    std::array<double, 350> cmnd{};
};
// Worker-only, fixed-size YIN window; shared by offline and streaming analysis.
PitchFrame detectPitchWindow(std::span<const float, analysisWindow>, PitchScratch&,
                             double minHz = 65, double maxHz = 1200);
struct RawNote {
    std::uint64_t id{};
    SampleCount startSample, endSample;
    Seconds start, end;
    double continuousPitch{}, periodicity{}, voicedCoverage{}, rms{};
    int pitch{}, velocity{};
    bool lowConfidence{}, clipped{}, partial{};
};
enum class AnalysisError { None, InvalidInput, Cancelled, CapacityExceeded, NoReliableNotes };
struct AnalysisResult {
    std::uint64_t takeId{}, revision{};
    static constexpr int analyzerVersion = 1;
    AnalysisError error{AnalysisError::None};
    std::vector<PitchFrame> frames;
    std::vector<RawNote> notes;
    Clip clip;
};
// All routines are worker-only and keep the source span untouched. Cancellation
// is polled per output chunk and pitch frame; progress publication is atomic.
std::vector<float> prepareAudio(std::span<const float>, SampleRate, std::stop_token = {});
AnalysisResult analyze(std::span<const float>, const CaptureMetadata&, std::uint64_t revision,
                       AnalyzerSettings = {}, std::stop_token = {}, std::atomic<float>* progress = nullptr);
}
