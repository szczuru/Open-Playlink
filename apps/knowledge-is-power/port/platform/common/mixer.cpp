#include "mixer.hpp"

#include <algorithm>
#include <atomic>
#include <cstdlib>

#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-value"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#ifndef __clang__
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#endif
#pragma GCC diagnostic ignored "-Wsign-compare"
#endif
#include "../../third_party/stb_vorbis.c"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace kip {

static constexpr int kRate = 48000, kMaxVariants = 16, kMaxVoices = 16;

const std::vector<Mixer::Clip>& Mixer::clips(const std::string& event) {
    auto it = events_.find(event);
    if (it != events_.end()) return it->second;
    return events_.emplace(event, decode(event)).first->second;
}

std::vector<Mixer::Clip> Mixer::decode(const std::string& event) const {
    std::vector<Clip> list;
    wire::Bytes data;
    for (int i = 1; i <= kMaxVariants && assets_.files().read("snd/" + event + "_" + std::to_string(i) + ".ogg", data); ++i) {
        int channels = 0, rate = 0;
        short* pcm = nullptr;
        int n = stb_vorbis_decode_memory(data.data(), (int)data.size(), &channels, &rate, &pcm);
        if (n > 0 && channels > 0 && rate > 0) {
            Clip c;
            size_t frames = (size_t)((long long)n * kRate / rate);
            c.pcm.resize(frames * 2);
            for (size_t f = 0; f < frames; ++f) {
                long long pos = (long long)f * rate * 256 / kRate;
                int a = std::min(n - 1, (int)(pos >> 8)), b = std::min(n - 1, a + 1), t = (int)(pos & 255);
                for (int ch = 0; ch < 2; ++ch) {
                    int k = std::min(ch, channels - 1);
                    c.pcm[f * 2 + ch] = (int16_t)((pcm[a * channels + k] * (256 - t) + pcm[b * channels + k] * t) / 256);
                }
            }
            list.push_back(std::move(c));
        }
        free(pcm);
    }
    return list;
}

void Mixer::preload() {
    for (const char* e : {"ANSWER_SELECT", "ANSWER_WRONG", "POWER_PLAY_FREEZE_CRACK", "POWER_PLAY_PAINT_WIPE", "POWER_PLAY_BOMB_TRIGGERED",
                          "CHALLENGE_SELECT_ITEM", "CHALLENGE_ANSWER_CORRECT", "CHALLENGE_ANSWER_WRONG", "GUESSTIMATE_SLIDER_MOVE"})
        clips(e);
}

void Mixer::preload(const std::set<std::string>& events, const std::function<void(int parts, const std::function<void(int)>& work)>& parallel) {
    const std::vector<std::string> names(events.begin(), events.end());
    std::vector<std::vector<Clip>> made(names.size());
    std::atomic<size_t> next{0};
    parallel(3, [&](int) { for (size_t i; (i = next.fetch_add(1)) < names.size();) made[i] = decode(names[i]); });
    for (size_t i = 0; i < names.size(); ++i) events_.emplace(names[i], std::move(made[i]));
}

void Mixer::play(const std::string& event) {
    auto& list = clips(event);
    if (list.empty()) return;
    std::lock_guard<std::mutex> hold(lock_);
    if (voices_.size() >= kMaxVoices) voices_.erase(voices_.begin());
    voices_.push_back({&list[rand() % list.size()], 0});
}

void Mixer::mix(int16_t* out, int frames) {
    std::fill(out, out + frames * 2, (int16_t)0);
    std::lock_guard<std::mutex> hold(lock_);
    for (auto& v : voices_) {
        size_t n = std::min((size_t)frames * 2, v.clip->pcm.size() - v.at);
        for (size_t i = 0; i < n; ++i) out[i] = (int16_t)std::clamp(out[i] + v.clip->pcm[v.at + i], -32768, 32767);
        v.at += n;
    }
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(), [](const Voice& v) { return v.at >= v.clip->pcm.size(); }), voices_.end());
}

} // namespace kip
