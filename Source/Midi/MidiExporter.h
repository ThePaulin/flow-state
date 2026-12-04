#pragma once
#include "Core/Session.h"
namespace voice_midi {
inline constexpr int midiPpq = 960;
struct MidiExportProfile {
    bool type0{}, includeTempo{true}, includeMeter{true}, includeKey{true};
    Meter meter;
    std::optional<Key> key;
    ExportSelection selection{ExportSelection::All};
};
struct MidiFileData { std::vector<std::uint8_t> bytes; std::size_t repairs{}; bool valid{}; };
MidiFileData makeMidiFile(const Clip&, const MidiExportProfile& = {});
}
