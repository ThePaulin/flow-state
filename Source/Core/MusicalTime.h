#pragma once
#include "Units.h"
#include <optional>

namespace voice_midi {
bool isSupported(SampleRate) noexcept;
bool isSupported(Tempo) noexcept;
bool isSupported(Meter) noexcept;
std::optional<QuarterNotes> barLength(Meter) noexcept;
std::optional<QuarterNotes> captureLength(int bars, Meter) noexcept;

// Durations are nonnegative. No implicit conversions between time domains.
class Timebase {
public:
    static std::optional<Timebase> create(SampleRate, Tempo) noexcept;
    std::optional<Seconds> toSeconds(SampleCount) const noexcept;
    std::optional<Seconds> toSeconds(QuarterNotes) const noexcept;
    std::optional<QuarterNotes> toBeats(SampleCount) const noexcept;
    std::optional<QuarterNotes> toBeats(Seconds) const noexcept;
    std::optional<SampleCount> toSamples(QuarterNotes) const noexcept;
    std::optional<SampleCount> toSamples(Seconds) const noexcept;
private:
    Timebase(SampleRate rate, Tempo tempo) : rate_(rate), tempo_(tempo) {}
    SampleRate rate_;
    Tempo tempo_;
};
}
