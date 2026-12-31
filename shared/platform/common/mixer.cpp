#include "mixer.hpp"

#include <cstring>

#include <algorithm>
#include <cstdlib>

#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-value"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wsign-compare"
#ifndef __clang__
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#endif
#endif
#include "../../../apps/knowledge-is-power/port/third_party/stb_vorbis.c"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace playlink {

static constexpr int kRate = 48000, kMostVoices = 16;
static constexpr size_t kLong = 200000;         // bytes; longer files are unpacked while they play

Mixer::~Mixer() { stopAll(); }

void Mixer::read(Clip& c) {
    if (c.ready) return;
    c.ready = true;
    if (!readFile(c.path, c.file)) return;
    int channels = 0, rate = 0, n = 0;
    short* pcm = nullptr;
    if (c.file.size() > 44 && !std::memcmp(c.file.data(), "RIFF", 4)) {         // 16 bits, as the tools write them: 44 bytes and the samples
        channels = c.file[22];
        rate = c.file[24] | c.file[25] << 8 | c.file[26] << 16;
        const size_t size = c.file.size() - 44;
        pcm = (short*)malloc(size);
        if (pcm && channels) { std::memcpy(pcm, &c.file[44], size); n = (int)(size / 2 / (size_t)channels); }
    } else {
        if (c.file.size() > kLong) return;
        n = stb_vorbis_decode_memory(c.file.data(), (int)c.file.size(), &channels, &rate, &pcm);
    }
    if (n > 0 && channels > 0 && rate > 0) {
        c.pcm.resize((size_t)((long long)n * kRate / rate) * 2);
        for (size_t f = 0; f < c.pcm.size() / 2; ++f) {
            const long long at = (long long)f * rate * 256 / kRate;
            const int a = std::min(n - 1, (int)(at >> 8)), b = std::min(n - 1, a + 1), t = (int)(at & 255);
            for (int k = 0; k < 2; ++k) {
                const int o = std::min(k, channels - 1);
                c.pcm[f * 2 + k] = (int16_t)((pcm[a * channels + o] * (256 - t) + pcm[b * channels + o] * t) / 256);
            }
        }
    }
    free(pcm);
    c.file.clear();
    c.file.shrink_to_fit();
}

void Mixer::load(const std::vector<std::pair<std::string, std::string>>& files) {
    std::lock_guard<std::mutex> hold(lock_);
    for (auto& f : files) clips_[f.first].path = f.second;
}

void Mixer::close(Voice& v) { if (v.stream) stb_vorbis_close(v.stream); v.stream = nullptr; }

void Mixer::play(const std::string& name, float volume, bool loop) {
    auto i = clips_.find(name);
    if (i == clips_.end()) return;
    Clip& c = i->second;
    read(c);                                    // outside of the lock: the sounds that play go on
    Voice v;
    v.name = name;
    v.clip = &c;
    v.volume = volume;
    v.loop = loop;
    if (c.pcm.empty()) {
        int error = 0;
        v.stream = c.file.empty() ? nullptr : stb_vorbis_open_memory(c.file.data(), (int)c.file.size(), &error, nullptr);
        if (!v.stream) return;
        v.rate = (int)stb_vorbis_get_info(v.stream).sample_rate;
    }
    std::lock_guard<std::mutex> hold(lock_);
    if (voices_.size() >= kMostVoices) {
        auto old = std::find_if(voices_.begin(), voices_.end(), [](const Voice& o) { return !o.loop; });
        if (old == voices_.end()) old = voices_.begin();
        close(*old);
        voices_.erase(old);
    }
    voices_.push_back(std::move(v));
}

void Mixer::stop(const std::string& name) {
    std::lock_guard<std::mutex> hold(lock_);
    for (auto& v : voices_) if (v.name == name) close(v);
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(), [&](const Voice& v) { return v.name == name; }), voices_.end());
}

void Mixer::stopAll() {
    std::lock_guard<std::mutex> hold(lock_);
    for (auto& v : voices_) close(v);
    voices_.clear();
}

// The next part of a stream; the last frame of the one before stays, to go smoothly from one to the other.
bool Mixer::more(Voice& v) {
    static constexpr int kPart = 2048;
    const size_t had = v.part.size() / 2;
    int16_t last[2] = {};
    if (had) { last[0] = v.part[had * 2 - 2]; last[1] = v.part[had * 2 - 1]; v.place -= (double)(had - 1); }
    v.part.assign(((size_t)kPart + 1) * 2, 0);
    const size_t skip = had ? 1 : 0;
    if (had) { v.part[0] = last[0]; v.part[1] = last[1]; }
    int n = stb_vorbis_get_samples_short_interleaved(v.stream, 2, &v.part[skip * 2], kPart * 2);
    if (n <= 0 && v.loop) { stb_vorbis_seek_start(v.stream); n = stb_vorbis_get_samples_short_interleaved(v.stream, 2, &v.part[skip * 2], kPart * 2); }
    if (n <= 0) return false;
    v.part.resize((skip + n) * 2);
    return true;
}

void Mixer::mix(int16_t* out, int frames) {
    std::lock_guard<std::mutex> hold(lock_);
    sum_.assign((size_t)frames * 2, 0);
    if (!paused_) for (auto& v : voices_) {
        const int k = (int)(v.volume * 256);
        bool over = false;
        if (!v.stream) {
            const size_t length = v.clip->pcm.size() / 2;
            for (int i = 0; i < frames; ++i) {
                if (v.at >= length) { if (!v.loop || !length) { over = true; break; } v.at = 0; }
                sum_[i * 2] += v.clip->pcm[v.at * 2] * k >> 8;
                sum_[i * 2 + 1] += v.clip->pcm[v.at * 2 + 1] * k >> 8;
                ++v.at;
            }
            over = over || (v.at >= length && !v.loop);
        } else {
            const double step = (double)v.rate / kRate;
            for (int i = 0; i < frames && !over; ++i) {
                while (v.place + 1 >= (double)(v.part.size() / 2)) if (!more(v)) { over = true; break; }
                if (over) break;
                const size_t a = (size_t)v.place;
                const int t = (int)((v.place - (double)a) * 256);
                for (int c = 0; c < 2; ++c) sum_[i * 2 + c] += (v.part[a * 2 + c] * (256 - t) + v.part[a * 2 + 2 + c] * t) / 256 * k >> 8;
                v.place += step;
            }
        }
        if (over) { close(v); v.clip = nullptr; }
    }
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(), [](const Voice& v) { return !v.clip; }), voices_.end());
    for (int i = 0; i < frames * 2; ++i) out[i] = (int16_t)std::clamp(sum_[i], -32768, 32767);
}

} // namespace playlink
