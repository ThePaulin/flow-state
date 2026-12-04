#pragma once
#include "SessionCodec.h"
#include <condition_variable>
#include <mutex>
#include <thread>
namespace voice_midi {
struct PreparedComposition { Session session; RenderResult rendered; std::vector<std::byte> state; };
class CompositionWorker {
public:
    CompositionWorker();
    ~CompositionWorker();
    void request(Session);
    void cancel();
    std::shared_ptr<const PreparedComposition> latest() const;
    bool failed() const noexcept { return failed_.load(); }
private:
    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::optional<Session> pending_;
    std::uint64_t generation_{};
    std::shared_ptr<const PreparedComposition> latest_;
    std::atomic<bool> failed_{};
    std::jthread thread_;
};
}
