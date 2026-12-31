// From the main menu to the seat in the plane: finding the PS4, name, passport photo, waiting.
#include "game.hpp"
#include "../../../knowledge-is-power/port/core/text.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace wordhunters {

namespace {

constexpr const char* kListener = "PlayerStatusListener";

uint32_t number(const std::string& ip) {
    unsigned v[4];
    char rest;
    if (sscanf(ip.c_str(), "%u.%u.%u.%u%c", &v[0], &v[1], &v[2], &v[3], &rest) != 4) return 0;
    for (unsigned x : v) if (x > 255) return 0;
    return v[0] << 24 | v[1] << 16 | v[2] << 8 | v[3];
}

void ready(Kit& kit, int id, Call press, int rank = 1, bool quick = false) {
    Hands& h = kit.on(kit.of(id));
    Kit* k = &kit;
    h.press = [k, id, press] { k->feedback(k->of(id), Pressed); press(); };
    h.rank = rank;
    h.quick = quick;
}

} // namespace

struct MainMenu : State {
    using State::State;
    Cards cards{kit, 49, "MainMenuCardPattern"};
    Push info{kit, 12, 0};
    void begin() override {
        g.link.leave();
        kit.of(417).show(true);
        info.begin(true);
        info.pressed = [this] { g.go("InfoState_Device"); };
        const Json& s = cards.s;
        cards.add(Kit::number(s["Prefab_Play1P"]), s["Play1P_X"].asFloat(), s["Play1P_Y"].asFloat(), s["Play1P_Scale"].asFloat(1), 0, 2);
        Node& mp = cards.add(Kit::number(s["Prefab_PlayMP"]), s["PlayMP_X"].asFloat(), s["PlayMP_Y"].asFloat(), s["PlayMP_Scale"].asFloat(1), 0, 1);
        kit.on(mp).rank = 2;
        cards.chosen = [this](int c) { kit.later(this, 0.5f, [this, c] { g.go(c == 1 ? "SearchingState_Device" : "Choose1pGame_Device"); }); };
    }
    void end() override { kit.of(417).show(false); info.end(); cards.end(); }
    bool leaves() const override { return false; }
    void closed() override {}
};

struct Info : State {
    using State::State;
    int at = 0;
    void show() {
        kit.of(423).show(at == 0);
        kit.of(430).show(at == 1);
        kit.off(kit.of(425));
        kit.off(kit.of(432));
        if (at > 1) { g.go("MainMenuState_Device"); return; }
        ready(kit, at ? 432 : 425, [this] { ++at; show(); });
    }
    void begin() override { at = 0; show(); }
    void end() override { for (int i : {423, 430}) kit.of(i).show(false); for (int i : {425, 432}) kit.off(kit.of(i)); }
    bool leaves() const override { return false; }
};

struct Searching : State {
    using State::State;
    void begin() override { kit.of(417).show(true); kit.of(164).show(true); g.title(""); g.finder.start(); }
    void end() override { kit.of(417).show(false); kit.of(164).show(false); g.title(""); g.finder.stop(); }
    void back() override { g.go("MainMenuState_Device"); }
    void fail(const char* why) { g.go("MainMenuState_Device"); g.notify(kit.say(why)); }
    void update(float) override {
        const auto s = g.finder.state();
        if (s == Finder::Failed) { fail("ID_FAILED_TO_SEARCH"); return; }
        if (s != Finder::Done) return;
        const auto& all = g.finder.found();
        if (all.size() == 1) { g.settings.address = address(all[0].ip); g.link.connect(all[0].ip); g.go("JoiningState_Device"); }
        else if (all.size() > 1) g.go("SelectServerState_Device");
        else fail(g.finder.other() ? "ID_NEED_UPDATE_PS4" : "ID_NO_GAMES_FOUND");
    }
    static std::string address(uint32_t ip) { char b[20]; snprintf(b, sizeof b, "%u.%u.%u.%u", ip >> 24, ip >> 16 & 255, ip >> 8 & 255, ip & 255); return b; }
};

