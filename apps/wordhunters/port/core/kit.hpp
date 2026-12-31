// What Unity did for the scripts of Wordhunters: objects from prefabs, their answers to events ("feedback"), their three styles, sounds and
// fingers that press, drag and draw lines. Objects are known by their numbers in the user's APK (docs/PROTOCOL.md).
#pragma once
#include "../../../../shared/core/photo.hpp"
#include "../../../../shared/core/ugui.hpp"

#include <array>
#include <functional>
#include <set>
#include <unordered_map>

namespace wordhunters {

using kip::Json;
using playlink::Vec;
using playlink::ugui::Colour;
using playlink::ugui::Node;
using Texts = std::map<std::string, std::string>;
using Call = std::function<void()>;
using Word = std::u32string;

Word letters(const std::string& utf8);
std::string utf8(const Word& w);
inline float ease(float t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }

struct Device {
    virtual ~Device() = default;
    virtual void vibrate(int ms) = 0;
    virtual void ask(const playlink::TextRequest& r, std::function<void(const std::string&)> then) = 0;
    virtual void quit() = 0;
    virtual void remember() = 0;                            // Settings have changed
    virtual playlink::Camera* camera() = 0;
    virtual bool phone() const = 0;
    virtual void note(const std::string& s) = 0;
};

// Kept between two starts.
struct Settings {
    std::string uid, name, address;
    std::string photo;                                      // JPEG in base64
    std::map<std::string, int> best;                        // points of the games for one
};

// Events of the app, as bits.
enum Feedback {
    Pressed = 1, Filled = 2, Emptied = 4, Appear = 8, Disappear = 16, Complete = 32, Correct = 64, Wrong = 128, Lit = 256, Unlit = 512,
    Unused = 1024, Scored = 2048, Used = 4096, LockGone = 8192, Click = 16384
};
enum Style { Normal, Highlight, Greyed };

// What an object does under a finger. Places are those of the middle of the object within its parent, y up.
struct Hands {
    Call press, release;                                    // at once, but when it can be dragged: only when it was not
    Call lift;                                              // can be dragged: it begins
    std::function<void()> move;                             // it has been moved
    std::function<bool(Node*)> drop;                        // let go, over an object that takes it or none; true: it stays there
    std::function<bool(Node&)> takes;                       // things can be dropped here
    std::function<void(int, int)> nudge;                    // carried with buttons: one step; without this it goes from one object that takes it to the next
    Call pick;                                              // the button of a console, where a finger would draw a line
    Call put;                                               // instead of press, for the button of a console
    bool on = true, quick = false;                          // quick: has a button of its own
    int rank = 0;                                           // the highest one that is seen is chosen first; 0 only by hand; less: never
};

// An area where a finger draws. Places are within `area`.
struct Stroke { const void* owner = nullptr; Node* area = nullptr; std::function<void(Vec)> begin, move; Call end; };

class Kit {
public:
    Kit(playlink::ugui::Stage& stage, playlink::Sound& sound, Device& device, const Json& screens, Texts texts, std::string logo);

    Node& of(int id) { auto i = known_.find(id); return i == known_.end() ? root->get("/") : *i->second; }        // of the screen itself, not of copies
    Node& spawn(Node& parent, int prefab, float x, float y, float scale = 1);
    void feedback(Node& n, int events);                     // to this object only
    void style(Node& n, int style);                         // and to those below
    void remove(Node& n);                                   // disappears first when it can
    void gone(Node& n);                                     // at once
    bool leaving(const Node& n) const { auto i = effects_.find(&n); return i != effects_.end() && i->second.doomed; }
    Hands& on(Node& n) { return hands_[&n]; }
    void off(Node& n) { hands_.erase(&n); }
    bool has(const Node& n) const { return hands_.count(&n) != 0; }
    void front(Node& n);                                    // drawn last among its siblings
    static void at(Node& n, float x, float y) { n.at[0] = x; n.at[1] = y; }
    static void scale(Node& n, float s) { n.scale[0] = n.scale[1] = s; }
    static playlink::ugui::Text* label(Node& n);            // its text or the first one below
    static void write(Node& n, char32_t letter);
    void city(Node& card, const std::string& language);     // the picture of the name of the city instead of the text
    static int number(const Json& ref) { const std::string& s = ref.asString(); return s.size() > 1 && s[0] == '#' ? std::atoi(s.c_str() + 1) : 0; }

