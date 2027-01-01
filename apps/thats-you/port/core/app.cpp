// That's You! as a program for the platforms: settings, network, camera, keyboard, help for the buttons.
#include "view.hpp"
#include "../../../../shared/core/program.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <sstream>

namespace playlink { const About kAbout{"thats-you", "That's You!", true, false, true, true}; }

namespace thatsyou {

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

// The languages of the game that come nearest to that of the device, the best one first.
static std::vector<std::string> languages(std::string l) {
    for (char& c : l) c = c == '_' ? '-' : (char)std::tolower((unsigned char)c);
    l = l.substr(0, l.find('.'));
    std::string two = l.substr(0, 2);
    if (two == "nb" || two == "nn") two = "no";
    if (two == "ar") return {"en"};                         // its letters would have to be joined, from right to left
    return {l, two, "en", "en-gb"};
}

class App : public Program, public Device {
public:
    explicit App(const Machine& m)
        : system_(m.system), painter_(m.gpu, m.system.data + "img/", m.system.pictureMemory), gui_(painter_), search_(m.socket()), finder_(*search_),
          sender_(m.socket()), receiver_(m.socket()), link_(*sender_, *receiver_) {
        log_ = fopen((system_.saves + "log.txt").c_str(), "wb");
        if (!log_ && writeFile(system_.saves + "log.txt", "")) log_ = fopen((system_.saves + "log.txt").c_str(), "wb");
        note("That's You!, " + system_.device);

        const Json screens = load(system_.data + "screens.json");
        View::Words words;
        std::string language = "en";
        for (const std::string& l : languages(system_.language)) {
            std::vector<uint8_t> b;
            if (!readFile(system_.data + "text/" + l + ".tsv", b)) continue;
            language = l;
            std::istringstream lines(std::string(b.begin(), b.end()));
            std::string line;
            while (std::getline(lines, line)) {
                const size_t t = line.find('\t');
                if (t == std::string::npos) continue;
                std::string s = line.substr(t + 1);
                while (!s.empty() && s.back() == '\r') s.pop_back();
                for (size_t i; (i = s.find("{n}")) != std::string::npos;) s.replace(i, 3, "\n");
                words[line.substr(0, t)] = s;
            }
            break;
        }
        polish_ = language == "pl";
        const std::string f = system_.data + "font/";
        more_ = painter_.font(f + "more.ttf");
        gui_.more = more_;
        for (int i = 0; i < 3; ++i) gui_.fonts.push_back(painter_.font(f + std::to_string(i) + ".ttf", more_));
        for (auto& b : screens["baselines"].items()) gui_.baselines.push_back(b.asFloat());
        gui_.read(screens, [words](const std::string& id) { auto i = words.find(id); return i == words.end() ? id : i->second; }, language.substr(0, 2));
        for (auto& p : screens["pictures"].members()) waiting_.push_back(p.first);

        const Json s = load(system_.saves + "settings.json");
        settings_.uid = s["uid"].asString();
        settings_.address = s["address"].asString();
        settings_.name = s["name"].asString();
        settings_.card = s["card"].asString();
        settings_.taught = s["taught"].asInt();
        settings_.muted = s["muted"].asInt() != 0;
        if (settings_.uid.empty()) {
            uint8_t r[16] = {};
            if (system_.random) system_.random(r, sizeof r);
            for (uint8_t b : r) { char h[4]; snprintf(h, sizeof h, "%02x", b); settings_.uid += h; }
        }
        DeviceInfo d;
        d.uid = settings_.uid;
        d.model = d.os = "Open PlayLink";
        d.culture = language;
        client_ = std::make_unique<Client>(link_, d);
        client_->note = [this](const std::string& t) { note(t); };
        // A camera only where there is one; elsewhere the player's own pictures.
        photos_ = std::make_unique<Photos>(painter_, m.gpu, system_.camera, system_.data, system_.saves, std::min(system_.width, system_.height) <= 544);
        view_ = std::make_unique<View>(gui_, painter_, m.gpu, m.sound, *client_, *photos_, finder_, *this, settings_, std::move(words), load(system_.data + "sounds.json"));
        view_->pad = !system_.phone;
        targets();
        finder_.start();
        remember();
    }
    ~App() override { view_.reset(); photos_.reset(); if (log_) fclose(log_); }

    void network(double now) override {
        const double t = network_ += step(netTime_, now);
        finder_.tick(t);
        client_->tick(t);
    }

