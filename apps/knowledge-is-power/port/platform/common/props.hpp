// The hats, moustaches, backgrounds and make-up that follow the player's face in the camera picture.
// Drawn by the processor, since that happens on the camera's own thread.
#pragma once
#include "../../core/assets.hpp"
#include "face.hpp"

namespace kip {

class FaceProps {
public:
    FaceProps(IFiles& files, std::string avatar) : files_(files), avatar_(std::move(avatar)) {}
    // Looks for the face in a square picture of n x n RGBA pixels that is not mirrored. The first calls only load the files,
    // one at a time, so that the camera picture does not stop.
    void follow(const std::vector<uint32_t>& px, int n);
    // Draws into the picture that was looked at last, which may be larger or smaller by now.
    void draw(std::vector<uint32_t>& px, int n);

private:
    enum Kind { Hide, Solid, Cutout, Blend, Makeup, Bulge };        // as in props.py
    enum Flag { Unlit = 1, TwoSided = 2, Glass = 4 };
    static constexpr int kBackground = 255;
    struct Vertex { Vec3 p; float u, v; int8_t n[4]; };
    struct Moved { uint8_t point[4], weight[4]; };
    struct Texture { int w = 0, h = 0; std::vector<uint32_t> px; };
    struct Part {
        int anchor, kind, flags, texture;
        float colour[4], cutoff;
        std::vector<Vertex> vertices;
        std::vector<Moved> moved;
        std::vector<uint16_t> faces;
    };
    struct Corner { float x, y, w, u, v, light; };      // on the screen; w is 1 / distance
    bool load();                            // the next file; false if it is missing or damaged
    bool parse(const wire::Bytes& data);
    bool open(Texture& t, const std::string& name) const;
    void place(const Part& p, const Pose& pose, bool follow);
    void put(const Part& p, uint32_t* px);
    template <class Paint> void fill(const Part& p, Paint paint);
    void paint(const Part& p, uint32_t* px);
    void bulge(const Part& p, uint32_t* px);
    void background();

    IFiles& files_;
    std::string avatar_;
    enum { Waiting, Face, Models, Pictures, Ready, Missing } state_ = Waiting;
    bool seen_ = false;
    std::vector<std::string> names_;            // of the textures
    FaceFinder face_;
    float morph_ = 0, opaque_ = 0;
    std::vector<Texture> textures_;
    std::vector<Part> parts_;
    int n_ = 0, behindSize_ = 0;
    std::vector<float> depth_;                  // 1 / distance of what was drawn; 0 where there is nothing
    std::vector<uint32_t> behind_, copy_;       // the background; 0 where the camera picture shows
    std::vector<Corner> corners_;
};

} // namespace kip
