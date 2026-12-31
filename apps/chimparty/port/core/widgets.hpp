// What the screens of Chimparty share.
#pragma once
#include "kit.hpp"
#include "link.hpp"
#include "../../../../shared/core/program.hpp"

namespace chimparty {

struct World {
    Kit& kit;
    Link& link;
    Settings& settings;
};

class Widget {                                              // whatever it has asked for ends with it
public:
    explicit Widget(Kit& k) : kit(k) {}
    Widget(const Widget&) = delete;
    virtual ~Widget() { kit.forget(this); }
protected:
    // A button with the sound that it has in the original (PlayButtonSounds) and its two pictures, "..._Normal" and "..._Press".
    void press(Node& n, Call f, int rank = 1);
    Kit& kit;
};

} // namespace chimparty
