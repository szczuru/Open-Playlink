// Hidden Agenda as a program for the platforms: settings, the place of the upright picture on a wide screen, buttons, keyboard.
#include "front.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace playlink { const About kAbout{"hidden-agenda", "Hidden Agenda", true}; }

namespace agenda {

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

class App : public Program {
public:
    explicit App(const Machine& m)
        : system_(m.system), sound_(m.sound), painter_(m.gpu, m.system.data + "img/", m.system.pictureMemory), beacons_(m.socket()), talk_(m.socket()),
          link_(*beacons_, *talk_) {
        log_ = fopen((system_.saves + "log.txt").c_str(), "wb");
        if (!log_ && writeFile(system_.saves + "log.txt", "")) log_ = fopen((system_.saves + "log.txt").c_str(), "wb");
        note(std::string("Hidden Agenda, ") + system_.device);

        const Json ui = load(system_.data + "ui.json"), texts = load(system_.data + "texts.json");
        theme_.widgets = ui["widgets"];
        for (auto& l : texts.members()) theme_.texts[l.first] = l.second;
        for (auto& p : ui["pictures"].members()) pictures_[atoi(p.first.c_str())] = p.second.asString();
        const Json volumes = load(system_.data + "sounds.json");
        for (auto& v : volumes.members()) volumes_[v.first] = v.second.asFloat();
        theme_.play = [this](const std::string& n) { auto i = volumes_.find(n); if (i != volumes_.end()) sound_.play(n, i->second, false); };
        const std::string f = system_.data + "font/";
        const int east = painter_.font(f + "east.ttf"), plain = painter_.font(f + "plain.ttf", east);
        theme_.fonts[0] = painter_.font(f + "main.ttf", plain);
        theme_.fonts[1] = painter_.font(f + "sub.ttf", plain);
        theme_.fonts[2] = plain;
        theme_.language = language(system_.language);

        const Json s = load(system_.saves + "settings.json");
        link_.playerName = s["name"].asString();
        link_.id = s["id"].asString();
        for (int i = 0; i < 4 && i < (int)s["machine"].items().size(); ++i) link_.machine[i] = (uint32_t)s["machine"].items()[i].asDouble();
        turned_ = system_.phone ? 0 : std::clamp(s["turned"].asInt(), 0, 2);
        address_ = s["address"].asString();
        if (link_.id.empty()) {
            uint8_t r[16] = {};
            if (system_.random) { system_.random(r, sizeof r); system_.random(link_.machine, sizeof link_.machine); }
            for (uint8_t b : r) { char hex[3]; snprintf(hex, sizeof hex, "%02X", b); link_.id += hex; }
        }
        link_.log = [this](const std::string& t) { note(t); };
        link_.open();
        link_.search(system_.ip, system_.mask, number(address_));

        front_ = std::make_unique<Front>(theme_, link_, pictures_);
        front_->known = !link_.playerName.empty();
        front_->onSave = [this] { save(); };
        front_->onNameWanted = [this] { ask({theme_.say("ENTERYOURNAME"), link_.playerName, 6, false}); };
        collect(ui["widgets"]);
        save();
        place();
    }
    ~App() override { if (log_) fclose(log_); }

    void network(double now) override { link_.tick(step(netTime_, now)); }

    void update(double now) override {
        network(now);
        const float dt = step(time_, now);
        if (!waiting_.empty() && !painter_.loading()) { painter_.preload(waiting_.back()); waiting_.pop_back(); }
        aim(dt);
        front_->tick(dt, height_ * 1080 / width_);
        glide(dt);
        arrange(front_->root(), painter_, view_ * Matrix::scale(width_ / 1080, width_ / 1080), 1080, height_ * 1080 / width_);
        if (front_->state() != seen_) { seen_ = front_->state(); note("screen " + std::to_string(seen_)); letGo(); }
    }

    void draw() override {
        painter_.begin(system_.width, system_.height);
        const Vec a = view_(0, 0), b = view_(width_, height_);
        painter_.clip({std::min(a.x, b.x), std::min(a.y, b.y), std::fabs(b.x - a.x), std::fabs(b.y - a.y)});
        paint(front_->root(), painter_, held_);
        if (cursorFor_ > 0) cursor(cursor_, 1);
        if (stickDown_) cursor(stickAt_, 0.7f);
        painter_.unclip();
        if (!system_.phone && !turned_) help();
        painter_.end();
    }

