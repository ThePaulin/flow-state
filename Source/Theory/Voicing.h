#pragma once
#include "Scale.h"
#include <array>
namespace voice_midi {
std::optional<int> diatonicHarmony(int pitch,Key,int degreeSteps,int low,int high) noexcept;
// Pitches retain root/third/fifth roles through sorting for inversion/drop-2.
std::optional<std::array<int,3>> diatonicTriad(int pitch,Key,int inversion,bool drop2,int low,int high) noexcept;
}
