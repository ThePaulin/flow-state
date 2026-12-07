#pragma once
#include "Analyzer.h"
#include "Capture/SpscQueue.h"
#include <thread>

namespace voice_midi {
struct LiveDecision {
    std::uint64_t generation{};
    std::int64_t sample{};
    int pitch{-1}, velocity{};
};
struct LiveMidiEvent { int offset{}, pitch{}, velocity{}; bool on{}; };
// Synchronous worker-side stream, also usable by deterministic synthetic tests.
class LivePitchStream {
public:
    explicit LivePitchStream(double rate);
    void reset(std::int64_t start = 0) noexcept;
    // Returns a decision every 220 analysis samples after a full causal window.
    bool push(float sample, LiveDecision&) noexcept;
private:
    double step_, nextOutput_{}, highpass_{}, previous_{}, pole_;
    std::int64_t source_{};
    std::array<std::array<float,129>,256> kernels_{};
    std::array<float,129> history_{};
    std::array<float,analysisWindow> ring_{}, window_{};
    PitchScratch scratch_;
    int historyAt_{}, windowAt_{}, filled_{}, hop_{}, active_{-1}, candidate_{-1}, stable_{}, release_{};
};
// Audio-side copy/scheduling only; detector and resampling run on a joined worker.
class LiveMidiEngine {
public:
    ~LiveMidiEngine();
    void prepare(double rate); // Quiesced lifecycle only.
    void release();
    void requestReset() noexcept { resetRequest_.fetch_add(1, std::memory_order_relaxed); }
    std::size_t process(const float*, int frames, bool enabled, int inputChannel,
                        std::span<LiveMidiEvent> output) noexcept;
    bool overloaded() const noexcept { return overloaded_.load(std::memory_order_relaxed); }
private:
    struct Chunk {
        std::uint64_t generation{};
        std::int64_t start{};
        int size{};
        std::array<float,256> samples{};
    };
    void resetAudio(std::span<LiveMidiEvent>, std::size_t&) noexcept;
    SpscQueue<Chunk,64> input_;
    SpscQueue<LiveDecision,128> output_;
    std::jthread worker_;
    std::atomic<std::uint64_t> workerFailure_{}, resetRequest_{};
    std::atomic<bool> overloaded_{};
    double rate_{};
    std::int64_t clock_{}, lastDecision_{};
    std::uint64_t generation_{1}, observedReset_{};
    int active_{-1}, channel_{};
    bool enabled_{}, supported_{};
    std::optional<LiveDecision> pending_;
};
}
