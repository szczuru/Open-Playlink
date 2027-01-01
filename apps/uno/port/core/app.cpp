// UNO as a program for the platforms: settings, network, keyboard, help for the buttons; and which screen is there.
#include "match.hpp"
#include "menu.hpp"
#include "room.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace playlink { const About kAbout{"uno", "UNO", false}; }

namespace uno {

static Json load(const std::string& path) {
    std::vector<uint8_t> b;
    return readFile(path, b) ? Json::parse((const char*)b.data(), b.size()) : Json();
}

static uint32_t ipOf(const std::string& s) {
    unsigned v[4];
    char rest;
    if (sscanf(s.c_str(), "%u.%u.%u.%u%c", &v[0], &v[1], &v[2], &v[3], &rest) != 4) return 0;
    for (unsigned x : v) if (x > 255) return 0;
    return v[0] << 24 | v[1] << 16 | v[2] << 8 | v[3];
}
static std::string textOf(uint32_t ip) { char b[20]; snprintf(b, sizeof b, "%u.%u.%u.%u", ip >> 24, ip >> 16 & 255, ip >> 8 & 255, ip & 255); return b; }

static const char* const kLanguages[] = {"en", "pl", "fr", "de", "it", "es", "pt", "nl", "ru", "ja", "zh", "zh-hant"};
static bool there(const std::string& path) { FILE* f = fopen(path.c_str(), "rb"); if (f) fclose(f); return f != nullptr; }
// The original calls the two ways to write Chinese "zh" and "zt".
static std::string fileOf(const std::string& folder, std::string l) {
    for (char& c : l) c = c == '_' ? '-' : (char)std::tolower((unsigned char)c);
    const std::string name = l.compare(0, 7, "zh-hant") == 0 || l.compare(0, 5, "zh-tw") == 0 || l.compare(0, 5, "zh-hk") == 0 ? "zt" : l.substr(0, 2);
    const std::string path = folder + "text/" + name + ".json";
    return there(path) ? path : folder + "text/en.json";
}

class App : public Program, public Device {
public:
    explicit App(const Machine& m)
        : system_(m.system), painter_(m.gpu, m.system.data + "img/", m.system.pictureMemory), space_(painter_), search_(m.socket()), finder_(*search_), tcp_(createTcp()), link_(*tcp_) {
        log_ = fopen((system_.saves + "log.txt").c_str(), "wb");
        if (!log_ && writeFile(system_.saves + "log.txt", "")) log_ = fopen((system_.saves + "log.txt").c_str(), "wb");
        note("UNO, " + system_.device);
        polish_ = system_.language.substr(0, 2) == "pl";
        english_ = load(system_.data + "text/en.json");
        text_ = load(fileOf(system_.data, system_.language));
        if (!space_.read(system_.data, [this](const std::string& k) { return words(k); })) note("the files of the game are missing");
        const std::string f = system_.data + "font/";
        const int more = painter_.font(f + "more"), han = painter_.font(f + "SourceHanSansCN", more);
        space_.fonts = {painter_.font(f + "HelveticaLTStd", han)};

        const Json s = load(system_.saves + "settings.json");
        settings_.address = s["address"].asString();
        settings_.last = s["last"].asString();
        settings_.name = s["name"].asString();
        settings_.avatar = s["avatar"].asInt(-1);
        settings_.tipSeen = s["tipSeen"].asInt() != 0;
        settings_.named = s["named"].asInt() != 0;
        settings_.hintSeen = s["hintSeen"].asInt() != 0;
        settings_.cardHint = s["cardHint"].asInt(1) != 0;
        id_ = s["id"].asString();
        if (id_.empty()) {
            uint8_t r[16] = {};
            if (system_.random) system_.random(r, sizeof r);
            for (uint8_t b : r) { char h[4]; snprintf(h, sizeof h, "%02x", b); id_ += h; }
        }
        link_.log = [this](const std::string& t) { note(t); };
        link_.opened = [this] { settings_.address = settings_.last = textOf(link_.to().ip); remember(); if (front_) front_->opened(); };
        link_.heard = [this](int id, const Data& d) { heard(id, d); };
        // Read before they are needed: first the ones of the menus.
        for (auto& p : space_.data("pictures").members()) if (p.second.items().size()) pictures_.push_back({p.first, p.second.items()[0].asString()});
        ahead({"Classic_Cards", "HUDResources", "GameUI", "PauseMenu", "MatchSetup", "t_Menu", "Common"});
        targets();
        kit_ = std::make_unique<Kit>(space_, painter_, m.sound, *this);
        kit_->pad = !system_.phone;
        frame();
        world_ = std::make_unique<World>(*kit_, link_, finder_, settings_, id_);
        world_->toMenu = [this](const std::string& id) { to([this, id] { menu(id); }); };
        world_->toRoom = [this](int seconds) { to([this, seconds] { room(seconds); }); };
        world_->toTitle = [this] { to([this] { title(false); }); };
        world_->toMatch = [this] { to([this] { match(false, false); }); };
        world_->toTutorial = [this] { to([this] { match(false, true); }); };
        waiting_ = std::make_unique<Waiting>(*world_);
        remember();
        title(false);
    }
    ~App() override {
        empty();
        waiting_->close();
        if (log_) fclose(log_);
    }

