// Planet of the Apes: Last Frontier as a program for the platforms: settings, network, keyboard, help for the buttons.
#include "front.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace playlink { const About kAbout{"planet-of-the-apes", "Planet of the Apes: Last Frontier", false}; }

namespace apes {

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
        : system_(m.system), painter_(m.gpu, m.system.data + "img/", m.system.pictureMemory), stage_(painter_), search_(m.socket()), finder_(*search_),
          tcp_(createTcp()), link_(*tcp_) {
        log_ = fopen((system_.saves + "log.txt").c_str(), "wb");
        if (!log_ && writeFile(system_.saves + "log.txt", "")) log_ = fopen((system_.saves + "log.txt").c_str(), "wb");
        note(std::string("Planet of the Apes, ") + system_.device);

        const Json texts = load(system_.data + "texts.json"), sprites = load(system_.data + "sprites.json"), screens = load(system_.data + "screens.json");
        std::string l = system_.language.substr(0, 2);
        for (char& c : l) c = (char)std::tolower((unsigned char)c);
        if (texts[l.c_str()].type() != Json::Object) l = "en";
        Texts words;
        for (auto& t : texts[l.c_str()].members()) words[t.first] = t.second.asString();
        polish_ = l == "pl";
        stage_.read(sprites);
        const std::string f = system_.data + "font/";
        more_ = painter_.font(f + "more.ttf");
        for (int i = 0; i < 2; ++i) stage_.fonts.push_back(painter_.font(f + std::to_string(i) + ".otf", more_));
        for (auto& s : sprites.members()) if (s.first.find('-') == std::string::npos) waiting_.push_back(s.second.items()[0].asString());

        const Json s = load(system_.saves + "settings.json");
        link_.deviceId = s["id"].asString();
        address_ = s["address"].asString();
        if (link_.deviceId.empty()) {
            uint8_t r[16] = {};
            if (system_.random) system_.random(r, sizeof r);
            for (uint8_t b : r) { char hex[3]; snprintf(hex, sizeof hex, "%02x", b); link_.deviceId += hex; }
        }
        link_.deviceModel = system_.device;
        link_.language = l;
        link_.log = [this](const std::string& t) { note(t); };
        targets();
        front_ = std::make_unique<Front>(stage_, link_, finder_, *this, screens, std::move(words), polish_);
        save();
    }
    ~App() override { if (log_) fclose(log_); }

    void network(double now) override { front_->network(step(netTime_, now)); }

    void update(double now) override {
        const float dt = step(time_, now);
        network(now);
        if (!waiting_.empty() && !painter_.loading()) { painter_.preload(waiting_.back()); waiting_.pop_back(); }
        front_->tick(clock_ += dt, dt, (float)system_.width, (float)system_.height);
        std::string seen;
        for (auto& s : front_->wanted()) seen += " " + s;
        if (seen != seen_) note("screens" + (seen_ = seen));
    }

    void draw() override {
        painter_.begin(system_.width, system_.height);
        front_->draw();
        if (front_->padUsed && !system_.phone) help();
        painter_.end();
    }

    void touch(int finger, bool down, float x, float y) override { front_->touch(finger, down, x, y); }
    void button(Button b, bool down) override { front_->button(b, down); }

