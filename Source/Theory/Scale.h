#pragma once
#include <array>
#include <optional>

namespace voice_midi {
enum class ScaleMode { Major, NaturalMinor };
struct Key { int tonic{}; ScaleMode mode{ScaleMode::Major}; };
class Scale {
public:
    static std::optional<Scale> create(int tonic, ScaleMode) noexcept;
    bool containsMidiPitch(int) const noexcept;
    const std::array<int, 7>& pitchClasses() const noexcept { return classes_; }
private:
    explicit Scale(std::array<int, 7> classes) : classes_(classes) {}
    std::array<int, 7> classes_;
};
}
