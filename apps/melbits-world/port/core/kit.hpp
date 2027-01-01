// What Unity did for the scripts of Melbits World: canvases over each other, copies of prefabs, buttons and what they call, texts in the player's
// language, moving backgrounds, delayed calls, sounds, fingers and swipes. Objects are known by their numbers in the user's APK (README.md).
#pragma once
#include "wire.hpp"
#include "../../../../shared/core/photo.hpp"
#include "../../../../shared/core/ugui.hpp"

#include <algorithm>
#include <functional>
#include <map>

namespace melbits {

using kip::Json;
using playlink::Matrix;
using playlink::Rect;
using playlink::Vec;
using playlink::ugui::Colour;
using playlink::ugui::Node;
using Texts = std::map<std::string, std::string>;
using Call = std::function<void()>;

struct Device {
    virtual ~Device() = default;
    virtual void vibrate(int ms) = 0;
    virtual bool wifi() const = 0;
    virtual void ask(const playlink::TextRequest& r, std::function<void(const std::string&, bool)> then) = 0;      // false: given up
    virtual void joined(uint32_t ip) = 0;                   // connected to this PS4: worth remembering
    virtual void remember() = 0;                            // Settings have changed
    virtual playlink::Camera* camera() = 0;
    virtual bool phone() const = 0;
    virtual int turned() const { return 0; }                // see System
    virtual bool moves() const = 0;                         // can feel how it is held
    virtual void note(const std::string& s) = 0;
};

// Kept between two starts.
struct Settings {
    std::string address = "192.168.1.", guid, name;         // name: empty until the player has given one
    uint32_t last = 0;                                      // the PS4 of the last game
    bool taught = false, byHand = false;                    // SkipTutorial; ManualGyroSelected
};

// What happens to an object under a finger. Places are in units of the object, from its middle, y up.
struct Hands {
    Call click;
    std::function<void(Vec)> down, move;
    std::function<void(Vec, bool)> up;                      // true: it has been let go, not taken away
    int rank = 0;                                           // the highest one that is seen is what the button of a console presses; 0 only when chosen by hand, less than that never
};

inline int number(const Json& ref) { const std::string& s = ref.asString(); return s.size() > 1 && s[0] == '#' ? std::atoi(s.c_str() + 1) : 0; }
inline std::string named(const Json& ref) { const std::string& s = ref.asString(); return s.size() > 2 && s[1] == ':' ? s.substr(2) : ""; }
inline Colour colourOf(const Json& j) { auto& v = j.items(); return v.size() < 4 ? Colour() : Colour{v[0].asFloat(), v[1].asFloat(), v[2].asFloat(), v[3].asFloat()}; }

class Kit {
public:
    enum Tree { Scene = 15 };
    Kit(playlink::ugui::Stage& stage, playlink::Sound& sound, Device& device, Json screens, const Json& sounds, Texts texts);

    // --- objects
    Node& operator[](int id);                               // of the scene; an empty one when there is none
    bool on(int id) { return (*this)[id].active; }
    void show(int id, bool on);
    void only(std::initializer_list<int> all, int one) { for (int i : all) show(i, i == one); }
    Node& add(Node& parent, int prefab);
    void destroy(Node& n);
    void clear(Node& parent);
    Hands& hands(Node& n) { return hands_[&n]; }
    static void at(Node& n, float x, float y) { n.at[0] = x; n.at[1] = y; }
    static void scale(Node& n, float s) { n.scale[0] = n.scale[1] = s; }
    static void sprite(Node& n, const std::string& name) { if (n.image) n.image->sprite = name; }
    static void enable(Node& n, bool on) { if (n.button) n.button->on = on; }
    void play(Node& n, const char* name, float v = 1) { if (auto* a = animator(n)) a->set(name, v); }
    playlink::ugui::Animator* animator(Node& n);            // made when it is asked for the first time; none when nothing moves
    static Node& of(Node& root, int id) { Node* n = root.number(id); return n ? *n : root.get("/"); }
    void paint(const Json& list, const Colour& c);          // of numbers of objects

    // What the buttons call: "Class.Method", with the argument and the object it is called on.
    using Handler = std::function<void(const Json& argument, Node& target, Node& button)>;
    void handle(const std::string& name, Handler f) { handlers_[name] = std::move(f); }