    // The stick does what the cross does.
    void stick(float x, float y, float) override {
        static const Button dirs[4] = {Button::Left, Button::Right, Button::Up, Button::Down};
        const bool on[4] = {x < -0.55f, x > 0.55f, y < -0.55f, y > 0.55f}, off[4] = {x > -0.35f, x < 0.35f, y > -0.35f, y < 0.35f};
        for (int i = 0; i < 4; ++i) {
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
    bool playing() const override { return link_.state() != Link::Disconnected; }
    bool quitting() const override { return quit_; }
    void leave() override { link_.disconnect(); }

private:
    // Device
    void vibrate(int ms) override { if (system_.vibrate) system_.vibrate(ms); }
    bool wifi() const override { return system_.ip != 0; }
    void askAddress() override { request_ = {polish_ ? "Adres IP PS4" : "IP address of the PS4", address_, 15, true}; asked_ = true; }
    void quit() override { if (!system_.phone) quit_ = true; }
    void joined(uint32_t ip) override { if (address_ != address(ip)) { address_ = address(ip); save(); } }

    // Seconds since the last call, added up: a pause of the program is no time.
    static double step(double& last, double now) { const double d = last < 0 ? 0 : std::clamp(now - last, 0.0, 0.25); last = now; return d; }

    void targets() {
        if (system_.phone) finder_.sweep(system_.ip, system_.mask);
        else if (system_.ip) finder_.addTarget(system_.ip | ~system_.mask);
        finder_.addTarget(number(address_));
    }

    void save() { writeFile(system_.saves + "settings.json", Json::object().set("id", link_.deviceId).set("address", address_).dump()); }

    void note(const std::string& s) {
        if (!log_ || lines_ > 5000) return;
        ++lines_;
        fprintf(log_, "%.2f %s\n", time_ < 0 ? 0 : clock_, s.c_str());
        fflush(log_);
    }

    void help() {
        if (front_->moving()) return;
        const bool deck = system_.device == "Steam Deck";
        const char *a = system_.nintendo ? "A" : "X", *b = system_.nintendo ? "B" : "O";
        const char *menu = deck ? "MENU" : system_.nintendo ? "+" : "START", *view = deck ? "VIEW" : system_.nintendo ? "-" : "SELECT";
        std::vector<std::pair<std::string, std::string>> rows;
        auto row = [&](const std::string& k, const char* pl, const char* en) { rows.push_back({k, polish_ ? pl : en}); };
        if (front_->visible("ConnectionLostScreen")) { row(a, "wybór", "select"); }
        else if (front_->visible("TwoButtonScreen")) { row("L / \xE2\x86\x90", "lewa odpowiedź", "left answer"); row("R / \xE2\x86\x92", "prawa odpowiedź", "right answer"); row(menu, "menu", "menu"); }
        else if (front_->visible("OneButtonScreen")) { row(a, "akcja", "action"); row(menu, "menu", "menu"); }
        else if (front_->visible("VirtualControllerScreen")) { row(a, "krzyżyk", "cross"); row(b, "kółko", "circle"); row("L", "postacie", "characters"); }
        else if (front_->visible("CaeserLogoScreen")) row(menu, "menu", "menu");
        else if (front_->visible("BioCharacter")) { row("\xE2\x86\x90 \xE2\x86\x92", "inna postać", "other character"); row(b, "powrót", "back"); }
        else if (front_->visible("PleaseWaitScreen") || front_->visible("ImaginariumScreen") || front_->visible("ImaginatiScreen") || front_->wanted().empty()) return;
        else {
            row(a, "wybór", "select");
            row(b, front_->visible("JoinScreen") && !front_->visible("ConsoleListScreen") ? "koniec" : "powrót", front_->visible("JoinScreen") && !front_->visible("ConsoleListScreen") ? "quit" : "back");
            if (front_->visible("JoinScreen")) row(view, "adres PS4", "PS4 address");
        }
        const float size = (float)system_.height * 0.028f;
        float x = size, y = (float)system_.height - size * 1.7f;
        for (auto& r : rows) {
            for (int part = 0; part < 2; ++part) {
                const std::string& s = part ? r.second : r.first;
                painter_.text(more_, size, s, {}, {x + size * 0.06f, y + size * 0.06f, 9999, size * 2}, 0xC0000000, Align::Left, false);
                painter_.text(more_, size, s, {}, {x, y, 9999, size * 2}, part ? 0xFFC0C0C0 : 0xFFFFFFFF, Align::Left, false);
                x += painter_.measure(more_, size, s).x + size * (part ? 1.6f : 0.45f);
            }
        }
    }

    System system_;
    Painter painter_;
    ugui::Stage stage_;
    std::unique_ptr<kip::IUdp> search_;
    kip::Discovery finder_;
    std::unique_ptr<ITcp> tcp_;
    Link link_;
    std::unique_ptr<Front> front_;
    std::vector<std::string> waiting_;
    FILE* log_ = nullptr;
    int lines_ = 0, more_ = 0;
    double time_ = -1, netTime_ = -1, clock_ = 0;
    std::string address_, seen_;
    bool polish_ = false, asked_ = false, quit_ = false, stick_[4] = {};
    TextRequest request_;
};

} // namespace apes

namespace playlink {

std::unique_ptr<Program> createProgram(const Machine& m) { return std::make_unique<apes::App>(m); }
std::vector<std::pair<std::string, std::string>> soundFiles(const System&) { return {}; }

std::vector<std::string> languages(const System& s) {
    return jsonKeys(s.data + "texts.json");
}

} // namespace playlink
