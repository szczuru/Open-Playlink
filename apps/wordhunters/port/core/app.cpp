// Wordhunters as a program for the platforms: settings, network, camera, keyboard, help for the buttons.
#include "game.hpp"
#include "../../../../shared/core/program.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace playlink { const About kAbout{"wordhunters", "Wordhunters", false, false, true}; }

namespace wordhunters {

using namespace playlink;

static Json load(const std::string& path) {
    std::vector<uint8_t> b;
    return readFile(path, b) ? Json::parse((const char*)b.data(), b.size()) : Json();
}

static uint32_t number(const std::string& ip) {
    unsigned v[4];
    char rest;
    if (sscanf(ip.c_str(), "%u.%u.%u.%u%c", &v[0], &v[1], &v[2], &v[3], &rest) != 4) return 0;
    for (unsigned x : v) if (x > 255) return 0;
    return v[0] << 24 | v[1] << 16 | v[2] << 8 | v[3];
}

// One of the languages of the game that comes nearest to that of the device.
static std::string choose(std::string l) {
    for (char& c : l) c = c == '_' ? '-' : (char)std::tolower((unsigned char)c);
    l = l.substr(0, l.find('.'));
    const std::string two = l.substr(0, 2);
    if (l == "en-us") return l;
    if (two == "es") return l == "es" || l == "es-es" ? "es" : "es-us";
    if (two == "pt") return "pt-br";
    for (const char* k : {"fr", "it", "de", "ru", "pl"}) if (two == k) return k;
    return "en";
}

class App : public Program, public Device {
public:
    explicit App(const Machine& m)
        : system_(m.system), painter_(m.gpu, m.system.data + "img/", m.system.pictureMemory), stage_(painter_), search_(m.socket()), finder_(*search_),
          game_(m.socket()), unet_(*game_), link_(unet_) {
        log_ = fopen((system_.saves + "log.txt").c_str(), "wb");
        if (!log_ && writeFile(system_.saves + "log.txt", "")) log_ = fopen((system_.saves + "log.txt").c_str(), "wb");
        note(std::string("Wordhunters, ") + system_.device);

        const Json sprites = load(system_.data + "sprites.json");
        language_ = choose(system_.language);
        polish_ = language_ == "pl";
        Texts words;
        const Json text = load(system_.data + "text/" + language_ + ".json");
        for (auto& t : text.members()) words[t.first] = t.second.asString();
        stage_.read(sprites);
        const std::string f = system_.data + "font/";
        more_ = painter_.font(f + "more.ttf");
        stage_.fonts.assign(20, more_);
        for (int i : {0, 1, 14, 15, 19}) stage_.fonts[(size_t)i] = painter_.font(f + std::to_string(i) + ".ttf", more_);
        for (auto& s : sprites.members()) if (s.second.items().size()) waiting_.push_back(s.second.items()[0].asString());
        std::sort(waiting_.begin(), waiting_.end());
        waiting_.erase(std::unique(waiting_.begin(), waiting_.end()), waiting_.end());

        const Json s = load(system_.saves + "settings.json");
        settings_.uid = s["uid"].asString();
        settings_.name = s["name"].asString();
        settings_.address = s["address"].asString();
        settings_.photo = s["photo"].asString();
        for (auto& b : s["best"].members()) settings_.best[b.first] = b.second.asInt();
        if (settings_.uid.empty()) {
            uint8_t r[16] = {};
            random(r, sizeof r);
            for (int i = 0; i < 16; ++i) { char h[4]; snprintf(h, sizeof h, "%s%02x", i == 4 || i == 6 || i == 8 || i == 10 ? "-" : "", r[i]); settings_.uid += h; }
        }
        link_.uid = settings_.uid;
        link_.log = [this](const std::string& t) { note(t); };
        unet_.random = [this](void* to, size_t n) { random((uint8_t*)to, n); };
        targets();
        const char* logo = language_ == "fr" ? "419" : language_ == "it" ? "420" : language_ == "de" ? "421" : language_.compare(0, 2, "es") == 0 ? "422" : "418";
        kit_ = std::make_unique<Kit>(stage_, m.sound, *this, load(system_.data + "screens.json"), std::move(words), logo);
        kit_->pad = !system_.phone;
        frame();
        play_ = std::make_unique<Game>(*kit_, link_, finder_, settings_, system_.data, system_.saves, language_);
        remember();
    }
    ~App() override { play_.reset(); if (log_) fclose(log_); }

    void network(double now) override {
        const double t = network_ += step(netTime_, now);
        finder_.tick(t);
        link_.tick(t);
    }

