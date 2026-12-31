// The screens of the original: a tree of NGUI widgets, the sequences that move them and the buttons. All of it comes from screens.json, which the
// tool makes from the user's APK. The screen is 2048 units high with 0, 0 in its middle and y going up; what matters is within 1152 of its width.
#pragma once
#include "../../../../shared/core/painter.hpp"
#include "../../../knowledge-is-power/port/core/json.hpp"

#include <array>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace thatsyou {

using namespace playlink;
using kip::Json;

constexpr float kWidth = 1152, kHeight = 2048;

struct Colour { float r = 1, g = 1, b = 1, a = 1; };
Colour hex(const std::string& s);
Colour mix(const Colour& a, const Colour& b, float t);

struct Node;

struct Curve { std::vector<float> keys; float at(float t) const; };       // Unity's, 4 numbers per key; none: straight

// One change of one thing within a timeline.
struct Actor {
    enum Kind { Pos, To, Scale, Turn, On, Tint, Size, SizeOf, Fill, Sound, Say, Ground } kind = Pos;
    float start = 0, end = 0;
    Node* target = nullptr;
    float out[4] = {}, in[4] = {};
    Node *outNode = nullptr, *inNode = nullptr;         // To, SizeOf
    std::string text;
    Curve curve;
    bool now = false, keep = false, hide = false, noX = false, noY = false;
    int when = -1;                                      // only in this state (0 in, 1 out)
    // while it runs
    float from[4] = {};
    bool sent = false;
};
struct Timeline { float length = 0; bool back = false; std::vector<Actor> actors; float share = 0; };

struct Sequence;
struct Step {
    enum Kind { Move, Init, Start, Wait, Heard, Show, After, Inner, Other } kind = Other;
    int to = 0;                                         // 0 in, 1 out
    bool first = false, on = false;
    std::unique_ptr<Timeline> line;
    std::vector<Node*> nodes;
    float seconds = 0;
    int sound = 0, action = 0;
    std::string name;
    Node* owner = nullptr;
    // while it runs
    float time = 0;
    bool done = false;
};
struct Sequence {
    bool together = false, reset = true;                // runs beside the step before it
    std::vector<Step> steps;
    int at = -1, next = 1;
    std::vector<int> beside;
    bool running = false;
    bool finished() const { return steps.empty() || at >= (int)steps.size(); }
};

struct Button {
    struct Part { Node* node = nullptr; int id = 0; Colour usual; float x = 0, y = 0; bool known = false; };
    struct Change { bool c = false, s = false, p = false; Colour colour; float shrink = 0, x = 0, y = 0; };
    struct Look { float in = 0, out = 0; std::map<int, Change> parts; };
    const Look* looks[2] = {};                          // pressed, chosen
    std::vector<Part> parts[2];
    float share[2] = {};
    bool pressed = false, chosen = false, enabled = true;
};

struct Node {
    enum Kind { None, Area, Sprite, Texture, Label };
    std::string name;
    int id = 0;
    bool on = true;
    float x = 0, y = 0, turn = 0, sx = 1, sy = 1;
    Kind kind = None;
    float w = 0, h = 0;
    int pivot = 4, depth = 0;
    Colour colour;
    std::string picture;
    int type = 0, flip = 0, fillWay = 0;
    float fill = 1;
    bool fillBack = false, frame = false;
    float uv[4] = {0, 0, 1, 1};                         // from below, as Unity counts
    int aspectBy = 0;
    float aspect = 1;
    bool panel = false, clips = false;
    int panelDepth = 0;
    float alpha = 1, clip[4] = {};                      // of a panel: middle and size
    std::string text, textId;
    int font = 0, size = 0, align = 0, overflow = 0, lines = 0, spacing = 0, effect = 0;
    Colour effectColour;
    float effectX = 0, effectY = 0;
    int logo = -1, insetEdges = -1, insetWidth = 0;
    struct Side { Node* to = nullptr; int id = 0; float part = 0, plus = 0; } sides[4];         // left, right, bottom, top
    bool anchored = false, follows = false;             // follows: at every picture, not only at the start
    int stamp = 0;
    std::unique_ptr<Button> button;
    std::unique_ptr<Sequence> sequence;
    std::unique_ptr<Timeline> line;                     // moved by the program
    struct Transition { int type = 0, state = 0; Node *run = nullptr, *reset = nullptr; int runId = 0, resetId = 0; };
    std::unique_ptr<Transition> transition;
    std::function<void()> tap;                          // makes it a button for a finger
    bool wall = false;                                  // nothing below it can be touched
    Node* parent = nullptr;
    std::vector<std::unique_ptr<Node>> kids;

