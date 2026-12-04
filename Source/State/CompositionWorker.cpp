#include "CompositionWorker.h"
namespace voice_midi {
CompositionWorker::CompositionWorker() : thread_([this](std::stop_token stop) {
    while (!stop.stop_requested()) {
        std::optional<Session> session;
        std::uint64_t generation{};
        {
            std::unique_lock lock(mutex_);
            wake_.wait(lock,[&] { return stop.stop_requested() || pending_.has_value(); });
            if (stop.stop_requested()) return;
            session = std::move(pending_); pending_.reset(); generation = generation_;
        }
        std::shared_ptr<PreparedComposition> result;
        try {
            result = std::make_shared<PreparedComposition>(); result->session = std::move(*session);
            result->rendered = render(result->session);
            if (result->rendered.valid) result->state = encodeSession(result->session);
        } catch (...) { result.reset(); }
        std::lock_guard lock(mutex_);
        if (generation == generation_ && !stop.stop_requested()) {
            failed_.store(!result || !result->rendered.valid || result->state.empty());
            if (!failed_.load()) latest_ = std::move(result);
        }
    }
}) {}
CompositionWorker::~CompositionWorker() { thread_.request_stop(); wake_.notify_all(); if (thread_.joinable()) thread_.join(); }
void CompositionWorker::request(Session s) { std::lock_guard lock(mutex_); pending_ = std::move(s); ++generation_; failed_.store(false); wake_.notify_one(); }
void CompositionWorker::cancel() { std::lock_guard lock(mutex_); pending_.reset(); ++generation_; }
std::shared_ptr<const PreparedComposition> CompositionWorker::latest() const { std::lock_guard lock(mutex_); return latest_; }
}