    void update(double now) override {
        const float dt = (float)step(time_, now);
        clock_ += dt;
        network(now);
        if (!waiting_.empty() && !painter_.loading()) { painter_.preload(waiting_.back()); waiting_.pop_back(); }
        view_->zoom(zoom_, dt);
        view_->pointer(stickX_, stickY_, dt);
        view_->tick(dt);
    }

    void draw() override {
        painter_.begin(system_.width, system_.height);
        view_->draw((float)system_.width, (float)system_.height, system_.safeTop, system_.safeBottom);
        if (view_->pad && !system_.phone) help();
        painter_.end();
    }

    void touch(int finger, bool down, float x, float y) override {
        if (down) view_->pad = false;
        view_->touch(finger, down, x, y);
    }

    void button(playlink::Button b, bool down) override {
        view_->pad = true;
        if (b == playlink::Button::Accept) { view_->push(down); return; }
        if (!down) return;
        int dx = b == playlink::Button::Left ? -1 : b == playlink::Button::Right ? 1 : 0, dy = b == playlink::Button::Up ? -1 : b == playlink::Button::Down ? 1 : 0;
        if (dx || dy) {
            view_->step(dx, dy);
            return;
        }
        switch (b) {
            case playlink::Button::Back: view_->back(); break;
            case playlink::Button::Menu: view_->menu(); break;
            case playlink::Button::Extra: view_->toss(); break;
            case playlink::Button::View: if (view_->top()) view_->address(); break;
            case playlink::Button::Address: view_->address(); break;
            case playlink::Button::LeftShoulder: if (view_->drawing()) view_->undo(); else if (view_->shooting()) view_->swapPhoto(-1); break;
            case playlink::Button::RightShoulder: if (view_->drawing()) view_->nextTool(); else if (view_->shooting()) view_->swapPhoto(1); break;
            default: break;
        }
    }

    void sticks(float, float, float, float ry) override { zoom_ = ry; }

