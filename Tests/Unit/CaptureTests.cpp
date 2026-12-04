#include "Capture/CaptureController.h"
#include "AllocationProbe.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>
using namespace voice_midi;
namespace {
int checks{};
void check(bool value, const char* message) { ++checks; if (!value) throw std::runtime_error(message); }
TransportSnapshot host(std::int64_t frame, double bpm = 120, int numerator = 4) {
    const double ppq = static_cast<double>(frame) / 48000 * bpm / 60;
    return {frame, ppq, bpm, std::floor(ppq / numerator) * numerator, Meter{numerator, 4}, true};
}
void block(CaptureController& capture, const float* l, const float* r, int channels, int n, TransportSnapshot transport = {}) {
    std::size_t alloc{}, free{};
    {
        allocation_probe::Guard guard;
        capture.process(l, r, channels, n, transport);
        alloc = allocation_probe::allocations; free = allocation_probe::deallocations;
    }
    check(alloc == 0 && free == 0, "zero audio-thread new/delete including completion and commands");
}
void tests() {
    CaptureController c;
    check(c.prepare({48000}), "prepared two slots");
    std::vector<float> left(1031, .25f), right(1031, -.5f);
    check(c.arm({}, 1), "manual arm");
    std::int64_t frame{};
    const int sizes[]{1,127,1031,13,512,31};
    for (int i = 0; c.status().state != CaptureState::Pending; ++i) {
        const int n = sizes[i % 6];
        for (int k = 0; k < n; ++k) left[static_cast<std::size_t>(k)] = static_cast<float>((frame + k) % 1000) / 1000;
        block(c, left.data(), right.data(), 2, n); frame += n;
        check(frame < 390000, "bounded completion");
    }
    auto take = c.readPending();
    check(take && take.metadata().frames.value == 384000 && take.audio().size() == 384000, "four bars exact 8 seconds");
    check(take.metadata().actualBeats.value == 16 && take.metadata().interruption == CaptureIssue::None, "complete metadata");
    for (std::size_t i = 0; i < take.audio().size(); ++i)
        check(std::abs(take.audio()[i] - static_cast<float>(i % 1000) / 1000) < 1e-7f, "no duplicated/skipped callback samples");
    int slot = take.slot(); take.reset();
    check(c.accept(slot, 999), "stale accept queued"); block(c, nullptr, nullptr, 0, 0);
    check(c.readPending().operator bool(), "stale generation cannot accept take");
    check(c.accept(slot, 1), "accept complete take"); block(c, nullptr, nullptr, 0, 0);
    auto previous = c.readRetained(); check(previous && previous.metadata().takeId == 1, "retained previous audio");
    CaptureConfig config; config.inputChannel = 1;
    check(c.arm(config, 2), "new take uses other slot");
    right[4] = std::numeric_limits<float>::quiet_NaN(); right[5] = std::numeric_limits<float>::infinity(); right[6] = 1;
    block(c, left.data(), right.data(), 2, 128);
    c.stop(); block(c, left.data(), right.data(), 2, 128);
    take = c.readPending();
    check(take && take.metadata().frames.value == 128 && take.metadata().interruption == CaptureIssue::Stopped, "stop freezes actual partial interval");
    check(take.audio()[0] == -.5f && take.audio()[4] == 0 && take.audio()[5] == 0
          && take.metadata().nonFiniteSamples == 2 && take.metadata().clippedSamples == 1, "selected R and sample sanitization");
    slot = take.slot(); take.reset();
    c.accept(slot, 2); block(c, nullptr, nullptr, 0, 0);
    check(c.status().retainedSlot == previous.slot() && c.status().issue == CaptureIssue::Busy, "reader prevents retained-slot retirement");
    previous.reset(); c.accept(slot, 2); block(c, nullptr, nullptr, 0, 0);
    check(c.readRetained().metadata().takeId == 2, "replacement after reader acknowledgement");
    config = {}; config.hostSync = true;
    c.arm(config, 3); block(c, left.data(), right.data(), 2, 32);
    check(c.status().issue == CaptureIssue::UnsupportedTiming && c.readRetained().metadata().takeId == 2, "missing host timing preserves accepted take");
    c.arm(config, 4);
    // Arm 100 samples before a bar; callback starts 27 samples before the bar.
    block(c, left.data(), right.data(), 2, 73, host(95900));
    check(c.status().state == CaptureState::Armed, "wait for next host bar");
    for (int i = 0; i < 128; ++i) left[static_cast<std::size_t>(i)] = static_cast<float>(i);
    block(c, left.data(), right.data(), 2, 128, host(95973));
    c.stop(); block(c, nullptr, nullptr, 0, 0, host(96101));
    take = c.readPending();
    check(take && take.metadata().frames.value == 101 && take.audio()[0] == 27 && take.audio()[100] == 127, "host start copies exact sub-block");
    check(take.metadata().hostStartSample == 96000 && take.metadata().hostStartPpq == 4, "absolute musical origin");
    slot = take.slot(); take.reset(); c.discard(slot, 4); block(c, nullptr, nullptr, 0, 0);
    // Exact-boundary arm waits a whole bar, then copies exact end across blocks.
    c.arm(config, 5); frame = 96000;
    while (c.status().state != CaptureState::Pending) {
        block(c, left.data(), right.data(), 2, 1031, host(frame)); frame += 1031;
        check(frame < 580000, "host capture completes");
    }
    take = c.readPending();
    check(take.metadata().hostStartSample == 192000 && take.metadata().frames.value == 384000, "strictly next bar and exact host end");
    slot = take.slot(); take.reset(); c.discard(slot, 5); block(c, nullptr, nullptr, 0, 0);
    for (int change = 0; change < 6; ++change) {
        c.arm(config, static_cast<std::uint64_t>(10 + change));
        block(c, left.data(), right.data(), 2, 128, host(95936));
        auto changed = host(96064);
        if (change == 0) changed = host(0); // loop/seek
        if (change == 1) changed.bpm = 120.02;
        if (change == 2) changed.meter = Meter{3, 4};
        if (change == 3) changed.playing = false;
        if (change == 4) changed.ppq.reset();
        if (change == 5) changed.samplePosition = 99000;
        block(c, left.data(), right.data(), 2, 128, changed);
        take = c.readPending();
        check(take && take.metadata().frames.value == 64 && take.metadata().interruption == CaptureIssue::TransportChanged, "host discontinuity preserves only valid interval");
        slot = take.slot(); const auto id = take.metadata().takeId; take.reset(); c.discard(slot, id); block(c, nullptr, nullptr, 0, 0);
    }
    config = {}; config.countIn = true;
    c.arm(config, 20);
    block(c, left.data(), right.data(), 2, 1031);
    for (frame = 1031; frame < 96000; frame += 1031) block(c, left.data(), right.data(), 2, 1031);
    c.stop(); block(c, nullptr, nullptr, 0, 0);
    take = c.readPending();
    check(take.metadata().frames.value == frame - 96000, "one-bar manual count-in excludes wait samples");
    slot = take.slot(); take.reset(); c.discard(slot, 20); block(c, nullptr, nullptr, 0, 0);
    config.countIn = false; c.arm(config, 21); block(c, left.data(), right.data(), 2, 128, host(1));
    block(c, left.data(), right.data(), 2, 128, host(100000, 200, 3));
    check(c.status().capturedFrames == 256, "manual mode ignores host changes");
    c.release(); take = c.readPending();
    check(take && take.metadata().interruption == CaptureIssue::DeviceReset, "device release freezes partial even without resumed callback");
    slot = take.slot(); take.reset(); c.discard(slot, 21); block(c, nullptr, nullptr, 0, 0);
    c.arm(config, 22); block(c, left.data(), right.data(), 2, 128);
    for (int i = 0; i < 20; ++i) c.arm(config, static_cast<std::uint64_t>(100 + i));
    c.stop(); block(c, left.data(), right.data(), 2, 128);
    take = c.readPending();
    check(take && take.metadata().frames.value == 128 && take.metadata().interruption == CaptureIssue::Backpressure, "command overflow freezes partial; Stop never dropped");
    slot = take.slot(); take.reset(); c.discard(slot, 22); block(c, nullptr, nullptr, 0, 0);
    check(!c.arm(CaptureConfig{3}, 50) && !c.arm({}, 0), "invalid requests rejected before audio");
    check(!c.prepare({192000}) && c.readRetained().metadata().takeId == 2, "unsupported rate preserves previous take");
    check(c.prepare({44100}), "supported rate reset");
    config = {}; config.bars = 1; config.tempo = {240}; config.meter = {3, 4};
    c.arm(config, 60);
    while (c.status().state != CaptureState::Pending) block(c, left.data(), right.data(), 2, 1031);
    take = c.readPending(); check(take.metadata().frames.value == 33075, "3/4 at 44.1 kHz");
}
void queueStress() {
    SpscQueue<std::uint64_t, 17> queue;
    std::thread producer([&] { for (std::uint64_t i = 1; i <= 100000; ++i) while (!queue.push(i)) std::this_thread::yield(); });
    for (std::uint64_t i = 1; i <= 100000; ++i) {
        std::uint64_t value{};
        while (!queue.pop(value)) std::this_thread::yield();
        check(value == i, "SPSC ordering across threads");
    }
    producer.join();
}
}
int main() {
    try { tests(); queueStress(); std::cout << "Capture passed " << checks << " checks; zero new/delete in every probed callback\n"; }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