struct SelectServer : State {
    using State::State;
    static constexpr int boxes[5] = {174, 182, 190, 198, 206}, names[5] = {179, 187, 195, 203, 211};
    void begin() override {
        kit.of(166).show(true);
        const auto all = g.finder.found();
        for (size_t i = 0; i < 5; ++i) {
            Node& n = kit.of(boxes[i]);
            n.show(i < all.size());
            if (i >= all.size()) { kit.off(n); continue; }
            kit.of(names[i]).say(all[i].name);
            const uint32_t ip = all[i].ip;
            ready(kit, boxes[i], [this, ip] { g.settings.address = Searching::address(ip); g.link.connect(ip); g.go("JoiningState_Device"); });
        }
    }
    void end() override { kit.of(166).show(false); for (int i : boxes) kit.off(kit.of(i)); }
    void back() override { g.go("MainMenuState_Device"); }
};
constexpr int SelectServer::boxes[5], SelectServer::names[5];

struct Joining : State {
    using State::State;
    void begin() override { kit.of(417).show(true); kit.of(164).show(true); g.title(""); }
    void end() override { kit.of(417).show(false); kit.of(164).show(false); g.title(""); }
    void back() override { g.go("MainMenuState_Device"); }
    void closed() override { g.go("MainMenuState_Device"); g.notify(kit.say("ID_GAME_FULL")); }
};

struct Handshake : State {
    using State::State;
    void receive(const Json& m) override {
        if (!m["secret"].isNull()) g.secret = m["secret"].asString();
        if (!m["secretprogress"].isNull()) g.progress = m["secretprogress"].asString();
    }
    void begin() override {
        g.secret.clear();
        g.progress.clear();
        kit.device.remember();                              // the address has been a good one
        g.title("");
        g.send(kListener, Out().set("uid", g.settings.uid));
    }
};

struct TypeInName : State {
    using State::State;
    Keyboard keys{kit};
    std::string next = "ReviewPassportState_Device";
    void begin() override { keys.begin(letters(g.settings.name), 8); }
    void update(float) override {
        keys.tick();
        if (!keys.entered) return;
        g.settings.name = utf8(keys.word());
        kit.device.remember();
        g.go(next);
    }
    void end() override { keys.end(); }
    void type() {                                           // with the keyboard of a console
        kit.device.ask({kit.say("ID_ENTER_YOUR_NAME"), utf8(keys.word()), 8, false}, [this](const std::string& s) {
            Word w;
            for (char32_t c : letters(kip::toUpper(s))) if ((c >= U'A' && c <= U'Z') || c == U'-') w += c;      // what the original's has
            if (keys.begun) keys.set(w);
        });
    }
};

struct Review : State {
    using State::State;
    void begin() override {
        if (g.settings.name.empty()) { g.state<TypeInName>("TypeInNameState_Device").next = "ReviewPassportState_Device"; g.go("TypeInNameState_Device"); return; }
        if (g.settings.photo.empty()) { g.go("CheckCameraPermissionState_Device"); return; }
        kit.of(129).show(true);
        g.showPhoto(kit.of(152));
        kit.of(144).say(g.settings.name);
        const Call photo = [this] { g.settings.photo.clear(); g.go("CheckCameraPermissionState_Device"); };
        const Call name = [this] { g.state<TypeInName>("TypeInNameState_Device").next = "ReviewPassportState_Device"; g.go("TypeInNameState_Device"); };
        ready(kit, 147, photo, -1);                         // the large areas too, for fingers
        ready(kit, 159, photo);
        ready(kit, 143, name, -1);
        ready(kit, 160, name);
        ready(kit, 162, [this] {
            g.send(kListener, Out().set("size", (int)g.settings.photo.size()).set("name", g.settings.name).set("photo", g.settings.photo).set("photoParams", std::array<double, 4>{0, 0, 0, 1}));
        }, 2, true);
    }
    void end() override { kit.of(129).show(false); for (int i : {147, 159, 143, 160, 162}) kit.off(kit.of(i)); }
};

