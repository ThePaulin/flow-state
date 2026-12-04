#include "Scale.h"
#include <algorithm>

namespace voice_midi {
std::optional<Scale> Scale::create(int tonic, ScaleMode mode) noexcept {
    if (tonic < 0 || tonic > 11 || (mode != ScaleMode::Major && mode != ScaleMode::NaturalMinor)) return std::nullopt;
    std::array<int, 7> classes = mode == ScaleMode::Major
        ? std::array<int, 7>{0, 2, 4, 5, 7, 9, 11} : std::array<int, 7>{0, 2, 3, 5, 7, 8, 10};
    for (auto& pitchClass : classes) pitchClass = (pitchClass + tonic) % 12;
    return Scale{classes};
}
bool Scale::containsMidiPitch(int pitch) const noexcept {
    return pitch >= 0 && pitch <= 127 && std::find(classes_.begin(), classes_.end(), pitch % 12) != classes_.end();
}
}
