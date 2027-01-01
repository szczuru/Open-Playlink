// Everything a front end shares: the session with the PS4, the screens, saved settings and the log.
// A platform adds a pixel buffer, input, a sound thread, a text keyboard and its network start-up.
#pragma once
#include "../../core/ui.hpp"
#include "bsd_udp.hpp"
#include "mixer.hpp"
#include "photo.hpp"
#include "gpu_canvas.hpp"
#include "stdio_files.hpp"

#include <map>

namespace kip {

// Touch screen plus a cursor for sticks and buttons, in canvas units (1920x1080).
class Pointer {
public:
    using Touches = std::map<int, std::pair<float, float>>;
    void touch(Ui& ui, const Touches& now);
    void cursor(Ui& ui, float dx, float dy, float dt, bool pressed, bool held, bool released);     // dx, dy: -1..1
    void draw(ICanvas& c) const;
    void area(float width) { width_ = width; x_ = width / 2; }      // of the canvas, if it is not the usual one
    void reset(Ui& ui);         // lets go of everything, e.g. before the keyboard opens
private:
    static constexpr int kPadFinger = 1000;
    Touches fingers_;
    float x_ = 960, y_ = 540, width_ = 1920;
    bool visible_ = false;
};

class App : private IHost {
public:
    struct Platform {
        std::string assets, data;       // folders, with a slash at the end
        int width, height;              // of the picture, 16:9
        const char *model, *os;
        std::string language;           // of the system
        uint32_t broadcast;             // address of the local network, 0 if unknown
        double (*seconds)();
        void (*random)(void* to, size_t size);
        std::function<void(int parts, const std::function<void(int)>& work)> parallel;
        Gpu* gpu = nullptr;             // draws the screens, if there is one
        Camera* camera = nullptr;       // for the photo of the player
        IFiles* files = nullptr;        // the assets, if they are not separate files
        int lower = 0;                  // width of a second screen below, which the player touches; needs a Gpu
    };
    struct TextRequest { std::string title, initial; int maxLength = 0; bool address = false; };

    explicit App(const Platform& platform);
    ~App() override;

    void update(double now);
    void wake() { discovery.stop(); }       // after a suspension, which may have closed the sockets; the screens start it again
    void preload();                         // everything the screens need, for slow processors with enough memory
    void draw(uint32_t* pixels, int stride);    // stride in pixels; with a Gpu there are none
    // On two screens. The upper one may keep its last picture, which leaves more time for the one under the finger.
    void drawBoth(bool upper);
    bool playing() const { return link.status() == ConnectionStatus::Connected; }
    bool quitting() const { return quit_; }
    bool textWanted(TextRequest& out);          // true once per request; answer with ui.entered()

private:
    // The members below are built in this order.
    Platform platform_;
    StdioFiles folder_;
    IFiles& files_;
public:
    Assets assets;
private:
    std::unique_ptr<SoftCanvas> canvas_;
public:
    SoftCanvas& canvas;
    Mixer mixer;
private:
    BsdUdp sender_, receiver_, search_;
public:
    Transport link;
    Client client;
    Discovery discovery;
    Ui ui;
    Pointer pointer;
    PhotoBooth photos;

private:
    void requestText(const std::string& title, const std::string& initial, int maxLength, bool address) override;
    void takePhoto() override { photos.take(); }
    void clearPhoto() override { photos.clear(); }
    void quit() override { quit_ = true; }
    void setLanguage(const std::string& code) override;

    std::string setting(const char* file, size_t maxLength, const char* allowed) const;
    void save(const char* file, const std::string& value) const;
    DeviceInfo device() const;
    void measure(double start);

    FILE* log_ = nullptr;
    double started_;
    std::string savedAddress_;
    size_t found_ = 0;
    TextRequest request_;
    bool textPending_ = false, quit_ = false;
    double drawSum_ = 0, drawMax_ = 0, batchStart_ = 0;
    int drawn_ = 0;
    Screen shown_ = Screen::Initial;
};

} // namespace kip
