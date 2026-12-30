// The messages of Frantics inside those of the network library (docs/PROTOCOL.md): numbers as Unity packs them, the states that the PS4 keeps
// for every phone and the kinds of messages of each minigame.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace frantics {

using Bytes = std::vector<uint8_t>;

class Writer {
public:
    Bytes data;
    Writer& u8(int v) { data.push_back((uint8_t)v); return *this; }
    Writer& u16(int v) { return u8(v).u8(v >> 8); }
    Writer& i32(int32_t v) { return u16(v & 0xFFFF).u16((uint32_t)v >> 16); }
    Writer& real(float v);
    Writer& half(float v);
    Writer& packed(uint32_t v);
    Writer& string(const std::string& s);
    Writer& bytes(const Bytes& b);
};

class Reader {
public:
    Reader(const uint8_t* p, size_t n) : p_(p), end_(p + n) {}
    explicit Reader(const Bytes& b) : Reader(b.data(), b.size()) {}
    bool good() const { return good_; }
    size_t left() const { return (size_t)(end_ - p_); }
    int u8();
    int u16() { int a = u8(); return a | u8() << 8; }
    int32_t i32() { uint32_t a = (uint32_t)u16(); return (int32_t)(a | (uint32_t)u16() << 16); }
    float real();
    uint64_t packed();
    std::string string() { return text((size_t)u16()); }
    Bytes bytes();
private:
    std::string text(size_t n);
    const uint8_t *p_, *end_;
    bool good_ = true;
};

// The minigames in the order of the list in the game; their number is part of every message.
enum Level : uint8_t { Cust, Auction, AuctionBC, Kings, Chair, Heavy, Hot, Psycho, Flap, Jog, Trappy, Bouncy, Walk, Prison, Secret, Ice, Chu, Lock,
                       Rocket, Bike, Final, Pass, LevelCount, Manager = 0xFE, NoLevel = 0xFF };
const char* levelName(int level);
int levelNamed(const std::string& name);                    // NoLevel when there is none

// Screens that every minigame has; its own ones start with 22.
enum Screen { Empty, Intro, LookAtTv, WaitForOthers, WinRound, LoseRound, WinGame, LoseGame, ActionButton, ActionLauncher, ActionSwipe, Dead, PlayerChoice,
              SabotageTimer, NotEnoughCoins, GenericTimer, DisableGame, Calibrate, Movement, Reconnect, SkipButton, Highest, Own };

// What happens in a minigame, in the order of its message numbers after the six that all have.
enum class Kind { State, Gyro, Down, Up, Swipe, Launch, Warning, HandOff, LoadScene, Ready, TrapPosition, CallStarted, CallDone, AllDone, CallAccepted, Gift, Photo,
                  Customize, Avatar, Select, Everybody, Notify, Map, Bid, None };
int messageOf(int level, Kind kind);                        // -1 when the minigame has none
Kind kindOf(int level, int message);
enum Common { Vibrate, ReadyToPlay, Skip, SabotageChoice, SabotageReady, Calibrated, FirstOwn };
enum Managing { Introduction, Loaded, PlayerData, LoadScenes, Pause, Background, PlayerData2 };
inline int typeOf(int level, int message) { return level * 100 + message + 100; }

struct Value {
    double number = 0;
    std::string text;
    Bytes bytes;
    std::vector<std::string> list;
};

// The state of one phone in one minigame. The PS4 sends what has changed.
class State {
public:
    State() = default;
    explicit State(int level);
    bool read(const Bytes& data, std::vector<std::string>* changed = nullptr);     // false: damaged, nothing taken
    Bytes write(const std::vector<std::string>& names) const;       // for tests
    double number(const char* name) const;
    int whole(const char* name) const { return (int)number(name); }
    bool on(const char* name) const { return number(name) != 0; }
    const std::string& text(const char* name) const;
    const Bytes& bytes(const char* name) const;
    const std::vector<std::string>& list(const char* name) const;
    Value& set(const std::string& name) { return values_[name]; }
    int level() const { return level_; }
private:
    bool read(const Bytes& data, bool plainOrder, std::map<std::string, Value>& out) const;
    int level_ = NoLevel;
    std::map<std::string, Value> values_;
};

struct Scene { std::string name; bool additive = false, loading = false, started = false; };
struct PlayerInfo { std::string guid; int avatar = -1, colour = -1; Bytes photo; bool gone = false, again = false; std::string name, sku; int build = 0;
                    std::string session; bool computer = false; std::string game; };

// Messages inside those of the network library: size, type, contents; long ones in pieces.
std::vector<Bytes> frame(int type, const Bytes& contents);
class Unframer {
public:
    struct Message { int type; Bytes data; };
    bool take(const Bytes& packet, std::vector<Message>& out);
    void clear() { pieces_.clear(); }
private:
    Bytes pieces_;
};

PlayerInfo readPlayer(Reader& r, bool second);
void writePlayer(Writer& w, const PlayerInfo& p, bool second);
std::vector<Scene> readScenes(Reader& r);

} // namespace frantics
