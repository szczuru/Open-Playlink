// Plays through the application with a made-up PS4 and checks what each side receives.
//   play                                       only the protocol: needs no files
//   play <data folder> [out] [switch|vita|phone] [language]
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

using namespace chimparty;
using namespace playlink;
using chimparty::Down;
using chimparty::Up;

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
        ip = server ? kMe : game ? kPs4 : kPs4 + (uint32_t)net.found.size();
        const int n = std::min(room, (int)s.size());
        std::memcpy(b, s.data(), (size_t)n);
        return n;
    }
};

struct Pressed { std::string panel, item; float value; bool instant; };

// The side of the console.
struct Console {
    Socket socket{true};
    Unet unet{socket};
    Unframer frames;
    struct Got { int message; Bytes data; };
    std::vector<Got> got;
    std::vector<Pressed> pressed;
    std::string guid;
    PlayerInfo me;
    State state;
    int connects = 0, gone = 0;
    double found = 0;

    Console() { unet.random = [](void* to, size_t n) { for (size_t i = 0; i < n; ++i) ((uint8_t*)to)[i] = (uint8_t)rand(); }; unet.listen(kNetwork); }
    void put(int type, const Bytes& b) { for (Bytes& p : frame(type, b)) unet.send(0, std::move(p)); }
    void game(int message, const Bytes& b) { put(typeOf(Game, message), b); }
    void player(bool again) { me.guid = guid; me.again = again; Writer w; writePlayer(w, me); put(typeOf(Manager, PlayerData), w.data); }
    void set(std::initializer_list<std::pair<const char*, int>> v) {
        std::vector<std::string> names;
        for (auto& i : v) { state.set(i.first).number = i.second; names.push_back(i.first); }
        game(StateChanged, state.write(names));
    }
    void text(const char* name, const std::string& t) { state.set(name).text = t; game(StateChanged, state.write({name})); }
    void panel(const std::string& name, const std::vector<std::string>& games = {}, const std::vector<std::string>& off = {}) {
        kip::Json j = kip::Json::object(), a = kip::Json::array(), b = kip::Json::array();
        for (auto& g : games) a.push(g);
        for (auto& g : off) b.push(g);
        state.set("ControlStateJson").text = j.set("PanelName", name).set("CustomGameKeys", a).set("DisabledButtonsOnActivePanel", b).dump();
        state.set("UIState").number = ControlScreen;
        game(StateChanged, state.write({"ControlStateJson", "UIState"}));
    }
    void tick(double t) {
        if (t > found) {
            net.found.clear();
            found = t + 1;
            for (int i = net.consoles; i--;) { const std::string s = "HTTP/1.1 200 Ok\nhost-name:PS4-" + std::to_string(932 + i) + "\nrunning-app-name:Chimparty\n"; net.found.emplace_back(s.begin(), s.end()); }
        }
        unet.tick(t);
        Unet::Event e;
        while (unet.next(e)) {
            if (e.kind == Unet::Event::Connected) { ++connects; frames.clear(); }
            else if (e.kind == Unet::Event::Disconnected) { ++gone; unet.listen(kNetwork); }
            else {
                std::vector<Unframer::Message> in;
                CHECK(frames.take(e.data, in));
                for (auto& m : in) take(m);
            }
        }
    }
    void take(const Unframer::Message& m) {
        Reader r(m.data);
        if (m.type == typeOf(Manager, Introduction)) { guid = r.string(); CHECK(r.packed() == (uint64_t)Link::kBuild && r.left() == 0); return; }
        const int message = m.type - typeOf(Game, 0);
        if (message < 0 || message > Stars) return;
        if (message == Control) { Pressed p; p.panel = r.string(); p.item = r.string(); p.value = r.real(); p.instant = r.u8() != 0; CHECK(r.good() && r.left() == 0); pressed.push_back(p); }
        got.push_back({message, m.data});
    }
    int count(int message) const { int n = 0; for (auto& g : got) n += g.message == message; return n; }
    const Bytes* last(int message) const { for (size_t i = got.size(); i--;) if (got[i].message == message) return &got[i].data; return nullptr; }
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
    CHECK(link.stage() == Link::Joined && ps4.guid == "me");
    ps4.me.avatar = 2;
    ps4.me.photo = Bytes(20000, 7);
    ps4.me.language = "pl-pl";
    ps4.player(true);
    run(12);
    CHECK(link.own() && link.own()->avatar == 2 && link.own()->photo.size() == 20000 && link.own()->again);
    ps4.panel("CustomGamePanel", {"Jungle_Tug", "Pirate_Race"});
    ps4.game(Vibrate, Writer().u16(3).packed(0).packed(70).packed(2288).i32(4).data);
    ps4.game(Stars, Writer().packed(300).data);
    run(6);
    CHECK(link.state().screen() == ControlScreen && link.state().text("ControlStateJson").find("Pirate_Race") != std::string::npos);
    int buzz = 0, stars = 0;
    for (auto& e : events) { if (e.type == Link::Event::Vibrate) buzz += e.pattern.size() == 3 && e.pattern[2] == 2288 && e.number == 4; if (e.type == Link::Event::Stars) stars += e.number; }
    CHECK(buzz == 1 && stars == 300);
    for (int i = 0; i < 50; ++i) link.send(Down, Writer().packed((uint32_t)i).data);
    run(12);
    CHECK(ps4.count(Down) == 50);
    int next = 0;
    for (auto& g : ps4.got) if (g.message == Down) { Reader r(g.data); CHECK((int)r.packed() == next++ && r.left() == 0); }
    // Nonsense must do no harm.
    for (int i = 0; i < 300; ++i) {
        Bytes b((size_t)(rand() % 40));
        for (auto& c : b) c = (uint8_t)rand();
        ps4.put(i % 2 ? typeOf(Game, rand() % 14) : 25000 + rand() % 800, b);
        if (i % 40 == 0) ps4.put(typeOf(Manager, rand() % 3), b);
        run(0.05);
    }
    run(5);
    CHECK(link.stage() == Link::Joined);
    for (int i = 0; i < 3000; ++i) { Bytes b((size_t)(rand() % 60)); for (auto& c : b) c = (uint8_t)rand(); State s; s.read(b); Unframer u; std::vector<Unframer::Message> m; u.take(b, m); }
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
    double t = 0;

