#include "Midi/MidiExporter.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
using namespace voice_midi;
namespace {
void check(bool b,const char* message) { if (!b) throw std::runtime_error(message); }
void write(const std::filesystem::path& path,const MidiFileData& data) {
    check(data.valid,"valid serialized MIDI"); std::ofstream file(path,std::ios::binary);
    file.write(reinterpret_cast<const char*>(data.bytes.data()),static_cast<std::streamsize>(data.bytes.size())); check(static_cast<bool>(file),"fixture write");
}
}
int main(int argc,char** argv) {
    try {
        check(argc == 2,"fixture directory argument"); const std::filesystem::path root(argv[1]); std::filesystem::create_directories(root);
        Clip clip{1,1,{120},{16},{{4,{1},{2},60,100,0,.9},{5,{1},{2},64,80,1,.9},{8,{2},{3},60,90,0,.9},{9,{2},{3},65,70,1,.9}}};
        MidiExportProfile profile; profile.key = Key{0,ScaleMode::Major};
        auto type1 = makeMidiFile(clip,profile); write(root/"type1.mid",type1); check(type1.repairs == 0,"normal note data needs no repair");
        check(makeMidiFile(clip,profile).bytes == type1.bytes,"deterministic serialization");
        profile.type0 = true; write(root/"type0.mid",makeMidiFile(clip,profile));
        profile.includeTempo = profile.includeKey = profile.includeMeter = false; write(root/"no-meta.mid",makeMidiFile(clip,profile));
        profile = {}; profile.selection = ExportSelection::Melody; write(root/"melody.mid",makeMidiFile(clip,profile));
        profile.selection = ExportSelection::Generated; write(root/"generated.mid",makeMidiFile(clip,profile));
        profile = {}; profile.key = Key{9,ScaleMode::NaturalMinor}; profile.meter = {3,4}; write(root/"minor-3-4.mid",makeMidiFile(clip,profile));
        clip.notes = {{4,{.125},{.12501},60,100,0,.7},{8,{.1251},{.8},60,80,0,.9},{12,{.5},{1},60,90,0,.8},{16,{15.99999},{16},72,90,0,.9}};
        profile = {}; auto repaired = makeMidiFile(clip,profile); check(repaired.valid && repaired.repairs >= 3,"tick collision, overlap and end boundary repaired"); write(root/"repaired.mid",repaired);
        clip.notes.clear(); write(root/"empty.mid",makeMidiFile(clip,profile));
        auto creative = sessionFromClip({1,1,{120},{16},{{1,{1},{2},60,100,0,1},{2,{2},{3},62,100,0,1},{3,{3},{4},64,100,0,1}}});
        creative.music.key = Key{0,ScaleMode::Major}; creative.music.strength = 0; creative.music.creative = CreativeMode::Third;
        auto rendered = render(creative); check(rendered.valid,"creative third render");
        write(root/"creative-third.mid",makeMidiFile(rendered.clip,{}));
        creative.music.creative = CreativeMode::Triad; creative.music.inversion = 1; creative.music.drop2 = true;
        rendered = render(creative); profile = {}; profile.type0 = true;
        write(root/"creative-triad.mid",makeMidiFile(rendered.clip,profile));
        profile.selection = ExportSelection::Melody; write(root/"creative-root.mid",makeMidiFile(rendered.clip,profile));
        profile.selection = ExportSelection::Generated; write(root/"creative-generated.mid",makeMidiFile(rendered.clip,profile));
        creative.music.solo[1] = true; rendered = render(creative); profile = {};
        write(root/"creative-solo.mid",makeMidiFile(rendered.clip,profile));
        clip.notes = {{1,{0},{1},128,100,0,1}}; check(!makeMidiFile(clip,profile).valid,"invalid pitch rejected");
        clip.notes.clear(); clip.length.value = std::numeric_limits<double>::infinity(); check(!makeMidiFile(clip,profile).valid,"nonfinite clip rejected");
        std::cout << "SMF fixtures written for independent parser verification\n";
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