struct CheckCamera : State {
    using State::State;
    void begin() override { g.title(""); own_ = false; }
    void update(float) override {
        // A picture of the player's own instead of a camera, for devices without one.
        std::vector<uint8_t> file;
        std::vector<uint32_t> px;
        int w = 0, h = 0;
        playlink::Camera* c = kit.device.camera();
        if (c && !broken) { g.go("TakePhotoState_Device"); return; }
        for (const char* name : {"photo.jpg", "photo.jpeg", "photo.png"}) if (playlink::readFile(g.saves + name, file) && playlink::fromJpeg(file, px, w, h)) { own_ = true; break; }
        if (!own_) {
            const auto s = kit.stage.sprites.find(stock_);
            file.clear();
            if (s == kit.stage.sprites.end() || !playlink::readFile(g.data + "img/" + s->second.file, file) || !playlink::fromJpeg(file, px, w, h)) { px.assign(64 * 64, 0xFFF1E5CE); w = h = 64; }
        }
        const int side = std::min(w, h), to = 320;
        std::vector<uint32_t> square((size_t)side * side);
        for (int y = 0; y < side; ++y) std::copy_n(&px[(size_t)(y + (h - side) / 2) * w + (w - side) / 2], side, &square[(size_t)y * side]);
        for (uint32_t& p : square) {                        // on the colour of the passport
            const uint32_t a = p >> 24;
            uint32_t o = 0xFF000000;
            const uint32_t under = 0xDCEBF2;
            for (int k = 0; k < 24; k += 8) o |= ((p >> k & 255) * a / 255 + (under >> (16 - k) & 255) * (255 - a) / 255) << k;
            p = o;
        }
        g.photo(playlink::toJpeg(side == to ? square : playlink::resized(square, side, to), to, to));
        g.go("ReviewPassportState_Device");
        if (!own_) g.notify(kit.say(c ? "ID_CAMERA_NOT_GRANTED" : "ID_CAMERA_NOT_PRESENT"));
    }
    bool broken = false;
private:
    bool own_ = false;
    std::string stock_ = kit.of(152).image ? kit.of(152).image->sprite : "";
};

struct TakePhoto : State {
    using State::State;
    std::vector<uint32_t> frame, taken;
    int side = 0, stage = 0;
    float snap = 10, silent = 0;
    void buttons() {
        kit.of(115).show(stage == 0 && side);
        kit.of(116).show(stage == 1);
        kit.of(117).show(stage == 1);
        for (int i : {115, 116, 117}) kit.off(kit.of(i));
        if (stage == 0 && side) ready(kit, 115, [this] {
            if (side < 8) return;
            taken = frame;
            snap = 0;
            stage = 1;
            camera(false);
            buttons();
        });
        if (stage == 1) {
            ready(kit, 116, [this] { stage = 0; side = 0; camera(true); buttons(); });
            ready(kit, 117, [this] {
                stage = 2;
                const int to = std::min(side, 320);
                g.photo(playlink::toJpeg(playlink::resized(taken, side, to, true), to, to));
                g.go("ReviewPassportState_Device");
            }, 2, true);
        }
    }
    void camera(bool on) {
        playlink::Camera* c = kit.device.camera();
        if (!c || on == running_) return;
        running_ = on;
        silent = 0;
        if (on) c->start(); else c->stop();
    }
    void begin() override {
        stage = side = 0;
        snap = 10;
        g.title(kit.say("ID_TAKE_A_PASSPORT_PHOTO"));
        kit.of(106).show(true);
        kit.of(108).show(false);
        flash();
        camera(true);
        buttons();
    }
    void flash() { if (auto& i = kit.of(114).image) { const float x = 6 * snap; i->colour = {1, 1, 1, snap > 2 ? 0 : x * std::exp(1 - x)}; } }
    void update(float dt) override {
        if (snap <= 2) snap += dt;
        flash();
        playlink::Camera* c = kit.device.camera();
        if (stage || !c) return;
        std::vector<uint32_t> px;
        if (c->frame(px) && !px.empty()) {
            const bool first = !side;
            silent = 0;
            frame = std::move(px);
            side = (int)std::lround(std::sqrt((double)frame.size()));
            const int to = kit.device.phone() ? side : std::min(side, 240);
            g.face(kit.of(108), "camera", playlink::resized(frame, side, to, true), to);
            kit.of(108).show(true);
            if (first) buttons();
        } else if (!c->waiting()) silent += dt;
        if (c->failed() || silent > 8) { g.state<CheckCamera>("CheckCameraPermissionState_Device").broken = true; g.go("CheckCameraPermissionState_Device"); }
    }
    void end() override { camera(false); g.title(""); kit.of(106).show(false); for (int i : {115, 116, 117}) kit.off(kit.of(i)); }
private:
    bool running_ = false;
};

