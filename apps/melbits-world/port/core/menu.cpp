#include "menu.hpp"

namespace melbits {

// The four worlds: screen, its selector, the button of its levels, what says that it is locked, its text, the list of levels.
static const struct { int screen, selector, levels, unlock, seeds, list; } kWorlds[4] = {
    {122, 123, 129, 0, 0, 131}, {154, 155, 161, 163, 169, 170}, {193, 194, 200, 202, 208, 209}, {232, 233, 239, 241, 247, 248}};

Menu::Menu(World& w) : world_(w) {
    Kit& k = w.kit;
    k.handle("FirstMelbitsIntroClient.SendInput", [this](const Json& a, Node&, Node&) { world_.link.send(IntroInput, Writer().real(a.asFloat(1)).data); });
    k.handle("MainMenuClient.OptionClicked", [this](const Json& a, Node&, Node&) { option(a.asInt(), true); });
    k.handle("ClientMelbitsMenu.Back", [this](const Json&, Node&, Node&) { world_.link.send(Back); });
    k.handle("WorldScreensClient.OptionClicked", [this](const Json& a, Node&, Node&) { if (a.asInt() == selected_) option(selected_, true); });
    k.handle("WorldScreensClient.Previous", [this](const Json&, Node&, Node&) { change(-1); });
    k.handle("WorldScreensClient.Next", [this](const Json&, Node&, Node&) { change(1); });
    k.handle("WorldScreenClient.SelectLevel", [this](const Json&, Node&, Node&) { list(true); });
    k.handle("LevelSelectClient.SelectLevel", [this](const Json&, Node&, Node&) { pick(0); list(false); });
    k.handle("LevelSelectionClient.LevelClicked", [this](const Json&, Node&, Node& b) {
        for (auto& s : slots_[selected_]) if (s.node->number(b.id) == &b) { pick(s.level); return; }
    });
    k.handle("AlbumClient.OnTagClicked", [this](const Json& a, Node&, Node&) { if (a.asInt() != tag_) option(a.asInt() + 1, true); });
    k.handle("AlbumClient.SwipeFunction", [this](const Json& a, Node&, Node&) { option(a.asInt() ? 3 : 4, true); });
    k.handle("AlbumClient.OnBackButtonClicked", [this](const Json&, Node&, Node&) { option(0, true); });
    reset();
}

void Menu::reset() {
    changing_ = false;
    selected_ = level_ = 0;
    if (auto& i = world_.kit[271].image) i->colour = {0, 0, 0, 0};
    for (int i = 0; i < 4; ++i) world_.kit.show(kWorlds[i].screen, i == 0);
}

void Menu::option(int n, bool clicked) { world_.link.send(OptionSelected, Writer().packed((uint32_t)n).u8(clicked).data); }

void Menu::state(const Json& s, bool first) {
    Kit& k = world_.kit;
    const auto there = [&](const char* name) { return s[name].isObject() || s[name].asInt() || !s[name].asString().empty() || !s[name].items().empty(); };
    if (first && !k.on(80)) intro(0);
    k.show(80, first);
    k.show(106, there("mainMenu"));
    k.show(119, there("worldSelection"));
    k.show(281, there("album"));
    if (there("worldSelection")) worlds(s["worldSelection"]["worldSelectionButtons"]);
    if (there("album")) album(s["album"]); else tag_ = -1;
}

// --- the first Melbits ----------------------------------------------------------

void Menu::intro(int state) {
    static const int states[] = {85, 91, 96, 100};
    Kit& k = world_.kit;
    intro_ = state;
    for (int i = 0; i < 4; ++i) k.show(states[i], i == state);
    if (state == 0) k.show(86, true);
    if (state == 3) { k.show(101, true); k.vibrate(100); }
    if (state >= 4) k.show(80, false);
}

// --- worlds ---------------------------------------------------------------------

void Menu::worlds(const Json& s) {
    Kit& k = world_.kit;
    selected_ = ((s["index"].asInt() % 4) + 4) % 4;
    const bool unlocked = selected_ == 0 || s["unlocked"].asBool();
    for (int i = 0; i < 4; ++i) k.show(kWorlds[i].screen, i == selected_);
    const auto& w = kWorlds[selected_];
    if (s["world"].isObject()) levels(selected_, s["world"]);
    k.show(w.selector, unlocked);
    if (w.unlock) {
        k.show(w.unlock, !unlocked);
        k[w.seeds].say(k.say("IDS_APP_SEEDSTOUNLOCK", "seeds_num", std::to_string(s["seedsToUnlock"].asInt())));
    }
    list(false);
    if (changing_) k.over(this, 0.2f, [this](float t) { if (auto& i = world_.kit[271].image) i->colour = {0, 0, 0, 1 - t}; }, [this] { changing_ = false; });
}

void Menu::levels(int world, const Json& s) {
    Kit& k = world_.kit;
    Node& list = k[kWorlds[world].list];
    const Json& of = list.script("LevelSelectClient");
    auto& places = of["levelSlots"].items();
    auto& all = s["levels"].items();
    level_ = s["selectedLevel"].asInt();
    for (size_t i = 0; i < places.size(); ++i) {
        Node& place = k[number(places[i])];
        k.clear(place);
    }
    slots_[world].clear();
    bool before = true;
    for (size_t i = 0; i < all.size() && i < places.size(); ++i) {
        const bool played = all[i]["played"].asBool(), playing = !played && before;
        Node& n = k.add(k[number(places[i])], 1160);
        Kit::of(n, 1164).say(std::to_string(i + 1));
        const int seeds = all[i]["seeds"].asInt();
        for (int q = 0; q < 3; ++q) Kit::of(n, 1168 - q).active = q < seeds;
        if (Node& c = Kit::of(n, 1163); c.image) c.image->colour = colourOf(of[played ? "playedColor" : playing ? "playingColor" : "lockedColor"]);
        Kit::enable(Kit::of(n, 1161), played || playing);
        k.play(n, "Active", (int)i == level_);
        slots_[world].push_back({&n, (int)i});
        before = played;
    }
    k.show(kWorlds[world].levels, !all.empty() && all[0]["played"].asBool());
}

void Menu::pick(int level) {
    Kit& k = world_.kit;
    level_ = level;
    for (auto& s : slots_[selected_]) k.play(*s.node, "Active", s.level == level);
    Json j = Json::object();
    world_.link.send(LevelSelected, Writer().string(j.set("level", level).dump()).data);
}

void Menu::list(bool on) {
    Kit& k = world_.kit;
    k.show(kWorlds[selected_].list, on);
    for (int i : {272, 274, 279}) k.show(i, !on);
    if (on) for (auto& s : slots_[selected_]) k.play(*s.node, "Active", s.level == level_);
}

void Menu::change(int by) {
    Kit& k = world_.kit;
    if (changing_ || !k.on(119) || world_.covered() || k.on(kWorlds[selected_].list)) return;
    changing_ = true;
    selected_ = (selected_ + by + 4) % 4;
    k.over(this, 0.2f, [this](float t) { if (auto& i = world_.kit[271].image) i->colour = {0, 0, 0, t}; }, [this] {
        option(selected_, false);
        // Nothing comes when the PS4 is busy elsewhere: the picture must not stay black.
        world_.kit.later(this, 5, [this] { if (changing_) { changing_ = false; if (auto& i = world_.kit[271].image) i->colour = {0, 0, 0, 0}; } });
    });
}

// --- the album --------------------------------------------------------------------

void Menu::album(const Json& s) {
    Kit& k = world_.kit;
    const int item = std::max(0, s["selectedItem"].asInt()), tag = std::clamp(s["albumType"].asInt(), 0, 1);
    const bool open = s["unlockedItem"].asBool();
    tag_ = tag;
    Kit::enable(k[297], tag != 0);
    Kit::enable(k[299], tag != 1);
    auto& all = k.data(tag ? "TrophiesDictionary" : "StickersDictionary")["defs"].items();
    if (item >= (int)all.size()) return;
    const Json& d = k.data(named(all[(size_t)item]));
    Kit::sprite(k[290], named(d["image"]));
    Kit::sprite(k[288], named(d["background"]));
    Kit::sprite(k[291], named(d["border"]));
    k.show(290, open);
    k.show(288, !open);
    k.show(291, !open);
    const std::string n = std::to_string(item + 1);
    k[289].say(n);
    k[302].say(n);
    k[303].say(std::to_string(all.size()));
    k[295].say(k.say(d["nameIds"].asString()));
    k[294].say(k.say(d["descriptionIds"].asString()));
}

void Menu::swipe(bool next) {
    if (!shown() || world_.covered()) return;
    if (world_.kit.on(281)) option(next ? 3 : 4, true);
    else if (world_.kit.on(119)) change(next ? 1 : -1);
}

void Menu::tick(float dt, bool shaking) { if (shaking && wantsShakes()) world_.link.send(IntroInput, Writer().real(dt).data); }

} // namespace melbits
