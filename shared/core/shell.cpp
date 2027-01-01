// What all ports have around them, whatever the game: the choice of the language at the first start, and a menu with the language, the
// turning of the picture for consoles held upright, and the address of the PS4. The game itself knows nothing of it.
#include "shell.hpp"
#include "painter.hpp"
#include "../../apps/knowledge-is-power/port/core/json.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <set>

namespace playlink {

using kip::Json;

static std::string lower(std::string s) {
    for (char& c : s) c = c == '_' ? '-' : (char)std::tolower((unsigned char)c);
    return s.substr(0, s.find('.'));
}

std::string nearestLanguage(const std::vector<std::string>& all, const std::string& device) {
    std::string l = lower(device);
    if (l.compare(0, 2, "nb") == 0 || l.compare(0, 2, "no") == 0) l = "no";
    const std::string two = l.substr(0, 2);
    const auto find = [&](auto fits) -> std::string { for (auto& a : all) if (fits(lower(a))) return a; return {}; };
    std::string found = find([&](const std::string& a) { return a == l; });
    if (found.empty() && l == "es-419") found = find([](const std::string& a) { return a == "es-mx" || a == "es-us"; });
    if (found.empty()) found = find([&](const std::string& a) { return a == two || a == two + "-" + two; });
    if (found.empty()) found = find([&](const std::string& a) { return a.compare(0, 2, two) == 0 || (two == "no" && a.compare(0, 2, "nn") == 0); });
    if (found.empty()) found = find([](const std::string& a) { return a == "en" || a == "en-gb"; });
    if (found.empty()) found = find([](const std::string& a) { return a.compare(0, 2, "en") == 0; });
    return found.empty() && !all.empty() ? all[0] : found;
}

// In their own letters, where the fonts of every game have those; in the order of the list.
static const std::pair<const char*, const char*> kNames[] = {
    {"en", "English"}, {"en-us", "English (US)"}, {"pl", "Polski"}, {"de", "Deutsch"}, {"fr-ca", "Français (Canada)"}, {"fr", "Français"}, {"it", "Italiano"},
    {"es-mx", "Español (Latinoamérica)"}, {"es-us", "Español (Latinoamérica)"}, {"es", "Español"}, {"pt-br", "Português (Brasil)"}, {"pt", "Português"},
    {"ca", "Català"}, {"nl", "Nederlands"}, {"da", "Dansk"}, {"sv", "Svenska"}, {"no", "Norsk"}, {"nn", "Norsk"}, {"fi", "Suomi"}, {"cs", "Čeština"},
    {"hu", "Magyar"}, {"hr", "Hrvatski"}, {"ro", "Română"}, {"tr", "Türkçe"}, {"el", "Ελληνικά"}, {"ru", "Русский"}, {"bg", "Български"},
    {"ja", "Japanese"}, {"ko", "Korean"}, {"zh-hant", "Chinese (Traditional)"}, {"zh", "Chinese"}};
static size_t place(const std::string& code) {
    const std::string l = lower(code);
    const size_t all = std::size(kNames);
    for (size_t i = 0; i < all; ++i) if (l == kNames[i].first) return i;
    for (size_t i = 0; i < all; ++i) if (std::string(kNames[i].first).size() == 2 && l.compare(0, 2, kNames[i].first) == 0) return i;
    return all;
}
std::string languageName(const std::string& code) { const size_t i = place(code); return i < std::size(kNames) ? kNames[i].second : code; }

namespace {

constexpr uint32_t kNight = 0xFF3A2016, kPanel = 0xFF5C3A28, kAccentColour = 0xFF24B2FF, kWhite = 0xFFFFFFFF, kSoft = 0xFFDBBAAE;

// 1: the left side of the device is up, 2: its right side.
struct TurnedGpu : Gpu {
    Gpu& real;
    int turn = 0;
    float width = 0, height = 0;        // of the device
    std::vector<Vertex> out;
    explicit TurnedGpu(Gpu& g) : real(g) {}
    int create(int w, int h, const uint32_t* px, int stride) override { return real.create(w, h, px, stride); }
    void update(int t, int x, int y, int w, int h, const uint32_t* px, int stride) override { real.update(t, x, y, w, h, px, stride); }
    void release(int t) override { real.release(t); }
    void triangles(int t, const Vertex* v, int count, uint32_t tint, bool light) override {
        if (!turn) { real.triangles(t, v, count, tint, light); return; }
        out.resize((size_t)count);
        for (int i = 0; i < count; ++i) out[(size_t)i] = turn == 1 ? Vertex{v[i].y, height - v[i].x, v[i].u, v[i].v} : Vertex{width - v[i].y, v[i].x, v[i].u, v[i].v};
        real.triangles(t, out.data(), count, tint, light);
    }
};

// The player's head stays upright when the camera turns with the device.
struct TurnedCamera : Camera {
    Camera& real;
    std::atomic<int> turn{0};
    std::vector<uint32_t> old;
    explicit TurnedCamera(Camera& c) : real(c) { live = c.live; }
    void start() override {
        real.live = live;
        real.filter = [this, then = filter](std::vector<uint32_t>& px) { upright(px); if (then) then(px); };
        real.start();
    }
    void stop() override { real.stop(); }
    bool waiting() override { return real.waiting(); }
    bool failed() override { return real.failed(); }
    bool frame(std::vector<uint32_t>& px) override { return real.frame(px); }
    void upright(std::vector<uint32_t>& px) {
        const int way = turn, n = (int)std::lround(std::sqrt((double)px.size()));
        if (!way || (size_t)n * n != px.size()) return;
        old = px;
        for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x)
            px[(size_t)y * n + x] = way == 1 ? old[(size_t)x * n + (n - 1 - y)] : old[(size_t)(n - 1 - x) * n + y];
    }
};

class Shell : public Program {
public:
    explicit Shell(const Machine& m)
        : machine_(m), device_(m.system), inside_(m.system), gpu_(m.gpu), painter_(gpu_, "", 4u << 20), languages_(languages(m.system)) {
        if (m.system.camera && !m.system.phone) { camera_ = std::make_unique<TurnedCamera>(*m.system.camera); inside_.camera = camera_.get(); }
        std::stable_sort(languages_.begin(), languages_.end(), [](const std::string& a, const std::string& b) { return playlink::place(a) < playlink::place(b); });
        int font = -1;
        for (const char* f : {"more.ttf", "main.ttf", "plain.ttf"}) {
            const std::string path = m.system.data + "font/" + f;
            if (f[0] == 'm' && f[1] == 'a' && font >= 0) continue;                // of the game itself: only when there is no other
            if (FILE* there = fopen(path.c_str(), "rb")) { fclose(there); font = painter_.font(path, font); }
        }
        font_ = font;
        turns_ = kAbout.portrait && !m.system.phone;
        turn_ = turns_ && kAbout.turned ? 1 : 0;
        language_ = nearestLanguage(languages_, m.system.language);
        std::vector<uint8_t> b;
        if (readFile(settings(), b)) {
            const Json s = Json::parse((const char*)b.data(), b.size());
            const std::string l = s["language"].asString();
            if (std::find(languages_.begin(), languages_.end(), l) != languages_.end()) { language_ = l; chosen_ = true; }
            if (turns_) turn_ = std::clamp(s["turn"].asInt(turn_), 0, 2);
        }
        if (languages_.size() < 2 || font_ < 0) chosen_ = true;
        place();
        if (chosen_) begin(); else open(Languages);
    }
    ~Shell() override { inner_.reset(); }

