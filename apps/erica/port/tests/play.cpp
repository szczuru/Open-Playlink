// Plays through the application with a made-up PS4 and checks what each side receives.
//   play                                       only the protocol: needs no files
//   play <data folder> [out] [switch|vita|phone] [language]
//                                              all screens, with the files made from an APK; pictures of them go to `out`
#include "../core/front.hpp"
#include "../../../../shared/platform/common/raster.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../../../knowledge-is-power/port/third_party/stb_image_write.h"
#pragma GCC diagnostic pop

using namespace erica;
using namespace playlink;
using erica::Connect;

static int checks = 0, failures = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; printf("line %d: %s\n", __LINE__, #x); } } while (0)

static constexpr uint32_t kPs4 = 0xC0A80110, kMe = 0xC0A80122;

struct Net {
    bool reachable = true, open = false, slow = false;
    int tries = 0, probes = 0;
    uint32_t ip = 0;
    std::string up, down;
    std::deque<std::string> found;
} net;

struct Tcp : ITcp {
    bool connect(uint32_t ip, int port) override {
        CHECK(port == 12100);
        ++net.tries;
        net.ip = ip;
        net.up.clear(); net.down.clear();
        return net.open = net.reachable;
    }
    State state() override { return net.open ? Open : Closed; }
    int send(const uint8_t* d, int n) override { if (net.slow) n = std::min(n, 7); net.up.append((const char*)d, (size_t)n); return n; }
    int receive(uint8_t* d, int n) override {
        n = std::min({n, (int)net.down.size(), net.slow ? 5 : 1 << 30});
        std::memcpy(d, net.down.data(), (size_t)n);
        net.down.erase(0, (size_t)n);
        return n;
    }
    void close() override { net.open = false; }
};
std::unique_ptr<ITcp> playlink::createTcp() { return std::make_unique<Tcp>(); }

struct Socket : IUdp {
    bool open(int) override { return true; }
    void close() override {}
    bool sendTo(uint32_t, int port, const uint8_t*, int) override { CHECK(port == 987); ++net.probes; return true; }
    int receive(uint8_t* b, int room, uint32_t& ip) override {
        if (net.found.empty()) return 0;
        const std::string s = net.found.front();
        net.found.pop_front();
        ip = kPs4 + (uint32_t)net.found.size();
        const int n = std::min(room, (int)s.size());
        std::memcpy(b, s.data(), (size_t)n);
        return n;
    }
};

static int number(const std::string& s, size_t at) { int32_t v = 0; if (at + 4 <= s.size()) std::memcpy(&v, s.data() + at, 4); else CHECK(!"a number inside"); return v; }
static void put(std::string& s, int v) { s.append((const char*)&v, 4); }
static void half(std::string& s, float v) { const int whole = (int)std::floor(v), part = (int)std::lround((v - (float)whole) * 65535); s += (char)whole; s += (char)(whole >> 8); s += (char)part; s += (char)(part >> 8); }

// The side of the game.
struct Console {
    struct Finger { int phase, id, x, y; };
    int consoles = 1, joins = 0, answer = 0, alive = 0, pauses = 0, frames = 0, byes = 0;
    bool here = true, quiet = false;
    std::vector<Finger> fingers;
    std::map<int, bool> on;                                 // fingers that are down
    std::vector<std::array<int, 3>> turns;
    std::string about;
    double found = 0, told = 0;
    struct Item { int id; float x, y, dx, dy; };
    std::vector<Item> swipes, scrubs;
    int scrubType = 1, wipe = 0, choices = 0, tap = 0;

    static void send(int id, const std::string& body) { std::string p; put(p, 8 + (int)body.size()); put(p, id); net.down += p + body; }
    void wants() {
        std::string b;
        put(b, 77);
        put(b, (int)swipes.size());
        for (auto& i : swipes) { put(b, i.id); half(b, i.x); half(b, i.y); half(b, i.dx); half(b, i.dy); b += "name"; b += '\0'; }
        put(b, scrubType);
        put(b, (int)scrubs.size());
        for (auto& i : scrubs) { put(b, i.id); put(b, 1); half(b, i.x); half(b, i.y); half(b, i.dx); half(b, i.dy); }
        put(b, wipe); put(b, choices); put(b, tap);
        b += "network"; b += '\0';
        send(0x800, b);
    }
    void clear() { swipes.clear(); scrubs.clear(); wipe = choices = tap = 0; }
    void tick(double t) {
        if (t > found) {
            net.found.clear();
            found = t + 1;
            for (int i = here ? consoles : 0; i--;) net.found.push_back("HTTP/1.1 200 Ok\nhost-id:1234567890AB\nhost-type:PS4\nhost-name:PS4-" + std::to_string(932 + i) + "\nhost-request-port:997\n");
        }
        while (net.up.size() >= 8) {
            const int n = number(net.up, 0);
            CHECK(n >= 8 && n < 5000);
            if (n < 8 || (int)net.up.size() < n) break;
            hear(net.up.substr(0, (size_t)n));
            net.up.erase(0, (size_t)n);
        }
        if (net.open && joins && !quiet && t > told) { told = t + 0.1; wants(); }
    }
    void hear(const std::string& p) {
        const int id = number(p, 4);
        if (id == 0) {
            CHECK(p.size() == 12 && p[8] == 0 && p[10] == 1);
            std::string b;
            put(b, answer); put(b, 1 << 16);
            send(0, b);
            if (answer == 0 || answer == 2) { ++joins; on.clear(); } else ++byes;
        } else if (id == 1) { ++byes; }
        else if (id == 2054) { CHECK(number(p, 8) == (int)p.size() - 12 && p.back() == 0); about = p.substr(12); }
        else {
            CHECK(id == 0x800 && p.size() > 8);
            ++frames;
            for (size_t at = 8; at < p.size();) {
                const int n = number(p, at), kind = number(p, at + 4);
                CHECK(n >= 8 && at + (size_t)n <= p.size());
                if (n < 8) return;
                if (kind == 512) {
                    CHECK(n == 24);
                    const Finger f{number(p, at + 8), number(p, at + 12), number(p, at + 16), number(p, at + 20)};
                    CHECK(f.phase == 0 ? !on[f.id] : on[f.id]);
                    on[f.id] = f.phase != 2;
                    fingers.push_back(f);
                } else if (kind == 1024) { CHECK(n == 24 && number(p, at + 8) == 0); turns.push_back({number(p, at + 12), number(p, at + 16), number(p, at + 20)}); }
                else if (kind == 1026) { CHECK(n == 8); ++alive; }
                else if (kind == 1025) { CHECK(n == 12 && number(p, at + 8) == 0); ++pauses; }
                else CHECK(!"a known kind");
                at += (size_t)n;
            }
        }
    }
    int down() const { int n = 0; for (auto& f : on) n += f.second; return n; }
};

static bool close(float a, float b, float by = 0.002f) { return std::fabs(a - b) < by; }

static void protocol() {
    float o = 0;
    Place p = place(960, 540, 1920, 1080, true, o);
    CHECK(p.x == 960 && p.y == 540);
    p = place(0, 0, 1080, 1920, true, o);                   // upright: the width is the width of the TV, the height more than its height
    CHECK(p.x == 0 && p.y == -419);
    p = place(1080, 1920, 1080, 1920, true, o);
    CHECK(p.x == 1920 && p.y == 1499);
    p = place(1920, 0, 1920, 1080, true, o);
    CHECK(p.x == 2666 && p.y == 0);
    CHECK(place(960, 0, 960, 544, true, o).x == 2666);

    Compass c;
    Motion m;
    m.gravity[2] = -1;
    c.feel(m, 0.02f);
    CHECK(close(c.azimuth, 0) && close(c.pitch, 0) && close(c.roll, 0));
    m.turn[2] = 1;                                          // on a table, counterclockwise: Android counts the other way
    for (int i = 0; i < 50; ++i) c.feel(m, 0.02f);
    CHECK(close(c.azimuth, -1, 0.01f) && close(c.pitch, 0));
    m.turn[2] = 0; m.gravity[1] = -std::sin(0.5f); m.gravity[2] = -std::cos(0.5f);      // its top lifted
    c.feel(m, 0.02f);
    CHECK(close(c.pitch, -0.5f) && close(c.roll, 0) && close(c.azimuth, -1, 0.1f));
    m.gravity[1] = 0; m.gravity[0] = std::sin(0.5f);        // its right side down
    c.feel(m, 0.02f);
    CHECK(close(c.roll, 0.5f) && close(c.pitch, 0));
    for (int i = 0; i < 1000; ++i) { for (float& v : m.gravity) v = (float)(rand() % 200 - 100) / 100; for (float& v : m.turn) v = (float)(rand() % 200 - 100) / 10; c.feel(m, 0.25f); CHECK(std::isfinite(c.azimuth + c.pitch + c.roll)); }

    for (const bool slow : {false, true}) {
        net = {};
        net.slow = slow;
        Console ps4;
        Tcp tcp;
        Link link(tcp);
        link.device = "{\"model\": \"test\"}";
        double t = 50;
        auto run = [&](double s) { for (const double end = t + s; t < end; t += 1 / 60.0) { ps4.tick(t); link.tick(t); link.flush(); } };
        link.tick(t);
        link.connect(kPs4);
        run(1);
        CHECK(link.state() == Link::Playing && ps4.joins == 1 && ps4.about == link.device + '\0');
        ps4.swipes = {{5, 0.25f, 0.75f, 1, -0.5f}};
        ps4.scrubs = {{6, 0.5f, -0.25f, 0.5f, 1}, {7, 1, 1, 0, 0}};
        ps4.scrubType = 2; ps4.wipe = 1; ps4.choices = 3; ps4.tap = 2;
        run(3);
        const Wanted& w = link.wanted();
        CHECK(w.swipes.size() == 1 && w.scrubs.size() == 2 && w.scrubType == 2 && w.wipe && w.choices == 3 && w.tap == 2);
        if (w.swipes.size() == 1) CHECK(w.swipes[0].id == 5 && close(w.swipes[0].x, 0.25f) && close(w.swipes[0].y, 0.75f) && close(w.swipes[0].dx, 1) && close(w.swipes[0].dy, 0.5f));
        if (w.scrubs.size() == 2) CHECK(w.scrubs[0].id == 6 && close(w.scrubs[0].y, -0.25f) && close(w.scrubs[0].dx, 1) && close(w.scrubs[0].dy, 0.5f));
        ps4.quiet = true;
        run(0.5);
        net.down.clear();
        { std::string b; put(b, 0); put(b, 0); Console::send(0x801, b); }
        { std::string b; put(b, 0); put(b, 0); Console::send(0x803, b); }
        { std::string b; put(b, 0); put(b, 1000); Console::send(0x801, b); }        // less than it says: ignored
        run(1);
        CHECK(w.swipes.empty() && !w.wipe && w.scrubs.size() == 2 && w.choices == 3);
        ps4.quiet = false;

        link.finger(0, Link::Down, 640, 360, 1280, 720); link.finger(1, Link::Down, 10, 10, 1280, 720); run(0.1);
        link.finger(0, Link::Move, 640.1f, 360.1f, 1280, 720); run(0.1);
        CHECK(ps4.fingers.size() == 2 && ps4.fingers[0].x == 960 && ps4.fingers[0].y == 540);
        link.finger(0, Link::Move, 700, 360, 1280, 720); link.finger(0, Link::Up, 700, 360, 1280, 720); link.finger(1, Link::Up, 10, 10, 1280, 720); link.finger(3, Link::Move, 10, 10, 1280, 720); run(0.5);
        CHECK(ps4.fingers.size() == 5 && ps4.down() == 0);
        link.rotation(-1, 0.5f, 3); run(0.1); link.rotation(-1, 0.5f, 3); run(0.2);
        CHECK(ps4.turns.size() == 1 && ps4.turns[0][0] == -10000000 && ps4.turns[0][1] == 5000000);
        link.muted = true; link.finger(0, Link::Down, 640, 360, 1280, 720); link.finger(0, Link::Up, 640, 360, 1280, 720); link.muted = false; link.pause(); run(0.5);
        CHECK(ps4.fingers.size() == 5 && ps4.pauses == 1);
        const int before = ps4.frames, alive = ps4.alive;
        run(11);
        CHECK(ps4.alive == alive + 2 && ps4.frames == before + 2);
        ps4.quiet = true;
        run(14); CHECK(link.state() == Link::Playing);
        run(2); CHECK(link.state() == Link::Idle);

        // Not there; then there; then full.
        ps4 = {};
        net.reachable = false; net.tries = 0;
        link.connect(kPs4); run(10);
        CHECK(link.state() == Link::Connecting && net.tries >= 8 && net.tries <= 11 && link.trying() > 9);
        net.reachable = true; ps4.answer = 1; run(5);
        CHECK(link.state() == Link::Connecting && ps4.byes >= 3 && ps4.byes < 7);
        ps4.answer = 2; run(2);
        CHECK(link.state() == Link::Playing);
        ps4.byes = 0; net.slow = false; link.disconnect();
        CHECK(link.state() == Link::Idle && net.up.size() >= 8 && number(net.up, net.up.size() - 8) == 8 && number(net.up, net.up.size() - 4) == 1);
        net.reachable = false; link.connect(kPs4); run(31);
        CHECK(link.state() == Link::Idle);
        net.reachable = true; link.connect(kPs4); run(1); net.down = std::string(64, '\xFF'); run(0.5);
        CHECK(link.state() == Link::Idle);
        ps4 = {}; link.connect(kPs4); run(1); CHECK(link.state() == Link::Playing);
        net.open = false; run(0.1); CHECK(link.state() == Link::Idle);
    }
}

struct Silent : Sound {
    void play(const std::string&, float, bool) override {}
    void stop(const std::string&) override {}
    void stopAll() override {}
};

struct Player {
    Console ps4;
    Raster gpu;
    Silent sound;
    System system;
    std::unique_ptr<Program> app;
    std::vector<uint32_t> screen;
    std::string out, prefix;
    double t = 0;
    float stick[4] = {};
    Motion held;

    Player(const std::string& data, const std::string& o, int w, int h, bool phone, const std::string& p, const char* language) : out(o), prefix(p) {
        net = {};
        system.data = data;
        system.saves = o + "/saves-" + p + "/";
        system.width = w;
        system.height = h;
        system.phone = phone;
        system.nintendo = w == 1280;
        system.device = "test";
        system.language = language;
        system.ip = kMe;
        system.mask = 0xFFFFFF00;
        system.pictureMemory = 80u << 20;
        remove((system.saves + "settings.json").c_str());
        screen.resize((size_t)w * h);
        held.gravity[2] = -1;
        app = createProgram({system, gpu, sound, [] { return std::make_unique<Socket>(); }});
    }
    void run(double s, bool draw = true) {
        for (const double end = t + s; t < end; t += 1 / 30.0) {
            ps4.tick(t);
            held.gravity[0] = 0.2f * (float)std::sin(t);
            app->motion(held);
            app->sticks(stick[0], stick[1], stick[2], stick[3]);
            app->stick(stick[0], stick[1], 1 / 30.f);
            app->update(t);
            if (!draw) continue;
            app->draw();
            if (t + 1 / 30.0 < end) gpu.drop(); else { gpu.again(); gpu.finish(screen.data(), system.width, system.height, system.width); }
        }
    }
    void shot(const char* name) { if (!out.empty()) stbi_write_png((out + "/" + prefix + name + ".png").c_str(), system.width, system.height, 4, screen.data(), system.width * 4); }
    void press(Button b, double hold = 0.1) { app->button(b, true); run(hold); app->button(b, false); run(0.1); }
    void at(bool down, float x, float y, int finger = 0) { app->touch(finger, down, x * (float)system.width, y * (float)system.height); }
    void tap(float x, float y) { at(true, x, y); run(0.1); at(false, x, y); run(0.1); }
};

static void screens(const std::string& data, const std::string& out, int w, int h, bool phone, const std::string& prefix, const char* language) {
    Player p(data, out, w, h, phone, prefix, language);
    p.ps4.here = false;
    p.run(2); p.shot("01-presents");
    p.run(4); p.shot("02-developer");
    p.run(3); p.shot("03-begin");
    CHECK(net.probes == 0);
    if (phone) p.tap(0.5f, 0.375f); else p.press(Button::Accept);
    p.run(3); p.shot("04-search"); CHECK(net.probes > 0);
    p.run(13); p.shot("05-none");
    TextRequest r;
    if (phone) p.tap(0.5f, 0.955f); else p.press(Button::Address);
    CHECK(p.app->textWanted(r) && r.address && !p.app->textWanted(r));
    p.app->entered("300.1.1.1", true); p.run(0.2); CHECK(net.tries == 0);
    p.app->entered("", false); p.run(0.2); CHECK(net.tries == 0);
    p.ps4.consoles = 3; p.ps4.here = true;
    p.run(3); p.shot("06-list");
    CHECK(net.tries == 0);
    if (!phone) { p.press(Button::Down); p.press(Button::Down); p.press(Button::Down); p.press(Button::Up); p.shot("07-second"); }

    // One that does not answer, then back.
    net.reachable = false;
    if (phone) p.tap(0.5f, 0.42f); else p.press(Button::Accept);
    CHECK(net.tries > 0 && p.app->playing());
    p.run(7); p.shot("08-start-erica");
    p.run(26); CHECK(!p.app->playing());
    net.reachable = true;
    p.ps4.consoles = 1; p.run(8);                           // was chosen by hand before: is not taken by itself
    CHECK(!p.app->playing());
    p.app->entered("192.168.1.16", true); p.run(1);
    CHECK(p.app->playing() && net.ip == kPs4 && p.ps4.joins == 1);

    // The game.
    p.run(1); p.shot("10-nothing");
    CHECK(p.ps4.turns.size() > 10);
    p.ps4.tap = 1; p.run(2); p.shot("11-tap");
    p.ps4.tap = 2; p.run(4); p.shot("12-explore");
    p.ps4.tap = 3; p.run(4); p.shot("13-exit");
    p.ps4.fingers.clear();
    if (!phone) {
        p.press(Button::Accept); p.run(0.5);                // two fingers, down
        CHECK(p.ps4.fingers.size() > 6 && p.ps4.down() == 0 && p.ps4.on.size() == 2 && p.ps4.fingers.back().y > p.ps4.fingers.front().y + 200);
    }
    p.ps4.clear(); p.ps4.choices = 2; p.run(4); p.shot("14-choices");
    p.ps4.clear(); p.ps4.swipes = {{1, 0.3f, 0.5f, 1, 0}, {2, 0.7f, 0.5f, 0, 1}}; p.run(4); p.shot("15-swipes");
    p.ps4.clear(); p.ps4.scrubs = {{1, 0.5f, 0.5f, 0, 1}, {2, 0.5f, 0.5f, 1, 0}}; p.run(4); p.shot("16-scrubs");
    p.ps4.clear(); p.ps4.scrubType = 2; p.ps4.scrubs = {{3, 0.35f, 0.5f, 0, 1}, {4, 0.65f, 0.5f, 0, -1}}; p.run(4); p.shot("17-pinch");
    p.ps4.clear(); p.ps4.wipe = 1; p.run(4); p.shot("18-wipe");
    p.ps4.clear();

    auto& f = p.ps4.fingers;
    if (!phone) {
        // The finger under the left stick.
        f.clear();
        p.press(Button::Accept); CHECK(f.size() == 2 && f[0].x == 960 && f[0].y == 540 && f[1].phase == 2);
        f.clear();
        p.app->button(Button::Accept, true); p.stick[0] = 0.6f; p.run(0.5); p.shot("20-finger"); p.stick[0] = 0; p.app->button(Button::Accept, false); p.run(0.2);
        CHECK(f.size() > 10 && f.back().phase == 2 && f.back().x > f.front().x + 500 && f.back().y == f.front().y && p.ps4.down() == 0);
        f.clear();
        p.app->button(Button::RightShoulder, true); p.app->button(Button::Accept, true); p.run(0.2); CHECK(p.ps4.down() == 2); p.shot("21-two");
        p.app->button(Button::RightShoulder, false); p.run(0.1); CHECK(p.ps4.down() == 1);
        p.app->button(Button::Accept, false); p.run(0.1); CHECK(p.ps4.down() == 0);
        p.stick[0] = -0.6f; p.run(0.5); p.stick[0] = 0;
        // A short push of the right stick is a whole swipe, and does not come back with the stick.
        for (const bool held : {false, true}) {
            f.clear();
            p.stick[3] = -1; p.run(held ? 1 : 0.06); p.stick[3] = -0.3f; p.run(0.04); p.stick[3] = 0;
            if (held) CHECK(p.ps4.down() == 1);
            p.run(0.6);
            CHECK(f.size() > 3 && p.ps4.down() == 0 && f.back().y < f.front().y - 200 && std::abs(f.back().x - f.front().x) < 3);
            for (size_t i = 1; i < f.size(); ++i) CHECK(f[i].y <= f[i - 1].y);
        }
        f.clear(); p.press(Button::Right); p.run(0.5); CHECK(f.size() > 3 && f.back().x > f.front().x + 300 && p.ps4.down() == 0);
        // Two fingers against each other.
        f.clear(); p.app->button(Button::LeftShoulder, true); p.stick[2] = 1; p.run(0.1); p.shot("22-pinch"); p.run(0.4); p.stick[2] = 0; p.run(0.4); p.app->button(Button::LeftShoulder, false);
        CHECK(p.ps4.down() == 0 && f.size() > 6 && std::abs(f[f.size() - 1].x - f[f.size() - 2].x) > std::abs(f[0].x - f[1].x) + 500);
        const int pauses = p.ps4.pauses;
        p.press(Button::Menu); CHECK(p.ps4.pauses == pauses + 1);
    }
    // Real fingers, and the button for the pause under one of them.
    f.clear();
    p.at(true, 0.5f, 0.5f); p.run(0.1); p.at(true, 0.6f, 0.5f); p.run(0.1); p.at(true, 0.2f, 0.7f, 1); p.run(0.1); p.at(false, 0, 0); p.at(false, 0, 0, 1); p.run(0.1);
    CHECK(f.size() == 5 && p.ps4.down() == 0 && f[0].x == 960);
    p.shot("23-touched");
    f.clear();
    const int pauses = p.ps4.pauses;
    p.at(true, 0.93f, phone ? 0.06f : 0.1f); p.run(0.1); p.at(true, 0.5f, 0.5f, 1); p.run(0.1); p.at(false, 0, 0, 1); p.at(false, 0, 0); p.run(0.2);
    CHECK(f.empty() && p.ps4.pauses == pauses + 1);
    p.tap(0.5f, 0.5f); CHECK(f.size() == 2);

    // Asleep and awake again: the same console once more. The game ends: the search.
    net.open = false; p.app->wake(); p.run(2);
    CHECK(p.app->playing() && p.ps4.joins == 2);
    p.ps4.here = false; net.open = false; p.run(1); CHECK(!p.app->playing()); p.shot("24-lost");
    p.run(1);
    if (!phone) { p.press(Button::Back); CHECK(p.app->quitting()); }
    p.app->leave();
    // Anything in any order.
    srand(5);
    p.ps4 = {}; p.ps4.consoles = 2;
    for (int i = 0; i < 1500; ++i) {
        const int what = rand() % 12;
        if (what < 5) p.app->button((Button)(rand() % 12), rand() % 2);
        else if (what < 8) p.app->touch(rand() % 3, rand() % 2, (float)(rand() % w), (float)(rand() % h));
        else if (what < 10) p.stick[rand() % 4] = (float)(rand() % 3 - 1);
        else if (rand() % 20 == 0) net.open = false;
        else if (rand() % 20 == 0) p.app->entered("192.168.1.16", true);
        else { p.ps4.tap = rand() % 5; p.ps4.choices = rand() % 2; }
        p.run(0.05, i % 5 == 0);
    }
    CHECK(p.ps4.joins > 0 && p.ps4.frames > 100);
}

int main(int argc, char** argv) {
    protocol();
    if (argc > 1) {
        const std::string out = argc > 2 ? argv[2] : "", device = argc > 3 ? argv[3] : "switch";
        const char* language = argc > 4 ? argv[4] : "pl";
        if (device == "switch") screens(argv[1], out, 1280, 720, false, "s-", language);
        if (device == "vita") screens(argv[1], out, 960, 544, false, "v-", language);
        if (device == "phone") screens(argv[1], out, 750, 1624, true, "i-", language);
    }
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
