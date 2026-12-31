// The messages of Chimparty inside those of the network library (docs/PROTOCOL.md) and the state that the PS4 keeps for every phone.
#pragma once
#include "../../../../shared/net/hlapi.hpp"

#include <map>
#include <string>
#include <vector>

namespace chimparty {

using playlink::Bytes;
using playlink::frame;
using playlink::Reader;
using playlink::Unframer;
using playlink::Writer;

// Two groups of messages: those of the connection and those of the game, which is a single "level" for the phone.
enum Group { Manager = 0xFE, Game = 0xFD };
enum Managing { Introduction, PlayerData };
enum Message { Vibrate, Photo, Customize, Avatar, Background, StateChanged, Down, Up, LoadScene, Control, CustomGame, Props, Stars };
inline int typeOf(int group, int message) { return group * 100 + message + 100; }

enum Screen { Empty, Intro, LookAtTv, Wait, Win, Lose, ActionButton, ServerSelect, GameList = 9, TakePicture, ControlScreen };

struct Value {
    int number = 0;
    std::string text;
    Bytes bytes;
    std::vector<std::string> list;
};

// The PS4 sends what has changed.
class State {
public:
    State();
    bool read(const Bytes& data, std::vector<std::string>* changed = nullptr);     // false: damaged, nothing taken
    Bytes write(const std::vector<std::string>& names) const;       // for tests
    int number(const char* name) const;
    bool on(const char* name) const { return number(name) != 0; }
    const std::string& text(const char* name) const;
    const Bytes& bytes(const char* name) const;
    int screen() const;                                     // of those that this version of the app knows
    Value& set(const std::string& name) { return values_[name]; }
private:
    std::map<std::string, Value> values_;
};

struct PlayerInfo { std::string guid; int avatar = -1; Bytes photo; bool again = false; std::string session, language; };
PlayerInfo readPlayer(Reader& r);
void writePlayer(Writer& w, const PlayerInfo& p);

} // namespace chimparty
