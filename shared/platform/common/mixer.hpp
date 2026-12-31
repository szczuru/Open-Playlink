// Sounds: Ogg Vorbis and WAV files, mixed to 48 kHz stereo. Short ones are unpacked at the start, music while it plays.
#pragma once
#include "../../core/program.hpp"

#include <map>
#include <mutex>

struct stb_vorbis;

namespace playlink {

class Mixer : public Sound {
public:
    ~Mixer() override;
    void load(const std::vector<std::pair<std::string, std::string>>& files);       // name and path
    void play(const std::string& name, float volume, bool loop) override;
    void stop(const std::string& name) override;
    void stopAll() override;
    void pause(bool on) { paused_ = on; }
    void mix(int16_t* out, int frames);                                             // from the thread of the sound
private:
    struct Clip { std::string path; std::vector<int16_t> pcm; std::vector<uint8_t> file; bool ready = false; };
    struct Voice {
        std::string name;
        Clip* clip = nullptr;
        size_t at = 0;                      // of the unpacked sound, in frames
        stb_vorbis* stream = nullptr;
        std::vector<int16_t> part;          // what was unpacked last, stereo at the rate of the file
        double place = 0;                   // within it, in frames
        int rate = 48000;
        float volume = 1;
        bool loop = false;
    };
    static void read(Clip& c);
    static bool more(Voice& v);
    static void close(Voice& v);
    std::map<std::string, Clip> clips_;
    std::vector<Voice> voices_;
    std::mutex lock_;
    std::vector<int32_t> sum_;
    bool paused_ = false;
};

} // namespace playlink
