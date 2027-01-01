// Plays through the application with a made-up PS4 and checks what each side receives.
//   play                                       only the protocol: needs no files
//   play <data folder> [out] [switch|vita|phone] [language]
//                                              all screens, with the files made from an APK; pictures of them go to `out`
#include "../core/hand.hpp"
#include "../../../../shared/platform/common/raster.hpp"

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

using namespace uno;
using playlink::Raster;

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
        CHECK(port == kPort);
        ++net.tries;
        net.ip = ip;
        net.up.clear(); net.down.clear();
        return net.open = net.reachable;
    }
    State state() override { return net.open ? Open : Closed; }
    int send(const uint8_t* d, int n) override { if (net.slow) n = std::min(n, 7); net.up.append((const char*)d, (size_t)n); return n; }
    int receive(uint8_t* d, int n) override {
        n = std::min({n, (int)net.down.size(), net.slow ? 50 : 1 << 30});
        std::memcpy(d, net.down.data(), (size_t)n);
        net.down.erase(0, (size_t)n);
        return n;
    }
    void close() override { net.open = false; }
};
std::unique_ptr<ITcp> playlink::createTcp() { return std::make_unique<Tcp>(); }

struct Socket : kip::IUdp {
    bool open(int port) override { CHECK(port == kPort); return true; }
    void close() override {}
    bool sendTo(uint32_t, int port, const uint8_t* d, int n) override { CHECK(port == kPort && std::string((const char*)d, (size_t)n) == "playlink_uno"); ++net.probes; return true; }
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

// --- what the console says

static Data thing(const char* type) { return Data::object(std::string("UNOPlayLink.") + type); }
static Data numbers(const std::vector<int>& v) { return Data::bytes(v); }
static Data whole(const std::vector<int>& v) { Data d; d.kind = Data::List; for (int i : v) d.items.push_back(i); return d; }
static Data flags(const std::vector<int>& v) { Data d; d.kind = Data::List; d.code = Data::Bool; for (int i : v) d.items.push_back(i != 0); return d; }

struct Console {
    int consoles = 1;
    bool here = true, answers = true;
    std::vector<std::pair<int, Data>> heard;                // all but the signs of life
    std::map<int, int> count;
    double found = 0;
    uint32_t index = 0;
    int alive = 0;
    bool loaded = false;

    static std::string packed(const Data& d) { const auto b = writeObject(d); return std::string(b.begin(), b.end()); }
    void send(int id, const Data& body = {}) {
        Data head = thing("MessageHead");
        head.add("m_MsgId", Data(Data::UShort, id)).add("m_MsgIndex", Data(Data::UInt, index++)).add("m_MsgBody", body);
        const std::string s = packed(head);
        for (int shift = 24; shift >= 0; shift -= 8) net.down += (char)(s.size() >> shift & 255);
        net.down += s;
    }
    void tick(double t) {
        if (t > found) {
            net.found.clear();
            found = t + 1;
            for (int i = here ? consoles : 0; i--;) net.found.push_back(packed(thing("ConsoleSystemInfo").add("ConsoleSystemName", "PS4-" + std::to_string(932 + i)).add("WifiName", "home")));
        }
        while (net.open && net.up.size() >= 4) {
            const uint8_t* b = (const uint8_t*)net.up.data();
            const size_t n = (size_t)b[0] << 24 | (size_t)b[1] << 16 | (size_t)b[2] << 8 | b[3];
            CHECK(n < 10000);
            if (net.up.size() < n + 4) break;
            Data d;
            CHECK(readObject(b + 4, n, d) && d.type == "UNOPlayLink.MessageHead");
            net.up.erase(0, n + 4);
            const int id = d["m_MsgId"].asInt(-1);
            if (id == Alive) { ++alive; continue; }
            CHECK(id != 56);                                // what the original tells its maker about the player
            heard.push_back({id, d["m_MsgBody"]});
            ++count[id];
            answer(id, d["m_MsgBody"]);
        }
    }
    const Data& last(int id) const { static const Data none; for (size_t i = heard.size(); i--;) if (heard[i].first == id) return heard[i].second; return none; }