    void update(double now) override {
        const float dt = (float)step(time_, now);
        clock_ += dt;
        network(now);
        if (!waiting_.empty() && !painter_.loading()) { painter_.preload(waiting_.back()); waiting_.pop_back(); }
        frame();
        Link::Event e;
        while (link_.next(e)) play_->heard(e);
        if (leaveAt_ > 0 && clock_ >= leaveAt_) { leaveAt_ = 0; play_->back(); }
        kit_->tick(dt);
        play_->tick(dt);
    }

    void draw() override {
        painter_.begin(system_.width, system_.height);
        kit_->draw();
        if (kit_->pad && !system_.phone) help();
        painter_.end();
    }

    void touch(int finger, bool down, float x, float y) override {
        kit_->pad = false;
        kit_->touch(finger, down, x, y);
    }

    void button(Button b, bool down) override {
        kit_->pad = true;
        if (b == Button::LeftShoulder || b == Button::RightShoulder) { play_->reveal(down); return; }
        if (b == Button::Accept) { kit_->push(down); return; }
        if (b == Button::Back && !down) leaveAt_ = 0;
        if (!down) return;
        const int dx = b == Button::Left ? -1 : b == Button::Right ? 1 : 0, dy = b == Button::Up ? -1 : b == Button::Down ? 1 : 0;
        if (dx || dy) { if (kit_->carrying() || !play_->step(dx)) kit_->step(dx, dy); return; }
        if (b == Button::Back) {
            if (kit_->cancel()) return;
            // Out of a running game only when it is held.
            if (play_->canLeave()) { if (link_.stage() == Link::Joined) leaveAt_ = clock_ + 0.7; else play_->back(); }
            else if (first() && !system_.phone) quit();
        }
        if (b == Button::Extra || b == Button::Menu) kit_->quick();
        if ((b == Button::View || b == Button::Address) && play_->asks()) play_->ask();
    }

    // The left stick does what the cross does.
    void stick(float x, float y, float) override {
        static const Button dirs[4] = {Button::Left, Button::Right, Button::Up, Button::Down};
        const bool on[4] = {x < -0.55f, x > 0.55f, y < -0.55f, y > 0.55f}, off[4] = {x > -0.35f, x < 0.35f, y > -0.35f, y < 0.35f};
        for (int i = 0; i < 4; ++i) {
            if (!stick_[i] && on[i]) { stick_[i] = true; button(dirs[i], true); }
            else if (stick_[i] && off[i]) { stick_[i] = false; button(dirs[i], false); }
        }
    }

    bool textWanted(TextRequest& r) override { const bool a = asked_; asked_ = false; if (a) r = request_; return a; }
    void entered(const std::string& text, bool ok) override {
        time_ = netTime_ = -1;
        auto f = std::move(answer_);
        answer_ = nullptr;
        if (ok && f) f(text);
    }

    void resized(System& s) override { system_ = s; targets(); }
    void wake() override { time_ = netTime_ = -1; kit_->letGo(); play_->wake(); }
    bool playing() const override { return link_.stage() != Link::Off; }
    bool asksAddress() const override { return play_->asks(); }
    bool quitting() const override { return quit_; }
    void leave() override {                                 // as the button of the game: the PS4 need not wait
        if (link_.stage() == Link::Joined) play_->send("PlayerStatusListener", Out().set("forgetme", true));
        link_.tick(network_);
        link_.leave();
        link_.tick(network_);
    }

private:
    // --- Device
    void vibrate(int ms) override { if (system_.vibrate) system_.vibrate(ms); }
    void ask(const TextRequest& r, std::function<void(const std::string&)> then) override { request_ = r; answer_ = std::move(then); asked_ = true; }
    void quit() override { if (!system_.phone) quit_ = true; }
    void remember() override {
        Json best = Json::object();
        for (auto& b : settings_.best) best.set(b.first.c_str(), b.second);
        writeFile(system_.saves + "settings.json", Json::object().set("uid", settings_.uid).set("name", settings_.name).set("address", settings_.address)
            .set("best", best).set("photo", settings_.photo).dump());
        targets();
    }
    kip::Camera* camera() override { return system_.camera; }
    bool phone() const override { return system_.phone; }
    void note(const std::string& s) override {
        if (!log_ || lines_ > 5000) return;
        ++lines_;
        fprintf(log_, "%.2f %s\n", clock_, s.c_str());
        fflush(log_);
    }

    bool first() const { return play_->shown() == "MainMenuState_Device"; }
    void frame() { kit_->frame((float)system_.width, (float)system_.height); }
    void random(uint8_t* to, size_t n) { if (system_.random) system_.random(to, n); }

    // Seconds since the last call: a pause of the program is no time.
    static double step(double& last, double now) { const double d = last < 0 ? 0 : std::clamp(now - last, 0.0, 0.25); last = now; return d; }

