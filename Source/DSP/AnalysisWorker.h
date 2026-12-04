#pragma once
#include "Analyzer.h"
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
namespace voice_midi {
class AnalysisWorker {
public:
    AnalysisWorker();
    ~AnalysisWorker();
    AnalysisWorker(const AnalysisWorker&) = delete;
    AnalysisWorker& operator=(const AnalysisWorker&) = delete;
    bool request(CaptureController::ReadLease, std::uint64_t revision, AnalyzerSettings = {});
    void cancel();
    std::shared_ptr<const AnalysisResult> latest() const;
    bool busy() const noexcept { return busy_.load(); }
    float progress() const noexcept { return progress_.load(); }
    AnalysisError error() const noexcept { return error_.load(); }
private:
    struct Job {
        CaptureController::ReadLease audio;
        std::uint64_t revision{}, generation{};
        AnalyzerSettings settings;
        std::stop_token cancellation;
    };
    void run(std::stop_token);
    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::optional<Job> pending_;
    std::stop_source cancellation_;
    std::uint64_t generation_{};
    std::shared_ptr<const AnalysisResult> latest_;
    std::atomic<bool> busy_{};
    std::atomic<float> progress_{};
    std::atomic<AnalysisError> error_{AnalysisError::None};
    std::jthread thread_;
};
}
