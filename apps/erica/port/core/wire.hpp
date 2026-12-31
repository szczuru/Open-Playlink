// What Erica's pad and the PS4 say to each other: little-endian packets of {length, id, ...} over TCP, see docs/PROTOCOL.md.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace erica {

constexpr int kPort = 12100;

enum Id : uint32_t {
    Connect = 0, Disconnect = 1, Input = 0x800, Swipes = 0x801, Scrubs = 0x802, Wipes = 0x803,
    Touch = 512, Rotation = 1024, Pause = 1025, Alive = 1026, Focus = 2053, DeviceInfo = 2054
};

// Numbers of one packet; the length in front is filled in by `done`.
class Writer {
public:
    explicit Writer(uint32_t id) { i32(0); i32((int32_t)id); }
    Writer& i32(int32_t v) { for (int i = 0; i < 4; ++i) out_ += (char)((uint32_t)v >> i * 8); return *this; }
    Writer& u16(int v) { out_ += (char)v; out_ += (char)(v >> 8); return *this; }
    Writer& add(const std::string& bytes) { out_ += bytes; return *this; }
    size_t size() const { return out_.size(); }
    std::string done();
private:
    std::string out_;
};

// Never reads behind the end: `ok` turns false instead.
class Reader {
public:
    Reader(const std::string& s, size_t at) : s_(s), at_(at) {}
    int32_t i32();
    float fixed();                      // a whole number and a fraction, 16 bits each
    std::string text();                 // up to a zero
    bool ok = true;
private:
    uint32_t bytes(int n);
    const std::string& s_;
    size_t at_;
};

// Something to be done with a finger, at a place of the picture (0..1 from its top left corner) and in a direction.
struct Prompt { int kind = 0, id = 0; float x = 0, y = 0, dx = 0, dy = 0; };
enum { kSwipe = 0, kScrub = 1 };

// What the game wants from the player now.
struct Wanted {
    std::vector<Prompt> swipes, scrubs;
    int scrubType = 0;                  // 2: with two fingers
    bool wipe = false;
    int choices = 0, tap = 0;           // tap: 1 touch, 2 drag to explore, 3 leave
    bool read(uint32_t id, const std::string& packet);          // false: it was not whole, and nothing has changed
};
enum { kTap = 1, kExplore = 2, kExit = 3 };

// Takes one whole packet out of the received bytes. `broken`: they cannot be packets.
bool take(std::string& in, uint32_t& id, std::string& packet, bool& broken);

// Where a finger is for the game, from its place on a screen of w x h.
struct Place { int x, y; };
Place place(float x, float y, float w, float h, bool down, float& offset);

} // namespace erica
