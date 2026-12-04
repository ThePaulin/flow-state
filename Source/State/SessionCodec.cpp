#include "SessionCodec.h"
#include <bit>
#include <cstring>
#include <stdexcept>
namespace voice_midi {
namespace {
struct Writer {
    std::vector<std::byte> bytes;
    void u(std::uint64_t v, int count = 8) { for (int i = 0; i < count; ++i) bytes.push_back(static_cast<std::byte>((v >> (8 * i)) & 255)); }
    void real(double v) { u(std::bit_cast<std::uint64_t>(v)); }
    void boolean(bool b) { u(b ? 1 : 0, 1); }
    void note(const Note& n) { u(n.id); real(n.start.value); real(n.end.value); u(static_cast<unsigned>(n.pitch), 1); u(static_cast<unsigned>(n.velocity), 1); u(static_cast<unsigned>(n.voice), 1); real(n.confidence); }
};
struct Reader {
    std::span<const std::byte> bytes;
    std::size_t at{};
    std::uint64_t u(int count = 8) {
        if (at > bytes.size() || static_cast<std::size_t>(count) > bytes.size() - at) throw std::runtime_error("truncated state");
        std::uint64_t v = 0;
        for (int i = 0; i < count; ++i) v |= std::uint64_t(std::to_integer<unsigned>(bytes[at++])) << (8 * i);
        return v;
    }
    double real() { return std::bit_cast<double>(u()); }
    bool boolean() { const auto b = u(1); if (b > 1) throw std::runtime_error("invalid bool"); return b == 1; }
    Note note() { Note n; n.id = u(); n.start = {real()}; n.end = {real()}; n.pitch = static_cast<int>(u(1)); n.velocity = static_cast<int>(u(1)); n.voice = static_cast<int>(u(1)); n.confidence = real(); return n; }
    std::size_t count(std::size_t maximum) { const auto n = u(4); if (n > maximum) throw std::runtime_error("state capacity"); return static_cast<std::size_t>(n); }
};
std::uint32_t checksum(std::span<const std::byte> data) {
    std::uint32_t hash = 2166136261U;
    for (auto b : data) { hash ^= std::to_integer<unsigned char>(b); hash *= 16777619U; }
    return hash;
}
}
std::vector<std::byte> encodeSession(const Session& s) {
    if (!validateSession(s)) return {};
    Writer w; w.bytes.reserve(256 + s.edits.size() * 48 + (s.raw ? s.raw->notes.size() * 40 : 0));
    w.u(s.revision); w.boolean(static_cast<bool>(s.raw));
    if (s.raw) {
        w.u(s.raw->takeId); w.u(s.raw->revision); w.real(s.raw->tempo.bpm); w.real(s.raw->length.value);
        w.u(static_cast<unsigned>(s.raw->meter.numerator),1); w.u(static_cast<unsigned>(s.raw->meter.denominator),1); w.u(s.raw->notes.size(), 4);
        for (const auto& n : s.raw->notes) w.note(n);
    }
    w.u(s.edits.size(), 4);
    for (const auto& e : s.edits) { w.note(e.note); w.u(e.sourceId); w.boolean(e.keepPitch); }
    const auto& m = s.music;
    w.boolean(m.key.has_value()); if (m.key) { w.u(static_cast<unsigned>(m.key->tonic), 1); w.u(static_cast<unsigned>(m.key->mode), 1); }
    w.boolean(m.scaleFit); w.u(static_cast<unsigned>(m.grid), 1); w.real(m.strength); w.boolean(m.quantizeEnd); w.real(m.playbackRate);
    w.u(static_cast<unsigned>(m.creative), 1); w.boolean(m.descending); w.boolean(m.drop2); w.u(static_cast<unsigned>(m.inversion), 1);
    w.u(static_cast<unsigned>(m.registerLow), 1); w.u(static_cast<unsigned>(m.registerHigh), 1);
    for (bool b : m.muted) w.boolean(b); for (bool b : m.solo) w.boolean(b);
    w.u(static_cast<unsigned>(m.exportSelection), 1);
    w.u(static_cast<unsigned>(s.capture.bars), 1); w.real(s.capture.tempo.bpm); w.u(static_cast<unsigned>(s.capture.meter.numerator), 1); w.u(static_cast<unsigned>(s.capture.meter.denominator), 1);
    w.boolean(s.capture.hostSync); w.boolean(s.capture.countIn); w.u(static_cast<unsigned>(s.capture.inputChannel), 1);
    w.u(static_cast<unsigned>(s.view.mode), 1); w.u(s.view.selectedId); w.real(s.view.zoom); w.u(static_cast<unsigned>(s.view.lowPitch), 1); w.u(static_cast<unsigned>(s.view.highPitch), 1);
    w.real(s.previewDb); w.real(s.monitorDb); w.boolean(s.monitorEnabled); w.boolean(s.loop);
    const auto selection = s.view.selection(); w.u(selection.size(),4);
    for (auto id : selection) w.u(id);
    Writer envelope; envelope.u(0x00314944494d5456ULL); // "VTMIDI1\0", fixed little endian.
    envelope.u(3, 4); envelope.u(w.bytes.size(), 4); envelope.u(checksum(w.bytes), 4);
    envelope.bytes.insert(envelope.bytes.end(), w.bytes.begin(), w.bytes.end());
    if (envelope.bytes.size() > maxStateBytes) return {};
    return envelope.bytes;
}
std::optional<Session> decodeSession(std::span<const std::byte> bytes) {
    if (bytes.size() < 20 || bytes.size() > maxStateBytes) return std::nullopt;
    try {
        Reader r{bytes};
        if (r.u() != 0x00314944494d5456ULL) return std::nullopt;
        const auto schema = r.u(4);
        if ((schema != 1 && schema != 2 && schema != 3) || r.u(4) != bytes.size() - 20) return std::nullopt;
        if (r.u(4) != checksum(bytes.subspan(20))) return std::nullopt;
        Session s; s.revision = r.u();
        if (r.boolean()) {
            auto raw = std::make_shared<Clip>(); raw->takeId = r.u(); raw->revision = r.u(); raw->tempo = {r.real()}; raw->length = {r.real()};
            if (schema >= 2) raw->meter = {static_cast<int>(r.u(1)),static_cast<int>(r.u(1))};
            const auto count = r.count(maxSourceNotes); raw->notes.reserve(count);
            for (std::size_t i = 0; i < count; ++i) raw->notes.push_back(r.note());
            s.raw = std::move(raw);
        }
        const auto count = r.count(maxSourceNotes); s.edits.reserve(count);
        for (std::size_t i = 0; i < count; ++i) { const auto n = r.note(); const auto source = r.u(); const bool keep = r.boolean(); s.edits.push_back({n, source, keep}); }
        auto& m = s.music;
        if (r.boolean()) m.key = Key{static_cast<int>(r.u(1)), static_cast<ScaleMode>(r.u(1))};
        m.scaleFit = r.boolean(); m.grid = static_cast<Grid>(r.u(1)); m.strength = r.real(); m.quantizeEnd = r.boolean(); m.playbackRate = r.real();
        m.creative = static_cast<CreativeMode>(r.u(1)); m.descending = r.boolean(); m.drop2 = r.boolean(); m.inversion = static_cast<int>(r.u(1));
        m.registerLow = static_cast<int>(r.u(1)); m.registerHigh = static_cast<int>(r.u(1));
        for (auto& b : m.muted) b = r.boolean(); for (auto& b : m.solo) b = r.boolean(); m.exportSelection = static_cast<ExportSelection>(r.u(1));
        s.capture.bars = static_cast<int>(r.u(1)); s.capture.tempo = {r.real()}; s.capture.meter = {static_cast<int>(r.u(1)), static_cast<int>(r.u(1))};
        s.capture.hostSync = r.boolean(); s.capture.countIn = r.boolean(); s.capture.inputChannel = static_cast<int>(r.u(1));
        s.view.mode = static_cast<NoteView>(r.u(1)); s.view.selectedId = r.u(); s.view.zoom = r.real(); s.view.lowPitch = static_cast<int>(r.u(1)); s.view.highPitch = static_cast<int>(r.u(1));
        s.previewDb = r.real(); s.monitorDb = r.real(); s.monitorEnabled = r.boolean(); s.loop = r.boolean();
        if (schema >= 3) {
            const auto selected = r.count(maxSourceNotes); s.view.selectedIds.reserve(selected);
            for (std::size_t i = 0; i < selected; ++i) s.view.selectedIds.push_back(r.u());
            if (selected == 0 && s.view.selectedId != 0) return std::nullopt;
        } else if (s.view.selectedId != 0) s.view.selectedIds.push_back(s.view.selectedId);
        if (schema == 1 && s.raw) {
            auto migrated = std::make_shared<Clip>(*s.raw); migrated->meter = s.capture.meter;
            // V1 stored only next-take meter. Above 48 quarter notes, a valid
            // 16-bar source can only have been 4/4 among the supported meters.
            if (migrated->meter.numerator == 3 && migrated->meter.denominator == 4 && migrated->length.value > 48) migrated->meter = {4,4};
            s.raw = std::move(migrated);
        }
        if (r.at != bytes.size() || !validateSession(s)) return std::nullopt;
        return s;
    } catch (...) { return std::nullopt; }
}
}