struct Leaving : State {
    using State::State;
    float time = 0;
    bool left = false;
    void begin() override { time = 0; left = false; g.title(""); g.send(kListener, Out().set("forgetme", true)); }
    void update(float dt) override {
        time += dt;
        if (time > 0.1f && !left) { left = true; g.link.leave(); }
        if (time > 2) g.go("MainMenuState_Device");
    }
    bool leaves() const override { return false; }
    void closed() override { g.go("MainMenuState_Device"); }
};

struct ReadyUp : State {
    using State::State;
    Charge button{kit};
    int players = 0;
    bool ok = false, sent = false;
    void receive(const Json& m) override { if (!m["playerCount"].isNull()) players = m["playerCount"].asInt(); if (!m["oktogo"].isNull()) ok = m["oktogo"].asBool(); }
    void begin() override {
        sent = false;
        button.begin();
        button.pressed = [this] { if (!sent) g.send(kListener, Out().set("ready", true)); sent = true; };
    }
    void update(float dt) override {
        std::string s = kit.say("ID_N_PLAYERS");
        if (const size_t at = s.find("{0}"); at != std::string::npos) s.replace(at, 3, std::to_string(players));
        g.title2(s);
        g.title(kit.say(ok ? "ID_HOLD_READY_UP" : "ID_WAITING_FOR_PLAYERS"));
        button.active(ok);
        button.tick(dt);
    }
    void end() override { g.title(""); g.title2(""); g.instructions(""); button.end(); g.tv(1); }
};

struct Waiting : State {
    using State::State;
    void begin() override { g.title(kit.say("ID_WAITING_TO_JOIN")); g.instructions(kit.say("ID_JOIN_IN_SHORTLY")); }
    void end() override { g.title(""); g.instructions(""); }
};

// Nothing to do but to look at the television.
struct Blank : State {
    Blank(Game& game, bool exit, bool peek) : State(game), exit_(exit), peek_(peek) {}
    void begin() override { g.title(""); g.instructions(""); }
    void update(float) override { g.tv(1); }
    bool leaves() const override { return exit_; }
    bool reveals() const override { return peek_; }
private:
    bool exit_, peek_;
};

struct GetReady : State {
    using State::State;
    float time = 0;
    void begin() override { time = 0; kit.of(16).show(true); }
    void update(float dt) override { if ((time += dt) > 2) kit.of(16).show(false); }
    void end() override { kit.of(16).show(false); }
    bool leaves() const override { return false; }
};

void addMenus(Game& g, std::map<std::string, std::unique_ptr<State>>& to) {
    auto add = [&](const char* name, State* s) { to[name].reset(s); };
    add("MainMenuState_Device", new MainMenu(g));
    add("InfoState_Device", new Info(g));
    add("SearchingState_Device", new Searching(g));
    add("SelectServerState_Device", new SelectServer(g));
    add("JoiningState_Device", new Joining(g));
    add("HandshakeSignInState_Device", new Handshake(g));
    add("TypeInNameState_Device", new TypeInName(g));
    add("ReviewPassportState_Device", new Review(g));
    add("CheckCameraPermissionState_Device", new CheckCamera(g));
    add("TakePhotoState_Device", new TakePhoto(g));
    add("LeaveGameState_Device", new Leaving(g));
    add("ReadyUpState_Device", new ReadyUp(g));
    add("WaitingToJoinGameState_Device", new Waiting(g));
    add("StartingGame_Device", new Blank(g, true, false));
    add("NotEnoughPlayersState_Device", new Blank(g, false, true));
    add("BlankScreen_Device", new Blank(g, false, false));
    add("GetReadyState_Device", new GetReady(g));
}

void Game::ask() {
    if (shown_ == "TypeInNameState_Device") { state<TypeInName>("TypeInNameState_Device").type(); return; }
    if (shown_ != "MainMenuState_Device" && shown_ != "SearchingState_Device" && shown_ != "SelectServerState_Device") return;
    if (shown_ == "SearchingState_Device") go("MainMenuState_Device");
    kit.device.ask({"IP PS4", settings.address, 15, true}, [this](const std::string& s) {
        const uint32_t ip = number(s);
        if (!ip) { notify(kit.say("ID_FAILED_TO_SEARCH")); return; }
        settings.address = s;
        link.connect(ip);
        go("JoiningState_Device");
    });
}

} // namespace wordhunters