    void update(double now) override {
        const float dt = last_ < 0 ? 0 : (float)std::clamp(now - last_, 0.0, 0.25);
        last_ = now;
        age_ += dt;
        idle_ += dt;
        if (again_ > 0 && (again_ -= dt) <= 0) begin();
        if (again_ > 0) { inner_->network(now); return; }          // the PS4 is being told
        if (held_ >= 0 && (held_ += dt) >= kHold) { held_ = -1; open(Main); }
        if (inner_) inner_->update(now);
    }
    void network(double now) override { if (inner_) inner_->network(now); }

    void draw() override {
        if (inner_) inner_->draw();
        painter_.begin(inside_.width, inside_.height);
        // Out of the way while somebody does something.
        signed_ = page_ == Closed && inner_ && !inner_->playing() && (age_ < 10 || idle_ > 6);
        if (signed_) sign();
        if (page_ != Closed) menu();
        painter_.end();
    }

    void touch(int finger, bool down, float x, float y) override {
        idle_ = 0;
        const Vec at = turn_ == 1 ? Vec{(float)device_.height - y, x} : turn_ == 2 ? Vec{y, (float)device_.width - x} : Vec{x, y};
        if (page_ == Closed && !mine_.count(finger)) {
            if (down && !touches_.count(finger) && signed_ && inside(sign_, at)) { mine_.insert(finger); return; }
            if (down) touches_.insert(finger); else if (!touches_.erase(finger)) return;
            if (inner_) inner_->touch(finger, down, at.x, at.y);
            return;
        }
        pad_ = false;
        if (down) {
            if (mine_.insert(finger).second) pressed_ = at;
            at_ = at;
            return;
        }
        if (!mine_.erase(finger)) return;
        if (page_ == Closed) { open(Main); return; }
        for (size_t i = 0; i < rows_.size(); ++i) if (inside(rows_[i].at, at_) && inside(rows_[i].at, pressed_)) { focus_ = (int)i; press(1); return; }
    }

