// Drawing interface used by the UI. Coordinates are those of a 1920 x 1080 screen, as in the original.
#pragma once
#include "game.hpp"
#include "widget.hpp"

#include <string>

namespace kip {

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    bool has(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    Rect inset(float d) const { return {x + d, y + d, w - 2 * d, h - 2 * d}; }
    Rect moved(float dx, float dy) const { return {x + dx, y + dy, w, h}; }
};

enum class Font { Title, Body };
enum class Align { Left, Centre };

constexpr char16_t kEatenChar = 0xE000;     // drawn as a hole in the text

constexpr const char* kLivePicture = "player:camera";     // changes all the time; drawn as it is, without effects

struct ICanvas {
    virtual ~ICanvas() = default;
    virtual void clear(Colour c) = 0;
    virtual void round(Rect r, float radius, Colour c) = 0;
    virtual void line(float x0, float y0, float x1, float y1, float width, Colour c) = 0;
    // Both return false when the user's asset set has no such picture; the caller draws a plain shape.
    virtual bool sprite(const char* name, Rect r, Colour tint = {}) = 0;
    virtual bool image(const std::string& name, Rect r, Colour tint = {}) = 0;     // keeps proportions
    // Stretches a picture over the quad. Cells of `wiped` that are clean are left out; `face` is a second
    // picture that shows through the middle. Meant for pictures that stay in place for many frames.
    virtual bool place(const std::string& name, const Quad& q, Colour tint = {}, const WipeTable* wiped = nullptr,
                       const std::string& face = "") = 0;
    // Wraps and shrinks the text until it fits the box.
    virtual void text(Font f, const std::string& utf8, Rect box, float size, Colour c, Align a = Align::Centre) = 0;
    // A widget of an original screen; `m` takes its units to the canvas.
    virtual void widget(const Widget& w, const Affine& m, Colour tint) = 0;
    // Triangles cut from a picture: three corners each, `u` and `v` from 0 to 1. For cloth and other shapes that bend.
    struct Corner { float x, y, u, v; };
    virtual bool triangles(const std::string& name, const Corner* corners, int count, Colour tint = {}) = 0;
    // Where the letters of a label stand: middle of their lines, units of the widget. `size` of a label with one of them alone.
    struct Letter { std::string text; float x, y; int size; };
    virtual std::vector<Letter> letters(const Widget& label) = 0;
    virtual void clip(const Rect* r) = 0;       // for widgets only; null = whole screen
};

} // namespace kip