    // The left stick does what the cross does, but over a drawing it moves the brush.
    void stick(float x, float y, float) override {
        stickX_ = x; stickY_ = y;
        static const playlink::Button dirs[4] = {playlink::Button::Left, playlink::Button::Right, playlink::Button::Up, playlink::Button::Down};
        const bool on[4] = {x < -0.55f, x > 0.55f, y < -0.55f, y > 0.55f}, off[4] = {x > -0.35f, x < 0.35f, y > -0.35f, y < 0.35f};
        for (int i = 0; i < 4; ++i) {
            if (!stick_[i] && on[i]) { stick_[i] = true; if (!view_->drawing()) button(dirs[i], true); }
            else if (stick_[i] && off[i]) stick_[i] = false;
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
    void wake() override { time_ = netTime_ = -1; view_->wake(); finder_.start(); }
    bool playing() const override { return client_->connected() || client_->connecting(); }
    bool asksAddress() const override { return view_->asksAddress(); }
    bool quitting() const override { return quit_; }
    void leave() override { if (client_->connected() || client_->connecting()) client_->leave(); }

private:
    // --- Device
    void vibrate(int ms) override { if (system_.vibrate) system_.vibrate(ms); }
    bool wifi() const override { return system_.ip != 0; }
    void ask(const TextRequest& r, std::function<void(const std::string&)> then) override { request_ = r; answer_ = std::move(then); asked_ = true; }
    void quit() override { if (!system_.phone) quit_ = true; }
    void remember() override {
        writeFile(system_.saves + "settings.json", Json::object().set("uid", settings_.uid).set("address", settings_.address).set("name", settings_.name).set("card", settings_.card)
            .set("taught", settings_.taught).set("muted", settings_.muted ? 1 : 0).dump());
        const uint32_t ip = number(settings_.address);
        if (ip && ip != known_) finder_.addTarget(known_ = ip);
    }
    bool phone() const override { return system_.phone; }
    void note(const std::string& s) override {
        if (!log_ || lines_ > 5000) return;
        ++lines_;
        fprintf(log_, "%.2f %s\n", clock_, s.c_str());
        fflush(log_);
    }

    // Seconds since the last call: a pause of the program is no time.
    static double step(double& last, double now) { const double d = last < 0 ? 0 : std::clamp(now - last, 0.0, 0.25); last = now; return d; }

    void targets() {
        if (system_.phone) finder_.sweep(system_.ip, system_.mask);
        else if (system_.ip) finder_.addTarget(system_.ip | ~system_.mask);
        finder_.addTarget(known_ = number(settings_.address));
    }

    void help() {
        const bool deck = system_.device == "Steam Deck";
        const char *a = system_.nintendo || deck ? "A" : "X", *b = system_.nintendo || deck ? "B" : "O", *x = system_.nintendo || deck ? "X" : "\xE2\x96\xA1";
        const char *menu = deck ? "MENU" : system_.nintendo ? "+" : "START", *v = system_.nintendo || deck ? "Y" : "\xE2\x96\xB3";
        std::vector<std::pair<std::string, std::string>> rows;
        auto row = [&](const std::string& k, const char* pl, const char* en) { rows.push_back({k, polish_ ? pl : en}); };
        if (view_->drawing()) {
            row(polish_ ? "lewa gałka" : "left stick", "pędzel", "brush");
            row(a, "rysuj", "draw");
            row("\xE2\x86\x90 \xE2\x86\x92", "kolor", "colour");
            row("\xE2\x86\x91 \xE2\x86\x93", "grubość", "size");
            row("L / R", "cofnij / narzędzie", "undo / tool");
            row(polish_ ? "prawa gałka" : "right stick", "powiększenie", "zoom");
            row(x, "gotowe", "done");
        } else {
            row(a, "wybór", "select");
            if (view_->throwable()) row(x, "wyślij", "send");
            if (view_->shooting() && !photos_->camera()) row("L / R", "inne zdjęcie", "other photo");
            row(b, view_->top() ? "koniec" : "powrót", view_->top() ? "quit" : "back");
        }
        if (view_->top()) row(v, "adres PS4", "PS4 address");
        row(menu, "opcje", "options");
        // Beside the picture, where the screen is wider than it.
        const float size = (float)system_.height * 0.028f, right = view_->right + size;
        float y = (float)system_.height - size * 1.7f * (float)rows.size() - size * 0.5f;
        if ((float)system_.width - right < size * 9) return;
        for (auto& r : rows) {
            float at = right;
            for (int part = 0; part < 2; ++part) {
                const std::string& s = part ? r.second : r.first;
                painter_.text(more_, size, s, {}, {at + size * 0.06f, y + size * 0.06f, 9999, size * 2}, 0xC0000000, Align::Left, false);
                painter_.text(more_, size, s, {}, {at, y, 9999, size * 2}, part ? 0xFFC0C0C0 : 0xFFFFFFFF, Align::Left, false);
                at += painter_.measure(more_, size, s).x + size * 0.45f;
            }
            y += size * 1.7f;
        }
    }

    System system_;
    Painter painter_;
    Gui gui_;
    std::unique_ptr<kip::IUdp> search_;
    kip::Discovery finder_;
    std::unique_ptr<kip::IUdp> sender_, receiver_;
    kip::Transport link_;
    Settings settings_;
    std::unique_ptr<Client> client_;
    std::unique_ptr<Photos> photos_;
    std::unique_ptr<View> view_;
    std::vector<std::string> waiting_;
    FILE* log_ = nullptr;
    int lines_ = 0, more_ = 0;
    uint32_t known_ = 0;
    double time_ = -1, netTime_ = -1, clock_ = 0, network_ = 0;
    float zoom_ = 0, stickX_ = 0, stickY_ = 0;
    bool polish_ = false, asked_ = false, quit_ = false, stick_[4] = {};
    TextRequest request_;
    std::function<void(const std::string&)> answer_;
};

} // namespace thatsyou

namespace playlink {

std::unique_ptr<Program> createProgram(const Machine& m) { return std::make_unique<thatsyou::App>(m); }

std::vector<std::pair<std::string, std::string>> soundFiles(const System& s) {
    std::vector<std::pair<std::string, std::string>> all;
    const kip::Json list = thatsyou::load(s.data + "sounds.json");
    for (auto& e : list.items()) if (e.items().size() > 3) for (auto& f : e.items()[3].items()) {
        const std::string& name = f.asString();
        if (std::none_of(all.begin(), all.end(), [&](auto& a) { return a.first == name; })) all.push_back({name, s.data + "snd/" + name + ".ogg"});
    }
    return all;
}

std::vector<std::string> languages(const System& s) {
    std::vector<std::string> all;
    for (const char* l : {"en", "en-gb", "pl", "cs", "da", "de", "el", "es", "es-mx", "fi", "fr", "fr-ca", "hu", "it", "nl", "no", "pt", "pt-br", "ru", "sv", "tr"}) {
        FILE* f = fopen((s.data + "text/" + l + ".tsv").c_str(), "rb");
        if (f) { fclose(f); all.push_back(l); }
    }
    return all;
}

} // namespace playlink
