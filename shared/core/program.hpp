// What a port is to the platforms (shared/platform) and what they are to it.
#pragma once
#include "../../apps/knowledge-is-power/port/core/transport.hpp"
#include "../../apps/knowledge-is-power/port/platform/common/camera.hpp"
#include "../../apps/knowledge-is-power/port/platform/common/gpu.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace playlink {

using kip::Camera;
using kip::Gpu;
using kip::IUdp;

struct System {
    std::string data, saves;            // folders, ending with a slash: files made from the user's APK; settings and log
    int width = 0, height = 0;          // of the picture, in pixels
    int turned = 0;                     // a console held upright, 1: with its left side up, 2: with its right one; the sizes are those of the picture
    bool phone = false;                 // a phone: its own way of holding, no buttons
    bool nintendo = false;              // names of the buttons
    std::string device, language;       // like "pl" or "en-us"
    bool chosen = false;                // the language by the player, who wants it even if the PS4 speaks another one
    uint32_t ip = 0, mask = 0;          // of the network, in host order; 0 when unknown
    std::function<void(void*, size_t)> random;
    std::function<void(int)> vibrate;   // for so many milliseconds; empty when the device cannot
    size_t pictureMemory = 0;           // most bytes that pictures may take
    float safeTop = 0, safeBottom = 0;  // of a phone: hidden by its camera and its corners
    Camera* camera = nullptr;           // the front one, when the program asks for it (kAbout) and the device has it
};

// Everything that a program can be heard with; made by the platform.
struct Sound {
    virtual ~Sound() = default;
    virtual void play(const std::string& name, float volume, bool loop) = 0;
    virtual void stop(const std::string& name) = 0;
    virtual void stopAll() = 0;
    virtual void load(const std::vector<std::pair<std::string, std::string>>& /*files*/) {}       // name and path
};

// How the device is held, in units of the gravity of the earth. x goes to the right of the screen, y to its top and z out of it towards the
// player: a device that lies on a table has a gravity of 0, 0, -1.
struct Motion {
    float gravity[3] = {}, acceleration[3] = {};            // the second one with shakes; at rest both are the same
    float turn[3] = {};                 // radians per second about the same axes, counterclockwise for the one an axis points at
};

enum class Button { Accept, Back, Menu, Extra, View, Address, LeftShoulder, RightShoulder, Up, Down, Left, Right };

struct TextRequest { std::string title, initial; int maxLength = 0; bool address = false; };

struct Program {
    virtual ~Program() = default;
    virtual void update(double now) = 0;                    // once per picture
    virtual void network(double now) = 0;                   // instead of update while the keyboard of the system is open
    virtual void draw() = 0;
    virtual void touch(int finger, bool down, float x, float y) = 0;        // pixels; also moves of a finger that is down
    virtual void stick(float x, float y, float dt) = 0;     // -1..1
    virtual void sticks(float /*leftX*/, float /*leftY*/, float /*rightX*/, float /*rightY*/) {}       // the same, one by one; before stick()
    virtual void motion(const Motion&) {}                   // once per picture where there is a sensor and kAbout asks for it
    virtual void button(Button b, bool down) = 0;
    virtual bool textWanted(TextRequest& r) = 0;            // true once per request
    virtual void entered(const std::string& text, bool ok) = 0;
    virtual void resized(System&) {}                        // also when the address in the network has changed
    virtual void wake() {}                                  // the device has slept: its sockets are gone
    virtual bool playing() const = 0;                       // connected: the device must stay awake
    virtual bool quitting() const = 0;
    virtual bool asksAddress() const { return !playing(); }             // Button::Address does something now
    virtual void leave() = 0;                               // the program is being closed
};

struct About {
    const char* folder;                 // of the data and of the settings
    const char* title;
    bool portrait;                      // how a phone is held
    bool motion = false, camera = false;        // what else of the device it needs
    bool turned = false;                // a console is held upright too, unless the player wants it otherwise
};
extern const About kAbout;

struct Machine { System& system; Gpu& gpu; Sound& sound; std::function<std::unique_ptr<IUdp>()> socket; };
std::unique_ptr<Program> createProgram(const Machine& m);
// Names and files of all sounds; asked for before the program starts.
std::vector<std::pair<std::string, std::string>> soundFiles(const System& s);
// The languages that the player can choose from, by the names that System::language takes.
std::vector<std::string> languages(const System& s);

bool readFile(const std::string& path, std::vector<uint8_t>& out);
std::vector<std::string> jsonKeys(const std::string& path);         // of the object that the file is, without reading what they stand for
bool writeFile(const std::string& path, const std::string& text);       // makes the folder when needed

} // namespace playlink
