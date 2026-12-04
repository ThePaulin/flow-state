#pragma once
#include <cstdint>

namespace voice_midi {
struct SampleCount { std::int64_t value{}; };
struct Seconds { double value{}; };
struct QuarterNotes { double value{}; };
struct SampleRate { double value{}; };
struct Tempo { double bpm{}; };
struct Meter { int numerator{4}; int denominator{4}; };
}
