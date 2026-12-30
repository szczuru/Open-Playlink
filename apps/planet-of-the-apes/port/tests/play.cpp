// Plays through the application with a made-up PS4 and checks what each side receives.
//   play                                       only the protocol: needs no files
//   play <data folder> [out] [switch|vita|phone]
//                                              all screens, with the files made from an APK; pictures of them go to `out`
#include "../core/front.hpp"
#include "../../../../shared/platform/common/raster.hpp"

#include <algorithm>
#include <chrono>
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

using namespace apes;
using namespace playlink;
using kip::Json;

static int checks = 0, failures = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; printf("line %d: %s\n", __LINE__, #x); } } while (0)

static constexpr uint32_t kPs4 = 0xC0A80110, kMe = 0xC0A80122;

struct Net {
    bool reachable = true, open = false, slow = false;
    int port = 1000, tries = 0, probes = 0;
    std::string up, down;
    std::deque<std::string> found;
} net;

struct Tcp : ITcp {
    bool connect(uint32_t ip, int port) override {
        CHECK(ip == kPs4 && port >= 1000 && port <= 1010);
        ++net.tries;
        net.up.clear(); net.down.clear();
        net.open = net.reachable && port == net.port;
        return net.open;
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

// The side of the console.
struct Console {
    int consoles = 1, connects = 0, pings = 0;
    bool here = true, quiet = false, instant = true;
    std::string id, language, app = "Planet of the Apes: Last Frontier";
    std::vector<Json> actions;
    double ping = 0, found = 0;

    void say(Packet p, const std::string& json) { net.down += pack(p, json); }
    void seat() { say(Joined, R"({"player_id":1,"player_colour":"#C83232","tiebreaker_hold_time":1500})"); }
    void state(const std::string& json) { say(ChangeState, json); }
    void tick(double t) {
        if (here && t > found) {
            found = t + 1;
            for (int i = consoles; i--;) net.found.push_back("HTTP/1.1 200 Ok\nhost-name:PS4-" + std::to_string(932 + i) + "\nrunning-app-name:" + app + "\n");
        }
        Packet type;
        std::string json;
        bool broken = false;
        while (unpack(net.up, type, json, broken)) {
            const Json j = Json::parse(json);
            CHECK(j.isObject());
            if (type == ConnectRequest) {
                ++connects;
                id = j["device_id"].asString();
                language = j["lang"].asString();
                CHECK(j["platform"].asString() == "Android" && id.size() == 32);
                say(Connected, "{}");
                if (instant) seat();
            } else if (type == ClientAction) { CHECK(j.members().size() > 1 && j.members()[0].first == "device_id" && j["device_id"].asString() == id); actions.push_back(j); }
            else if (type == KeepAlive) ++pings;
            else CHECK(!"a packet of the console");
        }
        CHECK(!broken);
        if (net.open && !quiet && t > ping) { ping = t + 1; say(KeepAlive, "null"); }
    }
    std::string last(const char* key) const { return actions.empty() ? "" : actions.back()[key].type() == Json::Bool ? (actions.back()[key].asBool() ? "true" : "false") : actions.back()[key].asString(); }
};

static void protocol() {
    Tcp tcp;
    Link link(tcp);
    Console ps4;
    link.deviceId = std::string(32, 'a');
    double t = 100;
    auto run = [&](double s) { for (const double end = t + s; t < end; t += 1 / 60.0) { ps4.tick(t); link.tick(t); } };
    net.port = 1003;
    net.slow = true;
    link.tick(t);
    link.connect(kPs4);
    run(1);
    CHECK(link.state() == Link::IsConnected && net.tries == 4);
    link.join();
    run(1);
    CHECK(link.state() == Link::SignedIn && link.player() == 1 && link.colour() == "C83232" && link.holdTime() == 1.5f);
    ps4.state("{\"State\":\"Game\",\"text\":\"" + std::string(5000, 'x') + "\"}");
    run(20);
    CHECK(link.hasMessage() && link.next()["text"].asString().size() == 5000);
    CHECK(ps4.pings > 15);
    link.choose("Left", "n1", 1);
    link.key("Enter", true, -1);
    run(2);
    CHECK(ps4.actions.size() == 2 && ps4.actions[0].dump() == "{\"device_id\":\"" + link.deviceId + R"(","type":"choice","choice":"Left","node":"n1","player_id":1})");
    CHECK(ps4.actions[1].dump() == "{\"device_id\":\"" + link.deviceId + R"(","type":"key_press","key_name":"Enter","key_down":true})");
    ps4.say(KeepAlive, "{}");
    run(0.3);
    CHECK(link.hasMessage() && link.next()["colorValue"].asString() == "#000000");
    ps4.quiet = true;
    run(28);
    CHECK(link.state() == Link::SignedIn);
    run(4);
    CHECK(link.state() == Link::Disconnected);
    ps4.quiet = false;
    net.slow = false;
    link.connect(kPs4); run(0.2); link.join(); run(0.2);
    ps4.say(Kick, "{}"); run(0.1);
    CHECK(link.state() == Link::Disconnected);
    // Nonsense must do no harm.
    for (int i = 0; i < 300; ++i) {
        link.connect(kPs4); run(0.1);
        for (int k = rand() % 40; k--;) net.down += (char)(rand() & 255);
        if (i % 3 == 0) ps4.state(std::string(rand() % 5, '{') + "[1,");
        net.up.clear();
        for (int k = 0; k < 6; ++k) { link.tick(t); t += 0.016; }
        while (link.hasMessage()) link.next();
        net.up.clear();
    }
    net.reachable = false; net.tries = 0;
    link.connect(kPs4); run(1);
    CHECK(net.tries == 11 && link.state() == Link::Disconnected);
    net = {};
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
    std::vector<int> buzz;
    std::string out, prefix;
    double t = 0, work = 0;
    int drawn = 0, frames = 0;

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
        system.random = [](void* to, size_t n) { for (size_t i = 0; i < n; ++i) ((uint8_t*)to)[i] = (uint8_t)rand(); };
        system.vibrate = [this](int ms) { buzz.push_back(ms); };
        remove((system.saves + "settings.json").c_str());
        screen.resize((size_t)w * h);
        app = createProgram({system, gpu, sound, [] { return std::make_unique<Socket>(); }});
    }
    void run(double s) {
        for (const double end = t + s; t < end; t += 1 / 30.0) {
            ps4.tick(t);
            app->update(t);
            app->draw();
            const auto from = std::chrono::steady_clock::now();
            drawn += gpu.finish(screen.data(), system.width, system.height, system.width);
            work += std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count();
            ++frames;
        }
    }
    void shot(const char* name) { if (!out.empty()) stbi_write_png((out + "/" + prefix + name + ".png").c_str(), system.width, system.height, 4, screen.data(), system.width * 4); }
    void press(Button b, double hold = 0.1) { app->button(b, true); run(hold); app->button(b, false); run(0.1); }
    // Units of the canvas from its middle, y up.
    void at(bool down, float x, float y) { const float k = (float)system.height / 600; app->touch(0, down, (float)system.width / 2 + x * k, (float)system.height / 2 - y * k); }
    void tap(float x, float y, double hold = 0.1) { at(true, x, y); run(hold); at(false, x, y); run(0.1); }
};

static void screens(const std::string& data, const std::string& out, int w, int h, bool phone, const std::string& prefix, const char* language) {
    Player p(data, out, w, h, phone, prefix, language);
    p.run(1.5); p.shot("01-imaginarium");
    p.run(2); p.shot("02-imaginati");
    p.run(3); p.shot("03-title");
    p.press(Button::Accept); p.run(1.5); p.shot("04-consoles");
    p.run(1.5); p.shot("05-consoles");
    p.ps4.consoles = 9; p.run(2); for (int i = 0; i < 7; ++i) p.press(Button::Down); p.shot("06-many");
    p.press(Button::Back); p.run(1.2);
    p.press(Button::Up); p.press(Button::Right); p.shot("07-title-focus");
    p.ps4.consoles = 1; p.run(8);
    p.press(Button::Address); p.run(0.1);
    TextRequest r;
    CHECK(p.app->textWanted(r) && r.address);
    p.ps4.instant = false;
    p.app->entered("192.168.1.16", true);
    p.run(0.3); p.shot("08-connecting"); p.run(1.5);
    CHECK(p.app->playing() && p.ps4.connects == 1 && p.ps4.language == std::string(language));
    p.ps4.seat(); p.run(0.5);
    p.ps4.state(R"({"State":"Loading"})"); p.run(2); p.shot("09-loading");
    p.ps4.state(R"({"State":"Menu","ChoiceType":"None"})"); p.run(3); p.shot("10-none");
    p.ps4.state(R"({"State":"Menu"})"); p.run(2); p.shot("11-controller");
    p.press(Button::Up);
    CHECK(p.ps4.actions.size() == 2 && p.ps4.last("key_name") == "Gamepad_DPad_Up" && p.ps4.last("key_down") == "false" && p.ps4.actions[1]["player_id"].asInt() == 1);
    p.app->button(Button::Accept, true); p.run(0.1); p.shot("12-pressed");
    CHECK(p.ps4.last("key_name") == "Enter" && p.ps4.last("key_down") == "true");
    p.app->button(Button::Accept, false); p.run(0.1);

    p.press(Button::LeftShoulder); p.run(1.5); p.shot("13-factions");
    p.press(Button::Right); p.press(Button::Accept); p.run(1.5); p.shot("14-characters");
    p.press(Button::Accept); p.run(2); p.shot("15-character");
    p.press(Button::Right); p.run(3); p.shot("16-next");
    p.at(true, 200, 0); p.run(0.1); p.at(true, 50, 0); p.run(0.1); p.at(true, -100, 0); p.run(0.1); p.at(false, -100, 0); p.run(3); p.shot("17-swiped");
    p.ps4.state(R"({"State":"Loading"})"); p.run(1);
    for (int i = 0; i < 3; ++i) { p.press(Button::Back); p.run(1.2); }
    p.shot("18-back-loading");

    p.buzz.clear();
    p.ps4.state(R"({"State":"Game"})"); p.run(1.5); p.shot("19-idle");
    p.ps4.state(R"({"State":"Game","ChoiceType":"Choice","HasTieBreaker":false,"IsTiebreakerMode":false,"CurrentNode":"N17","LeftChoiceText":"Zaatakuj ludzi","RightChoiceText":"Zaproponuj pokój i poczekaj na odpowiedź","LeftToneText":"Gniewnie","RightToneText":"Spokojnie"})");
    p.run(1.8); p.shot("20-choice");
    CHECK(p.buzz == std::vector<int>{200});
    p.drawn = p.frames = 0; p.work = 0; p.run(1);
    printf("%s %.1f ms a picture, %d of %d drawn\n", prefix.c_str(), p.work * 1000 / p.frames, p.drawn, p.frames);
    size_t n = p.ps4.actions.size();
    p.press(Button::Left, 0.2); p.shot("21-chosen");
    CHECK(p.ps4.actions.size() == n + 1 && p.ps4.last("choice") == "Left" && p.ps4.last("node") == "N17");
    p.run(1);
    // A tie: this player may decide.
    p.ps4.state(R"({"State":"Game","ChoiceType":"Choice","HasTieBreaker":true,"IsTiebreakerMode":true,"ChoiceDirection":"Left","CurrentNode":"N17","LeftChoiceText":"Zaatakuj","RightChoiceText":"Poczekaj"})");
    p.buzz.clear(); p.run(2); p.shot("22-tiebreaker");
    CHECK(p.buzz.size() >= 3 && p.buzz[0] == 25);
    n = p.ps4.actions.size();
    p.press(Button::Right, 1); p.run(0.2);
    CHECK(p.ps4.actions.size() == n);           // too short
    p.app->button(Button::Right, true); p.run(0.7); p.shot("23-holding"); p.run(1); p.app->button(Button::Right, false); p.run(0.1);
    CHECK(p.ps4.actions.size() == n + 1 && p.ps4.last("choice") == "Right");
    p.ps4.state(R"({"State":"Game","ChoiceType":"Choice","IsTiebreakerMode":false,"LeftChoiceText":"","RightChoiceText":""})"); p.run(1.5);
    // Another one decides: holding what this player chose does nothing.
    p.ps4.state(R"({"State":"Game","ChoiceType":"Choice","HasTieBreaker":false,"IsTiebreakerMode":false,"LeftChoiceText":"Tak","RightChoiceText":"Nie"})"); p.run(1.5);
    p.ps4.state(R"({"State":"Game","ChoiceType":"Choice","HasTieBreaker":false,"IsTiebreakerMode":true,"ChoiceDirection":"Left","LeftChoiceText":"Tak","RightChoiceText":"Nie"})"); p.run(1); p.shot("24-others-tie");
    n = p.ps4.actions.size();
    p.press(Button::Left, 2); CHECK(p.ps4.actions.size() == n);
    p.ps4.state(R"({"State":"Game","ChoiceType":"Choice","LeftChoiceText":"","RightChoiceText":""})"); p.run(1.5);

    p.ps4.state(R"({"State":"Game","ChoiceType":"OneShot","CurrentNode":"N18","LeftChoiceText":"Skocz"})"); p.run(1); p.shot("25-oneshot");
    p.press(Button::Accept);
    CHECK(p.ps4.last("key_name") == "Enter");
    p.press(Button::Menu);
    CHECK(p.ps4.last("key_name") == "Gamepad_Special_Right");
    p.ps4.state(R"({"State":"Paused","IsPausingPlayer":false})"); p.run(1.5); p.shot("26-paused");
    p.ps4.state(R"({"State":"Paused","IsPausingPlayer":"True"})"); p.run(1.5); p.shot("27-pausing");
    p.ps4.state(R"({"State":"Tutorial"})"); p.run(1.5); p.shot("28-tutorial");
    p.ps4.state(R"({"colorValue":"#32C850"})"); p.run(0.5); p.shot("29-colour");

    p.app->wake(); p.run(3);
    CHECK(p.app->playing() && p.ps4.connects == 2);
    p.ps4.seat(); p.run(0.5);
    net.open = false; p.run(1.5); p.shot("30-lost");
    CHECK(!p.app->playing());
    p.press(Button::Accept); p.run(2);
    CHECK(p.app->playing() && p.ps4.connects == 3);
    net.open = net.reachable = false; p.run(2);
    p.press(Button::Accept); p.run(4); p.shot("31-failed");
    CHECK(!p.app->playing());
    p.press(Button::Back); p.run(2); p.shot("32-list");
    p.ps4.here = false; p.press(Button::Back); p.run(8);
    p.system.ip = 0; p.app->resized(p.system);
    p.press(Button::Accept); p.run(1.5); p.shot("33-no-wifi");
    p.press(Button::Accept); p.run(1.5); p.shot("34-hotspot");
    p.press(Button::Back); p.run(1.5); p.press(Button::Back); p.run(0.2);
    CHECK(p.app->quitting() == !phone);
    printf("%s: %zu MB of pictures\n", prefix.c_str(), p.gpu.bytes >> 20);
}

int main(int argc, char** argv) {
    protocol();
    if (argc > 1) {
        const std::string out = argc > 2 ? argv[2] : "", device = argc > 3 ? argv[3] : "switch";
        const char* language = argc > 4 ? argv[4] : "pl";
        if (device == "switch") screens(argv[1], out, 1280, 720, false, "s-", language);
        if (device == "vita") screens(argv[1], out, 960, 544, false, "v-", language);
        if (device == "phone") screens(argv[1], out, 1334, 750, true, "i-", language);
    }
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
