// The player's photo: shows what the front camera sees while the photo screen is open, and keeps the picture taken.
// It stays in memory, is never written to a file and goes only to the PS4, like in the original.
#pragma once
#include "../../core/ui.hpp"
#include "soft_canvas.hpp"

#include <atomic>
#include <functional>
#include <memory>

namespace kip {

struct Camera {
    static constexpr int kSize = 480;       // the picture is a square of so many pixels, RGBA8888
    virtual ~Camera() = default;
    int live = kSize;                       // size of the picture on the screen; kSize / 2 for a slow processor
    std::function<void(std::vector<uint32_t>&)> filter;     // may make it smaller; set before start(); for every picture, on the camera's own thread
    virtual void start() = 0;               // must not wait for the device
    virtual void stop() = 0;
    virtual bool waiting() { return false; }                // the system is asking the player for permission
    virtual bool failed() = 0;              // there is no camera, or another app has it
    virtual bool frame(std::vector<uint32_t>& px) = 0;      // true if there is a new picture, not mirrored
};

// What the original does to the whole picture for a character; what follows the face is in props.hpp.
class PhotoFilter {
public:
    PhotoFilter(SoftCanvas& canvas, const std::string& avatar);     // e.g. "cowgirl"
    bool present() const { return !table_.empty(); }
    void apply(std::vector<uint32_t>& px, int n) const;     // n: Camera::kSize or a whole part of it
private:
    std::vector<uint32_t> table_;           // 32 squares of blue, each with red across and green down
    std::vector<uint32_t> over_;            // laid over the picture; colours already multiplied by the alpha
};

// Turns what the camera sees into what the player sees: quickly while the camera runs, carefully for the photo.
class PhotoLook {
public:
    PhotoLook(SoftCanvas& canvas, IFiles& files, const std::string& avatar, int live);
    ~PhotoLook();
    void show(std::vector<uint32_t>& px);           // on the thread of the camera; the result has the size `live`
    bool finish(std::vector<uint32_t>& px);         // the last picture again, as large as the camera made it
private:
    struct Hold { std::atomic_flag& f; explicit Hold(std::atomic_flag& flag); ~Hold() { f.clear(); } };
    PhotoFilter filter_;
    std::unique_ptr<class FaceProps> props_;
    const int live_;
    std::vector<uint32_t> raw_;
    std::atomic_flag busy_ = ATOMIC_FLAG_INIT;      // on iOS the camera may still be at work after stop()
};

class PhotoBooth {
public:
    PhotoBooth(Camera* camera, Client& client, Ui& ui, SoftCanvas& canvas, IFiles& files)
        : camera_(camera), client_(client), ui_(ui), canvas_(canvas), files_(files) { client.camera = camera; }
    ~PhotoBooth() { if (running_) camera_->stop(); }
    void update(double now);
    void take();
    void clear();
    wire::Bytes portrait();                 // the photo or else a drawing of the character, as a JPEG
private:
    void stop();
    Camera* camera_;
    Client& client_;
    Ui& ui_;
    SoftCanvas& canvas_;
    IFiles& files_;
    std::shared_ptr<PhotoLook> look_;       // kept until the photo is accepted, since reading its files takes a while
    std::string lookOf_;
    bool running_ = false;
    double shownAt_ = 0;                    // the first picture since the camera was started
    int pictures_ = 0;
    double heard_ = 0;                      // when the camera last sent something
    int taken_ = 0;
    std::vector<uint32_t> last_, shown_;
};

} // namespace kip