    static Data person(int uid, const char* name, int picture) { return thing("PL_MessagePlayerInfo").add("Uid", uid).add("PlatformId", "").add("ActualName", name).add("ActualNameOnline", "").add("PlaylinkTexturePrefix", "playlink_icon_").add("PlaylinkTextureIndex", picture); }
    int host = 0;
    bool menuFollows = true, oldLobby = false;
    void answer(int id, const Data& d) {
        if (!answers) return;
        if (id == Login) {
            send(SelfId, thing("PL_MessagePlayerUid").add("PlayerUid", 0).add("IsOpenHotspot", false));
            send(TooMany, 2);
            Data all = Data::list("UNOPlayLink.PL_MessagePlayerInfo");
            all.items = {person(0, d["PlayerName"].asText().c_str(), d["PlayerAvatarIndex"].asInt()), person(1, "Ola", 7)};
            send(LoggedIn, thing("PL_MessageLogin").add("HostPlayerUid", host).add("HostPlayerName", "PS4").add("PlatformId", "").add("Language", 0).add("PlayerInfos", all));
            send(InLobby, oldLobby);
            send(HostId, host);
            send(LoadingEnd, true);
        }
        if (d.type.find("PL_Message") != std::string::npos || id == Press || id == EnterTitle) send(Answer, thing("PL_MessageBaseRespones").add("CurrentAck", d["CurrentSyn"].number));
    }
    static Data member(int uid, const char* name, bool isHost) { return thing("PL_LobbyPlayer").add("PlayerId", uid).add("IsHost", isHost).add("IsRemote", false).add("PlayerDisplayName", name); }
    void lobby(bool joined) {
        Data all = Data::list("UNOPlayLink.PL_LobbyPlayer");
        all.items = {member(0, "Ala", host == 0), member(1, "Ola", host == 1)};
        send(joined ? SelfJoinsLobby : OtherJoinsLobby, rules("PL_MessagePlayerJoinLocalLobby").add("PlayersInLocalLobby", all).add("IsHostInLocalLobby", true).add("CountDownTimer", -1));
        send(Ready, thing("PL_MessageReady").add("PlayerUid", 1).add("ReadyStatus", true).add("HostCanStartMatch", true));
    }
    bool pairs = false, hints = true;
    int theme = 0, themeCards = 0;
    Data rules(const char* type) const {
        Data d = thing(type);
        d.add("IsCollaborate", pairs).add("IsJumpInLock", false).add("IsCanShowCardHint", hints).add("CurrentScoreLimitData", 200);
        for (const char* n : {"CurrentStackingData", "CurrentSevenZeroData", "CurrentJumpInData", "CurrentForcePlayData", "CurrentWildDraw4Data", "CurrentDraw2MatchData"}) d.add(n, 1);
        return d.add("CurrentSelectHouseRuleIndex", 0).add("CurrentTheme", theme).add("CurrentThemeCardIdx", themeCards).add("currentTipName", "");
    }

    // The match. This player sits below, the computer on the other sides.
    static Data seat(int place, int type, int uid, const char* name, const char* head, int team) {
        return thing("PlayerInfoMessage").add("Position", Data::byte(place)).add("Type", Data::byte(type)).add("Uid", uid).add("Name", name).add("AIHead", head).add("PlatformId", "").add("UsePsnAvatar", false).add("TeamIndex", team);
    }
    Data seats() const {
        Data all = Data::list("UNOPlayLink.PlayerInfoMessage");
        all.items = {seat(0, 0, -1, "UI_HUD_TIP_AI_01", "AI_ICON01", 0), seat(1, 1, 1, "Ola", "", 1), seat(2, 1, 0, "Ala", "", 0), seat(3, 0, -1, "UI_HUD_TIP_AI_02", "AI_ICON02", 1)};
        return all;
    }
    void deal(const std::vector<int>& cards, const std::vector<int>& partner = {}) {
        send(Reorder, thing("ConsoleReorderPlayer").add("DealerIndex", Data::byte(0)).add("Position", Data::byte(2)).add("MyDealIndex", 1).add("Cards", numbers(cards)).add("PartnerPlayerPosition", pairs ? 0 : -1)
            .add("PartnerPlayerDealIndex", 3).add("PartnerPlayerCards", numbers(partner)).add("PlayerInfos", seats()));
    }
    void turn(int place, int next, bool clockwise = true) { send(CurrentTurn, thing("ConsoleCurrentTurn").add("IsClockwiseDirection", clockwise).add("Position", Data::byte(place)).add("NextPosition", Data::byte(next))); }
    void may(const std::vector<int>& cards, const std::vector<int>& playable, int how = 8, int colour = 0) {
        std::vector<int> yes;
        for (int c : cards) yes.push_back(std::count(playable.begin(), playable.end(), c) != 0);
        send(PlayerTurn, thing("ConsolePlayerTurn").add("TurnPlayerPosition", Data::byte(2)).add("ForceSkip", false).add("Punishment", how).add("IndexOfGuids", numbers(cards)).add("Playable", flags(yes))
            .add("LastPlayedCardColor", Data::byte(colour)).add("ChallengeDraw4Color", Data::byte(colour)).add("StackingCardIndex", Data::byte(0)).add("StackingCount", 2));
    }
    void plays(int place, int card, int type = 0) { send(PlayCard, thing("ConsolePlayCard").add("PlayCardIndexOfGuid", Data::byte(card)).add("PlayerPosition", Data::byte(place)).add("PlayType", type)); }
    void draws(int card, int status) { send(DrawCard, thing("ConsoleDrawCard").add("CardStatus", status).add("Position", Data::byte(2)).add("IndexOfGuid", Data::byte(card)).add("isTeaser", false).add("CardGUID", 0)); }
    void op(int what, bool on, int card = 0) { send(Transition, thing("ConsoleTurnTransition").add("Op", Data::choice("UNOPlayLink.TransitionOp", what)).add("Enabled", on).add("IndexOfGuid", Data::byte(card))); }
    void special(int type, const std::vector<int>& cards, int other = 1) { send(ThemeCardResult, thing("ConsoleThemeCardResult").add("ThemeCardResultType", type).add("PlayerPosition", Data::byte(2)).add("OtherPlayerPosition", Data::byte(other)).add("IndexOfGuids", numbers(cards))); }
    void menu(int handle) { send(GameOptionDone, thing("BothSideGameOptionHandle").add("Handle", Data::choice("UNOPlayLink.GameOptionHandle", handle))); }
};

struct Silent : Sound {
    void play(const std::string&, float, bool) override {}
    void stop(const std::string&) override {}
    void stopAll() override {}
};

struct Game {
    Console ps4;
    Raster gpu;
    Silent sound;
    System system;
    std::unique_ptr<Program> app;
    std::vector<uint32_t> screen;
    std::string out, prefix;
    double t = 0;
    int shots = 0, shaken = 0;
    bool phone;

