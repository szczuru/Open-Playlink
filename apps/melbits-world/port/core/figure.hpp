// 3D figures for a graphics chip that knows only flat triangles: skeletons, light and depth are worked out here. All colours of a figure lie in
// one picture: a row is a colour, a column how much light falls on it. So a whole figure is a single list of triangles, sorted from back to front.
// The figures come from the user's APK (byo-apk/figures.py). As in Unity x goes right, y up, z away from the player.
#pragma once
#include "../../../../shared/core/painter.hpp"
#include "../../../knowledge-is-power/port/core/json.hpp"

#include <memory>
#include <string>
#include <vector>

namespace melbits {

using kip::Json;
using playlink::Gpu;

struct V3 { float x = 0, y = 0, z = 0; };
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator*(V3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline V3 mix(V3 a, V3 b, float t) { return a + (b - a) * t; }
struct Turn { float x = 0, y = 0, z = 0, w = 1; };
Turn operator*(const Turn& a, const Turn& b);               // b first
Turn mix(const Turn& a, const Turn& b, float t);
Turn degrees(float x, float y, float z);                    // around z, then x, then y
V3 turned(const Turn& q, V3 v);

struct Pose {                                               // three rows of a matrix
    float m[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    V3 operator()(V3 v) const { return {m[0] * v.x + m[1] * v.y + m[2] * v.z + m[3], m[4] * v.x + m[5] * v.y + m[6] * v.z + m[7], m[8] * v.x + m[9] * v.y + m[10] * v.z + m[11]}; }
    Pose operator*(const Pose& b) const;                    // b first
    static Pose of(V3 place, const Turn& turn, V3 scale);
};

struct Placed { V3 place; Turn turn; V3 scale{1, 1, 1}; };

struct Mesh {
#pragma pack(push, 1)
    struct Corner { int16_t place[3]; int8_t normal[3]; uint8_t colour; uint16_t uv[2]; uint8_t bone[4], weight[4]; };
#pragma pack(pop)
    const Corner* corners = nullptr;
    const uint8_t* order = nullptr;                         // uint16, three for a triangle
    int count = 0;
    float size = 1;
    std::vector<int> parts;                                 // triangles in each
    std::vector<Pose> binds;
    std::vector<V3> colours;
};

struct Material { V3 colour, light, shade; float middle = 0.5f, soft = 0.1f; bool face = false, shadow = false, flat = false; };

struct Movement {
    std::string name;
    const uint8_t* table = nullptr;
    int frames = 0;
    float length = 0, size = 1;
    bool repeats = false;
    std::vector<std::string> ways;
    std::vector<int> has;
};

struct Thing {                                              // an object of a figure
    std::string name;
    Placed rest, now;
    Pose world;
    bool on = true, drawn = true;
    int mesh = -1;
    std::vector<int> materials;
    std::vector<std::pair<int, V3>> colours;                // instead of that of the material: part, colour
    std::vector<std::string> ways;                          // of the bones, from the top
    std::vector<Thing*> bones;
    std::vector<int> rows;                                  // of the picture, for each part
    Thing* parent = nullptr;
    std::vector<std::unique_ptr<Thing>> kids;
    Thing* find(const std::string& name);
    Thing* path(const std::string& way);
    Thing& add(std::unique_ptr<Thing> t) { t->parent = this; kids.push_back(std::move(t)); return *kids.back(); }
    template <class F> void each(F f) { f(*this); for (auto& k : kids) k->each(f); }
};

class Models {
public:
    void read(const std::string& folder);                   // models.json and models.bin; without them everything stays empty
    std::unique_ptr<Thing> make(const Json& tree) const;
    const Mesh* mesh(int i) const { return i >= 0 && i < (int)meshes_.size() ? &meshes_[(size_t)i] : nullptr; }
    const Material& material(int i) const { return i >= 0 && i < (int)materials_.size() ? materials_[(size_t)i] : plain_; }
    const Movement* movement(int i) const { return i >= 0 && i < (int)movements_.size() ? &movements_[(size_t)i] : nullptr; }
    int cube() const { return cube_; }                      // one unit wide
    const Json& melbits() const { return json_["melbits"]; }
    const Json& viruses() const { return json_["viruses"]; }
    std::string folder;
private:
    Json json_;
    std::vector<uint8_t> data_, box_;
    std::vector<Mesh> meshes_;
    std::vector<Material> materials_;
    std::vector<Movement> movements_;
    Material plain_;
    int cube_ = -1;
};

struct Eye { V3 place; Turn turn; float high = 60; };       // degrees from the bottom of the view to its top
struct Lamp { V3 colour; Turn turn; V3 around{0.851f, 0.741f, 0.965f}; };       // shines along z

class Figure {
public:
    Figure(const Models& models, playlink::Painter& painter, std::string name) : models(models), painter_(painter), name_(std::move(name)) {}

    std::unique_ptr<Thing> top;
    Thing* model = nullptr;                                 // what the movements begin at
    const Models& models;

    // The face: a sheet of 3 x 3 pictures. Where red is strongest there is skin, where green the mouth, where blue what is inside; its last
    // channel says how much of its red is seen as grey instead of them.
    std::string sheet;
    V3 mouth, inner;
    int face = 0;
    playlink::Matrix base;                                  // from the picture as it is held to pixels

    void dressed() { fresh_ = false; }                      // things or colours have changed
    void play(int movement, float blend, float from = 0);
    void tick(float dt);
    float part() const { return part_; }                    // of the movement that is over; more than 1 when it repeats
    void draw(const Eye& eye, const Lamp& lamp, const playlink::Rect& view, float bright = 1);
    int triangles() const { return (int)sorted_.size(); }

private:
    struct Track { const Movement* movement = nullptr; std::vector<Thing*> things; float time = 0; };
    struct Seen { float x, y, z, u; };
    struct Tri { float z; uint32_t a, b, c; float v; int uv; };         // uv: where the corners lie in the sheet
    void picture(const Lamp& lamp);
    void pose(const Track& t, float part, bool first);
    void cut(const uint32_t (&corners)[3], float v, int uv, int depth);
    void put(Thing& t, const Pose& eye, V3 light, float fx, float fy, float cx, float cy);

    playlink::Painter& painter_;
    std::string name_;
    playlink::Picture picture_;
    bool fresh_ = false;
    int face_ = 0;                                          // width of the sheet within the picture
    Track now_, old_;
    float blend_ = 0, blending_ = 0, part_ = 0;
    std::vector<Seen> seen_;
    std::vector<playlink::Vec> uvs_;
    std::vector<Tri> tris_;
    std::vector<uint32_t> sorted_, heads_;
    std::vector<Gpu::Vertex> out_;
};

} // namespace melbits
