// The screens of the original: trees of objects in three dimensions with flat widgets, meshes, colliders and animators, seen by a camera with
// perspective. All of it comes from the files that the tool makes from the user's APK (byo-apk/scene.py). As in Unity x goes right, y up, z away.
#pragma once
#include "../../../../shared/core/painter.hpp"
#include "../../../knowledge-is-power/port/core/json.hpp"

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace uno {

using namespace playlink;
using kip::Json;

struct V3 {
    float x = 0, y = 0, z = 0;
    V3 operator+(const V3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    V3 operator-(const V3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    V3 operator*(float k) const { return {x * k, y * k, z * k}; }
    float dot(const V3& o) const { return x * o.x + y * o.y + z * o.z; }
    float length() const;
};
inline V3 mix(const V3& a, const V3& b, float t) { return a + (b - a) * t; }

struct Quat {
    float x = 0, y = 0, z = 0, w = 1;
    Quat operator*(const Quat& o) const;
    V3 operator*(const V3& v) const;
    static Quat euler(float x, float y, float z);           // degrees, in Unity's order
    static Quat about(const V3& axis, float degrees);
};
Quat mix(const Quat& a, const Quat& b, float t);            // along the shorter way

// Three rows of a matrix; the fourth is 0 0 0 1.
struct Mat {
    float m[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    V3 operator()(const V3& v) const { return {m[0] * v.x + m[1] * v.y + m[2] * v.z + m[3], m[4] * v.x + m[5] * v.y + m[6] * v.z + m[7], m[8] * v.x + m[9] * v.y + m[10] * v.z + m[11]}; }
    Mat operator*(const Mat& o) const;                      // o first
    Mat inverse() const;
    static Mat of(const V3& p, const Quat& q, const V3& s);
};

struct Colour {
    float r = 1, g = 1, b = 1, a = 1;
    static Colour hex(const std::string& s);
    Colour operator*(const Colour& o) const { return {r * o.r, g * o.g, b * o.b, a * o.a}; }
    uint32_t pack(float alpha = 1) const { return rgba(r, g, b, a * alpha); }
};
inline Colour mix(const Colour& a, const Colour& b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t}; }

struct Node;
class Animator;
struct Moves;
struct Clip;

struct Mesh {
    struct Corner { int16_t p[3], uv[2]; uint8_t bone[4], weight[4]; };
    std::string name;
    std::vector<Corner> corners;
    std::vector<std::vector<uint16_t>> parts;
    std::vector<Mat> binds;
    float size = 1;
    bool deep = false;                                      // its triangles have to be sorted
    V3 middle;
};
struct Material { enum Kind { Solid, Blend, Add }; int kind = Solid; Colour once, twice{0.5f, 0.5f, 0.5f, 0.5f}; bool doubled = false, shape = false; std::string texture; float place[4] = {1, 1, 0, 0}; std::string name; };

struct Fit { std::string text; float w = -1, h = -1, size = 0; int asked = -1; std::vector<Painter::Line> lines; };

struct Node {
    enum Kind { None, Area, Sprite, Texture, Label };
    Node();
    ~Node();
    std::string name;
    int id = -1;                                            // within its tree
    bool on = true, hidden = false;                         // hidden: what it shows itself is switched off, not what lies below
    V3 p, s{1, 1, 1};
    Quat q;

    Kind kind = None;
    float w = 0, h = 0;
    int depth = 0, pivot = 4;
    Colour colour;
    std::string picture;
    Picture own;                                            // made by the program, instead of the picture
    int type = 0, flip = 0, fillWay = 0;
    float fill = 1, uv[4] = {0, 0, 1, 1};
    bool fillBack = false, middle = true;
    std::string text, key;                                  // the key wins
    int size = 0, overflow = 0, align = 0, lines = 0, effect = 0;
    Colour effectColour;
    float effectX = 0, effectY = 0, gapX = 0, gapY = 0;

    struct Side { int id = -2; float part = 0; float plus = 0; } sides[4];      // left, right, bottom, top; -1: the whole view
    int shaped = 0;                                         // 1: the width decides, 2: the height
    float ratio = 0;                                        // width to height
    int anchored = 0, stamp = 0;                            // 1: once, 2: in every picture; stamp: for which window it was done
    bool panel = false;
    int panelDepth = 0, clipping = 0;
    float alpha = 1, clip[4] = {}, soft[2] = {};            // middle and size; alpha: of a panel, or given by the program to anything
    bool box = false;
    float reach[6] = {};                                    // of its collider: size and middle
    struct Button { std::string usual, pressed, off; Colour pressedColour{0.72f, 0.64f, 0.48f, 1}; int target = -1; bool enabled = true, down = false; };
    std::unique_ptr<Button> button;
    std::string heard;                                      // the script that hears touches
    float grid[2] = {};
    struct Pulse { bool on = false, loop = false; float delay = 0, length = 1, time = 0; V3 from, to; } pulse;

    int mesh = -1;
    std::vector<int> materials;
    std::vector<int> bones;                                 // ids
    std::vector<Node*> boneNodes;
    Colour tint;                                            // of its materials, on top of their own
    bool tinted = false, doubledTint = false;
    Colour ownOnce, ownTwice;                               // given by an animation
    std::string piece;                                      // a picture that stands in space: see Space::pictures
    int order = 0, particles = -1;
    bool camera = false;
    float view[3] = {60, 0.3f, 100};
    Colour ground{0, 0, 0, 1};

    int moves = -1;
    bool still = false;                                     // its animator waits for the program
    std::unique_ptr<Animator> animator;
    int layer = 0;                                          // higher ones cover lower ones; added to that of the parent

    std::function<void()> tap;
    std::unique_ptr<Fit> laid;
    Node* parent = nullptr;
    std::vector<std::unique_ptr<Node>> kids;

    Mat local() const { return Mat::of(p, q, s); }
    Mat world() const { return parent ? parent->world() * local() : local(); }
    Node* find(const std::string& path);                    // "A/B": each anywhere below the one before, the nearest first; null when there is none
    Node& at(const std::string& path);                      // an unused one instead of null
    Node* number(int id);
    Node& kid(const std::string& name);                     // directly below
    bool visible() const;
    Node& show(bool v = true) { on = v; return *this; }
    Node& say(const std::string& t) { text = t; key.clear(); return *this; }
    Node& word(const std::string& k) { key = k; return *this; }
    Node& move(const V3& to) { p = to; return *this; }
    template <class F> void each(F f) { f(*this); for (auto& k : kids) k->each(f); }
    Node& add(std::unique_ptr<Node> child);
    Node& empty(const std::string& name);                   // a new object below
    void clear() { kids.clear(); }
    void play(const std::string& step);                     // of its animator
    void trigger(const std::string& name);
};

struct Clip {
    struct Key { float t, a, b, c, d; };
    struct Track { std::string way, what; std::vector<Key> keys; };
    std::string name;
    float length = 0, begin = 0;
    bool repeats = false;
    std::vector<Track> tracks;
    std::vector<std::pair<float, std::string>> events;
};
struct Moves {
    struct Condition { int how; std::string name; float value; };
    struct Way { int to; float length, offset, end; bool fixed; std::vector<Condition> when; bool again; };
    struct Step { std::string name; int clip; float speed; bool keep; std::vector<Way> ways; };
    std::vector<Step> steps;
    std::vector<Way> anywhere;
    std::vector<std::shared_ptr<const Clip>> clips;
    std::map<std::string, std::pair<int, float>> values;
    int first = 0;
};

// Moves the objects below a node, either by the steps of an animator or by one clip at a time.
class Animator {
public:
    Animator(Node& root, std::shared_ptr<const Moves> moves);
    void update(float dt);
    void restart();
    void play(const std::string& step);
    bool has(const std::string& step) const;
    void set(const std::string& name, float v);
    const std::string& step() const;
    float part() const;                                     // how much of the step is over; may pass 1
    bool done() const { return part() >= 1 && next_ < 0; }
    float speed = 1;
    std::function<void(const std::string&)> event;
private:
    struct Channel { Node* node; std::string what; float usual; std::vector<const Clip::Track*> tracks; };
    const Moves::Way* leaves(float before);
    bool open(const Moves::Way& w, float before);
    float value(const Channel& c, int step, float time, bool& there) const;
    float length(int step) const;
    void apply();
    std::shared_ptr<const Moves> moves_;
    std::vector<Channel> channels_;
    std::map<std::string, float> values_;
    int now_ = 0, next_ = -1;
    float time_ = 0, nextTime_ = 0, blend_ = 0, blending_ = 0;
};

// A clip that the program plays by itself. apply() sets the objects as they are after so many seconds.
class Player {
public:
    Player() = default;
    Player(Node& root, std::shared_ptr<const Clip> clip);
    void apply(float time) const;
    float length() const { return clip_ ? clip_->length : 0; }
    explicit operator bool() const { return clip_ != nullptr; }
private:
    std::shared_ptr<const Clip> clip_;
    std::vector<std::pair<Node*, const Clip::Track*>> parts_;
};

struct View {
    Mat eye;                                                // from the world to the camera
    float cx = 0, cy = 0, focus = 1;                        // pixels
    float halfWidth = 1, halfHeight = 1;                    // at a distance of 1
    bool point(const V3& world, Vec& out, float* away = nullptr) const;
};

class Space {
public:
    explicit Space(Painter& painter) : painter_(painter) {}
    bool read(const std::string& folder, std::function<std::string(const std::string&)> words);

    std::unique_ptr<Node> tree(const std::string& key);     // a new copy; an empty one when there is none
    bool has(const std::string& key) const { return trees_.count(key) != 0; }
    int named(const std::string& key) const { auto i = named_.find(key); return i == named_.end() ? -1 : i->second; }       // number of a mesh, a material or a clip
    int material(const std::string& name) const { for (size_t i = 0; i < materials_.size(); ++i) if (materials_[i].name == name) return (int)i; return -1; }
    std::shared_ptr<const Clip> clip(int number);
    const Json& data(const char* key) const { return data_[key]; }
    struct Size { std::string file; float w = 0, h = 0, border[4] = {}, pad[4] = {}; };     // left, top, right, bottom
    const Size* picture(const std::string& name) const { auto i = sizes_.find(name); return i == sizes_.end() ? nullptr : &i->second; }
    void preload(const std::string& name) { if (auto* s = picture(name)) painter_.preload(s->file); }
    std::string words(const std::string& key) const { return words_(key); }

    void window(const Rect& r) { if (r.w != window_.w || r.h != window_.h) ++stamp_; window_ = r; }    // where the picture stands on the screen
    const Rect& window() const { return window_; }
    View view(Node& camera) const;
    void tick(Node& root, float dt);                        // animators and pulses
    void arrange(Node& root, const View& v);                // anchors
    void draw(Node& root, const View& v, float alpha = 1);
    Node* hit(Node& root, const View& v, float x, float y); // the collider on top that a finger touches
    bool over(Node& n, const View& v, float x, float y);    // whether the finger is on the collider of this one
    Rect bounds(Node& n, const View& v);                    // of a collider or a widget, in pixels
    std::vector<int> fonts;
    int drawn = 0;                                          // triangles of the last picture

private:
    struct Item { int layer; float away; int panel, depth, order; Node* node; Mat world; float alpha; Rect clip; bool clipped; };
    std::unique_ptr<Node> make(const Json& j, Node* root);
    void collect(Node& n, const Mat& m, const View& v, int layer, float away, int panel, float alpha, Rect clip, bool clipped, bool flat, std::vector<Item>& out, bool touch);
    bool plane(const Item& i, const View& v, Matrix& out) const;
    void sprite(const Item& i, const View& v);
    void label(const Item& i, const View& v);
    void mesh(const Item& i, const View& v);
    void piece(const Item& i, const View& v);
    const Fit& fit(Node& n, const std::string& text);
    const Mesh& mesh(int number);
    std::shared_ptr<const Moves> moves(int number);
    std::string line(const std::map<std::string, std::pair<size_t, size_t>>& where, const std::vector<uint8_t>& all, const std::string& key) const;

    Painter& painter_;
    std::function<std::string(const std::string&)> words_;
    Json data_;
    std::vector<uint8_t> treeText_, moveText_, meshData_;
    std::map<std::string, std::pair<size_t, size_t>> trees_, moves_;
    std::map<std::string, int> named_;
    std::map<std::string, Size> sizes_;
    std::vector<Material> materials_;
    std::vector<Mesh> meshes_;
    std::map<int, std::shared_ptr<const Moves>> readMoves_;
    std::map<int, std::shared_ptr<const Clip>> readClips_;
    std::map<std::string, Json> readTrees_;
    int stamp_ = 1;
    Rect window_;
    std::vector<Item> items_;
    std::vector<Vec> spots_;
    std::vector<float> aways_;
    std::vector<Gpu::Vertex> corners_;
};

} // namespace uno
