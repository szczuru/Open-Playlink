// Erica as a program for the platforms: settings, network, keyboard, help for the buttons.
#include "front.hpp"
#include "../../../knowledge-is-power/port/core/json.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace playlink { const About kAbout{"erica", "Erica", true, true}; }

namespace erica {

using namespace playlink;
using kip::Json;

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

static std::string address(uint32_t ip) {
    char b[20];
    snprintf(b, sizeof b, "%u.%u.%u.%u", ip >> 24, ip >> 16 & 255, ip >> 8 & 255, ip & 255);
    return b;
}

class App : public Program, public Device {
public:
    explicit App(const Machine& m)
        : system_(m.system), painter_(m.gpu, m.system.data + "img/", m.system.pictureMemory), search_(m.socket()), finder_(*search_), tcp_(createTcp()), link_(*tcp_) {
        log_ = fopen((system_.saves + "log.txt").c_str(), "wb");
        if (!log_ && writeFile(system_.saves + "log.txt", "")) log_ = fopen((system_.saves + "log.txt").c_str(), "wb");
        note("Erica, " + system_.device);

        const Json texts = load(system_.data + "texts.json");
        std::string l = system_.language;
        for (char& c : l) c = (char)std::tolower((unsigned char)c);
        if (texts[l.c_str()].type() != Json::Object) l = l.substr(0, 2);
        if (texts[l.c_str()].type() != Json::Object) l = "en";
        Front::Texts words;
        for (auto& t : texts[l.c_str()].members()) words[t.first] = t.second.asString();
        polish_ = l == "pl";
        const std::string f = system_.data + "font/";
        more_ = painter_.font(f + "more.ttf");
        const int fonts[2] = {painter_.font(f + "title.ttf", more_), painter_.font(f + "text.ttf", more_)};
        address_ = load(system_.saves + "settings.json")["address"].asString();
        // The spelling is the one of the original.
        link_.device = Json::object().set("manufacterer", "Open-Playlink").set("model", system_.device).set("os", "android").set("os_version", "28").dump();
        link_.log = [this](const std::string& t) { note(t); };
        targets();
        front_ = std::make_unique<Front>(painter_, link_, finder_, *this, std::move(words), fonts);
        front_->touchAddress = polish_ ? "Wpisz adres IP PS4" : "Enter the IP address of the PS4";
        front_->padUsed = !system_.phone;
        for (const char* p : {"presents", "developer", "play", "scrub", "swipe", "wipe", "phone", "tap", "exit", "pause"}) waiting_.push_back(p);
        std::reverse(waiting_.begin(), waiting_.end());
    }
    ~App() override { if (log_) fclose(log_); }

    void network(double now) override { front_->network(net_ += step(netTime_, now)); }

    void update(double now) override {
        const float dt = (float)step(time_, now);
        network(now);
        if (!waiting_.empty() && !painter_.loading()) { painter_.preload(waiting_.back()); waiting_.pop_back(); }
        front_->resize((float)system_.width, (float)system_.height);
        front_->tick(clock_ += dt, dt);
        if (front_->screen() != seen_) { seen_ = front_->screen(); note("screen " + std::to_string(seen_)); }
    }

    void draw() override {
        painter_.begin(system_.width, system_.height);
        front_->draw();
        if (front_->padUsed && !system_.phone) help();
        painter_.end();
    }

    void touch(int finger, bool down, float x, float y) override { front_->touch(finger, down, x, y); }
    void button(Button b, bool down) override { front_->button(b, down); }
    void motion(const Motion& m) override { front_->motion(m); }
    void sticks(float lx, float ly, float rx, float ry) override { const float s[4] = {lx, ly, rx, ry}; front_->sticks(s); }

    // In the lists the stick does what the cross does.
    void stick(float, float y, float) override {
        if (front_->screen() == Front::Play) return;
        static const Button dirs[2] = {Button::Up, Button::Down};
        const bool on[2] = {y < -0.55f, y > 0.55f}, off[2] = {y > -0.35f, y < 0.35f};
        for (int i = 0; i < 2; ++i) {
            if (!stick_[i] && on[i]) { stick_[i] = true; front_->button(dirs[i], true); }
            else if (stick_[i] && off[i]) { stick_[i] = false; front_->button(dirs[i], false); }
        }
    }

    bool textWanted(TextRequest& r) override { const bool a = asked_; asked_ = false; if (a) r = request_; return a; }
    void entered(const std::string& text, bool ok) override {
        time_ = netTime_ = -1;
        const uint32_t ip = ok ? number(text) : 0;
        if (!ip) return;
        address_ = text;
        save();
        targets();
        front_->address(ip);
    }

