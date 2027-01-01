#include "menu.hpp"

#include <algorithm>
#include <cmath>

namespace uno {

void Page::back() { m.w.say(Pad::B); m.previous(); }

static V3 along(float degrees) { const float a = degrees / 57.29578f; return {std::sin(a), std::cos(a), 0}; }

void arrows(Node& bar, std::function<void(int)> turned) {
    bar.at("Arrows/left").tap = [turned] { turned(-1); };
    bar.at("Arrows/right").tap = [turned] { turned(1); };
}

Menu::Menu(World& world, Waiting& waiting, const std::string& id, std::function<void()> left) : w(world), k(world.kit), l(&world.kit.open({}, left != nullptr)), waiting_(waiting), left_(std::move(left)) {
    Node& r = l->root;
    l->camera = &r.add(k.space.tree("menu/MainCamera"));
    ground = &r.add(k.space.tree("menu/MenuBgLayer"));
    desk = &r.add(k.space.tree("menu/Desktop"));
    holder = &r.empty("SpawnManager");
    deckNode_ = &desk->kid("CardDeck");
    cover_ = &ground->at("bgCover/mesh_bg");
    cover_->still = true;
    circle_ = ground->at("Menu_BackGround_Circle").p;
    plain_ = ground->at("Menu_BackGround01").p;
    Node& places = desk->add(k.space.tree("menu/PositionPlaceHolder"));
    places.on = false;
    const auto spot = [&places](const char* name) { Node* const n = &places.kid(name); return Place{n->p, n->q, n->s.x}; };
    start_ = spot("MenuItemStart");
    inter_ = spot("MenuItemInter");
    Node& place = desk->at("MenuDesManagerObj");
    line = std::make_unique<Headline>(k, *l, place, 0.005f);
    frame = std::make_unique<Frame>(w);
    frame->onBack = [this] { back(); };
    frame->onPad = [this](Button b) { return pad(b); };
    frame->onButton = [this](Frame::Kind b) {
        if (state_ != Shown) return;
        if (page_) page_->press(b); else if (b == Frame::Next) confirm();
    };
    l->tick = [this](float dt) {
        quiet_ += dt;
        if (page_) page_->time.tick(dt);
        if (page_ && state_ == Shown) page_->tick(dt);
        if ((answer_ || asked_) && quiet_ > 12) {           // the console says nothing
            asked_ = false;
            if (answer_) { auto f = answer_; answer_ = nullptr; f(false); }
        }
    };
    l->finger = [this](Phase p, float x, float y) { return page_ && state_ == Shown && page_->finger(p, x, y); };
    if (!left_) w.online = 4;
    frame->wait(Frame::Corner, w.awaited);
    w.awaited = -1;
    const Json& menus = k.space.data("menus");
    std::string first = id.empty() || menus[id.c_str()].isNull() ? "mainmenu" : id;
    l->time.after(left_ ? 0.01f : 1, [this, first] { open(first); });
}

Menu::~Menu() {
    page_ = nullptr;
    line = nullptr;
    frame = nullptr;
    k.close(l);
}

std::string Menu::parent(const std::string& id) const {
    if (id == "themeselection_multi") return "classicaction_multi";
    if (id == "2v2_themeselection_multi") return "2v2_classicaction_multi";
    const Json& menus = k.space.data("menus");
    for (auto& m : menus.members()) for (const Json& c : m.second["menuItems"].items()) if (c["childMenuID"].asString() == id) return m.first;
    return "mainmenu";
}

std::string Menu::after() const { return picked_ >= 0 && picked_ < (int)cards_.size() ? cards_[(size_t)picked_].child : std::string(); }

// --- opening

void Menu::open(const std::string& id) {
    const Json& menu = k.space.data("menus")[id.c_str()];
    id_ = id;
    ++turn_;
    state_ = Opening;
    page_ = nullptr;
    holder->clear();
    holder->q = {};
    pageNode_ = nullptr;
    cards_.clear();
    for (const Json& c : menu["menuItems"].items()) {
        const std::string tree = c["gameObj"].asString();
        if (tree == "PU_LoadSave" || c["childMenuID"].asString() == "helpoption_audio") continue;
        if (tree == "MP_Joinmatch" && !joining_) continue;
        cards_.push_back({c["childMenuID"].asString(), "item/" + tree, c["ItemText"].asString(), c["ItemDescriptionText"].asString()});
    }
    frame->backText(id == "mainmenu" ? "PAUSE_OPTION_QUIT" : "UI_MAIN_MENU_TIP_BACK");
    frame->buttons({});
    if (menu["isCustomMenu"].asInt() == 0) { deck(true); deal(); return; }

    const std::string tree = cards_.empty() ? "" : cards_[0].tree;
    Node& n = holder->add(k.space.tree(tree));
    pageNode_ = &n;
    if (id.find("themeselection") != std::string::npos) page_ = themePage(*this, n);
    else if (id.find("matchsetup") != std::string::npos) page_ = setupPage(*this, n, id.find("multi") != std::string::npos);
    else if (id == "TitleMission") page_ = medalPage(*this, n);
    else if (id == "DLC") page_ = shopPage(*this, n);
    else page_ = helpPage(*this, n);
    if (id.find("help") == std::string::npos) line->one(menu["menuDescription"].asString());
    const int turn = turn_;
    const V3 at = n.p;
    n.alpha = 0;
    const bool own = id.find("themeselection") != std::string::npos;       // this one moves by itself
    l->time.run(own ? 0 : 0.25f, [&n, at, own](float t) { n.alpha = own ? 1 : t; if (!own) n.p = at + V3{0, 0, 2 * (1 - t)}; }, [this, turn] {
        if (turn != turn_) return;
        state_ = Shown;
        quiet_ = 0;
        frame->back(id_ != "helpoption_credits");
        if (page_) page_->opened();
        frame->done();
        if (!w.isHost() && w.link.self >= 0) waiting_.open();
    }, 0.2f);
}

Menu::Place Menu::usual(int i) const {
    const int n = (int)cards_.size();
    const float middle = (n - 1) / 2.f, d = i - middle;
    Place o;
    o.p = V3{0, k.slim ? -19.6f : -20.f, 0} + along(d * 4) * 20;
    o.p.z = 0.2f * (n - 1 - i);
    o.q = Quat::euler(0, 0, -d * 6);
    o.s = 1.1f;
    return o;
}

Menu::Place Menu::chosen(int i) const {
    Place o = usual(i);
    const float middle = ((int)cards_.size() - 1) / 2.f, sel = (picked_ - middle) * 4;
    const int d = i - picked_;
    const V3 dir = along(d ? sel + d * 4 + 1.7f / d : sel);
    const float z = o.p.z;
    o.p = V3{0, k.slim ? -19.6f : -20.f, 0} + dir * (d ? 20 : 20.25f);
    o.p.z = z;
    return o;
}

void Menu::put(Node& n, const Place& a, const Place& b, float t) const {
    n.p = mix(a.p, b.p, t);
    n.q = mix(a.q, b.q, t);
    const float s = a.s + (b.s - a.s) * t;
    n.s = {s, s, s};
}

void Menu::deal() {
    const int n = (int)cards_.size(), turn = turn_;
    line->one(k.space.data("menus")[id_.c_str()]["menuDescription"].asString());
    for (int i = 0; i < n; ++i) {
        Node& c = holder->add(k.space.tree(cards_[(size_t)i].tree));
        cards_[(size_t)i].node = &c;
        // One card over the other, and what is on a card over it.
        c.layer = 10 * (i + 1);
        c.each([](Node& x) { if (x.mesh >= 0 && x.name.find("Item") == std::string::npos) x.layer = 1; });
        c.on = false;
        put(c, start_, start_, 0);
        const float wait = 0.5f / n * i;
        l->time.run(0.1f, [this, turn, &c](float t) { if (turn == turn_) { c.on = true; put(c, start_, inter_, t); } }, nullptr, wait + 0.001f);
        l->time.run(0.4f, [this, turn, &c, i](float t) { if (turn == turn_) put(c, inter_, usual(i), ease::out(t)); }, [this, turn, i, n] { if (turn == turn_ && i == n - 1) shown(); }, wait + 0.101f);
    }
    if (!n) shown();
}

void Menu::shown() {
    state_ = Shown;
    quiet_ = 0;
    for (size_t i = 0; i < cards_.size(); ++i) {
        Card& c = cards_[i];
        Node& bones = c.node->kid("BoneRoot");
        Node& s = bones.add(k.space.tree("prefabs/ui/mainmenu/card_shadow_menu"));
        c.shadow = &s;
        s.alpha = 0;
        s.layer = -2;
        if (c.node->at("Counter").kind == Node::None) {
            const std::string t = c.tree.substr(5);
            const char* many = t == "MI_Main_Multiplayers" || t == "PU_SoloMatch" || t == "PU_2v2Match" || t == "MP_Classicmatch" ? "1 - 4" : t == "MP_2v2match" ? "1 - 2" : nullptr;
            if (many) { Node& p = c.node->add(k.space.tree("prefabs/ui/mainmenu/playercounter")); p.layer = 2; p.at("Counter").say(many); }
        }
        c.node->tap = [this, i] { tapped((int)i); };
    }
    frame->bar(k.space.data("menus")[id_.c_str()]["topBarAvailable"].asBool());
    frame->buttons({{Frame::Customization, "UI_BUTTON_CUSTOMIZED"}, {Frame::Next, "UI_MOBILE_HUD_NEXTPLAYER"}});
    frame->back(true);
    frame->done();
    select((id_ == "classicaction_multi" || id_ == "2v2_classicaction_multi") && cards_.size() > 1 ? 1 : 0, true);
    if (!w.isHost() && w.link.self >= 0) waiting_.open();
}

void Menu::settle(float seconds) {
    const int turn = turn_, sel = picked_, n = (int)cards_.size();
    const Quat from = holder->q, to = Quat::euler(0, (sel - (n - 1) / 2.f) * 5 * (sel < (n - 1) / 2.f ? 2 : 1), 0);
    const float shift = shift_;
    l->time.run(seconds, [this, turn, sel, from, to, shift](float t) {
        if (turn != turn_ || sel != picked_) return;
        t = ease::out(t);
        holder->q = mix(from, to, t);
        shift_ = shift + (sel - shift) * t;
        ground->at("Menu_BackGround_Circle").p.x = circle_.x - 0.2f * shift_;
        ground->at("Menu_BackGround01").p.x = plain_.x - 0.1f * shift_;
    });
    for (int i = 0; i < n; ++i) {
        Node& c = *cards_[(size_t)i].node;
        const Place a{c.p, c.q, c.s.x}, b = chosen(i);
        l->time.run(seconds, [this, turn, sel, &c, a, b](float t) { if (turn == turn_ && sel == picked_) put(c, a, b, ease::out(t)); });
    }
}

void Menu::select(int n, bool first) {
    if (n < 0 || n >= (int)cards_.size()) return;
    const int turn = turn_;
    const auto fade = [this, turn](Node* s, float to) { if (s) { const float from = s->alpha; l->time.run(0.5f, [this, turn, s, from, to](float t) { if (turn == turn_) s->alpha = from + (to - from) * t; }); } };
    if (!first) {
        Card& c = cards_[(size_t)picked_];
        c.node->trigger("Unselect");
        for (Node** x : {&c.name, &c.glow}) if (*x) { (*x)->show(false); }
        fade(c.shadow, 1);
    } else for (int i = 0; i < (int)cards_.size(); ++i) if (i != n) fade(cards_[(size_t)i].shadow, 1);
    if (picked_ >= 0 && picked_ < (int)cards_.size()) cards_[(size_t)picked_].node->layer = 10 * (picked_ + 1);
    picked_ = n;
    Card& c = cards_[(size_t)n];
    c.node->layer = 100;
    c.node->trigger("Select");
    fade(c.shadow, 0);
    if (!c.name) {
        c.name = &c.node->add(k.space.tree("prefabs/ui/mainmenu/textpanel"));
        c.name->at("Text").say(k.words(c.text == "UI_LOCALPLAY_MENU_SOLO_TITLE" ? "UI_MAIN_MENU_ONLINE_CLASSIC_MATCH_TITLE" : c.text));
        // The sparks around the card are drawn as one soft light.
        c.glow = &c.node->empty("Glow");
        c.glow->mesh = ground->at("bgCover/mesh_bg").mesh;
        c.glow->materials = {k.space.material("Classic_CardGlow_05")};
        c.glow->p = {0, 0, 0.05f};
        c.glow->layer = -1;
        c.name->layer = 2;
        c.glow->s = {3.1f, 4.1f, 1};
        c.glow->pulse.on = false;
    }
    c.name->show();
    c.glow->show();
    if (about_) about_->show(false); else { about_ = &desk->add(k.space.tree("prefabs/ui/mainmenu/menuitemdes")); about_->layer = 200; }
    about_->show();
    about_->at("Container/text").say(k.words(c.about));
    settle(0.5f);
}

void Menu::tapped(int n) {
    if (state_ != Shown || frame->busy()) return;
    if (n == picked_) { confirm(); return; }
    k.play("ui_choose_card");
    w.tell(PickCard, "PL_MessageMainMenuCard", Pad::None, [n](Data& d) { d.add("CurrentSelectCardIndex", n); });
    select(n);
}

bool Menu::pad(Button b) {
    if (state_ != Shown) return true;
    if (page_) return page_->pad(b);
    if (b == Button::Left || b == Button::Right) {
        const int n = picked_ + (b == Button::Right ? 1 : -1);
        if (n >= 0 && n < (int)cards_.size()) tapped(n);
        return true;
    }
    if (b == Button::Accept) {
        Node* c = k.chosen();
        if (c && c->visible()) return false;                // something of the frame
        confirm();
        return true;
    }
    return false;                                           // up and down lead to the buttons of the frame
}

// --- on and back

void Menu::confirm() {
    if (state_ != Shown || frame->busy() || cards_.empty()) return;
    const std::string tree = cards_[(size_t)picked_].tree.substr(5), child = after();
    k.play("ui_common_confirm");
    const double n = w.say(Pad::A);
    frame->wait(Frame::Corner, n);
    quiet_ = 0;
    if (tree == "MI_Main_Multiplayers") { asked_ = true; return; }                  // the console looks at its network first
    if (child == "Leaderboard") {
        frame->tv(Tv::Leaderboard);
        frame->boardOver = [this] { frame->tv(Tv::None); hide(false, [this] { open("multiplayer"); }); };
        frame->done();
        return;
    }
    if (tree == "PU_PlayTutorial") { hide(true, [this] { if (w.toTutorial) w.toTutorial(); }); return; }
    if (child.empty() && tree != "MP_Joinmatch") { frame->done(); return; }         // the console shows something by itself
    next();
}

void Menu::next() {
    const std::string child = page_ ? after() : after();
    const bool asks = (id_ == "mainmenu" && child == "multiplayer") || child == "classicaction_multi" || child == "2v2_classicaction_multi";
    const std::string here = id_;
    if (!asks) { hide(true, [this, child] { if (!child.empty()) open(child); }); return; }
    // The console may say no; its answer and the cards on their way out wait for each other.
    auto said = std::make_shared<int>(-1);
    auto out = std::make_shared<bool>(false);
    const auto go = [this, said, out, child, here] { if (*out && *said >= 0) open(*said ? child : here); };
    quiet_ = 0;
    answer_ = [said, go](bool yes) { *said = yes; go(); };
    hide(true, [out, go] { *out = true; go(); });
}

void Menu::previous() {
    if (left_) { auto f = left_; f(); return; }
    const std::string up = parent(id_); hide(false, [this, up] { open(up); });
}

void Menu::hide(bool forward, std::function<void()> then) {
    state_ = Closing;
    const int turn = ++turn_;
    frame->back(false);
    frame->bar(false);
    line->one("");
    if (about_) { about_->show(false); }
    const auto over = [this, turn, then] { if (turn != turn_) return; holder->clear(); cards_.clear(); page_ = nullptr; then(); };
    if (page_) {
        const float own = page_->close(forward);
        Node* n = pageNode_;
        const V3 at = n->p;
        const float a = n->alpha;
        if (own >= 0) l->time.after(own, over);
        else l->time.run(0.25f, [this, turn, n, at, a](float t) { if (turn == turn_) { n->p = at + V3{0, 0, 2 * t}; n->alpha = a * (1 - t); } }, over);
        return;
    }
    const int n = (int)cards_.size();
    if (!n) { l->time.after(0, over); return; }
    for (int i = 0; i < n; ++i) {
        Card& c = cards_[(size_t)i];
        for (Node* x : {c.name, c.glow, c.shadow}) if (x) x->show(false);
        c.node->tap = nullptr;
        if (!forward || i == picked_) c.node->trigger("Back");
        Node& m = *c.node;
        const Place from{m.p, m.q, m.s.x};
        const float wait = 0.5f / n * (n - 1 - i);
        l->time.run(0.4f, [this, turn, &m, from](float t) { if (turn == turn_) put(m, from, inter_, ease::out(t)); }, nullptr, wait + 0.001f);
        l->time.run(0.2f, [this, turn, &m](float t) { if (turn == turn_) put(m, inter_, start_, t); }, [&m, i, over] { m.on = false; if (i == 0) over(); }, wait + 0.401f);
    }
}

void Menu::back() {
    if (state_ != Shown || frame->busy()) return;
    if (page_) { page_->back(); return; }
    if (id_ == "mainmenu") {
        k.question("UI_PC_MAIN_MENU_QUIT_GAME_BUTTON", "UI_PC_MAIN_MENU_QUIT_GAME_POP_UP_TITLE", "UI_OPTION_OK", "UI_OPTION_CANCEL", [this] {
            frame->force(true, Frame::Corner);
            w.leaving = true;
            w.link.send(QuitTitle);
        });
        return;
    }
    frame->wait(Frame::Corner, w.say(Pad::B));
    previous();
}

// --- its surroundings

void Menu::deck(bool on) {
    if (on == deckShown_) return;
    deckShown_ = on;
    const V3 from = deckNode_->p, to = on ? V3{4.68f, -2.71f, -1.58f} : V3{6.26f, -4.47f, -3.03f};
    l->time.run(1, [this, on, from, to](float t) { if (on == deckShown_) deckNode_->p = mix(from, to, t); });
}

void Menu::cover(const std::string& picture, float seconds) {
    if (picture.empty()) {
        const float a = cover_->alpha;
        l->time.run(seconds, [this, a](float t) { cover_->alpha = a * (1 - t); }, [this] { if (cover_->alpha <= 0) cover_->show(false); });
        return;
    }
    const float a = cover_->on ? cover_->alpha : 0;
    cover_->show();
    cover_->picture = picture;
    l->time.run(seconds, [this, a](float t) { cover_->alpha = a + (1 - a) * t; });
}

void Menu::heard(int id, const Data& d) {
    frame->heard(id, d);
    if (id == PreValidate && asked_ && d.asText() == "Script_MainMenu_Multiplayers") { asked_ = false; next(); }
    if (id == Validated && answer_) { auto f = answer_; answer_ = nullptr; f(d.asBool()); }
    if (id == Popup && asked_) { asked_ = false; frame->force(false); }
    if (id == Leaderboard && frame->tv() == Tv::Leaderboard && frame->boardOver) { auto f = frame->boardOver; f(); }
    if (id == PickCard && state_ == Shown && !page_ && id_ == "mainmenu") { const int n = d["CurrentSelectCardIndex"].asInt(-1); if (n >= 0 && n < (int)cards_.size() && n != picked_) select(n); }
    if (id == OnlineForSetup || id == OnlineForValidate) joining_ = d["IsEnableOnlineJoinMatch"].asBool(true);
    if (id == HostId && state_ == Shown) {
        if (w.isHost()) { waiting_.close(); frame->back(id_ != "helpoption_credits"); frame->bar(!page_); } else waiting_.open();
    }
    if (page_) page_->heard(id, d);
}

} // namespace uno
