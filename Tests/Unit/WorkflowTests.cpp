#include "Core/Session.h"
#include "State/SessionCodec.h"
#include "Midi/PreviewEngine.h"
#include "Theory/Voicing.h"
#include "AllocationProbe.h"
#include <bit>
#include <cmath>
#include <iostream>
#include <limits>
#include <random>
#include <fstream>
#include <stdexcept>
using namespace voice_midi;
namespace {
void check(bool b, const char* message) { if (!b) throw std::runtime_error(message); }
void near(double a, double b, double tolerance = 1e-10) { check(std::isfinite(a) && std::abs(a - b) <= tolerance, "numeric comparison"); }
Session fixture() { return sessionFromClip({1, 1, {120}, {4}, {{1,{.13},{.63},61,100,0,.9},{2,{1.13},{1.63},66,90,0,.8},{3,{2.13},{2.63},71,80,0,.7}}}); }
void historySnapshots() {
    Clip clip{55,1,{120},{16},{}};
    for (int i = 0; i < 129; ++i) clip.notes.push_back({static_cast<std::uint64_t>(i+1),{i*.1},{i*.1+.05},60,100,0,.9});
    auto s = sessionFromClip(std::move(clip)); SessionHistory history;
    s.view.selectedIds = {64,65,128,129}; s.view.selectedId = 65;
    std::vector<std::vector<std::byte>> expected{encodeSession(s)};
    for (int i = 0; i < 70; ++i) {
        history.commit(s);
        for (auto index : {63U,64U,127U,128U}) {
            s.edits[index].note.velocity = 30+i; s.edits[index].note.pitch = 60+i%12;
            s.edits[index].note.start.value = s.raw->notes[index].start.value+(i%3)*.001;
            s.edits[index].note.end.value = s.raw->notes[index].end.value-(i%3)*.001;
            s.edits[index].note.confidence = .5+i/200.;
            s.edits[index].keepPitch = i%2 != 0;
        }
        s.view.selectedIds = i%2 == 0 ? std::vector<std::uint64_t>{64,65,128,129} : std::vector<std::uint64_t>{1,129};
        s.view.selectedId = i%2 == 0 ? 65 : 129;
        s.music.strength = i/100.; s.loop = i%2 != 0; s.view.zoom = 1+i%4; ++s.revision;
        check(validateSession(s),"history boundary fixture valid"); expected.push_back(encodeSession(s));
    }
    for (int i = 69; i >= 6; --i)
        check(history.undo(s) && encodeSession(s) == expected[static_cast<std::size_t>(i)],"bounded undo preserves every note/metadata bit across chunk boundaries");
    check(!history.canUndo(),"history retains exactly 64 prior states");
    for (int i = 7; i <= 70; ++i)
        check(history.redo(s) && encodeSession(s) == expected[static_cast<std::size_t>(i)],"redo restores exact full snapshots independently of shared storage");
    check(!history.canRedo(),"redo exhausted");
    check(history.undo(s),"branch undo"); const auto before = encodeSession(s); history.commit(s);
    check(deleteNote(s,1),"branch deletion changes chunk alignment"); const auto removed = encodeSession(s);
    check(!history.canRedo() && history.undo(s) && encodeSession(s) == before,"new branch clears redo and restores deletion");
    check(history.redo(s) && encodeSession(s) == removed,"redo restores changed-length edit storage");
    history.clear(); check(!history.canUndo() && !history.canRedo() && encodeSession(s) == removed,"clearing history preserves current composition");
}
void transforms() {
    auto s = fixture();
    for (int tonic = 0; tonic < 12; ++tonic) for (auto mode : {ScaleMode::Major, ScaleMode::NaturalMinor}) {
        s.music.key = Key{tonic, mode}; s.music.scaleFit = true;
        auto output = render(s); check(output.valid, "valid all-root scale transformation");
        const auto scale = *Scale::create(tonic, mode);
        for (const auto& n : output.clip.notes) check(scale.containsMidiPitch(n.pitch), "all fitted notes in selected scale");
    }
    s.music.key = Key{0,ScaleMode::Major};
    auto r = render(s); check(r.clip.notes[0].pitch == 60 && r.clip.notes[1].pitch == 65 && r.clip.notes[2].pitch == 71, "C major nearest lower tie examples");
    s.edits[0].keepPitch = true; check(render(s).clip.notes[0].pitch == 61, "explicit pitch lock exemption");
    s.music.key = Key{2,ScaleMode::Major}; s.edits[0].keepPitch = false; s.edits[0].note.pitch = 60;
    check(render(s).clip.notes[0].pitch == 59, "D major C maps to lower equidistant B");
    s = fixture();
    for (auto grid : {Grid::Quarter, Grid::Eighth, Grid::Sixteenth, Grid::ThirtySecond, Grid::EighthTriplet, Grid::SixteenthTriplet}) {
        for (double strength : {0.,.5,1.}) {
            s.music.grid = grid; s.music.strength = strength;
            const auto result = render(s); check(result.valid, "grid render valid");
            const double expected = .13 + strength * (gridBeats(grid) * std::floor(.13 / gridBeats(grid) + .5) - .13);
            near(result.clip.notes[0].start.value, expected); near(result.clip.notes[0].end.value - result.clip.notes[0].start.value, .5);
            for (int repeat = 0; repeat < 100; ++repeat) near(render(s).clip.notes[0].start.value, expected);
        }
    }
    s.music.grid = Grid::Sixteenth; s.music.strength = .5; near(render(s).clip.notes[0].start.value,.19);
    s.music.strength = 1; near(render(s).clip.notes[0].start.value,.25);
    s.edits[1].note.start = {.14}; s.edits[1].note.end = {.8}; s.edits[1].note.confidence = .95;
    r = render(s); check(r.valid && r.clip.notes.size() == 2 && r.clip.notes[0].id == 8 && !r.warnings.empty(), "onset collision keeps higher confidence and warns");
    s = fixture(); s.music.strength = 0; s.edits[0].note.end = {1.3};
    r = render(s); near(r.clip.notes[0].end.value, 1.13); check(!r.warnings.empty(), "overlap repair visible");
    for (double speed : {.5,1.,2.}) {
        s = fixture(); s.music.strength = 0; s.music.playbackRate = speed; r = render(s);
        near(r.clip.length.value,4 / speed); near(r.clip.notes[0].start.value,.13 / speed);
        check(r.clip.notes[0].pitch == 61 && r.clip.notes[0].velocity == 100, "speed preserves pitch and velocity");
        check(moveNote(s,1,.5,1), "source edit maps processed delta"); near(s.edits[0].note.start.value,.13 + .5 * speed);
    }
    s = fixture(); SessionHistory history;
    history.commit(s); check(splitNote(s,1,.4), "split source note"); check(s.edits.size() == 4 && validateSession(s), "split lineage valid");
    history.commit(s); check(deleteNote(s,1), "delete source");
    check(history.undo(s) && s.edits.size() == 4 && history.undo(s) && s.edits.size() == 3, "undo split/delete");
    check(history.redo(s) && s.edits.size() == 4, "redo split");
    for (int i = 0; i < 70; ++i) history.commit(s);
    int count = 0; while (history.undo(s)) ++count; check(count == 64, "bounded undo history");
    s = fixture(); check(suggestKeys(*s.raw).insufficient, "three reliable notes insufficient for key inference");
    auto raw = *s.raw; raw.notes.push_back({4,{3},{3.5},60,100,0,.9});
    auto suggestions = suggestKeys(raw); check(!suggestions.insufficient, "key suggestion enough evidence");
    for (const auto& candidate : suggestions.candidates) check(std::isfinite(candidate.score), "finite Pearson score");
    check(!s.music.key.has_value(), "suggestion never chooses active key");
    for (double rate : {.5,1.,2.}) {
        s = fixture(); s.music.strength = 1; s.music.playbackRate = rate;
        const auto before = render(s).clip.notes[0];
        check(splitNote(s,1,(before.start.value+before.end.value)/2),"processed split maps to source delta");
        near(s.edits[0].note.end.value,.38); near(s.raw->notes[0].end.value,.63);
    }
    s = fixture(); s.music.strength = 1; s.music.muted[0] = true;
    check(render(s).clip.notes.empty() && splitNote(s,1,.5),"muted source remains splittable in processed coordinates");
    near(s.edits[0].note.end.value,.38);
    s = fixture(); check(setVelocityMode(s,VelocityMode::Fixed100),"fixed velocity action");
    for (const auto& e : s.edits) check(e.note.velocity == 100,"fixed 100 applied to source edit layer");
    check(setVelocityMode(s,VelocityMode::Measured),"restore measured dynamics"); check(s.edits[2].note.velocity == 80,"measured dynamics preserved in raw source");
    setVelocityMode(s,VelocityMode::Normalize); const auto normalized = s.edits;
    setVelocityMode(s,VelocityMode::Normalize);
    for (std::size_t i = 0; i < s.edits.size(); ++i) check(s.edits[i].note.velocity == normalized[i].note.velocity,"normalization recomputes from measured baseline");
}
void state() {
    auto s = fixture(); s.music.key = Key{9,ScaleMode::NaturalMinor}; s.music.scaleFit = true;
    s.edits[0].keepPitch = true; s.view.selectedId = 1; s.music.playbackRate = .5; s.loop = true;
    auto bytes = encodeSession(s); auto decoded = decodeSession(bytes);
    check(decoded && encodeSession(*decoded) == bytes, "complete canonical state round trip");
    auto a = render(s), b = render(*decoded); near(a.clip.length.value,b.clip.length.value);
    for (std::size_t i = 0; i < a.clip.notes.size(); ++i) { near(a.clip.notes[i].start.value,b.clip.notes[i].start.value); check(a.clip.notes[i].pitch == b.clip.notes[i].pitch,"recall rendered pitches"); }
    check(decodeSession(encodeSession(Session{})).has_value(), "empty session persists settings");
    s.capture.meter = {3,4}; decoded = decodeSession(encodeSession(s));
    check(decoded && decoded->raw->meter.numerator == 4 && decoded->capture.meter.numerator == 3,"frozen source meter independent of next take");
    std::ifstream oldFile(std::string(VOICE_MIDI_FIXTURE_DIR)+"/session-v1.vms",std::ios::binary);
    std::vector<char> legacy((std::istreambuf_iterator<char>(oldFile)),{});
    const auto migrated = decodeSession({reinterpret_cast<const std::byte*>(legacy.data()),legacy.size()});
    check(migrated && migrated->edits.size() == 8 && migrated->raw->meter.numerator == 4,"schema 1 migrates to frozen-meter schema 2");
    check(encodeSession(*migrated)[8] == std::byte{3},"migrated state writes current schema");
    std::ifstream v2File(std::string(VOICE_MIDI_FIXTURE_DIR)+"/session-v2.vms",std::ios::binary);
    std::vector<char> v2((std::istreambuf_iterator<char>(v2File)),{});
    const auto migratedV2 = decodeSession({reinterpret_cast<const std::byte*>(v2.data()),v2.size()});
    check(migratedV2 && migratedV2->view.selectedIds == std::vector<std::uint64_t>{1},"schema 2 preserves its primary as a single-note selection");
    auto groupState = *decoded; groupState.view.selectedId = 2; groupState.view.selectedIds = {1,2,3};
    const auto groupRestored = decodeSession(encodeSession(groupState));
    check(groupRestored && groupRestored->view.selectedIds == groupState.view.selectedIds && groupRestored->view.selectedId == 2,"group and primary selection survive state recall");
    groupState.view.selectedIds = {1,2,2}; check(encodeSession(groupState).empty(),"duplicate selected IDs rejected");
    groupState.view.selectedIds = {1,3}; check(encodeSession(groupState).empty(),"primary outside selected group rejected");
    groupState.view.selectedIds = {1,2,999}; check(encodeSession(groupState).empty(),"missing selected source ID rejected");
    for (std::size_t n = 0; n < bytes.size(); ++n) check(!decodeSession(std::span(bytes).first(n)), "every truncated state rejected");
    auto corrupt = bytes; corrupt[8] = std::byte{99}; check(!decodeSession(corrupt), "unknown schema rejected");
    corrupt = bytes; corrupt[30] ^= std::byte{1}; check(!decodeSession(corrupt), "corruption rejected");
    std::vector<std::byte> oversized(maxStateBytes + 1); check(!decodeSession(oversized), "oversized state rejected before parsing");
    s.music.strength = std::numeric_limits<double>::quiet_NaN(); check(encodeSession(s).empty(), "nonfinite parameter rejected");
    s = fixture(); s.edits[0].sourceId = 999; check(encodeSession(s).empty(), "invalid source reference rejected");
    s = fixture(); s.edits[1].note.id = 1; check(encodeSession(s).empty(), "duplicate edit identity rejected");
    s = fixture(); s.edits[0].note.velocity = 0; check(encodeSession(s).empty(), "untrusted velocity rejected");
    std::mt19937 random(1234);
    for (int i = 0; i < 1000; ++i) {
        corrupt = bytes; corrupt[static_cast<std::size_t>(random()) % corrupt.size()] ^= std::byte{0xff};
        check(!decodeSession(corrupt), "mutated state rejected");
    }
    const auto resign = [](std::vector<std::byte>& data) {
        std::uint32_t hash = 2166136261U;
        for (std::size_t i = 20; i < data.size(); ++i) { hash ^= std::to_integer<unsigned char>(data[i]); hash *= 16777619U; }
        for (int i = 0; i < 4; ++i) data[static_cast<std::size_t>(16+i)] = static_cast<std::byte>((hash >> (8*i)) & 255);
    };
    const auto put = [](auto& data,std::size_t offset,std::uint64_t value,int count) { for (int i = 0; i < count; ++i) data[offset+static_cast<std::size_t>(i)] = static_cast<std::byte>((value >> (8*i)) & 255); };
    s = fixture(); auto longRaw = std::make_shared<Clip>(*s.raw); longRaw->length = {64}; s.raw = longRaw; s.capture.meter = {3,4};
    auto oldLong = encodeSession(s); oldLong.resize(oldLong.size()-4); oldLong.erase(oldLong.begin()+61,oldLong.begin()+63);
    put(oldLong,8,1,4); put(oldLong,12,oldLong.size()-20,4); resign(oldLong);
    const auto recoveredLong = decodeSession(oldLong);
    check(recoveredLong && recoveredLong->raw->meter.numerator == 4 && recoveredLong->capture.meter.numerator == 3,"legacy long 4/4 clip survives next-take 3/4 preference");
    // V3 preserves the v2 prefix; these attacks also have valid checksums.
    corrupt = bytes; put(corrupt,75,std::bit_cast<std::uint64_t>(std::numeric_limits<double>::quiet_NaN()),8); resign(corrupt); check(!decodeSession(corrupt),"nonfinite loaded timestamp rejected");
    corrupt = bytes; put(corrupt,63,4097,4); resign(corrupt); check(!decodeSession(corrupt),"oversized loaded note count rejected before reserve");
    corrupt = bytes; corrupt[91] = std::byte{255}; resign(corrupt); check(!decodeSession(corrupt),"loaded MIDI pitch bounds");
    corrupt = bytes; corrupt[92] = std::byte{0}; resign(corrupt); check(!decodeSession(corrupt),"loaded zero velocity rejected");
    corrupt = bytes; put(corrupt,211,999,8); resign(corrupt); check(!decodeSession(corrupt),"loaded invalid lineage rejected");
    corrupt = bytes; put(corrupt,220,1,8); resign(corrupt); check(!decodeSession(corrupt),"loaded duplicate source edit ID rejected");
    corrupt = bytes; put(corrupt,corrupt.size()-12,4097,4); resign(corrupt); check(!decodeSession(corrupt),"oversized selected group rejected before reserve");
    corrupt = bytes; put(corrupt,corrupt.size()-8,999,8); resign(corrupt); check(!decodeSession(corrupt),"valid-checksum selection with missing source ID rejected");
    corrupt = bytes; corrupt.resize(corrupt.size()-8); put(corrupt,corrupt.size()-4,0,4); put(corrupt,12,corrupt.size()-20,4); resign(corrupt);
    check(!decodeSession(corrupt),"explicit v3 empty selection cannot retain a nonzero primary");
}
void groupEdits() {
    constexpr std::array<std::uint64_t,2> group{1,2};
    for (double rate : {.5,1.,2.}) {
        auto s = fixture(); s.music.playbackRate = rate; s.music.strength = 1;
        const auto raw = s.raw;
        check(moveNotes(s,group,.25,2),"group move maps through rate atomically");
        near(s.edits[0].note.start.value,.13+.25*rate); near(s.edits[1].note.start.value,1.13+.25*rate);
        check(s.edits[0].note.pitch == 63 && s.edits[1].note.pitch == 68 && s.edits[2].note.pitch == 71,"group pitch delta excludes unselected source");
        check(resizeNotes(s,group,.1),"group duration delta"); near(s.edits[0].note.end.value,.63+.35*rate);
        check(s.raw == raw && s.raw->notes[0].pitch == 61,"group edits preserve immutable raw clip");
        const auto before = encodeSession(s);
        check(!moveNotes(s,group,-100,0) && encodeSession(s) == before,"one boundary violation rejects entire move");
        check(!moveNotes(s,group,0,65) && encodeSession(s) == before,"one illegal pitch rejects entire move");
        check(!resizeNotes(s,group,-10) && encodeSession(s) == before,"group resize cannot invert a duration");
        const std::array<std::uint64_t,2> missing{1,999}, duplicate{1,1};
        check(!deleteNotes(s,missing) && !moveNotes(s,duplicate,1,0) && !resizeNotes(s,missing,1)
            && encodeSession(s) == before,"missing/duplicate group identities have no partial effects");
        SessionHistory history; history.commit(s); s.view.selectedId = 1;
        check(deleteNotes(s,group) && s.edits.size() == 1 && s.view.selectedId == 0,"group deletion clears primary and preserves other note");
        check(history.undo(s) && encodeSession(s) == before && !history.canUndo(),"entire group deletion is one undo command");
    }
}
void creative() {
    const Key c{0,ScaleMode::Major}, a{9,ScaleMode::NaturalMinor};
    const int melody[]{60,62,64}, thirds[]{64,65,67}, minorMelody[]{57,59,60}, minorThirds[]{60,62,64};
    for (int i = 0; i < 3; ++i) {
        check(diatonicHarmony(melody[i],c,2,36,96) == thirds[i],"C major diatonic third example");
        check(diatonicHarmony(minorMelody[i],a,2,36,96) == minorThirds[i],"A minor diatonic third example");
    }
    check(diatonicHarmony(60,c,5,36,96) == 69 && diatonicHarmony(60,c,-2,36,96) == 57,"sixth above and third below");
    check(diatonicHarmony(60,Key{0,ScaleMode::NaturalMinor},5,36,96) == 68,"minor sixth is scale-based");
    const std::array<std::array<int,3>,5> expected{{{60,64,67},{64,67,72},{67,72,76},{52,60,67},{55,64,72}}};
    for (int i = 0; i < 5; ++i) {
        auto chord = diatonicTriad(60,c,i < 3 ? i : i-3,i >= 3,36,96); check(chord.has_value(),"triad voicing available");
        auto sorted = *chord; std::sort(sorted.begin(),sorted.end()); check(sorted == expected[static_cast<std::size_t>(i)],"explicit inversion/drop-2 example");
    }
    check((*diatonicTriad(60,c,1,false,36,96))[0] == 72,"root voice identity survives inversion");
    check(!diatonicHarmony(61,c,2,36,96) && !diatonicTriad(60,c,0,false,61,66),"chromatic and impossible register rejected");
    auto chord = *diatonicTriad(60,c,0,false,72,84); check(chord[0] == 72 && chord[1] == 76 && chord[2] == 79,"common chord octave mapping");
    for (int tonic = 0; tonic < 12; ++tonic) for (auto mode : {ScaleMode::Major,ScaleMode::NaturalMinor}) {
        const Key key{tonic,mode}; const auto scale = *Scale::create(tonic,mode);
        for (int pitch = 0; pitch < 128; ++pitch) if (scale.containsMidiPitch(pitch)) {
            for (int steps : {-5,-2,2,5}) { const auto generated = diatonicHarmony(pitch,key,steps,36,96); check(generated && scale.containsMidiPitch(*generated) && *generated >= 36 && *generated <= 96,"all-root legal harmony/register"); }
        }
    }
    auto s = fixture(); s.music.key = c; s.music.strength = 0; s.music.creative = CreativeMode::Third;
    auto output = render(s); check(output.valid && output.clip.notes.size() == 4 && output.warnings.size() == 2,"chromatic melody retained, generated tones omitted visibly");
    s.music.scaleFit = true; output = render(s); check(output.clip.notes.size() == 6,"scale fit permits diatonic generation");
    s.edits[0].keepPitch = true; output = render(s); check(output.clip.notes.size() == 5,"locked chromatic note exempt from fit and harmony");
    s.edits[0].keepPitch = false; s.music.creative = CreativeMode::Triad; output = render(s); check(output.valid && output.clip.notes.size() == 9,"three-role triads without duplicate root");
    s.music.solo[1] = true; output = render(s); check(output.clip.notes.size() == 3,"per-voice solo"); for (const auto& n : output.clip.notes) check(n.voice == 1,"only solo voice rendered");
    s.music.muted[1] = true; check(render(s).clip.notes.empty(),"mute takes priority over solo");
    auto restored = decodeSession(encodeSession(s)); check(restored && render(*restored).clip.notes.empty(),"creative mute/solo state recall");
    Clip maximum{1,1,{120},{41},{}};
    for (std::uint64_t i = 1; i <= maxSourceNotes; ++i) maximum.notes.push_back({i,{static_cast<double>(i-1)*.01},{static_cast<double>(i-1)*.01+.005},60,100,0,1});
    s = sessionFromClip(std::move(maximum)); s.music.key = c; s.music.strength = 0; s.music.creative = CreativeMode::Triad;
    output = render(s); check(output.valid && output.clip.notes.size() == maxSourceNotes*3,"maximum melody produces bounded triads");
}
void preview() {
    auto engine = std::make_unique<PreviewEngine>(); engine->prepare({48000});
    // Onset at sample 32; preserve a trailing rest and end exactly at sample 256.
    const auto beats = [](int frames) { return QuarterNotes{static_cast<double>(frames) / 24000}; };
    Clip clip{1,1,{120},beats(256),{{4,beats(32),beats(96),69,100,0,1}}};
    check(engine->publish(clip,{120},false),"preview bank compiled"); engine->start();
    std::array<float,512> left{}, right{};
    std::size_t allocations{}, frees{};
    { allocation_probe::Guard guard; engine->process(left.data(),right.data(),128,{},-12); allocations = allocation_probe::allocations; frees = allocation_probe::deallocations; }
    check(allocations == 0 && frees == 0,"preview callback no new/delete");
    for (int i = 0; i <= 32; ++i) check(left[static_cast<std::size_t>(i)] == 0,"sample accurate silent lead-in");
    check(std::abs(left[40]) > 0 && left == right,"internal synth renders to both outputs");
    left.fill(0); right.fill(0); engine->process(left.data(),right.data(),512,{},-12);
    check(!engine->playing(),"preview stops at clip length");
    for (std::size_t i = 128; i < left.size(); ++i) check(left[i] == 0,"no stuck note past clip end");
    clip.revision = 2; check(engine->publish(clip,{120},true),"loop bank"); engine->start();
    left.fill(0); engine->process(left.data(),nullptr,512,{},-12); check(engine->playing(),"loop wraps");
    engine->stop(); left.fill(0); engine->process(left.data(),nullptr,512,{},-12);
    check(!engine->playing(),"panic stop"); for (float sample : left) check(sample == 0,"panic silences all voices");
    engine->prepare({96000}); engine->start(); left.fill(0); engine->process(left.data(),nullptr,512,{},-12);
    check(!engine->playing(),"device rate invalidates old schedule");
    engine->prepare({48000}); clip.revision = 3; check(engine->publish(clip,{120},false,true),"host preview bank"); engine->start();
    const auto host = [](std::int64_t frame) {
        const double ppq = static_cast<double>(frame)/24000;
        return TransportSnapshot{frame,ppq,120.,std::floor(ppq/4)*4,Meter{4,4},true};
    };
    left.fill(0); engine->process(left.data(),nullptr,128,host(95968),-12);
    for (int i = 0; i <= 64; ++i) check(left[static_cast<std::size_t>(i)] == 0,"preview waits next bar plus note lead-in");
    check(std::abs(left[70]) > 0,"preview starts at correct host sample");
    left.fill(0); engine->process(left.data(),nullptr,128,host(0),-12); check(!engine->playing(),"host seek stops preview");
    for (float sample : left) check(sample == 0,"host discontinuity panics voices");
    clip.notes.clear(); clip.revision = 4;
    for (int i = 0; i < 17; ++i) clip.notes.push_back({static_cast<std::uint64_t>(i+1),{0},beats(200),60+i,100,0,1});
    check(engine->publish(clip,{120},false),"bounded polyphony bank"); engine->start(); left.fill(0); engine->process(left.data(),nullptr,128,{},-12);
    check(engine->stolenVoices() == 1,"17 notes deterministically use 16 voices");
    engine->stop(); left.fill(0); engine->process(left.data(),nullptr,128,{},-12);
    for (float sample : left) check(sample == 0,"voice stealing stop has no stuck notes");
}
}
int main() { try { transforms(); historySnapshots(); state(); groupEdits(); creative(); preview(); std::cout << "Workflow, group editing, state, creative and preview tests passed\n"; } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; } }
