#include "AnalysisWorker.h"
namespace voice_midi {
AnalysisWorker::AnalysisWorker() : thread_([this](std::stop_token stop) { run(stop); }) {}
AnalysisWorker::~AnalysisWorker() {
    cancel(); thread_.request_stop(); wake_.notify_all();
    if (thread_.joinable()) thread_.join();
}
bool AnalysisWorker::request(CaptureController::ReadLease audio, std::uint64_t revision, AnalyzerSettings settings) {
    if (!audio || revision == 0) return false;
    std::lock_guard lock(mutex_);
    ++generation_; cancellation_.request_stop(); cancellation_ = std::stop_source{};
    pending_ = Job{std::move(audio), revision, generation_, settings, cancellation_.get_token()};
    busy_.store(true); progress_.store(0); error_.store(AnalysisError::None); wake_.notify_one(); return true;
}
void AnalysisWorker::cancel() {
    std::lock_guard lock(mutex_);
    ++generation_; cancellation_.request_stop(); pending_.reset(); busy_.store(false);
}
std::shared_ptr<const AnalysisResult> AnalysisWorker::latest() const { std::lock_guard lock(mutex_); return latest_; }
void AnalysisWorker::run(std::stop_token stop) {
    for (;;) {
        std::optional<Job> job;
        {
            std::unique_lock lock(mutex_);
            wake_.wait(lock, [&] { return stop.stop_requested() || pending_.has_value(); });
            if (stop.stop_requested()) return;
            job = std::move(pending_); pending_.reset();
        }
        std::shared_ptr<AnalysisResult> result;
        try {
            result = std::make_shared<AnalysisResult>();
            *result = analyze(job->audio.audio(), job->audio.metadata(), job->revision, job->settings, job->cancellation, &progress_);
        } catch (...) {
            if (result) { result->takeId = job->audio.metadata().takeId; result->revision = job->revision; result->error = AnalysisError::CapacityExceeded; }
        }
        job->audio.reset(); // Publish storage retirement before the result is visible.
        std::lock_guard lock(mutex_);
        if (job->generation == generation_ && !stop.stop_requested() && !job->cancellation.stop_requested()) {
            error_.store(result ? result->error : AnalysisError::CapacityExceeded);
            if (result) latest_ = std::move(result);
            busy_.store(false);
        }
    }
}
}