    Game(const std::string& data, const std::string& o, int w, int h, bool ph, const std::string& p, const char* language, bool fresh = true) : out(o), prefix(p), phone(ph) {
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
        system.vibrate = [this](int) { ++shaken; };
        if (fresh) remove((system.saves + "settings.json").c_str());
        screen.resize((size_t)w * h);
        start();
    }
    void start() { app = createProgram({system, gpu, sound, [] { return std::make_unique<Socket>(); }}); }
    void run(double s, bool draw = true) {
        for (const double end = t + s; t < end; t += 1 / 30.0) {
            ps4.tick(t);
            app->stick(0, 0, 1 / 30.f);
            app->update(t);
            if (!draw) continue;
            if (t + 1 / 30.0 < end) continue;
            app->draw();
            gpu.again(); gpu.finish(screen.data(), system.width, system.height, system.width);
        }
    }
    void shot(const char* name) { ++shots; if (out.empty()) return; char n[8]; snprintf(n, sizeof n, "%02d-", shots); stbi_write_png((out + "/" + prefix + n + name + ".png").c_str(), system.width, system.height, 4, screen.data(), system.width * 4); }
    void press(Button b, double hold = 0.1) { app->button(b, true); run(hold); app->button(b, false); run(0.1); }
    // In the coordinates of a picture of 1920 x 1080 in the middle.
    void at(bool down, float x, float y) { const float k = (float)system.height / 1080; app->touch(0, down, (float)system.width / 2 + (x - 960) * k, y * k); }
    void tap(float x, float y) { at(true, x, y); run(0.1); at(false, x, y); run(0.1); }
    void drag(float x, float y, float toX, float toY) { for (int i = 0; i <= 8; ++i) { at(true, x + (toX - x) * (float)i / 8, y + (toY - y) * (float)i / 8); run(0.04); } at(false, toX, toY); run(0.1); }
    bool heard(int id) { return ps4.count[id] > 0; }
};

static void screens(const std::string& data, const std::string& out, int w, int h, bool phone, const std::string& prefix, const char* language) {
    Game p(data, out, w, h, phone, prefix, language);
    Console& c = p.ps4;
    c.here = false;
    const auto yes = [&](float x, float y) { if (phone) p.tap(x, y); else p.press(Button::Accept); };
    p.run(1); p.shot("title");
    CHECK(net.probes == 0 && p.app->asksAddress());
    yes(960, 900); p.run(0.5); p.shot("tips");
    yes(960, 760); p.run(0.6); p.shot("search"); CHECK(net.probes > 0);
    p.run(3); p.shot("none");
    TextRequest r;
    p.app->button(Button::Address, true); p.app->button(Button::Address, false); p.run(0.1);
    CHECK(p.app->textWanted(r) && r.address && !p.app->textWanted(r));
    p.app->entered("300.1.1.1", true); p.run(0.2); CHECK(net.tries == 0);
    c.here = true; c.consoles = 3;
    yes(960, 920); p.run(3); p.shot("list");
    yes(1208, 917); p.run(1); p.shot("choose");
    yes(960, 405); p.run(0.2);
    CHECK(p.app->textWanted(r) && !r.address);
    p.app->entered("Ala", true); p.run(0.2);
    if (phone) p.tap(1130, 840); else { p.press(Button::Down); p.press(Button::Right); p.press(Button::Down); p.press(Button::Right); p.shot("chosen"); p.press(Button::Accept); }
    p.run(3);
    CHECK(net.open && p.app->playing() && !p.app->asksAddress());
    CHECK(c.last(Login)["PlayerName"].asText() == "Ala" && p.heard(EnterTitle));
    p.run(3); p.shot("menu");

    // The menus: every card once.
    const auto back = [&] { if (phone) p.tap(170, 1000); else p.press(Button::Back); p.run(2); };
    const int before = c.count[Press];
    if (phone) { p.tap(960, 600); p.run(1); p.shot("menu-card"); p.tap(960, 600); } else { p.press(Button::Right); p.run(1); p.shot("menu-card"); p.press(Button::Accept); }
    p.run(2.5); p.shot("menu-next");
    CHECK(c.count[Press] > before);
    back(); p.shot("menu-back");

    // The room.
    c.lobby(true); p.run(5); p.shot("room");
    if (phone) p.tap(1700, 1000); else p.press(Button::Accept);
    p.run(1); p.shot("room-start");
    c.send(LobbyOperation, thing("PL_MessageLocalLobbyOperation"));
    p.run(2); p.shot("room-count");
    p.run(6); p.shot("loading");
    for (int i = 0; i < 10 && !p.heard(LoadedGame); ++i) p.run(1);
    CHECK(p.heard(EnterGame) && p.heard(LoadedGame));

    // The match.
    c.send(StartMatch, thing("ConsoleStartMatch").add("Position", Data::byte(2)).add("PartnerPlayerPosition", -1).add("PlayerInfos", c.seats()));
    p.run(1); p.shot("rules-first");
    if (phone) p.tap(960, 990); else p.press(Button::Back);
    p.run(0.5); p.shot("table");
    const std::vector<int> hand{3, 24, 30, 44, 57, 100, 104};
    c.deal(hand);
    p.run(1); p.shot("deal"); p.run(3); p.shot("deal-more"); p.run(1.6); p.shot("folded"); p.run(1.5); p.shot("dealt");
    c.turn(3, 0); p.run(1.2); p.shot("not-mine");
    c.turn(2, 3); c.may(hand, {3, 24, 100, 104}); p.run(0.7); p.shot("mine");
    CHECK(p.shaken > 0);
    p.run(6); p.shot("hint");
    if (phone) p.tap(960, 850); else p.press(Button::Right);
    p.run(0.5); p.shot("picked");
    p.press(Button::Extra); p.run(0.5); p.shot("best");
    p.press(Button::Accept); p.run(0.3); p.shot("flies");
    CHECK(c.last(MyCard)["IndexOfGuid"].asInt() == 24);
    c.plays(2, 24); p.run(1); p.shot("played");
    c.send(PunishDraw, thing("ConsolePunishDrawCard").add("Position", Data::byte(2)).add("IndexOfGuids", numbers({3, 30, 44, 57, 100, 104})).add("PunishCards", numbers({70, 71}))); p.run(1); p.shot("punished"); p.run(2);
    c.turn(2, 1, false); p.run(0.5); p.shot("reverse"); p.run(1.5);
    c.may({3, 30, 44, 57, 70, 71, 100, 104}, {100, 104}, 8, 3); p.run(0.5);
    c.plays(2, 100); c.send(ChooseWild, thing("ConsoleChooseWild").add("Type", 0)); p.run(1.7); p.shot("wild");
    if (phone) p.tap(1100, 640); else { p.press(Button::Right); p.shot("wild-side"); p.press(Button::Accept); }
    CHECK(p.heard(MyWild));
    c.send(WildResult, thing("ConsoleWildResult").add("Type", 0).add("Color", Data::byte(c.last(MyWild)["Color"].asInt()))); p.run(0.5); p.shot("wild-over"); p.run(1);
    c.may({3, 30, 44, 57, 70, 71, 104}, {104}); p.run(0.5);
    c.plays(2, 104); c.send(ChooseWild, thing("ConsoleChooseWild").add("Type", 1)); p.run(1.7); p.shot("joker");
    p.press(Button::Up); p.press(Button::Accept);
    c.send(WildResult, thing("ConsoleWildResult").add("Type", 1).add("Color", Data::byte(0))); p.run(1.5);
    c.send(ChooseSeven, thing("ConsoleChooseSeven").add("Color", Data::byte(1))); p.run(1.2); p.shot("seven");
    p.press(Button::Left); p.shot("seven-left"); p.press(Button::Accept); p.run(0.4); p.shot("seven-chosen"); p.run(1);
    CHECK(p.heard(MySeven) && c.last(MySeven)["Position"].asInt() == 3);
    c.send(SwapHands, thing("ConsoleSwapHands").add("Position", Data::byte(2)).add("SwitchHandCards", numbers({5, 6, 31}))); p.run(0.65); p.shot("swap"); p.run(1); p.shot("swapped");
    c.op(0, true); p.run(0.8); p.shot("uno");
    p.press(Button::LeftShoulder); CHECK(p.heard(MyTransition)); c.send(CallStatus, true); p.run(0.8); p.shot("uno-called"); c.op(0, false);
    c.op(1, true); p.run(0.8); p.shot("challenge-uno"); c.op(1, false); p.run(0.5);
    c.may({5, 6, 31}, {}, 7, 1); p.run(1.8); p.shot("challenge");
    p.press(Button::Accept); p.run(0.4); CHECK(p.heard(MyChallenge));
    c.send(Challenge, thing("ConsoleChallenge").add("ChallengePosition", Data::byte(2)).add("ChallengedPosition", Data::byte(1)).add("IndexOfGuid", numbers({7, 8, 40, 105})).add("JokerResultGuid", 5345)); p.run(1); p.shot("other-hand"); p.run(1.6); p.shot("challenge-result"); p.run(1);
    c.draws(60, 2); p.run(2.2); p.shot("keep");
    p.press(Button::Down); p.press(Button::Accept); CHECK(p.heard(MyKeep) && !c.last(MyKeep)["IsPlayCard"].asBool(true));
    c.send(KeepResult, thing("BothSidePlayOrKeep").add("PlayOrKeepType", 0).add("Position", Data::byte(2)).add("IsPlayCard", false)); p.run(0.6); p.shot("kept");
    c.op(2, true, 31); p.run(0.6); p.shot("jump-in"); p.press(Button::Accept); CHECK(c.last(MyTransition)["Op"].asInt() == 2);
    c.send(PlayResult, thing("ConsolePlayCardResult").add("Type", 1).add("PlayCardSucceed", true)); p.run(1);
    c.may({5, 6, 60}, {}, 8); p.run(0.5); p.press(Button::RightShoulder); CHECK(p.heard(MyDraw)); c.draws(49, 0); p.run(1.4);
    c.may({5, 6, 49, 60}, {}, 4); p.run(0.8); p.shot("stack"); p.press(Button::Accept); p.run(0.2); CHECK(c.last(MyChallenge)["IndexOfGuid"].asInt() == 49); c.plays(2, 49); p.run(0.5);

    // The pause.
    p.press(Button::Menu); CHECK(p.heard(MyOptions)); c.send(GameOption); p.run(0.5); p.shot("pause");
    if (phone) p.tap(960, 400); else { p.press(Button::Down); p.shot("pause-down"); p.press(Button::Accept); }
    p.run(0.5); p.shot("books"); p.press(Button::Accept); p.run(0.5); p.shot("book"); p.press(Button::Back); p.press(Button::Back); p.run(0.3); p.shot("pause-again");
    c.menu(1); p.run(2); p.shot("options"); c.menu(5); p.run(0.5); p.shot("options-over"); c.menu(0); p.run(0.5); p.shot("resumed");

    // Many cards.
    std::vector<int> many;
    for (int i = 0; i < 26; ++i) many.push_back(i * 4 + 1);
    c.send(StartRound, false); p.run(0.2);
    c.send(CompleteDropIn, thing("ConsoleDropInComplete").add("TurnPlayerPosition", Data::byte(2)).add("IndexOfGuids", numbers(many)).add("IndexOfPileGuids", numbers({3})).add("Playable", flags(std::vector<int>(26, 1))).add("Value", 1).add("Color", 0).add("Position", Data::byte(2)).add("PartnerPlayerPosition", -1)
        .add("PartnerPlayerIndexOfGuids", numbers({})).add("PlayerInfos", c.seats()));
    p.run(1.5); p.shot("many"); p.press(Button::Right); p.press(Button::Right); p.run(0.4); p.shot("many-picked");
    c.send(EndRound, false); p.run(1); p.shot("round-over");

    // Two against two.
    c.pairs = true; c.send(StartRound, false); c.deal({1, 2, 30}, {80, 81}); p.run(5); p.shot("pairs-tv"); c.turn(2, 1); p.run(1); p.shot("pairs"); p.press(Button::Up); p.run(0.5); p.shot("partner");
    c.send(BackToMenu, "mainmenu"); p.run(5); p.shot("menu-after");
    net.open = false; p.run(2); p.shot("lost");
}

// What the first round does not show: every page of the menus, the lesson, the cards of the themes, a game over the internet, coming later and being sent away.
static void more(const std::string& data, const std::string& out, int w, int h, bool phone, const char* language) {
    Game p(data, out, w, h, phone, "m", language);
    Console& c = p.ps4;
    const auto yes = [&](float x, float y) { if (phone) p.tap(x, y); else p.press(Button::Accept); };
    const auto enter = [&] { p.run(0.7); yes(960, 900); p.run(0.4); yes(960, 760); p.run(3.5); };
    enter();
    yes(1208, 917); p.run(1); yes(960, 405); p.run(0.2);
    TextRequest r;
    CHECK(p.app->textWanted(r)); p.app->entered("Ala", true); p.run(0.2);
    if (phone) p.tap(1130, 840); else { for (Button b : {Button::Down, Button::Right, Button::Down, Button::Right, Button::Accept}) p.press(b); }
    p.run(6);
    CHECK(p.app->playing());
    const auto moves = [&] {
        const Button all[] = {Button::Right, Button::Down, Button::Accept, Button::Left, Button::Up, Button::LeftShoulder, Button::RightShoulder};
        for (Button b : all) { p.press(b, 0.05); p.run(0.2); }
        p.drag(1200, 600, 700, 500); p.drag(960, 700, 960, 300);
        for (float x : {500.f, 960.f, 1400.f}) for (float y : {350.f, 600.f, 800.f}) p.tap(x, y);
        p.run(1);
    };
    for (const char* id : {"playuno", "multiplayer", "classicaction_multi", "2v2_classicaction_multi", "MedalSystem", "TitleMission", "DLC", "helpoption", "helpoption_tutorial", "themeselection", "matchsetup", "matchsetup_multi",
                           "helpoption_display", "helpoption_audio", "helpoption_credits", "helpoption_tutorial_rulebook", "helpoption_tutorial_houserules"}) {
        Data langs = Data::list("System.Object");
        c.send(BackToMenu, id);
        c.send(SetupData, c.rules("PL_MessageMatchSetup"));
        c.send(OptionData, thing("PL_MessageOption").add("CurrentLanguageValue", 0).add("CurretnMusicValue", Data(Data::Float, 0.5)).add("CurrentSoundValue", Data(Data::Float, 0.8)).add("CurrentUNOVoiceValue", 0).add("CurrentUNOCardHintValue", 1));
        p.run(2.5); p.shot(id); moves(); p.shot((std::string(id) + "-after").c_str());
        CHECK(p.app->playing());
    }
    // A question of the console, with the lesson behind it.
    c.send(BackToMenu, "mainmenu"); p.run(2.5);
    c.send(Popup, thing("PL_MessageConsolePopup").add("Title", "UI_MOBILE_MENU_QUIT").add("Content", "UI_MOBILE_MENU_QUIT_DETAIL").add("ConfirmBtn", "UI_OPTION_YES").add("CancelBtn", "UI_OPTION_NO").add("ConfirmBtnCallBack", "PlayTutorial").add("CancelBtnCallBack", "NoPlayTutorial").add("IsCustomPopup", false));
    p.run(0.6); p.shot("question"); yes(777, 732); p.run(8);
    CHECK(p.heard(PopupAnswer) && p.heard(LoadedGame));
    const std::vector<int> hand{3, 24, 30, 44, 57, 100, 104};
    c.send(StartMatch, thing("ConsoleStartMatch").add("Position", Data::byte(2)).add("PartnerPlayerPosition", -1).add("PlayerInfos", c.seats())); p.run(1);
    c.deal(hand); p.run(6);
    for (int i = 1; i <= 9; ++i) {
        c.send(TutorialCards, thing("ConsoleTutorial").add("choiceCards", numbers({24})).add("curStep", i).add("delay", Data(Data::Float, 0.1)));
        p.run(0.8); p.shot(("lesson-" + std::to_string(i)).c_str());
    }
    yes(960, 960);
    c.send(BackToMenu, "mainmenu"); p.run(6);

    // The themes with their own cards.
    for (int t = 1; t < 5; ++t) {
        c.theme = t; c.themeCards = 15;
        c.send(ThemeShown, t); c.lobby(true); p.run(3); p.shot("theme-room");
        c.send(LobbyOperation, thing("PL_MessageLocalLobbyOperation")); p.run(13);
        c.send(StartMatch, thing("ConsoleStartMatch").add("Position", Data::byte(2)).add("PartnerPlayerPosition", -1).add("PlayerInfos", c.seats())); p.run(1);
        c.deal({3, 24, 30, 108, 109, 110, 111}); p.run(7); p.shot("theme-hand");
        c.turn(2, 3); c.may({3, 24, 30, 108, 109, 110, 111}, {108, 109, 110, 111}); p.run(0.7);
        if (t == 1) p.press(Button::Back);                  // the rules, shown once
        p.run(6); p.press(Button::Extra); p.run(0.5); p.press(Button::Accept); p.run(0.3);
        CHECK(p.heard(MyCard)); c.plays(2, 108); p.run(0.8); p.shot("theme-card");
        for (int type = 0; type <= 12; ++type) { c.special(type, type == 3 || type == 8 ? std::vector<int>{24} : std::vector<int>{24, 60, 61}, 1); p.run(0.9); if (type == 3 || type == 7) p.shot(type == 3 ? "theme-keep" : "theme-look"); p.press(Button::Accept); p.run(0.6); }
        for (int i = 0; i < 2; ++i) { c.send(ThemeCardEffect, thing("ConsoleThemeCardEffect").add("effect", 0).add("effectOper", i)); p.run(1); if (!i) p.shot("theme-hurry"); }
        c.send(Escape, thing("ConsoleEscape").add("Position", Data::byte(2))); p.run(1); p.shot("theme-escape"); p.press(Button::Left); p.press(Button::Accept); p.run(1.2);
        c.send(EndMatch, false); p.run(1);
        c.send(BackToMenu, "mainmenu"); p.run(6);
    }

    // Over the internet.
    c.theme = 0; c.themeCards = 0;
    Data names = Data::list("System.String");
    names.items = {Data("Ala"), Data("WWWWWWWWWWWWWWWW"), Data("Zed")};
    for (int kind = 0; kind < 2; ++kind) {
        c.send(JoinOnline, thing("ConsoleSelfJoinOnlineLobby").add("currentTheme", 0).add("OnlineMode", 1).add("currentThemeCardIdx", 0).add("isDropIn", false).add("isCreate", kind == 1).add("isPublic", true).add("MatchMode", kind).add("playerName", names)
            .add("isHost", flags({1, 0, 0})).add("isReady", flags({1, 1, 0})).add("isSelf", flags({1, 0, 0})).add("playlinkUid", whole({0, -1, -1})).add("EmptyLobbyItem", whole({2})));
        p.run(4); p.shot("online"); moves();
        c.send(OnlineCountdown, 5); p.run(2); p.shot("online-count"); c.send(OnlineCountdownStop, 0); p.run(1);
        c.send(BackToMenu, "multiplayer"); p.run(3);
    }

    // Not the first player: others play already, and a seat is free.
    c.host = 1; c.send(HostId, 1); p.run(0.5); p.shot("waits");
    c.send(InMatch, thing("PL_MessageInMatch").add("IsInMatch", true).add("OnlineMode", 4)); p.run(1); p.shot("join-the-game"); yes(777, 732); p.run(8);
    CHECK(p.heard(DropInLoaded));
    c.send(CompleteDropIn, thing("ConsoleDropInComplete").add("TurnPlayerPosition", Data::byte(0)).add("IndexOfGuids", numbers(hand)).add("IndexOfPileGuids", numbers({3})).add("Playable", flags(std::vector<int>(7, 1))).add("Value", 1).add("Color", 0).add("Position", Data::byte(2))
        .add("PartnerPlayerPosition", -1).add("PartnerPlayerIndexOfGuids", numbers({})).add("PlayerInfos", c.seats()));
    p.run(1.5); p.shot("came-later");
    p.press(Button::Menu); c.send(GameOption); p.run(0.6); p.shot("pause-guest"); p.press(Button::Back); p.run(0.4);
    c.send(Kick); p.run(0.3); CHECK(c.last(MyOption)["Handle"]["value__"].asInt(4) == 4);
    c.send(BackToMenu, "mainmenu"); p.run(6); p.shot("sent-away"); yes(960, 800); p.run(1); p.shot("sent-away-ok");

    // Nonsense for every message: nothing may fall over.
    for (int id = 0; id <= 130; ++id) { c.send(id); c.send(id, 99); c.send(id, "x"); c.send(id, thing("X").add("Position", Data::byte(250)).add("IndexOfGuids", numbers({255, 200}))); p.run(0.1, false); }
    p.run(3); p.shot("nonsense");
}

static void protocol() {
    // What is written can be read again, and looks like what .NET writes.
    Data d = thing("MobilePlayCard").add("IndexOfGuid", Data::byte(7));
    Data head = thing("MessageHead").add("m_MsgId", Data(Data::UShort, 69)).add("m_MsgIndex", Data(Data::UInt, 5)).add("m_MsgBody", d);
    const auto b = writeObject(head);
    Data r;
    CHECK(b.size() > 30 && b[0] == 0 && readObject(b.data(), b.size(), r) && r["m_MsgId"].asInt() == 69 && r["m_MsgBody"]["IndexOfGuid"].asInt() == 7);
    for (size_t n = 0; n < b.size(); ++n) { Data x; readObject(b.data(), n, x); }       // a part of it does no harm
    for (size_t i = 0; i < b.size(); ++i) { auto c = b; c[i] ^= 0xFF; Data x; readObject(c.data(), c.size(), x); }
    const auto list = writeObject(thing("X").add("a", numbers({1, 2, 200})).add("b", whole({-5, 70000})).add("c", flags({1, 0})));
    CHECK(readObject(list.data(), list.size(), r) && r["a"].ints() == std::vector<int>({1, 2, 200}) && r["b"].ints() == std::vector<int>({-5, 70000}) && r["c"].ints() == std::vector<int>({1, 0}));

    // The cards.
    const auto card = [](int i) { return CardAbout::byIndex(i, Theme::None, 0); };
    CHECK(card(0).mesh == "Card_R_0" && card(1).mesh == "Card_R_1" && card(2).mesh == "Card_R_1" && card(18).mesh == "Card_R_9" && card(19).mesh == "Card_R_Skip" && card(24).mesh == "Card_R_Draw2");
    CHECK(card(25).mesh == "Card_G_0" && card(99).mesh == "Card_B_Draw2" && card(50).colour == 2 && card(100).kind == Kind::Wild && card(103).mesh == "Card_Wild" && card(107).mesh == "Card_Joker" && card(104).colour == 4);
    CHECK(card(104).coloured(1) == "Card_G_Joker" && card(1).guid == 16 && card(2).guid == 17);
    const CardAbout s = CardAbout::byIndex(109, Theme::Rayman, 0b1010);
    CHECK(s.guid == 17655 && s.mesh == "Card_Rayman_Mirror" && s.action == "MIRROR" && s.kind == Kind::Special);
    CHECK(CardAbout::byIndex(108, Theme::JustDance, 0).mesh == "Card_JustDance_Alien");
    std::vector<Card> many(30);
    std::vector<Card*> hand;
    for (int i = 0; i < 30; ++i) { many[(size_t)i].about = card(i * 3); hand.push_back(&many[(size_t)i]); }
    for (float wide : {1.f, 1.25f, 0.75f}) for (int n : {1, 7, 15, 16, 30}) {
        const std::vector<Card*> some(hand.begin(), hand.begin() + n);
        const auto at = Lie(wide).places(some, n / 2, some[(size_t)n / 2]->about.colour);
        CHECK((int)at.size() == n);
        for (int i = 1; i < n; ++i) CHECK(at[(size_t)i].x > at[(size_t)i - 1].x && std::fabs(at[(size_t)i].x) < 4);
    }
}

int main(int argc, char** argv) {
    protocol();
    if (argc > 1) {
        const std::string data = argv[1], out = argc > 2 ? argv[2] : "", kind = argc > 3 ? argv[3] : "switch";
        const char* language = argc > 4 ? argv[4] : "en";
        const std::string part = argc > 5 ? argv[5] : "";       // 1 and 2 can run side by side
        const bool phone = kind == "phone";
        const int w = kind == "vita" ? 960 : phone ? 1792 : 1280, h = kind == "vita" ? 544 : phone ? 828 : 720;
        if (part != "2") screens(data, out, w, h, phone, "", language);
        if (part != "1") more(data, out, w, h, phone, language);
    }
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
