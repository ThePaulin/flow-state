#include "DSP/Analyzer.h"
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <numbers>
#include <stdexcept>
using namespace voice_midi;
namespace {
std::uint32_t u32(const unsigned char* p) { return p[0] | (std::uint32_t(p[1]) << 8) | (std::uint32_t(p[2]) << 16) | (std::uint32_t(p[3]) << 24); }
std::uint16_t u16(const unsigned char* p) { return static_cast<std::uint16_t>(p[0] | (std::uint16_t(p[1]) << 8)); }
std::vector<float> loadWav(const char* path, double& rate) {
    std::ifstream file(path, std::ios::binary);
    std::array<unsigned char, 12> riff{};
    if (!file.read(reinterpret_cast<char*>(riff.data()), 12) || std::string(reinterpret_cast<char*>(riff.data()), 4) != "RIFF"
        || std::string(reinterpret_cast<char*>(riff.data() + 8), 4) != "WAVE" || u32(riff.data() + 4) > 100000000) throw std::runtime_error("Expected bounded RIFF/WAVE input");
    int format = 0, channels = 0, bits = 0;
    for (int chunks = 0; chunks < 1024 && file; ++chunks) {
        std::array<unsigned char, 8> header{};
        if (!file.read(reinterpret_cast<char*>(header.data()), 8)) break;
        const std::string name(reinterpret_cast<char*>(header.data()), 4);
        const auto bytes = u32(header.data() + 4);
        if (bytes > 100000000) throw std::runtime_error("Oversized WAV chunk");
        if (name == "fmt ") {
            std::array<unsigned char, 16> fmt{};
            if (bytes < 16 || !file.read(reinterpret_cast<char*>(fmt.data()), 16)) throw std::runtime_error("Invalid WAV format");
            format = u16(fmt.data()); channels = u16(fmt.data() + 2); rate = u32(fmt.data() + 4); bits = u16(fmt.data() + 14);
            if (!isSupported(SampleRate{rate}) || (channels != 1 && channels != 2) || !((format == 1 && bits == 16) || (format == 3 && bits == 32)))
                throw std::runtime_error("Use mono/stereo PCM16 or float32 WAV at a supported sample rate");
            file.seekg(static_cast<std::streamoff>(bytes - 16 + (bytes & 1)), std::ios::cur);
        } else if (name == "data") {
            const int frameBytes = channels * (bits / 8);
            if (frameBytes == 0 || bytes % static_cast<unsigned>(frameBytes) != 0) throw std::runtime_error("Missing format or incomplete WAV frame");
            const auto frames = bytes / static_cast<unsigned>(frameBytes);
            if (frames == 0 || frames > rate * 120) throw std::runtime_error("WAV must contain 0–120 seconds of audio");
            std::vector<float> audio(frames);
            std::array<unsigned char, 8> frame{};
            for (auto& sample : audio) {
                if (!file.read(reinterpret_cast<char*>(frame.data()), frameBytes)) throw std::runtime_error("Truncated WAV data");
                sample = format == 3 ? std::bit_cast<float>(u32(frame.data())) : static_cast<float>(std::bit_cast<std::int16_t>(u16(frame.data()))) / 32768;
            }
            return audio;
        } else file.seekg(static_cast<std::streamoff>(bytes + (bytes & 1)), std::ios::cur);
    }
    throw std::runtime_error("WAV has no supported data chunk");
}
}
int main(int argc, char** argv) {
    try {
        if (argc != 3) { std::cerr << "Usage: VoiceMidiAnalyze input.wav output.csv (selected input L; explicit diagnostic output)\n       VoiceMidiAnalyze --synthetic output.csv\n"; return 2; }
        double rate = 48000;
        std::vector<float> audio;
        if (std::string(argv[1]) == "--synthetic") {
            audio.resize(48000 * 8);
            for (std::size_t i = 0; i < audio.size(); ++i) {
                const double seconds = static_cast<double>(i) / rate;
                const int note = static_cast<int>(seconds);
                if (note < 1 || note > 6 || seconds - note > .7) continue;
                const double hz = 220 * std::pow(2., (note - 1) / 12.);
                audio[i] = static_cast<float>(.3 * std::sin(2 * std::numbers::pi * hz * seconds));
            }
        } else audio = loadWav(argv[1], rate);
        CaptureMetadata m; m.takeId = 1; m.rate = {rate}; m.frames = {static_cast<std::int64_t>(audio.size())};
        const auto begin = std::chrono::steady_clock::now();
        auto result = analyze(audio, m, 1);
        const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
        if (result.error != AnalysisError::None && result.error != AnalysisError::NoReliableNotes) throw std::runtime_error("Analysis failed");
        std::ofstream out(argv[2]);
        out << "seconds,hz,continuous_midi,periodicity,rms,voiced,padded\n";
        for (const auto& frame : result.frames) out << frame.time.value << ',' << frame.frequency << ',' << frame.midiPitch << ',' << frame.periodicity << ',' << frame.rms << ',' << frame.voiced << ',' << frame.padded << '\n';
        if (!out) throw std::runtime_error("Cannot write diagnostics");
        std::ofstream notes(std::string(argv[2]) + ".notes.csv");
        notes << "id,start_seconds,end_seconds,midi,velocity,confidence,low_confidence\n";
        for (const auto& n : result.notes) notes << n.id << ',' << n.start.value << ',' << n.end.value << ',' << n.pitch << ',' << n.velocity << ',' << n.periodicity << ',' << n.lowConfidence << '\n';
        if (!notes) throw std::runtime_error("Cannot write note diagnostics");
        std::cout << result.notes.size() << " notes; " << result.frames.size() << " frames; analysis " << elapsed << " s\n";
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
