// A graphics chip made of plain code, for the Switch, whose homebrew tools bring no small driver, and for tests on a computer.
// It keeps the triangles of a picture and then draws it in strips on several cores.
#pragma once
#include "../../../apps/knowledge-is-power/port/platform/common/gpu.hpp"

#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>

namespace playlink {

class Raster : public kip::Gpu {
public:
    using Parallel = std::function<void(int parts, const std::function<void(int)>& work)>;
    explicit Raster(Parallel parallel = {}) : parallel_(std::move(parallel)) {}

    int create(int w, int h, const uint32_t* px, int stride) override;
    void update(int texture, int x, int y, int w, int h, const uint32_t* px, int stride) override;
    void release(int texture) override;
    void triangles(int texture, const Vertex* v, int count, uint32_t tint, bool light) override;

    // Draws what was collected since the last call onto black. False: nothing has changed, `out` was left alone.
    bool finish(uint32_t* out, int width, int height, int stride);
    void again() { before_ = 0; }           // the next picture is drawn even when it is the same
    void drop() { corners_.clear(); calls_.clear(); hash_ = 1; }            // for tests: does not draw it

    size_t bytes = 0;                       // of all pictures
private:
    struct Texture { int w, h; bool solid = false; std::vector<uint32_t> px; };
    struct Call { std::shared_ptr<Texture> texture; size_t first; int count; uint32_t tint; bool light; uint64_t hash; };     // hash: up to here
    struct Target { uint32_t* px; int width, stride, top, bottom; };
    static void triangle(const Target& to, const Texture& t, Vertex a, Vertex b, Vertex c, uint32_t tint, bool light);
    static void span(uint32_t* to, int n, const Texture& t, float u, float v, float du, float dv, uint32_t tint, bool light);

    Parallel parallel_;
    std::unordered_map<int, std::shared_ptr<Texture>> textures_;
    std::vector<Vertex> corners_;
    std::vector<Call> calls_;
    int last_ = 0;
    uint64_t hash_ = 1, before_ = 0;
    // What has not changed at the bottom of the picture is kept and not drawn again.
    std::vector<uint64_t> last_calls_;
    std::vector<uint32_t> base_;
    uint64_t baseHash_ = 0;
    int baseWidth_ = 0, baseHeight_ = 0;
};

} // namespace playlink
