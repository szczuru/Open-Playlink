// The phone's side of a game of Frantics: joins the PS4, follows its minigames and keeps the players and the state of the current one.
#pragma once
#include "wire.hpp"
#include "../../../../shared/net/unet.hpp"

namespace frantics {

using playlink::Unet;
constexpr int kPort = 7655;
constexpr Unet::Settings kPatched{0x1e52e2b7, 0.5, kPort, 1.5, 5, 5, 1500, 0.02}, kFirst{0x8b8c60b5, 1.5, kPort, 1.5, 5, 5, 1500, 0.02};       // of version 1.02 and later of the game, and of the first one

class Link {
public:
    enum Stage { Off, Waiting, Trying, Joined };
    enum Reason { None, NotFound = 1, OtherVersion = 2 };    // why it ended

    struct Event {
        enum Type { Opened, Closed, Players, Level, Changed, Vibrate, Paused, Own } type;
        int number = 0;                                     // Closed: the reason; Level: which; Vibrate: milliseconds; Own: message
        std::vector<std::string> names;                     // Changed: of the properties
        Bytes data;
        std::vector<int> pattern;
        Event(Type t = Opened) : type(t) {}
    };

    explicit Link(Unet& net) : net_(net) {}

    std::string guid;                                       // of this phone, the same in every game
    std::function<void(const std::string&)> log;

    void connect(uint32_t ip);
    void disconnect();
    void slept() { if (stage_ != Off) end(NotFound, "slept"); }        // the sockets of the device are gone
    void tick(double now);
    bool next(Event& e);

    Stage stage() const { return stage_; }
    uint32_t address() const { return ip_; }
    int level() const { return level_; }                    // NoLevel between them
    State& state() { return state_; }
    bool paused() const { return paused_; }
    bool background() const { return background_; }
    const std::vector<PlayerInfo>& players() const { return players_; }
    const PlayerInfo* player(const std::string& guid) const;
    const PlayerInfo* own() const { return player(guid); }

    void send(int message, const Bytes& data = {});         // of the current minigame
    void send(Kind kind, const Bytes& data = {});
    void gyro(float x, float y, bool upsideDown);           // by the channel that keeps only the newest

    static constexpr int kBuild = 22247;
    static constexpr const char* kSku = "EU1AllLangs";

private:
    void put(int channel, int type, const Bytes& data);
    void take(const Unframer::Message& m);
    void manage(int message, const Bytes& data);
    void load(const std::vector<Scene>& scenes);
    void end(Reason r, const std::string& why);
    void note(const std::string& s) { if (log) log(s); }

    Unet& net_;
    Unframer unframer_[2];
    std::deque<Event> events_;
    Stage stage_ = Off;
    uint32_t ip_ = 0;
    double now_ = 0, since_ = 0;
    bool old_ = false, paused_ = false, background_ = false;
    std::vector<Scene> scenes_;
    std::vector<PlayerInfo> players_;
    int level_ = NoLevel;
    State state_;
};

} // namespace frantics
