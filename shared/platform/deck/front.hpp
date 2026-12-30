// What the program for the Steam Deck starts. Knowledge is Power has its own front.cpp, since it is older than playlink::Program.
#pragma once
#include "../../core/program.hpp"

struct Front {
    std::unique_ptr<playlink::Program> program;
    std::function<void(int16_t* out, int frames)> mix;          // 48 kHz stereo, called from the thread of the sound
};
extern const char* const kFolder;       // of the settings
extern const char* const kTitle;
extern const bool kMotion;             // wants to know how the controller is held
Front createFront(playlink::System& system, playlink::Gpu& gpu);
