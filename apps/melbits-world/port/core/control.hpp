// The controls of the game (ClientControlManager): one that fills the picture, or two beside each other.
#pragma once
#include "world.hpp"

namespace melbits {

// One control. Each sends on the channel that repeats and may lose.
class Control {
public:
    enum Kind { None, Slide, Tap, Spin, Gyro, Ball, GyroToo };
    Control(World& w, Node& parent, int kind, int index, bool two, const Colour& c);
    virtual ~Control() = default;
    virtual void tick(float dt) = 0;
    // Of a console: a stick, up is 1; a button; the cross to the left (-1) or right (1).
    virtual void stick(float, float) {}
    virtual void press(bool) {}
    virtual void turn(int) {}
    virtual void other() {}                                 // another way to use it, if there is one
    static std::unique_ptr<Control> make(World& w, Node& parent, int kind, int index, bool two, const Colour& c);
    const int kind;

protected:
    bool finger(Node& area, Vec& at, bool* fresh = nullptr);        // the finger that holds it, in units of the area, from its middle
    Writer head() { return Writer().packed((uint32_t)index_).packed(++count_); }
    World& world_;
    Node& node_;
    int index_;
    bool two_;
    uint32_t count_ = 0;
    double began_ = -1;
};

class Controls {
public:
    enum Id { Screen = 404 };
    explicit Controls(World& w);
    void start(const std::string& roles, bool master);      // StartGame
    void clear();
    void hide(bool on);                                     // something else is happening on the device
    void tick(float dt);
    bool two() const { return all_.size() > 1; }
    bool any() const { return !all_.empty(); }
    int kind(int side) const { const Control* c = const_cast<Controls*>(this)->at(side); return c ? c->kind : 0; }
    // Of a console; side 0 left, 1 right: where it is seen now.
    void stick(int side, float x, float y) { if (Control* c = hidden_ ? nullptr : at(side)) c->stick(x, y); }
    void press(int side, bool down) { if (Control* c = hidden_ ? nullptr : at(side)) c->press(down); }
    void turn(int side, int by) { if (Control* c = hidden_ ? nullptr : at(side)) c->turn(by); }
    void other() { for (auto& c : all_) c->other(); }
    void faster(bool on);
    void info(int side, bool on);
    void swap();
    void pause() { if (master_) world_.link.send(TogglePause); }
    bool shown() const { return world_.kit.on(Screen); }

private:
    Control* at(int side);
    World& world_;
    std::vector<std::unique_ptr<Control>> all_;
    std::vector<int> index_;
    bool swapped_ = false, master_ = false, hidden_ = false;
};

} // namespace melbits
