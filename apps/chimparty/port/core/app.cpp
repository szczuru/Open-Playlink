// Chimparty as a program for the platforms: settings, network, camera, keyboard, help for the buttons.
#include "client.hpp"
#include "../../../../shared/core/program.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace playlink { const About kAbout{"chimparty", "Chimparty", true, false, true, true}; }

namespace chimparty {

using namespace playlink;

static Json load(const std::string& path) {
    std::vector<uint8_t> b;
    return readFile(path, b) ? Json::parse((const char*)b.data(), b.size()) : Json();
}

// One of the languages of the game that comes nearest to that of the device.
static std::string choose(const Json& looks, std::string l) {
    for (char& c : l) c = c == '_' ? '-' : (char)std::tolower((unsigned char)c);
    l = l.substr(0, l.find('.'));
    const std::string two = l.substr(0, 2);
    if (two == "ar") return "en-gb";                    // its letters would have to be joined, from right to left
    if (looks[l.c_str()].items().size()) return l;
    if (two == "en") return "en-gb";
    if (two == "nb" || two == "nn") return "no-no";
    for (const std::string& r : {two + "-" + two}) if (looks[r.c_str()].items().size()) return r;
    for (auto& m : looks.members()) if (m.first.substr(0, 2) == two) return m.first;
    return "en-gb";
}

class App : public Program, public Device {
public:
    explicit App(const Machine& m)
        : system_(m.system), painter_(m.gpu, m.system.data + "img/", m.system.pictureMemory), stage_(painter_), search_(m.socket()), finder_(*search_),
          game_(m.socket()), unet_(*game_), link_(unet_) {
        log_ = fopen((system_.saves + "log.txt").c_str(), "wb");
        if (!log_ && writeFile(system_.saves + "log.txt", "")) log_ = fopen((system_.saves + "log.txt").c_str(), "wb");
        note(std::string("Chimparty, ") + system_.device);

        const Json sprites = load(system_.data + "sprites.json"), looks = load(system_.data + "fonts.json");
        language_ = choose(looks, system_.language);
        polish_ = language_ == "pl-pl";
        Texts words;
        const Json text = load(system_.data + "text/" + language_ + ".json");
        for (auto& t : text.members()) words[t.first] = t.second.asString();
        stage_.read(sprites);
        const std::string f = system_.data + "font/";
        more_ = painter_.font(f + "more.ttf");
        for (auto& style : looks[language_.c_str()].items()) {
            const auto& v = style.items();
            const float thicker = v.size() > 1 ? v[1].asFloat() : 0;
            stage_.fonts.push_back(painter_.distanceFont(f + std::to_string(v.empty() ? 0 : v[0].asInt()) + ".sdf", more_, thicker));
            ugui::Stage::Shade s;
            if (v.size() > 2) s.face = hex(v[2]);
            if (v.size() > 7) {
                s.font = painter_.distanceFont(f + std::to_string(v[0].asInt()) + ".sdf", more_, thicker + v[6].asFloat(), v[7].asFloat());
                s.colour = hex(v[3]);
                s.x = v[4].asFloat();
                s.y = v[5].asFloat();
            }
            stage_.shades.push_back(s);
        }
        for (auto& s : sprites.members()) if (s.second.items().size()) waiting_.push_back(s.second.items()[0].asString());
        std::sort(waiting_.begin(), waiting_.end());
        waiting_.erase(std::unique(waiting_.begin(), waiting_.end()), waiting_.end());

        const Json s = load(system_.saves + "settings.json");
        if (!s["address"].asString().empty()) settings_.address = s["address"].asString();
        settings_.guid = s["guid"].asString();
        settings_.opened = s["opened"].asInt() != 0;
        settings_.stars = std::max(0, s["stars"].asInt());
        settings_.starsAfter = std::max(0, s["starsAfter"].asInt());
        const std::pair<const char*, std::vector<int>*> lists[] = {{"unlocked", &settings_.unlocked}, {"wrapped", &settings_.wrapped}, {"untried", &settings_.untried}, {"equipped", &settings_.equipped}};
        for (auto& l : lists) if (s[l.first].type() == Json::Array) { l.second->clear(); for (auto& i : s[l.first].items()) l.second->push_back(i.asInt()); }
        if (settings_.guid.empty()) {
            uint8_t r[16] = {};
            random(r, sizeof r);
            for (int i = 0; i < 16; ++i) { char h[4]; snprintf(h, sizeof h, "%s%02x", i == 4 || i == 6 || i == 8 || i == 10 ? "-" : "", r[i]); settings_.guid += h; }
        }
        link_.guid = settings_.guid;
        link_.log = [this](const std::string& t) { note(t); };
        unet_.random = [this](void* to, size_t n) { random((uint8_t*)to, n); };
        targets();
        const Json sounds = load(system_.data + "sounds.json");
        kit_ = std::make_unique<Kit>(stage_, m.sound, *this, system_.data, load(system_.data + "screens.json"), sounds, std::move(words), language_);
        world_ = std::make_unique<World>(World{*kit_, link_, settings_});
        kit_->pad = !system_.phone;
        frame();
        client_ = std::make_unique<Client>(*world_, finder_);
        remember();
    }
    ~App() override { client_.reset(); if (log_) fclose(log_); }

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
        while (link_.next(e)) heard(e);
        client_->tick(dt);
        kit_->tick(dt, {&client_->area});
        const std::string now2 = client_->lobby().seen() ? "lobby " + std::to_string(client_->lobby().panel()) : std::to_string(client_->shown());
        if (now2 != seen_) note("shown: " + (seen_ = now2));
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
        switch (b) {
            case Button::Accept: case Button::LeftShoulder: case Button::RightShoulder: client_->accept(down); return;
            case Button::Back: if (!client_->back(down) && down && client_->start() && !system_.phone) quit(); return;
            default: break;
        }
        if (!down) return;
        const int dx = b == Button::Left ? -1 : b == Button::Right ? 1 : 0, dy = b == Button::Up ? -1 : b == Button::Down ? 1 : 0;
        if (dx || dy) { if (!client_->big()) kit_->step(dx, dy); return; }
        if (b == Button::Menu) client_->menu();
        if (b == Button::View || b == Button::Address) if (client_->lobby().seen()) client_->lobby().type();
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
    void wake() override { time_ = netTime_ = -1; kit_->letGo(); client_->lobby().wake(); link_.slept(); }
    bool playing() const override { return link_.stage() != Link::Off; }
    bool asksAddress() const override { return client_->lobby().typing(); }
    bool quitting() const override { return quit_; }
    void leave() override { link_.disconnect(); }

private:
    // --- Device
    void vibrate(int ms) override { if (system_.vibrate) system_.vibrate(ms); }
    bool wifi() const override { return system_.ip != 0; }
    void ask(const TextRequest& r, std::function<void(const std::string&)> then) override { request_ = r; answer_ = std::move(then); asked_ = true; }
    void quit() override { if (!system_.phone) quit_ = true; }
    void joined(uint32_t ip) override { settings_.address = address(ip); remember(); }
    void remember() override {
        Json j = Json::object();
        const auto list = [](const std::vector<int>& v) { Json a = Json::array(); for (int i : v) a.push((double)i); return a; };
        j.set("guid", settings_.guid).set("address", settings_.address).set("opened", settings_.opened ? 1 : 0).set("stars", settings_.stars).set("starsAfter", settings_.starsAfter)
            .set("unlocked", list(settings_.unlocked)).set("wrapped", list(settings_.wrapped)).set("untried", list(settings_.untried)).set("equipped", list(settings_.equipped));
        writeFile(system_.saves + "settings.json", j.dump());
        finder_.addTarget(number(settings_.address));
    }
    kip::Camera* camera() override { return system_.camera; }
    bool phone() const override { return system_.phone; }
    void note(const std::string& s) override {
        if (!log_ || lines_ > 5000) return;
        ++lines_;
        fprintf(log_, "%.2f %s\n", clock_, s.c_str());
        fflush(log_);
    }

