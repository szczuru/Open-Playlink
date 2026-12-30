// Finds a face in the camera picture, its 68 points and how the head is turned.
// The detector and the model of the points come from the user's APK (ar/face.bin).
#pragma once
#include "../../core/wire.hpp"

#include <map>

namespace kip {

struct Vec3 { float x = 0, y = 0, z = 0; };

// Head space: the nose bridge is the origin, x goes to the left cheek in the picture, y up and z to the camera.
// Camera space: x right, y up, z away from the camera.
struct Pose {
    float r[9] = {-1, 0, 0, 0, 1, 0, 0, 0, -1};
    Vec3 t{0, 0, 2.5f};
    Vec3 turn(const Vec3& p) const { return {r[0] * p.x + r[1] * p.y + r[2] * p.z, r[3] * p.x + r[4] * p.y + r[5] * p.z, r[6] * p.x + r[7] * p.y + r[8] * p.z}; }
    Vec3 back(const Vec3& p) const { return {r[0] * p.x + r[3] * p.y + r[6] * p.z, r[1] * p.x + r[4] * p.y + r[7] * p.z, r[2] * p.x + r[5] * p.y + r[8] * p.z}; }
    Vec3 at(const Vec3& p) const { const Vec3 q = turn(p); return {q.x + t.x, q.y + t.y, q.z + t.z}; }
};

class FaceFinder {
public:
    static constexpr int kPoints = 68;
    bool load(wire::Bytes data);            // false if the file is missing or damaged
    // Looks at a square picture of n x n RGBA pixels; follows the face from one picture to the next.
    // The pose does not depend on n, but n must stay the same.
    bool find(const uint32_t* px, int n);
    const Pose& pose() const { return pose_; }
    // How far a point of the face is from its place on the model of the head, in head space.
    Vec3 shift(int point) const { return shift_[point]; }
    Vec3 place(int landmark) const;         // where that point of the model is, in head space
    const std::vector<float>& points() const { return points_; }       // x, y in pixels
    static float focal(int n) { return n * 1.2071068f; }                // the camera of the original sees 45 degrees

private:
    struct Box { float x, y, size, cos, sin; };     // centre, side and tilt of the square around a face
    struct Weak { uint8_t x, y, w, h; uint32_t set[8]; float in, out; };
    struct Stage { float limit; int from, to; };
    struct Pixel { float x, y; uint32_t near; };
    struct Tree { uint16_t pixels[6]; float limits[3], scale; int8_t leaves[4][kPoints * 2]; };
    static constexpr float kFixed = 1 << 26;                     // fits() adds whole numbers, which the Vita does four at a time
    bool detect(Box& out, const Box* near = nullptr) const;     // near: only faces about there
    bool passes(const std::vector<uint32_t>& sums, int stride, int x, int y) const;
    void fit(const Box& box, std::vector<float>& points) const;
    Box around(const std::vector<float>& points) const;
    void solve();

    wire::Bytes data_;                      // the trees stay where they were read
    std::vector<Weak> weak_;
    std::vector<Stage> stages_;
    std::map<int, Vec3> places_;
    std::vector<float> mean_;
    std::vector<const uint8_t*> cascades_;
    int trees_ = 0, pixels_ = 0;
    int n_ = 0;
    std::vector<uint8_t> grey_;
    std::vector<float> points_;
    Pose pose_;
    Vec3 shift_[kPoints];
    bool known_ = false;
    int age_ = 0, missed_ = 0;
    unsigned looks_ = 0;
};

} // namespace kip