    Player(const std::string& data, const std::string& o, int w, int h, bool phone, const std::string& p, const char* language, bool camera = true, const std::string& saved = "") : out(o), prefix(p) {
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
        if (!saved.empty()) writeFile(system.saves + "settings.json", saved);
        screen.resize((size_t)w * h);
        soundFiles(system);
        app = createProgram({system, gpu, sound, [] { return std::make_unique<Socket>(false); }});
    }
    kip::Json saved() { std::vector<uint8_t> b; readFile(system.saves + "settings.json", b); return kip::Json::parse((const char*)b.data(), b.size()); }
    void run(double s) {
        for (const double end = t + s; t < end; t += 1 / 30.0) {
            ps4.tick(t);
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
    void drag(float x, float y, float tx, float ty) { at(true, x, y); run(0.05); for (int i = 1; i <= 6; ++i) { at(true, x + (tx - x) * (float)i / 6, y + (ty - y) * (float)i / 6); run(0.04); } at(false, tx, ty); run(0.1); }
    void join() { run(0.5); press(Button::Accept); net.consoles = 1; for (int i = 0; i < 12 && !ps4.connects; ++i) run(1); ps4.me.avatar = 1; ps4.player(true); run(1); }
};

static const char* const kReady = "{\"opened\":1,\"guid\":\"abc\"}";

static void screens(const std::string& data, const std::string& out, int w, int h, bool phone, const std::string& prefix, const char* language) {
    net = {};
    net.consoles = 0;
    Player p(data, out, w, h, phone, prefix, language);
    p.run(1); p.shot("01-first");
    p.press(Button::Accept); p.run(0.5); p.shot("02-second");
    p.press(Button::Accept); p.run(1.5); p.shot("03-searching");
    CHECK(net.probes > 0 && p.saved()["opened"].asInt() == 1 && p.saved()["unlocked"].items().size() == 9 && p.saved()["wrapped"].items().empty());
    p.run(10); p.shot("04-notfound");
    p.press(Button::Down); p.press(Button::Accept); p.run(0.3); p.shot("05-help");
    p.press(Button::Accept); p.run(0.3); p.shot("06-help2");
    p.press(Button::Back); p.press(Button::Back); p.run(0.2); 
    p.press(Button::Back); p.run(0.5); p.shot("07-start");
    p.press(Button::Menu); p.run(0.3); p.shot("08-settings");
    p.press(Button::Back); p.run(0.1);
    net.consoles = 6;
    p.press(Button::Accept); p.run(3); p.shot("09-list");
    p.press(Button::Address); p.run(0.3);
    TextRequest r;
    CHECK(p.app->textWanted(r) && r.address);
    p.shot("10-address");
    p.app->entered("192.168.1.16", true); p.run(0.2); p.shot("11-connecting");
    if (!p.app->playing()) { p.press(Button::Accept); }
    p.run(2);
    CHECK(p.ps4.connects == 1 && !p.ps4.guid.empty() && p.app->playing());

    p.ps4.me.avatar = 1;
    p.ps4.player(true);
    p.ps4.set({{"UIState", LookAtTv}});
    p.run(1); p.shot("12-tv");
    CHECK(p.ps4.count(Props) == 1);
    p.ps4.player(false); p.run(0.5);
    CHECK(p.ps4.count(Props) == 1);
    p.ps4.set({{"UIState", Wait}}); p.run(1); p.shot("13-wait");
    p.ps4.set({{"UIState", TakePicture}}); p.run(1); p.shot("14-camera");
    CHECK(p.lens.on);
    p.press(Button::Accept); p.run(0.3); p.shot("15-photo");
    CHECK(!p.lens.on && p.ps4.count(Photo) == 0);
    p.press(Button::Accept, 0.2); p.run(0.5);
    CHECK(p.ps4.count(Photo) == 0);
    p.press(Button::Accept, 0.7); p.run(1);
    CHECK(p.ps4.count(Photo) == 1);

    // --- the remote control
    const char* const panels[] = {"LoadingReadyPanel", "LoadingReadyNoTutorialPanel", "LobbyPanel", "JourneyModePanel", "CustomModePanel", "SurvivalModePanel", "BlitzModePanel", "SurvivalModeDifficultyPanel", "BlitzModeTeamsPanel", "SurvivalModeErrorPanel"};
    int number = 0;
    for (const char* name : panels) {
        p.ps4.panel(name); p.run(0.5);
        p.shot(("20-" + std::to_string(number++) + "-" + name).c_str());
    }
    p.ps4.panel("LobbyPanel"); p.run(0.4);
    p.ps4.pressed.clear();
    p.press(Button::Accept, 0.4); p.run(1);
    CHECK(p.ps4.pressed.size() == 2 && p.ps4.pressed[0].panel == "LobbyPanel" && p.ps4.pressed[0].value == 1 && !p.ps4.pressed[0].instant && p.ps4.pressed[1].value == 0);
    p.ps4.pressed.clear();
    p.app->button(Button::Accept, true); p.run(0.5); p.shot("21-holding"); p.run(1); p.app->button(Button::Accept, false); p.run(0.3);
    CHECK(p.ps4.pressed.size() == 1);
    p.ps4.panel("SurvivalModeDifficultyPanel"); p.run(0.3);
    p.ps4.pressed.clear();
    p.press(Button::Back, 0.7); p.run(0.2);
    CHECK(p.ps4.pressed.size() == 1 && p.ps4.pressed[0].panel == "SurvivalModeDifficultyPanel");
    std::vector<std::string> games{"Jungle_Tug", "Pirate_Race", "Haunted_Race"};
    p.ps4.panel("CustomGamePanel"); p.run(0.6); p.shot("22-custom");
    p.press(Button::Accept); p.run(0.6); p.shot("23-themes");
    p.press(Button::Accept); p.run(0.4);
    CHECK(p.ps4.count(CustomGame) == 1);
    std::string level;
    if (const Bytes* b = p.ps4.last(CustomGame)) { Reader r2(*b); level = r2.string(); CHECK(!level.empty() && r2.packed() == 1); }
    p.press(Button::Back); p.run(0.5);
    games = {"Jungle_" + level, "Pirate_" + level, "Jungle_" + level};
    p.ps4.panel("CustomGamePanel", games); p.run(0.6); p.shot("24-queue");
    for (int i = 0; i < 7; ++i) games.push_back((i % 2 ? "Alien_" : "Wizard_") + level);
    p.ps4.panel("CustomGamePanel", games); p.run(0.6); p.shot("25-full");
    p.ps4.panel("CustomGamePanel", {games[0]}, {"PlayCustomGame"}); p.run(0.6); p.shot("26-disabled");

    // --- playing
    p.ps4.got.clear(); p.buzz.clear();
    p.ps4.set({{"UIState", ActionButton}, {"CurrentGameMechanic", 5}, {"ActionButtonInteractable", 1}, {"ActionButtonDoAttract", 1}, {"ShouldShowTapText", 1}});
    p.run(0.7); p.shot("30-button");
    CHECK(!p.buzz.empty());
    p.app->button(Button::Accept, true); p.run(0.4); p.shot("31-pressed"); p.app->button(Button::Accept, false); p.run(0.4);
    CHECK(p.ps4.count(Down) == 1 && p.ps4.count(Up) == 1);
    if (phone) { p.tap(0, -200, 0.2); CHECK(p.ps4.count(Down) == 2 && p.ps4.count(Up) == 2); }
    p.ps4.set({{"CurrentGameMechanic", 2}, {"ShouldShowTapText", 0}, {"IsInBongoTime", 1}, {"IsOwningCoconut", 1}}); p.run(0.8); p.shot("32-coconut");
    p.ps4.set({{"IsInBongoTime", 0}, {"IsOwningCoconut", 0}}); p.run(1); p.ps4.set({{"GameSpecificParam", 1}}); p.run(1); p.shot("33-bucket");
    p.ps4.set({{"GameSpecificParam", 0}}); p.run(0.8); p.ps4.set({{"GameSpecificParam", 2}}); p.run(1); p.shot("34-beehive");
    p.ps4.set({{"GameSpecificParam", 0}}); p.run(0.8); p.ps4.set({{"GameSpecificParam", 3}}); p.run(1); p.shot("35-pineapple");
    p.ps4.set({{"GameSpecificParam", 0}, {"ActionButtonInteractable", 0}}); p.run(0.8); p.shot("36-disabled");
    const int downs = p.ps4.count(Down);
    p.press(Button::Accept); CHECK(p.ps4.count(Down) == downs);
    p.ps4.set({{"ActionButtonInteractable", 1}, {"IsServerPaused", 1}}); p.run(0.5); p.shot("37-paused");
    p.ps4.set({{"IsServerPaused", 0}}); p.run(0.5); p.shot("38-again");
    p.ps4.game(Vibrate, Writer().u16(0).i32(3).data); p.run(0.3);
    CHECK(!p.buzz.empty() && p.buzz.back() == 1000);

    // --- stars and presents
    p.ps4.set({{"UIState", LookAtTv}});
    p.ps4.game(Stars, Writer().packed(4).data); p.run(0.8); p.shot("40-stars"); p.run(0.8); p.shot("41-stars2"); p.run(3);
    CHECK(p.saved()["stars"].asInt() == 4);
    p.ps4.game(Stars, Writer().packed(12).data); p.run(14); p.shot("42-present");
    CHECK(p.saved()["stars"].asInt() == 16 && p.saved()["wrapped"].items().size() == 1);
    auto open = [&] { for (int i = 0; i < 6; ++i) p.press(Button::Up); for (int i = 0; i < 3; ++i) p.press(Button::Left); p.press(Button::Accept); p.run(1.2); };
    open(); p.shot("43-wardrobe");
    const int sent = p.ps4.count(Props);
    p.press(Button::Accept); p.run(0.8); p.shot("44-opened");
    p.press(Button::Accept); p.run(1); p.shot("45-taken");
    CHECK(p.ps4.count(Props) == sent + 1 && p.saved()["wrapped"].items().empty());
    p.press(Button::Accept); p.run(1); p.shot("46-things");
    p.press(Button::Down); p.press(Button::Right); p.run(0.2); p.shot("47-chosen");
    p.press(Button::Accept); p.run(0.5); p.shot("48-worn");
    p.press(Button::Back); p.run(1); p.shot("49-back");
    p.press(Button::Back); p.run(0.4);

    p.ps4.set({{"UIState", GameList}}); p.run(0.5); p.shot("50-games");
    p.press(Button::Accept); p.run(0.4); p.shot("51-themes");
    p.ps4.set({{"UIState", Win}}); p.run(0.4); p.shot("52-won");
    p.press(Button::Menu); p.run(0.3); p.shot("53-settings");

    // --- lost and found again
    p.press(Button::Back);
    net.reachable = false; p.run(8); p.shot("60-reconnect");
    net.reachable = true;
    const int before = p.ps4.connects;
    p.run(4);
    if (p.ps4.connects > before) { p.ps4.player(true); p.ps4.set({{"UIState", LookAtTv}}); p.run(1); p.shot("61-back"); }
    else { p.run(4); p.shot("61-gone"); }
    p.system.ip = 0; p.app->resized(p.system); p.run(3); p.shot("62-nowifi");
    p.system.ip = kMe; p.app->resized(p.system); p.run(3);
    p.app->leave(); p.run(1);
}

// Fingers and buttons at random, states at random.
static void blind(const std::string& data, const std::string& out, unsigned seed) {
    srand(seed);
    net = {};
    Player p(data, out, 960, 544, seed % 2 == 0, "blind-", "de", seed % 3 != 0, kReady);
    p.lens.broken = seed % 5 == 0;
    p.join();
    const char* const panels[] = {"LobbyPanel", "CustomGamePanel", "BlitzModeTeamsPanel", "nothing", "", "SurvivalModePanel", "JourneyModePanel"};
    const char* const names[] = {"UIState", "CurrentGameMechanic", "GameSpecificParam", "IsInBongoTime", "IsOwningCoconut", "ActionButtonInteractable", "ActionButtonDoAttract", "IsServerPaused"};
    for (int i = 0; i < 260; ++i) {
        switch (rand() % 9) {
            case 0: p.ps4.set({{"UIState", rand() % 14}}); break;
            case 1: { std::vector<std::string> g; for (int k = rand() % 12; k--;) g.push_back(rand() % 4 ? "Jungle_Tug" : rand() % 2 ? "_" : "x"); p.ps4.panel(panels[rand() % 7], g, {"PlayCustomGame", "Remove_Jungle_Tug_0"}); break; }
            case 2: p.ps4.set({{names[1 + rand() % 7], rand() % 5}}); break;
            case 3: p.ps4.game(Stars, Writer().packed((uint32_t)(rand() % 30)).data); break;
            case 4: p.app->button((Button)(rand() % 12), true); p.run(0.05 * (rand() % 6)); for (int b = 0; b < 12; ++b) p.app->button((Button)b, false); break;
            case 5: p.drag((float)(rand() % 1200 - 600), (float)(rand() % 2200 - 1100), (float)(rand() % 1200 - 600), (float)(rand() % 2200 - 1100)); break;
            case 6: if (rand() % 12 == 0) p.app->wake(); break;
            default: p.tap((float)(rand() % 1200 - 600), (float)(rand() % 2200 - 1100), 0.02 * (rand() % 40)); break;
        }
        p.run(0.05);
        TextRequest r;
        if (p.app->textWanted(r)) p.app->entered(rand() % 2 ? "192.168.1.16" : "x", rand() % 3 != 0);
        if (rand() % 25 == 0 && !p.ps4.guid.empty()) p.ps4.player(true);
    }
}

// All that can be won: nothing twice, and the end of it.
static void everything(const std::string& data, const std::string& out) {
    net = {};
    Player p(data, out, 1280, 720, false, "all-", "en", false, kReady);
    p.join();
    p.ps4.set({{"UIState", LookAtTv}});
    for (int i = 0; i < 60; ++i) { p.ps4.game(Stars, Writer().packed(20).data); p.run(0.2); }
    p.run(20);
    const kip::Json s = p.saved();
    std::set<int> ids;
    for (auto& i : s["unlocked"].items()) ids.insert(i.asInt());
    CHECK(ids.size() == 36 && s["unlocked"].items().size() == 36 && !ids.count(15) && s["starsAfter"].asInt() > 0);
    p.shot("all");
    for (int i = 0; i < 6; ++i) p.press(Button::Up);
    for (int i = 0; i < 3; ++i) p.press(Button::Left);
    p.press(Button::Accept); p.run(1);
    for (int i = 0; i < 27; ++i) { p.press(Button::Accept); p.run(4); }
    p.shot("opened");
    CHECK(p.saved()["wrapped"].items().empty());
    p.ps4.set({{"UIState", TakePicture}}); p.press(Button::Back); p.run(1.5); p.shot("nocamera");
    p.press(Button::Accept); p.run(0.4); p.shot("dummy");
    p.press(Button::Accept, 0.8); p.run(1);
    CHECK(p.ps4.count(Photo) == 1);
}

static void empty() {                                       // a program without the files of an APK
    net = {};
    Player p("nothing-here/", "", 1280, 720, false, "empty-", "en");
    p.run(1);
    for (int b = 0; b < 12; ++b) { p.press((Button)b); }
    p.join();
    p.ps4.panel("CustomGamePanel", {"Jungle_Tug"}); p.run(0.3);
    for (int s = 0; s < 13; ++s) { p.ps4.set({{"UIState", s}}); p.run(0.2); p.press(Button::Accept); p.tap(0, 0); }
    p.ps4.game(Stars, Writer().packed(50).data); p.run(2);
}

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) {
        protocol(0);
        protocol(12);
        empty();
    } else {
        const std::string data = argv[1], out = argc > 2 ? argv[2] : "", device = argc > 3 ? argv[3] : "switch", language = argc > 4 ? argv[4] : "pl";
        if (device == "vita") screens(data, out, 960, 544, false, "vita-", language.c_str());
        else if (device == "phone") screens(data, out, 750, 1334, true, "phone-", language.c_str());
        else if (device == "blind") blind(data, out, (unsigned)atoi(language.c_str()));
        else if (device == "all") everything(data, out);
        else screens(data, out, 1280, 720, false, "switch-", language.c_str());
    }
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