    void sticks(float lx, float ly, float rx, float ry) override {
        if (page_ != Closed) lx = ly = rx = ry = 0;
        turned(lx, ly);
        turned(rx, ry);
        if (inner_) inner_->sticks(lx, ly, rx, ry);
    }
    void stick(float x, float y, float dt) override {
        turned(x, y);
        if (page_ != Closed) {
            const float far = std::max(std::fabs(x), std::fabs(y));
            if (far < 0.35f) moved_ = false;
            else if (far > 0.55f && !moved_) { moved_ = pad_ = true; if (std::fabs(x) > std::fabs(y)) step(x < 0 ? -1 : 1, 0); else step(0, y < 0 ? -1 : 1); }
            x = y = 0;
        }
        if (inner_) inner_->stick(x, y, dt);
    }
    void motion(const Motion& m) override {
        if (!inner_) return;
        Motion n = m;
        for (float* v : {n.gravity, n.acceleration, n.turn}) {
            const float x = v[0], y = v[1];
            if (turn_ == 1) { v[0] = y; v[1] = -x; } else if (turn_ == 2) { v[0] = -y; v[1] = x; }
        }
        inner_->motion(n);
    }

    void button(Button b, bool down) override {
        idle_ = 0;
        if (down) pad_ = true;
        // As the picture is held.
        static const Button round[4] = {Button::Up, Button::Right, Button::Down, Button::Left};
        for (int i = 0; i < 4 && turn_; ++i) if (b == round[i]) { b = round[(i + (turn_ == 1 ? 1 : 3)) % 4]; break; }
        if (page_ != Closed) {
            if (!down) return;
            switch (b) {
                case Button::Left: step(-1, 0); break;
                case Button::Right: step(1, 0); break;
                case Button::Up: step(0, -1); break;
                case Button::Down: step(0, 1); break;
                case Button::Accept: press(1); break;
                case Button::Back: back(); break;
                case Button::Menu: if (inner_) open(Closed); break;
                default: break;
            }
            return;
        }
        if (!inner_) return;
        if (b == Button::Menu && font_ >= 0) {                  // short: for the game, long: for this menu
            if (down) held_ = 0;
            else if (held_ >= 0) { held_ = -1; inner_->button(b, true); inner_->button(b, false); }
            return;
        }
        if (down) downs_.insert(b); else if (!downs_.erase(b)) return;
        inner_->button(b, down);
    }

    bool textWanted(TextRequest& r) override { return inner_ && inner_->textWanted(r); }
    void entered(const std::string& text, bool ok) override { if (inner_) inner_->entered(text, ok); }
    void resized(System& s) override { device_ = s; place(); if (inner_) inner_->resized(inside_); }
    void wake() override { if (inner_) inner_->wake(); }
    bool playing() const override { return inner_ && inner_->playing(); }
    bool quitting() const override { return quit_ || (inner_ && inner_->quitting()); }
    void leave() override { if (inner_) inner_->leave(); }

private:
    enum Page { Closed, Main, Languages };
    enum Kind { Language, Turn, Address, Resume, One };
    struct Row { Kind kind; std::string title, value; Rect at; };
    static constexpr float kHold = 0.6f;

    // With the country where the name alone stands for two of them.
    std::string called(const std::string& code) const {
        std::string name = languageName(code);
        const bool twice = std::count_if(languages_.begin(), languages_.end(), [&](const std::string& l) { return languageName(l) == name; }) > 1;
        if (!twice || code.size() < 5) return name;
        name += " (";
        for (char c : code.substr(3)) name += (char)std::toupper((unsigned char)c);
        return name + ")";
    }
    std::string settings() const { return device_.saves + "open-playlink.json"; }
    void save() { writeFile(settings(), Json::object().set("language", language_).set("turn", turn_).dump()); }
    bool polish() const { return language_.compare(0, 2, "pl") == 0; }
    static bool inside(const Rect& r, Vec p) { return p.x >= r.x && p.y >= r.y && p.x < r.right() && p.y < r.bottom(); }
    void turned(float& x, float& y) const { const float o = x; if (turn_ == 1) { x = -y; y = o; } else if (turn_ == 2) { x = y; y = -o; } }

