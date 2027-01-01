// The menus that are no fan of cards.
#include "menu.hpp"

#include <algorithm>
#include <cmath>

namespace uno {

static double lean(Menu& m, float x, float y = 0) { return m.w.lean(x, y); }

// An arrow gets small for a moment when it is touched.
static void nudge(Timeline& time, Node& n, float to = 0.8f) {
    const V3 s = n.s;
    time.run(0.1f, [&n, s, to](float t) { n.s = s * (1 + (to - 1) * t); });
    time.run(0.1f, [&n, s, to](float t) { n.s = s * (to + (1 - to) * t); }, [&n, s] { n.s = s; }, 0.1f);
}

// --- the decks

namespace {

constexpr Theme kShelf[5] = {Theme::Classic, Theme::Rabbids, Theme::Rayman, Theme::JustDance, Theme::Winter};
constexpr int kBit[4] = {2, 1, 0, 3};

class Decks : public Page {
public:
    Decks(Menu& menu, Node& root) : Page(menu), root_(root), shelf_(menu.k.space.data("tables")["ThemePickerContainer"]) {
        Node& places = root.kid("PlaceHolder");
        static const char* const names[5] = {"Pos_m2", "Pos_m1", "Pos_0", "Pos_1", "Pos_2"};
        if (m.k.slim) for (auto& c : root.kids) if (c->name != "SpawnedCardDecks") c->p.y += 0.4f;
        for (int i = 0; i < 5; ++i) { const Node& n = places.kid(names[i]); spots_[i] = {n.p, n.q, n.s.x}; if (m.k.slim) spots_[i].p.y += 0.4f; }
        Node& decks = root.kid("SpawnedCardDecks");
        for (int i = 0; i < 5; ++i) {
            const Json& t = shelf_.items()[(size_t)i];
            Node& d = decks.empty("Deck");
            d.mesh = t["ThemeDeck"].asInt();
            d.materials = {t["ThemeMat"].asInt()};
            deck_[i] = &d;
            d.alpha = 0;
            lock_[i] = &d.add(m.k.space.tree("prefabs/ui/menu_themepicker/spawnedprefabs/lock"));
        }
        fan_ = &root.kid("Theme4CardsRoot");
        for (int i = 0; i < 4; ++i) card_[i] = &fan_->kid("TC" + std::to_string(3 - i));
        frame_ = &root.kid("Collisions");
        folded_ = &root.kid("FoldedSpecialCardsCollision");
        cards_ = &root.kid("CardsCollisions");
        for (Node* n : {frame_, folded_, cards_}) n->on = false;
        frame_->at("Arrows/left").tap = [this] { turn(-1); };
        frame_->at("Arrows/right").tap = [this] { turn(1); };
        // The boxes of the original have no picture for the arrows here; the old ones do.
        for (const char* n : {"left_old", "right_old"}) { Node& a = frame_->at(n); a.on = true; a.s = {2.4f, 2.4f, 1}; a.p.x = a.p.x < 0 ? -175.f : 175.f; a.p.y = 40; }
        frame_->at("left_old").tap = frame_->at("Arrows/left").tap;
        frame_->at("right_old").tap = frame_->at("Arrows/right").tap;
        frame_->kid("CardDeck").tap = [this] { confirm(); };
        for (int i = 0; i < 4; ++i) {
            folded_->kid("TC" + std::to_string(i)).tap = [this] { unfold(); };
            cards_->kid("card" + std::to_string(i + 1)).tap = [this, i] { card(i); };
        }
    }
    ~Decks() override { if (effect_) effect_->show(false); }

    void opened() override {
        m.deck(false);
        for (int i = 0; i < 5; ++i) {
            const int place = (i + 2) % 5 - 2;              // Classic in the middle
            put(i, place, place ? (place < 0 ? -1.f : 1.f) : 0);
        }
        Node& middle = *deck_[0];
        const V3 from{4.68f, -2.71f, -1.58f}, to = spots_[2].p;
        const Quat q = middle.q;
        middle.alpha = 1;
        busy_ = true;
        time.run(0.4f, [&middle, from, to, q](float t) { t = ease::out(t); middle.p = mix(from, to, t); const float s = 0.8f + 0.2f * t; middle.s = {s, s, s}; middle.q = q; });
        time.run(0.25f, [this](float t) { for (int i = 1; i < 5; ++i) { const int p = (i + 2) % 5 - 2; deck_[i]->alpha = (2 - std::abs(p)) / 2.f * t; deck_[i]->p.x = spots_[p + 2].p.x + (p < 0 ? -1 : 1) * (1 - t); } }, [this] { busy_ = false; select(); }, 0.4f);
    }

    float close(bool forward) override {
        busy_ = true;
        m.cover("");
        leaveTheme();
        for (Node* n : {frame_, folded_, cards_}) n->on = false;
        time.run(forward ? 0.25f : 0.5f, [this](float t) { for (Node* d : deck_) d->alpha = std::min(d->alpha, 1 - t); });
        return forward ? 0.27f : 0.52f;
    }