    // Whom to ask for a game: everyone at once. iOS lets only a few apps do that; there each address of the network is asked.
    void targets() {
        finder_.targets.clear();
        const uint32_t ip = system_.ip, mask = std::max(system_.mask, 0xFFFFFF00u);
        if (system_.phone) { if (ip) for (uint32_t i = (ip & mask) + 1; i < (ip | ~mask); ++i) if (i != ip) finder_.targets.insert(i); }
        else { finder_.targets.insert(0xFFFFFFFFu); if (ip) finder_.targets.insert(ip | ~system_.mask); }
        if (const uint32_t known = number(settings_.address)) finder_.targets.insert(known);
    }

    void help() {
        const bool deck = system_.device == "Steam Deck";
        const char *a = system_.nintendo ? "A" : deck ? "A" : "X", *b = system_.nintendo || deck ? "B" : "O", *x = system_.nintendo ? "Y" : deck ? "X" : "\xE2\x96\xA1";
        const char* view = deck ? "VIEW" : system_.nintendo ? "-" : "SELECT";
        std::vector<std::pair<std::string, std::string>> rows;
        auto row = [&](const std::string& k, const char* pl, const char* en) { rows.push_back({k, polish_ ? pl : en}); };
        const bool carries = kit_->carrying();
        if (carries) { row(a, "połóż", "put down"); row(b, "odłóż", "put back"); }
        else if (kit_->chosen()) row(a, "wybór", "select");
        if (kit_->hasQuick() && !carries) row(x, "gotowe", "done");
        if (play_->canReveal()) row("L / R", "hasło", "secret word");
        if (!carries && play_->canLeave()) { if (link_.stage() == Link::Joined) row(b, "(przytrzymaj) wyjście", "(hold) leave"); else row(b, "powrót", "back"); }
        else if (first()) row(b, "koniec", "quit");
        if (play_->asks()) { if (first() || play_->shown() == "SelectServerState_Device") row(view, "adres PS4", "PS4 address"); else row(view, "klawiatura", "keyboard"); }
        // In a line at the bottom, small, over the picture.
        const float size = (float)system_.height * 0.03f, y = (float)system_.height - size * 1.6f;
        float wide = 0;
        for (auto& r : rows) wide += painter_.measure(more_, size, r.first).x + painter_.measure(more_, size, r.second).x + size * 1.7f;
        float at = ((float)system_.width - wide) / 2;
        for (auto& r : rows)
            for (int part = 0; part < 2; ++part) {
                const std::string& s = part ? r.second : r.first;
                painter_.text(more_, size, s, {}, {at + size * 0.07f, y + size * 0.07f, 9999, size * 2}, 0xC0000000, Align::Left, false);
                painter_.text(more_, size, s, {}, {at, y, 9999, size * 2}, part ? 0xFFE0E0E0 : 0xFFFFFFFF, Align::Left, false);
                at += painter_.measure(more_, size, s).x + size * (part ? 1.3f : 0.4f);
            }
    }

    System system_;
    Painter painter_;
    ugui::Stage stage_;
    std::unique_ptr<kip::IUdp> search_;
    Finder finder_;
    std::unique_ptr<kip::IUdp> game_;
    Unet unet_;
    Link link_;
    Settings settings_;
    std::unique_ptr<Kit> kit_;
    std::unique_ptr<Game> play_;
    std::vector<std::string> waiting_;
    FILE* log_ = nullptr;
    int lines_ = 0, more_ = 0;
    double time_ = -1, netTime_ = -1, clock_ = 0, network_ = 0, leaveAt_ = 0;
    std::string language_;
    bool polish_ = false, asked_ = false, quit_ = false, stick_[4] = {};
    TextRequest request_;
    std::function<void(const std::string&)> answer_;
};

} // namespace wordhunters

namespace playlink {

std::unique_ptr<Program> createProgram(const Machine& m) { return std::make_unique<wordhunters::App>(m); }

std::vector<std::pair<std::string, std::string>> soundFiles(const System& s) {
    std::vector<std::pair<std::string, std::string>> all;
    std::vector<uint8_t> b;
    if (!readFile(s.data + "sounds.json", b)) return all;
    const kip::Json list = kip::Json::parse((const char*)b.data(), b.size());
    for (auto& i : list.items()) all.push_back({i.asString(), s.data + "snd/" + i.asString() + ".ogg"});
    return all;
}

std::vector<std::string> languages(const System& s) {
    std::vector<std::string> all;
    for (const char* l : {"en", "en-us", "pl", "fr", "it", "de", "es", "es-us", "pt-br", "ru"}) {
        FILE* f = fopen((s.data + "text/" + l + ".json").c_str(), "rb");
        if (f) { fclose(f); all.push_back(l); }
    }
    return all;
}

} // namespace playlink
