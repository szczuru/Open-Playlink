#include "world.hpp"

#include <algorithm>
#include <cmath>

namespace uno {

void Rules::read(const Data& d) {
    pairs = d["IsCollaborate"].asBool();
    jumpInLocked = d["IsJumpInLock"].asBool();
    hints = d["IsCanShowCardHint"].asBool(true);
    score = d["CurrentScoreLimitData"].asInt();
    static const char* const names[6] = {"CurrentStackingData", "CurrentSevenZeroData", "CurrentJumpInData", "CurrentForcePlayData", "CurrentWildDraw4Data", "CurrentDraw2MatchData"};
    for (int i = 0; i < 6; ++i) on[i] = d[names[i]].asInt();
    if (!d["CurrentSelectHouseRuleIndex"].empty()) picked = d["CurrentSelectHouseRuleIndex"].asInt(-1);
    theme = d[d["CurrentSelectedTheme"].empty() ? "CurrentTheme" : "CurrentSelectedTheme"].asInt();
    themeCards = d["CurrentThemeCardIdx"].asInt();
    if (!d["currentTipName"].asText().empty()) tip = d["currentTipName"].asText();
}

void World::forget() {
    host = -1;
    waitsForHost = canStart = hotspot = suspended = suspendedBySystem = leaving = false;
    for (int i = 0; i < 4; ++i) { people[i] = Person(); people[i].uid = people[i].picture = i; people[i].name = "Player" + std::to_string(i); }
    members.clear();
    hostName = hostPlatform = tip = "";
    online = 4;
    link.self = -1;
}

void World::met(const Data& d) {
    Person* p = person(d["Uid"].asInt(-1));
    if (!p) return;
    p->platform = d["PlatformId"].asText();
    p->name = d["ActualName"].asText();
    p->name.erase(std::remove(p->name.begin(), p->name.end(), '\n'), p->name.end());
    p->online = d["ActualNameOnline"].asText();
    if (!d["PlaylinkTexturePrefix"].asText().empty()) p->prefix = d["PlaylinkTexturePrefix"].asText();
    p->picture = std::max(0, d["PlaylinkTextureIndex"].asInt());
}

void World::room(const Data& list) {
    members.clear();
    for (const Data& p : list.items) members.push_back({p["PlayerId"].asInt(-1), p["IsHost"].asBool(), p["IsRemote"].asBool(), p["PlayerDisplayName"].asText()});
}

void World::heard(int id, const Data& d) {
    switch (id) {
        case SelfId: link.self = d["PlayerUid"].asInt(-1); hotspot = d["IsOpenHotspot"].asBool(); break;
        case LoggedIn:
            host = d["HostPlayerUid"].asInt(-1);
            hostName = d["HostPlayerName"].asText();
            hostPlatform = d["PlatformId"].asText();
            options.language = d["Language"].asInt(-1);
            options.languages.clear();
            for (auto& l : d["AllLocalizationLanguages"].pairs()) options.languages.push_back({l.first.asInt(), l.second.asText()});
            for (const Data& p : d["PlayerInfos"].items) met(p);
            break;
        case PlayerAbout: met(d); break;
        case HostId: host = d.asInt(-1); break;
        case InLobby: waitsForHost = d.asBool(); break;
        case Ready:
            if (Person* p = person(d["PlayerUid"].asInt(-1))) p->ready = d["ReadyStatus"].asBool();
            canStart = d["HostCanStartMatch"].asBool();
            break;
        case ThemeData: {
            for (auto& t : d["ConsoleThemeCardsData"].pairs()) { const int i = t.first.asInt(-1); if (i >= 0 && i < 5) active[i] = t.second.asInt(); }
            for (auto& t : d["ThemeBoughtState"].pairs()) { const int i = t.first.asInt(-1); if (i >= 0 && i < 5) bought[i] = t.second.asInt(); }
            break;
        }
        case StorePaid: { const int i = d.asInt(-1); if (i >= 0 && i < 5) bought[i] = 1; break; }
        case SetupData: rules.read(d); break;
        case OptionData:
            if (!d["AllLocalizationLanguages"].empty()) { options.languages.clear(); for (auto& l : d["AllLocalizationLanguages"].pairs()) options.languages.push_back({l.first.asInt(), l.second.asText()}); }
            options.language = d["CurrentLanguageValue"].asInt(-1);
            options.music = d["CurretnMusicValue"].asFloat(-1);
            options.sound = d["CurrentSoundValue"].asFloat(-1);
            options.voice = d["CurrentUNOVoiceValue"].asInt(-1);
            options.hint = d["CurrentUNOCardHintValue"].asInt(-1);
            break;
        case Tips: tip = d.asText(); break;
        case ThemeShown: if (d.asInt(-1) >= 0 && d.asInt() < 5) theme = (Theme)d.asInt(); break;
        case Online: online = d.asInt(4); break;
        case Hotspot: hotspot = d.asBool(); break;
        case SelfJoinsLobby: rules.read(d); room(d["PlayersInLocalLobby"]); online = 4; break;
        case OtherJoinsLobby: case LeavesLobby: if (!d["PlayersInLocalLobby"].empty()) room(d["PlayersInLocalLobby"]); break;
        default: break;
    }
}

// --- the headline

void Headline::swap(const char* tree, std::vector<std::pair<std::string, std::string>> texts, float interval) {
    const int turn = ++turn_;
    std::vector<Node*> old;
    for (auto& k : place_.kids) old.push_back(k.get());
    if (old.empty()) interval = 0;
    for (Node* n : old) { const float a = n->alpha; layer_.time.run(interval, [this, turn, n, a](float t) { if (turn == turn_) n->alpha = a * (1 - t); }); }
    layer_.time.after(interval, [this, turn, tree, texts] {
        if (turn != turn_) return;
        place_.clear();
        if (texts.empty()) return;
        Node& n = place_.add(kit_.space.tree(tree));
        n.p = {};
        n.s = {size_, size_, size_};
        n.panelDepth = 1;
        for (auto& t : texts) n.at(t.first).say(kit_.words(t.second));
        n.at("Bg").colour = colour_;
        n.alpha = 0;
        layer_.time.run(0.25f, [this, turn, &n](float t) { if (turn == turn_) n.alpha = t; });
    });
}
void Headline::one(const std::string& text, float interval) {
    last_ = text;
    if (text.empty()) swap("", {}, interval); else swap("prefabs/ui/mainmenu/menudespanel", {{"Text", text}}, interval);
}
void Headline::two(const std::string& a, const std::string& b, float interval) { last_ = b; swap("prefabs/ui/mainmenu/menudespanellv2", {{"lv1Text", a}, {"lv2Text", b}}, interval); }
void Headline::paint(Theme t) {
    colour_ = t == Theme::Rabbids ? Colour{0.58f, 0.64f, 0.85f} : Colour{0.69f, 0.22f, 0.22f};
    if (!place_.kids.empty()) place_.kids[0]->at("Bg").colour = colour_;
}

// --- lists

bool Scroller::finger(Kit& k, Phase p, float x, float y) {
    if (!content) return false;
    const float unit = 1080 / k.space.window().h, at = across ? x * unit : -y * unit;
    if (p == Phase::Down) { held = true; last = at; way = speed = 0; return false; }
    if (!held) return false;
    const float d = at - last;
    last = at;
    way += std::fabs(d);
    if (p == Phase::Up) { held = false; return way > 24; }
    if (way > 24) { float& v = across ? content->p.x : content->p.y; v = std::clamp(v + d, least, most); speed = speed * 0.6f + d * 60 * 0.4f; }
    return way > 24;
}
void Scroller::tick(float dt) {
    if (!content || held || std::fabs(speed) < 5) return;
    float& v = across ? content->p.x : content->p.y;
    v = std::clamp(v + speed * dt, least, most);
    speed *= std::pow(0.02f, dt);
}
void Scroller::show(float place) { if (content) { (across ? content->p.x : content->p.y) = std::clamp(place, least, most); speed = 0; } }

// --- name and picture

static std::string cut(Kit& k, std::string s) {             // as long as the original lets it be
    while (!s.empty() && !k.space.fonts.empty() && k.painter.measure(k.space.fonts[0], 54, s).x > 500) {
        do s.pop_back(); while (!s.empty() && (s.back() & 0xC0) == 0x80);
        if (!s.empty() && (uint8_t)s.back() >= 0xC0) s.pop_back();
    }
    return s;
}

Layer& openPlayer(World& w, std::function<void(bool)> then, bool mayRefuse) {
    Kit& k = w.kit;
    Layer& l = k.open("prefabs/ui/playerinfo/chooseavachangenamepopup", true);
    Node& r = l.root;
    r.at("NoticeBtn").show(false);                          // about the rules for texts on the servers of the game
    r.at("DoneButtonInFocrceModify").show(!mayRefuse);
    r.at("DoneButton").show(mayRefuse);
    r.at("CloseButton").show(mayRefuse);
    r.at("ScrollBar").show(false);
    r.at("InputField/Mask").show(false);
    auto name = std::make_shared<std::string>(w.settings.name);
    auto avatar = std::make_shared<int>(w.avatar());
    Node& label = r.at("InputField/Label");
    const auto named = [&label, name] { if (name->empty()) label.word("UI_MOBILE_MENU_ENTERNAME"); else label.say(*name); };
    named();
    Node& content = r.at("ChangeAvatar/Content");
    content.clear();
    Node& big = r.at("ChoosedAvatar");
    std::vector<Node*> items;
    for (int i = 0; i < 20; ++i) {
        Node& n = content.add(k.space.tree("prefabs/ui/playerinfo/chooseavataritem"));
        n.p = {i * 210.f, 0, 0};
        n.at("Normal").picture = "HUDResources/playlink_icon_" + std::to_string(i);
        items.push_back(&n);
    }
    const auto mark = [items, avatar, &big] {
        for (int i = 0; i < 20; ++i) { items[i]->at("Selected").show(i == *avatar); items[i]->at("Tick").show(i == *avatar); }
        big.picture = "HUDResources/playlink_icon_" + std::to_string(*avatar);
    };
    mark();
    for (int i = 0; i < 20; ++i) items[i]->tap = [&k, avatar, mark, i] {
        *avatar = i;
        mark();
        k.play("ui_common_tab");
        if (i >= 4) k.play(("avatar_" + std::to_string(i)).c_str());
    };
    auto scroll = std::make_shared<Scroller>();
    scroll->content = &content;
    scroll->across = true;
    scroll->most = content.p.x - 380;                       // the first one at the left edge
    scroll->least = scroll->most - (19 * 210 - 760);
    scroll->show(-*avatar * 210.f);
    l.finger = [&k, scroll](Phase p, float x, float y) { return scroll->finger(k, p, x, y); };
    auto seen = std::make_shared<Node*>(nullptr);
    l.tick = [&k, scroll, items, seen](float dt) {
        scroll->tick(dt);
        if (k.pad && k.chosen() != *seen) { *seen = k.chosen(); for (int i = 0; i < 20; ++i) if (items[i] == *seen) scroll->show(-i * 210.f); }
    };
    Node& field = r.at("InputField");
    field.tap = [&k, &w, name, named] {
        k.play("ui_common_tab");
        TextRequest q;
        q.title = w.kit.words("UI_MOBILE_TITLE_CHANGE_YOUR_NAME");
        q.initial = *name;
        q.maxLength = 20;
        k.device.ask(q, [&k, name, named](const std::string& s, bool ok) { if (ok) { *name = cut(k, s); named(); } });
    };
    const auto done = [&w, &k, &l, name, avatar, then] {
        if (l.gone) return;
        k.play("ui_common_confirm");
        w.settings.name = *name;
        w.settings.avatar = *avatar;
        k.device.remember();
        k.close(&l);
        if (then) then(true);
    };
    r.at("DoneButton").tap = r.at("DoneButtonInFocrceModify").tap = done;
    r.at("CloseButton").tap = [&k, &l, then] { if (l.gone) return; k.play("ui_common_cancel"); k.close(&l); if (then) then(false); };
    if (mayRefuse) l.back = r.at("CloseButton").tap;
    // By the cross: the name, below it the pictures, below them the buttons.
    Node* const ok = &r.at(mayRefuse ? "DoneButton" : "DoneButtonInFocrceModify"), * const no = mayRefuse ? &r.at("CloseButton") : ok;
    l.button = [&k, items, avatar, &field, ok, no](Button b, bool down) {
        if (!down || (b != Button::Left && b != Button::Right && b != Button::Up && b != Button::Down)) return false;
        Node* const now = k.chosen();
        const int n = (int)(std::find(items.begin(), items.end(), now) - items.begin());
        Node* to = now;
        if (n < 20) to = b == Button::Left ? items[(size_t)std::max(0, n - 1)] : b == Button::Right ? items[(size_t)std::min(19, n + 1)] : b == Button::Up ? &field : ok;
        else if (now == ok || now == no) to = b == Button::Up ? items[(size_t)std::clamp(*avatar, 0, 19)] : b == Button::Left ? no : b == Button::Right ? ok : now;
        else to = now && b == Button::Down ? items[(size_t)std::clamp(*avatar, 0, 19)] : &field;
        if (to != now) { k.choose(to); k.play("ui_common_tab"); }
        return true;
    };
    k.choose(&field);
    return l;
}

} // namespace uno
