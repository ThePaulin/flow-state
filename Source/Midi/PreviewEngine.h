#pragma once
#include "Core/Clip.h"
#include "Capture/CaptureController.h"
#include <array>
#include <atomic>
namespace voice_midi {
struct PreviewEvent { std::int64_t sample{}; std::uint64_t id{}; int pitch{}, velocity{}, voice{}; bool on{}; };
enum class PreviewIssue { None, TransportChanged, DeviceReset };
class PreviewEngine {
public:
    void prepare(SampleRate) noexcept; // Quiesced audio lifecycle.
    bool publish(const Clip&, Tempo previewTempo, bool loop, bool hostSync = false); // Application only.
    void start() noexcept { stop_.store(false); start_.store(true); }
    void stop() noexcept { start_.store(false); stop_.store(true); }
    bool playing() const noexcept { return playing_.load(); }
    std::uint64_t preparedRevision() const noexcept { return preparedRevision_.load(); }
    std::uint64_t stolenVoices() const noexcept { return stolen_.load(); }
    double positionBeats() const noexcept { return position_.load(); }
    PreviewIssue issue() const noexcept { return issue_.load(); }
    void process(float* left, float* right, int frames, const TransportSnapshot&, float gainDb) noexcept;
private:
    enum class BankState { Free, Writing, Queued, Active };
    struct Bank {
        std::array<PreviewEvent, maxRenderedNotes * 2> events;
        std::size_t count{};
        SampleRate rate;
        Tempo tempo;
        std::int64_t length{};
        std::uint64_t revision{};
        bool loop{}, hostSync{};
        std::atomic<BankState> state{BankState::Free};
    };
    struct Voice { bool active{}, release{}; int pitch{}, channel{}; std::uint64_t id{}, age{}; double phase{}, increment{}, envelope{}, level{}; };
    void panic() noexcept;
    void event(const PreviewEvent&) noexcept;
    std::array<Bank, 2> banks_;
    std::array<Voice, 16> voices_{};
    std::atomic<int> queued_{-1};
    int active_{-1};
    std::atomic<double> rate_{};
    std::atomic<double> position_{};
    std::atomic<PreviewIssue> issue_{PreviewIssue::None};
    std::atomic<bool> start_{}, stop_{}, playing_{};
    std::atomic<std::uint64_t> preparedRevision_{}, stolen_{};
    std::int64_t cursor_{}, wait_{};
    std::size_t nextEvent_{};
    std::uint64_t age_{};
    double attackStep_{}, releaseStep_{}, gain_{}, gainSmoothing_{};
    bool hostSync_{};
    TransportSnapshot previous_;
    int previousFrames_{};
};
}