    const std::string& say(const std::string& key) const { auto i = texts_.find(key); return i == texts_.end() ? key : i->second; }
    int chance(int from, int upTo);                         // both may come
    float chance() { return (float)chance(0, 65535) / 65536; }

    void later(const void* owner, float seconds, Call f) { delayed_.push_back({owner, now + seconds, std::move(f)}); }
    void forget(const void* owner);
    double now = 0;

    void sound(const std::string& name, float volume = 1) { sound_.play(name, volume, false); }
    void vibrate() { device.vibrate(400); }

    void stroke(Stroke s) { strokes_.push_back(std::move(s)); }
    void unstroke(const void* owner);
    void frame(float w, float h);
    void tick(float dt);
    void draw();
    void touch(int finger, bool down, float x, float y);
    void letGo();                                           // fingers, and what they hold goes back
    void push(bool down);                                   // the button that means "yes"
    void step(int dx, int dy);                              // y down
    bool cancel();                                          // puts back what is carried
    bool quick();                                           // presses the button that has a key of its own
    bool hasQuick();
    bool carrying() const { return pad_.node != nullptr; }
    bool dragging() const;                                  // anything, by fingers or buttons
    bool held(const Node& n) const;                         // by a finger or a button: its place belongs to the hand
    Node* chosen();
    void choose(Node& n) { focus_ = &n; own_ = false; }
    void choose(Vec from, const std::vector<Node*>& of);    // the nearest one
    bool pad = false;                                       // buttons are being used instead of fingers
    float wide() const { return width_ / scale_; }
    float high() const { return height_ / scale_; }

    playlink::ugui::Stage& stage;
    Device& device;
    std::unique_ptr<Node> root;

private:
    struct Effect {
        float appear = -1, appearFor = 0, rise = 0, from = 1;       // seconds since it began, less than 0 while it waits
        float vanish = -1, vanishFor = 0, rise2 = 0, to = 1;
        float jiggle = -1, offset = 0, throb = -1, throbFor = 0, throbFrom = 1;
        float fall = 0, speed = 0, spin = 0;
        bool appearing = false, vanishing = false, falling = false, doomed = false;
        bool busy() const { return appearing || vanishing || falling || doomed || jiggle >= 0 || throb >= 0; }
    };
    struct Hold { Node* node = nullptr; Vec offset, start, home; double since = 0; bool drags = false, moved = false; Node* target = nullptr; };
    struct Finger { Hold hold; const void* stroke = nullptr; Vec at; };
    struct Later { const void* owner; double when; Call f; };

    void prepare(Node& n);
    void index(Node& n);
    void drop(const Node& n);
    Node* handler(Node* n);
    Node* under(float x, float y);
    bool reachable(Node& n);
    Vec within(const Node& n, float x, float y) const;
    void take(Hold& h, Node& n, Vec at);
    void move(Hold& h, Vec at);
    void release(Hold h, bool kept);
    void aim(Hold& h, Node* target);
    void lay();
    bool alive(const Node* n) const { return n && hands_.count(n); }

    playlink::Sound& sound_;
    Texts texts_;
    std::map<int, std::unique_ptr<Node>> prefabs_;
    std::map<int, std::shared_ptr<const playlink::ugui::Moves>> moves_;
    std::map<int, std::vector<std::array<std::string, 4>>> cities_;
    Json names_;
    std::unordered_map<int, Node*> known_;
    std::unordered_map<const Node*, Hands> hands_;
    std::unordered_map<const Node*, Effect> effects_;
    std::vector<std::pair<Node*, std::array<float, 2>>> edges_;     // AdjustPositionForAspectRatio: which way, and the usual height
    std::vector<Later> delayed_;
    std::vector<Stroke> strokes_;
    std::map<int, Finger> fingers_;
    Hold pad_, pressed_;
    Node *focus_ = nullptr;
    int best_ = 0;
    bool own_ = false;                                      // the focus was not moved by the player: always the first one
    float width_ = 1600, height_ = 900, scale_ = 1;
    uint32_t dice_ = 1;
};

} // namespace wordhunters
