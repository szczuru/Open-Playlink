// Conversation with the game on the PS4: finding it, the lobby and the moves. docs/PROTOCOL.md describes the messages.
#pragma once
#include "../../../knowledge-is-power/port/core/transport.hpp"
#include "engine.hpp"
#include "proto.hpp"
#include "../../../../shared/core/tcp.hpp"

#include <functional>
#include <map>
#include <set>

namespace ttr {

using playlink::ITcp;

enum SeatColour { SeatYellow, SeatGreen, SeatRed, SeatBlue, SeatPurple, SeatColourCount };

struct Seat {
    std::string uuid, name, bot;        // bot: its type, empty for people
    int index = -1, colour = -1;
    bool connected = false, master = false;
    bool taken() const { return !uuid.empty() || !bot.empty(); }
};

struct Settings {
    uint32_t seed = 0;
    int map = -1, players = 0, first = 0;
    std::vector<int> colours;           // of the players, when told
};

struct Record {                         // a game so far
    Settings settings;
    std::vector<Event> events;
    bool over = false;
};

Event readEvent(const std::string& data);
Writer writeEvent(const Event& e);
Settings readSettings(const std::string& data);
bool readRecord(const std::string& data, Record& out);

class Link {
public:
    Link(kip::IUdp& finder, ITcp& tcp) : udp_(finder), tcp_(tcp) {}

    std::string name, uuid;             // of the player
    int colour = SeatGreen;
    uint64_t peer = 1;
    std::string wanted;                 // last PS4, joined by itself when it is there

    std::function<void(const std::string&)> log;
    std::function<void()> onSeats, onSettings, onKicked;
    std::function<void(const std::string& key, const std::string& value)> onNews;
    std::function<void(Record&&)> onGame;                       // begins or goes on from here
    std::function<void(const Event&)> onEvent;                  // everybody's moves, mine too, in the order of the PS4

    struct Server { std::string id, name, expected; uint32_t ip = 0; int port = 0, state = 0; float left = 0; };
    enum State { Searching, Connecting, Lobby, Playing, Refused, Lost };

    void open(uint32_t own, uint32_t mask, uint32_t extra);     // network of this device, address given by hand
    void tick(float dt);
    void close();

    const std::vector<Server>& servers() const { return servers_; }
    float joiningIn() const { return joining_; }                // seconds until it joins `servers()[0]` by itself, or -1
    int joiningTo() const;
    void join(int server);
    void leave();                                               // back to searching
    State state() const { return state_; }
    int refusal() const { return refusal_; }                    // 2: no seat left
    float givingUpIn() const { return givingUp_; }              // while the connection is being made again
    const Server& server() const { return server_; }

    const std::vector<Seat>& seats() const { return seats_; }
    int seatCount() const { return seatCount_; }
    const Seat* mySeat() const;
    std::vector<Seat> players() const;                          // in the order of the game
    int me() const;                                             // my number among them, or -1
    const Settings& settings() const { return settings_; }
    bool allowed(int map) const;                                // the PS4 owns it
    bool resuming() const { return resuming_; }
    const std::string& solo() const { return solo_; }           // unfinished game of one person: `resume` has to be called
    void resume(bool yes);
    void ended() { inGame_ = false; resuming_ = false; if (state_ == Playing) state_ = Lobby; }

    void tell(const std::vector<std::pair<std::string, std::string>>& messages);
    void play(const Event& e);

private:
    void search(float dt);
    void answers();
    void dns(const uint8_t* p, int n, uint32_t ip);
    void frame(uint32_t type, const std::string& body);
    void query(const Writer& w);
    void hello();
    void handle(const std::string& body);
    void welcome(const std::string& body);
    void seatsChanged(const std::string& body);
    void action(const std::string& body);
    void news(const std::string& body);
    void begin(const std::string& commit);
    void apply(const Event& e);
    void lose(const char* why);
    void note(const std::string& s) { if (log) log(s); }

    kip::IUdp& udp_;
    ITcp& tcp_;
    State state_ = Searching;
    double now_ = 0;

    uint32_t own_ = 0, mask_ = 0, extra_ = 0, next_ = 0;
    float searchIn_ = 0, joining_ = -1;
    bool joinedOnce_ = false;
    std::map<uint32_t, double> consoles_;                       // when each was last heard
    std::vector<Server> servers_;
    Server server_;

    std::string in_, out_, whole_;
    size_t sent_ = 0;
    bool introduced_ = false, greeted_ = false, seated_ = false;
    double heard_ = 0, wrote_ = 0, began_ = 0, retryAt_ = 0;
    float givingUp_ = 0;
    int refusal_ = 0;

    std::vector<Seat> seats_;
    int seatCount_ = 5;
    Settings settings_;
    std::string solo_, entitlements_;
    bool resuming_ = false, entitled_ = false;
    std::vector<std::pair<std::string, std::string>> waiting_;  // until I have a seat

    int count_ = 0;                                             // moves so far
    bool inGame_ = false;
    std::vector<std::pair<Event, double>> mine_;                // sent, not yet returned
    std::vector<Event> early_;                                  // applied without having been returned
};

} // namespace ttr
