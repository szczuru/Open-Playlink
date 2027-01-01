// What is known about the PS4, its players and their cards, for all screens; and the ways from one screen to another.
#pragma once
#include "kit.hpp"

#include <array>

namespace uno {

enum class Theme { Classic, Rayman, Rabbids, JustDance, Winter, None };

struct Person {                                             // who holds which phone
    int uid = -1;
    std::string platform, name, online, prefix = "playlink_icon_";
    int picture = 0;
    bool ready = false;
};

struct Member { int uid = -1; bool host = false, remote = false; std::string name; };     // of the room before a game on one PS4

struct Rules {                                              // PL_MessageMatchSetup
    bool pairs = false, jumpInLocked = false, hints = true;
    int score = 0, on[6] = {};                              // stacking, 7-0, jump-in, force play, free wild draw four, draw to match
    int picked = -1, theme = 0, themeCards = 0;
    std::string tip;
    void read(const Data& d);
};

struct Options {                                            // PL_MessageHelpOption
    std::vector<std::pair<int, std::string>> languages;
    int language = -1, voice = -1, hint = -1;
    float music = -1, sound = -1;
};

struct World {
    Kit& kit;
    Link& link;
    Finder& finder;
    Settings& settings;
    std::string id;                                         // of this installation, made by chance

    World(Kit& kit, Link& link, Finder& finder, Settings& settings, std::string id) : kit(kit), link(link), finder(finder), settings(settings), id(std::move(id)) {}

    int host = -1;
    bool waitsForHost = false;                              // the host is in the room before the game
    std::array<Person, 4> people;
    std::string hostName, hostPlatform;
    std::vector<Member> members;
    bool canStart = false, hotspot = false;
    Rules rules;
    Options options;
    Theme theme = Theme::Classic;
    int bought[5] = {1, 0, 1, 0, 1}, active[5] = {15, 15, 15, 15, 15};      // by Theme; the special cards that take part, one bit each
    int online = 4;                                         // 4 on one console, 8 private, 16 public
    std::string tip;                                        // key of the hint while a game loads
    bool suspended = false, suspendedBySystem = false;
    bool leaving = false;                                   // the end of the connection is no mistake
    double awaited = -1;                                    // the answer that the menu has to wait for when it opens

    // From one screen to another; set by the program.
    std::function<void(const std::string& menu)> toMenu;
    std::function<void(int seconds)> toRoom;                // -1: nothing counts down
    std::function<void()> toTitle, toMatch, toTutorial;

    bool isHost() const { return link.self >= 0 && link.self == host; }
    bool isOnline() const { return online != 4; }
    Person* person(int uid) { return uid >= 0 && uid < 4 ? &people[uid] : nullptr; }
    std::string nameOf(int uid) { Person* p = person(uid); return p ? isOnline() ? p->online : p->name : std::string(); }
    std::string faceOf(int uid) { Person* p = person(uid); return p ? "HUDResources/" + p->prefix + std::to_string(p->picture) : std::string(); }
    int avatar() const { return settings.avatar >= 0 ? settings.avatar : std::max(0, link.self); }
    void forget();                                          // all that the last console said
    void met(const Data& about);                            // PlaylinkPlayerInfo
    void heard(int id, const Data& d);                      // what matters on every screen
    void room(const Data& players);                         // PlayersInLocalLobby

    // A button of the pad that the PS4 thinks it talks to; the number comes back in Answer.
    double say(Pad b) { return tell(Press, "PL_MessageBase", b, {}); }
    double lean(float x, float y = 0) { const double n = number(); link.send(Press, press("PL_MessageBase", n, Pad::None, Axis::Dpad, x, y)); return n; }
    double tell(int id, const char* type, Pad b, const std::function<void(Data&)>& more) { const double n = number(); Data d = press(type, n, b); if (more) more(d); link.send(id, d); return n; }
    double number() const { return (double)(float)(link.now() + 1); }       // as the original: seconds since its start
};

// The line of text at the top left that names the screen.
class Headline {
public:
    Headline(Kit& kit, Layer& layer, Node& place, float size) : kit_(kit), layer_(layer), place_(place), size_(size) {}
    void one(const std::string& text, float interval = 0.5f);
    void two(const std::string& over, const std::string& under, float interval = 0.5f);
    void paint(Theme t);
    const std::string& text() const { return last_; }
private:
    void swap(const char* tree, std::vector<std::pair<std::string, std::string>> texts, float interval);
    Kit& kit_;
    Layer& layer_;
    Node& place_;
    float size_;
    int turn_ = 0;
    std::string last_;
    Colour colour_{0.69f, 0.22f, 0.22f};
};

// A list that a finger pushes.
struct Scroller {
    Node* content = nullptr;
    float least = 0, most = 0;                              // of its place
    bool across = false, held = false;
    float last = 0, speed = 0, way = 0;
    bool finger(Kit& k, Phase p, float x, float y);         // true: pushed far enough to be no tap
    void tick(float dt);
    void show(float place);
};

// Name and picture of the player. `then(true)`: changed.
Layer& openPlayer(World& w, std::function<void(bool)> then, bool mayRefuse = true);

// From the title to the console.
class Front {
public:
    explicit Front(World& w, bool search = false);
    ~Front();
    void heard(int id, const Data& d);
    void opened();                                          // the connection stands
    void closed();
    void search();
    void direct(const Ps4& to);                             // to an address by the player
    bool asksAddress() const { return state_ != Joining && state_ != Entering && state_ != Choosing; }

private:
    enum State { Title, Tips, Nothing, Searching, NoWifi, NoGame, List, Choosing, Joining, Failed, Entering };
    void start();
    void set(State s);
    void list();
    void pick(int n);
    void join();
    void tick(float dt);
    void enter();

    World& w_;
    Layer* l_;
    Node* view_;
    std::unique_ptr<Headline> line_;
    State state_ = Title;
    std::vector<Ps4> found_;
    int picked_ = 0;
    float dots_ = 0;
    Scroller scroll_;
    float waited_ = 0;
    bool ended_ = false, told_ = false, allowed_ = false;
};

} // namespace uno
