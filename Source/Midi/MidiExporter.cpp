#include "MidiExporter.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>
namespace voice_midi {
namespace {
using Bytes = std::vector<std::uint8_t>;
void big(Bytes& out,std::uint32_t value,int count) { for (int i = count-1; i >= 0; --i) out.push_back(static_cast<std::uint8_t>((value >> (8*i)) & 255)); }
void variable(Bytes& out,std::uint32_t value) {
    std::array<std::uint8_t,4> bytes{}; int count = 0; bytes[static_cast<std::size_t>(count++)] = static_cast<std::uint8_t>(value & 127);
    while ((value >>= 7) != 0) bytes[static_cast<std::size_t>(count++)] = static_cast<std::uint8_t>((value & 127) | 128);
    while (count > 0) out.push_back(bytes[static_cast<std::size_t>(--count)]);
}
struct Event { std::uint32_t tick{}; int priority{}, channel{}, pitch{}; std::uint64_t id{}; Bytes data; };
struct TickNote { std::uint32_t on{},off{}; Note note; };
std::uint32_t tick(double beat) { return static_cast<std::uint32_t>(std::floor(beat*midiPpq+.5)); }
void meta(std::vector<Event>& events,std::uint8_t type,Bytes payload,int priority = 0) {
    Bytes data{255,type}; variable(data,static_cast<std::uint32_t>(payload.size())); data.insert(data.end(),payload.begin(),payload.end());
    events.push_back({0,priority,0,0,0,std::move(data)});
}
void metadata(std::vector<Event>& events,const Clip& clip,const MidiExportProfile& profile) {
    if (profile.includeTempo) {
        const auto micros = static_cast<std::uint32_t>(std::floor(60000000./clip.tempo.bpm+.5));
        Bytes bytes; big(bytes,micros,3); meta(events,0x51,std::move(bytes));
    }
    if (profile.includeMeter) meta(events,0x58,{static_cast<std::uint8_t>(profile.meter.numerator),2,24,8});
    if (profile.includeKey && profile.key) {
        constexpr int major[]{0,-5,2,-3,4,-1,6,1,-4,3,-2,5};
        constexpr int minor[]{-3,4,-1,-6,1,-4,3,-2,5,0,-5,2};
        const auto& key = *profile.key;
        const int sharps = key.mode == ScaleMode::Major ? major[key.tonic] : minor[key.tonic];
        meta(events,0x59,{static_cast<std::uint8_t>(sharps & 255),static_cast<std::uint8_t>(key.mode == ScaleMode::Major ? 0 : 1)});
    }
}
void track(Bytes& file,std::vector<Event> events,std::string_view name,std::uint32_t end) {
    meta(events,3,Bytes(name.begin(),name.end()),-1);
    events.push_back({end,3,0,0,0,{255,0x2f,0}});
    std::stable_sort(events.begin(),events.end(),[](const auto& a,const auto& b) {
        if (a.tick != b.tick) return a.tick < b.tick;
        if (a.priority != b.priority) return a.priority < b.priority;
        if (a.channel != b.channel) return a.channel < b.channel;
        if (a.pitch != b.pitch) return a.pitch < b.pitch;
        return a.id < b.id;
    });
    Bytes data; std::uint32_t previous = 0;
    for (const auto& event : events) { variable(data,event.tick-previous); data.insert(data.end(),event.data.begin(),event.data.end()); previous = event.tick; }
    file.insert(file.end(),{'M','T','r','k'}); big(file,static_cast<std::uint32_t>(data.size()),4); file.insert(file.end(),data.begin(),data.end());
}
}
MidiFileData makeMidiFile(const Clip& clip,const MidiExportProfile& profile) {
    MidiFileData result;
    if (!validate(clip,ClipKind::Rendered) || !isSupported(profile.meter)
        || (profile.key && !Scale::create(profile.key->tonic,profile.key->mode))
        || (profile.selection != ExportSelection::All && profile.selection != ExportSelection::Melody && profile.selection != ExportSelection::Generated)) return result;
    const auto end = tick(clip.length.value);
    if (end == 0) return result;
    std::vector<TickNote> notes; notes.reserve(clip.notes.size());
    for (const auto& note : clip.notes) {
        if ((profile.selection == ExportSelection::Melody && note.voice != 0) || (profile.selection == ExportSelection::Generated && note.voice == 0)) continue;
        const auto on = tick(note.start.value), off = std::min(end,std::max(on+1,tick(note.end.value)));
        if (on >= off) { ++result.repairs; continue; }
        notes.push_back({on,off,note});
    }
    std::sort(notes.begin(),notes.end(),[](const auto& a,const auto& b) {
        if (a.note.voice != b.note.voice) return a.note.voice < b.note.voice;
        if (a.note.pitch != b.note.pitch) return a.note.pitch < b.note.pitch;
        if (a.on != b.on) return a.on < b.on;
        if (a.note.confidence != b.note.confidence) return a.note.confidence > b.note.confidence;
        return a.note.id < b.note.id;
    });
    std::vector<TickNote> repaired; repaired.reserve(notes.size());
    for (auto n : notes) {
        if (!repaired.empty()) {
            auto& previous = repaired.back();
            if (previous.note.voice == n.note.voice && previous.note.pitch == n.note.pitch) {
                if (previous.on == n.on) { ++result.repairs; continue; }
                if (previous.off > n.on) { previous.off = n.on; ++result.repairs; }
            }
        }
        repaired.push_back(n);
    }
    std::array<std::vector<Event>,4> voices;
    for (const auto& n : repaired) {
        auto& events = voices[static_cast<std::size_t>(n.note.voice)];
        events.push_back({n.on,2,n.note.voice,n.note.pitch,n.note.id,{static_cast<std::uint8_t>(0x90+n.note.voice),static_cast<std::uint8_t>(n.note.pitch),static_cast<std::uint8_t>(n.note.velocity)}});
        events.push_back({n.off,1,n.note.voice,n.note.pitch,n.note.id,{static_cast<std::uint8_t>(0x80+n.note.voice),static_cast<std::uint8_t>(n.note.pitch),0}});
    }
    auto& bytes = result.bytes;
    bytes.insert(bytes.end(),{'M','T','h','d'}); big(bytes,6,4); big(bytes,profile.type0 ? 0 : 1,2);
    int tracks = 1;
    if (!profile.type0) for (int i = 0; i < 4; ++i)
        if (!voices[static_cast<std::size_t>(i)].empty() || (i == 0 && profile.selection != ExportSelection::Generated)) ++tracks;
    big(bytes,static_cast<std::uint32_t>(tracks),2); big(bytes,midiPpq,2);
    std::vector<Event> conductor; metadata(conductor,clip,profile);
    if (profile.type0) {
        for (auto& voice : voices) conductor.insert(conductor.end(),std::make_move_iterator(voice.begin()),std::make_move_iterator(voice.end()));
        track(bytes,std::move(conductor),"Voice-to-MIDI",end);
    } else {
        track(bytes,std::move(conductor),"Conductor",end);
        constexpr const char* names[]{"Melody","Harmony 1","Harmony 2","Harmony 3"};
        for (int i = 0; i < 4; ++i) if (!voices[static_cast<std::size_t>(i)].empty() || (i == 0 && profile.selection != ExportSelection::Generated))
            track(bytes,std::move(voices[static_cast<std::size_t>(i)]),names[i],end);
    }
    result.valid = true; return result;
}
}
