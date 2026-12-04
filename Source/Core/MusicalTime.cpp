#include "MusicalTime.h"
#include <cmath>

namespace voice_midi {
namespace {
bool duration(double v) noexcept { return std::isfinite(v) && v >= 0.0; }
}
bool isSupported(SampleRate r) noexcept {
    return r.value == 44100.0 || r.value == 48000.0 || r.value == 88200.0 || r.value == 96000.0;
}
bool isSupported(Tempo t) noexcept { return std::isfinite(t.bpm) && t.bpm >= 40.0 && t.bpm <= 240.0; }
bool isSupported(Meter m) noexcept { return (m.numerator == 3 || m.numerator == 4) && m.denominator == 4; }
std::optional<QuarterNotes> barLength(Meter m) noexcept {
    if (!isSupported(m)) return std::nullopt;
    return QuarterNotes{static_cast<double>(m.numerator) * 4.0 / m.denominator};
}
std::optional<QuarterNotes> captureLength(int bars, Meter m) noexcept {
    const auto bar = barLength(m);
    if (!bar || (bars != 1 && bars != 2 && bars != 4 && bars != 8 && bars != 16)) return std::nullopt;
    return QuarterNotes{bar->value * bars};
}
std::optional<Timebase> Timebase::create(SampleRate r, Tempo t) noexcept {
    if (!isSupported(r) || !isSupported(t)) return std::nullopt;
    return Timebase{r, t};
}
std::optional<Seconds> Timebase::toSeconds(SampleCount s) const noexcept {
    if (s.value < 0) return std::nullopt;
    return Seconds{static_cast<double>(s.value) / rate_.value};
}
std::optional<Seconds> Timebase::toSeconds(QuarterNotes b) const noexcept {
    const double seconds = b.value * (60.0 / tempo_.bpm);
    if (!duration(b.value) || !duration(seconds)) return std::nullopt;
    return Seconds{seconds};
}
std::optional<QuarterNotes> Timebase::toBeats(SampleCount s) const noexcept {
    const auto seconds = toSeconds(s);
    return seconds ? toBeats(*seconds) : std::nullopt;
}
std::optional<QuarterNotes> Timebase::toBeats(Seconds s) const noexcept {
    const double beats = s.value * (tempo_.bpm / 60.0);
    if (!duration(s.value) || !duration(beats)) return std::nullopt;
    return QuarterNotes{beats};
}
std::optional<SampleCount> Timebase::toSamples(QuarterNotes b) const noexcept {
    const auto seconds = toSeconds(b);
    return seconds ? toSamples(*seconds) : std::nullopt;
}
std::optional<SampleCount> Timebase::toSamples(Seconds s) const noexcept {
    const double frames = s.value * rate_.value;
    const double rounded = std::floor(frames + 0.5);
    // 2^63 is representable as double, INT64_MAX is not. Reject before casting.
    if (!duration(s.value) || !duration(rounded) || rounded >= 0x1p63) return std::nullopt;
    return SampleCount{static_cast<std::int64_t>(rounded)};
}
}
