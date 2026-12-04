#include "State/SessionCodec.h"
#include <fstream>
#include <iostream>
using namespace voice_midi;
int main(int argc,char** argv) {
    if (argc != 2) { std::cerr << "Usage: VoiceMidiFixture output.vms (synthetic notes only, no voice recording)\n"; return 2; }
    Clip raw{1,1,{120},{16},{}};
    const int pitches[]{60,61,64,66,67,69,71,72};
    for (int i = 0; i < 8; ++i) raw.notes.push_back({static_cast<std::uint64_t>(i+1),{1.13+i*1.5},{2.13+i*1.5},pitches[i],90,0,i == 3 ? .72 : .96});
    auto s = sessionFromClip(std::move(raw)); s.view.selectedId = 1; s.music.key = Key{0,ScaleMode::Major};
    auto bytes = encodeSession(s);
    std::ofstream out(argv[1],std::ios::binary); out.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
    if (!out || bytes.empty()) { std::cerr << "Fixture write failed\n"; return 1; }
    std::cout << "Wrote eight synthetic source notes; no source audio\n";
}
