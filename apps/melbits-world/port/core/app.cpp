// Melbits World as a program for the platforms: settings, network, camera, keyboard, help for the buttons.
#include "client.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace playlink { const About kAbout{"melbits-world", "Melbits World", true, true, true}; }

namespace melbits {

using namespace playlink;

uint32_t ipOf(const std::string& s);

static Json load(const std::string& path) {
    std::vector<uint8_t> b;
    return readFile(path, b) ? Json::parse((const char*)b.data(), b.size()) : Json();
}

// One of the languages of the game that comes nearest to that of the device.
static std::string choose(const std::string& folder, std::string l) {
    static const char* all[] = {"en", "en-us", "fr", "fr-ca", "it", "de", "es", "es-es", "pt", "pt-br", "ca", "pl"};
    (void)folder;
    for (char& c : l) c = c == '_' ? '-' : (char)std::tolower((unsigned char)c);
    l = l.substr(0, l.find('.'));
    for (const char* a : all) if (l == a) return a;
    const std::string two = l.substr(0, 2);
    if (two == "es" && l != "es") return "es";              // of America
    for (const char* a : all) if (two == a) return a;
    return "en";
}

class App : public Program, public Device {
public:
    explicit App(const Machine& m)
        : system_(m.system), painter_(m.gpu, m.system.data + "img/", m.system.pictureMemory), stage_(painter_), search_(m.socket()), finder_(*search_),
          game_(m.socket()), unet_(*game_), link_(unet_, finder_) {
        log_ = fopen((system_.saves + "log.txt").c_str(), "wb");
        if (!log_ && writeFile(system_.saves + "log.txt", "")) log_ = fopen((system_.saves + "log.txt").c_str(), "wb");
        note(std::string("Melbits World, ") + system_.device);

        const Json sprites = load(system_.data + "sprites.json");
        polish_ = system_.language.substr(0, 2) == "pl";
        Texts words;
        const Json text = load(system_.data + "text/" + choose(system_.data, system_.language) + ".json");
        for (auto& t : text.members()) words[t.first] = t.second.asString();
        stage_.read(sprites);
        const std::string f = system_.data + "font/";
        more_ = painter_.font(f + "more.ttf");
        for (int i = 0; i < 5; ++i) stage_.fonts.push_back(painter_.font(f + std::to_string(i) + ".ttf", more_));
        for (auto& s : sprites.members()) if (s.second.items().size()) waiting_.push_back(s.second.items()[0].asString());
        std::sort(waiting_.begin(), waiting_.end());
        waiting_.erase(std::unique(waiting_.begin(), waiting_.end()), waiting_.end());
        models_.read(system_.data);

        const Json s = load(system_.saves + "settings.json");
        if (!s["address"].asString().empty()) settings_.address = s["address"].asString();
        settings_.guid = s["guid"].asString();
        settings_.name = s["name"].asString();
        settings_.last = ipOf(s["last"].asString());
        settings_.taught = s["taught"].asInt() != 0;
        settings_.byHand = s["byHand"].asInt() != 0;
        if (settings_.guid.empty()) {
            uint8_t r[16] = {};
            random(r, sizeof r);
            for (uint8_t b : r) { char h[4]; snprintf(h, sizeof h, "%02x", b); settings_.guid += h; }
        }
        link_.last = settings_.last;
        link_.log = [this](const std::string& t) { note(t); };
        link_.wifi = [this] { return wifi(); };
        unet_.random = [this](void* to, size_t n) { random((uint8_t*)to, n); };
        targets();
        kit_ = std::make_unique<Kit>(stage_, m.sound, *this, load(system_.data + "screens.json"), load(system_.data + "sounds.json"), std::move(words));
        world_ = std::make_unique<World>(World{*kit_, link_, settings_, models_});
        world_->id = hashOf(settings_.guid);
        kit_->pad = !system_.phone;
        frame();
        client_ = std::make_unique<Client>(*world_);
        remember();
    }
    ~App() override { client_.reset(); if (log_) fclose(log_); }

    void network(double now) override { link_.tick(network_ += step(netTime_, now)); }

    void update(double now) override {
        const float dt = (float)step(time_, now);
        clock_ += dt;
        network(now);
        if (!waiting_.empty() && !painter_.loading()) { painter_.preload(waiting_.back()); waiting_.pop_back(); }
        frame();
        Link::Event e;
        while (link_.next(e)) {
            if (e.type == Link::Event::Opened) joined(link_.address());
            client_->heard(e);
        }
        client_->tick(dt);
        kit_->tick(dt);
        if (client_->screen() != seen_) note("shown: " + std::to_string(seen_ = client_->screen()));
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
        static const Button round[4] = {Button::Up, Button::Right, Button::Down, Button::Left};
        for (int i = 0; i < 4 && lying(); ++i) if (b == round[i]) { b = round[(i + (system_.turned == 1 ? 3 : 1)) % 4]; break; }
        if (!client_->button(b, down) && down && b == Button::Back && client_->place() == Client::Start && !system_.phone) quit_ = true;
    }