    void heard(const Link::Event& e) {
        switch (e.type) {
            case Link::Event::Opened: joined(link_.address()); break;
            case Link::Event::Closed: client_->closed(); break;
            case Link::Event::Player: client_->opened(link_.own() && link_.own()->again); client_->changed(); break;
            case Link::Event::Changed: client_->changed(); break;
            case Link::Event::Vibrate: client_->vibrate(e.pattern, e.number); break;
            case Link::Event::Stars: client_->stars(e.number); break;
        }
    }

    void frame() { kit_->frame((float)system_.width, (float)system_.height, system_.safeTop, system_.safeBottom, system_.phone); }

    static ugui::Colour hex(const Json& j) {
        const unsigned long v = std::strtoul(j.asString().c_str(), nullptr, 16);
        return {(float)(v >> 24 & 255) / 255, (float)(v >> 16 & 255) / 255, (float)(v >> 8 & 255) / 255, (float)(v & 255) / 255};
    }

    void random(uint8_t* to, size_t n) { if (system_.random) system_.random(to, n); }

    // Seconds since the last call: a pause of the program is no time.
    static double step(double& last, double now) { const double d = last < 0 ? 0 : std::clamp(now - last, 0.0, 0.25); last = now; return d; }

    void targets() {
        if (system_.phone) finder_.sweep(system_.ip, system_.mask);
        else if (system_.ip) finder_.addTarget(system_.ip | ~system_.mask);
        finder_.addTarget(number(settings_.address));
    }

