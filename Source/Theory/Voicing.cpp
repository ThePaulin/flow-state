#include "Voicing.h"
#include <algorithm>
namespace voice_midi {
namespace {
int floorDivide(int value,int divisor) { const int quotient = value/divisor; return value%divisor < 0 ? quotient-1 : quotient; }
constexpr std::array<int,7> major{0,2,4,5,7,9,11}, minor{0,2,3,5,7,8,10};
std::optional<int> degree(int pitch,Key key) {
    const auto scale = Scale::create(key.tonic,key.mode);
    if (!scale || !scale->containsMidiPitch(pitch)) return {};
    const auto& intervals = key.mode == ScaleMode::Major ? major : minor;
    const int octave = floorDivide(pitch-key.tonic,12), pc = pitch-key.tonic-octave*12;
    for (int i = 0; i < 7; ++i) if (intervals[static_cast<std::size_t>(i)] == pc) return octave*7+i;
    return {};
}
int degreePitch(int index,Key key) {
    const auto& intervals = key.mode == ScaleMode::Major ? major : minor;
    const int octave = floorDivide(index,7), step = index-octave*7;
    return key.tonic+12*octave+intervals[static_cast<std::size_t>(step)];
}
template<std::size_t N> bool registerMap(std::array<int,N>& pitches,int low,int high) {
    if (low < 0 || high > 127 || low > high) return false;
    for (int distance = 0; distance <= 12; ++distance) for (int direction : {-1,1}) {
        if (distance == 0 && direction == 1) continue;
        const int shift = 12*distance*direction;
        bool fits = true;
        for (int pitch : pitches) fits = fits && pitch+shift >= low && pitch+shift <= high;
        if (fits) { for (auto& pitch : pitches) pitch += shift; return true; }
    }
    return false;
}
}
std::optional<int> diatonicHarmony(int pitch,Key key,int steps,int low,int high) noexcept {
    const auto root = degree(pitch,key);
    if (!root || (steps != 2 && steps != -2 && steps != 5 && steps != -5)) return {};
    std::array<int,1> note{degreePitch(*root+steps,key)};
    return registerMap(note,low,high) ? std::optional<int>{note[0]} : std::nullopt;
}
std::optional<std::array<int,3>> diatonicTriad(int pitch,Key key,int inversion,bool drop2,int low,int high) noexcept {
    const auto root = degree(pitch,key); if (!root || inversion < 0 || inversion > 2) return {};
    std::array<int,3> chord{pitch,degreePitch(*root+2,key),degreePitch(*root+4,key)};
    for (int i = 0; i < inversion; ++i) *std::min_element(chord.begin(),chord.end()) += 12;
    if (drop2) {
        std::array<int,3> indices{0,1,2};
        std::sort(indices.begin(),indices.end(),[&](int a,int b) { return chord[static_cast<std::size_t>(a)] < chord[static_cast<std::size_t>(b)]; });
        chord[static_cast<std::size_t>(indices[1])] -= 12;
    }
    return registerMap(chord,low,high) ? std::optional{chord} : std::nullopt;
}
}
