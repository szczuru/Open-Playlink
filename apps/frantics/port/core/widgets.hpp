// Parts that several screens of Frantics share: tilting, buttons, dials, the sling, swiping, choosing a player, the fox's messages, settings.
#pragma once
#include "kit.hpp"
#include "link.hpp"
#include "../../../../shared/core/program.hpp"

namespace frantics {

// How the device is held (GenericGyro).
class Senses {
public:
    void motion(const playlink::Motion& m);
    void sticks(float lx, float ly, float rx, float ry) { stick = {lx, ly}; right = {rx, ry}; }
    void tick(float dt, float pitch, bool flat);            // flat: only to the left and right
    bool there = false;                                     // the device has said something
    Vec stick, right;                                       // y up
    Vec tilt;                                               // -1..1, as it is sent
    float z = -1;                                           // above 0 when it is turned over
    bool over() const { return z > -0.5f; }
    float gravity[3] = {0, 0, -1}, steep = 0;               // steep: the angle to the floor, a mean of three
    float force = 0;                                        // the strongest shaking since the last tick, in g
    float shaken = 0;
    Vec bend(float x, float y, float z, float pitch, bool flat) const;
private:
    float past_[3] = {};
};

struct World {
    Kit& kit;
    Link& link;
    Senses& senses;
    Settings& settings;
};

class Widget {                                              // whatever it has asked for ends with it
public:
    explicit Widget(Kit& k) : kit(k) {}
    Widget(const Widget&) = delete;
    virtual ~Widget() { kit.forget(this); }
protected:
    Kit& kit;
};

// PressButton: a button that counts from the moment it is touched.
class Press : public Widget {
public:
    Press(Kit& k, Node& n, int rank = 10);
    Call down, up;
    Node& node;
    void enable(bool on);
    void refresh();                                         // after the colours of the player were laid
    void icon(const std::string& sprite);
    bool enabled = true, held = false;
private:
    std::vector<std::pair<playlink::ugui::Graphic*, Colour>> parts_;
    Colour off_;
};

// A button that has to be held: skipping, "everybody is ready", the parachute ...
class Hold : public Widget {
public:
    Hold(Kit& k, Node& n, float seconds, int rank = 10);
    void tick(float dt, bool paused);
    void fill(float v);
    Call done, down, up;
    Node& node;
    float seconds, amount = 0;
    bool held = false, once = true, noise = true;           // once: starts again only after it was let go
private:
    void let();
    Node* fill_;
    bool over_ = false;
};

void dial(Node& widget, float v);                           // DialTimer

// ClientSwipeLauncher
class Sling : public Widget {
public:
    Sling(World& w, Node& n);
    void set(const Json& settings);
    std::function<void(Vec, bool)> pulled;                  // true: let go
    void reset();
    void tick(bool usable, bool leftToo);                   // with the sticks of a console
    void fire();
    Node& node;
private:
    void pull(Vec v);
    void start();
    void end(bool launch);
    World& w_;
    int place_ = 2;
    bool flip_ = false, active_ = false, stick_ = false, spent_ = false;
    float least_ = 0, length_ = 960.5f;
    Vec now_, from_, sent_;
};

// GenericSwipeInput
class Swiper : public Widget {
public:
    Swiper(Kit& k, Node& n);
    void ways(int directions);
    void tick(float dt, bool covered);
    void step(int dx, int dy);                              // by buttons
    std::function<void(Vec)> swiped;                        // in pixels, y up
    Node& node;
private:
    void hand();
    int ways_ = 15, count_ = 0;
    bool down_ = false, sent_ = false;
    float teaching_ = 20;
    Vec from_;
};

// PlayerChoiceUI
class Choice : public Widget {
public:
    Choice(World& w, Node& n);
    void accept(bool uses, const std::string& label);
    void about(const std::string& sprite, const std::string& name, const std::string& text, int cost = 0);
    void open(const std::vector<std::string>& alive, const std::vector<std::string>& all);
    void refresh();
    void close();
    std::function<void(const std::string&)> chosen;
    Node& node;
private:
    void select();
    World& w_;
    const Json& side() const;
    Node& part(const char* name) const;
    bool uses_ = true, blocked_ = false;
    std::string who_;
    std::vector<std::string> alive_, all_;
    std::vector<Node*> buttons_;
};

// WalkDialogue
class Dialogue : public Widget {
public:
    Dialogue(World& w, Node& parent, float bottom = 0);
    void fox(const std::string& text, const std::string& sprite = "");
    void answer();
    void clear();
    Node& node;
private:
    World& w_;
    Node& panel_;
};

// ClientUIGyroArrow
class Arrow : public Widget {
public:
    Arrow(Kit& k, Node& n);
    void tick(const Senses& s, bool on, bool alarm);
    Node& node;
private:
    const Json& s_;
    Vec now_;
};

// CalibrationWidget: the ball has to stay in the middle.
class Balance : public Widget {
public:
    Balance(World& w, Node& parent, int prefab);
    void begin();
    void tick(float dt, bool paused);
    Call done;
    Node& node;
    bool finished = false;
private:
    World& w_;
    const Json& s_;
    std::vector<Vec> past_;
    float time_ = 0, clock_ = 0;
    int pace_ = 0;
    bool noise_ = false;
};

// UIClientFirstTimeUse: pages to swipe.
class Pages : public Widget {
public:
    Pages(World& w, Node& n);
    void begin(Call over);                                  // null: only to be read
    void tick(float dt);
    void go(int page);
    bool turn(int by);                                      // by buttons
    int page() const { return page_; }
    Node& node;
private:
    void show(int page);
    World& w_;
    const Json& s_;
    Node& moving_;
    std::vector<Node*> dots_;
    std::unique_ptr<Balance> ball_;
    Call over_;
    int page_ = 0, image_ = 0;
    float time_ = 0, from_ = 0;
};

// ClientSettingsPanel
class SettingsPanel : public Widget {
public:
    SettingsPanel(World& w, Node& parent, bool inGame);
    void open();
    void close();
    bool back();                                            // false: there was nothing to close
    bool isOpen() const { return node.active; }
    void tick(float dt);
    void sensor();
    Call closed, leave;
    bool turn(int by) { return where_ == Help && pages_.turn(by); }
    Node& node;
private:
    enum Where { Main, About, Help, Tilt, Calibration, Leave };
    void go(Where where);
    void home();
    Node& panel(Where where) const;
    float place(float pitch) const;
    void calibrationPage(int id);
    World& w_;
    Where where_ = Main;
    Pages pages_;
    Hold hold_;
};

// UIClientWiFiDisconnection
class NoWifi : public Widget {
public:
    NoWifi(Kit& k, Node& parent);
    void open();
    bool back();
    Node& node;
};

} // namespace frantics