    // --- fingers ---

    void touch(int finger, bool down, float x, float y) override {
        Matrix back;
        if (!view_.invert(back)) return;
        const Vec v = back(x, y);
        if (down) cursorFor_ = 0;
        finger_(std::clamp(finger, 0, Fingers::kMost - 2), down, v);
    }

    void stick(float x, float y, float dt) override {
        x = std::clamp(x + (pad_[1] - pad_[0]) * 0.7f, -1.f, 1.f);
        y = std::clamp(y + (pad_[3] - pad_[2]) * 0.7f, -1.f, 1.f);
        // As seen by someone who holds the device the way the picture stands.
        if (turned_) { const float o = x; x = turned_ == 1 ? y : -y; y = turned_ == 1 ? -o : o; }
        stick_ = {x, y};
        if (front_->aiming()) { cursorFor_ = 0; return; }
        if (x == 0 && y == 0) { cursorFor_ = std::max(0.f, cursorFor_ - dt); return; }
        if (cursorFor_ <= 0 && !cursorUsed_) cursor_ = {width_ / 2, height_ / 2};
        cursorUsed_ = true;
        cursorFor_ = 5;
        const float speed = width_ * 1.3f * dt;
        cursor_.x = std::clamp(cursor_.x + x * speed, 0.f, width_ - 1);
        cursor_.y = std::clamp(cursor_.y + y * speed, 0.f, height_ - 1);
        if (clicking_) finger_(kCursor, true, cursor_);
        else if (Widget* list = front_->scroller()) {                       // at the edge the list goes on
            if (cursor_.y >= height_ - 2 && y > 0) list->scroll += y * dt * 1500;
            if (cursor_.y <= 2 && y < 0) list->scroll += y * dt * 1500;
        }
    }

    void button(Button b, bool down) override {
        if (b == Button::Accept) {
            if (down && front_->aiming()) return;
            if (down && cursorFor_ <= 0 && front_->accept()) { accepted_ = true; return; }
            if (!down && accepted_) { accepted_ = false; front_->acceptEnd(); return; }
            if (down && cursorFor_ <= 0) { cursorFor_ = 5; if (!cursorUsed_) cursor_ = {width_ / 2, height_ / 2}; cursorUsed_ = true; return; }
            if (down) cursorFor_ = 5;
            if (down || clicking_) { clicking_ = down; finger_(kCursor, down, cursor_); }
            return;
        }
        // The arrows turn cards and lists over; anywhere else they move the cursor.
        const int arrow = b == Button::Left ? 0 : b == Button::Right ? 1 : b == Button::Up ? 2 : b == Button::Down ? 3 : -1;
        if (arrow >= 0 && !(down && (front_->cards() || front_->scroller()))) { pad_[arrow] = down; return; }
        if (!down) return;
        switch (b) {
            case Button::Back: if (stickDown_) liftStick(); else front_->back(); break;
            case Button::Menu: front_->menu(); break;
            case Button::Extra: front_->takeOver(); break;
            case Button::LeftShoulder: case Button::RightShoulder: front_->logBook(); break;
            case Button::View:
                if (system_.phone) break;
                turned_ = (turned_ + 1) % 3;
                letGo();
                place();
                save();
                break;
            case Button::Left: front_->fingers.onSwipe(Fingers::Left); break;
            case Button::Right: front_->fingers.onSwipe(Fingers::Right); break;
            case Button::Up: if (Widget* l = front_->scroller()) l->scroll -= 300; else front_->fingers.onSwipe(Fingers::Up); break;
            case Button::Down: if (Widget* l = front_->scroller()) l->scroll += 300; break;
            case Button::Address: if (front_->state() == Front::ServerList) ask({"IP PS4", address_, 15, true}); break;
            default: break;
        }
    }

    // --- keyboard ---

