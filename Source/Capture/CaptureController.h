#pragma once
#include "Core/MusicalTime.h"
#include "SpscQueue.h"
#include <array>
#include <atomic>
#include <optional>
#include <span>
#include <vector>

namespace voice_midi {
struct TransportSnapshot {
    std::optional<std::int64_t> samplePosition;
    std::optional<double> ppq, bpm, lastBarPpq;
    std::optional<Meter> meter;
    std::optional<bool> playing;
    bool canSync() const noexcept;
};
struct CaptureConfig {
    int bars{4};
    Tempo tempo{120};
    Meter meter{};
    bool hostSync{}, countIn{};
    int inputChannel{};
};
enum class CaptureState { Idle, Armed, Recording, Pending, Ready, Error };
enum class CaptureIssue { None, UnsupportedRate, UnsupportedTiming, Busy, Stopped, TransportChanged, DeviceReset, Backpressure, NoInput, CallbacksSuspended };
enum class SlotState { Free, Writing, Frozen, Reading, Retained, RetainedReading };
struct CaptureMetadata {
    std::uint64_t takeId{};
    CaptureConfig config;
    SampleRate rate;
    SampleCount frames, plannedFrames;
    QuarterNotes actualBeats, plannedBeats;
    std::optional<double> hostStartPpq;
    std::optional<std::int64_t> hostStartSample;
    CaptureIssue interruption{CaptureIssue::None};
    std::uint64_t nonFiniteSamples{}, clippedSamples{};
};
struct CaptureStatus {
    CaptureState state;
    CaptureIssue issue;
    std::int64_t capturedFrames;
    float peak;
    bool hostAvailable;
    int retainedSlot;
};
class CaptureController {
public:
    // prepare/release are non-audio lifecycle calls, after callbacks have quiesced.
    bool prepare(SampleRate);
    void release() noexcept;
    // A single application thread submits commands. Stop cannot be lost to a full queue.
    bool arm(CaptureConfig, std::uint64_t takeId) noexcept;
    void stop(CaptureIssue reason = CaptureIssue::Stopped) noexcept { stopRequested_.store(reason, std::memory_order_release); }
    bool accept(int slot, std::uint64_t takeId) noexcept;
    bool discard(int slot, std::uint64_t takeId) noexcept;
    bool reset(std::uint64_t requestId = 0) noexcept { return submit({CommandKind::Reset, {}, requestId, -1}); }
    std::uint64_t resetAcknowledged() const noexcept { return resetAck_.load(std::memory_order_acquire); }
    std::uint64_t armAcknowledged() const noexcept { return armAck_.load(std::memory_order_acquire); }
    // Audio thread only. Empty input with a nonzero frame count is a routing error.
    void process(const float* left, const float* right, int channels, int frames,
                 const TransportSnapshot&) noexcept;
    CaptureStatus status() const noexcept;
    void setInputChannel(int channel) noexcept { meterChannel_.store(channel == 1 ? 1 : 0); }

    // Lease guards frozen/retained storage against reuse. Reader releases before
    // submitting Accept/Discard. A new acceptance waits if the retained take is read.
    class ReadLease {
    public:
        ReadLease() = default;
        ReadLease(const ReadLease&) = delete;
        ReadLease& operator=(const ReadLease&) = delete;
        ReadLease(ReadLease&&) noexcept;
        ReadLease& operator=(ReadLease&&) noexcept;
        ~ReadLease();
        explicit operator bool() const noexcept { return owner_ != nullptr; }
        const CaptureMetadata& metadata() const noexcept;
        std::span<const float> audio() const noexcept;
        int slot() const noexcept { return slot_; }
        void reset() noexcept;
    private:
        friend class CaptureController;
        ReadLease(CaptureController* owner, int slot, SlotState restore) : owner_(owner), slot_(slot), restore_(restore) {}
        CaptureController* owner_{};
        int slot_{};
        SlotState restore_{};
    };
    ReadLease readPending() noexcept;
    ReadLease readRetained() noexcept;
private:
    struct Slot {
        std::vector<float> samples;
        CaptureMetadata metadata;
        std::atomic<SlotState> state{SlotState::Free};
    };
    enum class CommandKind { Arm, Accept, Discard, Reset };
    struct Command { CommandKind kind{}; CaptureConfig config; std::uint64_t takeId{}; int slot{-1}; };
    bool submit(Command) noexcept;
    void execute(const Command&, const TransportSnapshot&) noexcept;
    void finish(CaptureIssue) noexcept;
    void publish(CaptureState, CaptureIssue = CaptureIssue::None) noexcept;
    bool continuous(const TransportSnapshot&) const noexcept;
    std::array<Slot, 2> slots_;
    SpscQueue<Command, 17> commands_;
    std::atomic<CaptureIssue> stopRequested_{CaptureIssue::None};
    std::atomic<bool> overflow_{};
    std::atomic<CaptureState> state_{CaptureState::Idle};
    std::atomic<CaptureIssue> issue_{CaptureIssue::None};
    std::atomic<std::int64_t> captured_{};
    std::atomic<float> peak_{};
    std::atomic<bool> hostAvailable_{};
    std::atomic<int> retained_{-1};
    std::atomic<int> meterChannel_{};
    std::atomic<std::uint64_t> resetAck_{}, armAck_{};
    SampleRate rate_{};
    int writing_{-1};
    std::int64_t waitSamples_{};
    double startPpq_{};
    TransportSnapshot previous_;
    int previousFrames_{};
    bool havePrevious_{};
};
}