    void network(double now) override {
        net_ += step(netTime_, now);
        finder_.tick(net_);
        link_.tick(net_);
        const bool on = link_.state() != Link::Off;
        if (linked_ && !on) { linked_ = false; lost(); }
        linked_ = on;
    }

    void update(double now) override {
        const float dt = (float)step(time_, now);
        clock_ += dt;
        frame();
        if (wish_) { auto f = std::move(wish_); wish_ = nullptr; f(); }
        network(now);
        if (match_ && loading_ && match_->begun()) loading_.reset();
        if (!ahead_.empty() && !painter_.loading()) { painter_.preload(ahead_.back()); ahead_.pop_back(); }
        if (popup_) kit_->raise(popup_);
        kit_->tick(dt);
    }

    void draw() override {
        painter_.begin(system_.width, system_.height);
        kit_->draw();
        if (kit_->pad && !system_.phone) help();
        painter_.end();
    }

    void touch(int finger, bool down, float x, float y) override { kit_->pad = false; kit_->touch(finger, down, x, y); }

    void button(Button b, bool down) override {
        kit_->pad = true;
        if (b == Button::Back && down && front_ && !system_.phone && front_->asksAddress() && !kit_->top()->back) { quit_ = true; return; }
        if (b == Button::Address || (b == Button::View && asksAddress())) { if (down && asksAddress()) address(); return; }
        kit_->button(b, down);
    }

    // The stick does what the cross does.
    void stick(float x, float y, float) override {
        static const Button dirs[4] = {Button::Left, Button::Right, Button::Up, Button::Down};
        const bool on[4] = {x < -0.55f, x > 0.55f, y < -0.55f, y > 0.55f}, off[4] = {x > -0.35f, x < 0.35f, y > -0.35f, y < 0.35f};
        for (int i = 0; i < 4; ++i) {
            if (!stick_[i] && on[i]) { stick_[i] = true; button(dirs[i], true); }
            else if (stick_[i] && off[i]) { stick_[i] = false; button(dirs[i], false); }
        }
    }

    bool textWanted(TextRequest& r) override { const bool a = asked_; asked_ = false; if (a) r = request_; return a; }
    void entered(const std::string& text, bool ok) override {
        time_ = netTime_ = -1;
        auto f = std::move(answer_);
        answer_ = nullptr;
        if (f) f(text, ok);
    }