    float left() const { return -(float)(pivot % 3) * 0.5f * w; }
    float bottom() const { return -(1 - (float)(pivot / 3) * 0.5f) * h; }
    Matrix local() const;
    Matrix world() const;                               // to units of the screen
    bool visible() const;
    // Descendant by names, like "BottomArea/Label": each lies at any depth below the one before; the nearest wins. A missing one is an unused
    // node, so that other data cannot crash the port.
    Node& at(const char* path);
    bool real() const { return id != 0; }
    Node& show(bool v = true) { on = v; return *this; }
    Node& say(const std::string& t) { text = t; textId.clear(); return *this; }
    Node& tint(const Colour& c) { colour = c; return *this; }
};

class Gui {
public:
    Gui(Painter& painter) : painter_(painter) {}
    bool read(const Json& screens, const std::function<std::string(const std::string&)>& words, const std::string& language);
    Node* number(int id) const { auto i = ids_.find(id); return i == ids_.end() ? nullptr : i->second; }
    Node& copy(const Node& what, Node& to);             // with everything below, under another parent

    Node root;
    Json data;                                          // the rest of screens.json
    std::vector<int> fonts;                             // of the painter
    std::vector<float> baselines;                       // where the letters stand in a line, in parts of the size
    int more = 0;
    std::function<void(int event, int action)> sound;
    std::function<void(const float* uv)> ground;        // the background is zoomed

    void tick(float dt);                                // buttons and anchors
    void frame(const Matrix& toPixels, const Rect& pixels) { view_ = toPixels; pixels_ = pixels; }
    const Matrix& view() const { return view_; }
    void draw(const Node& what);
    void anchor(Node& n, bool all);                     // puts the widgets below at their places
    Node* hit(float x, float y);                        // the button there, in pixels; null when there is none
    Vec units(float x, float y) const;                  // from pixels
    bool inside(const Node& n, float x, float y) const; // pixels

    // --- sequences
    void begin(Sequence& s);
    bool advance(Sequence& s, float dt);                // true: at its end
    void run(Node& n, float dt) { if (n.sequence) advance(*n.sequence, dt); }
    void pose(Timeline& t, bool in);                    // as if it had just come in or gone out
    void play(Timeline& t, float time, bool in);        // all of it at this time
    void start(Timeline& t, bool in);
    bool step(Timeline& t, bool in, float dt);          // true: at its end
    std::function<bool(Step&)> other;                   // for steps that only the screens know: true when done

    // The type, else the usual one; null when there is none.
    Node::Transition* transition(Node& screen, int type, int state);

    std::string laidOut(const Node& n, float& size, std::vector<Painter::Line>& lines) const;
    float textWidth(const Node& n) const;

private:
    struct Item { int panel, depth; const Node* node; Matrix m; float alpha; Rect clip; bool clipped; };
    struct Size { int w = 0, h = 0; float border[4] = {}, pad[4] = {}; };
    std::unique_ptr<Node> parse(const Json& j, Node* parent);
    Timeline* timeline(const Json& j, std::unique_ptr<Timeline>& to);
    void actor(const Json& j, Actor& a);
    void link(Node& n);
    void place(Node& n);
    bool sidesOf(const Node& to, const Node& seenFrom, float out[4]) const;
    void collect(const Node& n, const Matrix& m, int panel, float alpha, Rect clip, bool clipped, std::vector<Item>& out) const;
    void sprite(const Item& i);
    void label(const Item& i);
    void apply(Actor& a, float share, bool in, bool first);
    bool stepStart(Sequence& s, Step& p);
    bool stepDone(Step& p);
    void stepTick(Step& p, float dt);
    void next(Sequence& s);
    void look(Button& b, float dt);

    Painter& painter_;
    std::map<int, Node*> ids_;
    std::map<std::string, Size> sizes_;
    std::map<std::string, std::array<Button::Look, 2>> looks_;
    std::function<std::string(const std::string&)> words_;
    std::string language_;
    Matrix view_;
    Rect pixels_;
    int stamp_ = 0, copies_ = 0;
    std::vector<Node*> followers_;                      // the ones placed at every picture
    bool following_ = false;                            // only those are being placed
    const Node* marked_ = nullptr;
    std::vector<Item> items_;
    struct Fit { std::string text; float w = -1, h = -1; float size = 0; std::vector<Painter::Line> lines; };
    mutable std::map<const Node*, Fit> fits_;
};

} // namespace thatsyou