    void sticks(float lx, float ly, float rx, float ry) override {
        if (std::fabs(lx) + std::fabs(ly) + std::fabs(rx) + std::fabs(ry) > 0.5f) kit_->pad = true;
        const auto lay = [this](float& x, float& y) { const float o = x; if (system_.turned == 1) { x = y; y = -o; } else { x = -y; y = o; } };
        if (lying()) { lay(lx, ly); lay(rx, ry); }
        client_->sticks(lx, ly, rx, ry);
    }

    // In the menus the left stick does what the cross does.
    void stick(float x, float y, float) override {
        static const Button dirs[4] = {Button::Left, Button::Right, Button::Up, Button::Down};
        const bool free = client_->place() != Client::Game && client_->place() != Client::Virus && client_->place() != Client::Choice;
        const bool on[4] = {x < -0.55f, x > 0.55f, y < -0.55f, y > 0.55f}, off[4] = {x > -0.35f, x < 0.35f, y > -0.35f, y < 0.35f};
        for (int i = 0; i < 4; ++i) {
            if (!stick_[i] && on[i] && free) { stick_[i] = true; button(dirs[i], true); }
            else if (stick_[i] && off[i]) { stick_[i] = false; if (free) button(dirs[i], false); }
        }
    }

    void motion(const Motion& m) override { moves_ = true; client_->motion(m); }

    bool textWanted(TextRequest& r) override { const bool a = asked_; asked_ = false; if (a) r = request_; return a; }
    void entered(const std::string& text, bool ok) override {
        time_ = netTime_ = -1;
        auto f = std::move(answer_);
        answer_ = nullptr;
        if (f) f(text, ok);
    }

    void resized(System& s) override { system_ = s; targets(); }
    void wake() override { time_ = netTime_ = -1; client_->wake(); }
    bool playing() const override { return link_.stage() != Link::Off; }
    bool asksAddress() const override { return client_->place() == Client::Start && !client_->lobby().first(); }
    bool quitting() const override { return quit_; }
    void leave() override { link_.disconnect(); }

private:
    // --- Device
    void vibrate(int ms) override { if (system_.vibrate) system_.vibrate(ms); }
    bool wifi() const override { return system_.ip != 0; }
    void ask(const TextRequest& r, std::function<void(const std::string&, bool)> then) override { request_ = r; answer_ = std::move(then); asked_ = true; }
    void joined(uint32_t ip) override { settings_.last = link_.last = ip; settings_.address = address(ip); remember(); }
    void remember() override {
        Json j = Json::object();
        j.set("guid", settings_.guid).set("name", settings_.name).set("address", settings_.address).set("last", settings_.last ? address(settings_.last) : std::string())
            .set("taught", settings_.taught ? 1 : 0).set("byHand", settings_.byHand ? 1 : 0);
        writeFile(system_.saves + "settings.json", j.dump());
        finder_.target(ipOf(settings_.address));
    }
    playlink::Camera* camera() override { return system_.camera; }
    bool phone() const override { return system_.phone; }
    int turned() const override { return system_.turned; }
    bool lying() const { return system_.turned && kit_->lies(); }           // an upright console that the picture has laid down again
    bool moves() const override { return moves_; }
    void note(const std::string& s) override {
        if (!log_ || lines_ > 5000) return;
        ++lines_;
        fprintf(log_, "%.2f %s\n", clock_, s.c_str());
        fflush(log_);
    }

    static std::string address(uint32_t ip) { char b[20]; snprintf(b, sizeof b, "%u.%u.%u.%u", ip >> 24, ip >> 16 & 255, ip >> 8 & 255, ip & 255); return b; }

    void frame() { kit_->frame((float)system_.width, (float)system_.height, system_.safeTop, system_.safeBottom, system_.phone, system_.turned); }

    void random(uint8_t* to, size_t n) { if (system_.random) system_.random(to, n); }

    // Seconds since the last call: a pause of the program is no time.
    static double step(double& last, double now) { const double d = last < 0 ? 0 : std::clamp(now - last, 0.0, 0.25); last = now; return d; }

    void targets() {
        if (system_.phone) finder_.sweep(system_.ip, system_.mask);
        else if (system_.ip) finder_.target(system_.ip | ~system_.mask);
        finder_.target(ipOf(settings_.address));
    }