    // The size of the picture as the game sees it.
    void place() {
        Camera* camera = inside_.camera;
        const std::string language = inside_.language;
        inside_ = device_;
        inside_.camera = camera;
        inside_.language = language;
        inside_.chosen = true;
        inside_.turned = turn_;
        if (turn_) std::swap(inside_.width, inside_.height);
        gpu_.turn = turn_;
        gpu_.width = (float)device_.width;
        gpu_.height = (float)device_.height;
        if (camera_) camera_->turn = turn_;
    }

    void begin() {
        inner_.reset();
        machine_.sound.stopAll();
        inside_.language = language_;
        machine_.sound.load(soundFiles(inside_));
        inner_ = createProgram({inside_, gpu_, machine_.sound, machine_.socket});
        last_ = -1;
        age_ = 0;
    }

    void open(Page p) {
        if (page_ == Closed && p != Closed && inner_) {         // the game must not think that anything is still held
            for (Button b : downs_) inner_->button(b, false);
            for (int f : touches_) inner_->touch(f, false, 0, 0);
        }
        downs_.clear();
        touches_.clear();
        page_ = p;
        focus_ = 0;
        if (p == Languages) for (size_t i = 0; i < languages_.size(); ++i) if (languages_[i] == language_) focus_ = (int)i;
        arrange();
    }
    void back() {
        if (page_ == Languages && inner_) open(Main);
        else if (inner_) open(Closed);
        else if (!device_.phone) quit_ = true;
    }

    void press(int way) {
        if (focus_ < 0 || focus_ >= (int)rows_.size()) return;
        switch (rows_[(size_t)focus_].kind) {
            case Language: open(Languages); break;
            case Turn: {
                const int focus = focus_;
                turn_ = (turn_ + way + 3) % 3;
                place();
                if (inner_) inner_->resized(inside_);
                save();
                arrange();
                focus_ = focus;
                break;
            }
            case Address: open(Closed); inner_->button(Button::Address, true); inner_->button(Button::Address, false); break;
            case Resume: open(Closed); break;
            case One: {
                const std::string l = languages_[(size_t)focus_];
                const bool same = inner_ && l == language_;
                language_ = l;
                chosen_ = true;
                save();
                open(Closed);
                if (same) break;
                if (!inner_) begin();
                else if (inner_->playing()) { inner_->leave(); again_ = 0.5f; }
                else begin();
                break;
            }
        }
    }

    void step(int dx, int dy) {
        if (rows_.empty()) return;
        if (page_ == Main) {
            if (dx && rows_[(size_t)focus_].kind == Turn) press(dx);
            focus_ = std::clamp(focus_ + dy, 0, (int)rows_.size() - 1);
            return;
        }
        const int to = focus_ + dx + dy * columns_;
        if (to >= 0 && to < (int)rows_.size() && (!dx || to / columns_ == focus_ / columns_)) focus_ = to;
    }

    // --- the picture

    float unit() const { return (float)std::min(inside_.width, inside_.height) / 720; }

    void arrange() {
        rows_.clear();
        const float u = unit(), w = (float)inside_.width, h = (float)inside_.height - inside_.safeBottom;
        const bool tall = h > w, pl = polish();
        const float top = inside_.safeTop + (tall ? 330 : 205) * u;
        if (page_ == Main) {
            if (languages_.size() > 1) rows_.push_back({Language, pl ? "Język" : "Language", called(language_), {}});
            if (turns_) {
                static const char* const how[2][3] = {{"wide screen", "upright, left side up", "upright, right side up"}, {"poziomo", "pionowo, lewy bok u góry", "pionowo, prawy bok u góry"}};
                rows_.push_back({Turn, pl ? "Obraz" : "Picture", how[pl][turn_], {}});
            }
            if (inner_ && inner_->asksAddress()) rows_.push_back({Address, pl ? "Adres IP PS4" : "IP address of the PS4", "", {}});
            rows_.push_back({Resume, pl ? "Wróć do gry" : "Back to the game", "", {}});
            const float wide = std::min(w - 60 * u, 760 * u);
            for (size_t i = 0; i < rows_.size(); ++i) rows_[i].at = {(w - wide) / 2, top + 20 * u + (float)i * 92 * u, wide, 78 * u};
        } else if (page_ == Languages) {
            columns_ = tall ? 2 : languages_.size() > 12 ? 4 : 3;
            const int lines = ((int)languages_.size() + columns_ - 1) / columns_;
            const float gap = 12 * u, wide = std::min(w - 50 * u, (tall ? 670 : 1180) * u), one = (wide - gap * (float)(columns_ - 1)) / (float)columns_;
            const float high = std::min(72 * u, (h - top - 75 * u) / (float)lines - gap);
            for (size_t i = 0; i < languages_.size(); ++i)
                rows_.push_back({One, called(languages_[i]), "", {(w - wide) / 2 + (float)((int)i % columns_) * (one + gap), top + (float)((int)i / columns_) * (high + gap), one, high}});
        }
    }

