// Screens made with Unity's own UI: a tree of rectangles that hold on to their parent, with its layout rules, pictures, texts and buttons.
// The trees come from the user's APK (shared/byo/ugui.py). Lengths are units of the canvas; y goes down here, up in the files.
#pragma once
#include "painter.hpp"
#include "../../apps/knowledge-is-power/port/core/json.hpp"

#include <array>

namespace playlink::ugui {

struct Colour {
    float r = 1, g = 1, b = 1, a = 1;
    static Colour hex(const std::string& s);                // "rrggbb" or "rrggbbaa"
    uint32_t pack(float alpha) const { return rgba(r, g, b, a * alpha); }
    Colour operator*(const Colour& o) const { return {r * o.r, g * o.g, b * o.b, a * o.a}; }
};
inline Colour mix(const Colour& a, const Colour& b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t}; }

struct Sprite { std::string file; float w = 0, h = 0, unit = 1, border[4] = {}; };      // size in pixels, `unit` of them in one unit; left, top, right, bottom

struct Graphic {
    Colour colour, tint;                                    // the tint is the button's
    bool on = true, through = false;                        // through: fingers do not see it
};

struct Image : Graphic {
    enum Type { Simple, Sliced, Tiled, Filled };
    std::string sprite;                                     // empty: a plain colour
    int type = Simple;
    bool keep = false, hollow = false, clockwise = true;
    int method = 4, origin = 0;                             // of Filled: horizontal, vertical, corner, half, full circle
    float amount = 1;
};

struct Text : Graphic {
    std::string say;
    int font = 0, align = 0;                                // left, centre, right; three rows of them
    float size = 14, gap = 1, low = 0, high = 0;            // high above 0: the size is chosen to fit
    bool longer = false, taller = false, upper = false;
    // What was worked out last, and for what.
    std::vector<Painter::Line> lines;
    std::string laid;
    float wrap = -1, room = -1, used = 0, wide = 0;
    int asked = -1;
};

struct Circle : Graphic { bool full = true; float thick = 5; };

struct Button {
    std::vector<std::pair<std::string, std::string>> calls;
    std::vector<int> way;                                   // to the picture that it tints
    Graphic* target = nullptr;
    Colour colours[4];                                      // usual, chosen, pressed, switched off
    std::string usual, others[3];                           // pictures instead of colours: chosen, pressed, switched off
    bool on = true;
};

struct Node {
    std::string name;
    bool active = true, mask = false, own = false;          // own: at least as high as it is
    float low[2] = {0.5f, 0.5f}, high[2] = {0.5f, 0.5f}, at[2] = {}, size[2] = {}, pivot[2] = {0.5f, 0.5f}, scale[2] = {1, 1}, turn = 0, alpha = 1;
    std::unique_ptr<Image> image;
    std::unique_ptr<Text> text;
    std::unique_ptr<Circle> circle;
    std::unique_ptr<Button> button;
    std::map<std::string, std::string> tags;                // of the app's own scripts
    bool handler = false;                                   // takes fingers though it is no button
    Node* parent = nullptr;
    std::vector<std::unique_ptr<Node>> kids;

    struct Group { bool on = false, column = false, control[2] = {}, expand[2] = {}; float pad[4] = {}, gap = 0; int align = 0; } group;
    struct Element { bool on = false, ignore = false; float v[6] = {}; } element;
    int fitter[2] = {}, aspect = 0;                         // fitter: 1 the least size, 2 the wanted one; aspect: see Unity
    float ratio = 1;

    // Worked out by arrange().
    float is[2] = {}, corner[2] = {};                       // size; upper left corner within the parent
    float least[2] = {}, wanted[2] = {}, stretch[2] = {};
    bool placed[2] = {};                                    // by the group of the parent
    Matrix world;                                           // from units with 0, 0 at the upper left corner to pixels
    Rect seen;                                              // within its masks, in pixels
    float strength = 1;                                     // with those of its parents

    Node* find(const std::string& name);                    // anywhere below, also hidden; null when there is none
    Node& get(const std::string& name);                     // the same; an empty node when there is none
    Node* path(const std::vector<int>& way);
    Node& kid(const std::string& name);                     // only a direct one
    void show(bool on) { active = on; }
    void say(const std::string& s) { if (text) text->say = s; }
    Graphic* graphic();
    bool visible() const;                                   // with its parents
    std::unique_ptr<Node> copy() const;
    template <class F> void each(F f) { f(*this); for (auto& k : kids) k->each(f); }
};

std::unique_ptr<Node> build(const kip::Json& j);            // `off`, `o` and so on: see ugui.py
void bind(Node& root);                                      // finds what the buttons tint; again after a copy

struct Stage {
    explicit Stage(Painter& p) : painter(p) {}
    Painter& painter;
    std::map<std::string, Sprite> sprites;
    std::vector<int> fonts;                                 // numbers of the painter

    void read(const kip::Json& sprites);                    // name -> [file, w, h, unit, left, top, right, bottom]
    // `canvas` is laid over a screen of w x h pixels, `scale` pixels per unit.
    void arrange(Node& canvas, float w, float h, float scale);
    void arrange(Node& canvas, const Matrix& view, float w, float h);       // the same with units
    void draw(Node& n, float alpha = 1);
    void look(Node& n, const Node* pressed, float dt);      // colours and pictures of all buttons
    Node* hit(Node& n, float x, float y);                   // the last drawn one that a finger touches
    void ring(const Matrix& m, float cx, float cy, float outer, float thick, uint32_t colour);     // a full circle when thick >= outer
    void fit(Text& t, float w, float h);                    // lays the lines

private:
    void ask(Node& n, int axis);
    void give(Node& n, int axis);
    void place(Node& n, const Rect& within, float alpha);
    void draw(const Node& n, const Image& i, float alpha);
    void draw(const Node& n, Text& t, float alpha);
    void wants(Text& t, int axis, float width, float& least, float& wanted);
    Picture disc_;
};

Node* handler(Node* n);                                     // the button that a touch of n means

} // namespace playlink::ugui
