// Ticket to Ride as a program for the platforms: settings, size of the stage, buttons, keyboard.
#include "front.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace playlink { const About kAbout{"ticket-to-ride", "Ticket to Ride", false}; }

namespace ttr {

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

class App : public Program {
public:
    explicit App(const Machine& m)
        : system_(m.system), painter_(m.gpu, m.system.data + "img/", m.system.pictureMemory), finder_(m.socket()), tcp_(createTcp()),
          link_(*finder_, *tcp_), front_(painter_, link_, m.system.data) {
        log_ = fopen((system_.saves + "log.txt").c_str(), "wb");
        if (!log_ && writeFile(system_.saves + "log.txt", "")) log_ = fopen((system_.saves + "log.txt").c_str(), "wb");
        note(std::string("Ticket to Ride, ") + system_.device);

        const Json texts = load(system_.data + "texts.json");
        for (auto& l : texts.members()) for (auto& t : l.second.members()) front_.texts[l.first][t.first] = t.second.asString();
        front_.font = painter_.font(system_.data + "font/main.ttf");
        std::string l = system_.language.substr(0, 2);
        for (char& c : l) c = (char)tolower((unsigned char)c);
        front_.language = l == "pl" || front_.texts.count(l) ? l : "en";
        front_.play = [&sound = m.sound](const std::string& n, float v) { sound.play(n, v, false); };
        front_.log = [this](const std::string& s) { note(s); };
        front_.onSave = [this] { save(); };
        front_.onNameWanted = [this] { ask({"", link_.name, 16, false}); };

        const Json s = load(system_.saves + "settings.json");
        link_.name = s["name"].asString();
        link_.uuid = s["id"].asString();
        link_.wanted = s["console"].asString();
        address_ = s["address"].asString();
        link_.colour = std::clamp(s["colour"].asInt(link_.colour), 0, SeatColourCount - 1);
        if (link_.name.empty()) link_.name = front_.language == "pl" ? "Gracz" : "Player";
        if (link_.uuid.empty()) {
            uint8_t r[16] = {};
            if (system_.random) system_.random(r, sizeof r);
            r[6] = (r[6] & 15) | 0x40;
            r[8] = (r[8] & 63) | 0x80;
            for (int i = 0; i < 16; ++i) { char hex[4]; snprintf(hex, sizeof hex, "%s%02x", i == 4 || i == 6 || i == 8 || i == 10 ? "-" : "", r[i]); link_.uuid += hex; }
        }
        for (char c : link_.uuid) peer_ = peer_ * 31 + (unsigned char)c;
        link_.peer = (peer_ & 0x7FFFFFFF) + 1;
        link_.log = [this](const std::string& t) { note(t); };
        link_.open(system_.ip, system_.mask, number(address_));
        save();
        place();
    }
    ~App() override { if (log_) fclose(log_); }

    void network(double now) override { link_.tick(step(netTime_, now)); }

    void update(double now) override {
        network(now);
        const float dt = step(time_, now);
        front_.tick(dt, width_);
        if (front_.screen() != seen_) { seen_ = front_.screen(); note("screen " + std::to_string(seen_)); if (seen_ == Front::Lobby) save(); }
    }

    void draw() override {
        painter_.begin(system_.width, system_.height);
        front_.draw(view_);
        if (cursorFor_ > 0) cursor();
        painter_.end();
    }

    void touch(int finger, bool down, float x, float y) override {
        Matrix back;
        if (!view_.invert(back)) return;
        if (down) cursorFor_ = 0;
        front_.touch(finger, down, back(x, y));
    }

    void stick(float x, float y, float dt) override {
        x = std::clamp(x, -1.f, 1.f);
        y = std::clamp(y, -1.f, 1.f);
        if (x == 0 && y == 0) { cursorFor_ = std::max(0.f, cursorFor_ - dt); return; }
        cursorFor_ = 6;
        // Slow at first, so that a small route can be hit.
        const float r = std::hypot(x, y), speed = 900 * r * dt;
        cursor_.x += x * speed;
        cursor_.y += y * speed;
        const Vec edge{cursor_.x < 0 ? -1.f : cursor_.x > width_ - 1 ? 1.f : 0, cursor_.y < 0 ? -1.f : cursor_.y > 719 ? 1.f : 0};
        if (edge.x || edge.y) front_.pan(edge.x * 900 * dt, edge.y * 900 * dt);
        cursor_.x = std::clamp(cursor_.x, 0.f, width_ - 1);
        cursor_.y = std::clamp(cursor_.y, 0.f, 719.f);
        if (clicking_) front_.touch(0, true, cursor_);
    }

    void button(Button b, bool down) override {
        if (b == Button::Accept) {
            if (down && cursorFor_ <= 0) { cursorFor_ = 6; return; }            // first show where it is
            if (down) cursorFor_ = 6;
            if (down || clicking_) { clicking_ = down; front_.touch(0, down, cursor_); }
            return;
        }
        if (!down) return;
        switch (b) {
            case Button::Back: front_.back(); break;
            case Button::Left: jump(-1, 0); break;
            case Button::Right: jump(1, 0); break;
            case Button::Up: jump(0, -1); break;
            case Button::Down: jump(0, 1); break;
            case Button::LeftShoulder: front_.zoom(1 / 1.4f); break;
            case Button::RightShoulder: front_.zoom(1.4f); break;
            case Button::Extra: press("mytickets"); break;
            case Button::View: press("look"); press("watch"); break;
            case Button::Address: if (!playing()) ask({"IP PS4", address_, 15, true}); break;
            default: break;
        }
    }