    void resized(System& s) override { system_ = s; targets(); }
    void wake() override { time_ = netTime_ = -1; link_.close("the device has slept"); if (finder_.searching()) finder_.begin(net_); }
    bool playing() const override { return link_.state() != Link::Off; }
    bool asksAddress() const override { return front_ && front_->asksAddress(); }
    bool quitting() const override { return quit_; }
    void leave() override { world_->leaving = true; link_.close("the program ends"); }

private:
    // --- Device
    void vibrate(int ms) override { if (system_.vibrate) system_.vibrate(ms); }
    bool wifi() const override { return system_.ip != 0; }
    bool phone() const override { return system_.phone; }
    const char* platform() const override { return "Android"; }
    void ask(const TextRequest& r, std::function<void(const std::string&, bool)> then) override { request_ = r; answer_ = std::move(then); asked_ = true; }
    void remember() override {
        Json j = Json::object();
        j.set("id", id_).set("name", settings_.name).set("address", settings_.address).set("last", settings_.last).set("avatar", settings_.avatar).set("tipSeen", settings_.tipSeen ? 1 : 0)
            .set("named", settings_.named ? 1 : 0).set("hintSeen", settings_.hintSeen ? 1 : 0).set("cardHint", settings_.cardHint ? 1 : 0);
        writeFile(system_.saves + "settings.json", j.dump());
        targets();
    }
    void note(const std::string& s) override {
        if (!log_ || lines_ > 5000) return;
        ++lines_;
        fprintf(log_, "%.2f %s\n", clock_, s.c_str());
        fflush(log_);
    }

    void address() {
        TextRequest r;
        r.title = polish_ ? "Adres IP PS4" : "IP address of the PS4";
        r.initial = settings_.address;
        r.maxLength = 15;
        r.address = true;
        ask(r, [this](const std::string& text, bool ok) {
            const uint32_t ip = ok ? ipOf(text) : 0;
            if (!ip || !asksAddress()) return;
            settings_.address = textOf(ip);
            remember();
            if (popup_) { kit_->close(popup_); popup_ = nullptr; }
            settings_.tipSeen = true;
            front_->direct({settings_.address, "", ip});
        });
    }

    std::string words(const std::string& key) const {
        const Json& a = text_[key.c_str()];
        if (!a.asString().empty()) return a.asString();
        const Json& b = english_[key.c_str()];
        return b.asString().empty() ? key : b.asString();
    }
    void targets() {
        finder_.ip = system_.ip;
        finder_.mask = system_.mask;
        finder_.sweep = system_.phone;
        finder_.known = ipOf(settings_.address);
    }
    // Pictures with one of these in their names, the last first.
    void ahead(const std::vector<std::string>& parts) {
        ahead_.clear();
        for (auto& part : parts) if (!part.empty()) for (auto& p : pictures_) if (p.first.find(part) != std::string::npos && p.first.find("DLC") == std::string::npos) ahead_.push_back(p.second);
    }
    void frame() { kit_->frame((float)system_.width, (float)system_.height, system_.safeTop, system_.safeBottom); }

    // Seconds since the last call: a pause of the program is no time.
    static double step(double& last, double now) { const double d = last < 0 ? 0 : std::clamp(now - last, 0.0, 0.25); last = now; return d; }

    // --- the screens. They ask for the next one while they are at work themselves, so it comes with the next picture.
    void to(std::function<void()> f) { wish_ = std::move(f); }
    void empty() {
        loading_.reset(); match_.reset(); room_.reset(); menu_.reset(); front_.reset();
        if (popup_) kit_->close(popup_);
        popup_ = nullptr;
    }
    void title(bool search) {
        note("title");
        empty();
        waiting_->close();
        world_->forget();
        world_->leaving = true;
        link_.close("back to the title");
        linked_ = false;
        world_->leaving = false;
        inMatch_ = false;
        front_ = std::make_unique<Front>(*world_, search);
    }
    void menu(const std::string& id) {
        note("menu " + id);
        empty();
        menu_ = std::make_unique<Menu>(*world_, *waiting_, id.empty() ? "mainmenu" : id);
        dropGame();
    }
    void room(int seconds, const Data* online = nullptr) {
        note("room");
        empty();
        room_ = std::make_unique<Room>(*world_, *waiting_, seconds, online);
    }
    void match(bool dropIn, bool lesson) {
        note(lesson ? "lesson" : "match");
        empty();
        waiting_->close();
        for (auto& p : world_->people) p.ready = false;
        inMatch_ = true;
        if (lesson) { world_->rules = {}; world_->theme = Theme::Classic; }
        static const char* const names[5] = {"Classic", "Rayman", "Rabbids", "ustdance", "Winter"};
        const int n = std::clamp((int)world_->theme, 0, 4);
        ahead({"GameUI", "Common1", "HUDResources", "Board_Arrow", "Classic_", n == 3 ? "JustDance" : "", names[n]});
        loading_ = std::make_unique<Loading>(*world_, true, [this, dropIn, lesson] { to([this, dropIn, lesson] { match_ = std::make_unique<Match>(*world_, *waiting_, dropIn, lesson); }); });
    }
    void backFrom(const std::string& id) {
        note("the match is over");
        empty();
        inMatch_ = false;
        loading_ = std::make_unique<Loading>(*world_, false, [this, id] {
            world_->awaited = world_->isHost() ? world_->tell(EnterTitle, "MobileEnterTitleScreen", Pad::None, {}) : -1;
            world_->toMenu(id);
        });
    }