    bool textWanted(TextRequest& r) override {
        if (!asked_) return false;
        asked_ = false;
        r = request_;
        return true;
    }
    void entered(const std::string& text, bool ok) override {
        if (!ok) return;
        if (!request_.address) { front_->name(text); return; }
        if (!text.empty() && !number(text)) return;
        address_ = text;
        note("address given by hand");
        link_.search(system_.ip, system_.mask, number(address_));
        save();
    }

    void resized(System& s) override { system_ = s; place(); link_.search(s.ip, s.mask, number(address_)); }
    void wake() override { link_.open(); }
    bool playing() const override { return link_.connected(); }
    bool quitting() const override { return false; }
    void leave() override { link_.leave(); save(); }

    Front& front() { return *front_; }
    Link& link() { return link_; }

private:
    static constexpr int kCursor = Fingers::kMost - 1;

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

    // The language of the device until the PS4 says which one to use.
    std::string language(const std::string& device) const {
        std::string want;
        for (char c : device) want += (char)tolower((unsigned char)(c == '_' ? '-' : c));
        if (want.rfind("nb", 0) == 0 || want.rfind("no", 0) == 0) want = "nn-no";
        if (want.rfind("zh", 0) == 0) want = "zh-cht";
        if (want == "es-419") want = "es-mx";
        if (want == "pt") want = "pt-pt";
        if (want == "es") want = "es-es";
        std::string near;
        for (auto& t : theme_.texts) {
            std::string l;
            for (char c : t.first) l += (char)tolower((unsigned char)c);
            if (l == want) return t.first;
            if (near.empty() && l.substr(0, 2) == want.substr(0, 2)) near = t.first;
        }
        return near.empty() ? "en-US" : near;
    }

    void save() {
        Json j = Json::object(), m = Json::array();
        for (uint32_t v : link_.machine) m.push(Json((double)v));
        j.set("name", link_.playerName).set("id", link_.id).set("machine", m).set("turned", turned_).set("address", address_);
        writeFile(system_.saves + "settings.json", j.dump());
    }

    void ask(TextRequest r) { letGo(); request_ = std::move(r); asked_ = true; }

    // Pictures of all screens, read one after another while the first ones are shown.
    void collect(const Json& j) {
        std::set<std::string> names;
        std::function<void(const Json&)> walk = [&](const Json& n) {
            for (auto& m : n.members()) {
                if (m.first == "i" && !m.second.asString().empty() && m.second.asString().find("logo") == std::string::npos) names.insert(m.second.asString());
                walk(m.second);
            }
            for (auto& i : n.items()) walk(i);
        };
        walk(j);
        waiting_.assign(names.begin(), names.end());
    }

    // 0: upright in the middle of a wide screen. 1, 2: the device is held upright, its left or its right side up.
    void place() {
        const float w = (float)system_.width, h = (float)system_.height;
        if (system_.phone) {
            width_ = w;
            height_ = h - system_.safeTop - system_.safeBottom;
            view_ = Matrix::move(0, system_.safeTop);
            if (width_ > height_ * 0.75f) { width_ = height_ * 0.75f; view_ = Matrix::move((w - width_) / 2, system_.safeTop); }
        } else if (!turned_) {
            height_ = h;
            width_ = std::floor(h * 0.75f);
            view_ = Matrix::move(std::floor((w - width_) / 2), 0);
        } else {
            width_ = h;
            height_ = w;
            view_ = turned_ == 1 ? Matrix{0, -1, 1, 0, 0, h} : Matrix{0, 1, -1, 0, w, 0};
        }
    }

