// Where the photos come from: the front camera with the effects of the original, or files of the player where there is no camera.
#pragma once
#include "../../../../shared/core/painter.hpp"

#include <string>
#include <vector>

namespace thatsyou {

using namespace playlink;

enum Effect { NoEffect = 0, Mirror = 1, Warp = 2, Shrink = 3, Stretch = 4, Kaleidoscope = 5, Bulge = 6, Twist = 7, Mirrors = 8, Square = 9, Grid = 10, Hourglass = 11, kEffects = 12 };

class Photos {
public:
    static constexpr int kW = 480, kH = 640;                // of a photo
    static constexpr const char* kLive = "*live";           // what the camera sees now, a picture of the painter
    static std::string sample(int effect) { return "*fx" + std::to_string(effect); }

    Photos(Painter& painter, Gpu& gpu, Camera* camera, const std::string& data, const std::string& saves, bool slow);
    ~Photos() { run(false, false); }

    void run(bool on, bool samples);                        // the camera is needed; samples: of all effects too
    void tick(float dt);
    std::vector<uint32_t> take();                           // empty while there is nothing to be seen
    void next(int by = 1);                                  // another file
    bool ready() const { return !source_.empty(); }
    bool camera() const { return camera_ && !broken_; }
    bool effects() const { return !maps_[Warp].uv.empty(); }
    int effect = NoEffect;

private:
    struct Map { std::vector<uint16_t> uv; };
    Vec from(int effect, float u, float v) const;           // of the picture as it is seen, from its top left corner
    void table(int effect, int w, int h, std::vector<uint32_t>& to) const;
    void fill(const std::vector<uint32_t>& table, std::vector<uint32_t>& to) const;
    void files();

    Painter& painter_;
    Gpu& gpu_;
    Camera* camera_;
    std::string data_, folder_;
    Map maps_[kEffects];
    bool on_ = false, samples_ = false, broken_ = false, dirty_ = false;
    int w_, h_;                                             // of the picture on the screen
    std::vector<uint32_t> source_;                          // a square
    int side_ = 0;
    std::vector<uint32_t> live_, table_, tables_[kEffects], small_;
    int sampleOf_[kEffects] = {};
    int tableOf_ = -1, tableSide_ = 0, turn_ = 0;
    Picture shown_;
    std::vector<std::string> names_;
    int at_ = 0;
    float silent_ = 0;
};

} // namespace thatsyou