    void press(Frame::Kind k) override { if (k == Frame::Next) { if (open_) m.w.say(Pad::A); else confirm(); } }
    void back() override {
        if (busy_) return;
        if (open_) fold(); else Page::back();
    }
    bool pad(Button b) override {
        if (busy_) return true;
        const bool l = b == Button::Left, r = b == Button::Right;
        if (open_) {
            if (l || r) { const int n = chosen_ + (r ? 1 : -1); if (n >= 0 && n < 4) card(n); return true; }
            if (b == Button::Accept) { if (m.k.chosen() && m.k.chosen()->visible()) return false; card(chosen_); return true; }
            return false;
        }
        if (l || r) { m.k.choose(nullptr); turn(r ? 1 : -1); return true; }
        if (b == Button::Up && special()) { unfold(); return true; }
        if (b == Button::Accept) { if (m.k.chosen() && m.k.chosen()->visible() && m.frame->button(Frame::Customization) == m.k.chosen()) return false; confirm(); return true; }
        return false;
    }
    void heard(int id, const Data& d) override {
        if (id == ThemeData || id == StorePaid) {
            if (id == StorePaid) for (int i = 0; i < 5; ++i) if ((int)kShelf[i] == d.asInt(-1) && i != now_ && !busy_ && !open_) { now_ = i; for (int j = 0; j < 5; ++j) put(j, (j - i + 7) % 5 - 2, 0); }
            if (!busy_) { if (open_) marks(); else select(); }
        }
    }
    bool finger(Phase p, float x, float) override {         // a swipe turns the shelf
        if (p == Phase::Down) { from_ = x; swiped_ = false; return false; }
        if (open_ || busy_) return false;
        const float d = (x - from_) / m.k.space.window().h;
        if (p == Phase::Move && std::fabs(d) > 0.12f && !swiped_) { swiped_ = true; turn(d < 0 ? 1 : -1); }
        return swiped_;
    }

private:
    struct Spot { V3 p; Quat q; float s = 1; };
    const Json& theme() const { return shelf_.items()[(size_t)now_]; }
    bool has(int i) const { return kShelf[i] == Theme::Classic || kShelf[i] == Theme::Rabbids || m.w.bought[(int)kShelf[i]]; }
    bool special() const { return !theme()["ThemeCards"].items().empty(); }

    void put(int i, int place, float aside) {
        const Spot& s = spots_[place + 2];
        deck_[i]->p = s.p + V3{aside, 0, 0};
        deck_[i]->q = s.q;
        deck_[i]->s = {s.s, s.s, s.s};
        deck_[i]->alpha = aside != 0 ? 0 : (2 - std::abs(place)) / 2.f;
        lock_[i]->show(!has(i));
    }

    void text(const std::string& tree, bool logo) {
        Node& at = root_.kid(logo ? "SpawnedLogo" : "SpawnedIntro");
        at.clear();
        if (tree.empty()) return;
        Node& n = at.add(m.k.space.tree("item/" + tree));
        n.alpha = 0;
        time.run(0.25f, [&at, &n](float t) { if (!at.kids.empty() && at.kids[0].get() == &n) n.alpha = t; });
    }
    void count(Node& intro) {
        Node* l = intro.find("label_2");
        if (!l) return;
        int n = 0;
        for (int i = 0; i < 4; ++i) n += m.w.active[(int)kShelf[now_]] >> kBit[i] & 1;
        l->say(m.k.words("UI_TP_03_ACTIVE_THEME_CARD") + " (" + std::to_string(n) + "/4)");
        l->show(has(now_) && special());
    }
    void marks() {
        const Json& cards = theme()["ThemeCards"];
        for (int i = 0; i < 4 && i < (int)cards.items().size(); ++i) {
            const bool on = m.w.active[(int)kShelf[now_]] >> kBit[i] & 1;
            card_[i]->mesh = cards.items()[(size_t)i]["ThemeCardPairs"].items()[on ? 0 : 1].asInt();
            card_[i]->materials = {theme()["ThemeMat"].asInt()};
            card_[i]->at("Yes").show(on);
        }
    }