    // One finger, in the picture.
    void finger_(int i, bool down, Vec at) {
        const Vec units{at.x * 1080 / width_, at.y * 1080 / width_};
        const Vec real = view_(at.x, at.y);
        Touch& t = touches_[i];
        if (down && !t.down) {
            t = {};
            t.down = true;
            t.start = t.at = at;
            Widget* w = touched(front_->root(), real.x, real.y);
            if (Widget* b = above(w, Kind::Button)) {
                if (!held_) { held_ = b; holder_ = i; front_->pressed(b); }
            } else t.free = true;
            if (Widget* list = front_->scroller()) if (inside(list, real)) { list->speed = 0; t.list = true; }
        } else if (down) {
            if (t.list) {
                if (!t.moving && std::fabs(at.y - t.start.y) > width_ * 0.03f) {
                    t.moving = true;
                    if (holder_ == i) held_ = nullptr;          // a drag, not a tap
                }
                if (Widget* list = t.moving ? front_->scroller() : nullptr) {
                    const float d = (t.at.y - at.y) * 1080 / width_;
                    list->scroll += d;
                    pulled_ += d;
                }
            }
            t.at = at;
        } else if (t.down) {
            t.down = false;
            if (held_ && holder_ == i) {
                Widget* b = held_;
                held_ = nullptr;
                const Vec p = view_(t.at.x, t.at.y);
                if (above(touched(front_->root(), p.x, p.y), Kind::Button) == b) front_->released(b); else front_->acceptEnd();
            }
        }
        if (t.free) front_->fingers.set(i, down, units);
        if (!down) t.free = false;
    }

    static bool inside(Widget* w, Vec p) {
        Matrix back;
        if (!w->at.invert(back)) return false;
        const Vec q = back(p.x, p.y);
        return q.x >= 0 && q.y >= 0 && q.x < w->w && q.y < w->h;
    }

    void letGo() {
        for (auto& t : touches_) t = {};
        front_->fingers.releaseAll();
        held_ = nullptr;
        clicking_ = stickDown_ = false;
    }

    void glide(float dt) {
        Widget* list = front_->scroller();
        if (!list || dt <= 0) return;
        bool moving = false;
        for (auto& t : touches_) moving = moving || (t.down && t.moving);
        if (moving) list->speed = list->speed * 0.6f + pulled_ / dt * 0.4f;
        else {
            list->scroll += list->speed * dt;
            list->speed *= std::exp(-4 * dt);
            if (std::fabs(list->speed) < 10) list->speed = 0;
        }
        pulled_ = 0;
        list->scroll = std::clamp(list->scroll, 0.f, list->scrollEnd);
    }

    // With a stick the player moves a finger that starts in the middle again when it comes to an edge.
    void aim(float dt) {
        if (!front_->aiming()) { if (stickDown_) liftStick(); return; }
        if (lifted_ > 0) { lifted_ -= dt; return; }
        if (stick_.x == 0 && stick_.y == 0) {
            if (stickDown_ && (idle_ += dt) > 1.5f) liftStick();
            return;
        }
        idle_ = 0;
        if (!stickDown_) { stickDown_ = true; stickAt_ = {width_ / 2, height_ / 2}; }
        stickAt_.x += stick_.x * width_ * 0.9f * dt;
        stickAt_.y += stick_.y * width_ * 0.9f * dt;
        const float edge = width_ * 0.03f;
        if (stickAt_.x < edge || stickAt_.y < edge || stickAt_.x > width_ - edge || stickAt_.y > height_ - edge) { liftStick(); return; }
        front_->fingers.set(kCursor, true, {stickAt_.x * 1080 / width_, stickAt_.y * 1080 / width_});
    }
    void liftStick() {
        stickDown_ = false;
        idle_ = 0;
        lifted_ = 0.08f;                // long enough for the PS4 to see it
        front_->fingers.set(kCursor, false, {});
    }

    void cursor(Vec at, float strength) {
        static constexpr int kSize = 64;
        if (!dot_.texture) {
            std::vector<uint32_t> px(kSize * kSize);
            for (int y = 0; y < kSize; ++y)
                for (int x = 0; x < kSize; ++x) {
                    const float r = std::hypot(x - 31.5f, y - 31.5f);
                    const float all = std::clamp(31 - r, 0.f, 1.f), white = std::clamp(26 - r, 0.f, 1.f), hole = std::clamp(18 - r, 0.f, 1.f);
                    px[(size_t)y * kSize + x] = rgba(white, white, white, all * (1 - hole * 0.65f));
                }
            dot_ = painter_.keep("cursor", kSize, kSize, px.data());
        }
        const float s = width_ * 0.075f;
        painter_.image(dot_, view_, {at.x - s / 2, at.y - s / 2, s, s}, faded(0xFFFFFFFF, strength));
    }

