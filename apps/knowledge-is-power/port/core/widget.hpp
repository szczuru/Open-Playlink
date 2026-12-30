// One picture, pattern or label of a screen, as described by the layout read from the user's APK.
#pragma once
#include "paint.hpp"

#include <cmath>
#include <string>

namespace kip {

struct Affine {     // x' = a x + c y + tx, y' = b x + d y + ty
    float a = 1, b = 0, c = 0, d = 1, tx = 0, ty = 0;
    void at(float x, float y, float& ox, float& oy) const { ox = a * x + c * y + tx; oy = b * x + d * y + ty; }
    Affine then(const Affine& q) const {        // q is applied first
        return {a * q.a + c * q.b, b * q.a + d * q.b, a * q.c + c * q.d, b * q.c + d * q.d, a * q.tx + c * q.ty + tx, b * q.tx + d * q.ty + ty};
    }
};

struct Material {
    enum Kind { Plain, Rays, Circle, Glitter } kind = Plain;
    float segments = 0, curve = 0, twist = 0;                   // Rays; without segments they are rings
    float inner = 0, outer = 0, stretch = 0, x = 0.5f, y = 0.5f;    // Circle
    Colour a, b, c;
};

struct Widget {
    enum Kind { None, Area, Sprite, Texture, Label } kind = None;
    enum Type { Simple, Sliced, Tiled, Filled, Advanced, Rounded, RoundedSliced, Ring, Mesh, Fan };
    float w = 0, h = 0;                         // units; y points up
    int pivot = 4;                              // 0 = top left ... 8 = bottom right
    float left() const { return -(pivot % 3) * 0.5f * w; }
    float bottom() const { return -(1 - (pivot / 3) * 0.5f) * h; }

    std::string picture;                        // "Atlas:sprite" or the name of a file
    int type = Simple, flip = 0;
    int fillDirection = 0;
    float fill = 1;
    bool fillInvert = false;
    float radius = 0, inner = 0, outer = 1, centreX = 0.5f, centreY = 0.5f;
    Material material;
    float phase = 0;                            // turn of the rays, 1 = one pair of them
    std::string mask;                           // picture whose alpha cuts this one
    bool grey = false;
    bool light = false;                         // a glow of one colour, added to what lies below
    bool adds = false;                          // with `light`: keeps the colours of its picture
    int tone = 0;                               // how the original colours it: 0 multiplied, 1 added, 2 colour dodge

    std::string text;
    int size = 0, align = 0, overflow = 0, lines = 0;
    float spacing = 0;
    int effect = 0;                             // 1 = shadow, 2 = outline
    Colour effectColour;
    float effectX = 1, effectY = 1;
};

} // namespace kip