    void select() {
        const Json& t = theme();
        const bool mine = has(now_);
        text(t["NGUILogo"].asString(), true);
        text(t[mine || t["NGUIThemeIntroLocked"].asString().empty() ? "NGUIThemeIntroUnlocked" : "NGUIThemeIntroLocked"].asString(), false);
        if (!root_.kid("SpawnedIntro").kids.empty()) count(*root_.kid("SpawnedIntro").kids[0]);
        m.cover(t["ThemeBg"].asString());
        m.line->paint(kShelf[now_]);
        fan_->show(special());
        if (special()) marks();
        frame_->on = true;
        folded_->on = special() && mine;
        cards_->on = false;
        m.frame->buttons({{Frame::Customization, "UI_BUTTON_CUSTOMIZED"}, {Frame::Next, mine ? "UI_MOBILE_HUD_NEXTPLAYER" : "UI_TEASER_POPUP_TIP_BUY"}});
        const std::string light = t["OpeningSFX"].asString();
        if (!effect_ && !light.empty()) { effect_ = &m.ground->add(m.k.space.tree("item/" + light)); effect_->trigger("star"); }
    }
    void leaveTheme() {
        text("", true);
        text("", false);
        fan_->on = false;
        if (effect_) {
            Node* e = effect_;
            effect_ = nullptr;
            e->trigger("end");
            m.l->time.run(0.25f, [e](float t) { e->alpha = 1 - t; }, [e] { e->show(false); });
        }
    }

    void turn(int by) {
        if (busy_ || open_) return;
        busy_ = true;
        m.k.play("ui_common_tab");
        nudge(time, frame_->at(by < 0 ? "left_old" : "right_old"));
        m.frame->wait(Frame::Blind, lean(m, by * 0.5f));
        leaveTheme();
        frame_->at("Arrows").show();
        folded_->on = false;
        const int before = now_;
        now_ = (now_ + by + 5) % 5;
        time.run(0.5f, [this, before, by](float t) {
            const float e = ease::round(t);
            for (int i = 0; i < 5; ++i) {
                const int a = (i - before + 7) % 5 - 2, b = a - by;
                lock_[i]->show(!has(i));
                if (b < -2 || b > 2) { put(i, t < 0.5f ? a : -a, 0); continue; }
                const Spot &x = spots_[a + 2], &y = spots_[b + 2];
                deck_[i]->p = mix(x.p, y.p, e);
                deck_[i]->q = mix(x.q, y.q, e);
                const float s = x.s + (y.s - x.s) * e;
                deck_[i]->s = {s, s, s};
                deck_[i]->alpha = ((2 - std::abs(a)) * (1 - e) + (2 - std::abs(b)) * e) / 2;
            }
        }, [this] { busy_ = false; select(); });
        time.after(0.783f, [this] { m.frame->done(); });
    }

    void confirm() {
        if (busy_ || open_) return;
        m.k.play("ui_common_confirm");
        const double n = m.w.say(Pad::A);
        if (!has(now_)) return;                             // the console opens its shop
        m.w.theme = kShelf[now_];
        m.frame->wait(Frame::Corner, n);
        m.next();
    }

    std::string step(const std::string& s) const { return m.k.slim ? s + "_h" : s; }
    void unfold() {
        if (busy_ || open_ || !special() || !has(now_)) return;
        busy_ = open_ = true;
        m.k.play("ui_choose_card");
        m.frame->wait(Frame::Blind, m.w.say(Pad::X));
        frame_->on = folded_->on = false;
        fan_->trigger(step("open"));
        m.frame->buttons({{Frame::Next, "UI_OPTION_OK"}});
        m.frame->back(true);
        Node& logo = root_.kid("SpawnedLogo");
        text("", false);
        time.run(0.25f, [this, &logo](float t) {
            Node& d = *deck_[now_];
            d.p = mix(spots_[2].p, {0, 1.5f, spots_[2].p.z}, t);
            const float s = 1 - 0.6f * t;
            d.s = {s, s, s};
            for (int i = 0; i < 5; ++i) if (i != now_) deck_[i]->alpha = std::min(deck_[i]->alpha, 0.5f * (1 - t));
            if (!logo.kids.empty() && !logo.kids[0]->kids.empty()) { Node& l = *logo.kids[0]->kids[0]; l.p.y = 80 * t; const float z = 1 - 0.3f * t; l.s = {z, z, z}; }
        });
        time.after(0.5f, [this] { busy_ = false; cards_->on = true; chosen_ = 0; choose(0); m.frame->done(); });
    }
    void choose(int i) {
        chosen_ = i;
        fan_->trigger(step("tc" + std::to_string(3 - i) + "_selected"));
        text(theme()["ThemeCards"].items()[(size_t)i]["NGUIThemeCardIntro"].asString(), false);
    }
    void card(int i) {
        if (busy_ || !open_) return;
        if (i != chosen_) {
            m.k.play("ui_choose_card");
            m.w.tell(PickThemeCard, "PL_MessageThemePicker", Pad::None, [i](Data& d) { d.add("ConsoleThemeCardsData", Data()).add("ThemeBoughtState", Data()).add("CurrentSelectThemeCardIndex", i); });
            choose(i);
            return;
        }
        m.k.play("ui_common_confirm");
        m.w.say(Pad::A);
        int& bits = m.w.active[(int)kShelf[now_]];
        bits ^= 1 << kBit[i];
        fan_->trigger(step("tc" + std::to_string(3 - i) + (bits >> kBit[i] & 1 ? "_able" : "_disable")));
        marks();
    }
    void fold() {
        busy_ = true;
        m.k.play("ui_common_cancel");
        m.frame->wait(Frame::Blind, m.w.say(Pad::B));
        cards_->on = false;
        fan_->trigger(step("close"));
        time.run(0.25f, [this](float t) {
            Node& d = *deck_[now_];
            d.p = mix({0, 1.5f, spots_[2].p.z}, spots_[2].p, t);
            const float s = 0.4f + 0.6f * t;
            d.s = {s, s, s};
            for (int i = 0; i < 5; ++i) if (i != now_) { const int p = (i - now_ + 7) % 5 - 2; deck_[i]->alpha = (2 - std::abs(p)) / 2.f * t; }
        }, [this] { busy_ = open_ = false; select(); m.frame->back(true); m.frame->done(); });
    }