    // What the buttons do, beside the picture.
    void help() {
        const bool pl = theme_.language == "pl-PL";
        const char *a = system_.nintendo ? "A" : "X", *b = system_.nintendo ? "B" : "O", *x = system_.nintendo ? "X" : "\xE2\x96\xA1", *y = system_.nintendo ? "Y" : "\xE2\x96\xB3";
        const bool deck = system_.device == "Steam Deck";
        const char* menu = deck ? "MENU" : system_.nintendo ? "+" : "START";
        const char* address = deck ? "VIEW" : system_.nintendo ? "-" : "SELECT";
        std::vector<std::pair<std::string, std::string>> rows;
        auto row = [&](const char* k, const char* polish, const char* english) { rows.push_back({k, pl ? polish : english}); };
        const char* stick = pl ? "Ga\xC5\x82ka" : "Stick";
        switch (front_->state()) {
            case Front::PublisherLegal: case Front::SupermassiveLegal: return;
            case Front::InGame:
                if (front_->aiming()) { row(stick, "wska\xC5\xBAnik", "pointer"); row(b, "puszczenie", "let go"); }
                row(x, "przej\xC4\x99" "cie", "takeover");
                row("L / R", "dziennik", "log book");
                row(menu, "pauza", "pause");
                break;
            case Front::RoleCards: case Front::TrustCards: case Front::GoldenAgenda:
                row("\xE2\x86\x90 \xE2\x86\x92", "inna karta", "other card");
                row(a, "wyb\xC3\xB3r", "choose");
                break;
            case Front::HiddenAgendas: row(a, "dalej", "next"); break;
            case Front::Sync: row(a, "przytrzymaj", "hold"); break;
            case Front::ServerList: row(address, "adres PS4", "PS4 address"); [[fallthrough]];
            default: row(a, "wyb\xC3\xB3r", "select"); row(b, "powr\xC3\xB3t", "back"); break;
        }
        row(y, "obr\xC3\xB3t obrazu", "turn picture");
        const float side = view_.tx, size = system_.height * 0.03f, left = side + width_ + side * 0.08f;
        float at = system_.height * 0.5f - rows.size() * size * 1.7f / 2;
        const int font = theme_.fonts[1];
        for (auto& r : rows) {
            painter_.text(font, size, r.first, {}, {left, at, side * 0.28f, size * 2}, 0xFFFFFFFF, Align::Right, false);
            painter_.text(font, size, r.second, {}, {left + side * 0.34f, at, side * 0.6f, size * 2}, 0xFFA0A0A0, Align::Left, false);
            at += size * 1.7f;
        }
    }

    struct Touch { bool down = false, free = false, list = false, moving = false; Vec start, at; };

    System system_;
    Sound& sound_;
    Painter painter_;
    std::unique_ptr<kip::IUdp> beacons_, talk_;
    Link link_;
    Theme theme_;
    std::map<int, std::string> pictures_;
    std::map<std::string, float> volumes_;
    std::unique_ptr<Front> front_;
    std::vector<std::string> waiting_;
    FILE* log_ = nullptr;
    int lines_ = 0, seen_ = 0, turned_ = 0;
    double time_ = -1, netTime_ = -1, first_ = -1;
    std::string address_;

    Matrix view_;
    float width_ = 1, height_ = 1;              // of the upright picture, in pixels
    Touch touches_[Fingers::kMost];
    Widget* held_ = nullptr;
    int holder_ = -1;
    float pulled_ = 0;

    Picture dot_;
    Vec cursor_, stick_, stickAt_;
    bool pad_[4] = {};
    float cursorFor_ = 0, idle_ = 0, lifted_ = 0;
    bool cursorUsed_ = false, clicking_ = false, accepted_ = false, stickDown_ = false;

    TextRequest request_;
    bool asked_ = false;
};

} // namespace agenda

namespace playlink {

std::unique_ptr<Program> createProgram(const Machine& m) { return std::make_unique<agenda::App>(m); }

std::vector<std::pair<std::string, std::string>> soundFiles(const System& s) {
    std::vector<std::pair<std::string, std::string>> list;
    const kip::Json volumes = agenda::load(s.data + "sounds.json");
    for (auto& v : volumes.members()) list.push_back({v.first, s.data + "snd/" + v.first + ".ogg"});
    return list;
}

} // namespace playlink
