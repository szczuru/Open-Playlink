#include "room.hpp"

#include <algorithm>
#include <cmath>

namespace uno {

static V3 along(float degrees) { const float a = degrees / 57.29578f; return {std::sin(a), std::cos(a), 0}; }

Room::Room(World& w, Waiting& waiting, int seconds, const Data* online) : w_(w), waiting_(waiting), l_(&w.kit.open()), online_(online != nullptr) {
    Kit& k = w.kit;
    Node& r = l_->root;
    l_->camera = &r.add(k.space.tree("lobby/Main Camera"));
    r.add(k.space.tree("lobby/MenuBgLayer"));
    Node& desk = r.add(k.space.tree("lobby/Desktop"));
    desk.at("LookUpToTV").show(false);
    Node& deck = desk.kid("CardDeck");
    const auto& looks = k.space.data("tables")["decks"].items();
    if (looks.size() > 1) { const size_t t = (size_t)w.theme; if (t < looks[0].items().size()) { deck.mesh = looks[0].items()[t].asInt(); deck.materials = {looks[1].items()[t].asInt()}; } }
    l_->time.run(1, [&deck](float t) { deck.p = mix(V3{4.68f, -2.71f, -1.58f}, V3{6.26f, -4.47f, -3.03f}, t); });
    count_ = &desk.kid("CountDownPrefab");
    count_->show(false);
    Node& places = r.add(k.space.tree("lobby/SpawnManager"));
    places.at("PositionPlaceHolder").show(false);
    places.at("EnterName").show(false);
    const Node& s = places.at("PositionPlaceHolder/MenuItemStart");
    start_ = {s.p, s.q, s.s.x};
    holder_ = &r.empty("Seats");
    if (k.slim) holder_->p.y += 0.2f;
    r.add(k.space.tree("lobby/HouseRuleBoxContainer"));
    r.add(k.space.tree("lobby/LoadingMask"));
    line_ = std::make_unique<Headline>(k, *l_, desk.at("MenuDesManagerObj"), 0.005f);
    line_->one("UI_ONLINE_MENU_LOBBY_TITLE");
    frame_ = std::make_unique<Frame>(w);
    frame_->backText("UI_MAIN_MENU_TIP_BACK");
    frame_->onBack = [this] { back(); };
    frame_->onButton = [this](Frame::Kind b) { press(b); };
    rules();
    seats(online);
    if (w.isHost()) { frame_->wait(Frame::Corner, w.awaited); w.awaited = -1; }
    deal();
    if (seconds >= 0) count(seconds); else if (!w.isHost()) waiting_.open();
}

Room::~Room() {
    line_ = nullptr;
    frame_ = nullptr;
    w_.kit.close(l_);
}

void Room::rules() {
    static const struct { const char *box, *picture; int rule; } all[6] = {{"SevenZero", "sevenZero", 1}, {"Stacking", "stacking", 0}, {"JumpIn", "jumpIn", 2}, {"ForcePlay", "forcePlay", 3}, {"FreeDraw4", "freeWildDraw4", 4}, {"DrawToMatch", "drawToMatch", 5}};
    for (auto& r : all) { Node& n = l_->root.at("HouseRuleBox").kid(r.box); n.at(r.picture).colour.a = w_.rules.on[r.rule] ? 1 : 0.3f; n.at("Label").show(false); }
}

// Who sits where: the first player, then the others as they came; with two teams as the console says.
void Room::seats(const Data* d) {
    std::vector<Seat> all;
    if (d) {
        const Data& o = *d;
        created_ = o["isCreate"].asBool();
        open_ = o["isPublic"].asBool();
        wide_ = o["MatchMode"].asInt() != 0;
        for (size_t i = 0; i < o["playerName"].items.size(); ++i) {
            const auto at = [&](const char* n, int usual) { const auto v = o[n].ints(); return i < v.size() ? v[i] : usual; };
            Seat s;
            s.taken = true;
            s.name = o["playerName"].items[i].asText();
            s.host = at("isHost", 0) != 0;
            s.ready = at("isReady", 0) != 0 || s.host;
            s.self = at("isSelf", 0) != 0;
            s.uid = at("playlinkUid", -1);
            all.push_back(s);
        }
        // Seats that the console keeps free.
        std::vector<int> free = o["EmptyLobbyItem"].ints();
        std::sort(free.begin(), free.end());
        for (int f : free) if (f >= 0 && f <= (int)all.size()) all.insert(all.begin() + f, Seat());
    } else {
        wide_ = w_.rules.pairs;
        for (auto& m : w_.members) {
            Seat s;
            s.taken = true;
            s.uid = m.uid;
            s.host = m.host;
            s.self = m.uid == w_.link.self;
            s.name = w_.nameOf(m.uid).empty() ? m.name : w_.nameOf(m.uid);
            const Person* p = w_.person(m.uid);
            s.ready = m.host || (p && p->ready);
            all.push_back(s);
        }
    }
    all.resize(4);
    mine_ = 0;
    for (int i = 0; i < 4; ++i) {
        const Seat before = seat_[i];
        seat_[i] = all[(size_t)i];
        if (seat_[i].self) mine_ = i;
        if (!dealt_) continue;
        if (before.taken && !seat_[i].taken) leaves(i);
        else if (seat_[i].taken) stand(i, !before.taken);
    }
}

Room::Place Room::usual(int i) const {
    const float d = i - 1.5f;
    Place o;
    o.p = V3{0, -25, 0} + along(d * 4.5f) * 25;
    o.p.z = 0.06f * (3 - i);
    o.q = Quat::euler(0, 0, -d * 4.5f);
    o.s = 0.8f;
    return o;
}
Room::Place Room::chosen(int i) const {
    Place o = usual(i);
    const float d = i - 1.5f;
    if (i == mine_) { const float z = -0.1f; o.p = V3{0, -25, 0} + along(d * 4.5f) * 25.25f; o.p.z = z; o.s = 0.856f; }
    else if (std::abs(i - mine_) == 1) { const float z = o.p.z; o.p = V3{0, -25, 0} + along(d * 4.5f + (i < mine_ ? -1 : 1) * 0.3f * 4.5f) * 25; o.p.z = z; }
    return o;
}

static void put(Node& n, const V3& p, const Quat& q, float s) { n.p = p; n.q = q; n.s = {s, s, s}; }

void Room::deal() {
    Kit& k = w_.kit;
    for (int i = 0; i < 4; ++i) {
        Node& n = holder_->add(k.space.tree(online_ ? "item/Lobby_Item_Template_New" : "item/LocalLobby_Item_Template_New"));
        items_[i] = &n;
        put(n, start_.p, start_.q, start_.s);
        n.at("Lobby_Item_InfoPanel").show(false);
        n.at("Particle_CardGlow_Star").show(false);
        n.at("Click_Indicator").show(false);
        n.at("Lobby_Item_Status/State").say("");
        n.show(false);
        n.kid("Lobby_Item").trigger(seat_[i].taken ? "public_initial" : "public_initial_noone");
        const Place to = usual(i);
        l_->time.run(0.3f, [this, &n, to](float t) { n.show(); t = ease::soft(t); put(n, mix(start_.p, to.p, t), mix(start_.q, to.q, t), start_.s + (to.s - start_.s) * t); }, [this, i] {
            items_[i]->at("Lobby_Icon_Ready").show(false);
            Node& s = items_[i]->add(w_.kit.space.tree("theme/common/gfx/card_shadow"));
            s.p = {0.05f, 0.1f, 0.03f};
            s.q = {};
            s.s = {1.23f, 1.23f, 1};
            shadow_[i] = &s;
            if (seat_[i].taken) stand(i, false); else items_[i]->kid("Lobby_Item").trigger("public_empty");
            if (i == 3) { dealt_ = true; settle(); buttons(); }
        }, 0.3f * i + 0.01f);
    }
}

void Room::settle() {
    for (int i = 0; i < 4; ++i) {
        Node& n = *items_[i];
        const Place a{n.p, n.q, n.s.x}, b = chosen(i);
        l_->time.run(0.5f, [&n, a, b](float t) { t = ease::out(t); put(n, mix(a.p, b.p, t), mix(a.q, b.q, t), a.s + (b.s - a.s) * t); });
        if (shadow_[i]) shadow_[i]->show(i != mine_);
    }
    const Quat from = holder_->q, to = Quat::euler(0, (mine_ - 1.5f) * 5, 0);
    l_->time.run(0.5f, [this, from, to](float t) { holder_->q = mix(from, to, ease::out(t)); });
}

void Room::stand(int i, bool comes) {
    Node& n = *items_[i];
    const Seat& s = seat_[i];
    n.at("Lobby_Item_InfoPanel").show();
    n.at("PlayerInfo/Name").say(s.name);
    showFace(w_, n.at("Portrait/HUD"), s.uid);
    if (s.uid < 0) n.at("AI_Portrait").picture = "HUDResources/AI_ICON04";
    n.at("Type").say(s.host ? w_.kit.words("UI_ONLINE_MENU_LOBBY_TIP_HOST") : "");
    n.at("TeamFlag").show(wide_);
    n.at("TeamFlag").picture = i < 2 ? "HUDResources/Flag_B_In-game" : "HUDResources/Flag_Y_In-game";
    n.at("ReadyIconBg").show(s.ready && !s.host);           // the big "Ready!" is for the private rooms of the console
    if (comes) n.kid("Lobby_Item").trigger(wide_ && i >= 2 && !online_ ? "public_join_02" : "public_join");
}

void Room::leaves(int i) {
    Node& n = *items_[i];
    n.at("Lobby_Item_InfoPanel").show(false);
    n.kid("Lobby_Item").trigger(wide_ && i >= 2 && !online_ ? "public_quit_02" : "public_quit");
}

void Room::buttons() {
    if (!w_.isHost() || counting_) { frame_->buttons({}); return; }
    const Frame::Kind go = w_.canStart ? Frame::StartGame : Frame::NoReady;
    if (online_) {
        std::vector<std::pair<Frame::Kind, std::string>> all;
        if (created_ && !open_) all.push_back({Frame::Invite, "UI_ONLINE_MENU_LOBBY_BUTTON_INVITE_FRIEND"});
        int people = 0;
        for (auto& s : seat_) people += s.taken;
        if (created_ && people > 1) all.push_back({go, "UI_ONLINE_MENU_LOBBY_BUTTON_START_MATCH"});
        Node& lock = l_->root.at("UnlockContent/MainMenuCommonBtn");
        lock.show(created_ && !open_);
        l_->root.at("UnlockContent/PrivateBG").show(created_ && !open_);
        l_->root.at("UnlockContent/PublicBG").show(open_);
        lock.at("RollLabel").show(false);
        lock.tap = [this] { w_.kit.play("ui_common_tab"); w_.say(Pad::Y); open_ = true; buttons(); };
        frame_->buttons(all);
    } else frame_->buttons({{Frame::Customization, "UI_BUTTON_CUSTOMIZED"}, {go, "UI_ONLINE_MENU_LOBBY_BUTTON_START_MATCH"}});
    frame_->back(true);
    frame_->done();
}

void Room::press(Frame::Kind k) {
    if (counting_) return;
    if (k == Frame::Invite) w_.say(Pad::X);
    if (k == Frame::NoReady) frame_->toast();
    if (k == Frame::StartGame) { frame_->wait(Frame::Corner, w_.say(Pad::A)); frame_->back(false); }
}

void Room::back() {
    if (counting_ || frame_->busy() || !w_.isHost()) return;
    const std::string to = online_ ? wide_ ? "2v2_classicaction_multi" : "classicaction_multi" : "playuno";
    const auto go = [this, to] { w_.awaited = w_.say(Pad::B); if (w_.toMenu) w_.toMenu(to); };
    if (online_) w_.kit.question("", "ERRORMSG_ONLINE_ALL_LEAVELOBBY", "UI_OPTION_OK", "UI_OPTION_CANCEL", go); else go();
}

void Room::count(int seconds) {
    if (counting_) return;
    counting_ = true;
    waiting_.close();
    frame_->buttons({});
    frame_->back(false);
    frame_->force(false);
    frame_->tv(Tv::Normal);
    for (int i = 0; i < seconds; ++i) l_->time.after((float)i + 0.01f, [this, seconds, i] {
        // Above the picture of the TV.
        count_->show(false);
        w_.kit.toast(w_.kit.words("UI_ONLINE_MENU_LOBBY_MESSAGE_STARTING") + " " + std::to_string(seconds - i), 0.55f);
    });
    if (!online_) l_->time.after((float)seconds + 0.01f, [this] { if (w_.toMatch) w_.toMatch(); });
}

void Room::heard(int id, const Data& d) {
    frame_->heard(id, d);
    if (id == SelfJoinsLobby || id == OtherJoinsLobby) { if (!online_) seats(nullptr); buttons(); }
    if (id == LeavesLobby || id == LeavesOnline) {
        const Data& p = d["LeavePlayer"];
        if (p["PlayerId"].asInt(-1) == w_.host && !p["IsRemote"].asBool()) { if (w_.toMenu) w_.toMenu("mainmenu"); return; }
        if (!online_) seats(nullptr);
        else for (int i = 0; i < 4; ++i) if (seat_[i].taken && seat_[i].uid == p["PlayerId"].asInt(-1)) { seat_[i] = Seat(); if (dealt_) leaves(i); }
        buttons();
    }
    if (online_ && (id == UpdateOnline || id == JoinOnline)) { seats(&d); buttons(); }
    if (online_ && id == UnlockOnline) { open_ = true; buttons(); }
    if (online_ && id == OnlineCountdown) count(5);
    if (online_ && id == OnlineCountdownStop && counting_) { l_->time.clear(); counting_ = false; frame_->tv(Tv::None); buttons(); if (!w_.isHost()) waiting_.open(); }
    if (online_ && id == StartOnline && w_.toMatch) { w_.toMatch(); return; }
    if (id == SetupData) rules();
    if (id == PlayerAbout && !online_) seats(nullptr);
    if (id == Ready) { for (int i = 0; i < 4; ++i) if (seat_[i].taken && seat_[i].uid == d["PlayerUid"].asInt(-2)) { seat_[i].ready = d["ReadyStatus"].asBool(); if (dealt_) stand(i, false); } frame_->toastOff(); if (dealt_) buttons(); }
    if (id == HostId && !counting_) { if (w_.isHost()) { waiting_.close(); buttons(); } else waiting_.open(); }
    // Another way to begin: the one with the pad of the console did it.
    if (id == LobbyOperation && !online_ && !counting_) count(5);
}

// --- loading

Loading::Loading(World& w, bool match, std::function<void()> then) : w_(w), l_(&w.kit.open("loading/LoadingScene", true)) {
    Kit& k = w.kit;
    Node& r = l_->root;
    l_->camera = &r.at("Camera");
    deck_ = &r.at("Loading_Cardeck");
    static const char* const names[5] = {"Classic", "Rayman", "Rabbids", "JustDance", "Classic"};
    deck_->picture = std::string("t_Loading_Cardeck_") + names[(int)w.theme % 5];
    Node& info = r.at("MatchInfomation");
    const V3 at = info.p;
    const Quat q = info.q;
    info.alpha = 0;
    if (match) {
        l_->time.run(1, [&info, at, q](float t) { t = ease::out(t); info.alpha = t; info.p = at + V3{0, 0, -120 * (1 - t)}; info.q = mix(Quat::euler(0, 0, 0), q, t); }, nullptr, 0.2f);
        Node& grid = r.at("MatchInfomationAdaptationNode/Grid");
        grid.clear();
        int n = 0;
        const auto row = [&](const std::string& key, const std::string& value) {
            Node& i = grid.add(k.space.tree("loading/item"));
            i.p = {0, -63.f * n++, 0};
            i.at("label_key").say(k.words(key));
            i.at("label_value").say(k.words(value));
        };
        const Rules& x = w.rules;
        row("UI_MATCHSETUP_MENU_TIP_PLAY_MODE", x.pairs ? "UI_MATCHSETUP_MENU_TIP_2V2" : "UI_MATCHSETUP_MENU_TIP_CLASSIC");
        for (int i = 0; i < 6; ++i) if (x.on[i]) row("UI_MATCHSETUP_MENU_OPTION_0" + std::to_string(i + 1) + "_TITLE", "UI_HELPOPTIONS_03_OPTIONC_CHOICEA");
        if (x.score != 500) row("UI_MATCHSETUP_MENU_OPTION_07_TITLE", x.score ? std::to_string(x.score) : "UI_MATCHSETUP_MENU_TIP_ONE_ROUND");
    }
    hint();
    l_->tick = [this](float dt) { turned_ += dt * 80; deck_->q = Quat::euler(0, turned_, 0) * Quat{0, -0.70711f, -0.70711f, 0}; };
    if (match) { l_->time.after(5, std::move(then)); return; }
    l_->time.run(0.5f, [this](float t) { l_->alpha = 1 - t; }, std::move(then), 2.2f);
}

Loading::~Loading() { w_.kit.close(l_); }

void Loading::hint() {
    if (w_.tip.empty()) {                                   // one by chance, as in the original
        static const struct { const char* name; int count; } all[6] = {{"Hints_Wild_", 1}, {"Hints_WildDrawFour_", 4}, {"Hints_General_", 7}, {"Hints_Classic_", 11}, {"Hints_Theme_", 6}, {"Hints_Fun_", 4}};
        int n = (int)(w_.link.now() * 7919) % 33;
        for (auto& h : all) { if (n < h.count) { char b[40]; snprintf(b, sizeof b, "%s%02d", h.name, n + 1); w_.tip = b; break; } n -= h.count; }
    }
    l_->root.at("label_tip_content").say(w_.kit.words(w_.tip));
    l_->root.at("video_warning_icon").show(w_.tip == "UI_SPLASH_WARNING_NCSA01");
    w_.tip.clear();
}

} // namespace uno
