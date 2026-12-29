// Sound effects: decodes Ogg files on first use and mixes them to 48 kHz stereo.
#pragma once
#include "../../core/assets.hpp"

#include <mutex>

namespace kip {

class Mixer {
public:
    explicit Mixer(Assets& assets) : assets_(assets) {}
    void preload();                         // optional, avoids a hitch on the first play
    void play(const std::string& event);    // picks a random variant like the original
    void mix(int16_t* out, int frames);     // called from the audio thread
private:
    struct Clip { std::vector<int16_t> pcm; };      // stereo, 48 kHz
    struct Voice { const Clip* clip; size_t at; };
    const std::vector<Clip>& clips(const std::string& event);
    Assets& assets_;
    std::map<std::string, std::vector<Clip>> events_;
    std::mutex lock_;
    std::vector<Voice> voices_;
};

} // namespace kip
