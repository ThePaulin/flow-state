#include "DSP/Analyzer.h"
#include "DSP/AnalysisWorker.h"
#include <chrono>
#include <cmath>
#include <iostream>
#include <numbers>
#include <random>
#include <stdexcept>
using namespace voice_midi;
namespace {
void check(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
CaptureMetadata metadata(std::size_t count, double rate, std::uint64_t id = 1) {
    CaptureMetadata m; m.takeId = id; m.config.tempo = {120}; m.rate = {rate}; m.frames = {static_cast<std::int64_t>(count)};
    return m;
}
std::vector<float> tone(double hz, double rate, double seconds = .5, bool harmonics = false) {
    std::vector<float> x(static_cast<std::size_t>(rate * seconds));
    for (std::size_t i = 0; i < x.size(); ++i) {
        const double phase = 2 * std::numbers::pi * hz * static_cast<double>(i) / rate;
        x[i] = static_cast<float>(.3 * std::sin(phase) + (harmonics ? .15 * std::sin(phase * 2) + .08 * std::sin(phase * 3) : 0));
    }
    return x;
}
void tests() {
    std::uint64_t accurate{}, total{}, octaveErrors{};
    double worstCents{};
    for (double rate : {44100., 48000., 88200., 96000.}) {
        for (double hz : {65., 82.4069, 110., 146.832, 220., 440., 880., 1200.}) {
            auto x = tone(hz, rate, .4, true);
            const auto original = x;
            auto result = analyze(x, metadata(x.size(), rate), 1);
            check(result.error == AnalysisError::None && result.notes.size() == 1, "harmonic tone produces one note");
            check(x == original, "source preserved exactly");
            check(result.notes[0].pitch == static_cast<int>(std::lround(69 + 12 * std::log2(hz / 440))), "expected integer pitch");
            for (const auto& frame : result.frames) {
                if (frame.time.value < analysisWindow / analysisRate || frame.time.value > .4 - analysisWindow / analysisRate) continue;
                ++total;
                const double cents = frame.frequency > 0 ? std::abs(1200 * std::log2(frame.frequency / hz)) : 1e6;
                if (frame.voiced && cents <= 25) ++accurate;
                if (cents > 1150 && cents < 1250) ++octaveErrors;
                worstCents = std::max(worstCents, cents);
            }
        }
    }
    std::cout << "Synthetic harmonic interior frames: " << accurate << '/' << total << " within 25 cents; worst " << worstCents << " cents; octave errors " << octaveErrors << '\n';
    check(total > 0 && static_cast<double>(accurate) / static_cast<double>(total) >= .99, "99 percent synthetic pitch gate");
    std::vector<float> silence(48000);
    check(analyze(silence, metadata(silence.size(), 48000), 1).notes.empty(), "silence zero notes");
    std::fill(silence.begin(), silence.end(), .2f);
    check(analyze(silence, metadata(silence.size(), 48000), 1).notes.empty(), "DC zero notes");
    std::mt19937 random(12345); std::uniform_real_distribution<float> noise(-.05f, .05f);
    for (auto& sample : silence) sample = noise(random);
    check(analyze(silence, metadata(silence.size(), 48000), 1).notes.empty(), "seeded noise produces zero stable melody notes");
    // Anti-alias rejection and delay mapping, independent of pitch segmentation.
    for (double rate : {44100., 48000., 88200., 96000.}) {
        auto high = prepareAudio(tone(15000, rate, .2), {rate});
        double sum = 0;
        for (std::size_t i = 200; i + 200 < high.size(); ++i) sum += static_cast<double>(high[i]) * high[i];
        check(std::sqrt(sum / static_cast<double>(high.size() - 400)) < .001, "anti-alias attenuation >46 dB for 15 kHz");
        std::vector<float> impulse(static_cast<std::size_t>(rate / 2)); impulse[static_cast<std::size_t>(rate / 4)] = 1;
        auto filtered = prepareAudio(impulse, {rate});
        const auto peak = static_cast<double>(std::max_element(filtered.begin(), filtered.end()) - filtered.begin()) / analysisRate;
        check(std::abs(peak - .25) <= 1 / analysisRate, "resampler delay compensated at original time");
    }
    std::vector<float> phrase(48000 * 2);
    auto a = tone(220, 48000, .4), b = tone(440, 48000, .4), c = tone(466.1638, 48000, .4);
    std::copy(a.begin(), a.end(), phrase.begin() + 9600);
    std::copy(b.begin(), b.end(), phrase.begin() + 33600);
    std::copy(c.begin(), c.end(), phrase.begin() + 62400);
    auto result = analyze(phrase, metadata(phrase.size(), 48000), 1);
    std::cout << "Phrase:";
    for (const auto& note : result.notes) std::cout << ' ' << note.pitch << '@' << note.start.value << '-' << note.end.value;
    std::cout << '\n';
    check(result.notes.size() == 3 && result.notes[0].pitch == 57 && result.notes[1].pitch == 69 && result.notes[2].pitch == 70, "rest-separated phrase notes and octave leap");
    for (std::size_t i = 0; i < 3; ++i) {
        const double onsets[]{.2, .7, 1.3};
        check(std::abs(result.notes[i].start.value - onsets[i]) <= .03, "refined onset <=30 ms");
        check(std::abs(result.notes[i].end.value - (onsets[i] + .4)) <= .05, "refined offset <=50 ms");
    }
    phrase.assign(48000, 0);
    std::copy(a.begin(), a.end(), phrase.begin()); std::copy(a.begin(), a.end(), phrase.begin() + 24000);
    result = analyze(phrase, metadata(phrase.size(), 48000), 1);
    check(result.notes.size() == 2 && result.notes[0].pitch == result.notes[1].pitch, "same-pitch repeated syllables separated by breath gap");
    auto vibration = tone(220, 48000, .6);
    double phase = 0;
    for (std::size_t i = 0; i < vibration.size(); ++i) {
        const double time = static_cast<double>(i) / 48000;
        const double hz = 220 * std::pow(2., .3 * std::sin(2 * std::numbers::pi * 5 * time) / 12);
        phase += 2 * std::numbers::pi * hz / 48000; vibration[i] = static_cast<float>(.3 * std::sin(phase));
    }
    check(analyze(vibration, metadata(vibration.size(), 48000), 1).notes.size() == 1, "vibrato held as one note");
    std::stop_source stop; stop.request_stop();
    check(analyze(vibration, metadata(vibration.size(), 48000), 1, {}, stop.get_token()).error == AnalysisError::Cancelled, "pre-cancelled analysis");
    // Worker owns the read lease independently of an editor, rejects stale output
    // after cancellation, and releases it before publishing completion.
    CaptureController capture; capture.prepare({48000}); capture.arm({}, 100);
    capture.process(a.data(), nullptr, 1, static_cast<int>(a.size()), {}); capture.stop(); capture.process(nullptr, nullptr, 0, 0, {});
    AnalysisWorker worker;
    worker.request(capture.readPending(), 1); worker.cancel();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    CaptureController::ReadLease lease;
    while (!(lease = capture.readPending()) && std::chrono::steady_clock::now() < deadline) std::this_thread::yield();
    check(static_cast<bool>(lease), "cancel releases worker audio lease");
    check(!worker.latest(), "cancelled generation not published");
    worker.request(std::move(lease), 2);
    while (worker.busy() && std::chrono::steady_clock::now() < deadline) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    auto latest = worker.latest();
    check(latest && latest->revision == 2 && latest->takeId == 100 && latest->error == AnalysisError::None, "only current worker revision published");
    check(static_cast<bool>(capture.readPending()), "completed worker retired lease before publication");
}
}
int main() { try { tests(); std::cout << "DSP tests passed\n"; } catch(const std::exception& e) { std::cerr << e.what() << '\n'; return 1; } }