    void round(const Rect& r, float radius, uint32_t colour) {
        static constexpr int kSize = 64;
        if (!disc_.texture) {
            std::vector<uint32_t> px(kSize * kSize);
            for (int y = 0; y < kSize; ++y) for (int x = 0; x < kSize; ++x)
                px[(size_t)y * kSize + x] = rgba(1, 1, 1, std::clamp(31.5f - std::hypot((float)x - 31.5f, (float)y - 31.5f), 0.f, 1.f));
            disc_ = painter_.keep("disc", kSize, kSize, px.data());
        }
        static const float half[4] = {0.5f, 0.5f, 0.5f, 0.5f};
        painter_.box(disc_, {}, r, half, radius * 2, radius * 2, colour);
    }

    float write(const std::string& s, float x, float middle, float size, uint32_t colour, Align align = Align::Left) {
        const Vec m = painter_.measure(font_, size, s);
        painter_.text(font_, size, s, {}, {align == Align::Left ? x : align == Align::Centre ? x - m.x / 2 : x - m.x, middle - m.y / 2, m.x + size, m.y * 1.5f}, colour, Align::Left, false);
        return m.x;
    }

    // Our own: a phone that speaks to the television. `s` is its height.
    void phone(float x, float y, float s) {
        const float k = s / 32;
        round({x, y, 18 * k, 32 * k}, 4 * k, kWhite);
        round({x + 2.2f * k, y + 3.8f * k, 13.6f * k, 23.2f * k}, 1.6f * k, kNight);
        round({x + 5 * k, y + 7.5f * k, 8 * k, 8 * k}, 4 * k, kAccentColour);
        round({x + 4.6f * k, y + 19.5f * k, 8.8f * k, 2.8f * k}, 1.4f * k, kWhite);
        round({x + 7 * k, y + 28.7f * k, 4 * k, 1.5f * k}, 0.75f * k, kNight);
    }
    void logo(float cx, float top, float s) {
        const float size = s * 0.62f, a = painter_.measure(font_, size, "Open ").x, b = painter_.measure(font_, size, "Play").x, c = painter_.measure(font_, size, "Link").x;
        const float mark = s * 0.5625f, waves = s * 0.42f, gap = s * 0.16f;
        float x = cx - (mark + waves + gap + a + b + c) / 2;
        phone(x, top, s);
        // Waves from the side of the phone.
        const float ex = x + mark - s * 0.12f, ey = top + s * 0.39f;
        painter_.clip({x + mark + s * 0.06f, ey - s * 0.27f, s, s * 0.54f});
        for (int i = 0; i < 2; ++i) { const float r = s * (0.27f + 0.15f * (float)i); painter_.band({}, ex, ey, r - s * 0.028f, r + s * 0.028f, 48, kAccentColour); }
        painter_.unclip();
        x += mark + waves + gap;
        const float middle = top + s / 2;
        x += write("Open ", x, middle, size, kWhite) ;
        x += write("Play", x, middle, size, kWhite);
        write("Link", x, middle, size, kAccentColour);
    }

    const char* menuButton() const { return device_.device == "Steam Deck" ? "MENU" : device_.nintendo ? "+" : "START"; }