    // --- words and data
    const std::string& say(const std::string& key) const { auto i = texts_.find(key); return i == texts_.end() ? key : i->second; }
    std::string say(const std::string& key, const std::string& parameter, const std::string& value) const;       // {[parameter]}
    bool knows(const std::string& key) const { return texts_.count(key) > 0; }
    const Json& data(const std::string& name) const { return screens_["data"][name.c_str()]; }
    const Json& moves() const { return screens_["moves"]; }
    int chance(int from, int upTo);                         // both may come
    float chance() { return (float)chance(0, 9999) / 9999; }

    // --- time
    void later(const void* owner, float seconds, Call f) { delayed_.push_back({owner, now + seconds, std::move(f)}); }
    void forget(const void* owner);
    void over(const void* owner, float seconds, std::function<void(float)> f, Call then = nullptr);     // f gets 0..1
    void fade(int canvas, bool in, float seconds, Call then = nullptr);
    double now = 0;

    // --- senses
    void sound(const std::string& name, bool loop = false);
    void hush(const std::string& name);
    void vibrate(int ms) { device.vibrate(ms); }

    // --- the picture and fingers
    void frame(float w, float h, float top, float bottom, bool phone, int turned = 0);       // turned: see System
    void lie(bool on);                                      // the picture lies on its long side: two controls beside each other
    bool lies() const { return lies_; }
    void tick(float dt);
    std::function<void(const Rect& middle)> scene;          // draws what lies between the canvases of the camera and the others
    void draw();
    void touch(int finger, bool down, float x, float y);
    void letGo();
    bool holds(const Node* n) const;
    Vec inside(const Node& n, float x, float y) const;      // see Hands
    void push(bool down);                                   // the button that means "yes"
    bool step(int dx, int dy);                              // to the next object in this direction
    bool back();                                            // presses what is seen of the back buttons
    bool press(Node& n);                                    // when it can be reached
    Node* chosen();
    void focus(Node* n) { focus_ = n; }
    bool pad = false;                                       // buttons are being used instead of fingers
    const Rect& middle() const { return middle_; }
    const Matrix& base() const { return base_; }
    std::function<void(bool next)> swiped;                  // from right to left: the next one
    // Fingers that have begun beside all buttons. Places in pixels of the picture as it is held.
    struct Finger { Node *node = nullptr, *under = nullptr; Vec start, at, before; double since = 0; int still = 0; bool gone = false; };
    std::map<int, Finger> fingers;
    Vec held(Vec pixels) const;                             // to the picture as it is held
    float wide() const { return wide_; }
    float high() const { return high_; }

    playlink::ugui::Stage& stage;
    Device& device;

private:
    struct Later { const void* owner; double when; Call f; };
    struct Over { const void* owner; double start; float length; std::function<void(float)> f; Call then; };
    struct Canvas { Node* node; int order; bool camera, back; float w, h, match; };
    struct Pulse { Node *button, *copy; float wide, high, begin, again, length, time; };
    void prepare(Node& root);
    void localize(Node& n);
    void drop(const Node& n);
    Node* under(float x, float y);
    Node* handler(Node* n);
    void lay();
    void pressed(Node& n);
    bool reachable(Node& n);
    static bool seen(const Node& n) { return n.visible(); }

    playlink::Sound& sound_;
    Json screens_;
    Texts texts_;
    std::unique_ptr<Node> top_;
    std::map<int, std::unique_ptr<Node>> prefabs_;
    std::map<int, Node*> nodes_;
    std::map<int, std::shared_ptr<const playlink::ugui::Moves>> moves_;
    std::map<std::string, std::string> sounds_;
    std::map<const Node*, Hands> hands_;
    std::map<std::string, Handler> handlers_;
    std::vector<Canvas> canvases_;
    std::vector<Canvas*> shown_;                            // from back to front
    std::vector<Pulse> pulses_;
    struct Drift { Node* node; float x, y, tile; };
    std::vector<Drift> drifts_;
    std::vector<Node*> backs_;
    std::vector<Later> delayed_;
    std::vector<Over> overs_;
    Node *focus_ = nullptr, *pushed_ = nullptr;
    int best_ = 0;                                          // the highest rank when the choice was made
    float w_ = 1, h_ = 1, top__ = 0, bottom_ = 0, wide_ = 1, high_ = 1;
    bool phone_ = false, lies_ = false;
    int turned_ = 0;
    Matrix base_;                                           // from the picture as it is held to pixels
    Rect middle_{0, 0, 1, 1};                               // of the picture as it is held
    uint32_t dice_ = 1;
};

} // namespace melbits
