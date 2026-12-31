// The viruses: they take the controls away until the device is shaken, three of them are hit, or the picture is wiped.
#pragma once
#include "control.hpp"

namespace melbits {

class Viruses {
public:
    enum Kind { None, Shaken, Hit, Snot };
    Viruses(World& w, Controls& c) : world_(w), controls_(c), sparks_(w.kit) {}
    void start(int kind);
    void stop();                                            // FinishVirus
    void off();                                             // the game is over or the connection gone
    bool on() const { return kind_ != None; }
    int kind() const { return kind_; }
    void tick(float dt);
    void draw();
    // Of a console: a stick moves a hand, the button uses it.
    void stick(float x, float y);
    void press(bool down);

private:
    struct Eyes { std::unique_ptr<Figure> figure; int step = 0, place = -1; float wait = 0, safe = 0; };
    void damage(int message, float v) { world_.link.send(message, Writer().packed(world_.id).real(v).data); }
    void enter(Eyes& e, int step);
    void hide(Eyes& e);
    void hit(Eyes& e);
    void hitAt(Vec at, bool fresh);
    bool wipe(Vec at);
    void burst(Vec at);
    void end();
    Vec seen(V3 p) const;                                   // where it is in the picture, in parts of its height
    float half(float z) const;                              // of the height that is seen there

    World& world_;
    Controls& controls_;
    Sparks sparks_;
    int kind_ = None;
    bool closing_ = false, down_ = false, handy_ = false;
    float glitch_ = 0, strength_ = 0, sent_ = 0, last_ = 0, ouch_ = 0, snap_ = 0, stir_ = 0;
    std::unique_ptr<Figure> figure_;                        // the shaken one, or the snot
    Eyes eyes_[3];
    std::vector<Thing*> cubes_;
    bool shaken_ = false;
    Vec aim_{0.5f, 0.5f}, lean_, move_;                            // the hand, in parts of the picture
    std::map<int, Vec> old_;
};

} // namespace melbits
