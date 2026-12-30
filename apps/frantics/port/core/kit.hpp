// What Unity did for the scripts of Frantics: copies of prefabs, buttons, texts in the player's language, colours of the players, delayed
// calls, sounds and fingers. Objects are known by their numbers in the user's APK (README.md).
#pragma once
#include "wire.hpp"
#include "../../../../shared/core/photo.hpp"
#include "../../../../shared/core/ugui.hpp"

#include <functional>
#include <set>

namespace frantics {

using kip::Json;
using playlink::Vec;
using playlink::ugui::Colour;
using playlink::ugui::Node;
using Texts = std::map<std::string, std::string>;
using Call = std::function<void()>;

struct Device {
    virtual ~Device() = default;
    virtual void vibrate(int ms) = 0;                       // 0: stops
    virtual bool wifi() const = 0;
    virtual void ask(const playlink::TextRequest& r, std::function<void(const std::string&)> then) = 0;
    virtual void quit() = 0;
    virtual void joined(uint32_t ip) = 0;                   // connected to this PS4: worth remembering
    virtual void remember() = 0;                            // Settings have changed
    virtual playlink::Camera* camera() = 0;
    virtual bool phone() const = 0;
    virtual void note(const std::string& s) = 0;
};

// Kept between two starts.
struct Settings {
    std::string address = "192.168.1.", guid;
    float pitch = 40;                                       // NeutralGyroPitch: how the device is held at rest, in degrees
    bool gyro = true;                                       // the sensor that the player has chosen; false: only the accelerometer
    bool taught = false;                                    // HasCompletedInitialGyroTutorial
};

// What happens to an object under a finger. Places are in units of the object, from its middle, y up.
struct Hands {
    Call click;
    std::function<void(Vec)> down, move;
    std::function<void(Vec, bool)> up;                      // true: it has been let go, not taken away
    int rank = 0;                                           // the highest one that is seen is what the button of a console presses; 0 only when chosen by hand, less than that never
    bool deaf = false;                                      // no focus: only for fingers
};

struct Animal { std::string name, ring, sticker, message, still; };
struct Item { std::string name, about, sprite; int tutorial = 0; };

float curve(const std::vector<std::array<float, 4>>& keys, float t);    // an AnimationCurve: time, value, slopes before and after
std::vector<std::array<float, 4>> keysOf(const Json& j);
inline int number(const Json& ref) { const std::string& s = ref.asString(); return s.size() > 1 && s[0] == '#' ? std::atoi(s.c_str() + 1) : 0; }
inline std::string named(const Json& ref) { const std::string& s = ref.asString(); return s.size() > 2 && s[1] == ':' ? s.substr(2) : ""; }
inline Colour colourOf(const Json& j) { auto& v = j.items(); return v.size() < 4 ? Colour() : Colour{v[0].asFloat(), v[1].asFloat(), v[2].asFloat(), v[3].asFloat()}; }
inline std::string marked(const std::string& s) { return "\xF3\xB0\x80\x81" + s + "\xF3\xB0\x80\x80"; }        // in the accent colour of its text, see Painter
inline float ease(float t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }

class Kit {
public:
    Kit(playlink::ugui::Stage& stage, playlink::Sound& sound, Device& device, const std::string& data, Json screens, const Json& sounds, Texts texts, std::string language);

    // --- objects
    std::unique_ptr<Node> make(int prefab);                 // localized, ready to be used
    Node& add(Node& parent, int prefab);
    void destroy(Node& n);
    void clear(Node& parent);
    Hands& on(Node& n) { return hands_[&n]; }
    void click(Node& n, Call f, int rank = 0) { Hands& h = hands_[&n]; h.click = std::move(f); h.rank = rank; }
    static void at(Node& n, float x, float y) { n.at[0] = x; n.at[1] = y; }
    static void scale(Node& n, float s) { n.scale[0] = n.scale[1] = s; }
    static void sprite(Node* n, const std::string& name) { if (n && n->image) n->image->sprite = name; }
    void interacted(Node& n, bool on = true);               // the button no longer shines
    static void enable(Node& n, bool on) { if (n.button) n.button->on = on; }
    void play(Node& n, const char* name, float v = 1);      // sets a value of its animator
    static Node& of(Node& root, int id) { Node* n = root.number(id); return n ? *n : root.get("/"); }

