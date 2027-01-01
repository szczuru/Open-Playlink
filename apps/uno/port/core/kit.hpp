// What all screens share: layers with their cameras, movements in time, touches and the cross of a pad, sounds and the small windows with questions.
#pragma once
#include "link.hpp"
#include "space.hpp"

#include <list>

namespace uno {

namespace ease {
inline float line(float t) { return t; }
inline float out(float t) { return t * (2 - t); }           // EaseOutQuad of the original
float round(float t);                                       // EaseOutCirc
float soft(float t);                                        // in and out
}

// Things that happen later or for a while.
class Timeline {
public:
    void after(float seconds, std::function<void()> then) { run(0, nullptr, std::move(then), seconds); }
    // each(0..1) in every picture, then `then`; starts after `delay`.
    void run(float seconds, std::function<void(float)> each, std::function<void()> then = nullptr, float delay = 0);
    void tick(float dt);
    void clear() { ++age_; all_.clear(); }
    bool busy() const { return !all_.empty(); }
private:
    struct Thing { float wait, length, time; std::function<void(float)> each; std::function<void()> then; };
    std::list<Thing> all_;
    int age_ = 0;
};

enum class Phase { Down, Move, Up };

struct Layer {
    Node root;
    Node* camera = nullptr;                                 // one of its objects; none: that of the flat screens, 1080 units high
    bool on = true, modal = false, gone = false;            // modal: what lies below hears nothing
    bool deaf = false;                                      // neither this one
    float alpha = 1;
    Timeline time;
    std::function<void()> back;                             // the button of a pad for it
    std::function<bool(Button, bool)> button;               // true: done; otherwise the cross and A work as usual
    std::function<bool(Phase, float, float)> finger;        // in pixels; true: it was meant for this and is no tap
    std::function<void(float)> tick;
};

struct Settings {
    std::string address, last, name;
    int avatar = -1;                                        // -1: that of the number given by the console
    bool tipSeen = false, named = false, hintSeen = false, cardHint = true;
};

// What the screens want from the program.
struct Device {
    virtual ~Device() = default;
    virtual void vibrate(int ms) = 0;
    virtual void ask(const TextRequest& r, std::function<void(const std::string&, bool)> then) = 0;
    virtual void remember() = 0;
    virtual void note(const std::string& line) = 0;
    virtual bool phone() const = 0;
    virtual bool wifi() const = 0;
    virtual const char* platform() const = 0;
};

class Kit {
public:
    Kit(Space& space, Painter& painter, Sound& sound, Device& device);

    Space& space;
    Painter& painter;
    Device& device;
    bool pad = false;                                       // the last thing touched was a button
    float wide = 1;                                         // ScreenWidthScale of the original
    bool slim = false;                                      // a screen twice as wide as high: NeedSafetyRegion

    void frame(float w, float h, float left, float right);  // left, right: hidden by the camera and the corners of a phone
    void tick(float dt);
    void draw();
    void touch(int finger, bool down, float x, float y);
    void button(Button b, bool down);

    Layer& open(const std::string& tree = {}, bool modal = false);      // on top of all
    void raise(Layer* l);                                   // above all others
    void close(Layer* l);                                   // at the end of the picture
    Layer* top();                                           // that hears buttons
    View view(Layer& l);

    void play(const char* sound) { sound_.play(sound, 1, false); }
    std::string words(const std::string& key) const { return space.words(key); }

    // Windows with questions; texts are keys or texts. An empty `no` leaves one button in the middle.
    Layer& question(const std::string& title, const std::string& text, const std::string& yes, const std::string& no, std::function<void()> sure, std::function<void()> not_ = nullptr);
    // The text at the bottom that goes by itself.
    void toast(const std::string& text, float seconds = 2.5f);
    void press(Node& n) { if (n.tap) { auto f = n.tap; f(); } }
    Node* chosen() const { return chosen_; }                // by the cross
    void choose(Node* n) { chosen_ = n; }

private:
    Node* under(float x, float y, Layer** of);
    std::vector<std::pair<Node*, Rect>> targets(Layer& l);
    void ring(const Rect& r);

    Sound& sound_;
    std::vector<std::unique_ptr<Layer>> layers_;
    Node flat_;
    Rect window_, whole_;
    int finger_ = -1;
    Layer* held_ = nullptr;
    Node* pressed_ = nullptr;
    Node* chosen_ = nullptr;
    bool taken_ = false;
    Vec from_, last_;
    Picture ring_;
    float pulse_ = 0;
};

// The node with `tap` at or above this one.
Node* tappable(Node* n);

} // namespace uno