    void help() {
        const bool deck = system_.device == "Steam Deck", nin = system_.nintendo;
        const char *a = nin ? "A" : deck ? "A" : "X", *b = nin ? "B" : deck ? "B" : "O", *y = nin ? "X" : deck ? "Y" : "\xE2\x96\xA1";
        const char *menu = deck ? "MENU" : nin ? "+" : "START", *view = deck ? "VIEW" : nin ? "-" : "SELECT";
        std::vector<std::pair<std::string, std::string>> rows;
        auto row = [&](const std::string& k, const char* pl, const char* en) { rows.push_back({k, polish_ ? pl : en}); };
        const Client::Place p = client_->place();
        switch (p) {
            case Client::Start: row(a, "wybór", "select"); row(b, "koniec", "quit"); row(view, "adres PS4", "PS4 address"); break;
            case Client::Tuto: row("L R", "strony", "pages"); row(b, "wstecz", "back"); break;
            case Client::Choice: row(a, "wybór", "select"); row("L R", "inny Melbit", "other Melbit"); row(y, "taniec", "dance"); break;
            case Client::Wardrobe: row(a, "załóż", "wear"); row("L R", "dział", "section"); row(polish_ ? "PRAWA GAŁKA" : "RIGHT STICK", "obrót", "turn"); row(y, "taniec", "dance"); row(b, "gotowe", "done"); break;
            case Client::Won: row(a, "dalej", "next"); row(y, "taniec", "dance"); break;
            case Client::Virus: row(a, "uderz / wytrzyj", "hit / wipe"); row(polish_ ? "GAŁKA" : "STICK", "ruch", "move"); break;
            case Client::Game:
                if (client_->controls().two()) return;      // the picture takes the whole screen
                row(y, "szybciej", "faster");
                row(polish_ ? "GÓRA" : "UP", "co steruję", "what is mine");
                if (moves_ && (client_->controls().kind(0) == Control::Gyro || client_->controls().kind(0) == Control::GyroToo)) row(view, "ruch / gałka", "motion / stick");
                row(menu, "pauza", "pause");
                break;
            default: row(a, "wybór", "select"); row(b, "powrót", "back"); row(menu, "ustawienia", "settings");
        }
        // Beside the picture, where the screen is wider than it.
        const float size = (float)system_.height * 0.028f, right = kit_->middle().x + kit_->middle().w + size;
        float top = (float)system_.height - size * 1.7f * (float)rows.size() - size * 0.5f;
        if ((float)system_.width - right < size * 9) return;
        for (auto& r : rows) {
            float x = right;
            for (int part = 0; part < 2; ++part) {
                const std::string& s = part ? r.second : r.first;
                painter_.text(more_, size, s, {}, {x + size * 0.06f, top + size * 0.06f, 9999, size * 2}, 0xC0000000, Align::Left, false);
                painter_.text(more_, size, s, {}, {x, top, 9999, size * 2}, part ? 0xFFC0C0C0 : 0xFFFFFFFF, Align::Left, false);
                x += painter_.measure(more_, size, s).x + size * 0.45f;
            }
            top += size * 1.7f;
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
    Models models_;
    std::unique_ptr<Kit> kit_;
    std::unique_ptr<World> world_;
    std::unique_ptr<Client> client_;
    std::vector<std::string> waiting_;
    FILE* log_ = nullptr;
    int lines_ = 0, more_ = 0, seen_ = -1;
    double time_ = -1, netTime_ = -1, clock_ = 0, network_ = 0;
    bool polish_ = false, asked_ = false, quit_ = false, moves_ = false, stick_[4] = {};
    TextRequest request_;
    std::function<void(const std::string&, bool)> answer_;
};

} // namespace melbits

namespace playlink {

std::unique_ptr<Program> createProgram(const Machine& m) { return std::make_unique<melbits::App>(m); }

std::vector<std::pair<std::string, std::string>> soundFiles(const System& s) {
    std::vector<std::pair<std::string, std::string>> all;
    std::vector<uint8_t> b;
    if (!readFile(s.data + "sounds.json", b)) return all;
    const kip::Json list = kip::Json::parse((const char*)b.data(), b.size());
    for (auto& i : list.members()) all.push_back({i.second.asString(), s.data + "snd/" + i.second.asString()});
    return all;
}

std::vector<std::string> languages(const System& s) {
    std::vector<std::string> all;
    for (const char* l : {"en", "en-us", "pl", "fr", "fr-ca", "it", "de", "es", "es-es", "pt", "pt-br", "ca"}) {
        FILE* f = fopen((s.data + "text/" + l + ".json").c_str(), "rb");
        if (f) { fclose(f); all.push_back(l); }
    }
    return all;
}

} // namespace playlink