    // The end of the connection that nobody here wanted.
    void lost() {
        const bool sorry = !front_ && !world_->leaving;
        if (front_) { front_->closed(); return; }
        to([this, sorry] {
            title(false);
            if (sorry) kit_->question("UI_MOBILE_CONNECT_ERROR_DISCONNECTED", "UI_MOBILE_CONNECT_ERROR_DISCONTEXT", "UI_OPTION_OK", "", nullptr);
        });
    }

    // For those who come while the others play; and for one whom the first player has sent away.
    void dropGame() {
        if (kicked_) {
            kicked_ = false;
            popup(kit_->question("UI_MAIN_MENU_POPUP_KICK_PLAYER_TITLE", "UI_MAIN_MENU_POPUP_KICK_PLAYER_CONTENT", "UI_OPTION_OK", "", [this] { popup_ = nullptr; if (world_->isHost()) world_->say(Pad::A); dropGame(); }));
        } else if (inMatch_ && !world_->isHost())
            popup(kit_->question("UI_MOBILE_JOIN_THE_GAME_TITLE", "UI_MOBILE_JOIN_THE_GAME_CONTENT", "UI_OPTION_YES", "UI_OPTION_NO", [this] { popup_ = nullptr; if (inMatch_) to([this] { match(true, false); }); }, [this] { popup_ = nullptr; }));
    }
    void popup(Layer& l) { if (popup_) kit_->close(popup_); popup_ = &l; }

    // A question of the console.
    void question(const Data& d) {
        const auto code = [](const std::string& way, int usual) {
            if (way == "RetryTRCMsg") return 2;
            if (way == "CommonConfirm" || way == "PlayTutorial" || way == "ConfirmDisconnectPlayersToOnline" || way == "ConfirmGoToUbiClub") return 1;
            if (way == "CommonCancel" || way == "TeaserBack" || way == "NoPlayTutorial") return 0;
            return usual;
        };
        const std::string yes = d["ConfirmBtn"].asText(), no = d["CancelBtn"].asText(), ways[2] = {d["ConfirmBtnCallBack"].asText(), d["CancelBtnCallBack"].asText()};
        const bool custom = d["IsCustomPopup"].asBool();
        const auto answer = [this, custom, ways, code](int which) {
            popup_ = nullptr;
            const int n = code(ways[which], which ? 0 : 1);
            world_->tell(PopupAnswer, "PL_MessageConsolePopupRespones", Pad::None, [&](Data& m) { m.add("PlayerSelection", n).add("IsCustomPopup", custom); });
            if (ways[which] == "PlayTutorial") world_->toTutorial();
            if (ways[which] == "ConfirmGoToUbiClub" && menu_) menu_->frame->tv(Tv::NormalWithController);
        };
        if (yes.empty()) popup(kit_->question(d["Title"].asText(), d["Content"].asText(), no, "", [answer] { answer(1); }));
        else popup(kit_->question(d["Title"].asText(), d["Content"].asText(), yes, no, [answer] { answer(0); }, [answer] { answer(1); }));
    }