    Node& root_;
    const Json& shelf_;
    Spot spots_[5];
    Node *deck_[5], *lock_[5], *card_[4], *fan_, *frame_, *folded_, *cards_, *effect_ = nullptr;
    int now_ = 0, chosen_ = 0;
    bool busy_ = true, open_ = false, swiped_ = false;
    float from_ = 0;
};

// --- the rules of a match

constexpr const char* kRules[6] = {"Stacking", "7-0", "Jump-In", "Force Play", "Free Wild Draw Four", "Draw-to-Match"};
constexpr int kScores[4] = {0, 200, 300, 500};

class Setup : public Page {
public:
    Setup(Menu& menu, Node& root, bool online) : Page(menu), root_(root) {
        (void)online;
        if (m.k.slim) root.p.y += 0.25f;
        Rules& r = m.w.rules;
        r.pairs = m.id().compare(0, 3, "2v2") == 0;
        for (int i = 0; i < 6; ++i) {
            rule_[i] = &root.at(std::string("Houserules/") + kRules[i]);
            rule_[i]->at("Text").say(m.k.words("UI_MATCHSETUP_MENU_OPTION_0" + std::to_string(i + 1) + "_TITLE"));
            rule_[i]->tap = [this, i] { tap(i); };
        }
        Node& s = root.at("Set Score Limit");
        s.tap = [this] { if (now_ >= 0) { pick(-1); } };
        arrows(s.at("GeneralArrowSwitcher"), [this](int by) { score(by); });
        root.at("DefaultButton").tap = [this] { usual(); };
        lock_ = &root.at("UnlockPanel/Container");
        root.at("UnlockPanel/Background").tap = [this] { m.k.play("ui_common_confirm"); m.w.say(Pad::RightShoulder); };
        refresh();
    }
    void opened() override {
        m.deck(true);
        m.frame->buttons({{Frame::Customization, "UI_BUTTON_CUSTOMIZED"}, {Frame::StartGame, "UI_MOBILE_HUD_NEXTPLAYER"}});
        m.k.choose(m.frame->button(Frame::StartGame));
    }
    void press(Frame::Kind k) override {
        if (k != Frame::StartGame) return;
        m.frame->wait(Frame::Corner, m.w.say(Pad::A));
        m.frame->back(false);
        m.next();                                           // the console opens the room
    }
    bool pad(Button b) override { if (b == Button::Extra) { usual(); return true; } return false; }
    void heard(int id, const Data&) override { if (id == SetupData) { now_ = m.w.rules.picked; refresh(); } }

private:
    bool locked(int i) const { return i == 2 && m.w.rules.jumpInLocked; }
    void send(int i) {
        m.w.tell(PickRule, "PL_MessageMatchSetup", Pad::None, [i](Data& d) {
            d.add("IsCollaborate", false).add("IsJumpInLock", true).add("IsCanShowCardHint", false);
            for (const char* n : {"CurrentScoreLimitData", "CurrentStackingData", "CurrentSevenZeroData", "CurrentJumpInData", "CurrentForcePlayData", "CurrentWildDraw4Data", "CurrentDraw2MatchData"}) d.add(n, -1);
            d.add("CurrentSelectHouseRuleIndex", i).add("currentTipName", "").add("CurrentSelectedTheme", Data::byte(0)).add("CurrentThemeCardIdx", Data::byte(0));
        });
    }
    void pick(int i) { now_ = i; m.k.play("ui_common_tab"); send(i); refresh(); }
    void tap(int i) {
        if (m.frame->busy()) return;
        if (i != now_) pick(i); else m.k.play("ui_common_tab");
        const double n = m.w.say(Pad::A);
        if (!locked(i)) m.w.rules.on[i] = !m.w.rules.on[i];
        wait(n);
        refresh();
    }
    void wait(double n) { m.frame->wait(Frame::Blind, n); time.after(0.03f, [this] { m.frame->done(); }); }
    void score(int by) {
        if (m.frame->busy()) return;
        if (now_ >= 0) pick(-1); else m.k.play("ui_common_tab");
        int at = 0;
        for (int i = 0; i < 4; ++i) if (kScores[i] == m.w.rules.score) at = i;
        m.w.rules.score = kScores[(at + by + 4) % 4];
        wait(lean(m, by * 0.5f));
        refresh();
    }
    bool plain() const { bool p = m.w.rules.score == 0; for (int v : m.w.rules.on) p = p && !v; return p; }
    void usual() {
        if (plain() || m.frame->busy()) return;
        m.k.play("ui_common_cancel");
        m.w.say(Pad::Y);
        m.w.rules.score = 0;
        for (int& v : m.w.rules.on) v = 0;
        refresh();
    }
    void refresh() {
        const Rules& r = m.w.rules;
        for (int i = 0; i < 6; ++i) {
            const bool on = r.on[i] != 0, here = now_ == i;
            Node& n = *rule_[i];
            n.kid("Enable").show(on && !here);
            n.kid("HighlightEnable").show(on && here);
            n.kid("Disable").show(!on && !here);
            n.kid("HighlightDisable").show(!on && here);
            n.kid("Check").show(on);
            n.kid("Lock").show(locked(i));
        }
        root_.at("Set Score Limit/glow").hidden = now_ >= 0;
        root_.at("GeneralArrowSwitcher/Text").say(r.score ? std::to_string(r.score) : m.k.words("UI_MATCHSETUP_MENU_TIP_ONE_ROUND"));
        root_.at("Description/Label").say(m.k.words("UI_MATCHSETUP_MENU_OPTION_0" + std::to_string(now_ < 0 ? 7 : now_ + 1) + "_DES"));
        root_.at("DefaultButton").alpha = plain() ? 0.5f : 1;
        const bool buy = locked(now_);
        if (buy != buy_) {
            buy_ = buy;
            const float from = lock_->p.x, to = buy ? -585.f : -1050.f;
            time.run(0.2f, [this, from, to](float t) { const float e = t < 0.9f ? t / 0.9f * 1.05f : 1.05f - (t - 0.9f) * 0.5f; lock_->p.x = from + (to - from) * e; });
        }
    }
    Node& root_;
    Node *rule_[6], *lock_;
    int now_ = -1;
    bool buy_ = false;
};

// --- the options

class Help : public Page {
public:
    Help(Menu& menu, Node& root) : Page(menu), root_(root) {
        if (m.k.slim) root.p.y += 0.4f;
        const std::string& id = m.id();
        m.deck(false);
        if (id == "helpoption_display") settings();
        else if (id == "helpoption_credits") { m.line->one("UI_HELPOPTIONS_05_HEADER"); }
        else book();
    }
    void opened() override {
        if (m.id() != "helpoption_credits") return;
        m.frame->tv(Tv::Credits);
        m.frame->creditsOver = [this] { over(); };
    }
    void back() override {
        m.frame->wait(Frame::Corner, m.w.say(Pad::B));
        m.previous();
    }
    void press(Frame::Kind k) override {
        if (k != Frame::DefaultSetting || m.frame->busy()) return;
        m.w.say(Pad::Y);
        m.k.play("ui_common_cancel");
        Options& o = m.w.options;
        o.voice = o.hint = 0;
        o.music = o.sound = 1;
        if (!o.languages.empty()) o.language = o.languages[0].first;
        refresh();
    }
    void heard(int id, const Data&) override {
        if (id == OptionData && m.id() == "helpoption_display") refresh();
        if (id == CreditsEnd) over();
    }
    bool finger(Phase p, float x, float y) override {
        if (book_) return book_->finger(p, x, y);
        if (m.id() != "helpoption_display") return false;
        return slide(p, x, y);
    }
    void tick(float dt) override { if (book_) book_->tick(dt); }
    bool pad(Button b) override {
        if (book_) return book_->pad(b);
        // The bars for the volume go with left and right once they are chosen.
        if (b == Button::Left || b == Button::Right) for (const char* n : {"Music", "Sound"}) if (m.k.chosen() == &bar(n)) { volume(n, std::clamp(value(n) + (b == Button::Right ? 0.05f : -0.05f), 0.f, 1.f)); return true; }
        return false;
    }

private:
    void over() {
        if (gone_) return;
        gone_ = true;
        m.frame->tv(Tv::None);
        back();
    }
    void book() {
        const int kind = m.id().find("houserules") != std::string::npos ? 0 : m.id().find("special") != std::string::npos ? 2 : 1;
        static const char* const names[3] = {"HouseRule", "ClassicRule", "SpecialRule"};
        static const char* const titles[3] = {"UI_TUTORIAL_HOUSE_OPTION_HEADER", "UI_TUTORIAL_RULEBOOK_HEADER", "UI_HELPOPTIONS_04_OPTIOND_TITLE"};
        m.line->one(titles[kind]);
        root_.at("TutorialContainer").show();
        Node& box = root_.at(std::string("TutorialContainer/") + names[kind] + "Container").show();
        book_ = std::make_unique<RuleBook>(m.k, *box.kids[0], kind, [this](int by) {
            m.w.tell(PickOption, "PL_MessageHelpOption", Pad::None, [by](Data& d) { operation(d, by, "", -1); });
        });
    }
    static void operation(Data& d, int by, const std::string& name, float value) {
        d.add("AllLocalizationLanguages", Data()).add("CurrentLanguageValue", -1).add("CurretnMusicValue", Data::real(-1)).add("CurrentSoundValue", Data::real(-1));
        d.add("CurrentUNOVoiceValue", -1).add("CurrentUNOCardHintValue", -1).add("CurrentVoiceChatValue", -1).add("CurretnCameraChatValue", -1);
        d.add("IsEnableCameraChat", false).add("IsEnableVoiceChat", false).add("CurrentOperation", by > 0 ? 1 : by < 0 ? 0 : -1);
        d.add("CurrentOperateObjName", name.empty() ? Data() : Data(name)).add("CurrentProgressBarValue", Data::real(value));
    }