    bool textWanted(TextRequest& r) override {
        if (!asked_) return false;
        asked_ = false;
        r = request_;
        return true;
    }
    void entered(const std::string& text, bool ok) override {
        if (!ok) return;
        if (!request_.address) { if (!text.empty()) front_.named(text); return; }
        if (!text.empty() && !number(text)) return;
        address_ = text;
        note("address given by hand");
        link_.open(system_.ip, system_.mask, number(address_));
        save();
    }

    void resized(System& s) override {
        const bool moved = s.ip != system_.ip || s.mask != system_.mask;
        system_ = s;
        place();
        if (moved) link_.open(s.ip, s.mask, number(address_));
    }
    void wake() override { link_.open(system_.ip, system_.mask, number(address_)); }
    bool playing() const override { return link_.state() == Link::Lobby || link_.state() == Link::Playing; }
    bool quitting() const override { return false; }
    void leave() override { link_.leave(); save(); }

    Front& front() { return front_; }
    Link& link() { return link_; }

private:
    void note(const std::string& s) {
        if (!log_ || lines_ > 5000) return;
        ++lines_;
        fprintf(log_, "%8.2f  %s\n", time_ < 0 ? 0 : time_ - first_, s.c_str());
        fflush(log_);
    }

    float step(double& last, double now) {
        if (first_ < 0) first_ = now;
        const float dt = last < 0 ? 0 : (float)std::clamp(now - last, 0.0, 0.25);
        last = now;
        return dt;
    }

    void save() {
        Json j = Json::object();
        j.set("name", link_.name).set("id", link_.uuid).set("colour", link_.colour).set("console", link_.wanted).set("address", address_);
        writeFile(system_.saves + "settings.json", j.dump());
    }

    void ask(TextRequest r) { request_ = std::move(r); asked_ = true; }
    void jump(int dx, int dy) {
        if (cursorFor_ > 0) cursor_ = front_.next(cursor_, dx, dy);
        cursorFor_ = 6;
        if (clicking_) front_.touch(0, true, cursor_);
    }
    void press(const std::string& id) {
        if (const auto* z = front_.zone(id); z && z->tap) { const auto tap = z->tap; tap(); }
    }

    // 720 units high; a wider screen shows more on its sides, a narrower one gets stripes above and below.
    void place() {
        const float w = (float)system_.width, h = (float)system_.height - system_.safeBottom;
        float k = h / 720;
        width_ = w / k;
        if (width_ < 1280) { width_ = 1280; k = w / 1280; }
        view_ = Matrix::move(0, (h - 720 * k) / 2) * Matrix::scale(k, k);
        cursor_ = {width_ / 2, 360};
    }

    void cursor() {
        static constexpr int kSize = 64;
        if (!dot_.texture) {
            std::vector<uint32_t> px(kSize * kSize);
            for (int y = 0; y < kSize; ++y)
                for (int x = 0; x < kSize; ++x) {
                    const float r = std::hypot(x - 31.5f, y - 31.5f);
                    const float all = std::clamp(31 - r, 0.f, 1.f), white = std::clamp(26 - r, 0.f, 1.f), hole = std::clamp(18 - r, 0.f, 1.f);
                    px[(size_t)y * kSize + x] = rgba(white, white, white, all * (1 - hole * 0.75f));
                }
            dot_ = painter_.keep("cursor", kSize, kSize, px.data());
        }
        painter_.image(dot_, view_, {cursor_.x - 22, cursor_.y - 22, 44, 44});
    }

    System system_;
    Painter painter_;
    std::unique_ptr<kip::IUdp> finder_;
    std::unique_ptr<ITcp> tcp_;
    Link link_;
    Front front_;
    FILE* log_ = nullptr;
    int lines_ = 0, seen_ = 0;
    double time_ = -1, netTime_ = -1, first_ = -1;
    uint64_t peer_ = 7;
    std::string address_;
    Matrix view_;
    float width_ = 1280, cursorFor_ = 0;
    Vec cursor_{640, 360};
    bool clicking_ = false;
    Picture dot_;
    TextRequest request_;
    bool asked_ = false;
};

Front& frontOf(Program& p) { return static_cast<App&>(p).front(); }

} // namespace ttr

namespace playlink {

std::unique_ptr<Program> createProgram(const Machine& m) { return std::make_unique<ttr::App>(m); }

std::vector<std::pair<std::string, std::string>> soundFiles(const System& s) {
    std::vector<std::pair<std::string, std::string>> list;
    for (const char* n : {"ButtonClick", "GSU_F_BotOff", "GSU_F_BotOn", "IG_F_Cant", "IG_F_Drop_1", "IG_F_Drop_2", "IG_F_Drop_3", "IG_F_Drop_4", "IG_F_Drop_5", "IG_F_Drop_6",
                          "IG_F_Drop_7", "IG_F_Drop_8", "IG_F_Drop_9", "IG_F_Drop_10", "IG_F_Ferry", "IG_F_GoalCard", "IG_F_GoalSet", "IG_F_Mountain", "IG_F_Station",
                          "IG_F_TunnelFree", "IG_F_TunnelTax", "IG_F_WagonCard", "IG_J_PlayerTurnOff", "IG_J_PlayerTurnOn", "Intro_J_ConnectFail", "Intro_J_Connected2",
                          "Intro_J_Disconnected", "card_dealt3", "cash_register3", "putTrackPiece", "startGame", "ticketCompletedVictory", "victoryJingle"})
        list.push_back({n, s.data + "snd/" + n + ".ogg"});
    return list;
}

std::vector<std::string> languages(const System& s) {
    std::vector<std::string> all = jsonKeys(s.data + "texts.json");
    if (std::find(all.begin(), all.end(), "pl") == all.end()) all.push_back("pl");          // our own, see Front::say
    return all;
}

} // namespace playlink
