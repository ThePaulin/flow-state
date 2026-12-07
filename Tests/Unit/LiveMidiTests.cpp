#include "DSP/LiveMidiEngine.h"
#include "AllocationProbe.h"
#include <cmath>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <vector>
using namespace voice_midi;
void check(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
int main() {
    try {
        for (double rate : {44100.,48000.,88200.,96000.}) {
            LivePitchStream stream(rate);
            std::vector<LiveDecision> changes;
            int previous = -1;
            double phase = 0;
            for (int i = 0; i < static_cast<int>(rate * 1.8); ++i) {
                const double time = i / rate;
                const bool voiced = (time >= .15 && time < .65) || (time >= .85 && time < 1.35);
                const double hz = time < .85 ? 220 : 440;
                phase += 2 * std::numbers::pi * hz / rate;
                const float sample = voiced ? static_cast<float>(.25 * (std::sin(phase) + .2 * std::sin(2 * phase))) : 0;
                LiveDecision decision;
                if (stream.push(sample,decision) && decision.pitch != previous) { changes.push_back(decision); previous = decision.pitch; }
            }
            check(changes.size() == 4, "two separated tones yield two on/off pairs");
            check(changes[0].pitch == 57 && changes[1].pitch == -1 && changes[2].pitch == 69 && changes[3].pitch == -1,"live pitches and rests survive supported rates");
            check(changes[0].sample / rate >= .15 && changes[0].sample / rate < .32,"bounded causal onset detection on synthetic tone");
            check(changes[1].sample / rate >= .65 && changes[1].sample / rate < .82,"bounded synthetic release");
            stream.reset();
            for (int i = 0; i < static_cast<int>(rate * .3); ++i) {
                LiveDecision d; const float invalid = i % 2 == 0 ? std::numeric_limits<float>::quiet_NaN() : std::numeric_limits<float>::infinity();
                if (stream.push(invalid,d)) check(d.pitch == -1,"invalid input cannot produce notes");
            }
            stream.reset(); phase = 0; int transitions = 0; previous = -1;
            for (int i = 0; i < static_cast<int>(rate * .7); ++i) {
                const double hz = 440 * std::pow(2., .25 * std::sin(2 * std::numbers::pi * 5 * i / rate) / 12);
                phase += 2 * std::numbers::pi * hz / rate;
                LiveDecision d;
                if (stream.push(static_cast<float>(.2 * std::sin(phase)), d) && d.pitch != previous) { ++transitions; previous = d.pitch; }
            }
            check(transitions == 1 && previous == 69,"vibrato does not chatter");
        }
        // Deliberately starve the worker: backpressure is bounded and produces
        // no allocations on the callback, even across input/mode resets.
        LiveMidiEngine engine; engine.prepare(48000);
        std::array<float,256> samples{}; std::array<LiveMidiEvent,128> events{};
        {
            allocation_probe::Guard guard;
            for (int i = 0; i < 1000; ++i) engine.process(samples.data(),256,true,i % 2,events);
            engine.process(nullptr,0,false,0,events);
            engine.process(nullptr,256,false,0,events);
        }
        check(allocation_probe::allocations == 0 && allocation_probe::deallocations == 0,"live callback has no new/delete");
        engine.release();
        std::cout << "Live MIDI synthetic rates, rests, vibrato, invalid input and bounded callback passed\n";
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
