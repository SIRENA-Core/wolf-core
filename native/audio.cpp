#include "audio.hpp"
#define STB_VORBIS_HEADER_ONLY
#include <stb_vorbis.c>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>

namespace wolf {
Audio::Audio() {
    if (SDL_InitSubSystem(SDL_INIT_AUDIO))
        device = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
    if (!device) SDL_Log("Sound disabled: %s", SDL_GetError());
}

Audio::~Audio() {
    stop();
    if (device) SDL_CloseAudioDevice(device);
}

const Audio::Clip& Audio::decode(const fs::path& data, const std::string& file) {
    auto it = clips.find(file);
    if (it != clips.end()) return it->second;
    auto path = asset(data, file, ".ogg");
    auto bytes = fs::file_size(path);
    if (!bytes || bytes > 4 * 1024 * 1024) throw std::runtime_error("Invalid SE size");
    std::vector<uint8_t> encoded(static_cast<size_t>(bytes));
    std::ifstream stream(path, std::ios::binary);
    if (!stream.read(reinterpret_cast<char*>(encoded.data()), encoded.size()))
        throw std::runtime_error("Incomplete SE");
    std::unique_ptr<stb_vorbis, decltype(&stb_vorbis_close)> decoder(
        stb_vorbis_open_memory(encoded.data(), int(bytes), nullptr, nullptr), stb_vorbis_close);
    if (!decoder) throw std::runtime_error("Invalid Ogg Vorbis stream");
    const auto info = stb_vorbis_get_info(decoder.get());
    if (info.channels < 1 || info.channels > 2 || info.sample_rate < 8000 || info.sample_rate > 96000)
        throw std::runtime_error("Unsupported SE format");
    Clip clip{int(info.sample_rate), {}};
    float block[4096];
    while (auto count = stb_vorbis_get_samples_float_interleaved(decoder.get(), info.channels,
                                                                 block, int(std::size(block)))) {
        if (clip.samples.size() + count * 2 > info.sample_rate * 2 * 10)
            throw std::runtime_error("SE longer than 10 seconds");
        for (int i = 0; i < count * info.channels; i += info.channels) {
            clip.samples.push_back(block[i]);
            clip.samples.push_back(block[i + info.channels - 1]);
        }
    }
    if (clip.samples.empty()) throw std::runtime_error("Empty SE");
    if (clips.size() >= 8) clips.erase(clips.begin());
    return clips.emplace(file, std::move(clip)).first->second;
}

void Audio::play(const fs::path& data, const Sound& effect) {
    if (!device) return;
    const auto& clip = decode(data, effect.file);
    auto stereo = clip.samples;
    const float gain = float(effect.volume) / 100;
    const float pan = float(effect.pan) / 255;
    std::array<float, 2> peak{};
    for (size_t i = 0; i < stereo.size(); i += 2) {
        stereo[i] *= gain * (1 - std::max(0.f, pan));
        stereo[i+1] *= gain * (1 + std::min(0.f, pan));
        peak[0] = std::max(peak[0], std::abs(stereo[i]));
        peak[1] = std::max(peak[1], std::abs(stereo[i+1]));
    }
    std::erase_if(voices, [](auto& v) { return SDL_GetAudioStreamQueued(v.get()) <= 0; });
    if (voices.size() >= 12) voices.pop_front();
    SDL_AudioSpec spec{SDL_AUDIO_F32, 2, clip.frequency};
    Stream voice(SDL_CreateAudioStream(&spec, &spec), SDL_DestroyAudioStream);
    if (!voice || !SDL_BindAudioStream(device, voice.get()) ||
        !SDL_SetAudioStreamFrequencyRatio(voice.get(), float(effect.pitch) / 100) ||
        !SDL_PutAudioStreamData(voice.get(), stereo.data(), int(stereo.size() * sizeof(float))) ||
        !SDL_FlushAudioStream(voice.get())) throw std::runtime_error(SDL_GetError());
    voices.push_back(std::move(voice));
    ++played;
    last_peak = peak;
}
} // namespace wolf
