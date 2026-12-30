#include "front.hpp"
#include "../../../apps/knowledge-is-power/port/platform/common/bsd_udp.hpp"
#include "../common/mixer.hpp"

using namespace playlink;

const char* const kFolder = kAbout.folder;
const char* const kTitle = kAbout.title;
const bool kMotion = kAbout.motion;

Front createFront(System& system, Gpu& gpu) {
    static Mixer mixer;
    mixer.load(soundFiles(system));
    return {createProgram({system, gpu, mixer, [] { return std::make_unique<kip::BsdUdp>(); }}), [](int16_t* out, int frames) { mixer.mix(out, frames); }};
}
