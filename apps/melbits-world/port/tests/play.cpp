// Plays through the application with a made-up PS4 and checks what each side receives.
//   play                                       only the protocol: needs no files
//   play <data folder> [out] [switch|vita|phone|upright|upright2|blind] [language or number]
//                                              all screens, with the files made from an APK; pictures of them go to `out`
#include "../core/client.hpp"
#include "../../../../shared/platform/common/raster.hpp"
#include "../../../knowledge-is-power/port/platform/common/camera.hpp"

#include <algorithm>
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

using namespace melbits;
using namespace playlink;
using melbits::Back;
using melbits::Placed;

static int checks = 0, failures = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; printf("line %d: %s\n", __LINE__, #x); } } while (0)

static constexpr uint32_t kPs4 = 0xC0A80110, kMe = 0xC0A80122;

static struct Net {
    int loss = 0, probes = 0;
    bool present = true, reachable = true, newer = false;
    std::deque<Bytes> toServer, toClient, found;
} net;

static Bytes place(uint32_t ip) { Place p; p.state = net.newer ? Place::Newer : Place::Good; p.version = net.newer ? 5 : 1; p.ip = ip; p.bits = 24; p.flags = 1; return writePlace(p); }

struct Socket : kip::IUdp {
    bool server, game = false;
    explicit Socket(bool s) : server(s) {}
    bool open(int) override { return true; }
    void close() override {}
    bool sendTo(uint32_t ip, int port, const uint8_t* d, int n) override {
        if (!server && port == kSearchPort) {
            ++net.probes;
            if (net.present && net.found.empty() && (ip == kPs4 || (ip & 255) == 255)) { Bytes b = place(kPs4); b.insert(b.begin(), {0x10, 0x7E}); net.found.push_back(b); }
            return true;
        }
        game = true;
        if (!server) CHECK(ip == kPs4 && port == kPort);
        if (!net.reachable || rand() % 100 < net.loss) return true;
        (server ? net.toClient : net.toServer).emplace_back(d, d + n);
        return true;
    }
    int receive(uint8_t* b, int room, uint32_t& ip) override {
        auto& q = server ? net.toServer : game ? net.toClient : net.found;
        if (q.empty()) return 0;
        const Bytes s = q.front();
        q.pop_front();
        ip = server ? kMe : kPs4;
        const int n = std::min(room, (int)s.size());
        std::memcpy(b, s.data(), (size_t)n);
        return n;
    }
};

// The side of the console.
struct Console {
    Socket socket{true};
    Unet unet{socket};
    Unframer frames;
    struct Got { int message; Bytes data; };
    std::vector<Got> got;
    int connects = 0, gone = 0;
    uint32_t says = kPs4;                                   // the address in its greeting

    Console() { unet.random = [](void* to, size_t n) { for (size_t i = 0; i < n; ++i) ((uint8_t*)to)[i] = (uint8_t)rand(); }; unet.listen(melbits::network()); }
    void put(int type, const Bytes& b = {}) { for (Bytes& p : frame(type, b, kMost)) unet.send(0, std::move(p)); }
    void player(int index, bool ask, bool first) {
        Writer w;
        w.packed((uint32_t)index);
        for (float v : {0.0f, 0.8f, 0.82f, 1.f, 0.08f, 0.08f, 0.08f, 0.f}) w.real(v);
        put(PlayerIndex, w.u8(ask).u8(first).data);
    }
    void menu(const std::string& json, bool first = false) { put(ShowMelbitsMenu, Writer().string(json).u8(first).data); }
    void game(const std::string& roles, bool master) { put(StartGame, Writer().string(roles).u8(master).data); }
    void tick(double t) {
        unet.tick(t);
        Unet::Event e;
        while (unet.next(e)) {
            if (e.kind == Unet::Event::Connected) { ++connects; frames.clear(); put(Welcome, Writer().bytes(place(says)).data); }
            else if (e.kind == Unet::Event::Disconnected) { ++gone; unet.listen(melbits::network()); }
            else {
                std::vector<Unframer::Message> in;
                CHECK(frames.take(e.data, in));
                for (auto& m : in) got.push_back({m.type, m.data});
            }
        }
    }
    int count(int message) const { int n = 0; for (auto& g : got) n += g.message == message; return n; }
    const Bytes* last(int message) const { for (size_t i = got.size(); i--;) if (got[i].message == message) return &got[i].data; return nullptr; }
};

static void protocol(int loss) {
    net = {};
    net.loss = loss;
    Console ps4;
    Socket search(false), udp(false);
    Finder finder(search);
    Unet unet(udp);
    unet.random = [](void* to, size_t n) { for (size_t i = 0; i < n; ++i) ((uint8_t*)to)[i] = (uint8_t)rand(); };
    Link link(unet, finder);
    double t = 100;
    if (getenv("LOUD")) link.log = [&t](const std::string& s) { printf("%.2f %s\n", t, s.c_str()); };
    std::vector<Link::Event> events;
    auto run = [&](double s) { for (const double end = t + s; t < end; t += 1 / 60.0) { ps4.tick(t); link.tick(t); Link::Event e; while (link.next(e)) events.push_back(e); } };
    link.tick(t);
    link.begin();
    for (int i = 0; i < 40 && link.stage() != Link::Joined; ++i) { run(1); if (link.stage() == Link::Off) link.begin(); }
    CHECK(link.stage() == Link::Joined && link.address() == kPs4 && link.last == kPs4 && net.probes > 0);
    CHECK(events.size() == 1 && events[0].type == Link::Event::Opened);
    events.clear();
    ps4.player(2, true, false);
    ps4.menu("{\"album\":{\"text\":\"" + std::string(5000, 'x') + "\"}}");
    for (int i = 0; i < 40; ++i) ps4.put(DeadFeedback, Writer().packed((uint32_t)i).data);
    run(12);
    CHECK(events.size() == 42 && events[0].message == PlayerIndex && events[1].message == ShowMelbitsMenu && events[1].data.size() > 5000);
    for (size_t i = 2; i < events.size(); ++i) { Reader r(events[i].data); CHECK(r.packed() == i - 2 && r.left() == 0); }
    // A photo, and things that must come in order.
    ps4.got.clear();
    Bytes photo(20000);
    for (auto& b : photo) b = (uint8_t)rand();
    link.send(PlayerProfile, Writer().string("me").string("Zo\xC3\xA9").packed(0).u8(1).bytes(photo).data);
    for (int i = 0; i < 50; ++i) link.send(OptionSelected, Writer().packed((uint32_t)i).u8(1).data);
    run(15);
    CHECK(ps4.count(PlayerProfile) == 1 && ps4.count(OptionSelected) == 50);
    if (const Bytes* b = ps4.last(PlayerProfile)) { Reader r(*b); CHECK(r.string() == "me" && r.string() == "Zo\xC3\xA9" && r.packed() == 0 && r.u8() == 1 && r.bytes() == photo && r.left() == 0); }
    int next = 0;
    for (auto& g : ps4.got) if (g.message == OptionSelected) { Reader r(g.data); CHECK((int)r.packed() == next++); }
    // What is repeated: the last state arrives even when much is lost.
    for (int i = 0; i < 30; ++i) { link.input(WheelSpun, Writer().packed(0).packed((uint32_t)i).data); run(0.067); }
    run(2);
    CHECK(ps4.count(WheelSpun) >= 20);
    if (const Bytes* b = ps4.last(WheelSpun)) { Reader r(*b); r.packed(); CHECK(r.packed() == 29); }
    const int before = ps4.count(WheelSpun);
    run(2);
    CHECK(ps4.count(WheelSpun) == before);
    // Nonsense must do no harm.
    for (int i = 0; i < 300; ++i) {
        Bytes b((size_t)(rand() % 40));
        for (auto& c : b) c = (uint8_t)rand();
        ps4.put(i % 2 ? 48 + rand() % 60 : 32000 + rand() % 3, b);
        run(0.05);
    }
    run(5);
    CHECK(link.stage() == Link::Joined);
    for (int i = 0; i < 3000; ++i) {
        Bytes b((size_t)(rand() % 90));
        for (auto& c : b) c = (uint8_t)rand();
        readPlace(b.data(), b.size());
        Place p; answer(b.data(), b.size(), p);
        Dna d; Reader r(b); readDna(r, d);
        Unframer u; std::vector<Unframer::Message> m; u.take(b, m);
    }
    link.disconnect();
    run(8);
    CHECK(link.stage() == Link::Off && ps4.gone == 1);

    // Nobody there; one that is too new; one with another address.
    const auto fails = [&](Link::Failure f) { events.clear(); link.begin(); for (int i = 0; i < 100 && link.stage() != Link::Off; ++i) run(1); run(0.1); return events.size() == 1 && events[0].type == Link::Event::Failed && events[0].failure == f; };
    net.present = net.reachable = false;
    link.last = 0;
    CHECK(fails(Link::NotFound));
    net.present = true;
    CHECK(fails(Link::NoAnswer));
    net.newer = true;
    net.found.clear();
    CHECK(fails(Link::OldApp));
    if (!loss) {
        net.newer = false;
        net.found.clear();
        net.reachable = true;
        ps4.says = kPs4 + 1;
        CHECK(fails(Link::NoGreeting));
    }
    link.wifi = [] { return false; };
    CHECK(fails(Link::NoWifi));
}

struct Heard : Sound {
    std::vector<std::string> names;
    void play(const std::string& n, float, bool) override { names.push_back(n); }
    void stop(const std::string&) override {}
    void stopAll() override {}
};

struct Lens : kip::Camera {
    bool on = false, broken = false;
    void start() override { on = true; }
    void stop() override { on = false; }
    bool failed() override { return broken; }
    bool frame(std::vector<uint32_t>& px) override {
        if (!on || broken) return false;
        px.resize((size_t)live * live);
        for (int y = 0; y < live; ++y) for (int x = 0; x < live; ++x) px[(size_t)y * live + x] = 0xFF000000u | (uint32_t)(x * 255 / live) | (uint32_t)(y * 255 / live) << 8 | (((x / 40 + y / 40) & 1) ? 0x600000u : 0);
        return true;
    }
};

struct Player {
    Console ps4;
    Raster gpu;
    Heard sound;
    Lens lens;
    System system;
    std::unique_ptr<Program> app;
    std::vector<uint32_t> screen;
    std::vector<int> buzz;
    std::string out, prefix;
    kip::Json models;
    double t = 0, spent = 0, worst = 0;
    int pictures = 0;
    Motion move{{0, 0, -1}, {0, 0, -1}};
    bool moves = true, flat = false;

    Player(const std::string& data, const std::string& o, int w, int h, bool phone, const std::string& p, const char* language, bool camera = true, const std::string& saved = "", int turned = 0) : out(o), prefix(p) {
        system.data = data;
        system.saves = o + "/saves-" + p + "/";
        system.width = w;
        system.height = h;
        system.phone = phone;
        system.turned = turned;
        system.nintendo = w == 1280;
        system.device = "test";
        system.language = language;
        system.ip = kMe;
        system.mask = 0xFFFFFF00;
        system.pictureMemory = 80u << 20;
        system.random = [](void* to, size_t n) { for (size_t i = 0; i < n; ++i) ((uint8_t*)to)[i] = (uint8_t)rand(); };
        system.vibrate = [this](int ms) { if (ms) buzz.push_back(ms); };
        system.camera = camera ? &lens : nullptr;
        remove((system.saves + "settings.json").c_str());
        if (!saved.empty()) writeFile(system.saves + "settings.json", saved);
        std::vector<uint8_t> b;
        if (readFile(data + "models.json", b)) models = kip::Json::parse((const char*)b.data(), b.size());
        screen.resize((size_t)w * h);
        soundFiles(system);
        app = createProgram({system, gpu, sound, [] { return std::make_unique<Socket>(false); }});
    }
    kip::Json saved() { std::vector<uint8_t> b; readFile(system.saves + "settings.json", b); return kip::Json::parse((const char*)b.data(), b.size()); }
    void run(double s) {
        for (const double end = t + s; t < end; t += 1 / 30.0) {
            ps4.tick(t);
            if (moves) app->motion(move);
            app->update(t);
            app->draw();
            gpu.finish(screen.data(), system.width, system.height, system.width);
        }
    }
    void hold(float x, float y, float z) { const float l = std::sqrt(x * x + y * y + z * z); move = {{x / l, y / l, z / l}, {x / l, y / l, z / l}}; }
    void shake(double s) { const Motion was = move; for (const double end = t + s; t < end;) { move.acceleration[0] = (int)(t * 15) % 2 ? 2.f : -2.f; run(0.03); } move = was; }
    void shot(const std::string& name) { run(0.04); if (!out.empty()) stbi_write_png((out + "/" + prefix + name + ".png").c_str(), system.width, system.height, 4, screen.data(), system.width * 4); }
    // Two controls: an upright console is laid down again, and its cross means what is printed on it. The menu around the game gives it as the picture stands.
    Button asHeld(Button b) const {
        static const Button round[4] = {Button::Up, Button::Right, Button::Down, Button::Left};
        for (int i = 0; i < 4 && flat; ++i) if (b == round[i]) return round[(i + (system.turned == 1 ? 1 : 3)) % 4];
        return b;
    }
    void press(Button b, double hold = 0.1) { b = asHeld(b); app->button(b, true); run(hold); app->button(b, false); run(0.1); }
    void sticks(float lx, float ly, float rx, float ry) { app->sticks(lx, ly, rx, ry); app->stick(std::fabs(lx) > std::fabs(rx) ? lx : rx, std::fabs(ly) > std::fabs(ry) ? ly : ry, 1 / 30.f); }
    // Units of the canvas from its middle, y up; `high`: units from the top to the bottom.
    void at(bool down, float x, float y, float high = 1920) { const float k = (float)system.height / high; app->touch(0, down, (float)system.width / 2 + x * k, (float)system.height / 2 - y * k); }
    void tap(float x, float y, double hold = 0.1) { at(true, x, y); run(hold); at(false, x, y); run(0.1); }
    void drag(float x, float y, float tx, float ty) { at(true, x, y); run(0.05); for (int i = 1; i <= 6; ++i) { at(true, x + (tx - x) * (float)i / 6, y + (ty - y) * (float)i / 6); run(0.04); } at(false, tx, ty); run(0.1); }
    bool typed(const std::string& s, bool ok = true) { TextRequest r; if (!app->textWanted(r)) return false; app->entered(s, ok); run(0.1); return true; }
    Dna dna(int i) {
        const auto& m = models["melbits"];
        const auto pick = [&](const char* list, int step) { auto& all = m[list].members(); return all.empty() ? 0u : (uint32_t)std::strtoul(all[(size_t)(i * step + step) % all.size()].first.c_str(), nullptr, 10); };
        Dna d;
        const uint32_t shape = pick("shapes", 1), move = [&] {              // the movements fit the shape
            static const char* const kinds[] = {"square", "tri", "round"};
            const std::string kind = kinds[m["shapes"][std::to_string(shape).c_str()]["kind"].asInt()];
            for (auto& v : m["moves"].members()) if (models["moves"].items()[(size_t)v.second.items()[0].asInt()]["n"].asString().rfind(kind, 0) == 0) return (uint32_t)std::strtoul(v.first.c_str(), nullptr, 10);
            return 0u;
        }();
        d.prefabs = {shape, shape, shape};
        d.movements = {move, move, move};
        d.body = pick("bodies", 5); d.arms = pick("arms", 5); 
        const char* const face[] = {"face", "tri_face", "sphere_face"};
        for (auto& v : m["faces"].members()) if (models["meshes"].items()[(size_t)v.second.asInt()]["n"].asString().rfind(face[m["shapes"][std::to_string(shape).c_str()]["kind"].asInt()], 0) == 0) d.face = (uint32_t)std::strtoul(v.first.c_str(), nullptr, 10);
         d.palette = pick("palettes", 3); d.sheet = pick("sheets", 3); d.ears = pick("ears", 11); d.sounds = pick("sounds", 1);
        return d;
    }
    std::vector<uint32_t> props(int most) { std::vector<uint32_t> v; for (auto& p : models["melbits"]["props"].members()) if ((int)v.size() < most) v.push_back((uint32_t)std::strtoul(p.first.c_str(), nullptr, 10)); return v; }
    void skin(int i) { Writer w; writeDna(w, dna(i)); ps4.put(MelbitSkin, w.packed((uint32_t)i).data); }
    void selector(bool ready, bool master, int most = 400) { Writer w; w.u8(ready).u8(master); writeList(w, props(most)); ps4.put(ShowMelbitSelector, w.data); }
    void join() { run(0.7); press(Button::Accept); run(0.6); press(Button::Accept); for (int i = 0; i < 12 && !ps4.count(DeviceInfo); ++i) run(0.5); }
};

static const char* const kReady = "{\"taught\":1,\"guid\":\"abc\",\"name\":\"Ola\"}";
static const std::string kLevels = "\"levels\":[{\"played\":true,\"seeds\":3},{\"played\":true,\"seeds\":1},{\"played\":false,\"seeds\":0},{\"played\":false,\"seeds\":0},{\"played\":false,\"seeds\":0},{\"played\":false,\"seeds\":0}],\"selectedLevel\":1";
static std::string worlds(int i, bool open) { return "{\"mainMenu\":null,\"worldSelection\":{\"worldSelectionButtons\":{\"index\":" + std::to_string(i) + ",\"unlocked\":" + (open ? "true" : "false") + ",\"world\":{" + kLevels + "},\"seedsToUnlock\":12}},\"album\":null}"; }
static std::string album(int item, int type, bool open) { return "{\"mainMenu\":null,\"worldSelection\":null,\"album\":{\"selectedItem\":" + std::to_string(item) + ",\"albumType\":" + std::to_string(type) + ",\"unlockedItem\":" + (open ? "true" : "false") + "}}"; }
static std::string roles(std::initializer_list<std::pair<int, int>> v) { std::string s; for (auto& r : v) s += (s.empty() ? "{" : ",{") + std::string("\"controlIndex\":") + std::to_string(r.first) + ",\"widgetType\":" + std::to_string(r.second) + "}"; return "[" + s + "]"; }

static void screens(const std::string& data, const std::string& out, int w, int h, bool phone, const std::string& prefix, const char* language, int turned = 0) {
    net = {};
    net.present = false;
    Player p(data, out, w, h, phone, prefix, language, true, "", turned);
    p.run(1); p.shot("01-welcome");
    p.press(Button::Accept); p.run(1); p.shot("02-tutorial");
    CHECK(p.saved()["taught"].asInt() == 0);
    for (int i = 0; i < 11; ++i) { p.press(Button::RightShoulder); p.run(0.7); p.shot("02-tutorial" + std::to_string(i + 2)); }
    p.press(Button::Back); p.run(0.5); p.press(Button::Right); p.press(Button::Right); p.run(1);
    CHECK(p.saved()["taught"].asInt() == 1);
    p.shot("03-start");
    p.press(Button::Accept); p.run(1); p.shot("04-searching");
    CHECK(net.probes > 0);
    p.run(11); p.shot("05-notfound");
    p.press(Button::Menu); p.run(0.5); p.shot("06-settings");
    for (int i = 0; i < 5; ++i) p.press(Button::Down);
    p.press(Button::Accept); p.run(0.4); p.shot("07-about");
    p.press(Button::Back); p.run(0.2); p.press(Button::Back); p.run(0.2);
    p.press(Button::Address); p.run(0.1);
    TextRequest r;
    CHECK(p.app->textWanted(r) && r.address);
    net.present = true;
    p.app->entered("192.168.1.16", true); p.run(0.1); p.shot("08-connecting"); p.run(2);
    CHECK(p.ps4.connects == 1 && p.ps4.count(DeviceInfo) == 1 && p.app->playing() && p.saved()["last"].asString() == "192.168.1.16");
    if (const Bytes* b = p.ps4.last(DeviceInfo)) { Reader d(*b); CHECK(d.packed() == 0 && d.u8() == 1 && d.packed() == hashOf(p.saved()["guid"].asString()) && d.left() == 0); }

    // --- name and picture
    p.ps4.player(1, true, true); p.run(0.4);
    CHECK(p.app->textWanted(r) && r.initial == "Player 2" && r.maxLength == 10);
    p.shot("10-naming");
    p.app->entered("Zosia", true); p.run(1.2); p.shot("11-profile");
    CHECK(!p.lens.on && p.saved()["name"].asString() == "Zosia");
    const float unit = 1;
    p.tap(0 * unit, 330); p.run(0.4); p.shot("12-camera");
    CHECK(p.lens.on);
    p.tap(0, 330); p.shot("13-flash"); p.run(1.2); p.shot("14-photo");
    CHECK(!p.lens.on);
    for (int i = 0; i < 4 && !p.ps4.count(PlayerProfile); ++i) { p.press(Button::Down); p.press(Button::Accept); p.run(0.5); if (p.lens.on) p.press(Button::Accept); }
    p.run(1);
    CHECK(p.ps4.count(PlayerProfile) == 1);
    if (const Bytes* b = p.ps4.last(PlayerProfile)) {
        Reader d(*b);
        CHECK(d.string() == p.saved()["guid"].asString() && d.string() == "Zosia" && d.packed() == 0 && d.u8() == 1);
        std::vector<uint32_t> px; int pw = 0, ph = 0;
        CHECK(fromJpeg(d.bytes(), px, pw, ph) && pw == 256 && ph == 256 && d.left() == 0);
    }

    // --- waiting and the menus
    p.ps4.put(ShowWaitingScreen, Writer().u8(1).data); p.run(0.5); p.shot("20-tv");
    p.ps4.put(ShowWaitingScreen, Writer().u8(0).data); p.run(0.5); p.shot("21-waiting"); p.run(10); p.shot("22-waiting-long");
    p.ps4.put(ShowWaitingScreenInfo, Writer().u8(0).string("IDS_APP_WAITING_TEXT_MASTER").string("Adam").data); p.run(0.5); p.shot("23-master");
    p.ps4.put(ShowAcceptMaster); p.run(0.5); p.shot("24-accept");
    p.press(Button::Accept); p.run(0.2); CHECK(p.ps4.count(MasterAccepted) == 1);
    p.ps4.menu("{\"mainMenu\":{},\"worldSelection\":null,\"album\":null}", true); p.run(0.5); p.shot("25-intro0");
    p.press(Button::Accept); p.run(0.2); CHECK(p.ps4.count(IntroInput) == 1);
    p.ps4.put(IntroState, Writer().packed(1).data); p.run(0.5); p.shot("26-intro1");
    p.shake(0.5); CHECK(p.ps4.count(IntroInput) > 5);
    p.ps4.put(IntroState, Writer().packed(2).data); p.run(0.5); p.shot("27-intro2");
    p.ps4.put(IntroState, Writer().packed(3).data); p.run(0.5); p.shot("28-intro3");
    p.ps4.put(IntroState, Writer().packed(4).data); p.run(0.3);
    p.ps4.menu("{\"mainMenu\":{},\"worldSelection\":null,\"album\":null}"); p.run(0.5); p.shot("30-main");
    p.ps4.got.clear();
    p.press(Button::Accept); p.run(0.2);
    if (const Bytes* b = p.ps4.last(OptionSelected)) { Reader d(*b); CHECK(d.packed() == 0 && d.u8() == 1); } else CHECK(!"option");
    for (int i = 0; i < 4; ++i) { p.ps4.menu(worlds(i, i != 2)); p.run(0.5); p.shot("31-world" + std::to_string(i)); }
    p.ps4.menu(worlds(0, true)); p.run(0.3); p.ps4.got.clear();
    p.press(Button::RightShoulder); p.run(0.5);
    if (const Bytes* b = p.ps4.last(OptionSelected)) { Reader d(*b); CHECK(d.packed() == 1 && d.u8() == 0); } else CHECK(!"swiped");
    p.shot("32-black");
    p.ps4.menu(worlds(1, true)); p.run(0.5); p.shot("33-next");
    p.press(Button::Accept); p.run(0.2);
    if (const Bytes* b = p.ps4.last(OptionSelected)) { Reader d(*b); CHECK(d.packed() == 1 && d.u8() == 1); }
    p.press(Button::Up);
    p.press(Button::Accept); p.run(0.6); p.shot("34-levels");
    p.press(Button::Up); p.press(Button::Right); p.press(Button::Accept); p.run(0.5); p.shot("35-level");
    CHECK(p.ps4.count(LevelSelected) > 0);
    p.press(Button::Back); p.run(0.3); p.press(Button::Back); p.run(0.3); CHECK(p.ps4.count(Back) == 1);          // the list closes first
    p.ps4.menu(album(0, 0, true)); p.run(0.8); p.shot("36-sticker");
    p.ps4.menu(album(4, 0, false)); p.run(0.8); p.shot("37-locked");
    p.ps4.menu(album(2, 1, true)); p.run(0.8); p.shot("38-trophy");
    p.ps4.got.clear(); p.press(Button::RightShoulder); p.run(0.2);
    if (const Bytes* b = p.ps4.last(OptionSelected)) { Reader d(*b); CHECK(d.packed() == 3 && d.u8() == 1); } else CHECK(!"album");

    // --- the Melbit
    p.ps4.got.clear();
    p.selector(false, true); p.run(0.5); p.shot("40-none");
    CHECK(p.ps4.count(MelbitSelectNext) == 1);
    p.skin(0); p.run(0.35); p.shot("41-coming"); p.run(1.2); p.shot("42-melbit");
    p.press(Button::RightShoulder); p.run(0.5);
    CHECK(p.ps4.count(MelbitSelectNext) == 2);
    if (const Bytes* b = p.ps4.last(MelbitSelectNext)) { Reader d(*b); CHECK(d.packed() == hashOf(p.saved()["guid"].asString()) && d.packed() == 0 && d.u8() == 1 && d.left() == 0); }
    p.skin(1); p.run(1.5); p.shot("43-second");
    p.press(Button::Extra); p.run(0.8); p.shot("44-dance"); p.press(Button::Extra);
    p.press(Button::Up); p.press(Button::Accept); p.run(1); p.shot("45-wardrobe");
    for (int i = 0; i < 3; ++i) {
        p.press(Button::Down); p.press(Button::Right); p.press(Button::Accept); p.run(0.8); p.shot("46-worn" + std::to_string(i));
        p.press(Button::RightShoulder); p.run(0.3);
    }
    CHECK(p.ps4.count(MelbitSkin) > 0);
    if (const Bytes* b = p.ps4.last(MelbitSkin)) { Reader d(*b); Dna x; CHECK(readDna(d, x) && !x.props.empty() && d.packed() == 1 && d.left() == 0); }
    p.sticks(0, 0, 1, 0); p.run(0.6); p.shot("47-turned"); p.sticks(0, 0, 0, 0); p.run(0.5);
    p.press(Button::Back); p.run(1.5); p.shot("48-back");
    p.press(Button::Down); p.press(Button::Down); p.press(Button::Accept); p.run(0.8); p.shot("49-chosen");
    CHECK(p.ps4.count(MelbitSelected) == 1);

    // --- playing
    const char* const names[] = {"", "slide", "tap", "spin", "gyro", "ball", "gyro2"};
    for (int kind = 1; kind <= 6; ++kind) {
        p.hold(0, -0.7f, -0.7f);
        p.ps4.game(roles({{7, kind}}), kind % 2 == 1); p.run(0.6); p.shot("50-" + std::string(names[kind]));
        p.ps4.got.clear();
        const int id = kind == 1 ? SpringManipulated : kind == 2 ? TapChanged : kind == 3 ? WheelSpun : kind == 5 ? GyroSpeed : GyroTurned;
        if (kind == 1) { p.at(true, 0, 200); p.run(0.1); for (int i = 1; i < 6; ++i) { p.at(true, 0, 200 - 60.f * (float)i); p.run(0.05); } p.shot("51-pulled"); p.at(false, 0, -100); p.run(0.5); }
        if (kind == 2) { p.tap(0, 100); p.run(0.2); CHECK(p.ps4.count(id) >= 1); p.ps4.got.clear(); p.press(Button::Accept); }
        if (kind == 3) { for (int i = 0; i < 20; ++i) { p.at(true, 300 * std::cos((float)i * 0.2f), 300 * std::sin((float)i * 0.2f)); p.run(0.04); } p.shot("52-spun"); p.at(false, 300, 0); }
        if (kind == 4 || kind == 6) {
            // Turned to the left: what was the top now points to the left, and the weight pulls towards the left side of the picture.
            for (int i = 1; i <= 12; ++i) { const float a = (float)i * 7 / 57.3f; p.hold(-std::sin(a), -std::cos(a) * 0.9f, -0.5f); p.run(0.06); }
            p.shot("53-turned" + std::to_string(kind)); CHECK(p.ps4.count(id) >= 1);
            if (const Bytes* b = p.ps4.last(id)) { Reader d(*b); CHECK(d.packed() == 7 && d.packed() == 1 && d.packed() == 1 && d.left() == 0); }
            p.hold(0, -0.7f, -0.7f); p.run(0.4); p.ps4.got.clear();
            p.press(Button::Right); p.run(0.2);
            p.press(Button::View); p.run(0.6); p.shot("54-byhand"); CHECK(p.saved()["byHand"].asInt() == 1);
            for (int i = 0; i < 12; ++i) { p.at(true, 300 * std::cos((float)i * 0.1f), 300 * std::sin((float)i * 0.1f)); p.run(0.04); } p.shot("55-dragged"); p.at(false, 0, 0); p.run(0.2);
            p.press(Button::View); p.run(0.4);
        }
        if (kind == 5) { p.hold(0, -1, 0); p.run(0.4); p.hold(0, 0.3f, -1); p.run(0.1); p.shot("56-thrown"); }
        p.run(0.2);
        CHECK(p.ps4.count(id) > 0);
        if (const Bytes* b = p.ps4.last(id)) { Reader d(*b); CHECK(d.packed() == 7); }
        p.press(Button::Extra); p.press(Button::Up); p.run(0.1);
        CHECK(p.ps4.count(AllAtOnce) == 2 && p.ps4.count(ShowPlayerIndicators) == 2);
        p.press(Button::Menu); p.run(0.1);
        CHECK(p.ps4.count(TogglePause) == (kind % 2 == 1 ? 1 : 0));
    }
    const int pairs[][2] = {{1, 2}, {3, 4}, {5, 1}, {6, 3}};
    int n = 0;
    for (auto& c : pairs) {
        p.ps4.game(roles({{3, c[0]}, {4, c[1]}}), n % 2 == 0); p.run(0.6); p.flat = turned; p.shot("57-two" + std::to_string(n));
        if (n == 0) {
            p.ps4.got.clear();
            p.press(Button::Accept); p.run(0.2);
            if (const Bytes* b = p.ps4.last(TapChanged)) { Reader d(*b); CHECK(d.packed() == 4); } else CHECK(!"tapped");
            p.press(Button::Down); p.run(0.1);
            if (const Bytes* b = p.ps4.last(ShowPlayerIndicators)) { Reader d(*b); CHECK(d.packed() == 4 && d.u8() == 0); }
            p.press(Button::Back); p.run(0.3); p.shot("58-swapped");
            p.ps4.got.clear(); p.press(Button::Down); p.run(0.1);
            if (const Bytes* b = p.ps4.last(ShowPlayerIndicators)) { Reader d(*b); CHECK(d.packed() == 3); }
            p.press(Button::LeftShoulder); p.run(0.2); CHECK(p.ps4.count(TapChanged) > 0);
        }
        ++n;
    }
    p.flat = false;

    // --- viruses, upright and lying
    for (int two = 0; two < 2; ++two) {
        const std::string s = two ? "-two" : "";
        p.ps4.game(two ? roles({{0, 1}, {1, 2}}) : roles({{0, 2}}), true); p.run(0.4);
        p.ps4.got.clear(); p.buzz.clear();
        p.ps4.put(VirusSoundAll);
        p.ps4.put(VirusAccelStart, Writer().real(3).data); p.run(0.2); p.shot("60-glitch" + s); p.run(0.8); p.shot("61-shake" + s);
        CHECK(!p.buzz.empty() && p.buzz.back() == 500);
        p.shake(1); p.shot("62-shaken" + s);
        CHECK(p.ps4.count(VirusAccelAdd) > 5);
        p.ps4.put(FinishVirus, Writer().packed(1).u8(0).data); p.run(0.4); CHECK(p.ps4.count(FinishVirus) == 1);
        p.ps4.put(VirusTapStart1, Writer().real(3).data); p.run(1.1); p.shot("63-eyes" + s);
        for (int i = 0; i < 20 && !p.ps4.count(VirusTapAdd1); ++i) { p.press(Button::Accept); p.run(0.1); }
        CHECK(p.ps4.count(VirusTapAdd1) > 0); p.shot("64-hit" + s);
        p.ps4.put(FinishVirus, Writer().packed(1).u8(0).data); p.run(0.4); CHECK(p.ps4.count(FinishVirus) == 2);
        p.ps4.put(VirusVoxelStart, Writer().real(9).real(200).data); p.run(0.7); p.shot("65-snot" + s);
        p.drag(-300, 500, 300, -300); p.shot("66-wiped" + s);
        CHECK(p.ps4.count(VirusVoxelAdd) > 3);
        p.ps4.put(FinishVirus, Writer().packed(1).u8(0).data); p.run(0.5); p.shot("67-burst" + s); p.run(0.8); p.shot("68-after" + s);
        CHECK(p.ps4.count(FinishVirus) == 3);
    }

    // --- pause and the end of a level
    p.ps4.got.clear();
    p.ps4.put(ShowPauseScreen, Writer().u8(0).string("{\"pause\":{},\"sound\":null}").data); p.run(0.5); p.shot("70-pause");
    p.press(Button::Down); p.press(Button::Accept); p.run(0.4); p.shot("71-sure");
    p.press(Button::Back); p.run(0.2);
    p.ps4.put(ShowPauseScreen, Writer().u8(0).string("{\"pause\":null,\"sound\":{\"music\":7,\"sfx\":10}}").data); p.run(0.5); p.shot("72-volume");
    p.press(Button::Up); p.press(Button::Accept); p.run(0.2); CHECK(p.ps4.count(ChangeVolume) == 1);
    p.ps4.put(ShowPauseScreen, Writer().u8(1).string("").data); p.run(0.5); p.shot("73-paused");
    p.ps4.put(ShowContinuePlaying, Writer().packed(1).u8(0).data); p.run(0.4); p.shot("74-alone");
    p.ps4.put(ShowContinuePlaying, Writer().packed(2).u8(0).data); p.run(0.4); p.shot("75-kick");
    p.press(Button::Accept); p.run(0.2); CHECK(p.ps4.count(ContinuePlaying) == 1);
    p.ps4.put(ShowContinuePlaying, Writer().packed(2).u8(1).data); p.run(0.4); p.shot("76-voted");
    p.ps4.put(LevelStatus, Writer().i32(2).u8(0).u8(0).data); p.run(0.7); p.shot("77-lost");
    p.ps4.put(LevelStatus, Writer().i32(1).u8(0).u8(0).data); p.run(0.7); p.shot("78-won");
    p.app->button(Button::Extra, true); p.run(0.3); p.app->button(Button::Extra, false); p.run(0.1); CHECK(p.ps4.count(AccelGyroChanged) > 3);
    p.press(Button::Accept); p.run(0.3); p.shot("79-ready"); CHECK(p.ps4.count(PlayerReady) == 1);

    // --- lost and found again
    net.reachable = false; p.run(6); p.shot("80-gone");
    net.reachable = true; p.run(14); CHECK(p.ps4.connects == 2 && p.ps4.count(DeviceInfo) == 1); p.shot("81-again");
    p.ps4.put(NotAllowed); p.run(1); p.shot("82-kicked"); CHECK(!p.app->playing());
    p.system.ip = 0; p.app->resized(p.system); p.press(Button::Accept); p.run(0.5); p.shot("83-nowifi");
    p.system.ip = kMe; p.app->resized(p.system); net.newer = true; net.found.clear(); p.ps4.says = kPs4;
    p.app->leave(); p.run(1);
}

// Fingers and buttons at random, messages at random.
static void blind(const std::string& data, const std::string& out, unsigned seed) {
    srand(seed);
    net = {};
    Player p(data, out, 960, 544, seed % 2 == 0, "blind" + std::to_string(seed) + "-", seed % 3 ? "de" : "fr", seed % 3 != 0, seed % 4 ? kReady : "");
    p.lens.broken = seed % 5 == 0;
    p.moves = seed % 7 != 0;
    p.join();
    for (int i = 0; i < 300; ++i) {
        switch (rand() % 14) {
            case 0: { std::string s = rand() % 3 ? roles({{rand() % 9, rand() % 8}, {rand() % 9, rand() % 8}}) : roles({{rand() % 9, rand() % 8}}); p.ps4.game(s, rand() % 2); break; }
            case 1: p.ps4.menu(rand() % 2 ? worlds(rand() % 6 - 1, rand() % 2) : album(rand() % 60 - 2, rand() % 3, rand() % 2), rand() % 5 == 0); break;
            case 2: p.selector(rand() % 2, rand() % 2, rand() % 100); break;
            case 3: p.skin(rand() % 50); break;
            case 4: p.ps4.put(rand() % 3 ? VirusVoxelStart : VirusTapStart1, Writer().real(3).real(9).data); break;
            case 5: p.ps4.put(rand() % 2 ? VirusAccelStart : FinishVirus, Writer().packed(1).u8(0).data); break;
            case 6: p.ps4.put(48 + rand() % 54, Writer().packed((uint32_t)(rand() % 3)).u8(rand() % 2).string("{}").data); break;
            case 7: p.app->button((Button)(rand() % 12), true); p.run(0.05 * (rand() % 6)); for (int b = 0; b < 12; ++b) p.app->button((Button)b, false); break;
            case 8: p.drag((float)(rand() % 1200 - 600), (float)(rand() % 1900 - 950), (float)(rand() % 1200 - 600), (float)(rand() % 1900 - 950)); break;
            case 9: if (rand() % 12 == 0) p.app->wake(); break;
            case 10: p.sticks((float)(rand() % 3 - 1), (float)(rand() % 3 - 1), (float)(rand() % 3 - 1), 0); break;
            case 11: p.hold((float)(rand() % 21 - 10), (float)(rand() % 21 - 10), 0.5f); break;
            case 12: p.ps4.player(rand() % 4, rand() % 2, rand() % 2); break;
            default: p.tap((float)(rand() % 1200 - 600), (float)(rand() % 1900 - 950), 0.02 * (rand() % 40)); break;
        }
        p.run(0.05);
        TextRequest r;
        if (p.app->textWanted(r)) p.app->entered(rand() % 2 ? "192.168.1.16" : "x", rand() % 3 != 0);
    }
}

static void empty() {                                       // a program without the files of an APK
    net = {};
    Player p("nothing-here/", "", 1280, 720, false, "empty-", "en", true, kReady);
    p.run(1);
    for (int b = 0; b < 12; ++b) p.press((Button)b);
    p.join();
    for (int k = 0; k < 8; ++k) { p.ps4.game(roles({{0, k}}), true); p.run(0.2); p.press(Button::Accept); p.tap(0, 0); }
    for (int m : {VirusAccelStart, VirusTapStart1, VirusVoxelStart, FinishVirus}) { p.ps4.put(m, Writer().real(3).real(3).data); p.run(0.5); p.press(Button::Accept); }
    p.ps4.menu(worlds(1, true)); p.run(0.3); p.ps4.menu(album(3, 1, true)); p.run(0.3);
    p.selector(false, true); p.run(0.3); p.skin(3); p.run(0.5);
    for (int b = 0; b < 12; ++b) p.press((Button)b);
}

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) {
        protocol(0);
        protocol(12);
        empty();
    } else {
        const std::string data = argv[1], out = argc > 2 ? argv[2] : "", device = argc > 3 ? argv[3] : "switch", language = argc > 4 ? argv[4] : "en";
        if (device == "vita") screens(data, out, 960, 544, false, "vita-", language.c_str());
        else if (device == "phone") screens(data, out, 750, 1334, true, "phone-", language.c_str());
        else if (device == "upright" || device == "upright2") screens(data, out, 720, 1280, false, device + "-", language.c_str(), device == "upright" ? 1 : 2);
        else if (device == "blind") blind(data, out, (unsigned)atoi(language.c_str()));
        else screens(data, out, 1280, 720, false, "switch-", language.c_str());
    }
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