    void heard(int id, const Data& d) {
        World& w = *world_;
        w.heard(id, d);
        if (front_) front_->heard(id, d);
        else if (match_) match_->heard(id, d);
        else if (room_) room_->heard(id, d);
        else if (menu_) menu_->heard(id, d);
        waiting_->refresh();
        const bool plays = match_ || loading_;
        switch (id) {
            case Popup: question(d); break;
            case BackToMenu: if (plays) to([this, n = d.asText()] { backFrom(n); }); else w.toMenu(d.asText()); break;
            case BackToTitle: if (plays) to([this] { backFrom(""); }); break;
            case SelfJoinsLobby:
                if (plays) break;
                if (w.isHost()) { if (!room_) w.toRoom(-1); break; }
                if (!d["IsHostInLocalLobby"].asBool() || room_) break;
                if (menu_) { w.awaited = w.say(Pad::None); Person* me = w.person(w.link.self); w.link.send(MyReady, me && me->ready); }
                w.toRoom(front_ ? d["CountDownTimer"].asInt(-1) : -1);
                break;
            case AcceptDropIn:
                w.rules.read(d["data"]);
                w.online = d["OnlineMode"].asInt(4);
                w.room(d["PlayersInLocalLobby"]);
                if (!w.rules.tip.empty()) w.tip = w.rules.tip;
                if (w.rules.theme >= 0 && w.rules.theme < 5) w.theme = (Theme)w.rules.theme;
                break;
            case JoinOnline:
                if (d["currentTheme"].asInt(-1) >= 0 && d["currentTheme"].asInt() < 5) w.theme = (Theme)d["currentTheme"].asInt();
                w.online = d["OnlineMode"].asInt(w.online);
                w.rules.themeCards = d["currentThemeCardIdx"].asInt(w.rules.themeCards);
                w.room(d["PlayersInLobby"]);
                if (d["isDropIn"].asBool()) { if (!match_) to([this] { match(true, false); }); }
                else if (!room_ || !plays) to([this, copy = d] { room(-1, &copy); });
                break;
            case PlayTogether: w.toMenu("multiplayer"); break;
            case InMatch: inMatch_ = d["IsInMatch"].asBool(); w.online = d["OnlineMode"].asInt(4); if (menu_) { if (popup_) kit_->close(popup_); popup_ = nullptr; dropGame(); } break;
            case Kick: kicked_ = true; w.link.send(MyOption, Data::object("UNOPlayLink.BothSideGameOptionHandle").add("Handle", Data::choice("UNOPlayLink.GameOptionHandle", 4))); break;
            case StorePaid: if (popup_) kit_->close(popup_); popup_ = nullptr; break;
            case HostTutorial: waiting_->title("UI_MOBILE_CREDITS_LOOK_AT_TV_TIP"); break;
            case TutorialEnd: waiting_->title("UI_MOBILE_MAINMENU_WAITING_HOST"); break;
            case Session: {
                const int s = d["status"].asInt();
                if (s == 2 || s == 4) { waiting_->open(); waiting_->title(s == 2 ? "ERROMSG_ONLINE_CONNECT_MOBILE_FIRST" : "ERROMSG_ONLINE_CONNECT_MOBILE_2V2"); break; }
                if (s == 3) waiting_->close();
                waiting_->title("UI_MOBILE_MAINMENU_WAITING_HOST");
                break;
            }
            case HostId: if (w.isHost()) waiting_->close(); break;
            case Tips: if (loading_) loading_->hint(); break;
            default: break;
        }
    }