    void help() {
        const bool deck = system_.device == "Steam Deck";
        const char *a = system_.nintendo ? "A" : "X", *b = system_.nintendo ? "B" : "O";
        const char *menu = deck ? "MENU" : system_.nintendo ? "+" : "START", *view = deck ? "VIEW" : system_.nintendo ? "-" : "SELECT";
        std::vector<std::pair<std::string, std::string>> rows;
        auto row = [&](const std::string& k, const char* pl, const char* en) { rows.push_back({k, polish_ ? pl : en}); };
        row(a, client_->big() ? "przycisk" : "wybór", client_->big() ? "button" : "select");
        if (client_->lobby().seen()) {
            row(b, client_->start() ? "koniec" : "powrót", client_->start() ? "quit" : "back");
            row(view, "adres PS4", "PS4 address");
        } else if (!client_->big()) row(b, "powrót", "back");
        row(menu, "ustawienia", "settings");
        // Beside the picture, where the screen is wider than it.
        const float size = (float)system_.height * 0.028f, right = kit_->safe().x + kit_->safe().w + size;
        float y = (float)system_.height - size * 1.7f * (float)rows.size() - size * 0.5f;
        if ((float)system_.width - right < size * 9) return;
        for (auto& r : rows) {
            float x = right;
            for (int part = 0; part < 2; ++part) {
                const std::string& s = part ? r.second : r.first;
                painter_.text(more_, size, s, {}, {x + size * 0.06f, y + size * 0.06f, 9999, size * 2}, 0xC0000000, Align::Left, false);
                painter_.text(more_, size, s, {}, {x, y, 9999, size * 2}, part ? 0xFFC0C0C0 : 0xFFFFFFFF, Align::Left, false);
                x += painter_.measure(more_, size, s).x + size * 0.45f;
            }
            y += size * 1.7f;
        }
    }

    System system_;
    Painter painter_;
    ugui::Stage stage_;
    std::unique_ptr<kip::IUdp> search_;
    kip::Discovery finder_;
    std::unique_ptr<kip::IUdp> game_;
    Unet unet_;
    Link link_;
    Settings settings_;
    std::unique_ptr<Kit> kit_;
    std::unique_ptr<World> world_;
    std::unique_ptr<Client> client_;
    std::vector<std::string> waiting_;
    FILE* log_ = nullptr;
    int lines_ = 0, more_ = 0;
    double time_ = -1, netTime_ = -1, clock_ = 0, network_ = 0;
    std::string seen_, language_;
    bool polish_ = false, asked_ = false, quit_ = false, stick_[4] = {};
    TextRequest request_;
    std::function<void(const std::string&)> answer_;
};

} // namespace chimparty

namespace playlink {

std::unique_ptr<Program> createProgram(const Machine& m) { return std::make_unique<chimparty::App>(m); }

std::vector<std::pair<std::string, std::string>> soundFiles(const System& s) {
    std::vector<std::pair<std::string, std::string>> all;
    std::vector<uint8_t> b;
    if (!readFile(s.data + "sounds.json", b)) return all;
    const kip::Json list = kip::Json::parse((const char*)b.data(), b.size());
    for (auto& i : list.members()) for (auto& f : i.second["files"].items()) all.push_back({f.asString(), s.data + "snd/" + f.asString() + ".wav"});
    return all;
}

std::vector<std::string> languages(const System& s) {
    std::vector<std::string> all = jsonKeys(s.data + "fonts.json");
    all.erase(std::remove_if(all.begin(), all.end(), [](const std::string& l) { return l.compare(0, 2, "ar") == 0; }), all.end());      // see choose()
    return all;
}

} // namespace playlink
