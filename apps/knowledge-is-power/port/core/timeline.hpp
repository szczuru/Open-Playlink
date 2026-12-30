// Animations of the original screens (ui.json, "timelines"): what changes on which node, from when to when.
#pragma once
#include "stage.hpp"

namespace kip {

float curveAt(const std::vector<float>& keys, float t);       // four numbers per key: time, value, slope before, slope after

struct Timeline {
    enum Kind { Pos, Rot, Scale, On, Tint, Alpha, Size, Frames };
    struct Entry {
        float start = 0, end = 0;
        Kind kind = Pos;
        int mark = 0;                   // the node, see Node::mark
        bool relative = false, begins = false;      // starts from the present value; its first value holds before it starts
        float from[4] = {}, to[4] = {};
        std::vector<float> curve;
        std::string prefix;             // of the pictures of an animation
    };
    float length = 0;
    std::vector<Entry> entries;
    // Puts the nodes below `root` where they are `t` seconds after the start.
    void play(Node& root, float t, const Assets& assets) const;
};

} // namespace kip
