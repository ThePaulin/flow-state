#include "LiveMidiEngine.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <numbers>

namespace voice_midi {
LivePitchStream::LivePitchStream(double rate) : step_(rate / analysisRate), pole_(std::exp(-2 * std::numbers::pi * 30 / rate)) {
    // Same project-owned 129-tap Blackman sinc as offline preparation, causal
    // here: 64 source samples of filter delay, 256 fractional phases.
    const double cutoff = .45 * analysisRate / rate;
    for (std::size_t phase = 0; phase < kernels_.size(); ++phase) {
        const double fraction = static_cast<double>(phase) / static_cast<double>(kernels_.size());
        double sum = 0;
        for (int tap = 0; tap < 129; ++tap) {
            const double x = tap - 64 - fraction;
            const double window = .42 + .5 * std::cos(std::numbers::pi * x / 65) + .08 * std::cos(2 * std::numbers::pi * x / 65);
            const double value = (std::abs(x) < 1e-12 ? 2 * cutoff : std::sin(2 * std::numbers::pi * cutoff * x) / (std::numbers::pi * x)) * window;
            kernels_[phase][static_cast<std::size_t>(tap)] = static_cast<float>(value); sum += value;
        }
        for (auto& value : kernels_[phase]) value = static_cast<float>(value / sum);
    }
}
void LivePitchStream::reset(std::int64_t start) noexcept {
    source_ = start; nextOutput_ = static_cast<double>(start);
    history_.fill(0); ring_.fill(0); highpass_ = previous_ = 0;
    historyAt_ = windowAt_ = filled_ = hop_ = stable_ = release_ = 0;
    active_ = candidate_ = -1;
}
bool LivePitchStream::push(float sample, LiveDecision& result) noexcept {
    const double clean = std::isfinite(sample) ? sample : 0;
    highpass_ = pole_ * (highpass_ + clean - previous_); previous_ = clean;
    history_[static_cast<std::size_t>(historyAt_)] = static_cast<float>(highpass_);
    bool ready = false;
    if (static_cast<double>(source_) >= nextOutput_) {
        const auto phase = static_cast<std::size_t>(std::clamp((static_cast<double>(source_) - nextOutput_) * 256, 0.0, 255.0));
        double filtered = 0;
        for (int tap = 0; tap < 129; ++tap)
            filtered += history_[static_cast<std::size_t>((historyAt_ - tap + 129) % 129)] * kernels_[phase][static_cast<std::size_t>(tap)];
        nextOutput_ += step_;
        ring_[static_cast<std::size_t>(windowAt_)] = static_cast<float>(filtered);
        windowAt_ = (windowAt_ + 1) % analysisWindow;
        filled_ = std::min(filled_ + 1, analysisWindow);
        if (++hop_ >= analysisHop && filled_ == analysisWindow) {
            hop_ = 0;
            for (int i = 0; i < analysisWindow; ++i) window_[static_cast<std::size_t>(i)] = ring_[static_cast<std::size_t>((windowAt_ + i) % analysisWindow)];
            const auto frame = detectPitchWindow(window_, scratch_);
            // Conservative fixed live gate (-50 dBFS), 3 dB exit hysteresis.
            const bool good = frame.frequency > 0 && frame.periodicity >= (active_ >= 0 ? .65 : .80)
                && frame.rms >= (active_ >= 0 ? .00224 : .00316);
            if (good) {
                release_ = 0;
                const int pitch = std::clamp(static_cast<int>(std::lround(frame.midiPitch)), 0, 127);
                if (active_ < 0 || std::abs(frame.midiPitch - active_) >= .70) {
                    if (candidate_ != pitch) { candidate_ = pitch; stable_ = 0; }
                    if (++stable_ >= (active_ < 0 ? 3 : 4)) { active_ = pitch; stable_ = 0; }
                } else { candidate_ = -1; stable_ = 0; }
            } else {
                candidate_ = -1; stable_ = 0;
                if (++release_ >= 4) active_ = -1;
            }
            const double db = 20 * std::log10(std::max(frame.rms, 1e-12));
            result = {0, source_, active_, std::clamp(static_cast<int>(std::lround(40 + (db + 48) * 70 / 36)), 1, 127)};
            ready = true;
        }
    }
    historyAt_ = (historyAt_ + 1) % 129; ++source_;
    return ready;
}
LiveMidiEngine::~LiveMidiEngine() { release(); }
void LiveMidiEngine::release() {
    worker_.request_stop();
    if (worker_.joinable()) worker_.join();
    supported_ = false;
    requestReset(); // Preserve the outgoing note until a callback can close it.
}
void LiveMidiEngine::prepare(double rate) {
    release();
    Chunk chunk; while (input_.pop(chunk)) {}
    LiveDecision decision; while (output_.pop(decision)) {}
    supported_ = isSupported(SampleRate{rate}); rate_ = supported_ ? rate : 48000;
    if (!supported_) return;
    worker_ = std::jthread([this, rate](std::stop_token stop) {
        LivePitchStream stream(rate);
        std::uint64_t generation = 0;
        Chunk block;
        while (!stop.stop_requested()) {
            if (!input_.pop(block)) { std::this_thread::sleep_for(std::chrono::milliseconds(1)); continue; }
            if (block.generation != generation) { generation = block.generation; stream.reset(block.start); }
            for (int i = 0; i < block.size && !stop.stop_requested(); ++i) {
                LiveDecision result;
                if (!stream.push(block.samples[static_cast<std::size_t>(i)], result)) continue;
                result.generation = generation;
                if (!output_.push(result)) { workerFailure_.store(generation, std::memory_order_release); break; }
            }
        }
    });
}
void LiveMidiEngine::resetAudio(std::span<LiveMidiEvent> output, std::size_t& count) noexcept {
    if (active_ >= 0 && count < output.size()) output[count++] = {0, active_, 0, false};
    active_ = -1; pending_.reset(); ++generation_; lastDecision_ = clock_;
}
std::size_t LiveMidiEngine::process(const float* input, int frames, bool enabled, int inputChannel, std::span<LiveMidiEvent> output) noexcept {
    if (frames <= 0 || output.size() < 2) return 0;
    std::size_t count = 0;
    const int originalPitch = active_;
    enabled = enabled && supported_ && input != nullptr;
    const auto reset = resetRequest_.load(std::memory_order_relaxed);
    if (reset != observedReset_ || enabled != enabled_ || channel_ != inputChannel) {
        resetAudio(output, count); observedReset_ = reset; enabled_ = enabled; channel_ = inputChannel;
        overloaded_.store(false, std::memory_order_relaxed);
    }
    const auto fail = [&] {
        count = 0; // Discard this block's unsent changes before closing the host note.
        if (originalPitch >= 0) output[count++] = {0, originalPitch, 0, false};
        active_ = -1; resetAudio(output, count); overloaded_.store(true, std::memory_order_relaxed);
    };
    if (workerFailure_.load(std::memory_order_acquire) == generation_) fail();
    if (enabled) {
        for (int start = 0; start < frames; start += 256) {
            Chunk block; block.generation = generation_; block.start = clock_ + start; block.size = std::min(256, frames - start);
            for (int i = 0; i < block.size; ++i) block.samples[static_cast<std::size_t>(i)] = input[start + i];
            if (!input_.push(block)) { fail(); break; }
        }
    }
    // Decisions receive a fixed 50 ms scheduling allowance for worker jitter.
    // They are never backdated into audio already delivered to the host.
    const auto allowance = static_cast<std::int64_t>(rate_ * .050);
    const auto end = clock_ + frames;
    for (int inspected = 0; inspected < 128; ++inspected) {
        if (!pending_) { LiveDecision decision; if (!output_.pop(decision)) break; pending_ = decision; }
        const auto decision = *pending_;
        if (!enabled || decision.generation != generation_) { pending_.reset(); continue; }
        const auto at = decision.sample + allowance;
        if (at >= end) break;
        pending_.reset();
        if (at < clock_ - static_cast<std::int64_t>(rate_ * .025)) { fail(); break; }
        lastDecision_ = clock_;
        if (decision.pitch == active_) continue;
        if (count + 3 > output.size()) { fail(); break; }
        const int offset = static_cast<int>(std::max<std::int64_t>(0, at - clock_));
        if (active_ >= 0) output[count++] = {offset, active_, 0, false};
        active_ = decision.pitch;
        if (active_ >= 0) output[count++] = {offset, active_, decision.velocity, true};
    }
    if (enabled && clock_ - lastDecision_ > static_cast<std::int64_t>(rate_ * .250)) fail();
    clock_ = end;
    return count;
}
}