    void help() {
        const bool deck = system_.device == "Steam Deck", nin = system_.nintendo;
        const char *a = nin || deck ? "A" : "X", *b = nin || deck ? "B" : "O", *extra = nin ? "X" : deck ? "Y" : "\xE2\x96\xA1";
        const char *menu = deck ? "MENU" : nin ? "+" : "START", *view = deck ? "VIEW" : nin ? "-" : "SELECT";
        std::vector<std::pair<std::string, std::string>> rows;
        const auto row = [&](const char* k, const char* pl, const char* en) { rows.push_back({k, polish_ ? pl : en}); };
        if (loading_ && !match_) return;
        row(a, "wybór", "select");
        if (front_) { if (front_->asksAddress()) { row(view, "adres PS4", "PS4 address"); row(b, "koniec", "quit"); } else row(b, "powrót", "back"); }
        else if (match_ && match_->plays()) { row(extra, "podpowiedź", "hint"); row("L", "UNO!", "UNO!"); row("R", "dobierz", "draw"); row(menu, "pauza", "pause"); }
        else if (menu_ && menu_->frame->has(Frame::DefaultSetting)) { row(extra, "domyślne", "default"); row(b, "powrót", "back"); }
        else row(b, "powrót", "back");
        // In one line below, small: the picture takes the whole screen.
        const float size = (float)system_.height * 0.024f;
        float x = (float)system_.width, all = 0;
        for (auto& r : rows) all += painter_.measure(space_.fonts[0], size, r.first).x + painter_.measure(space_.fonts[0], size, r.second).x + size * 1.5f;
        x = (x - all) / 2;
        const float y = (float)system_.height - size * 1.45f;
        for (auto& r : rows) for (int part = 0; part < 2; ++part) {
            const std::string& s = part ? r.second : r.first;
            painter_.text(space_.fonts[0], size, s, {}, {x + size * 0.07f, y + size * 0.07f, 9999, size * 2}, 0xC0000000, Align::Left, false);
            painter_.text(space_.fonts[0], size, s, {}, {x, y, 9999, size * 2}, part ? 0xFFD0D0D0 : 0xFFFFFFFF, Align::Left, false);
            x += painter_.measure(space_.fonts[0], size, s).x + size * (part ? 1.1f : 0.4f);
        }
    }

    System system_;
    Painter painter_;
    Space space_;
    Json text_, english_;
    std::unique_ptr<kip::IUdp> search_;
    Finder finder_;
    std::unique_ptr<ITcp> tcp_;
    Link link_;
    Settings settings_;
    std::string id_;
    std::unique_ptr<Kit> kit_;
    std::unique_ptr<World> world_;
    std::unique_ptr<Waiting> waiting_;
    std::unique_ptr<Front> front_;
    std::unique_ptr<Menu> menu_;
    std::unique_ptr<Room> room_;
    std::unique_ptr<Loading> loading_;
    std::unique_ptr<Match> match_;
    Layer* popup_ = nullptr;
    std::function<void()> wish_;
    std::vector<std::pair<std::string, std::string>> pictures_;    // name and file
    std::vector<std::string> ahead_;
    FILE* log_ = nullptr;
    int lines_ = 0;
    double time_ = -1, netTime_ = -1, clock_ = 0, net_ = 0;
    bool polish_ = false, asked_ = false, quit_ = false, linked_ = false, inMatch_ = false, kicked_ = false, stick_[4] = {};
    TextRequest request_;
    std::function<void(const std::string&, bool)> answer_;
};

} // namespace uno

namespace playlink {

std::unique_ptr<Program> createProgram(const Machine& m) { return std::make_unique<uno::App>(m); }

std::vector<std::pair<std::string, std::string>> soundFiles(const System& s) {
    std::vector<std::pair<std::string, std::string>> all;
    std::vector<std::string> names{"ui_choose_card", "ui_common_cancel", "ui_common_confirm", "ui_common_nagetive_card", "ui_common_popout", "ui_common_tab"};
    for (int i = 4; i < 20; ++i) names.push_back("avatar_" + std::to_string(i));
    for (int i = 1; i < 5; ++i) names.push_back("sfx_active_player_turn_able_play0" + std::to_string(i));
    for (auto& n : names) all.push_back({n, s.data + "snd/" + n + ".ogg"});
    return all;
}

std::vector<std::string> languages(const System& s) {
    std::vector<std::string> all;
    for (const char* l : uno::kLanguages) if (uno::there(s.data + "text/" + (std::string(l) == "zh-hant" ? "zt" : l) + ".json")) all.push_back(l);
    return all;
}

} // namespace playlink
