// Sound effects: decodes Ogg files on first use and mixes them to 48 kHz stereo,
// or to what a platform with little memory asks for before it plays the first one.
#pragma once
#include "../../core/assets.hpp"

#include <functional>
#include <mutex>
#include <set>

namespace kip {

class Mixer {
public:
    explicit Mixer(Assets& assets) : assets_(assets) {}
    int rate = 48000, channels = 2;
    void preload();                         // optional, avoids a hitch on the first play
    void preload(const std::set<std::string>& events, const std::function<void(int parts, const std::function<void(int)>& work)>& parallel);
    void play(const std::string& event);    // picks a random variant like the original
    void mix(int16_t* out, int frames);     // called from the audio thread
private:
    struct Clip { std::vector<int16_t> pcm; };
    struct Voice { const Clip* clip; size_t at; };
    const std::vector<Clip>& clips(const std::string& event);
    std::vector<Clip> decode(const std::string& event) const;
    Assets& assets_;
    std::map<std::string, std::vector<Clip>> events_;
    std::mutex lock_;
    std::vector<Voice> voices_;
};

} // namespace kip