    // A small sign in the corner that opens the menu.
    void sign() {
        if (font_ < 0) return;
        const float u = unit(), high = 46 * u, size = 24 * u, pad = 14 * u;
        const std::string code = lower(language_).substr(0, 2);
        std::string text;
        for (char c : code) text += (char)std::toupper((unsigned char)c);
        const std::string hint = device_.phone || age_ > 10 ? "" : std::string("  ") + menuButton() + (polish() ? " (przytrzymaj)" : " (hold)");
        const float mark = high * 0.62f * 0.5625f, wide = pad * 2.6f + mark + painter_.measure(font_, size, text + hint).x;
        // On a wide screen beside the corner, where games have a button.
        const float over = std::max(0.f, (float)inside_.width - (float)inside_.height * 16 / 9) / 2;
        const Rect r{inside_.width > inside_.height ? over + 124 * u : 10 * u, inside_.safeTop + 10 * u, wide, high};
        sign_ = {r.x - 10 * u, 0, wide + 22 * u, r.bottom() + 12 * u};
        round(r, high / 2, faded(kNight, 0.82f));
        phone(r.x + pad, r.y + high * 0.19f, high * 0.62f);
        const float x = r.x + pad * 1.6f + mark;
        write(hint, x + write(text, x, r.y + high / 2, size, kWhite), r.y + high / 2, size, kSoft);
    }

    void menu() {
        const float u = unit(), w = (float)inside_.width, h = (float)inside_.height, bottom = h - inside_.safeBottom;
        const bool tall = h > w;
        painter_.fill({}, {0, 0, w, h}, inner_ ? faded(kNight, 0.95f) : kNight);
        logo(w / 2, inside_.safeTop + (tall ? 90 : 34) * u, (tall ? 112 : 92) * u);
        const float line = inside_.safeTop + (tall ? 270 : 165) * u;
        if (page_ == Languages) write(inner_ ? (polish() ? "Wybierz język" : "Choose a language") : "Wybierz język  /  Choose a language", w / 2, line, 32 * u, kSoft, Align::Centre);
        else write(kAbout.title, w / 2, line, 30 * u, kSoft, Align::Centre);
        for (size_t i = 0; i < rows_.size(); ++i) {
            const Row& r = rows_[i];
            const bool on = (int)i == focus_ && (pad_ || page_ == Languages);
            const float radius = std::min(16 * u, r.at.h / 2), middle = r.at.y + r.at.h / 2;
            round(r.at, radius, on ? kAccentColour : kPanel);
            const uint32_t ink = on ? kNight : kWhite;
            float size = page_ == Main ? 30 * u : std::min(28 * u, r.at.h * 0.5f);
            if (page_ == Languages) {
                const float wide = painter_.measure(font_, size, r.title).x, room = r.at.w - 24 * u;
                if (wide > room) size *= room / wide;
                write(r.title, r.at.x + r.at.w / 2, middle, size, ink, Align::Centre);
                continue;
            }
            write(r.title, r.at.x + 26 * u, middle, size, ink);
            if (!r.value.empty()) {
                const std::string value = r.kind == Turn ? "\xE2\x80\xB9  " + r.value + "  \xE2\x80\xBA" : r.value;
                write(value, r.at.right() - 26 * u, middle, size * 0.85f, on ? kNight : kSoft, Align::Right);
            }
        }
        if (device_.phone) return;
        const bool letters = device_.nintendo;
        const std::string a = letters ? "A" : "X", b = letters ? "B" : "O";
        std::string foot;
        if (!inner_) foot = std::string("Menu: ") + (tall ? "przytrzymaj / hold  " : "przytrzymaj w dowolnej chwili / hold at any time  ") + menuButton();
        else foot = polish() ? a + " wybór     " + b + " powrót" : a + " select     " + b + " back";
        write(foot, w / 2, bottom - 32 * u, 24 * u, kSoft, Align::Centre);
    }

    Machine machine_;
    System device_, inside_;
    TurnedGpu gpu_;
    std::unique_ptr<TurnedCamera> camera_;
    Painter painter_;
    std::unique_ptr<Program> inner_;
    std::vector<std::string> languages_;
    std::string language_;
    std::vector<Row> rows_;
    Page page_ = Closed;
    Picture disc_;
    Rect sign_;
    Vec pressed_, at_;
    std::set<int> mine_, touches_;          // fingers: of this menu, of the game
    std::set<Button> downs_;
    int font_ = -1, turn_ = 0, focus_ = 0, columns_ = 1;
    double last_ = -1;
    float held_ = -1, again_ = 0, age_ = 0, idle_ = 0;
    bool turns_ = false, chosen_ = false, pad_ = true, moved_ = false, quit_ = false, signed_ = false;
};

} // namespace

std::unique_ptr<Program> createShell(const Machine& m) { return std::make_unique<Shell>(m); }

} // namespace playlink
