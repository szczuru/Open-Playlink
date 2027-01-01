#include "app.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <sys/stat.h>

namespace kip {

// --- pointer ----------------------------------------------------------------

void Pointer::touch(Ui& ui, const Touches& now) {
    for (auto& f : fingers_) if (!now.count(f.first)) ui.up(f.first, f.second.first, f.second.second);
    for (auto& f : now) {
        if (fingers_.count(f.first)) ui.move(f.first, f.second.first, f.second.second);
        else ui.down(f.first, f.second.first, f.second.second);
    }
    fingers_ = now;
    if (!now.empty()) visible_ = false;
}

void Pointer::cursor(Ui& ui, float dx, float dy, float dt, bool pressed, bool held, bool released) {
    const bool moved = dx != 0 || dy != 0;
    if (moved || pressed) visible_ = true;
    x_ = std::clamp(x_ + dx * 1700 * dt, 0.f, width_ - 1);
    y_ = std::clamp(y_ + dy * 1700 * dt, 0.f, 1079.f);
    if (pressed) ui.down(kPadFinger, x_, y_);
    else if (moved && held) ui.move(kPadFinger, x_, y_);
    if (released) ui.up(kPadFinger, x_, y_);
}

void Pointer::draw(ICanvas& c) const {
    if (!visible_) return;
    c.round({x_ - 24, y_ - 24, 48, 48}, 24, {0, 0, 0, 0.8f});
    c.round({x_ - 17, y_ - 17, 34, 34}, 17, {1, 1, 1, 1});
}

void Pointer::reset(Ui& ui) {
    for (auto& f : fingers_) ui.up(f.first, -1, -1);
    fingers_.clear();
    ui.up(kPadFinger, -1, -1);
}

// --- settings ---------------------------------------------------------------

static const char* const kLanguageFile = "language.txt";
static const char* const kAddressFile = "last_ip.txt";
static const char* const kDeviceFile = "device_id.txt";
static const char* const kLetters = "abcdefghijklmnopqrstuvwxyz-";

std::string App::setting(const char* file, size_t maxLength, const char* allowed) const {
    char s[64] = {};
    if (FILE* f = fopen((platform_.data + file).c_str(), "rb")) {
        size_t n = fread(s, 1, std::min(maxLength, sizeof s - 1), f);
        s[n] = 0;
        fclose(f);
    }
    s[strspn(s, allowed)] = 0;
    return s;
}

void App::save(const char* file, const std::string& value) const {
    if (FILE* f = fopen((platform_.data + file).c_str(), "wb")) { fwrite(value.data(), 1, value.size(), f); fclose(f); }
}

// The console knows a player by this id, so it has to survive restarts. It is random, not a hardware id.
DeviceInfo App::device() const {
    DeviceInfo d;
    d.uid = setting(kDeviceFile, 32, "0123456789abcdef");
    if (d.uid.size() != 32) {
        uint8_t r[16];
        platform_.random(r, sizeof r);
        char id[33];
        for (int i = 0; i < 16; ++i) snprintf(id + i * 2, 3, "%02x", r[i]);
        d.uid = id;
        save(kDeviceFile, d.uid);
    }
    d.model = platform_.model;
    d.type = "Handheld";
    d.os = platform_.os;
    d.culture = assets.language();
    return d;
}

// --- app --------------------------------------------------------------------

static const App::Platform& prepared(const App::Platform& p) {
    for (size_t at = p.data.find('/'); at != std::string::npos; at = p.data.find('/', at + 1)) mkdir(p.data.substr(0, at).c_str(), 0777);
    unsigned seed;
    p.random(&seed, sizeof seed);
    srand(seed);
    return p;
}

static Assets& loaded(Assets& assets, const std::string& language) { assets.load(language); return assets; }

static std::unique_ptr<SoftCanvas> makeCanvas(Assets& assets, const App::Platform& p) {
    if (p.gpu) return std::make_unique<GpuCanvas>(assets, p.width, p.height, *p.gpu);
    return std::make_unique<SoftCanvas>(assets, p.width, p.height);
}

App::App(const Platform& platform)
    : platform_(prepared(platform)), folder_(platform_.assets), files_(platform_.files ? *platform_.files : folder_), assets(files_),
      canvas_(makeCanvas(loaded(assets, setting(kLanguageFile, 8, kLetters).empty() ? platform_.language : setting(kLanguageFile, 8, kLetters)), platform_)),
      canvas(*canvas_),
      mixer(assets), link(sender_, receiver_), client(link, device()), discovery(search_), ui(client, assets, discovery, *this),
      photos(platform_.camera, client, ui, canvas, files_),
      started_(platform_.seconds()), batchStart_(started_) {
    canvas.parallel = platform_.parallel;
    if (platform_.lower) pointer.area((float)Ui::kBottomWidth);
    canvas.loadFonts();

    // Message names and sizes only: no player names, ids or addresses.
    log_ = fopen((platform_.data + "log.txt").c_str(), "wb");
    link.log = [this](const std::string& s) {
        if (!log_) return;
        fprintf(log_, "%8.2f %s\n", platform_.seconds() - started_, s.c_str());
        fflush(log_);
    };
    client.factCount = (int)assets.facts().size();
    client.onImage = [this](const std::string& guid, const wire::Bytes& data) { canvas.putImage("player:" + guid, data); };
    client.sound = [this](const char* e) { if (!ui.muted) mixer.play(e); };
    client.portrait = [this] { return photos.portrait(); };
    discovery.addTarget(platform_.broadcast);
    link.log(platform_.broadcast ? "subnet broadcast known" : "subnet broadcast unknown");

    if (setting(kLanguageFile, 8, kLetters).empty()) ui.askLanguage();
    ui.lastAddress = savedAddress_ = setting(kAddressFile, 15, "0123456789.");
}

App::~App() {
    link.log = nullptr;
    if (log_) fclose(log_);
}

void App::update(double now) {
    client.tick(now);
    ui.update(now);
    photos.update(now);
    if (discovery.consoles().size() != found_) {
        found_ = discovery.consoles().size();
        link.log("consoles found: " + std::to_string(found_));
    }
    if (playing() && ui.lastAddress != savedAddress_) {
        savedAddress_ = ui.lastAddress;
        save(kAddressFile, savedAddress_);
    }
}

void App::preload() {
    const double start = platform_.seconds();
    wire::Bytes data;
    std::vector<std::string> pictures;
    std::set<std::string> sounds;
    if (files_.read("manifest.json", data)) {
        const Json list = Json::parse((const char*)data.data(), data.size());
        const std::vector<Json>& files = list["files"].items();
        for (size_t i = 0; i < files.size(); ++i) {
            const std::string path = files[i]["path"].asString();
            if (path.compare(0, 4, "tex/") == 0 && path.compare(0, 9, "tex/logo_") != 0 && path.compare(0, 11, "tex/filter_") != 0
                && path.compare(0, 7, "tex/ar_") != 0) pictures.push_back(path);
            if (path.compare(0, 4, "snd/") == 0 && path.rfind('_') > 4 && path.rfind('_') != std::string::npos) sounds.insert(path.substr(4, path.rfind('_') - 4));
        }
    }
    canvas.preload(pictures);
    mixer.preload(sounds, platform_.parallel);
    link.log("loading ms: " + std::to_string((int)((platform_.seconds() - start) * 1000)));
}

void App::draw(uint32_t* pixels, int stride) {
    const double start = platform_.seconds();
    canvas.trim();
    canvas.setTarget(pixels, stride);
    ui.draw(canvas);
    pointer.draw(canvas);
    canvas.finish();
    measure(start);
}

void App::drawBoth(bool upper) {
    const double start = platform_.seconds();
    if (upper) {
        canvas.trim();
        platform_.gpu->screen(0);
        canvas.view(platform_.width);
        ui.drawTop(canvas);
        canvas.finish();
    } else canvas.resume();
    platform_.gpu->screen(1);
    canvas.view(platform_.lower);
    ui.drawBottom(canvas);
    pointer.draw(canvas);
    canvas.finish();
    measure(start);
}

void App::measure(double start) {
    const double took = (platform_.seconds() - start) * 1000;
    if (client.state().screen != shown_) {
        shown_ = client.state().screen;
        link.log("screen " + std::to_string((int)shown_) + ", first picture ms: " + std::to_string((int)took));
    }
    drawSum_ += took;
    drawMax_ = std::max(drawMax_, took);
    if (++drawn_ == 600) {
        link.log("draw ms: average " + std::to_string((int)(drawSum_ / drawn_)) + ", slowest " + std::to_string((int)drawMax_)
                 + ", frames per second: " + std::to_string((int)(drawn_ / std::max(1e-3, start - batchStart_) + 0.5)));
        batchStart_ = start;
        drawSum_ = drawMax_ = 0;
        drawn_ = 0;
    }
}

bool App::textWanted(TextRequest& out) {
    if (!textPending_) return false;
    textPending_ = false;
    out = request_;
    return true;
}

void App::requestText(const std::string& title, const std::string& initial, int maxLength, bool address) {
    request_ = {title, initial, maxLength, address};
    textPending_ = true;
}

void App::setLanguage(const std::string& code) {
    assets.load(code);
    client.setCulture(code);
    client.factCount = (int)assets.facts().size();
    save(kLanguageFile, code);
}

} // namespace kip
