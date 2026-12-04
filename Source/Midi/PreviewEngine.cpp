#include "PreviewEngine.h"
#include <algorithm>
#include <cmath>
#include <numbers>
namespace voice_midi {
void PreviewEngine::prepare(SampleRate rate) noexcept {
    rate_.store(rate.value); stop();
    const double validRate = isSupported(rate) ? rate.value : 48000;
    attackStep_ = 1 / (.005 * validRate); releaseStep_ = 1 / (.020 * validRate);
    gainSmoothing_ = 1 - std::exp(-1 / (.010 * validRate)); gain_ = 0;
}
bool PreviewEngine::publish(const Clip& clip, Tempo tempo, bool loop, bool hostSync) {
    const SampleRate rate{rate_.load()};
    const auto clock = Timebase::create(rate, tempo);
    if (!clock || !validate(clip, ClipKind::Rendered)) return false;
    for (int index = 0; index < 2; ++index) {
        auto& bank = banks_[static_cast<std::size_t>(index)];
        auto expected = BankState::Free;
        if (!bank.state.compare_exchange_strong(expected, BankState::Writing, std::memory_order_acq_rel)) continue;
        bank.count = 0; bank.rate = rate; bank.tempo = tempo; bank.loop = loop; bank.hostSync = hostSync; bank.revision = clip.revision;
        bank.length = clock->toSamples(clip.length)->value;
        for (const auto& note : clip.notes) {
            const auto on = clock->toSamples(note.start)->value;
            const auto off = std::min(bank.length, std::max(on + 1, clock->toSamples(note.end)->value));
            if (on >= off) continue;
            bank.events[bank.count++] = {on, note.id, note.pitch, note.velocity, note.voice, true};
            bank.events[bank.count++] = {off, note.id, note.pitch, 0, note.voice, false};
        }
        std::sort(bank.events.begin(), bank.events.begin() + static_cast<std::ptrdiff_t>(bank.count), [](const auto& a, const auto& b) {
            if (a.sample != b.sample) return a.sample < b.sample;
            if (a.on != b.on) return !a.on;
            if (a.voice != b.voice) return a.voice < b.voice;
            if (a.pitch != b.pitch) return a.pitch < b.pitch;
            return a.id < b.id;
        });
        bank.state.store(BankState::Queued, std::memory_order_release);
        const int replaced = queued_.exchange(index, std::memory_order_acq_rel);
        if (replaced >= 0) banks_[static_cast<std::size_t>(replaced)].state.store(BankState::Free, std::memory_order_release);
        preparedRevision_.store(clip.revision); issue_.store(PreviewIssue::None); return true;
    }
    return false;
}
void PreviewEngine::panic() noexcept { for (auto& v : voices_) v = {}; }
void PreviewEngine::event(const PreviewEvent& event) noexcept {
    if (!event.on) {
        for (auto& voice : voices_) if (voice.active && voice.id == event.id && voice.channel == event.voice) voice.release = true;
        return;
    }
    auto selected = std::find_if(voices_.begin(), voices_.end(), [](const auto& v) { return !v.active; });
    if (selected == voices_.end()) {
        selected = std::min_element(voices_.begin(), voices_.end(), [](const auto& a, const auto& b) { return a.age < b.age; }); stolen_.fetch_add(1);
    }
    *selected = {true, false, event.pitch, event.voice, event.id, ++age_, 0,
        2 * std::numbers::pi * 440 * std::pow(2., (event.pitch - 69) / 12.) / rate_.load(), 0, event.velocity / 127. * .2};
}
void PreviewEngine::process(float* left, float* right, int frames, const TransportSnapshot& host, float gainDb) noexcept {
    const int queued = queued_.exchange(-1, std::memory_order_acq_rel);
    if (queued >= 0) {
        panic(); playing_.store(false);
        if (active_ >= 0) banks_[static_cast<std::size_t>(active_)].state.store(BankState::Free, std::memory_order_release);
        active_ = queued; banks_[static_cast<std::size_t>(active_)].state.store(BankState::Active, std::memory_order_release);
        cursor_ = 0; nextEvent_ = 0;
    }
    const bool shouldStop = stop_.exchange(false);
    if (shouldStop) { panic(); playing_.store(false); position_.store(0); }
    if (active_ < 0 || !isSupported(SampleRate{rate_.load()})) { start_.store(false); return; }
    const auto& bank = banks_[static_cast<std::size_t>(active_)];
    if (bank.rate.value != rate_.load()) { panic(); playing_.store(false); start_.store(false); issue_.store(PreviewIssue::DeviceReset); return; }
    if (start_.exchange(false)) {
        panic(); cursor_ = 0; nextEvent_ = 0; wait_ = 0; hostSync_ = bank.hostSync;
        if (hostSync_ != host.canSync()) { playing_.store(false); issue_.store(PreviewIssue::TransportChanged); return; }
        if (hostSync_) {
            if (std::abs(*host.bpm - bank.tempo.bpm) > .01) { playing_.store(false); issue_.store(PreviewIssue::TransportChanged); return; }
            const double untilBar = *host.lastBarPpq + barLength(*host.meter)->value - *host.ppq;
            wait_ = static_cast<std::int64_t>(std::floor(untilBar * bank.rate.value * 60 / bank.tempo.bpm + .5));
        }
        playing_.store(true); previous_ = host; previousFrames_ = 0;
    }
    if (playing_.load() && hostSync_) {
        bool changed = !host.canSync();
        if (!changed) {
            const double tolerance = std::max(2.0 / bank.rate.value * bank.tempo.bpm / 60, .001);
            changed = std::abs(*host.bpm - bank.tempo.bpm) > .01 || !previous_.meter
                || host.meter->numerator != previous_.meter->numerator || host.meter->denominator != previous_.meter->denominator;
            if (host.ppq && previous_.ppq)
                changed = changed || std::abs(*host.ppq - *previous_.ppq - previousFrames_ / bank.rate.value * bank.tempo.bpm / 60) > tolerance;
            if (host.samplePosition && previous_.samplePosition)
                changed = changed || std::abs(static_cast<long double>(*host.samplePosition) - static_cast<long double>(*previous_.samplePosition) - previousFrames_) > std::max(2.0, .001 * bank.rate.value * 60 / bank.tempo.bpm);
        }
        if (changed) { panic(); playing_.store(false); issue_.store(PreviewIssue::TransportChanged); }
    }
    previous_ = host; previousFrames_ = frames;
    const double target = std::isfinite(gainDb) ? std::pow(10., std::clamp(gainDb, -60.f, 0.f) / 20.) : 0;
    for (int i = 0; i < frames; ++i) {
        if (playing_.load(std::memory_order_relaxed)) {
            if (wait_ > 0) --wait_;
            else {
                if (cursor_ >= bank.length) {
                    panic();
                    if (bank.loop && bank.length > 0) { cursor_ = 0; nextEvent_ = 0; }
                    else playing_.store(false);
                }
                if (playing_.load(std::memory_order_relaxed)) {
                    while (nextEvent_ < bank.count && bank.events[nextEvent_].sample <= cursor_) event(bank.events[nextEvent_++]);
                    ++cursor_;
                }
            }
        }
        double output = 0;
        for (auto& voice : voices_) if (voice.active) {
            voice.envelope = voice.release ? std::max(0., voice.envelope - releaseStep_) : std::min(1., voice.envelope + attackStep_);
            if (voice.release && voice.envelope <= 0) { voice.active = false; continue; }
            output += std::sin(voice.phase) * voice.envelope * voice.level;
            voice.phase += voice.increment;
            if (voice.phase >= 2 * std::numbers::pi) voice.phase -= 2 * std::numbers::pi;
        }
        gain_ += gainSmoothing_ * (target - gain_);
        if (left) left[i] = std::clamp(left[i] + static_cast<float>(output * gain_), -1.f, 1.f);
        if (right) right[i] = std::clamp(right[i] + static_cast<float>(output * gain_), -1.f, 1.f);
    }
    position_.store(playing_.load() ? static_cast<double>(cursor_)/bank.rate.value*bank.tempo.bpm/60 : 0,std::memory_order_relaxed);
}
}
