// The screens of the phone: each has the name that the PS4 calls it by, keeps what the PS4 has told it, and is shown when the PS4 says so.
#pragma once
#include "link.hpp"
#include "patterns.hpp"

namespace wordhunters {

class Game;

// The fields of a message. The PS4 tells whole numbers from others by their point, as the library of the original writes them.
class Out {
public:
    Out& set(const char* name, int v) { return raw(name, std::to_string(v)); }
    Out& set(const char* name, bool v) { return raw(name, v ? "true" : "false"); }
    Out& set(const char* name, double v) { return raw(name, real(v)); }
    Out& set(const char* name, const std::string& v) { return raw(name, Json(v).dump()); }
    Out& set(const char* name, const char* v) { return set(name, std::string(v)); }
    Out& set(const char* name, const std::array<double, 4>& v);
    const std::string& text() const { return text_; }
private:
    static std::string real(double v);
    Out& raw(const char* name, const std::string& v) { text_ += std::string(",\"") + name + "\":" + v; return *this; }
    std::string text_;
};

struct State {
    explicit State(Game& g);
    virtual ~State() = default;
    virtual void receive(const Json&) {}                    // also while another one is shown
    virtual void begin() {}
    virtual void update(float) {}
    virtual void end() {}
    virtual bool leaves() const { return true; }            // has the button that leaves the game
    virtual void back();
    virtual bool reveals() const { return false; }          // the secret word may be looked at
    virtual bool step(int) { return false; }                // the cross to the left or right does something of its own
    virtual void closed();                                  // the connection has ended
    Game& g;
    Kit& kit;
};

class Game {
public:
    Game(Kit& kit, Link& link, Finder& finder, Settings& settings, const std::string& data, const std::string& saves, const std::string& language);
    ~Game();

    void tick(float dt);
    void heard(Link::Event& e);
    void go(const std::string& state);
    template <class T> T& state(const char* name) { return static_cast<T&>(*states_.at(name)); }
    const std::string& shown() const { return shown_; }
    bool away() const { return away_; }                     // the player is to look at the television
    bool step(int dx) { return now_ && now_->step(dx); }
    void back();                                            // the button of the device
    bool canLeave() const { return exit_.node != nullptr; }
    void reveal(bool on);                                   // while it is held
    bool canReveal() const { return peek_.node != nullptr; }
    void wake();
    void ask();                                             // the button for typing: the name, or the address of the PS4
    bool asks() const { return shown_ == "TypeInNameState_Device" || shown_ == "MainMenuState_Device" || shown_ == "SelectServerState_Device"; }

    void send(const char* listener, const Out& fields);
    void title(const std::string& s) { kit.of(19).say(s); }
    void instructions(const std::string& s) { kit.of(20).say(s); }
    void solo(const std::string& s) { kit.of(21).say(s); }
    void title2(const std::string& s) { kit.of(22).say(s); }
    void tv(float seconds) { tv_ = std::min(tv_, seconds); }        // LookAtTheTV
    void notify(const std::string& s);                      // five seconds at the bottom
    void language(int l);                                   // of the puzzles
    std::string cityLanguage() const;

    // The photo of the passport.
    void photo(std::vector<uint8_t> jpeg);
    void face(Node& n, const char* name, const std::vector<uint32_t>& px, int side);
    void showPhoto(Node& n);
    std::vector<uint8_t> jpeg() const;

    Kit& kit;
    Link& link;
    Finder& finder;
    Settings& settings;
    Dictionary words;
    Timer timer;
    Score score, score2, lives;
    std::string data, saves;
    int puzzle = 0, own = 0;                                // languages: of the PS4, and of the phone for games for one
    std::string secret, progress;
private:
    std::map<std::string, std::unique_ptr<State>> states_;
    State* now_ = nullptr;
    std::string shown_;
    float tv_ = 1e9f, scroll_ = 0, note_ = -1;
    bool away_ = false;
    Push exit_, peek_;
    std::unique_ptr<Anagram> secretWord_;
};

void addMenus(Game& g, std::map<std::string, std::unique_ptr<State>>& to);
void addRounds(Game& g, std::map<std::string, std::unique_ptr<State>>& to);
void addSolo(Game& g, std::map<std::string, std::unique_ptr<State>>& to);

std::string base64(const std::vector<uint8_t>& b);
std::vector<uint8_t> unbase64(const std::string& s);
Colour hexColour(const std::string& s);                     // #RRGGBB or #RRGGBBAA

} // namespace wordhunters
