#include "Core/Clip.h"
#include "Core/MusicalTime.h"
#include "Theory/Scale.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string_view>

using namespace voice_midi;
namespace {
int checks = 0;
void check(bool ok, const char* description) {
    ++checks;
    if (!ok) throw std::runtime_error(description);
}
void near(double actual, double expected, double tolerance = 1.0e-10) {
    check(std::isfinite(actual) && std::abs(actual - expected) <= tolerance, "numeric comparison");
}
void timing() {
    const auto t = *Timebase::create({48000}, {120});
    const auto fourBars = *captureLength(4, {4, 4});
    near(fourBars.value, 16);
    near(t.toSeconds(fourBars)->value, 8);
    check(t.toSamples(fourBars)->value == 384000, "four bars = exactly 384000 frames at 48 kHz");
    near(captureLength(4, {3, 4})->value, 12);
    near(t.toSeconds(*captureLength(4, {3, 4}))->value, 6);
    for (double rate : {44100.0, 48000.0, 88200.0, 96000.0}) {
        for (double bpm : {40.0, 120.0, 137.0, 240.0}) {
            const auto clock = *Timebase::create({rate}, {bpm});
            for (int bars : {1, 2, 4, 8, 16}) {
                for (int numerator : {3, 4}) {
                    const auto beats = *captureLength(bars, {numerator, 4});
                    const double ideal = beats.value * 60.0 / bpm * rate;
                    const auto frames = *clock.toSamples(beats);
                    check(std::abs(static_cast<double>(frames.value) - ideal) <= 0.5000001, "nearest-sample duration");
                    const auto restored = *clock.toBeats(frames);
                    check(std::abs(restored.value - beats.value) <= 0.500001 / rate * bpm / 60.0, "round trip within half a sample");
                }
            }
            for (std::int64_t frame : {0LL, 1LL, 127LL, 384000LL, 9216000LL})
                check(clock.toSamples(*clock.toBeats(SampleCount{frame}))->value == frame, "sample/beat round trip retains boundaries");
        }
    }
    near(Timebase::create({96000}, {40})->toSeconds(*captureLength(16, {4, 4}))->value, 96);
    check(t.toSamples(Seconds{10.5 / 48000.0})->value == 11, "half sample ties round later");
    check(t.toSamples(Seconds{10.49 / 48000.0})->value == 10, "below half sample rounds down");
    for (double bad : {-1.0, std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()}) {
        check(!t.toSamples(Seconds{bad}), "reject invalid seconds");
        check(!t.toSamples(QuarterNotes{bad}), "reject invalid beats");
        check(!t.toBeats(Seconds{bad}), "reject invalid second-to-beat input");
        check(!Timebase::create({48000}, {bad}), "reject invalid tempo");
        check(!Timebase::create({bad}, {120}), "reject invalid sample rate");
    }
    check(!t.toSamples(Seconds{std::numeric_limits<double>::max()}), "reject sample overflow");
    check(!t.toSamples(Seconds{0x1p63 / 48000.0}), "reject int64 conversion boundary");
    check(!t.toSeconds(SampleCount{-1}) && !t.toBeats(SampleCount{-1}), "reject negative frame counts");
    check(!Timebase::create({192000}, {120}), "unsupported device rate");
    check(!Timebase::create({48000}, {39.99}) && !Timebase::create({48000}, {240.01}), "tempo limits");
    check(!barLength({6, 8}) && !barLength({0, 4}) && !captureLength(3, {4, 4}), "unsupported meter or bar selection");
}
void scales() {
    // Independent expected membership masks, rotated for every tonic.
    constexpr bool major[12]{true,false,true,false,true,true,false,true,false,true,false,true};
    constexpr bool minor[12]{true,false,true,true,false,true,false,true,true,false,true,false};
    for (int root = 0; root < 12; ++root) {
        for (auto mode : {ScaleMode::Major, ScaleMode::NaturalMinor}) {
            const auto scale = *Scale::create(root, mode);
            const auto& expected = mode == ScaleMode::Major ? major : minor;
            for (int pitch = 0; pitch <= 127; ++pitch)
                check(scale.containsMidiPitch(pitch) == expected[(pitch - root + 132) % 12], "all-root scale membership across MIDI range");
            auto pcs = scale.pitchClasses();
            std::sort(pcs.begin(), pcs.end());
            check(std::adjacent_find(pcs.begin(), pcs.end()) == pcs.end(), "seven distinct scale tones");
            check(!scale.containsMidiPitch(-1) && !scale.containsMidiPitch(128), "MIDI pitch bounds");
        }
    }
    const auto cMajor = *Scale::create(0, ScaleMode::Major);
    const auto aMinor = *Scale::create(9, ScaleMode::NaturalMinor);
    for (int p = 0; p < 128; ++p) check(cMajor.containsMidiPitch(p) == aMinor.containsMidiPitch(p), "relative major/minor membership");
    check(!Scale::create(-1, ScaleMode::Major) && !Scale::create(12, ScaleMode::Major)
          && !Scale::create(0, static_cast<ScaleMode>(999)), "reject invalid keys");
}
Clip fixture() {
    return {1, 1, {120}, {16}, {{1, {1}, {2}, 60, 100, 0, 0.9}, {2, {2}, {3}, 62, 90, 0, 0.8}}};
}
void clips() {
    const auto good = fixture();
    check(static_cast<bool>(validate(good, ClipKind::SourceMelody)), "leading/trailing rests and touching notes valid");
    auto c = good;
    c.notes.clear();
    check(static_cast<bool>(validate(c, ClipKind::SourceMelody)), "silence is valid empty melody");
    for (double bad : {-1.0, 0.0, 385.0, std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()}) {
        c = good; c.length = {bad};
        check(!validate(c, ClipKind::SourceMelody), "reject invalid or overlong source clip");
    }
    c = good; c.length = {384};
    check(static_cast<bool>(validate(c, ClipKind::Rendered)), "half-speed maximum rendered duration");
    check(!validate(c, ClipKind::SourceMelody), "source clip has tighter bound");
    c = good; c.notes[1].start = {1.5};
    check(validate(c, ClipKind::SourceMelody).error == ClipError::SourceOverlap, "reject overlapping raw melody");
    c.notes[1].voice = 1;
    check(static_cast<bool>(validate(c, ClipKind::Rendered)), "generated voices may overlap");
    for (int pitch : {-1, 128}) { c = good; c.notes[0].pitch = pitch; check(!validate(c, ClipKind::Rendered), "pitch bounds"); }
    for (int vel : {0, 128}) { c = good; c.notes[0].velocity = vel; check(!validate(c, ClipKind::Rendered), "velocity bounds"); }
    for (int voice : {-1, 4}) { c = good; c.notes[0].voice = voice; check(!validate(c, ClipKind::Rendered), "voice bounds"); }
    c = good; c.notes[1].id = 1;
    check(validate(c, ClipKind::Rendered).error == ClipError::DuplicateId, "unique note identity");
    c = good; c.takeId = 0; check(!validate(c, ClipKind::Rendered), "invalid take identity");
    c = good; c.revision = std::numeric_limits<std::uint64_t>::max(); check(!validate(c, ClipKind::Rendered), "reject revision overflow");
    c = good; std::swap(c.notes[0], c.notes[1]); check(!validate(c, ClipKind::Rendered), "reject unordered timeline");
    c = good; c.notes[0].end = c.notes[0].start; check(!validate(c, ClipKind::Rendered), "positive duration");
    c = good; c.notes[1].end = {16.0001}; check(!validate(c, ClipKind::Rendered), "notes cannot exceed clip end");
    c = good; c.notes[0].confidence = std::numeric_limits<double>::quiet_NaN(); check(!validate(c, ClipKind::Rendered), "confidence must be finite");
    c = good; c.notes[0].start = {std::numeric_limits<double>::quiet_NaN()}; check(!validate(c, ClipKind::Rendered), "timestamps must be finite");
    c = good; c.notes.resize(maxSourceNotes + 1);
    check(validate(c, ClipKind::SourceMelody).error == ClipError::CapacityExceeded, "source cap checked before note processing");
    c.notes.resize(maxRenderedNotes + 1);
    check(validate(c, ClipKind::Rendered).error == ClipError::CapacityExceeded, "rendered cap checked before note processing");
    check(!validate(good, static_cast<ClipKind>(999)), "reject invalid clip kind");
}
}
int main(int argc, char** argv) {
    try {
        const std::string_view suite = argc > 1 ? argv[1] : "all";
        if (suite == "timing" || suite == "all") timing();
        if (suite == "scales" || suite == "all") scales();
        if (suite == "clips" || suite == "all") clips();
        check(checks > 0, "unknown test suite");
        std::cout << "Passed " << checks - 1 << " checks (" << suite << ")\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << "FAILED: " << e.what() << '\n'; return 1; }
}