    void resized(System& s) override { system_ = s; targets(); }
    void wake() override { time_ = netTime_ = -1; front_->wake(); }
    bool playing() const override { return link_.state() != Link::Idle; }
    bool asksAddress() const override { return front_->screen() == Front::Begin || front_->screen() == Front::Search || front_->screen() == Front::List; }
    bool quitting() const override { return quit_; }
    void leave() override { link_.disconnect(); }

private:
    // Device
    void askAddress() override { request_ = {polish_ ? "Adres IP PS4" : "IP address of the PS4", address_, 15, true}; asked_ = true; }
    void quit() override { if (!system_.phone) quit_ = true; }
    void joined(uint32_t ip) override { if (address_ != address(ip)) { address_ = address(ip); save(); } }

    static std::string address(uint32_t ip) { return erica::address(ip); }
    // Seconds since the last call, added up: a pause of the program is no time.
    static double step(double& last, double now) { const double d = last < 0 ? 0 : std::clamp(now - last, 0.0, 0.25); last = now; return d; }

    void targets() {
        if (system_.phone) finder_.sweep(system_.ip, system_.mask);
        else if (system_.ip) finder_.addTarget(system_.ip | ~system_.mask);
        finder_.addTarget(number(address_));
    }

    void save() { writeFile(system_.saves + "settings.json", Json::object().set("address", address_).dump()); }

    void note(const std::string& s) {
        if (!log_ || lines_ > 5000) return;
        ++lines_;
        fprintf(log_, "%.2f %s\n", clock_, s.c_str());
        fflush(log_);
    }

    void help() {
        const bool deck = system_.device == "Steam Deck", pl = polish_;
        const char *a = system_.nintendo ? "A" : deck ? "A" : "X", *b = system_.nintendo || deck ? "B" : "O";
        const char *menu = deck ? "MENU" : system_.nintendo ? "+" : "START", *view = deck ? "VIEW" : system_.nintendo ? "-" : "SELECT";
        std::vector<std::pair<std::string, std::string>> rows;
        switch (front_->screen()) {
            case Front::Logos: return;
            case Front::Begin: rows = {{a, pl ? "dalej" : "continue"}, {view, pl ? "adres PS4" : "PS4 address"}, {b, pl ? "koniec" : "quit"}}; break;
            case Front::List: rows = {{a, pl ? "wybór" : "select"}, {view, pl ? "adres PS4" : "PS4 address"}, {b, pl ? "koniec" : "quit"}}; break;
            case Front::Search: rows = {{view, pl ? "adres PS4" : "PS4 address"}, {b, pl ? "koniec" : "quit"}}; break;
            case Front::Join: rows = {{b, pl ? "powrót" : "back"}}; break;
            case Front::Play:
                rows = {{pl ? "lewa gałka" : "left stick", pl ? "palec" : "finger"}, {a, pl ? "dotyk" : "touch"}, {pl ? "prawa gałka" : "right stick", pl ? "przesunięcie" : "swipe"},
                        {b, pl ? "wyjście" : "exit"}, {menu, pl ? "pauza" : "pause"}};
                break;
        }
        float size = (float)std::min(system_.width, system_.height) * 0.028f, all = 2;
        for (auto& r : rows) all += (painter_.measure(more_, size, r.first).x + painter_.measure(more_, size, r.second).x) / size + 1.85f;
        size = std::min(size, (float)system_.width / all);      // held upright there is less room
        float x = size;
        const float y = (float)system_.height - size * 1.7f;
        for (auto& r : rows) for (int part = 0; part < 2; ++part) {
            const std::string& s = part ? r.second : r.first;
            painter_.text(more_, size, s, {}, {x, y, 9999, size * 2}, part ? 0xFFA0A0A0 : 0xFFE0E0E0, Align::Left, false);
            x += painter_.measure(more_, size, s).x + size * (part ? 1.4f : 0.45f);
        }
    }

    System system_;
    Painter painter_;
    std::unique_ptr<kip::IUdp> search_;
    kip::Discovery finder_;
    std::unique_ptr<ITcp> tcp_;
    Link link_;
    std::unique_ptr<Front> front_;
    std::vector<std::string> waiting_;
    FILE* log_ = nullptr;
    int lines_ = 0, more_ = 0, seen_ = -1;
    double time_ = -1, netTime_ = -1, clock_ = 0, net_ = 0;
    std::string address_;
    bool polish_ = false, asked_ = false, quit_ = false, stick_[2] = {};
    TextRequest request_;
};

} // namespace erica

namespace playlink {

std::unique_ptr<Program> createProgram(const Machine& m) { return std::make_unique<erica::App>(m); }
std::vector<std::pair<std::string, std::string>> soundFiles(const System&) { return {}; }

std::vector<std::string> languages(const System& s) {
    return jsonKeys(s.data + "texts.json");
}

} // namespace playlink
