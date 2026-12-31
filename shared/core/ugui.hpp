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
    Picture own;                                            // made by the program: instead of a sprite
    int method = 4, origin = 0;                             // of Filled: horizontal, vertical, corner, half, full circle
    float amount = 1;
};

struct Text : Graphic {
    std::string say;
    int font = 0, align = 0;                                // left, centre, right; three rows of them
    float size = 14, gap = 1, low = 0, high = 0;            // high above 0: the size is chosen to fit
    bool longer = false, taller = false, upper = false, under = false;
    bool whole = false;                                     // smaller when a word is wider than the place, instead of cutting it
    float extra = 0, margin[4] = {};                        // between lines, in units of the font; left, top, right, bottom
    Colour top, bottom;                                     // on top of the colour, when `fades`
    bool fades = false;
    Colour accent{0, 0, 0, 0};                              // of the words between Painter::kAccent and kNormal
    // What was worked out last, and for what.
    std::vector<Painter::Line> lines;
    std::string laid;
    float wrap = -1, room = -1, used = 0, wide = 0;
    int asked = -1;
    // The same for what the layout asks: how wide the text is by itself, and how many lines it takes.
    struct Need { std::string say; int font = -1; float size = 0, wrap = 0, result = 0; bool upper = false; } need[2];
};

struct Circle : Graphic { bool full = true; float thick = 5; };

struct Button {
    std::vector<std::pair<std::string, std::string>> calls;
    std::vector<int> way;                                   // to the picture that it tints
    int who = 0;                                            // its object instead
    bool moves = false;                                     // an animator shows how it is
    int shown = -1;
    Graphic* target = nullptr;
    Colour colours[4];                                      // usual, chosen, pressed, switched off
    std::string usual, others[3];                           // pictures instead of colours: chosen, pressed, switched off
    bool on = true;
};

class Animator;
struct Moves;

struct Node {
    Node();
    ~Node();
    std::string name;
    int id = 0;                                             // the same in copies
    std::shared_ptr<const kip::Json> extra;                 // what the app's scripts know: class -> fields
    int movesId = -1;
    std::shared_ptr<const Moves> moves;
    std::unique_ptr<Animator> animator;
    int shape = 0;                                          // of a mask: 1 cut to its picture, 2 which is seen too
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
    struct Grid { bool on = false; float pad[4] = {}, cell[2] = {}, gap[2] = {}; int align = 0, corner = 0, axis = 0, limit = 0, count = 1; } grid;
    struct Shadow { bool on = false; Colour colour; float x = 0, y = 0; } shadow;           // its picture once more below it; y up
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
    Node* number(int id);                                   // this one or one below
    const kip::Json& script(const char* name) const;        // its fields; null when there is no such script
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
    struct Shade { int font = -1; Colour face, colour; float x = 0, y = 0; };       // a shadow: moved by parts of the size of the text
    std::vector<Shade> shades;                              // of the fonts; may be shorter

    void read(const kip::Json& sprites);                    // name -> [file, w, h, unit, left, top, right, bottom]
    // `canvas` is laid over a screen of w x h pixels, `scale` pixels per unit.
    void arrange(Node& canvas, float w, float h, float scale);
    // The same with units; what lies outside of it is seen within `beyond`, in pixels.
    void arrange(Node& canvas, const Matrix& view, float w, float h, const Rect* beyond = nullptr);
    void draw(Node& n, float alpha = 1);
    void move(Node& n, float dt);                           // animators of everything that is seen
    void look(Node& n, const Node* pressed, float dt);      // colours and pictures of all buttons
    Node* hit(Node& n, float x, float y);                   // the last drawn one that a finger touches
    void ring(const Matrix& m, float cx, float cy, float outer, float thick, uint32_t colour);     // a full circle when thick >= outer
    void fit(Text& t, float w, float h);                    // lays the lines

private:
    void ask(Node& n, int axis);
    void give(Node& n, int axis);
    void place(Node& n, const Rect& within, float alpha);
    void draw(const Node& n, const Image& i, float alpha) { draw(n, i, n.world, (i.colour * i.tint).pack(alpha)); }
    void draw(const Node& n, const Image& i, const Matrix& world, uint32_t colour);
    void draw(const Node& n, Text& t, float alpha);
    void lines(const Node& n, Text& t, int font, float x, float y, float step, size_t count, const Matrix& m, uint32_t colour, float room, size_t first = 0);
    struct Cells { int x, y; };
    static Cells cells(const Node& n, int count);
    void wants(Text& t, int axis, float width, float& least, float& wanted);
    Picture disc_;
    const Node* slant_ = nullptr;                           // the turned mask things are drawn in
};

// Animations: written by shared/byo/animation.py.
struct Moves {
    struct Key { float t, a, b, c, d; std::string text; };
    struct Track { std::string way, what; std::vector<Key> keys; };
    struct Clip { float length = 0, begin = 0; bool repeats = false; std::vector<Track> tracks; std::vector<std::pair<float, std::string>> events; };
    struct Condition { int how; std::string name; float value; };
    struct Way { int to; float length, offset, end; bool fixed, again; std::vector<Condition> when; };
    struct Step { std::string name; int clip; float speed; bool keep; std::vector<Way> ways; std::string by; };       // by: the value that multiplies the speed
    std::vector<Clip> clips;
    std::vector<Step> steps;
    std::vector<Way> anywhere;
    std::map<std::string, std::pair<int, float>> values;    // kind (9: goes out when it is used) and value
    int first = 0;
    static std::shared_ptr<const Moves> read(const kip::Json& j);
};

class Animator {
public:
    Animator(Node& root, std::shared_ptr<const Moves> moves);
    void set(const std::string& name, float v = 1);         // also begins what waits for the name
    void clear(const std::string& name) { set(name, 0); }
    void play(const std::string& step);                     // at once
    void restart();
    void at(float part);                                    // shows this part of the current step; for a speed of 0
    void update(float dt);
    const std::string& step() const;
    float part() const;                                     // of the current step that is over; more than 1 when it repeats
    float speed = 1;
    std::function<void(const std::string&)> event;
private:
    struct Channel { Node* node; std::string what; float usual = 0; std::string picture; std::vector<const Moves::Track*> tracks; };
    struct Now { int step = -1; float time = 0; };
    float length(int step) const;
    const Moves::Way* leaves(float before);
    float value(const Channel& c, const Now& n, bool& there) const;
    void apply();
    std::shared_ptr<const Moves> moves_;
    std::vector<Channel> channels_;
    std::map<std::string, float> values_;
    Now now_, next_;
    float blend_ = 0, blending_ = 0;
};

void attach(Node& root, const std::map<int, std::shared_ptr<const Moves>>& moves);

Node* handler(Node* n);                                     // the button that a touch of n means

} // namespace playlink::ugui
