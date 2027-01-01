#include "frame.hpp"

#include <cmath>

namespace uno {

void showFace(World& w, Node& hud, int uid) {
    Node& ai = hud.at("AI_Portrait"), & own = hud.at("Avatar");
    own.show(false);
    ai.show(true);
    ai.picture = w.faceOf(uid);
}

Frame::Frame(World& w) : w_(w) {
    Kit& k = w.kit;
    l_ = &k.open("prefabs/ui/mainmenu3dembeddedview");
    Node& r = l_->root;
    Node& view = *r.kids[0];
    view.s = {1, 1, 1};
    back_ = view.kids.empty() ? &r : view.kids[0].get();    // the second one of this name is no longer used
    others_ = &r.at("OtherBtns");
    wait_ = &r.at("WaitingMask");
    bar_ = &r.add(k.space.tree("prefabs/ui/topbar"));
    for (const char* n : {"PlayerCard", "Friends", "HotspotInfo", "EmailInfo", "DivisionLine"}) bar_->at(n).show(false);    // parts of the phone or of the shop
    bar_->at("News").p.x = bar_->at("PlayerCard").p.x;
    for (int i = 0; i < 4; ++i) bar_->at("News").sides[i] = bar_->at("PlayerCard").sides[i];
    bar_->at("News").tap = [this] {
        if (busy()) return;
        w_.kit.play("ui_common_tab");
        w_.tell(News, "PL_MessageSyncNewsOperation", Pad::None, [](Data& d) { d.add("IsOpenNewsPage", true); });
        tv(Tv::News);
    };
    back_->tap = [this] { if (!mask_ && onBack) { w_.kit.play("ui_common_cancel"); auto f = onBack; f(); } };
    wait_->show(false);
    bar_->show(false);
    back(false);
    l_->back = [this] { if (shownBack_ && back_->visible()) w_.kit.press(*back_); };
    l_->button = [this](Button b, bool down) { return down && (busy() || (onPad && onPad(b))); };
    l_->tick = [this](float dt) { tick(dt); };
}

Frame::~Frame() { w_.kit.close(tv_); w_.kit.close(l_); }

void Frame::back(bool shown) {
    shownBack_ = shown && w_.isHost();
    back_->show(shownBack_);
    others_->show(shownBack_);
}

void Frame::backText(const std::string& key) { back_->at("Text").word(key); }

void Frame::buttons(const std::vector<std::pair<Kind, std::string>>& all) {
    others_->clear();
    buttons_.clear();
    toast_ = nullptr;
    const int n = (int)all.size();
    others_->p = {n >= 3 ? 80.f : 0.f, -414, 0};
    for (int i = 0; i < n; ++i) {
        const auto& b = all[(size_t)i];
        Node& c = others_->add(w_.kit.space.tree("prefabs/ui/mainmenu/mainmenucommonbtn"));
        float x = 0;
        if (n % 2 == 0) { const float half = n >= 3 ? 213.5f : 228.5f; x = (i % 2 ? 1 : -1) * (half + 457 * (float)(i / 2)); }
        else if (i) x = (i % 2 ? -1 : 1) * ((n >= 3 ? 427.f : 457.f) + 457 * (float)((i - 1) / 2));
        c.p = {x, 0, 0};
        const std::string& t = b.second;
        const bool small = t == "UI_MAIN_MENU_DEFAULT" || t == "UI_BUTTON_CUSTOMIZED" || t == "UI_ONLINE_MENU_LOBBY_BUTTON_UNLOCK" || t == "UI_ONLINE_MENU_LOBBY_BUTTON_INVITE_FRIEND";
        c.at("Label").word(t);
        const std::string look = small ? "small_btn_" : "green_btn_";
        c.picture = "Common/" + look + "normal";
        if (c.button) { c.button->usual = c.picture; c.button->pressed = "Common/" + look + "pressed"; }
        if (b.first == NoReady) c.alpha = 0.5f;
        const Kind kind = b.first;
        c.tap = [this, kind] { press(kind); };
        buttons_.push_back({kind, &c});
    }
}

bool Frame::has(Kind k) const { for (auto& b : buttons_) if (b.first == k) return true; return false; }
Node* Frame::button(Kind k) { for (auto& b : buttons_) if (b.first == k) return b.second; return nullptr; }

void Frame::press(Kind k) {
    if (mask_ || !shownBack_) return;
    w_.kit.play("ui_common_confirm");
    if (k == Next) { if (pressed_ < 1) return; pressed_ = 0; }
    if (k == Customization) {
        openPlayer(w_, [this](bool ok) { if (ok) { w_.link.send(MyName, w_.settings.name); w_.link.send(MyAvatar, w_.avatar()); } });
        return;
    }
    if (onButton) { auto f = onButton; f(k); }
}

// --- while the console thinks

void Frame::wait(Mask m, double number) {
    if (number < 0) return;
    asked_ = number;
    done_ = false;
    forced_ = false;
    since_ = 0;
    if (std::fabs(answered_ - asked_) < 1e-4) return;       // it was faster
    mask_ = m != Nothing;
    mask_Kind_ = m;
    mask();
}

void Frame::done() {
    done_ = true;
    if (!forced_ && std::fabs(answered_ - asked_) < 1e-4) force(false);
}

void Frame::force(bool shown, Mask m) {
    if (!shown) asked_ = answered_ = -1;
    done_ = false;
    forced_ = shown;
    since_ = 0;
    mask_ = shown;
    mask_Kind_ = m;
    mask();
}

void Frame::mask() {
    wait_->show(mask_);
    wait_->at("PromptInfo").show(mask_Kind_ == Full);
    wait_->at("BottomRightLoading").show(mask_Kind_ == Corner);
}

void Frame::tick(float dt) {
    pressed_ += dt;
    since_ += dt;
    // The original waits for ever when an answer gets lost; nobody has to start again here.
    if (mask_ && !forced_ && since_ > 12) { w_.kit.device.note("no answer from the console"); force(false); }
    const bool alone = !l_->deaf && !mask_;
    if (w_.kit.pad && alone && w_.kit.chosen() == nullptr && shownBack_) if (Node* n = button(StartGame)) w_.kit.choose(n);
}

// --- at the top right and above the buttons

void Frame::bar(bool shown) { bar_->show(shown && w_.isHost()); }

void Frame::toast() {
    if (toast_) return;
    toast_ = &others_->add(w_.kit.space.tree("prefabs/ui/mainmenu/noreadytoast"));
    toast_->s = {-1, 1, 1};
    toast_->p = {200, 140, 0};
    l_->time.after(4, [this] { toastOff(); });
}
void Frame::toastOff() { if (toast_) toast_->show(false); toast_ = nullptr; }

// --- "look at the TV"

void Frame::tv(Tv type) {
    Kit& k = w_.kit;
    if (type == type_) return;
    type_ = type;
    fast_ = false;
    if (type == Tv::None) { k.close(tv_); tv_ = nullptr; return; }
    if (!tv_) tv_ = &k.open("prefabs/ui/waitinghostpopup", true);
    Node& r = tv_->root;
    for (const char* n : {"QuitButton", "ChangeAvatarButton", "ChangeNameButton", "CloseNewsPageButton", "CloseCreditsButton", "SpeedUpCreditsButton", "CloseLeaderboardButton"}) r.at(n).show(false);
    Node& moving = r.at("Mask/Background");
    moving.trigger("begin");
    moving.trigger("start");
    r.at("LookTV_Light").show(type == Tv::EndOfRound);
    Node& text = r.at("Message");
    text.say("");
    if (type == Tv::News || type == Tv::NormalWithController || type == Tv::Leaderboard) text.word("UI_MOBILE_NEWS_LOOK_AT_TV_TIP");
    if (type == Tv::Credits) text.word("UI_MOBILE_CREDITS_LOOK_AT_TV_TIP");
    if (type == Tv::WaitingHost) text.word("UI_MOBILE_MENU_WAITING");
    if (type == Tv::WaitingHostFinishOnlineGame) text.word("UI_MOBILE_MENU_CANTJOININGAME");
    tv_->back = [this] {                                    // the button that is there, if any
        for (const char* n : {"QuitButton", "CloseNewsPageButton", "CloseCreditsButton", "CloseLeaderboardButton"}) { Node& b = tv_->root.at(n); if (b.visible() && b.tap) { w_.kit.press(b); return; } }
    };
    if (type == Tv::EndOfRound || type == Tv::Continue) {
        Node& q = r.at("QuitButton").show();
        if (type == Tv::Continue) { q.at("Label").word("UI_TRIIAL_BUTTON_CONTINUE"); q.at("Label").size = 90; }
        q.tap = [this] {
            w_.kit.play("ui_common_confirm");
            if (type_ == Tv::Continue) { w_.say(Pad::B); return; }
            w_.kit.question("PAUSE_QUIT_TITLE", "UI_MOBILE_PAUSE_QUIT_CONTENT", "PAUSE_QUIT_CONFIRM", "PAUSE_POP_CANCEL", [this] { w_.link.send(QuitMatch); });
        };
    }
}

void Frame::creditsSpeed() {
    fast_ = !fast_;
    tv_->root.at("SpeedUpCreditsButton/Label").word(fast_ ? "UI_MOBILE_CREDITS_RESUME_PLAY_TIP" : "UI_MOBILE_CREDITS_SPEEDUP_PLAY_TIP");
    w_.tell(Credits, "PL_MessageSyncCreditsOperation", Pad::None, [this](Data& d) { d.add("CurrentCreditsOperation", Data::choice("UNOPlayLink.PL_MessageSyncCreditsOperation+CreditsOperaion", fast_ ? 1 : 0)); });
}

void Frame::heard(int id, const Data& d) {
    Kit& k = w_.kit;
    switch (id) {
        case Answer: {
            const double n = d["CurrentAck"].number;
            if (n <= 0) break;
            answered_ = n;
            if (!forced_ && done_ && std::fabs(answered_ - asked_) < 1e-4) force(false);
            break;
        }
        case BackToMenu: case EnableLeave: case JoinOnline: case InvitationBad: force(false); break;
        case AcceptInvitation: force(true, Full); break;
        case LoadingMask: case WaitMask: force(d.kind == Data::Number ? d.asBool() : true, Corner); break;
        case News: if (!d["IsOpenNewsPage"].asBool() && type_ == Tv::News) tv(Tv::None); break;
        case NewsOpen:
            if (type_ != Tv::News) break;
            tv_->root.at("CloseNewsPageButton").show().tap = [this] {
                w_.kit.play("ui_common_cancel");
                const double n = w_.tell(News, "PL_MessageSyncNewsOperation", Pad::None, [](Data& d) { d.add("IsOpenNewsPage", false); });
                wait(Corner, n);
                tv(Tv::None);
                done();
            };
            k.choose(&tv_->root.at("CloseNewsPageButton"));
            break;
        case LeaderboardOpen:
            force(false);
            if (type_ != Tv::Leaderboard) break;
            tv_->root.at("CloseLeaderboardButton").show().tap = [this] { w_.kit.play("ui_common_cancel"); w_.link.send(Message::Leaderboard); if (boardOver) { auto f = boardOver; f(); } };
            k.choose(&tv_->root.at("CloseLeaderboardButton"));
            break;
        case CreditsOpen:
            if (type_ != Tv::Credits) break;
            tv_->root.at("CloseCreditsButton").show().tap = [this] { w_.kit.play("ui_common_cancel"); if (creditsOver) { auto f = creditsOver; f(); } };
            tv_->root.at("SpeedUpCreditsButton").show().tap = [this] { w_.kit.play("ui_common_tab"); creditsSpeed(); };
            tv_->root.at("SpeedUpCreditsButton/Label").word("UI_MOBILE_CREDITS_SPEEDUP_PLAY_TIP");
            k.choose(&tv_->root.at("CloseCreditsButton"));
            break;
        default: break;
    }
}

// --- those who wait

void Waiting::open() {
    Kit& k = w_.kit;
    if (l_) return;
    l_ = &k.open("prefabs/ui/globalwaitinghostpopup", true);
    title_ = "UI_MOBILE_MAINMENU_WAITING_HOST";
    Node& r = l_->root;
    r.at("CustomizationButton").tap = [this] {
        Person* me = w_.person(w_.link.self);
        if (me && me->ready) return;
        w_.kit.play("ui_common_tab");
        player_ = &openPlayer(w_, [this](bool ok) { player_ = nullptr; if (ok) { w_.link.send(MyName, w_.settings.name); w_.link.send(MyAvatar, w_.avatar()); } });
    };
    const auto ready = [this](bool on) {
        return [this, on] {
            w_.kit.play(on ? "ui_common_confirm" : "ui_common_cancel");
            if (Person* me = w_.person(w_.link.self)) me->ready = on;
            w_.link.send(MyReady, Data(on));
            refresh();
            w_.kit.choose(&l_->root.at(on ? "CancelReadyButton" : "ReadyButton"));
        };
    };
    r.at("ReadyButton").tap = ready(true);
    r.at("CancelReadyButton").tap = ready(false);
    r.at("ColorCard").trigger("start");
    k.choose(&r.at("ReadyButton"));
    refresh();
}

void Waiting::close() {
    if (!l_) return;
    Kit& k = w_.kit;
    k.close(player_);
    player_ = nullptr;
    Layer* l = l_;
    l_ = nullptr;
    l->deaf = true;
    l->root.at("ColorCard").trigger("end");
    l->time.after(0.25f, [&k, l] { k.close(l); });
}

void Waiting::title(const std::string& key) { title_ = key; refresh(); }

void Waiting::refresh() {
    if (!l_) return;
    Node& r = l_->root;
    Person* me = w_.person(w_.link.self);
    const bool ready = me && me->ready;
    r.at("TitleBg/Title").word(title_);
    r.at("ReadyIcon").show(ready);
    r.at("ReadyButton").show(!ready);
    r.at("CancelReadyButton").show(ready);
    r.at("CustomizationButton").alpha = ready ? 0.5f : 1;
    r.at("PlayerName").say(me ? me->name : w_.settings.name);
    showFace(w_, r.at("SelfInfo"), w_.link.self);
}

} // namespace uno
