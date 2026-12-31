// Plays through the application with a made-up PS4 and checks what each side receives.
//   play                                       only the protocol: needs no files
//   play <data folder> [out] [switch|vita|phone] [language]
//                                              all screens, with the files made from an APK; pictures of them go to `out`
#include "../core/link.hpp"
#include "../../../../shared/core/program.hpp"
#include "../../../../shared/core/photo.hpp"
#include "../../../../shared/platform/common/raster.hpp"
#include "../../../knowledge-is-power/port/core/text.hpp"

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

using namespace wordhunters;
using namespace playlink;

static int checks = 0, failures = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; printf("line %d: %s\n", __LINE__, #x); } } while (0)

static constexpr uint32_t kPs4 = 0xC0A80110, kMe = 0xC0A80122;

static struct Net {
    int loss = 0, consoles = 1, version = kVersion;
    int port = 0;                                           // of the phone's socket: a new one each time it is opened
    std::deque<std::pair<int, Bytes>> toServer;             // with the port it came from
    std::deque<Bytes> toClient;
    std::deque<std::pair<uint32_t, Bytes>> found;
} net;

struct Socket : kip::IUdp {
    bool server, finds = false;
    int peer = 0;                                           // the console talks with one port until it gives it up
    explicit Socket(bool s) : server(s) {}
    bool open(int port) override {
        finds = port == kFindFrom;
        if (server) peer = 0;
        else if (!finds) { ++net.port; net.toClient.clear(); }
        return true;
    }
    void close() override {}
    bool sendTo(uint32_t ip, int port, const uint8_t* d, int n) override {
        if (!server && port == kFindPort) {
            CHECK(n == 2 + (int)std::strlen(kAsk) && !std::memcmp(d + 2, kAsk, (size_t)n - 2) && d[0] == 0 && d[1] == n - 2);
            for (int i = 0; i < net.consoles; ++i) if (ip == 0xFFFFFFFF || ip == kPs4 + (uint32_t)i) {
                const std::string s = std::string(kAnswer) + "PS4-93" + std::to_string(i) + "::/" + std::to_string(net.version);
                Bytes b{(uint8_t)(s.size() >> 8), (uint8_t)s.size()};
                b.insert(b.end(), s.begin(), s.end());
                net.found.push_back({kPs4 + (uint32_t)i, b});
            }
            return true;
        }
        if (!server) CHECK(ip == kPs4 && port == kPort);
        if (rand() % 100 < net.loss) return true;
        if (!server) net.toServer.push_back({net.port, Bytes(d, d + n)});
        else if (peer == net.port) net.toClient.emplace_back(d, d + n);
        return true;
    }
    int receive(uint8_t* b, int room, uint32_t& ip) override {
        Bytes s;
        if (finds) { if (net.found.empty()) return 0; ip = net.found.front().first; s = net.found.front().second; net.found.pop_front(); }
        else if (server) {
            while (!net.toServer.empty() && peer && net.toServer.front().first != peer) net.toServer.pop_front();
            if (net.toServer.empty()) return 0;
            peer = net.toServer.front().first; s = net.toServer.front().second; net.toServer.pop_front(); ip = kMe;
        } else {
            if (net.toClient.empty()) return 0;
            s = net.toClient.front(); net.toClient.pop_front(); ip = kPs4;
        }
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
    std::vector<Json> got;
    std::vector<std::string> raw;
    std::string uid;
    std::map<int, std::string> parts;
    int connects = 0, gone = 0, dead = 0, next = 0;
    double pinged = 0;
    bool there = false;

    Console() { unet.random = [](void* to, size_t n) { for (size_t i = 0; i < n; ++i) ((uint8_t*)to)[i] = (uint8_t)rand(); }; unet.listen(kNetwork); }
    void put(int type, const Bytes& b, int channel = 0) { for (Bytes& p : frame(type, b)) unet.send(channel, std::move(p)); }
    void text(const std::string& s) { Bytes b = Writer().u16(next++).u16(Link::kLast).data; b.insert(b.end(), s.begin(), s.end()); put(Link::Text, b); }
    void state(const std::string& s) { text("{\"_msgtype_\":\"state\",\"state\":\"" + s + "\"}"); }
    void tell(const std::string& listener, const std::string& fields) { text("{\"_msgtype_\":\"listener\",\"listener\":\"" + listener + "\"," + fields + "}"); }
    void tick(double t) {
        // The real console holds many connections: a new one is not kept waiting by one whose goodbye was lost.
        for (auto& p : net.toServer) if (socket.peer && p.first > socket.peer && p.second.size() > 2 && !p.second[0] && !p.second[1] && p.second[2] == 1) {
            if (there) ++gone;
            there = false;
            unet.listen(kNetwork);
            while (net.toServer.front().first != net.port) net.toServer.pop_front();
            break;
        }
        unet.tick(t);
        if (there && t > pinged) { pinged = t + 0.5; put(Link::Ping, {}, 1); }
        Unet::Event e;
        while (unet.next(e)) {
            if (e.kind == Unet::Event::Connected) { ++connects; there = true; frames[0].clear(); frames[1].clear(); parts.clear(); }
            else if (e.kind == Unet::Event::Disconnected) { ++gone; there = false; unet.listen(kNetwork); }
            else {
                std::vector<Unframer::Message> in;
                CHECK(frames[e.channel & 1].take(e.data, in));
                for (auto& m : in) take(m);
            }
        }
    }
    void take(const Unframer::Message& m) {
        Reader r(m.data);
        if (m.type == Link::Uid) { uid = r.string(); put(Link::Ack, Writer().packed(0).data); }
        if (m.type == Link::Dead) ++dead;
        if (m.type != Link::Text) return;
        const int number = r.u16(), place = r.u16();
        std::string& s = parts[number];
        CHECK(place == Link::kLast || (size_t)place * Link::kPart == s.size());
        s.append(m.data.begin() + 4, m.data.end());
        if (place != Link::kLast) { put(Link::Ack, Writer().packed((uint32_t)number << 16 | (uint32_t)place).data); return; }
        raw.push_back(s);
        got.push_back(Json::parse(s.data(), s.size()));
        CHECK(got.back().isObject() && got.back()["_msgtype_"].asString() == "listener");
        parts.erase(number);
    }
    // The last message to this listener that has this field.
    const Json* last(const char* listener, const char* field) const {
        for (size_t i = got.size(); i--;) if (got[i]["listener"].asString() == listener && !got[i][field].isNull()) return &got[i];
        return nullptr;
    }
    std::string say(const char* listener, const char* field) const { const Json* j = last(listener, field); return !j ? "(none)" : (*j)[field].type() == Json::String ? (*j)[field].asString() : (*j)[field].dump(); }
};

static void protocol(int loss) {
    net = {};
    net.loss = loss;
    Console ps4;
    Socket udp(false);
    Unet unet(udp);
    unet.random = ps4.unet.random;
    Link link(unet);
    link.uid = "phone-1";
    double t = 0;
    int opened = 0, closed = 0;
    std::vector<Json> got;
    auto run = [&](double s) {
        for (const double end = t + s; t < end; t += 1 / 60.0) {
            ps4.tick(t);
            link.tick(t);
            Link::Event e;
            while (link.next(e)) { opened += e.type == Link::Event::Opened; closed += e.type == Link::Event::Closed; if (e.type == Link::Event::Message) got.push_back(e.json); }
        }
    };
    // A lost question is asked again only after 2 s, as in Unity: with packets lost it can take a few tries.
    auto join = [&] {
        for (int i = 0; i < 8 && link.stage() != Link::Joined; ++i) {
            link.connect(kPs4);
            for (int k = 0; k < 60 && link.stage() != Link::Joined && link.stage() != Link::Off; ++k) run(0.1);
        }
        run(0.5);
        closed = 0;
    };
    join();
    CHECK(opened == 1 && link.stage() == Link::Joined && ps4.uid == "phone-1");
    ps4.state("ReadyUpState_Device");
    ps4.tell("ReadyUpState_Device", "\"playerCount\":2,\"oktogo\":true");
    std::string big = "{\"_msgtype_\":\"listener\",\"listener\":\"x\",\"photo\":\"";
    for (int i = 0; i < 40000; ++i) big += (char)('A' + i % 26);
    big += "\"}";
    link.send(big);
    link.send("{\"_msgtype_\":\"listener\",\"listener\":\"y\"}");
    run(10);
    CHECK(got.size() == 2 && got[1]["playerCount"].asInt() == 2);
    CHECK(ps4.raw.size() == 2 && ps4.raw[0] == big);
    run(10);
    CHECK(closed == 0);
    link.leave();
    run(3);
    CHECK(link.stage() == Link::Off && ps4.dead == 1);
    join();
    CHECK(link.stage() == Link::Joined);
    ps4.put(Link::Dead, {});
    run(1);
    CHECK(closed == 1 && link.stage() == Link::Off);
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
    int shots = 0;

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
        for (auto& s : soundFiles(system)) { std::vector<uint8_t> b; CHECK(readFile(s.second, b)); }
        app = createProgram({system, gpu, sound, [] { return std::make_unique<Socket>(false); }});
    }
    void run(double s) {
        for (const double end = t + s; t < end; t += 1 / 30.0) {
            ps4.tick(t);
            app->update(t);
            app->draw();
            gpu.finish(screen.data(), system.width, system.height, system.width);
        }
    }
    void shot(const char* name) {
        run(0.04);
        char n[8];
        snprintf(n, sizeof n, "%02d-", ++shots);
        if (!out.empty()) stbi_write_png((out + "/" + prefix + n + name + ".png").c_str(), system.width, system.height, 4, screen.data(), system.width * 4);
    }
    void press(Button b, double hold = 0.1) { app->button(b, true); run(hold); app->button(b, false); run(0.1); }
    // Units of the canvas from its middle, y up.
    void at(bool down, float x, float y) { const float k = std::min((float)system.height / 900, (float)system.width / 1600); app->touch(0, down, (float)system.width / 2 + x * k, (float)system.height / 2 - y * k); }
    void tap(float x, float y, double hold = 0.1) { at(true, x, y); run(hold); at(false, x, y); run(0.1); }
    void drag(float x, float y, float tx, float ty) { at(true, x, y); run(0.05); for (int i = 1; i <= 6; ++i) { at(true, x + (tx - x) * (float)i / 6, y + (ty - y) * (float)i / 6); run(0.04); } at(false, tx, ty); run(0.2); }
    // As the PS4 does it: first what the screen needs, then the screen.
    void round(const std::string& state, const std::string& fields, double wait = 1.5) { ps4.got.clear(); ps4.raw.clear(); if (!fields.empty()) ps4.tell(state, fields); ps4.state(state); run(wait); }
};

static void screens(const std::string& data, const std::string& out, int w, int h, bool phone, const std::string& prefix, const char* language) {
    net = {};
    Player p(data, out, w, h, phone, prefix, language);
    TextRequest r;
    const char* const status = "PlayerStatusListener";
    p.run(1); p.shot("menu");

    // Nothing, an old version, two consoles, one.
    net.consoles = 0;
    p.press(Button::Accept); p.run(1.5); p.shot("searching"); p.run(4); p.shot("nothing");
    net.consoles = 1; net.version = 3; p.run(5);
    p.press(Button::Accept); p.run(5.5); p.shot("version");
    net.version = kVersion; net.consoles = 2; p.run(5);
    p.press(Button::Accept); p.run(5.5); p.shot("servers");
    p.press(Button::Back); p.run(1);
    p.press(Button::View); CHECK(p.app->textWanted(r) && r.address);
    p.app->entered("nonsense", true); p.run(0.5); CHECK(!p.app->playing());
    net.consoles = 1;
    p.run(5);
    p.press(Button::Accept); p.run(6);
    CHECK(p.ps4.connects == 1 && p.app->playing() && !p.ps4.uid.empty());
    CHECK(p.ps4.say(status, "uid") == p.ps4.uid);

    // --- the passport
    p.ps4.tell("GameManager_Device", "\"language\":0");
    p.ps4.state("ReviewPassportState_Device"); p.run(1); p.shot("name");
    p.press(Button::View); CHECK(p.app->textWanted(r) && !r.address && r.maxLength == 8);
    p.app->entered("zo\xC5\x9Bka7", true); p.run(0.3); p.shot("name2");
    p.press(Button::Extra); p.run(1.5); p.shot("camera");
    CHECK(p.lens.on);
    p.press(Button::Accept); p.run(1); p.shot("photo");
    CHECK(!p.lens.on);
    p.press(Button::Extra); p.run(1); p.shot("passport");
    p.press(Button::Extra); p.run(3);
    CHECK(p.ps4.say(status, "name") == "ZOKA");
    CHECK((int)p.ps4.say(status, "photo").size() == (p.ps4.last(status, "size") ? (*p.ps4.last(status, "size"))["size"].asInt() : -1) && p.ps4.say(status, "photo").size() > 1000);
    CHECK(p.ps4.raw.back().find("\"photoParams\":[0.0,0.0,0.0,1.0]") != std::string::npos);

    p.round("ReadyUpState_Device", "\"playerCount\":1,\"oktogo\":false"); p.shot("ready1");
    p.ps4.tell("ReadyUpState_Device", "\"playerCount\":3,\"oktogo\":true"); p.run(1); p.shot("ready2");
    p.press(Button::Accept, 0.4); p.run(0.5); CHECK(!p.ps4.last(status, "ready"));
    p.app->button(Button::Accept, true); p.run(1); p.shot("ready3"); p.run(1); p.app->button(Button::Accept, false); p.run(0.5);
    CHECK(p.ps4.say(status, "ready") == "true");
    p.round("StartingGame_Device", ""); p.shot("tv");

    // --- between the puzzles
    p.round("ShowSecretWord_Device", "\"secret\":\"BANANA\",\"duration\":30.0"); p.shot("secret");
    p.press(Button::Extra); p.run(0.5);
    CHECK(p.ps4.say("ShowSecretWord_PS4", "finished") == "true");
    p.run(1); p.app->button(Button::LeftShoulder, true); p.run(1); p.shot("peek"); p.app->button(Button::LeftShoulder, false); p.run(0.5);
    p.round("GetReadyState_Device", "", 1); p.shot("getready"); p.run(2);
    p.round("SkipInstructionsState_Device", "", 2.5); p.shot("skip");
    p.press(Button::Extra); p.run(0.5); CHECK(p.ps4.say(status, "skip") == "true");
    p.round("ChooseDestinationState_Device", "\"a\":0,\"b\":13,\"time\":10,\"tsync\":10.0"); p.shot("destination");
    p.press(Button::Right); p.press(Button::Accept); p.run(1); p.shot("destination2");
    CHECK(p.ps4.say("ChooseDestinationState_PS4", "choice") == "b");
    p.round("ChooseHijackedState_Device", "\"a\":4,\"b\":4,\"time\":2"); p.shot("hijacked"); p.run(3);
    CHECK(!p.ps4.last("InFlightState_PS4", "choice"));
    p.round("ChooseSabotageCard_Device", "\"cards\":7,\"time\":10"); p.shot("upgrade");
    p.press(Button::Left); p.press(Button::Left); p.press(Button::Left); p.press(Button::Accept); p.run(0.5);
    CHECK(p.ps4.say("InFlightState_PS4", "choice") == "1");
    p.ps4.tell("ChooseSabotageCard_Device", "\"confirm\":0"); p.ps4.tell("ChooseSabotageCard_Device", "\"cards\":6"); p.run(1); p.shot("upgrade2");
    p.press(Button::Accept); p.run(0.5);
    CHECK(p.ps4.say("InFlightState_PS4", "choice") == "2");
    p.ps4.tell("ChooseSabotageCard_Device", "\"confirm\":2"); p.run(0.3); p.shot("upgrade3"); p.run(1.5);
    p.round("ChooseSabotageCard_Device", "\"cards\":1,\"time\":10");
    p.press(Button::Extra); p.run(0.5); CHECK(p.ps4.say("InFlightState_PS4", "choice") == "0");
    p.round("AwardedSabotageCard_Device", "\"cards\":4,\"time\":3"); p.shot("awarded"); p.run(3);
    p.round("AddLettersToSecretWordState_Device", "\"letters\":\"BXNQAEKR\",\"secret\":\"BANANA\",\"current\":\"_A___A\",\"duration\":15.0,\"num\":1", 2); p.shot("addletter");
    p.press(Button::Accept); p.run(0.4); p.shot("addletter2"); p.press(Button::Accept); p.run(0.5);
    p.press(Button::Extra); p.run(1); p.shot("addletter3");
    p.round("BlankScreen_Device", "");
    printf("secret: %s\n", p.ps4.say(status, "secret").c_str());
    p.app->button(Button::RightShoulder, true); p.run(1); p.shot("nopeek"); p.app->button(Button::RightShoulder, false);

    // --- puzzles
    auto sorted = [](std::string s) { std::sort(s.begin(), s.end()); return s; };
    p.round("AnagramSolverState_Device", "\"letters\":\"TRAPES\",\"time\":30,\"round\":2", 2); p.shot("anagram");
    p.press(Button::Accept); p.run(0.3); p.press(Button::Right); p.press(Button::Right); p.run(0.4); p.shot("anagram2"); p.press(Button::Accept); p.run(0.4);
    p.press(Button::Extra); p.run(0.3); p.shot("anagram3"); p.run(1);
    CHECK(sorted(p.ps4.say("AnagramSolverState_PS4", "solution")) == "AEPRST" && p.ps4.say("AnagramSolverState_PS4", "solution") != "TRAPES");
    CHECK(p.ps4.say("AnagramSolverState_PS4", "round") == "2" && p.ps4.raw.back().find(".") != std::string::npos);
    p.round("AnagramSolverState_Device", "\"letters\":\"TRAPES\",\"time\":2,\"round\":3", 4);
    CHECK(p.ps4.raw.size() == 1 && p.ps4.raw[0].find("\"time\":0.0") != std::string::npos);

    p.round("DisemvoweledState_Device", "\"letters\":\"BLLN\",\"vowels\":\"AOOEI\",\"time\":30,\"round\":0", 2); p.shot("vowels");
    p.press(Button::Accept); p.press(Button::Up); p.run(0.4); p.shot("vowels2"); p.press(Button::Accept); p.run(0.4);
    p.press(Button::Extra); p.run(1); p.shot("vowels3");
    CHECK(p.ps4.say("DisemvoweledState_PS4", "solution").size() == 5);

    p.round("WordBuilderState_Device", "\"letters\":\"TRAPESIN\",\"time\":30", 2); p.shot("builder");
    for (int i = 0; i < 4; ++i) { p.press(Button::Accept); p.run(0.2); }
    p.shot("builder2"); p.press(Button::Extra); p.run(1);
    CHECK(p.ps4.say("WordBuilderState_PS4", "solution").size() == 4);

    p.round("ExtendItState_Device", "\"letters\":\"SRTEAN\",\"spaces\":\"______PORT______\",\"time\":30", 2); p.shot("extend");
    p.press(Button::Accept); p.run(0.4); p.press(Button::Up); p.run(0.2); p.shot("extend2"); p.press(Button::Accept); p.run(1.5); p.shot("extend3");
    p.press(Button::Extra); p.run(1);
    CHECK(p.ps4.say("ExtendItState_PS4", "solution").size() == 5);

    p.round("WordSushi2State_Device", "\"letters\":\"PLANETSUOBRDCIE\",\"time\":30", 4); p.shot("sushi");
    for (int i = 0; i < 3; ++i) { p.press(Button::Accept); p.run(0.5); }
    p.shot("sushi2"); p.press(Button::Extra); p.run(1);
    CHECK(p.ps4.say("WordSushi2State_PS4", "solution").size() == 3);

    p.round("PairsState_Device", "\"subwords\":\"SUN RAIN FLOWER BOW FOOT BALL BOOK CASE\",\"time\":30", 2); p.shot("pairs");
    for (int i = 0; i < 8; ++i) { p.press(Button::Accept); p.run(0.4); if (i == 2) p.shot("pairs2"); }
    p.press(Button::Extra); p.run(1); printf("pairs: %s\n", p.ps4.say("PairsState_PS4", "solution").c_str());
    p.round("PairsState_Device", "\"subwords\":\"SUN RAIN FLOWER BOW\",\"time\":1", 3);
    CHECK(p.ps4.raw.size() == 1 && p.ps4.raw[0].find("solution") == std::string::npos);

    p.round("AlphabettyForgettyState_Device", "\"letters\":\"CAB\",\"time\":30", 2); p.shot("alphabetty");
    p.press(Button::Right); p.press(Button::Left);
    p.press(Button::Accept); p.run(1); p.shot("alphabetty2");
    printf("alphabetty: %s\n", p.ps4.raw.empty() ? "-" : p.ps4.raw.back().c_str());
    p.ps4.tell("AlphabettyForgettyState_Device", "\"letters\":\"QUIET\""); p.run(1.5); p.shot("alphabetty3");
    p.round("OnceRemovedState_Device", "\"letters\":\"BLACK\",\"time\":30", 2); p.shot("once");
    p.press(Button::Accept); p.run(1);
    printf("once: %s\n", p.ps4.raw.empty() ? "-" : p.ps4.raw.back().c_str());

    p.round("FindTheCombinationState2_Device", "\"letters\":\"ABCDEFGH\",\"solution\":\"BAD\",\"colour\":\"#ff0000ff\",\"time\":60", 2); p.shot("lock");
    for (int i = 0; i < 12 && p.ps4.raw.empty(); ++i) { p.press(Button::Accept); p.run(1.2); if (i == 0) p.shot("lock2"); p.press(Button::Right); p.run(0.5); }
    CHECK(p.ps4.say("FindTheCombinationState2_PS4", "solution") == "B");
    p.shot("lock3");
    p.ps4.tell("FindTheCombinationState2_Device", "\"end\":1"); p.run(1);

    p.round("FindTheLettersState_Device", "\"grid\":\"CATSDOGSBIRDFISH\",\"word\":\"CAT\",\"width\":4,\"height\":4,\"delay\":0.5,\"time\":30", 2.5); p.shot("letters");
    { const Json* j; for (int k = 0; k < 3; ++k) { if (k) p.press(Button::Right); p.press(Button::Accept); p.run(0.2); } p.run(0.5); p.shot("letters2"); j = p.ps4.last("FindTheLettersState_PS4", "typed"); CHECK(j && (*j)["word"].asString() == "CAT"); }
    p.ps4.tell("FindTheLettersState_Device", "\"typed\":2"); p.run(0.6); p.shot("letters3"); p.run(30);
    printf("find: %s\n", p.ps4.raw.empty() ? "-" : p.ps4.raw.back().c_str());

    const float step = 0;
    (void)step;
    for (const char* s : {"WordFinderState_Device", "WordBlastState_Device"}) {
        p.round(s, "\"grid\":\"CATSDOGSBIRDFISH\",\"width\":4,\"height\":4,\"time\":14", 2); p.shot(s);
        p.press(Button::Accept); p.press(Button::Right); p.press(Button::Accept); p.press(Button::Right); p.press(Button::Accept); p.press(Button::Right); p.press(Button::Accept); p.run(0.2); p.shot("path");
        p.press(Button::Accept); p.run(0.5); p.shot("path2");
        printf("%s: %s\n", s, p.ps4.raw.empty() ? "-" : p.ps4.raw.back().c_str());
        if (s[4] == 'B') { p.ps4.tell(s, "\"tiles\":\"XYZSDOGSBIRDFISH\",\"ver\":1"); p.run(0.8); p.shot("fall"); p.run(1); p.shot("fallen"); }
        p.run(14);
        printf("  %s\n", p.ps4.raw.empty() ? "-" : p.ps4.raw.back().c_str());
    }
    p.round("WordSearchState_Device", "\"letters\":\"CATSDOGSBIRDFISHPLANETSOCEANHOUSETREEBOA\",\"width\":8,\"height\":5,\"time\":30,\"colour\":\"#30a0ffff\"", 2); p.shot("search");
    p.press(Button::Accept); p.press(Button::Right); p.press(Button::Right); p.press(Button::Right); p.press(Button::Accept); p.run(0.2); p.press(Button::Accept); p.run(0.4); p.shot("search2");
    printf("search: %s\n", p.ps4.raw.empty() ? "-" : p.ps4.raw.back().c_str());
    p.ps4.tell("WordSearchState_Device", "\"feedback\":64,\"word\":\"CATS\",\"x\":0,\"y\":0,\"dx\":1,\"dy\":0,\"score\":4"); p.run(0.5); p.shot("search3");

    p.round("LetterStack2State_Device", "\"letters\":\"AEIRSTLN\",\"word\":\"\",\"lives\":3", 1.5); p.shot("stack");
    p.ps4.tell("LetterStack2State_Device", "\"next\":1"); p.run(1); p.shot("stack2");
    p.ps4.tell("LetterStack2State_Device", "\"word\":\"CAT\",\"time\":10"); p.run(1); p.shot("stack3");
    p.press(Button::Accept); p.run(0.4); p.press(Button::Up); p.run(0.2); p.shot("carry"); p.press(Button::Accept); p.run(0.3); p.shot("stack4");
    printf("stack: %s\n", p.ps4.raw.empty() ? "-" : p.ps4.raw.back().c_str());
    p.ps4.tell("LetterStack2State_Device", "\"lives\":2"); p.ps4.tell("LetterStack2State_Device", "\"word\":\"CAR\",\"time\":2"); p.run(4);
    CHECK(p.ps4.say("LetterStack2State_PS4", "timeout") == "1");
    p.ps4.tell("LetterStack2State_Device", "\"end\":1"); p.run(1);

    p.round("RealOrFakeState_Device", "\"seq\":4,\"time\":5,\"word\":\"CAT\"", 1.5); p.shot("real");
    p.press(Button::Accept); p.run(0.5);
    CHECK(p.ps4.say("RealOrFakeState_PS4", "answer") == "114" && p.ps4.say("RealOrFakeState_PS4", "seq") == "4");
    p.ps4.tell("RealOrFakeState_Device", "\"seq\":5,\"time\":2"); p.run(3);
    CHECK(p.ps4.say("RealOrFakeState_PS4", "answer") == "32");

    p.round("WaitingToJoinGameState_Device", ""); p.shot("waiting");
    p.round("ShowSecretWordDropIn_Device", "\"secret\":\"OCEAN\""); p.shot("dropin"); p.press(Button::Extra); p.run(0.5);
    CHECK(p.ps4.say("WaitingForPlayersState_PS4", "droppedInAndReady") == "true");
    p.press(Button::Back); p.run(1); CHECK(p.app->playing()); p.press(Button::Back, 0.9); p.run(3); CHECK(p.ps4.say(status, "forgetme") == "true" && p.ps4.dead == 1 && !p.app->playing());

    // --- alone
    p.shot("menu2");
    p.press(Button::Right); p.press(Button::Accept); p.run(2.5); p.shot("alone");
    p.press(Button::Accept); p.run(3); p.shot("levels");
    p.press(Button::Accept); p.run(6); p.shot("solo");
    p.press(Button::Extra); p.run(0.6); p.shot("solo2"); p.run(1.2); p.shot("solo3"); p.run(5); p.shot("solo4");
    p.press(Button::Back); p.run(3); p.press(Button::Back); p.run(2);
    p.press(Button::Right); p.press(Button::Accept); p.run(2); p.press(Button::Right); p.press(Button::Accept); p.run(3); p.shot("find-levels");
    p.press(Button::Accept); p.run(1.5); p.shot("find1"); p.run(3.3); p.shot("find2"); p.run(3); p.shot("find3"); p.run(3); p.shot("find4");
    p.press(Button::Accept); p.run(0.4); p.shot("find5"); p.run(75); p.shot("find6");
    p.press(Button::Back); p.run(2); p.press(Button::Back); p.run(2);
    CHECK(!p.app->quitting()); p.press(Button::Back); CHECK(p.app->quitting() != phone);
}

// The same puzzles with fingers.
static void fingers(const std::string& data, const std::string& out) {
    net = {};
    Player p(data, out, 1334, 750, true, "t-", "pl", false);
    p.run(1);
    p.tap(0, -160); p.run(6);
    CHECK(p.ps4.connects == 1);
    p.ps4.tell("GameManager_Device", "\"language\":0");
    p.round("AnagramSolverState_Device", "\"letters\":\"TRAPES\",\"time\":30,\"round\":0", 2);
    p.drag(-400, 0, -240, 0); p.run(0.5); p.shot("row"); p.tap(640, -360); p.run(1);
    printf("dragged: %s\n", p.ps4.say("AnagramSolverState_PS4", "solution").c_str());
    p.round("WordBuilderState_Device", "\"letters\":\"TRAPESIN\",\"time\":30", 2);
    p.tap(-560, -180); p.tap(-400, -180); p.drag(-80, -180, -240, 60); p.run(0.5); p.shot("builder"); p.tap(640, -360); p.run(1);
    CHECK(p.ps4.say("WordBuilderState_PS4", "solution") == "TRP" || p.ps4.say("WordBuilderState_PS4", "solution").size() == 3);
    p.round("WordFinderState_Device", "\"grid\":\"CATSDOGSBIRDFISH\",\"width\":4,\"height\":4,\"time\":14", 2);
    p.at(true, -240, 240); p.run(0.1); for (int i = 1; i < 13; ++i) { p.at(true, -240 + (float)i * 40, 240); p.run(0.04); } p.shot("line"); p.at(false, 240, 240); p.run(0.4);
    CHECK(p.ps4.say("WordFinderState_PS4", "word") == "CATS");
    p.round("FindTheCombinationState2_Device", "\"letters\":\"ABCDEFGH\",\"solution\":\"BAD\",\"colour\":\"#ff0000ff\",\"time\":60", 2);
    p.drag(200, 50, 30, 250); p.run(1); p.shot("lock");
    p.round("ReviewPassportState_Device", "", 1); p.shot("name");
    p.tap(-640, 60); p.tap(-640, 60); p.run(0.2); p.shot("typed"); p.tap(640, -360); p.run(2); p.shot("nocamera");
}

static void empty() {
    Player p("nowhere/", "", 1280, 720, false, "e-", "pl");
    p.run(1);
    for (Button b : {Button::Accept, Button::Back, Button::Menu, Button::View, Button::Extra, Button::Left, Button::LeftShoulder}) p.press(b);
    p.run(1);
}

int main(int argc, char** argv) {
    for (int loss : {0, 8, 20}) protocol(loss);
    net = {};
    if (argc > 1) {
        const std::string out = argc > 2 ? argv[2] : "", device = argc > 3 ? argv[3] : "switch";
        const char* language = argc > 4 ? argv[4] : "pl";
        if (device == "switch") screens(argv[1], out, 1280, 720, false, "s-", language);
        if (device == "vita") screens(argv[1], out, 960, 544, false, "v-", language);
        if (device == "phone") screens(argv[1], out, 1334, 750, true, "i-", language);
        if (device == "fingers") fingers(argv[1], out);
    } else empty();
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
