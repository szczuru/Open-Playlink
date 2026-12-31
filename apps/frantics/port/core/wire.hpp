// The messages of Frantics inside those of the network library (docs/PROTOCOL.md): numbers as Unity packs them, the states that the PS4 keeps
// for every phone and the kinds of messages of each minigame.
#pragma once
#include "../../../../shared/net/hlapi.hpp"

#include <map>
#include <string>
#include <vector>

namespace frantics {

using playlink::Bytes;
using playlink::frame;
using playlink::Reader;
using playlink::Unframer;
using playlink::Writer;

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

PlayerInfo readPlayer(Reader& r, bool second);
void writePlayer(Writer& w, const PlayerInfo& p, bool second);
std::vector<Scene> readScenes(Reader& r);

} // namespace frantics
