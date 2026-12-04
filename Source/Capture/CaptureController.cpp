#include "CaptureController.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace voice_midi {
static_assert(std::atomic<float>::is_always_lock_free && std::atomic<std::int64_t>::is_always_lock_free);
bool TransportSnapshot::canSync() const noexcept {
    if (!ppq || !bpm || !meter || !lastBarPpq || !playing || !*playing) return false;
    const auto bar = barLength(*meter);
    return std::isfinite(*ppq) && isSupported(Tempo{*bpm}) && bar
        && std::isfinite(*lastBarPpq) && *lastBarPpq <= *ppq + 1e-9
        && *ppq - *lastBarPpq < bar->value + 1e-9;
}
bool CaptureController::prepare(SampleRate rate) {
    release();
    rate_ = rate;
    if (!isSupported(rate)) { publish(CaptureState::Error, CaptureIssue::UnsupportedRate); return false; }
    // Fixed 120 s at the maximum supported rate; device changes retain old audio.
    // Both allocations occur here, never from process(). Strong failure guarantee.
    try {
        for (auto& slot : slots_)
            if (slot.samples.empty()) slot.samples.resize(120U * 96000U);
    } catch (...) { publish(CaptureState::Error, CaptureIssue::Busy); return false; }
    if (state_.load() != CaptureState::Pending)
        publish(retained_.load() >= 0 ? CaptureState::Ready : CaptureState::Idle);
    return true;
}
void CaptureController::release() noexcept {
    // The host guarantees callbacks have quiesced. Drain final decisions at this
    // consumer handoff so an already requested Reset need not await resumption.
    process(nullptr,nullptr,0,0,{});
    if (writing_ >= 0) finish(CaptureIssue::DeviceReset);
    havePrevious_ = false;
}
bool CaptureController::submit(Command command) noexcept {
    if (commands_.push(command)) return true;
    overflow_.store(true, std::memory_order_release);
    return false;
}
bool CaptureController::arm(CaptureConfig config, std::uint64_t takeId) noexcept {
    if (!captureLength(config.bars, config.meter) || !isSupported(config.tempo)
        || config.inputChannel < 0 || config.inputChannel > 1 || takeId == 0
        || takeId == std::numeric_limits<std::uint64_t>::max()) return false;
    return submit({CommandKind::Arm, config, takeId, -1});
}
bool CaptureController::accept(int slot, std::uint64_t id) noexcept { return submit({CommandKind::Accept, {}, id, slot}); }
bool CaptureController::discard(int slot, std::uint64_t id) noexcept { return submit({CommandKind::Discard, {}, id, slot}); }
void CaptureController::publish(CaptureState state, CaptureIssue issue) noexcept {
    issue_.store(issue, std::memory_order_relaxed);
    state_.store(state, std::memory_order_release);
}
void CaptureController::execute(const Command& command, const TransportSnapshot& host) noexcept {
    if (command.kind == CommandKind::Reset) {
        finish(CaptureIssue::Stopped);
        bool busy = false;
        for (int i = 0; i < 2; ++i) {
            auto& slot = slots_[static_cast<std::size_t>(i)];
            auto state = slot.state.load(std::memory_order_acquire);
            if (state == SlotState::Frozen || state == SlotState::Retained) {
                if (!slot.state.compare_exchange_strong(state, SlotState::Free, std::memory_order_acq_rel)) busy = true;
                else if (retained_.load() == i) retained_.store(-1);
            } else if (state != SlotState::Free) busy = true;
        }
        if (busy) issue_.store(CaptureIssue::Busy);
        else { captured_.store(0); publish(CaptureState::Idle); resetAck_.store(command.takeId,std::memory_order_release); }
        return;
    }
    if (command.kind != CommandKind::Arm) {
        if (command.slot < 0 || command.slot >= 2) return;
        auto& slot = slots_[static_cast<std::size_t>(command.slot)];
        if (slot.state.load(std::memory_order_acquire) != SlotState::Frozen || slot.metadata.takeId != command.takeId) return;
        if (command.kind == CommandKind::Discard) {
            auto expected = SlotState::Frozen;
            if (!slot.state.compare_exchange_strong(expected, SlotState::Free, std::memory_order_acq_rel)) return;
        } else {
            const int old = retained_.load();
            if (old >= 0) {
                auto expected = SlotState::Retained;
                if (!slots_[static_cast<std::size_t>(old)].state.compare_exchange_strong(expected, SlotState::Free, std::memory_order_acq_rel)) {
                    issue_.store(CaptureIssue::Busy); return;
                }
            }
            auto expected = SlotState::Frozen;
            if (!slot.state.compare_exchange_strong(expected, SlotState::Retained, std::memory_order_acq_rel)) {
                // Reader acquired after initial check: restore the old accepted slot.
                if (old >= 0) slots_[static_cast<std::size_t>(old)].state.store(SlotState::Retained, std::memory_order_release);
                issue_.store(CaptureIssue::Busy); return;
            }
            retained_.store(command.slot, std::memory_order_release);
        }
        publish(retained_.load() >= 0 ? CaptureState::Ready : CaptureState::Idle);
        return;
    }
    if (writing_ >= 0) { issue_.store(CaptureIssue::Busy); return; }
    for (const auto& slot : slots_) {
        const auto state = slot.state.load(std::memory_order_acquire);
        if (state == SlotState::Frozen || state == SlotState::Reading) { issue_.store(CaptureIssue::Busy); return; }
    }
    if (!isSupported(rate_)) { publish(CaptureState::Error, CaptureIssue::UnsupportedRate); return; }
    auto config = command.config;
    if (config.hostSync) {
        if (!host.canSync()) { publish(CaptureState::Error, CaptureIssue::UnsupportedTiming); return; }
        config.tempo = {*host.bpm}; config.meter = *host.meter;
    }
    const auto clock = Timebase::create(rate_, config.tempo);
    const auto beats = captureLength(config.bars, config.meter);
    const auto planned = clock && beats ? clock->toSamples(*beats) : std::nullopt;
    if (!planned || planned->value > static_cast<std::int64_t>(120 * rate_.value)) {
        publish(CaptureState::Error, CaptureIssue::UnsupportedTiming); return;
    }
    for (int i = 0; i < 2; ++i) {
        auto& slot = slots_[static_cast<std::size_t>(i)];
        auto expected = SlotState::Free;
        if (slot.samples.size() < static_cast<std::size_t>(planned->value)
            || !slot.state.compare_exchange_strong(expected, SlotState::Writing, std::memory_order_acq_rel)) continue;
        slot.metadata = {};
        slot.metadata.takeId = command.takeId; slot.metadata.config = config; slot.metadata.rate = rate_;
        slot.metadata.plannedFrames = *planned; slot.metadata.plannedBeats = *beats;
        writing_ = i; captured_.store(0);
        waitSamples_ = config.countIn ? clock->toSamples(*barLength(config.meter))->value : 0;
        if (config.hostSync) startPpq_ = *host.lastBarPpq + barLength(config.meter)->value;
        havePrevious_ = false;
        publish(CaptureState::Armed);
        return;
    }
    issue_.store(CaptureIssue::Busy);
}
bool CaptureController::continuous(const TransportSnapshot& host) const noexcept {
    if (!host.canSync()) return false;
    const auto& config = slots_[static_cast<std::size_t>(writing_)].metadata.config;
    if (std::abs(*host.bpm - config.tempo.bpm) > 0.01
        || host.meter->numerator != config.meter.numerator || host.meter->denominator != config.meter.denominator) return false;
    if (!havePrevious_) return true;
    // Quarter-note tolerance covers host floating-point PPQ rounding; at least 2 samples.
    const double samplesPerBeat = rate_.value * 60.0 / config.tempo.bpm;
    const double tolerance = std::max(2.0, 0.001 * samplesPerBeat);
    if (host.samplePosition && previous_.samplePosition) {
        const long double delta = static_cast<long double>(*host.samplePosition)
            - static_cast<long double>(*previous_.samplePosition) - previousFrames_;
        if (std::abs(delta) > tolerance) return false;
    }
    const double expectedPpq = *previous_.ppq + previousFrames_ / samplesPerBeat;
    return std::abs(*host.ppq - expectedPpq) * samplesPerBeat <= tolerance;
}
void CaptureController::finish(CaptureIssue reason) noexcept {
    if (writing_ < 0) return;
    auto& slot = slots_[static_cast<std::size_t>(writing_)];
    slot.metadata.interruption = reason;
    slot.metadata.actualBeats = *Timebase::create(slot.metadata.rate, slot.metadata.config.tempo)->toBeats(slot.metadata.frames);
    const bool hasAudio = slot.metadata.frames.value > 0;
    slot.state.store(hasAudio ? SlotState::Frozen : SlotState::Free, std::memory_order_release);
    writing_ = -1; havePrevious_ = false;
    publish(hasAudio ? CaptureState::Pending : (retained_.load() >= 0 ? CaptureState::Ready : CaptureState::Idle), reason);
}
void CaptureController::process(const float* left, const float* right, int channels, int frames,
                                const TransportSnapshot& host) noexcept {
    hostAvailable_.store(host.canSync(), std::memory_order_relaxed);
    Command command;
    // A bounded number of commands even when the producer floods the queue.
    for (int i = 0; i < 16 && commands_.pop(command); ++i) {
        execute(command, host);
        if (command.kind == CommandKind::Arm) armAck_.store(command.takeId,std::memory_order_release);
    }
    if (overflow_.exchange(false, std::memory_order_acq_rel)) {
        if (writing_ >= 0) finish(CaptureIssue::Backpressure);
        else issue_.store(CaptureIssue::Backpressure);
    }
    const auto stopReason = stopRequested_.exchange(CaptureIssue::None, std::memory_order_acq_rel);
    if (stopReason != CaptureIssue::None) finish(stopReason);
    if (frames <= 0) { peak_.store(0); return; }
    const int selected = writing_ >= 0 ? slots_[static_cast<std::size_t>(writing_)].metadata.config.inputChannel : meterChannel_.load();
    const auto* input = selected == 0 ? left : right;
    float peak = 0;
    if (input && channels > selected)
        for (int i = 0; i < frames; ++i) if (std::isfinite(input[i])) peak = std::max(peak, std::abs(input[i]));
    peak_.store(peak, std::memory_order_relaxed);
    if (writing_ < 0) return;
    if (!input || channels <= selected) { finish(CaptureIssue::NoInput); return; }
    auto& slot = slots_[static_cast<std::size_t>(writing_)];
    const auto& config = slot.metadata.config;
    if (config.hostSync && !continuous(host)) { finish(CaptureIssue::TransportChanged); return; }
    int offset = 0;
    if (state_.load(std::memory_order_relaxed) == CaptureState::Armed) {
        if (config.hostSync) {
            const double delta = (startPpq_ - *host.ppq) * rate_.value * 60.0 / config.tempo.bpm;
            if (!std::isfinite(delta) || delta < -2.0) { finish(CaptureIssue::TransportChanged); return; }
            offset = delta >= frames ? frames : static_cast<int>(std::max(0.0, std::floor(delta + 0.5)));
        } else {
            offset = static_cast<int>(std::min<std::int64_t>(waitSamples_, frames));
            waitSamples_ -= offset;
        }
        if (offset < frames) {
            if (config.hostSync) {
                slot.metadata.hostStartPpq = startPpq_;
                if (host.samplePosition && *host.samplePosition <= std::numeric_limits<std::int64_t>::max() - offset)
                    slot.metadata.hostStartSample = *host.samplePosition + offset;
            }
            publish(CaptureState::Recording);
        }
    }
    if (state_.load(std::memory_order_relaxed) == CaptureState::Recording) {
        const auto count = std::min<std::int64_t>(frames - offset, slot.metadata.plannedFrames.value - slot.metadata.frames.value);
        for (std::int64_t i = 0; i < count; ++i) {
            float sample = input[offset + i];
            if (!std::isfinite(sample)) { sample = 0; ++slot.metadata.nonFiniteSamples; }
            if (std::abs(sample) >= 0.999f) ++slot.metadata.clippedSamples;
            slot.samples[static_cast<std::size_t>(slot.metadata.frames.value + i)] = sample;
        }
        slot.metadata.frames.value += count;
        captured_.store(slot.metadata.frames.value, std::memory_order_relaxed);
        if (slot.metadata.frames.value == slot.metadata.plannedFrames.value) { finish(CaptureIssue::None); return; }
    }
    previous_ = host; previousFrames_ = frames; havePrevious_ = true;
}
CaptureStatus CaptureController::status() const noexcept {
    return {state_.load(std::memory_order_acquire), issue_.load(), captured_.load(), peak_.load(), hostAvailable_.load(), retained_.load()};
}
CaptureController::ReadLease CaptureController::readPending() noexcept {
    for (int i = 0; i < 2; ++i) {
        auto expected = SlotState::Frozen;
        if (slots_[static_cast<std::size_t>(i)].state.compare_exchange_strong(expected, SlotState::Reading, std::memory_order_acq_rel))
            return {this, i, SlotState::Frozen};
    }
    return {};
}
CaptureController::ReadLease CaptureController::readRetained() noexcept {
    const int i = retained_.load(std::memory_order_acquire);
    if (i < 0) return {};
    auto expected = SlotState::Retained;
    if (slots_[static_cast<std::size_t>(i)].state.compare_exchange_strong(expected, SlotState::RetainedReading, std::memory_order_acq_rel))
        return {this, i, SlotState::Retained};
    return {};
}
CaptureController::ReadLease::ReadLease(ReadLease&& other) noexcept { *this = std::move(other); }
CaptureController::ReadLease& CaptureController::ReadLease::operator=(ReadLease&& other) noexcept {
    if (this != &other) { reset(); owner_ = std::exchange(other.owner_, nullptr); slot_ = other.slot_; restore_ = other.restore_; }
    return *this;
}
CaptureController::ReadLease::~ReadLease() { reset(); }
void CaptureController::ReadLease::reset() noexcept {
    if (owner_) { owner_->slots_[static_cast<std::size_t>(slot_)].state.store(restore_, std::memory_order_release); owner_ = nullptr; }
}
const CaptureMetadata& CaptureController::ReadLease::metadata() const noexcept { return owner_->slots_[static_cast<std::size_t>(slot_)].metadata; }
std::span<const float> CaptureController::ReadLease::audio() const noexcept {
    const auto& slot = owner_->slots_[static_cast<std::size_t>(slot_)];
    return {slot.samples.data(), static_cast<std::size_t>(slot.metadata.frames.value)};
}
}
