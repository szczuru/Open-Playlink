#include "client.hpp"

#include <algorithm>
#include <cmath>

namespace frantics {

using playlink::Vec;

Special::Special(Client& client, int prefab) : Widget(client.w.kit), c(client), w(client.w) {
    if (prefab) top = &kit.add(c.slot(257), prefab);
}

Client::Client(World& world, int which)
    : Widget(world.kit), root(world.kit.make(251)), area(Kit::of(*root, 253)), w(world), level(which), about(world.kit.level(which)),
      settings(&world.kit.data(named(about["settings"]))), rules(&world.kit.data(named(about["rules"]))) {
    const Json& s = *settings;
    for (int i : {255, 256, 258, 261, 264, 269, 277, 298, 301, 327}) slot(i).show(false);
    slot(275).say(kit.upper(about["title"].asString()));
    Node& widgets = slot(268);

    press_ = std::make_unique<Press>(kit, kit.add(widgets, 1137));
    press_->icon(named(s["ButtonSprite2D"]));
    press_->down = [this] { const int ms = settings->operator[]("OnPressVibrationDuration").asInt(); if (ms > 0) kit.vibrate(ms); w.link.send(Kind::Down, Writer().packed(0).data); };
    press_->up = [this] { w.link.send(Kind::Up, Writer().packed(0).data); };

    skip_ = std::make_unique<Hold>(kit, kit.add(widgets, 1144), 1.5f);
    skip_->done = [this] { w.link.send(Skip); kit.sound(0x3229b96); };

    sling_ = std::make_unique<Sling>(w, kit.add(widgets, 1158));
    sling_->set(s);
    sling_->pulled = [this](Vec v, bool go) { w.link.send(Kind::Launch, Writer().real(v.x).real(v.y).u8(go).data); };

    swipe_ = std::make_unique<Swiper>(kit, kit.add(widgets, 1176));
    swipe_->swiped = [this](Vec v) { w.link.send(Kind::Swipe, Writer().real(v.x).real(v.y).data); };

    const bool sabotages = !sabotage()["AvailableSabotages"].items().empty();
    choice_ = std::make_unique<Choice>(w, kit.add(widgets, 1222));
    choice_->accept(!sabotages, s["PlayerChoicePanelAcceptButtonText"].asString());
    choice_->chosen = [this](const std::string& guid) {
        kit.vibrate(100);
        if (own_) own_->chosen(guid);
        const auto& list = sabotage()["AvailableSabotages"].items();
        if (!list.empty()) w.link.send(SabotageChoice, Writer().string(guid).i32(list[(size_t)std::max(0, sabotage_) % list.size()].asInt()).data);
    };

    dials_[0] = &kit.add(widgets, 1253);
    dials_[1] = &kit.add(widgets, 1247);
    calibrate_ = &kit.add(widgets, (*rules)["GameControlsMode"].asInt(100) == 0 ? 1155 : 1152);
    balance_ = std::make_unique<Balance>(w, *calibrate_, number(calibrate_->script("CalibrateUI")["m_CalibrationWidgetPrefab"]));
    balance_->done = [this] { w.link.send(Calibrated, Writer().packed(0).data); };
    const bool flat = (*rules)["GameControlsMode"].asInt(100) == 0;
    arrow_ = std::make_unique<Arrow>(kit, kit.add(widgets, flat ? 1285 : 1297));
    Kit::at(arrow_->node, 0, flat ? 200.f : 430.f);
    for (auto& k : widgets.kids) k->show(false);

    readyButton_ = &kit.add(slot(261), 1280);
    Kit::at(*readyButton_, 0, 400 - 1104);
    readyButton_->low[1] = readyButton_->high[1] = 0.5f;
    Kit::of(*readyButton_, 1284).say(kit.say("GEN_C_Ready"));
    talk_ = std::make_unique<Dialogue>(w, slot(261), 700);
    kit.click(*readyButton_, [this] {
        if (waiting_) return;
        waiting_ = true;
        kit.interacted(*readyButton_);
        kit.enable(*readyButton_, false);
        talk_->answer();
        kit.sound(0x17363019);
        kit.later(this, 0.5f, [this] {
            w.link.send(ReadyToPlay);
            w.link.state().set("MustPressReady").number = 0;
            ready(false);
            go(Empty);
        });
    }, 10);

    bar_ = &kit.add(area, 1274);
    panel_ = std::make_unique<SettingsPanel>(w, area, true);
    panel_->leave = [this] { if (leave) leave(); };
    wifi_ = std::make_unique<NoWifi>(kit, area);
    kit.click(slot(294), [this] { panel_->open(); }, -1);
    again_ = std::make_unique<Press>(kit, slot(316));
    again_->up = [this] { kit.sound(0x5197cdf9); if (retry) retry(); };
    for (int i : {307, 323}) kit.click(slot(i), [this] { kit.sound(0x5197cdf9); if (leave) leave(); });
    kit.click(slot(299), [this] { if (help_) { kit.sound(0x5197cdf9); help_->show(!help_->active); if (help_->active && help_->animator) help_->animator->restart(); } });

    own_ = level == Cust ? customize(*this) : special(*this);
    players();
    slot(258).show(true);                                   // OnStartLevel: "look at the TV"
    state_ = LookAtTv;
}

Client::~Client() {
    kit.hush(0xc8a6556);
    kit.vibrate(0);
    own_.reset();
    // Everything that knows a node goes before the tree does.
    again_.reset(); press_.reset(); skip_.reset(); sling_.reset(); swipe_.reset(); choice_.reset(); talk_.reset(); balance_.reset(); arrow_.reset(); panel_.reset(); wifi_.reset();
    kit.clear(*root);
}

void Client::players() {
    const PlayerInfo* own = w.link.own();
    kit.paint(area, (*settings)["UsePlayerColorOnStart"].asInt() ? own : nullptr);
    press_->refresh();
    portrait();
    choice_->refresh();
    if (own_) own_->players();
}

void Client::portrait() {
    const PlayerInfo* own = w.link.own();
    const bool on = own && own->avatar >= 0 && (*settings)["ShowSmallAvatarImage"].asInt();
    Node& n = slot(292);
    n.show(on);
    if (on) Kit::sprite(&n, kit.animal(own->avatar).sticker);
}

void Client::say(const std::string& text) { slot(256).show(!text.empty()); slot(256).say(text); }

void Client::bar(const std::string& text) {
    Kit::of(*bar_, 1276).say(text);
    kit.play(*bar_, "ShowMessageBar", 1);
    kit.later(bar_, 1.5f, [this] { kit.play(*bar_, "ShowMessageBar", 0); });
}

void Client::look(bool) {
    if (paused_ || w.link.background()) return;
    kit.sound(0x13e9b2fe);
    kit.vibrate(1000);
}

// --- the state --------------------------------------------------------------

void Client::changed(const std::vector<std::string>& names) {
    State& s = w.link.state();
    auto in = [&](const char* n) { return std::find(names.begin(), names.end(), n) != names.end(); };
    if (!known_ && !s.on("IsFullState")) return;            // the first one has to be complete
    const bool first = !known_;
    known_ = true;
    money(first || in("IsFullState"));
    slot(277).show(s.on("PlayerDataPanelEnabled"));
    swipe_->ways(s.whole("SwipeEnabledDirections"));
    helpPanel();
    if (own_) own_->changed();

    if (in("UIState") || in("IsFullState") || in("MustPressReady")) {
        const bool must = s.on("MustPressReady") && about["type"].asInt() != 3;
        if (must) go(Empty);
        ready(must);
        if (!must) go(s.whole("UIState"));
    } else if (in("AlivePlayerGUIDs") || in("IngamePlayerGUIDs")) {
        if (choice_->node.active) choice_->open(s.list("AlivePlayerGUIDs"), s.list("IngamePlayerGUIDs"));
    }
    action();
}

void Client::action() {
    State& s = w.link.state();
    if (state_ == ActionButton) {
        const bool can = s.on("ActionButtonInteractable");
        press_->enable(can);
        if (can && s.on("ActionButtonDoAttract") && !glowed_) { glowed_ = true; kit.vibrate(500); kit.interacted(press_->node, false); }
        else if (!can || !s.on("ActionButtonDoAttract")) kit.interacted(press_->node);
    }
    if (state_ == ActionLauncher) {
        const bool can = s.on("ActionLauncherInteractable");
        if (!can && sling_->node.active) sling_->reset();
        sling_->node.show(can);
    }
    dials_[1]->show(state_ == GenericTimer && s.on("GenericTimerEnabled"));
    skip_->node.show(state_ == SkipButton);
}

void Client::money(bool first) {
    State& s = w.link.state();
    const bool seen = s.on("PlayerDataPanelEnabled");
    auto count = [&](int& last, int now, Node& panel, int text, uint32_t sound) {
        Node& label = slot(text);
        if (first || now <= last || !seen) { kit.forget(&panel); last = now; label.say(std::to_string(now)); return; }
        kit.forget(&panel);
        const int from = std::max(last, now - 40);
        last = now;
        for (int i = from + 1; i <= now; ++i) kit.later(&panel, 0.2f * (float)(i - from - 1), [this, &panel, &label, i, sound] {
            label.say(std::to_string(i));
            kit.play(panel, "GiveCoin");
            if (sound) kit.sound(sound);
        });
    };
    count(crowns_, s.whole("CrownsCount"), slot(278), 283, 0);
    count(coins_, s.whole("CoinsCount"), slot(284), 289, 306884997);
}

void Client::ready(bool on) {
    if (slot(261).active == on) return;
    slot(261).show(on);
    waiting_ = false;
    if (!on) return;
    kit.enable(*readyButton_, true);
    kit.interacted(*readyButton_, false);
    const bool crown = level == Final && data("PlayFinalGame") == 2;
    std::string list = crown ? "ClientCrown" : "Client";
    list += w.link.state().on("IsTutorial") ? "TutorialTips" : "Tips";
    talk_->fox(kit.say(kit.pick((*settings)[list.c_str()])));
}

void Client::helpPanel() {
    if (!(*settings)["UseHowToPlay"].asInt()) return;
    const int mode = level == Final ? data("PlayFinalGame") : 1;
    if (mode == helped_) return;
    helped_ = mode;
    if (help_) { kit.destroy(*help_); help_ = nullptr; }
    slot(298).show(mode != 0);
    if (!mode) return;
    const Json& s = *settings;
    help_ = &kit.add(slot(298), 1259);
    // The button stays above the panel.
    auto& kids = slot(298).kids;
    std::rotate(kids.begin(), kids.end() - 1, kids.end());
    help_->show(false);
    Kit::of(*help_, 1266).say(kit.upper(about["title"].asString()));
    std::string text = kit.say(s[mode == 2 ? "HowToWinCrownAuctionLocalizationKey" : "HowToWinLocalizationKey"].asString());
    for (auto& k : s[mode == 2 ? "AdditionalHowToWinCrownAuctionKeys" : "AdditionalHowToWinKeys"].items()) text += "\n" + kit.say(k.asString());
    Kit::of(*help_, 1272).say(text);
    for (auto& i : s[mode == 2 ? "HowToPlayCrownAuctionInstructions" : "HowToPlayInstructions"].items()) {
        const int prefab = number(i["Prefab"]);
        if (!prefab) continue;
        Node& n = kit.add(Kit::of(*help_, 1273), prefab);
        const Json& x = n.script("InputInstructionUI");
        Kit::of(n, number(x["m_InstructionsLabel"])).say(kit.say(i["LabelLocalizationKey"].asString()));
        if (const std::string icon = named(i["CustomSprite"]); !icon.empty()) Kit::sprite(n.number(number(x["m_ChangeableImage"])), icon);
    }
    kit.paint(*help_, w.link.own());
    help_->handler = true;
    kit.on(*help_).click = [this] { help_->show(false); };
    kit.on(*help_).deaf = true;
    kit.click(Kit::of(*help_, 1268), [this] { kit.sound(0x5197cdf9); help_->show(false); }, 30);
}

void Client::go(int state) {
    if (state == state_) return;
    const int old = state_;
    exit(old);
    state_ = state;
    if (own_) { if (own_->has(old)) own_->leave(old); }
    if (help_) help_->show(false);
    kit.letGo();
    enter(state);
    if (own_) {
        slot(299).at[1] = [this, state] { switch (own_->help(state)) { case 1: case 3: return -1225.f; case 2: return -895.f; default: return -455.f; } }();
        own_->enter(own_->has(state) ? state : (int)Empty);
    }
    action();
}

void Client::exit(int s) {
    kit.forget(this);
    switch (s) {
        case LookAtTv: slot(258).show(false); break;
        case WaitForOthers: slot(264).show(false); break;
        case WinRound: case LoseRound: case WinGame: case LoseGame: case NotEnoughCoins: say(""); break;
        case Dead: say(""); choice_->close(); break;
        case PlayerChoice: choice_->close(); break;
        case ActionButton: press_->enable(false); press_->node.show(false); break;
        case ActionLauncher: sling_->reset(); sling_->node.show(false); break;
        case ActionSwipe: swipe_->node.show(false); break;
        case SabotageTimer: dials_[0]->show(false); break;
        case GenericTimer: dials_[1]->show(false); break;
        case Calibrate: calibrate_->show(false); balance_->tick(0, true); kit.vibrate(0); break;
        case SkipButton: skip_->node.show(false); break;
        default: break;
    }
}

void Client::enter(int s) {
    State& st = w.link.state();
    const Json& set = *settings;
    const bool attention = level == Chair && !paused_;      // GetUsersAttentionWhenControlsAreEnabled
    switch (s) {
        case Intro: if (sabotage()["ResetToFirstItemOnRoundEnd"].asInt()) sabotage_ = -1; break;
        case LookAtTv: slot(258).show(true); break;
        case WaitForOthers: slot(264).show(true); break;
        case WinRound: {
            const int points = st.whole("PointEarnedInRound");
            say(kit.say(points < 2 ? "GEN_C_DefaultWinRound1Point" : "GEN_C_DefaultWinRoundMultiplePoints", std::to_string(points)));
            break;
        }
        case LoseRound: say(kit.say("GEN_C_DefaultLoseRound")); break;
        case WinGame: { const std::string t = set["WinGameText"].asString(); say(kit.say(t.empty() ? "GEN_C_DefaultWin" : t)); break; }
        case LoseGame: { const std::string t = set["LostGameText"].asString(); say(kit.say(t.empty() ? "GEN_C_DefaultLose" : t)); break; }
        case NotEnoughCoins: say(kit.say("GEN_C_NoCoins")); break;
        case ActionButton:
            press_->enable(st.on("ActionButtonInteractable"));
            press_->node.show(true);
            if (attention && st.on("ActionButtonInteractable") && st.on("ActionButtonDoAttract")) look();
            break;
        case ActionLauncher:
            sling_->reset();
            if (attention && st.on("ActionLauncherInteractable") && st.on("ActionButtonDoAttract")) look();
            break;
        case ActionSwipe: swipe_->node.show(true); if (attention) look(); break;
        case Dead: case PlayerChoice: {
            const auto& list = sabotage()["AvailableSabotages"].items();
            if (!list.empty() && !st.on("SabotagesDisabled")) {
                if (st.on("IsTutorial")) sabotage_ = 0;
                else if (sabotage()["Randomize"].asInt()) sabotage_ = kit.chance(0, (int)list.size() - 1);
                else sabotage_ = sabotage_ + 1 < (int)list.size() ? sabotage_ + 1 : sabotage()["LoopItems"].asInt() ? 0 : sabotage_;
                const Item i = kit.item(list[(size_t)sabotage_].asInt());
                choice_->about(i.sprite, kit.say(i.name), kit.say(i.about));
            }
            if (s == PlayerChoice || (!list.empty() && !st.on("SabotagesDisabled"))) {
                choice_->open(st.list("AlivePlayerGUIDs"), st.list("IngamePlayerGUIDs"));
                look(false);
            }
            if (s == Dead) say(kit.say("GEN_C_Dead"));
            else kit.vibrate(500);
            break;
        }
        case SabotageTimer: clock_ = 0; sent_ = false; dial(Kit::of(*dials_[0], 1254), 0); dials_[0]->show(true); break;
        case GenericTimer: clock_ = 0; dial(Kit::of(*dials_[1], 1248), 0); break;
        case Calibrate: calibrate_->show(true); balance_->begin(); break;
        default: break;
    }
}

void Client::vibrate(const std::vector<int>& pattern, int ms) {
    if (paused_) return;
    if (pattern.empty()) { kit.vibrate(ms); return; }
    int once = 0;
    for (int p : pattern) once += p;
    kit.vibrate(pattern, (float)(ms > 0 ? ms : once) / 1000);
}

void Client::paused(bool on) {
    if (on == paused_) return;
    paused_ = on;
    slot(269).show(on);
    kit.letGo();
    sling_->reset();
    if (on) kit.vibrate(0);
    if (own_) own_->paused(on);
    if (!on) choice_->refresh();
}

void Client::lost(bool again) {
    if (!lost_) look();
    lost_ = true;
    kit.letGo();
    slot(301).show(true);
    slot(302).show(again);
    slot(311).show(!again);
    slot(293).show(false);
    if (panel_->isOpen()) panel_->close();
    if (!kit.device.wifi()) wifi_->open();
}

void Client::found() { lost_ = false; slot(301).show(false); slot(293).show(true); }

bool Client::back() {
    if (wifi_->back() || panel_->back()) return true;
    if (help_ && help_->active) { help_->show(false); return true; }
    return false;
}

bool Client::step(int dx, int dy) {
    if (panel_->isOpen()) return dx && panel_->turn(dx);
    if (lost_ || paused_ || (help_ && help_->active)) return false;
    if (state_ == ActionSwipe) { swipe_->step(dx, dy); return true; }
    return own_ && own_->step(dx, dy);
}

void Client::tick(float dt) {
    State& s = w.link.state();
    const bool covered = panel_->isOpen(), still = paused_ || lost_;
    clock_ += still ? 0 : dt;
    skip_->tick(dt, still);
    if (state_ == SabotageTimer) {
        const float all = std::max(0.01f, (float)s.number("SabotageCooldown"));
        dial(Kit::of(*dials_[0], 1254), std::min(1.f, clock_ / all));
        if (!sent_ && clock_ >= all) { sent_ = true; w.link.send(SabotageReady); }
    }
    if (state_ == GenericTimer) dial(Kit::of(*dials_[1], 1248), std::min(1.f, clock_ / std::max(0.01f, (float)s.number("GenericTimerCooldown"))));
    if (state_ == Calibrate) balance_->tick(dt, still);
    swipe_->tick(dt, covered);
    const bool tilts = s.on("GyroInputEnabled") && about["gyro"].asInt();
    sling_->tick(state_ == ActionLauncher && sling_->node.active && !still && !covered, !tilts);

    const Senses& t = w.senses;
    if (t.z > -0.25f) alarm_ = true; else if (t.z < -0.35f) alarm_ = false;
    arrow_->tick(t, tilts, alarm_);
    if (kit.now >= nextTilt_) { nextTilt_ = kit.now + 0.1; w.link.gyro(t.tilt.x, t.tilt.y, t.over()); }
    panel_->tick(dt);
    if (own_) own_->tick(still ? 0 : dt);
    arrow_->node.show(about["gyro"].asInt() && (state_ == ActionButton || state_ == Movement || pointer));
}

} // namespace frantics
