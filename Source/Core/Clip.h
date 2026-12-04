#pragma once
#include "Units.h"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace voice_midi {
inline constexpr std::size_t maxSourceNotes = 4096;
inline constexpr std::size_t maxRenderedNotes = 16384;
inline constexpr double maxClipSeconds = 192.0; // 96 s capture at half speed.
struct Note {
    std::uint64_t id{};
    QuarterNotes start, end;
    int pitch{};
    int velocity{};
    int voice{}; // Melody=0, generated voices=1..3.
    double confidence{};
};
struct Clip {
    std::uint64_t takeId{}, revision{};
    Tempo tempo{120.0};
    QuarterNotes length;
    std::vector<Note> notes;
    Meter meter{}; // Frozen source meter, independent of next-take preferences.
};
enum class ClipKind { SourceMelody, Rendered };
enum class ClipError { None, InvalidIdentity, InvalidLength, CapacityExceeded, InvalidNote, DuplicateId, Unordered, SourceOverlap };
struct ClipValidation {
    ClipError error{ClipError::None};
    std::size_t noteIndex{};
    explicit operator bool() const noexcept { return error == ClipError::None; }
};
// Application/worker boundary only: ID validation uses bounded temporary storage.
ClipValidation validate(const Clip&, ClipKind);
}