    // --- words and data
    const std::string& say(const std::string& key) const { auto i = texts_.find(key); return i == texts_.end() ? key : i->second; }
    std::string say(const std::string& key, const std::string& with) const;       // {0}
    std::string upper(const std::string& key) const;
    bool knows(const std::string& key) const { return texts_.count(key) > 0; }
    const Json& data(const std::string& name) const { return screens_["data"][name.c_str()]; }
    const Json& level(int which) const { return screens_["levels"][levelName(which)]; }
    const Json& flow() const { return screens_["lasting"]["Flow"]; }
    const std::vector<Animal>& animals() const { return animals_; }
    const Animal& animal(int which) const { static const Animal none; return which >= 0 && which < (int)animals_.size() ? animals_[(size_t)which] : none; }
    Item item(int boost) const;
    std::string pick(const Json& list);                     // one of them, by chance
    int chance(int from, int upTo);                         // both may come

    // --- players
    enum Shade { Avatar, Interface, Second };
    Colour colour(const PlayerInfo* p, int shade) const;
    void paint(Node& root, const PlayerInfo* p);            // everything below that follows a player: PlayerColored..., PlayerTextured...
    void portrait(Node& widget, const PlayerInfo* p);       // UIPlayerAvatarWidget_Client
    playlink::Picture photo(const std::string& key, const Bytes& jpeg);         // cut to the shape of the frame; of no texture when there is none
    playlink::Picture shaped(const std::string& key, std::vector<uint32_t> px, int n);
    bool pixels(const std::string& sprite, std::vector<uint32_t>& px, int& w, int& h) const;
    std::string nameOf(const PlayerInfo& p) const { return p.name.empty() ? say(animal(p.avatar).name) : say(p.name); }

    // --- time
    void later(const void* owner, float seconds, Call f) { delayed_.push_back({owner, now + seconds, std::move(f)}); }
    void forget(const void* owner);
    void over(const void* owner, float seconds, std::function<void(float)> f, Call then = nullptr);     // f gets 0..1
    double now = 0;

    // --- senses
    void sound(uint32_t id);
    void hush(uint32_t id);
    float voice(uint32_t id, bool aloud);                   // words in the language of the player; how long they take, in seconds
    void vibrate(int ms) { device.vibrate(ms); pattern_.clear(); }
    void vibrate(const std::vector<int>& pattern, float seconds);         // on, off, on ...

    // --- the picture and fingers
    void frame(float w, float h, float top, float bottom, bool phone);
    void tick(float dt, const std::vector<Node*>& roots);   // the last one is on top
    void draw();
    void touch(int finger, bool down, float x, float y);
    void letGo();
    bool holds(const Node* n) const;
    Vec inside(const Node& n, float x, float y) const;      // see Hands
    void push(bool down);                                   // the button that means "yes"
    void step(int dx, int dy);                              // to the next object in this direction
    Node* chosen();
    bool pad = false;                                       // buttons are being used instead of fingers
    float units() const { return scale_; }                  // pixels
    float wide() const { return safe_.w / scale_; }
    float high() const { return safe_.h / scale_; }
    const playlink::Rect& safe() const { return safe_; }

    playlink::ugui::Stage& stage;
    Device& device;

private:
    struct Finger { Node* node = nullptr; Node* scroll = nullptr; Vec start, at; float from = 0; bool dragging = false; };
    struct Later { const void* owner; double when; Call f; };
    struct Over { const void* owner; double start; float length; std::function<void(float)> f; Call then; };
    void localize(Node& n);
    void fit(Node& n);
    void drop(const Node& n);
    Node* under(float x, float y);
    Node* handler(Node* n);
    void lay();
    bool reachable(Node& n);

    playlink::Sound& sound_;
    std::string folder_, language_;
    Json screens_;
    Texts texts_;
    std::vector<Animal> animals_;
    std::map<std::string, std::unique_ptr<Node>> prefabs_;
    std::map<int, std::shared_ptr<const playlink::ugui::Moves>> moves_;
    struct Heard { std::vector<std::string> names; float volume; bool loop; };
    std::map<uint32_t, Heard> sounds_;
    std::map<const Node*, Hands> hands_;
    std::map<std::string, std::pair<size_t, playlink::Picture>> photos_;
    std::vector<uint32_t> mask_;
    int maskWide_ = 0, maskHigh_ = 0;
    std::vector<Later> delayed_;
    std::vector<Over> overs_;
    std::vector<int> pattern_;
    std::string spoken_;
    size_t beat_ = 0;
    double nextBeat_ = 0, patternEnd_ = 0;
    std::vector<Node*> roots_;
    std::map<int, Finger> fingers_;
    Node *focus_ = nullptr, *pushed_ = nullptr;
    int best_ = 0;                                          // the highest rank when the choice was made
    playlink::Rect whole_{0, 0, 1, 1}, safe_{0, 0, 1, 1};
    float scale_ = 1;
    uint32_t dice_ = 1;
};

} // namespace frantics
