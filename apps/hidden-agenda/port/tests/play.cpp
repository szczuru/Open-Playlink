// Plays through the application with a made-up PS4 and checks what each side receives.
//   play                       only the protocol: needs no files
//   play <data folder> [out] [switch|vita|phone]
//                              all screens, with the files made from an APK; pictures of them go to `out`
#include "../core/front.hpp"
#include "../../../../shared/platform/common/mixer.hpp"
#include "../../../../shared/platform/common/raster.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <deque>
#include <map>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../../../knowledge-is-power/port/third_party/stb_image_write.h"
#pragma GCC diagnostic pop

using namespace agenda;
using namespace playlink;

static int checks = 0, failures = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; printf("line %d: %s\n", __LINE__, #x); } } while (0)

static constexpr uint32_t kPs4 = 0xC0A80110, kMe = 0xC0A80122;

struct Net {
    struct Mail { int port; std::vector<uint8_t> data; };
    std::map<int, std::deque<std::vector<uint8_t>>> phone;      // by the port of the phone
    std::deque<Mail> ps4;
};

struct Socket : IUdp {
    explicit Socket(Net& n) : net(n) {}
    Net& net;
    int port = 0;
    bool open(int p) override { port = p; return true; }
    void close() override { port = 0; }
    bool sendTo(uint32_t ip, int to, const uint8_t* d, int n) override { if (ip == kPs4) net.ps4.push_back({to, {d, d + n}}); return true; }
    int receive(uint8_t* b, int room, uint32_t& ip) override {
        auto& q = net.phone[port];
        if (!port || q.empty()) return 0;
        const int n = std::min(room, (int)q.front().size());
        std::copy_n(q.front().begin(), n, b);
        q.pop_front();
        ip = kPs4;
        return n;
    }
};

// The side of the console: repeats what it wants until it is answered, like the game.
struct Console {
    explicit Console(Net& n) : net(n) {}
    Net& net;
    bool on = true, playing = false, listed = true, hold = false;
    std::map<uint32_t, int> got;
    std::string name, id, syncKey, language = "pl-PL";
    int seat = -1, score = 0, credits = 2, pause = 0, picked = -2, role = -2, trust = -2, agendaAck = -1, moves = 0, touching = 0, finger = -9;
    float x = 0, y = 0;
    bool interact = false, mayTake = false, taken = false, scoreShown = true, pauseShown = true;
    double beacon = 0, state = 0, now = 0;

    void to(int port, Writer& w) { if (on) net.phone[port].push_back(w.bytes()); }
    void say(Writer& w) { to(8890, w); }

    void tick(double t) {
        now = t;
        if (on && t >= beacon) { beacon = t + 1; Writer b(Broadcast); to(8889, announce(b, "PS4 salon")); if (second) { Writer c(Broadcast); to(8889, announce(c, "PS4-932")); } }
        while (!net.ps4.empty()) { auto m = net.ps4.front(); net.ps4.pop_front(); if (on) hear(m); }
        if (playing && t >= state) {
            state = t + 0.25;
            Writer h(Heartbeat);
            say(h);
            status();
        }
    }
    bool second = false;
    Writer& announce(Writer& b, const char* title) {
        b.u32(1012).text(title).text("Hidden Agenda").u8(6);
        static const Colour colours[] = {{0.9f, 0.05f, 0.05f, 1}, {0.05f, 0.3f, 0.9f, 1}, {0.95f, 0.6f, 0, 1}, {0.05f, 0.6f, 0.2f, 1}, {0.4f, 0.1f, 0.7f, 1}, {0.8f, 0.8f, 0.8f, 1}};
        for (int i = 0; i < 6; ++i) b.colour(colours[i]).u8(i != 1 && i != seat).text(i == 1 ? "Ola" : i == seat ? name : "").text(i == 1 ? "other" : i == seat ? id : "");
        return b.u8(0);
    }
    void status() {
        Writer w(Status);
        w.i32(2).i32(score).i32(0).u32((uint32_t)credits).fixed(0).u8(interact).text(interact ? "Znajd\xC5\xBA poszlaki, zanim minie czas" : "Obserwuj ekran telewizora").u8(mayTake).u8(taken);
        w.u8(0).u8(0).u8((uint8_t)pause).text("a|Becky Marney aresztuje mordercę znanego jako Zatrzask.|b|Finn trafia do celi śmierci.|c|Pięć lat później Karen Hart szuka prawdy.");
        w.text("SZUKANIE").u8(3).u8(scoreShown).u8(pauseShown);
        say(w);
    }
    void hear(const Net::Mail& m) {
        Reader in(m.data.data(), m.data.size());
        if (!in.ok) { ++failures; printf("the PS4 cannot read a packet\n"); return; }
        ++got[in.type];
        switch (in.type) {
            case Connect: {
                CHECK(m.port == 8890);
                for (int i = 0; i < 4; ++i) in.u32();
                name = in.text(); seat = in.u8(); id = in.text();
                playing = true;
                Writer w(Handshake);
                say(w.i32(seat).u32((uint32_t)(8891 + seat)).colour({}));
                break;
            }
            case InitialData: {
                CHECK(m.port == 8891 + seat);
                Writer w(InitialReply);
                w.u8(1).text("").u32(0).text("").i32(-1).text("").text("").text("").i32(0).i32(-1).text("").text("").u8(0).u32((uint32_t)credits).text("").text("").u8(0).u8(0).text(language);
                say(w);
                break;
            }
            case Movement: ++moves; in.fixed(); touching = (int)in.u32(); in.fixed(); in.fixed(); x = in.fixed(); y = in.fixed(); finger = in.i32(); break;
            case WaitRequest: { const std::string key = in.text(); if (!hold) { Writer w(WaitResponse); say(w.text(key)); } break; }
            case PredictionAck: picked = in.i32(); break;
            case RoleAck: role = in.i32(); break;
            case TrustAck: trust = in.i32(); break;
            case AgendaAck: agendaAck = in.i32(); break;
            case agenda::Pause: { pause = in.u8() ? 1 : 0; Writer w(PauseReply); say(w.u8((uint8_t)pause)); break; }
            case Sync: syncKey = in.text(); break;
            case agenda::Takeover: if (credits) --credits; taken = true; mayTake = false; break;
            default: break;
        }
        CHECK(in.ok);
    }
    void agenda(uint32_t n) { Writer w(agenda::Agenda); say(w.u32(n).text("Spraw, by Karen spotka\xC5\x82" "a si\xC4\x99 z Finnem przed ko\xC5\x84" "cem aktu.").u8(1).i32(1500).u8(1).text("Ukryte spotkanie")); }
    void deck(agenda::Packet type, int number, int n) {
        Writer w(type);
        if (type != Prediction) w.i32(number);
        w.u32((uint32_t)n);
        static const char* const titles[] = {"Pierwszy świadek", "Druga szansa", "Trzeci stopień", "Czwarty wymiar", "Piąte koło", "Szósty zmysł"};
        for (int i = 0; i < n; ++i) {
            w.u32((uint32_t)(100 + i));
            if (type == Trust) w.text(i ? "Gracz " + std::to_string(i + 1) : "Ola").colour({i * 0.2f, 1 - i * 0.2f, 0.3f, 1});
            else w.text("Doprowadź do tego, żeby Karen i Vanstone dotarli na miejsce razem.").text(titles[i]);
            if (type == Prediction) w.text("Akt 3").i32(1000 + i * 500).u8(0);
        }
        if (type == Prediction) w.i32(number);
        say(w);
    }
    void pages(agenda::Packet type, uint32_t number, int n) {
        Writer w(type);
        w.u32(number).i32(0).u8((uint8_t)n);
        static const char* const who[] = {"Becky Marney", "Karen Hart", "Jonathan Finn", "Lawrence Calvary", "Jack Vanstone", "Adam Jones", "Simon Mossgrave"};
        for (int i = 0; i < n; ++i) {
            w.u32((uint32_t)(i + 1)).u8((uint8_t)(i + 1)).text(who[i % 7]).text("Detektyw").i32(i).i32(3);
            for (int p = 0; p < 3; ++p) w.text("Pracuje w wydziale zabójstw od dziesięciu lat. Nie ufa nikomu, a najmniej własnej intuicji, choć ta rzadko się myli.");
        }
        say(w);
    }
};

static void protocol() {
    Net net;
    Socket a(net), b(net);
    Console ps4(net);
    Link link(a, b);
    link.playerName = "Tomek";
    link.id = "me";
    link.open();
    link.search(kMe, 0xFFFFFF00);
    double t = 0;
    auto run = [&](double s) { for (const double end = t + s; t < end; t += 0.016) { ps4.tick(t); link.tick(0.016f); } };
    ps4.beacon = 1e9;               // no broadcasts get through
    run(5);
    CHECK(ps4.got[Ping] > 0);       // but the PS4 was asked
    CHECK(link.servers().empty());
    ps4.beacon = 0;
    run(1);
    CHECK(link.servers().size() == 1 && link.servers()[0].seats.size() == 6);
    CHECK(!link.known(0));
    CHECK(link.choose(0) && link.take(2));
    run(1);
    CHECK(link.connected() && ps4.seat == 2 && ps4.name == "Tomek");
    CHECK(link.language == "pl-PL" && link.takeovers == 2 && link.synopsis.size() == 3);
    link.move(true, 540, 960, 1080, 1920, 3);
    run(0.1);
    CHECK(ps4.touching == 1 && ps4.finger == 3 && std::abs(ps4.x - 0.5f) < 0.01f && std::abs(ps4.y - 0.5f) < 0.01f);
    ps4.deck(Role, 7, 3);
    run(0.1);
    CHECK(link.roles.offered() && link.roles.cards.size() == 3);
    link.chooseRole(1);
    run(0.1);
    CHECK(ps4.role == 101 && link.roles.held());
    ps4.role = -2;
    ps4.deck(Role, 7, 3);           // it did not hear the answer
    run(0.1);
    CHECK(ps4.role == 101 && !link.roles.offered());
    ps4.agenda(5);
    run(0.1);
    CHECK(link.newAgenda() && link.agendaValue == 1500);
    link.acknowledgeAgenda();
    run(0.1);
    CHECK(ps4.agendaAck == 5 && !link.newAgenda());
    ps4.pages(Biography, 1, 4);
    run(0.1);
    CHECK(link.book[Biographies].size() == 4 && link.fresh(Biographies) && ps4.got[BiographyAck] == 1);
    link.read(Biographies, 0);
    CHECK(std::count_if(link.book[Biographies].begin(), link.book[Biographies].end(), [](const Entry& e) { return e.fresh; }) == 3);
    // Cut off and broken packets must do no harm.
    for (uint32_t type = 0; type < 1040; type = type == 9 ? 1000 : type + 1)
        for (int n = 0; n < 60; ++n) {
            Writer w(type);
            for (int i = 0; i < n; ++i) w.u8((uint8_t)(rand() & (i % 4 ? 3 : 255)));
            ps4.say(w);
            Writer v(type);
            ps4.to(8889, v);
            run(0.02);
        }
    ps4.on = false;
    run(8);
    CHECK(!link.connected());
    ps4.on = true;
    link.reconnect();
    run(2);
    CHECK(link.connected());
}

// ----------------------------------------------------------------------------

struct Silent : Sound {
    std::vector<std::string> played;
    void play(const std::string& n, float, bool) override { played.push_back(n); }
    void stop(const std::string&) override {}
    void stopAll() override {}
};

struct Player {
    Net net;
    Console ps4{net};
    Raster gpu;
    Silent sound;
    System system;
    std::unique_ptr<Program> app;
    std::vector<uint32_t> screen;
    std::string out, prefix;
    double t = 0;
    float stick = 0;
    int drawn = 0, frames = 0;
    double work = 0;                // seconds spent on drawing, on one core

    Player(const std::string& data, const std::string& o, int w, int h, bool phone, const std::string& p) : out(o), prefix(p) {
        system.data = data;
        system.saves = o + "/saves-" + p + "/";
        system.width = w;
        system.height = h;
        system.phone = phone;
        system.nintendo = w == 1280;
        system.device = "test";
        system.language = "pl";
        system.ip = kMe;
        system.mask = 0xFFFFFF00;
        system.pictureMemory = 80u << 20;
        system.random = [](void* to, size_t n) { for (size_t i = 0; i < n; ++i) ((uint8_t*)to)[i] = (uint8_t)rand(); };
        remove((system.saves + "settings.json").c_str());
        screen.resize((size_t)w * h);
        app = createProgram({system, gpu, sound, [this] { return std::make_unique<Socket>(net); }});
    }
    void run(double s) {
        for (const double end = t + s; t < end; t += 1 / 30.0) {
            ps4.tick(t);
            app->stick(stick, 0, 1 / 30.f);
            app->update(t);
            app->draw();
            const auto from = std::chrono::steady_clock::now();
            drawn += gpu.finish(screen.data(), system.width, system.height, system.width);
            work += std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count();
            ++frames;
        }
    }
    void shot(const char* name) {
        if (out.empty()) return;
        stbi_write_png((out + "/" + prefix + name + ".png").c_str(), system.width, system.height, 4, screen.data(), system.width * 4);
    }
    void press(Button b, double hold = 0.1) { app->button(b, true); run(hold); app->button(b, false); run(0.1); }
    void tap(float x, float y) { app->touch(0, true, x, y); run(0.1); app->touch(0, false, x, y); run(0.1); }
    void drag(float x, float y, float dx, float dy) {
        for (int i = 0; i <= 8; ++i) { app->touch(0, true, x + dx * i / 8, y + dy * i / 8); run(0.04); }
        app->touch(0, false, x + dx, y + dy);
        run(0.05);
    }
};

static void sounds(const std::string& data) {
    System s;
    s.data = data;
    const auto files = soundFiles(s);
    CHECK(files.size() == 5);
    for (auto& f : files) {
        Mixer m;
        m.load({f});
        m.play(f.first, 1, false);
        int16_t out[2048];
        int loudest = 0, frames = 0;
        for (bool sound = true; sound && frames < 48000 * 60;) {
            m.mix(out, 1024);
            sound = false;
            for (int16_t v : out) { loudest = std::max(loudest, std::abs((int)v)); sound = sound || v; }
            frames += 1024;
            if (frames < 48000) sound = true;
        }
        CHECK(loudest > 500);
    }
}

static void screens(const std::string& data, const std::string& out, int w, int h, bool phone, const std::string& prefix) {
    Player p(data, out, w, h, phone, prefix);
    const float left = phone ? 0 : (w - std::floor(h * 0.75f)) / 2, wide = w - 2 * left, k = wide / 1080;
    auto X = [&](float x) { return left + x * k; };
    p.run(1); p.shot("01-legal1");
    p.run(3); p.shot("02-legal2");
    p.run(4); p.shot("03-title");
    p.press(Button::Accept);
    p.run(0.5); p.shot("04-name");
    p.press(Button::Accept);
    TextRequest r;
    CHECK(p.app->textWanted(r) && r.maxLength == 6 && !p.app->textWanted(r));
    p.app->entered("  Tomeczek ", true);
    p.run(1); p.shot("05-servers");
    p.run(3.5); p.shot("06-colours");
    p.ps4.second = false;
    p.tap(X(360), h * 0.345f);
    p.run(1);
    CHECK(p.app->playing());
    CHECK(p.ps4.name == "Tomecz");
    if (!p.app->playing()) return;
    p.ps4.pages(Biography, 1, 7);
    p.ps4.pages(Ripple, 1, 5);
    p.run(1); p.shot("07-game");
    p.ps4.score = 1200; p.run(0.7); p.shot("08-score"); p.run(1.5);
    p.ps4.interact = true; p.ps4.mayTake = true;
    p.run(1); p.shot("09-interact");
    p.app->touch(0, true, X(500), h * 0.5f); p.run(0.2); p.app->touch(0, true, X(700), h * 0.5f); p.run(0.2);
    CHECK(p.ps4.touching == 1 && p.ps4.finger == -1 &&      // no finger moves at the moment
          std::abs(p.ps4.x - 700 / 1080.f) < 0.02f);
    p.shot("10-finger");
    p.drawn = p.frames = 0; p.work = 0; p.run(1);
    printf("%s %.1f ms a picture, %d of %d drawn\n", prefix.c_str(), p.work * 1000 / p.frames, p.drawn, p.frames);
    p.app->touch(0, false, 0, 0); p.run(0.2);
    CHECK(p.ps4.touching == 0);
    p.stick = 0.3f; p.run(0.7);
    CHECK(p.ps4.touching == 1 && p.ps4.finger == 10);
    p.stick = 0; p.run(2);
    CHECK(p.ps4.touching == 0);
    p.press(Button::Extra); p.run(0.4); p.shot("11-takeover");
    CHECK(p.ps4.credits == 1);
    p.run(3); p.ps4.interact = p.ps4.taken = false; p.run(1);

    p.ps4.agenda(5); p.run(2.5); p.shot("12-agenda-back");
    p.press(Button::Accept); p.run(1.5); p.shot("13-agenda");
    p.press(Button::Accept); p.run(3);
    CHECK(p.ps4.agendaAck == 5);
    p.shot("14-game-agenda");

    p.ps4.deck(Prediction, 3, 1); p.run(3); p.press(Button::Accept); p.run(1.5); p.shot("15-golden");
    p.drag(X(540), h * 0.7f, 0, -h * 0.3f); p.run(3);
    CHECK(p.ps4.picked == 100);

    p.ps4.deck(Role, 7, 4); p.run(1.9); p.shot("16-roles-deal"); p.run(3); p.shot("17-roles");
    p.drag(X(300), h * 0.5f, 400 * k, 0); p.run(0.1); p.shot("18-roles-swipe"); p.run(2); p.shot("19-roles-next");
    p.drag(X(540), h * 0.7f, 0, -h * 0.3f); p.run(4);
    CHECK(p.ps4.role > 100);
    p.shot("20-game-role");
    p.ps4.deck(Trust, 2, 5); p.run(5); p.shot("21-trust");
    p.press(Button::Left); p.run(1.5); p.press(Button::Up); p.run(4);
    CHECK(p.ps4.trust >= 100);

    { Writer w(Sync); p.ps4.say(w.text("ready")); }
    p.run(1); p.app->button(Button::Accept, true); p.run(0.8); p.shot("22-sync"); p.run(1); p.app->button(Button::Accept, false);
    CHECK(p.ps4.syncKey == "ready");
    p.run(1);
    p.press(Button::Menu); p.run(1); p.shot("23-pause");
    CHECK(p.ps4.pause == 1);
    p.press(Button::Menu); p.run(1);
    CHECK(p.ps4.pause == 0);

    CHECK(p.ps4.got[BiographyAck] == 1 && p.ps4.got[RippleAck] == 1);
    p.press(Button::LeftShoulder); p.run(1); p.shot("24-book");
    const float tab = h * 0.23f;
    for (int i = 1; i < 4; ++i) {
        p.tap(X(1080 * (i + 0.5f) / 4), tab); p.run(1);
        p.shot(("25-tab" + std::to_string(i)).c_str());
        if (i == 1) { p.drag(X(540), h * 0.8f, 0, -h * 0.4f); p.run(1); p.shot("26-scrolled"); p.tap(X(300), h * (phone ? 0.42f : 0.6f)); p.run(1); p.shot("27-person"); p.press(Button::Back); }
        if (i == 3) { p.tap(X(300), h * 0.4f); p.run(1); p.shot("28-rule"); p.press(Button::Back); }
    }
    p.press(Button::Back); p.run(1);
    p.ps4.on = false; p.run(7); p.shot("29-reconnect");
    CHECK(!p.app->playing());
    p.ps4.on = true; p.run(8);
    CHECK(p.app->playing());
    if (!phone) {
        std::swap(p.system.width, p.system.height);             // held upright
        p.app->resized(p.system);
        p.ps4.interact = true; p.drawn = p.frames = 0; p.work = 0; p.run(1); p.shot("30-turned");
        printf("turned: %.1f ms a picture, %d of %d drawn\n", p.work * 1000 / p.frames, p.drawn, p.frames);
    }
    printf("%s: %zu MB of pictures, %d sounds\n", prefix.c_str(), p.gpu.bytes >> 20, (int)p.sound.played.size());
}

int main(int argc, char** argv) {
    protocol();
    if (argc > 1) {
        const std::string out = argc > 2 ? argv[2] : "";
        // One device per run, so that they can run side by side.
        const std::string device = argc > 3 ? argv[3] : "switch";
        if (device == "switch") sounds(argv[1]);
        if (device == "switch") screens(argv[1], out, 1280, 720, false, "s-");
        if (device == "vita") screens(argv[1], out, 960, 544, false, "v-");
        if (device == "phone") screens(argv[1], out, 750, 1334, true, "i-");
    }
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
