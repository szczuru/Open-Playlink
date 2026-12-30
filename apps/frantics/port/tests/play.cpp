// Plays through the application with a made-up PS4 and checks what each side receives.
//   play                                       only the protocol: needs no files
//   play <data folder> [out] [switch|vita|phone] [language]
//                                              all screens, with the files made from an APK; pictures of them go to `out`
#include "../core/link.hpp"
#include "../../../../shared/core/program.hpp"
#include "../../../../shared/core/photo.hpp"
#include "../../../../shared/platform/common/raster.hpp"
#include "../../../knowledge-is-power/port/platform/common/camera.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../../../knowledge-is-power/port/third_party/stb_image_write.h"
#pragma GCC diagnostic pop

using namespace frantics;
using namespace playlink;

static int checks = 0, failures = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; printf("line %d: %s\n", __LINE__, #x); } } while (0)

static constexpr uint32_t kPs4 = 0xC0A80110, kMe = 0xC0A80122;

static struct Net {
    int loss = 0, probes = 0, consoles = 1;
    bool reachable = true;
    std::deque<Bytes> toServer, toClient, found;
} net;

struct Socket : kip::IUdp {
    bool server, game = false;
    explicit Socket(bool s) : server(s) {}
    bool open(int) override { return true; }
    void close() override {}
    bool sendTo(uint32_t ip, int port, const uint8_t* d, int n) override {
        if (!server && port == 987) { ++net.probes; return true; }
        game = true;
        if (!server) CHECK(ip == kPs4 && port == Unet::kPort);
        if (!net.reachable || rand() % 100 < net.loss) return true;
        (server ? net.toClient : net.toServer).emplace_back(d, d + n);
        return true;
    }
    int receive(uint8_t* b, int room, uint32_t& ip) override {
        auto& q = server ? net.toServer : game ? net.toClient : net.found;
        if (q.empty()) return 0;
        const Bytes s = q.front();
        q.pop_front();
        ip = server ? kMe : game ? kPs4 : kPs4 + (uint32_t)net.found.size();
        const int n = std::min(room, (int)s.size());
        std::memcpy(b, s.data(), (size_t)n);
        return n;
    }
};

// The side of the console.
struct Console {
    Socket socket{true};
    Unet unet{socket};
    Unframer frames[2];
    struct Got { Kind kind; int common; Bytes data; };
    std::vector<Got> got;
    std::string guid, sku;
    std::vector<std::string> loaded;
    PlayerInfo me, other;
    State state;
    int level = NoLevel, gyros = 0, connects = 0, gone = 0;
    float x = 0, y = 0;
    bool over = false, here = true;
    double found = 0;

    Console() { unet.random = [](void* to, size_t n) { for (size_t i = 0; i < n; ++i) ((uint8_t*)to)[i] = (uint8_t)rand(); }; unet.listen(Unet::kPatched); }
    void put(int type, const Bytes& b, int channel = 0) { for (Bytes& p : frame(type, b)) unet.send(channel, std::move(p)); }
    void manage(int message, const Bytes& b) { put(typeOf(Manager, message), b); }
    void player(const PlayerInfo& p) { Writer w; writePlayer(w, p, false); manage(PlayerData, w.data); }
    void scene(int l) {
        level = l;
        state = State(l);
        Writer w;
        w.u16(1).string(levelName(l)).u8(0).u8(0).u8(0);
        manage(LoadScenes, w.data);
    }
    void set(std::initializer_list<std::pair<const char*, double>> v) {
        std::vector<std::string> names;
        for (auto& i : v) { state.set(i.first).number = i.second; names.push_back(i.first); }
        put(typeOf(level, messageOf(level, Kind::State)), state.write(names));
    }
    void text(const char* name, const std::string& t) { state.set(name).text = t; put(typeOf(level, messageOf(level, Kind::State)), state.write({name})); }
    void bytes(const char* name, const Bytes& t) { state.set(name).bytes = t; put(typeOf(level, messageOf(level, Kind::State)), state.write({name})); }
    void tick(double t) {
        if (here && t > found) {
            net.found.clear();
            found = t + 1;
            for (int i = net.consoles; i--;) { const std::string s = "HTTP/1.1 200 Ok\nhost-name:PS4-" + std::to_string(932 + i) + "\nrunning-app-name:Frantics\n"; net.found.emplace_back(s.begin(), s.end()); }
        }
        unet.tick(t);
        Unet::Event e;
        while (unet.next(e)) {
            if (e.kind == Unet::Event::Connected) { ++connects; frames[0].clear(); frames[1].clear(); }
            else if (e.kind == Unet::Event::Disconnected) { ++gone; unet.listen(Unet::kPatched); }
            else {
                std::vector<Unframer::Message> in;
                CHECK(frames[e.channel & 1].take(e.data, in));
                for (auto& m : in) take(m);
            }
        }
    }
    void take(const Unframer::Message& m) {
        if (m.type < 100) return;
        const int l = (m.type - 100) / 100, message = m.type % 100;
        Reader r(m.data);
        if (l == Manager) {
            if (message == Introduction) { guid = r.string(); sku = r.string(); CHECK(r.packed() == (uint64_t)Link::kBuild && r.left() == 0); }
            else if (message == Loaded) { loaded.clear(); for (int n = r.u16(); n > 0; --n) loaded.push_back(r.string()); if (!loaded.empty() && loaded.back() == levelName(level)) set({{"IsFullState", 1}, {"UIState", LookAtTv}}); }
            return;
        }
        if (l != level) return;
        const Kind k = message >= FirstOwn ? kindOf(l, message) : Kind::None;
        if (k == Kind::Gyro) { ++gyros; const Bytes& b = m.data; CHECK(b.size() == 5); over = b.size() == 5 && b[4]; return; }
        got.push_back({k, message >= FirstOwn ? -1 : message, m.data});
    }
    int count(Kind k) const { int n = 0; for (auto& g : got) n += g.common < 0 && g.kind == k; return n; }
    int common(int c) const { int n = 0; for (auto& g : got) n += g.common == c; return n; }
    const Bytes* last(Kind k) const { for (size_t i = got.size(); i--;) if (got[i].common < 0 && got[i].kind == k) return &got[i].data; return nullptr; }
};

static void protocol(int loss) {
    net = {};
    net.loss = loss;
    Console ps4;
    Socket udp(false);
    Unet unet(udp);
    unet.random = [](void* to, size_t n) { for (size_t i = 0; i < n; ++i) ((uint8_t*)to)[i] = (uint8_t)rand(); };
    Link link(unet);
    link.guid = "me";
    double t = 100;
    std::vector<Link::Event> events;
    auto run = [&](double s) { for (const double end = t + s; t < end; t += 1 / 60.0) { ps4.tick(t); link.tick(t); Link::Event e; while (link.next(e)) events.push_back(e); } };
    link.tick(t);
    link.connect(kPs4);
    for (int i = 0; i < 20 && link.stage() != Link::Joined; ++i) { run(1); if (link.stage() == Link::Off) link.connect(kPs4); }
    run(3);
    CHECK(link.stage() == Link::Joined && ps4.guid == "me" && ps4.sku == Link::kSku);
    PlayerInfo p;
    p.guid = "me";
    p.avatar = 3;
    p.colour = 1;
    p.name = "Zo\xC3\xAB";
    p.photo = Bytes(20000, 7);
    ps4.player(p);
    run(12);
    CHECK(link.own() && link.own()->avatar == 3 && link.own()->photo.size() == 20000 && link.own()->name == p.name);
    ps4.scene(Trappy);
    run(4);
    CHECK(link.level() == Trappy && ps4.loaded.size() == 1 && ps4.loaded[0] == levelName(Trappy));
    ps4.set({{"UIState", 22}, {"FieldsSizeX", 9}, {"CoinsCount", -5}});
    ps4.bytes("SpikesPosition", {1, 2, 3, 4});
    run(4);
    CHECK(link.state().whole("UIState") == 22 && link.state().whole("CoinsCount") == -5 && link.state().bytes("SpikesPosition").size() == 4);
    for (int i = 0; i < 50; ++i) link.send(Kind::TrapPosition, Writer().packed((uint32_t)i).packed(300).i32(1).data);
    run(12);
    CHECK(ps4.count(Kind::TrapPosition) == 50);
    int next = 0;
    for (auto& g : ps4.got) if (g.kind == Kind::TrapPosition) { Reader r(g.data); CHECK((int)r.packed() == next++ && r.packed() == 300 && r.i32() == 1 && r.left() == 0); }
    // Nonsense must do no harm.
    for (int i = 0; i < 300; ++i) {
        Bytes b((size_t)(rand() % 40));
        for (auto& c : b) c = (uint8_t)rand();
        ps4.put(100 + rand() % 2300, b);
        if (i % 40 == 0) ps4.manage(rand() % 7, b);
        run(0.05);
    }
    run(5);
    CHECK(link.stage() == Link::Joined);
    for (int i = 0; i < 3000; ++i) { Bytes b((size_t)(rand() % 60)); for (auto& c : b) c = (uint8_t)rand(); State s(rand() % LevelCount); s.read(b); Unframer u; std::vector<Unframer::Message> m; u.take(b, m); }
    link.disconnect();
    run(8);
    CHECK(link.stage() == Link::Off && ps4.gone == 1);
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
        if (!on) return false;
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
    double t = 0;
    Motion held;
    bool motion = true;

    Player(const std::string& data, const std::string& o, int w, int h, bool phone, const std::string& p, const char* language, bool camera = true) : out(o), prefix(p) {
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
        system.random = [](void* to, size_t n) { for (size_t i = 0; i < n; ++i) ((uint8_t*)to)[i] = (uint8_t)rand(); };
        system.vibrate = [this](int ms) { if (ms) buzz.push_back(ms); };
        system.camera = camera ? &lens : nullptr;
        remove((system.saves + "settings.json").c_str());
        screen.resize((size_t)w * h);
        tilt(0, 0);
        soundFiles(system);
        app = createProgram({system, gpu, sound, [] { return std::make_unique<Socket>(false); }});
    }
    void tilt(float right, float up) {                      // from the usual way of holding, 40 degrees
        const float a = 40 / 57.29578f + std::asin(-up);
        held.gravity[0] = right;
        held.gravity[1] = -std::sin(a);
        held.gravity[2] = -std::cos(a);
        std::copy_n(held.gravity, 3, held.acceleration);
    }
    void run(double s) {
        for (const double end = t + s; t < end; t += 1 / 30.0) {
            ps4.tick(t);
            if (motion) app->motion(held);
            app->update(t);
            app->draw();
            gpu.finish(screen.data(), system.width, system.height, system.width);
        }
    }
    void shot(const char* name) { run(0.04); if (!out.empty()) stbi_write_png((out + "/" + prefix + name + ".png").c_str(), system.width, system.height, 4, screen.data(), system.width * 4); }
    void press(Button b, double hold = 0.1) { app->button(b, true); run(hold); app->button(b, false); run(0.1); }
    // Units of the canvas from its middle, y up.
    void at(bool down, float x, float y) { const float k = (float)system.height / 2208; app->touch(0, down, (float)system.width / 2 + x * k, (float)system.height / 2 - y * k); }
    void tap(float x, float y, double hold = 0.1) { at(true, x, y); run(hold); at(false, x, y); run(0.1); }
    void drag(float x, float y, float tx, float ty) { at(true, x, y); run(0.05); for (int i = 1; i <= 6; ++i) { at(true, x + (tx - x) * (float)i / 6, y + (ty - y) * (float)i / 6); run(0.04); } }
    void shake() { held.acceleration[0] = 5; run(0.04); held.acceleration[0] = held.gravity[0]; run(0.4); }
    void level(int l, std::initializer_list<std::pair<const char*, double>> v, double wait = 1) { ps4.scene(l); run(0.5); ps4.got.clear(); ps4.set(v); run(wait); }
};

static void start(Player& p, bool look) {
    auto shot = [&](const char* n) { if (look) p.shot(n); };
    net.consoles = 0;
    p.run(1); shot("01-loading");
    p.run(3); shot("02-opening");
    p.press(Button::Accept); p.run(1.2); shot("03-first");
    for (int i = 0; i < 5; ++i) { p.press(Button::Right); p.run(1); shot(("04-page" + std::to_string(i + 2)).c_str()); }
    p.run(12); shot("05-calibrated");
    p.run(4); shot("06-looking");
    net.consoles = 1; p.run(3); shot("07-single");
}

static void screens(const std::string& data, const std::string& out, int w, int h, bool phone, const std::string& prefix, const char* language) {
    net = {};
    Player p(data, out, w, h, phone, prefix, language);
    start(p, true);
    net.consoles = 7; p.run(2.5); p.shot("08-list");
    p.press(Button::Menu); p.run(1); p.shot("09-settings");
    p.press(Button::Down); p.press(Button::Accept); p.run(1); p.shot("10-settings2");
    p.press(Button::Back); p.run(1); p.press(Button::Back); p.run(1);
    p.press(Button::Address); p.run(0.5);
    TextRequest r;
    if (!p.app->textWanted(r)) { p.press(Button::Address); p.run(0.2); CHECK(p.app->textWanted(r)); }
    CHECK(r.address);
    p.shot("11-address");
    p.app->entered("192.168.1.16", true); p.run(0.3);
    p.shot("12-connecting");
    p.run(2.5);
    CHECK(p.ps4.connects == 1 && !p.ps4.guid.empty() && p.app->playing());

    // --- who am I
    PlayerInfo& me = p.ps4.me;
    me.guid = p.ps4.guid; me.avatar = 4; me.colour = 0;
    p.ps4.player(me);
    PlayerInfo& other = p.ps4.other;
    other.guid = "other"; other.avatar = 1; other.colour = 1; other.name = "Maja";
    std::vector<uint32_t> face(64 * 64);
    for (int i = 0; i < 64 * 64; ++i) face[(size_t)i] = 0xFF000000u | (uint32_t)(i * 77);
    other.photo = toJpeg(face, 64, 64);
    p.ps4.player(other);
    PlayerInfo third = other; third.guid = "third"; third.avatar = 7; third.colour = 2; third.name = "Olek"; p.ps4.player(third);
    PlayerInfo fourth = other; fourth.guid = "fourth"; fourth.avatar = 10; fourth.colour = 3; fourth.name = ""; fourth.photo.clear(); p.ps4.player(fourth);
    p.ps4.scene(Cust);
    p.run(1); p.shot("13-connected");
    CHECK(p.ps4.loaded.size() == 1 && p.ps4.loaded[0] == levelName(Cust));
    p.ps4.set({{"UIState", 22}});
    p.run(5); p.shot("14-sound");
    p.press(Button::Accept); p.run(1); p.shot("15-camera");
    CHECK(p.lens.on);
    p.press(Button::Accept); p.run(0.4); p.shot("16-photo");
    CHECK(p.ps4.count(Kind::Photo) == 1 && !p.lens.on);
    p.run(3); p.shot("17-silhouettes");
    p.run(4.5); p.shot("18-animal");
    p.run(4); p.shot("19-name");
    p.press(Button::Accept); p.run(0.2);
    if (!p.app->textWanted(r)) { p.press(Button::Up); p.press(Button::Accept); p.run(0.2); CHECK(p.app->textWanted(r)); }
    CHECK(r.maxLength == 16);
    p.app->entered("Zosia", true); p.run(0.5); p.shot("20-named");
    p.press(Button::Accept); p.run(1.5); p.shot("21-confirm");
    CHECK(p.ps4.count(Kind::Avatar) == 0);
    p.press(Button::Up); p.press(Button::Up); p.press(Button::Up); p.press(Button::Accept); p.run(1);
    p.ps4.bytes("ClaimedAvatars", {4, 1, 7, 10}); p.run(0.5); p.shot("22-animals");
    p.press(Button::Accept); p.run(0.5); p.shot("23-asking");
    CHECK(p.ps4.count(Kind::Select) == 1);
    if (const Bytes* b = p.ps4.last(Kind::Select)) { me.avatar = (int)Reader(*b).packed(); p.ps4.player(me); }
    p.ps4.set({{"AvatarSelectionValid", 1}}); p.run(1.5); p.shot("24-other-animal");
    p.press(Button::Accept); p.run(1.5); p.shot("25-shake");
    if (const Bytes* b = p.ps4.last(Kind::Avatar)) {
        Reader q(*b);
        const Bytes jpeg = q.bytes();
        std::vector<uint32_t> px;
        int iw = 0, ih = 0;
        CHECK(fromJpeg(jpeg, px, iw, ih) && iw == 256 && ih == 256);
        CHECK(q.string() == "Zosia" && q.left() == 0);
        me.name = "Zosia"; me.photo = jpeg;
        p.ps4.player(me);
    } else CHECK(!"the avatar was sent");
    for (int i = 0; i < 4; ++i) p.shake();
    CHECK(p.ps4.count(Kind::Customize) == 4);
    p.shot("26-shape");
    if (!phone) { p.press(Button::Accept); p.run(0.3); CHECK(p.ps4.count(Kind::Customize) == 5); }
    p.ps4.set({{"ShakingDisabled", 1}, {"HasCustomized", 1}, {"ShowAcceptButton", 1}}); p.run(1); p.shot("27-fox");
    p.shake();
    CHECK(p.ps4.count(Kind::Customize) == (phone ? 4 : 5));
    p.press(Button::Accept, 1.7);
    CHECK(p.ps4.common(Skip) == 1);
    p.ps4.set({{"UIState", 23}, {"ShowAcceptButton", 0}}); p.run(1); p.shot("28-everybody");
    p.press(Button::Accept, 1.0); CHECK(p.ps4.count(Kind::Everybody) == 0);
    p.press(Button::Accept, 1.7); CHECK(p.ps4.count(Kind::Everybody) == 1);

    // --- the hub
    p.level(Walk, {{"UIState", LookAtTv}}); p.shot("30-walk");
    p.ps4.text("TacticalGameKey", ""); p.ps4.set({{"UIState", 23}}); p.run(1.5); p.shot("31-tip");
    p.press(Button::Accept); p.run(0.9); p.shot("32-got-it");
    CHECK(p.ps4.count(Kind::Ready) == 1);
    p.ps4.bytes("EnabledGamesIds", {Kings, Chair, Heavy, Hot}); p.ps4.set({{"UIState", 22}}); p.run(1); p.shot("33-games");
    p.press(Button::Accept); p.run(0.5); p.shot("34-modes");
    if (!p.ps4.count(Kind::LoadScene)) { p.press(Button::Accept); p.run(0.3); }
    CHECK(p.ps4.count(Kind::LoadScene) == 1);

    // --- what all minigames have
    p.level(Heavy, {{"UIState", ActionButton}, {"CoinsCount", 5}, {"CrownsCount", 1}}); p.shot("40-button");
    p.app->button(Button::Accept, true); p.run(0.3); p.shot("41-pressed");
    CHECK(p.ps4.count(Kind::Down) == 1);
    p.app->button(Button::Accept, false); p.run(0.1);
    p.ps4.gyros = 0; p.tilt(0.5f, 0); p.run(2); p.shot("42-tilted");
    CHECK(p.ps4.gyros >= 16 && p.ps4.gyros <= 21);
    p.tilt(0, 0);
    p.ps4.set({{"CoinsCount", 9}, {"UIState", WinRound}}); p.run(0.4); p.shot("43-won");
    p.ps4.set({{"UIState", LoseRound}}); p.run(0.8); p.shot("44-lost");
    p.ps4.set({{"UIState", WinGame}}); p.run(0.8); p.shot("45-won-game");
    p.ps4.set({{"UIState", LoseGame}}); p.run(0.8); p.shot("46-lost-game");
    p.ps4.set({{"UIState", Dead}}); p.run(0.8); p.shot("47-dead");
    p.ps4.set({{"UIState", WaitForOthers}}); p.run(0.8); p.shot("48-wait");
    p.ps4.set({{"UIState", SabotageTimer}, {"SabotageCooldown", 2}}); p.run(1); p.shot("49-sabotage");
    p.ps4.set({{"UIState", NotEnoughCoins}}); p.run(0.8); p.shot("50-no-coins");
    p.ps4.set({{"UIState", GenericTimer}, {"GenericTimerCooldown", 3}}); p.run(1); p.shot("51-timer");
    p.ps4.set({{"UIState", DisableGame}}); p.run(0.8); p.shot("52-disabled");
    p.ps4.set({{"UIState", Movement}}); p.run(0.8); p.shot("53-movement");
    p.ps4.set({{"UIState", SkipButton}}); p.run(0.8); p.shot("54-skip");
    p.press(Button::Accept, 1.7); CHECK(p.ps4.common(Skip) == 1);
    p.ps4.set({{"UIState", Intro}, {"MustPressReady", 1}}); p.run(1.5); p.shot("55-ready");
    p.press(Button::Accept); p.run(0.9); CHECK(p.ps4.common(ReadyToPlay) == 1);
    p.ps4.set({{"UIState", Calibrate}, {"MustPressReady", 0}}); p.run(1); p.shot("56-calibrate");
    p.run(10); CHECK(p.ps4.common(Calibrated) == 1);
    p.ps4.state.set("AlivePlayerGUIDs").list = {me.guid, "other", "third", "fourth"};
    p.ps4.state.set("IngamePlayerGUIDs").list = {me.guid, "other", "third", "fourth"};
    p.ps4.state.set("UIState").number = PlayerChoice;
    p.ps4.put(typeOf(Heavy, messageOf(Heavy, Kind::State)), p.ps4.state.write({"AlivePlayerGUIDs", "IngamePlayerGUIDs", "UIState"}));
    p.run(1.2); p.shot("57-choice");
    p.press(Button::Accept); p.run(0.3); p.press(Button::Accept); p.run(0.6); p.shot("58-chosen");
    p.ps4.manage(Pause, Writer().u8(1).data); p.run(0.8); p.shot("59-paused");
    p.ps4.manage(Pause, Writer().u8(0).data); p.run(0.5);
    p.press(Button::Menu); p.run(0.8); p.shot("60-menu"); p.press(Button::Back); p.run(0.5);
    p.ps4.put(typeOf(Heavy, Vibrate), Writer().u16(3).packed(100).packed(50).packed(100).i32(500).data); p.buzz.clear(); p.run(0.6);
    CHECK(!p.buzz.empty());

    p.level(Kings, {{"UIState", ActionLauncher}}); p.shot("61-launcher");
    p.app->sticks(0, 0, 0.7f, -0.7f); p.run(0.4); p.shot("62-aimed");
    p.press(Button::Accept); p.app->sticks(0, 0, 0, 0); p.run(0.3);
    int launches = 0;
    for (auto& g : p.ps4.got) if (g.common < 0 && g.kind == Kind::Launch) { Reader q(g.data); const float x = q.real(), y = q.real(); if (q.u8()) { ++launches; CHECK(x > 0.3f && y > 0.3f); printf("launch %.2f %.2f\n", x, y); } }
    CHECK(launches == 1);
    p.level(Trappy, {{"UIState", ActionSwipe}}); p.shot("63-swipe");
    p.press(Button::Up); p.run(0.2);
    if (const Bytes* b = p.ps4.last(Kind::Swipe)) { Reader q(*b); const float x = q.real(), y = q.real(); CHECK(std::fabs(x) < y); } else CHECK(!"swiped");
    p.ps4.got.clear(); p.drag(-300, 0, 300, 20); p.at(false, 300, 20); p.run(0.2);
    if (const Bytes* b = p.ps4.last(Kind::Swipe)) { Reader q(*b); const float x = q.real(), y = q.real(); CHECK(x > std::fabs(y)); } else CHECK(!"swiped by a finger");

    // --- what only some have
    p.ps4.bytes("PlayersPosition", {2, 0, 5, 0}); p.ps4.bytes("BallonPosition", {4, 6}); p.ps4.bytes("ObstaclesPosition", {6, 4, 3, 3}); p.ps4.bytes("SpikesPosition", {7, 7});
    p.ps4.set({{"FieldsSizeX", 9}, {"FieldsSizeY", 11}, {"TrapToPlace", 0}, {"UIState", 22}}); p.run(1); p.shot("65-field");
    p.press(Button::Right); p.run(0.3); p.shot("66-trap");
    p.press(Button::Accept); p.run(0.3); CHECK(p.ps4.count(Kind::TrapPosition) == 1);

    p.level(Auction, {{"UIState", LookAtTv}});
    p.ps4.bytes("Boosts", {1, 2, 3}); p.ps4.set({{"MoneyForBidding", 12}, {"UIState", 22}}); p.run(1); p.shot("70-auction");
    p.press(Button::Accept); p.run(0.5); p.shot("71-item");
    p.tap(300, -330); p.run(0.3); p.shot("72-bid");
    p.press(Button::Down); p.press(Button::Down); p.press(Button::Down); p.press(Button::Accept); p.run(0.6); p.shot("73-placed");
    CHECK(p.ps4.count(Kind::Bid) == 1);
    p.ps4.set({{"UIState", 24}}); p.run(0.8); p.shot("74-won-bid");
    p.level(AuctionBC, {{"UIState", LookAtTv}});
    p.ps4.bytes("Boosts", {5, 6, 0x2c}); p.ps4.set({{"MoneyForBidding", 7}, {"UIState", 22}}); p.run(1); p.press(Button::Accept); p.run(0.4); p.shot("75-crowns");
    p.level(Final, {{"UIState", LookAtTv}});
    p.ps4.bytes("Boosts", {10, 11, 12, 13}); p.ps4.set({{"MoneyForBidding", 20}, {"UIState", 22}}); p.run(1); p.shot("76-final4");
    p.press(Button::Accept); p.run(0.4); p.shot("77-final4-item");
    p.ps4.set({{"UIState", LookAtTv}}); p.run(0.3); p.ps4.bytes("Boosts", {10, 11, 12, 13, 14, 15}); p.ps4.set({{"UIState", 22}}); p.run(1); p.press(Button::Accept); p.run(0.4); p.shot("78-final6");
    p.level(Chair, {{"UIState", 22}, {"CurrentRound", 1}}); p.shot("80-map");
    for (int i = 0; i < 6 && !p.ps4.count(Kind::Map); ++i) { p.tap((float)(i * 70 - 200), (float)(i * 90 - 150)); p.run(0.3); if (i == 1) p.shot("81-mine"); }
    p.press(Button::Accept); p.run(0.3); CHECK(p.ps4.count(Kind::Map) == 1);
    p.level(Hot, {{"UIState", LookAtTv}});
    p.ps4.text("CurrentGiftPartString", "2:1,");
    p.ps4.state.set("AlivePlayerGUIDs").list = p.ps4.state.set("IngamePlayerGUIDs").list = {me.guid, "other", "third", "fourth"};
    p.ps4.state.set("UIState").number = PlayerChoice; p.ps4.state.set("IsPlayersTurn").number = 1; p.ps4.state.set("CurrentPartPosition").number = 2;
    p.ps4.put(typeOf(Hot, messageOf(Hot, Kind::State)), p.ps4.state.write({"AlivePlayerGUIDs", "IngamePlayerGUIDs", "UIState", "IsPlayersTurn", "CurrentPartPosition"}));
    p.run(1.2); p.shot("82-part");
    p.press(Button::Accept); p.run(0.4); p.press(Button::Accept); p.run(0.4); CHECK(p.ps4.count(Kind::Gift) == 1);
    p.ps4.set({{"UseProgressButton", 1}, {"ProgressButtonDuration", 2}, {"UIState", ActionButton}}); p.run(0.5); p.app->button(Button::Accept, true); p.run(1); p.shot("83-progress"); p.app->button(Button::Accept, false);
    p.ps4.set({{"CurrentRacePosition", 2}, {"UIState", 100}}); p.run(1); p.shot("84-second");
    p.level(Rocket, {{"UIState", ActionButton}}); p.shot("85-rocket");
    p.level(Psycho, {{"UIState", ActionButton}, {"ExplosiveDonutCount", 1}}); p.shot("86-donut");
    p.ps4.set({{"ExplosiveDonutCount", 3}}); p.run(0.5); p.shot("87-donuts");
    p.level(Flap, {{"UIState", 22}}); p.shot("88-flap");
    p.level(Prison, {{"UIState", 26}}); p.shot("89-prison");
    p.ps4.set({{"UIState", 27}}); p.run(0.8); p.shot("90-prison-fox");
    p.ps4.set({{"UIState", 23}}); p.run(0.8); p.shot("91-prison-won");
    p.ps4.set({{"UIState", 25}}); p.run(0.8); p.shot("92-prison-nothing");
    p.level(Chu, {{"UIState", 0x17}, {"ShowBombIcon", 1}}); p.shot("93-tumbling");
    p.ps4.set({{"UIState", 0x1b}, {"PullDuration", 2}}); p.run(0.5); p.app->button(Button::Accept, true); p.run(1); p.shot("94-pull"); p.app->button(Button::Accept, false); p.run(0.1);
    CHECK(p.ps4.count(Kind::Down) == 1 && p.ps4.count(Kind::Up) == 1);
    p.ps4.set({{"UIState", 0x19}}); p.run(0.8); p.shot("95-pulled");
    p.ps4.set({{"UIState", 0x1a}}); p.run(0.8); p.shot("96-fallen");
    p.level(Secret, {{"UIState", 22}}); p.shot("97-call");
    p.press(Button::Accept); p.run(0.3); CHECK(p.ps4.count(Kind::CallAccepted) == 1);
    p.ps4.set({{"UIState", 23}}); p.run(1.2); p.shot("98-talk"); CHECK(p.ps4.count(Kind::CallStarted) == 1);
    p.run(30); CHECK(p.ps4.count(Kind::CallDone) == 1);
    p.ps4.text("TargetPlayerGuid", "other"); p.ps4.set({{"MissionType", 0}, {"UIState", 24}}); p.run(1.2); p.shot("99-message");
    p.press(Button::Accept); p.run(2.5); p.shot("99a-mission");
    p.press(Button::Accept); p.run(1); p.shot("99b-got-it"); p.press(Button::Accept); p.run(1);
    CHECK(p.ps4.count(Kind::AllDone) == 1);
    for (int l : {Ice, Bouncy, Lock, Bike, Jog, Pass}) p.level(l, {{"UIState", ActionButton}}, 0.4);
    p.shot("99c-pass");

    // --- the connection
    p.app->wake(); p.run(0.2); p.shot("a1-lost");
    p.run(8); CHECK(p.app->playing() && p.ps4.connects == 2);
    p.ps4.player(me); p.ps4.scene(Kings); p.run(1);
    net.reachable = false; p.run(20); p.shot("a2-lost-again");
    CHECK(!p.app->playing());
    net.reachable = true; p.press(Button::Accept); p.run(4); CHECK(p.ps4.connects == 3);
    p.press(Button::Menu); p.run(0.8);
    p.press(Button::Up); p.press(Button::Accept); p.run(0.8); p.shot("a3-leave");
    p.press(Button::Up); p.press(Button::Accept); p.run(1.5); p.shot("a4-left"); p.run(3); p.shot("a5-later");
    CHECK(!p.app->playing() && !p.app->quitting());
    printf("%s: %zu MB of pictures\n", prefix.c_str(), p.gpu.bytes >> 20);
}

// A console without a camera, and one whose camera does not work.
static void blind(const std::string& data, const std::string& out, bool broken) {
    net = {};
    Player p(data, out, 1280, 720, false, broken ? "b-" : "n-", "en", broken);
    p.lens.broken = true;
    start(p, false);
    p.press(Button::Accept); p.run(2.5);
    CHECK(p.ps4.connects == 1 && p.app->playing());
    PlayerInfo& me = p.ps4.me;
    me.guid = p.ps4.guid; me.avatar = 9; me.colour = 2;
    p.ps4.player(me);
    p.ps4.scene(Cust); p.run(1);
    p.ps4.set({{"UIState", 22}}); p.run(5);
    p.press(Button::Accept); p.run(1); p.shot("1-no-camera");
    p.press(Button::Accept); p.run(0.3); CHECK(p.ps4.count(Kind::Photo) == 1);
    p.run(12); p.press(Button::Accept); p.run(0.2);
    TextRequest r;
    CHECK(p.app->textWanted(r));
    p.app->entered("Bo", true); p.run(0.5); p.press(Button::Accept); p.run(1.5); p.shot("2-confirm");
    p.press(Button::Accept); p.run(1);
    CHECK(p.ps4.count(Kind::Avatar) == 1);
}

// Without the files of the game nothing is seen, but nothing breaks either.
static void empty() {
    net = {};
    Player p("no-such-folder/", ".", 320, 180, false, "e-", "de");
    p.run(4);
    for (Button b : {Button::Accept, Button::Menu, Button::View, Button::Up, Button::Left}) { p.press(b); p.tap(0, 0); }
    CHECK(!p.app->quitting());
}

int main(int argc, char** argv) {
    for (int loss : {0, 8, 20}) protocol(loss);
    if (argc > 1) {
        const std::string out = argc > 2 ? argv[2] : "", device = argc > 3 ? argv[3] : "switch";
        const char* language = argc > 4 ? argv[4] : "pl";
        if (device == "switch") screens(argv[1], out, 1280, 720, false, "s-", language);
        if (device == "vita") screens(argv[1], out, 960, 544, false, "v-", language);
        if (device == "blind" || device == "broken") blind(argv[1], out, device == "broken");  // one at a time: the photo is kept while the program runs
        if (device == "phone") screens(argv[1], out, 750, 1334, true, "i-", language);
    } else empty();
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