    Node& row(const std::string& n) { return root_.at("SettingContainer/Settings").kid(n); }
    Node& bar(const std::string& n) { return row(n).kid("ProgressBar"); }
    float& value(const std::string& n) { return n == "Music" ? m.w.options.music : m.w.options.sound; }
    void settings() {
        m.line->one("UI_HELPOPTIONS_02_HEADER");
        root_.at("SettingContainer").show();
        for (const char* n : {"Language", "Voice", "CardHint"}) arrows(row(n).at("GeneralArrowSwitcher"), [this, n](int by) { change(n, by); });
        for (const char* n : {"Music", "Sound"}) { bar(n).tap = [] {}; bar(n).each([](Node& x) { x.hidden = false; }); }
        for (const char* n : {"Language", "Music", "Sound", "Voice", "CardHint"}) row(n).at("glow").show(false);
        refresh();
    }
    void change(const std::string& n, int by) {
        if (m.frame->busy()) return;
        m.k.play("ui_common_tab");
        Options& o = m.w.options;
        m.w.tell(PickOption, "PL_MessageHelpOption", Pad::None, [&](Data& d) { operation(d, by, n, -1); });
        if (n == "Voice") o.voice = o.voice == 1 ? 0 : 1;
        if (n == "CardHint") o.hint = o.hint == 1 ? 0 : 1;
        if (n == "Language" && !o.languages.empty()) {
            const int count = (int)o.languages.size();
            int at = 0;
            for (int i = 0; i < count; ++i) if (o.languages[(size_t)i].first == o.language) at = i;
            o.language = o.languages[(size_t)((at + by + count) % count)].first;
        }
        refresh();
    }
    void volume(const std::string& n, float v) {
        v = std::round(v * 20) / 20;
        if (std::fabs(v - value(n)) < 0.01f) return;
        value(n) = v;
        m.w.tell(PickOption, "PL_MessageHelpOption", Pad::None, [&](Data& d) { operation(d, 0, n, v); });
        refresh();
    }
    bool slide(Phase p, float x, float y) {
        const View v = m.k.view(*m.l);
        if (p == Phase::Down) { held_.clear(); for (const char* n : {"Music", "Sound"}) if (m.k.space.over(bar(n), v, x, y)) held_ = n; }
        if (held_.empty()) return false;
        const Rect r = m.k.space.bounds(bar(held_), v);     // 500 wide, the bar itself 390
        volume(held_, std::clamp((x - r.x - r.w * 0.11f) / (r.w * 0.78f), 0.f, 1.f));
        if (p == Phase::Up) held_.clear();
        return true;
    }
    void refresh() {
        const Options& o = m.w.options;
        for (const char* n : {"Music", "Sound"}) {
            const float v = std::clamp(value(n), 0.f, 1.f);
            Node& b = bar(n);
            Node& f = b.kid("forground");
            f.w = std::max(1.f, 386 * v);
            f.p.x = -193 + 193 * v;
            f.show(v > 0);
            b.kid("forground_head").show(v > 0);
            b.kid("forground_Thumb").p.x = -190 + 380 * v;
            b.kid("Thumb").say(std::to_string((int)std::lround(v * 100)));
        }
        std::string language;
        for (auto& l : o.languages) if (l.first == o.language) language = l.second;
        row("Language").at("GeneralArrowSwitcher/Text").say(m.k.words(language));
        row("Voice").at("GeneralArrowSwitcher/Text").say(m.k.words(o.voice == 1 ? "UI_HELPOPTIONS_03_OPTIONE_CHOICEB" : "UI_HELPOPTIONS_03_OPTIONE_CHOICEA"));
        row("CardHint").at("GeneralArrowSwitcher/Text").say(m.k.words(o.hint == 1 ? "UI_OPTION_ON" : "UI_OPTION_OFF"));
        const bool usual = o.voice <= 0 && o.hint <= 0 && o.music > 0.99f && o.sound > 0.99f && (o.languages.empty() || o.language == o.languages[0].first);
        if (usual == changed_) { changed_ = !usual; if (usual) m.frame->buttons({}); else m.frame->buttons({{Frame::DefaultSetting, "UI_MAIN_MENU_DEFAULT"}}); }
    }
    Node& root_;
    std::unique_ptr<RuleBook> book_;
    std::string held_;
    bool gone_ = false, changed_ = false;
};

// --- the medals: the TV shows them and the phone turns their pages

class MedalPage : public Page {
public:
    MedalPage(Menu& menu, Node& root) : Page(menu), root_(root) {
        m.deck(false);
        root.at("MissionPanel").q = {};
        root.at("TypeContainer").show(false);
        Node& panel = root.at("MissionPanel");
        panel.p = {0.6f, 0, 0};
        auto label = std::make_unique<Node>();
        label->kind = Node::Label;
        label->w = 900;
        label->h = 500;
        label->size = 64;
        label->depth = 3;
        label->word("UI_MOBILE_NEWS_LOOK_AT_TV_TIP");
        panel.add(std::move(label));
        Node& arrowsNode = root.at("ArrowContainer");
        arrowsNode.p = {-3, 0.7f, 0};
        arrowsNode.at("UpArrow").tap = [this] { turn(-1); };
        arrowsNode.at("DownArrow").tap = [this] { turn(1); };
    }
    void opened() override { m.frame->buttons({{Frame::DefaultSetting, "UI_TITLE_MENU_TIP_SET_FAV"}}); }
    void press(Frame::Kind k) override { if (k == Frame::DefaultSetting) m.w.say(Pad::A); }
    bool pad(Button b) override { if (b == Button::Up || b == Button::Down) { turn(b == Button::Up ? -1 : 1); return true; } return false; }
private:
    void turn(int by) { m.k.play("ui_common_tab"); nudge(time, root_.at(by < 0 ? "UpArrow" : "DownArrow")); lean(m, 0, by * 0.5f); }
    Node& root_;
};

// --- what can be bought

class Shop : public Page {
public:
    Shop(Menu& menu, Node& root) : Page(menu), root_(root) {
        m.deck(false);
        root.at("BackGroundDescription").show(false);
        Node& list = root.at("ScrollView");
        list.q = {};
        static const Theme all[3] = {Theme::Rayman, Theme::JustDance, Theme::Winter};
        for (int i = 0; i < 3; ++i) {
            Node& b = list.empty("Theme");
            b.kind = Node::Sprite;
            b.picture = "Common/big_btn_normal";
            b.type = 1;
            b.w = 560;
            b.h = 150;
            b.p = {-20, 170.f - i * 190, 0};
            b.box = true;
            b.reach[0] = b.w; b.reach[1] = b.h;
            Node& t = b.empty("Name");
            t.kind = Node::Label;
            t.w = 470; t.h = 56; t.size = 44; t.depth = 1;
            t.say(m.k.words(all[i] == Theme::Rayman ? "UI_DLC_01_RAYMAN_TITLE" : all[i] == Theme::JustDance ? "UI_DLC_01_JUSTDANCE_TITLE" : "UI_DLC_01_WINTER_TITLE"));
            b.tap = [this, i] { pick(i); };
            item_[i] = &b;
        }
        pick(0, true);
    }
    void tick(float dt) override {
        // The console says what is there; it is asked until it does.
        since_ += dt;
        if (!known_ && since_ > 0.5f) { since_ = 0; m.w.link.send(DlcInfo); }
    }
    void press(Frame::Kind k) override { if (k == Frame::Next) m.w.say(Pad::A); }
    void back() override { m.frame->wait(Frame::Corner, m.w.say(Pad::B)); m.previous(); }
    void heard(int id, const Data& d) override {
        if (id == DlcInfo) { known_ = true; for (auto& t : d["ThemeLicensed"].pairs()) { const int i = t.first.asInt(-1); if (i >= 0 && i < 5) m.w.bought[i] = t.second.asBool(); } pick(now_, true); }
        if (id == StorePaid) pick(now_, true);
    }
private:
    void pick(int i, bool quiet = false) {
        static const Theme all[3] = {Theme::Rayman, Theme::JustDance, Theme::Winter};
        if (!quiet && i == now_) { if (!m.w.bought[(int)all[i]]) m.w.say(Pad::A); return; }
        now_ = i;
        if (!quiet) { m.k.play("ui_common_tab"); m.w.link.send(DlcPick, Data(i)); }
        for (int j = 0; j < 3; ++j) item_[j]->colour = j == i ? Colour{1, 1, 1, 1} : Colour{0.62f, 0.62f, 0.68f, 1};
        static const char* const ground[3] = {"DLC_Atlas/Rayman", "DLC_Atlas/JustDance", "GameBgUI/game_bg_Winter"};
        static const char* const text[3] = {"UI_DLC_01_RAYMAN_DES", "UI_DLC_01_JUSTDANCE_DES", "UI_DLC_01_WINTER_DES"};
        root_.at("BackGroundItem1").picture = ground[i];
        root_.at("BackGroundItem2").show(false);
        root_.at("PreViewItem").show(i == 0);
        Node& t = root_.at("PreViewText");
        t.say(m.k.words(text[i]));
        t.h = 200;
        if (m.w.bought[(int)all[i]]) m.frame->buttons({}); else m.frame->buttons({{Frame::Next, "UI_TEASER_POPUP_TIP_BUY"}});
    }
    Node& root_;
    Node* item_[3];
    int now_ = -1;
    bool known_ = false;
    float since_ = 1;
};

} // namespace

std::unique_ptr<Page> themePage(Menu& m, Node& r) { return std::make_unique<Decks>(m, r); }
std::unique_ptr<Page> setupPage(Menu& m, Node& r, bool online) { return std::make_unique<Setup>(m, r, online); }
std::unique_ptr<Page> helpPage(Menu& m, Node& r) { return std::make_unique<Help>(m, r); }
std::unique_ptr<Page> medalPage(Menu& m, Node& r) { return std::make_unique<MedalPage>(m, r); }
std::unique_ptr<Page> shopPage(Menu& m, Node& r) { return std::make_unique<Shop>(m, r); }

// --- the pages with the rules

RuleBook::RuleBook(Kit& k, Node& book, int kind, std::function<void(int)> turned) : k_(k), book_(book), kind_(kind), turned_(std::move(turned)) {
    pages_ = kind == 0 ? 5 : 3;
    book_.at("LeftArrow").tap = [this] { turn(-1); };
    book_.at("RightArrow").tap = [this] { turn(1); };
    show();
}

void RuleBook::turn(int by) {
    if (page_ + by < 0 || page_ + by >= pages_) return;
    page_ += by;
    k_.play("ui_common_tab");
    if (turned_) turned_(by);
    show();
}

bool RuleBook::pad(Button b) {
    if (b == Button::Left || b == Button::Right) { turn(b == Button::Left ? -1 : 1); return true; }
    if ((b == Button::Up || b == Button::Down) && scroll_.content) { scroll_.show(scroll_.content->p.y + (b == Button::Down ? 120 : -120)); return true; }
    return false;
}

void RuleBook::show() {
    Node& place = book_.kid("Page");
    place.clear();
    scroll_ = Scroller();
    const std::string folder = "prefabs/ui/mainmenu/help&option/";
    if (kind_ == 0) {
        static const struct { const char *text, *step; } all[5] = {{"01", "Stacking2"}, {"01", "Stacking4"}, {"02", "Seven"}, {"02", "Zero"}, {"03", "JumpIn"}};
        Node& n = place.add(k_.space.tree(folder + "tutorialhouserulepage"));
        n.p = {-266, 150, 0};
        n.at("LabelTitle").say(k_.words(std::string("UI_TUTORIAL_HOUSE_OPTION_") + all[page_].text + "_TITLE"));
        n.at("LabelContent").say(k_.words(std::string("UI_TUTORIAL_HOUSE_OPTION_") + all[page_].text + "_DES"));
        book_.at("Tutorial").trigger(all[page_].step);
    } else {
        Node& n = place.add(k_.space.tree(folder + (kind_ == 1 ? "tutorialclassicrulepage" : "tutorialspecialrulepage") + std::to_string(page_ + 1)));
        n.p = {-298, 132, 0};
        Node& c = n.kid("Content");
        // The view is 430 high; the panel cuts what its content pushes out.
        float low = 0;
        for (auto& x : c.kids) x->each([&](Node& y) { if (y.kind == Node::None) return; float at = 0; for (Node* z = &y; z != &c; z = z->parent) at += z->p.y; low = std::min(low, at - y.h / 2); });
        auto inner = std::make_unique<Node>();
        inner->name = "Inner";
        Node& in = *inner;
        for (auto& x : c.kids) { x->parent = &in; in.kids.push_back(std::move(x)); }
        c.kids.clear();
        c.add(std::move(inner));
        c.box = false;
        scroll_.content = &in;
        scroll_.least = 0;
        scroll_.most = std::max(0.f, -low - 215 + 20);
        Node& bar = n.kid("ScrollBar");
        bar.show(false);
    }
    Node& tips = book_.kid("PageTurnTips").show();
    tips.clear();
    for (int i = 0; i < pages_; ++i) {
        Node& d = tips.add(k_.space.tree(i == page_ ? "prefabs/ui/pageturntips/selectedpage" : "prefabs/ui/pageturntips/unselectedpage"));
        d.p = {(i - (pages_ - 1) / 2.f) * d.w * 1.6f, 0, 0};
    }
    book_.at("LeftArrow").show(page_ > 0);
    book_.at("RightArrow").show(page_ + 1 < pages_);
}

} // namespace uno
