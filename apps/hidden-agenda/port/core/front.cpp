#include "front.hpp"

#include <algorithm>
#include <cmath>

namespace agenda {

static const char* const kScreens[] = {"PublisherLegal", "SupermassiveLegal", "NotConnectedScreen", "NameEntryScreen", "Options", "ServerListScreen", "InGame",
                                       "HiddenAgendas", "GoldenHiddenAgenda_219", "GenericSync", "LogBook", "Extras", "ColourChoice", "NameEntryScreen", "", "", "",
                                       "PauseMenu", "QuitFromPause", "", "RoleChoiceCards", "TrustChoiceCards", "ReconnectScreen", "LogBook", "LogBook", "LogBook", "LogBook"};

// --- fingers ----------------------------------------------------------------

void Fingers::set(int i, bool down, Vec at) {
    if (i < 0 || i >= kMost) return;
    fingers_[i].down = down;
    if (down) fingers_[i].seen = at;
}

void Fingers::tick(float dt, Link& link, float height) {
    static constexpr float kStep = 0.033f, kFar = 50, kStraight = 25;
    if ((wait_ += dt) < kStep) return;
    wait_ = 0;
    float best = 0;
    int moved = -1;
    std::vector<int> swipes;
    for (int i = 0; i < kMost; ++i) {
        Finger& f = fingers_[i];
        if (f.down && !f.was) {
            f.now = f.last = f.start = f.seen;
            swipe_ = -1;
        } else if (f.down) {
            f.last = f.now;
            f.now = f.seen;
            const float dx = f.now.x - f.start.x, dy = f.now.y - f.start.y;
            if (std::fabs(dx) <= kStraight || std::fabs(dy) <= kStraight) {
                const int s = dx > kFar ? Right : dx < -kFar ? Left : dy > kFar ? Down : dy < -kFar ? Up : -1;
                if (s >= 0 && s != swipe_) { swipe_ = s; swipes.push_back(s); }
            }
        }
        f.was = f.down;
        if (!f.down) continue;
        const float dx = f.now.x - f.last.x, dy = f.now.y - f.last.y, d = dx * dx + dy * dy;
        if (d > best) { best = d; moved = i; }
    }
    if (moved >= 0) place_ = fingers_[moved].now; else swipe_ = any() ? swipe_ : -1;
    link.move(enabled && any(), place_.x, place_.y, 1080, height, moved);
    for (int s : swipes) if (onSwipe) onSwipe(s);
}

// --- the frame of all screens -----------------------------------------------

Front::Front(Theme& theme, Link& link, const std::map<int, std::string>& pictures) : theme_(theme), link_(link), pictures_(pictures) {
    root_ = Screen::make(theme, "FrontEnd");
    auto part = [&](const char* n) {
        Widget* w = root_->find(n);
        if (!w->screen) { w->screen = Screen::make(theme_, "-"); }      // a file from another version: nothing to see, but nothing breaks
        return w->screen.get();
    };
    title_ = part("NotConnectedScreen"); nameEntry_ = part("NameEntryScreen"); servers_ = part("ServerListScreen"); game_ = part("InGame");
    sync_ = part("GenericSync"); colours_ = part("ColourChoice"); pause_ = part("PauseMenu"); reconnect_ = part("ReconnectScreen"); book_ = part("LogBook");
    auto inner = [&](Screen* s, const char* n) { Widget* w = s->find(n); return w->screen ? w->screen.get() : s; };
    hold_ = inner(sync_, "HoldToContinue");
    score_ = inner(game_, "BigScoreTicker");
    flare_ = inner(game_, "TakeoverLensFlare");

    predictions_ = {part("PredictionChoiceCards"), &link.predictions, "holdOnPredictionCardDeal", "holdOnPredictionCardReturn", {}};
    roles_ = {part("RoleChoiceCards"), &link.roles, "holdOnRoleCardDeal", "holdOnRoleCardReturn", {}};
    trust_ = {part("TrustChoiceCards"), &link.trust, "holdOnTrustCardDeal", "holdOnTrustCardReturn", {}};
    for (Cards* c : {&predictions_, &roles_, &trust_}) {
        c->screen->onEvent = [this, c](const std::string& e) { cardsEvent(*c, e); };
        if (Screen* text = c->screen->part("CardChoiceText")) text->onEvent = [this](const std::string& e) { if (e == "CloseScreen") event(11); };
    }
    agenda_ = {part("HiddenAgendas"), false};
    golden_ = {part("GoldenHiddenAgenda_219"), true};
    for (Reveal* r : {&agenda_, &golden_}) {
        r->screen->onEvent = [this, r](const std::string& e) { if (e == "ReadyToFlip" && r->state == 2) revealTo(*r, 3); };
        r->screen->onFinished = [this, r](const std::string& a) {
            if (a == "CardFlip" && r->state == 4) revealTo(*r, 5);
            if (a == "CardOutro" && r->state == 6) {
                if (r->golden) link_.choosePrediction(0);
                revealTo(*r, 7);
            }
        };
    }
    game_->onEvent = [this](const std::string& e) { if (e == "HideLensFlare") game_->find("TakeoverLensFlare")->visibility = Hidden; };
    score_->onEvent = [this](const std::string& e) { if (e == "EndAnimation") { scoreMoves_ = false; shownScore_ = realScore_; } };
    fingers.onSwipe = [this](int s) { swipe(s); };

    // Buttons without a function in the released version.
    title_->find("OptionsButton")->visibility = title_->find("ExtrasButton")->visibility = Collapsed;
    title_->find("TextBlock_0")->visibility = title_->find("TextBlock_1")->visibility = Collapsed;
    // Invisible buttons that do nothing and would only catch the swipes.
    for (const char* n : {"HiddenAgendaReminder", "GoalReminder", "RoleReminder"}) game_->find(n)->visibility = Untouchable;
    sound("app_intro_music_1");
}

std::string Front::pictureOf(int n) const { auto it = pictures_.find(n); return it == pictures_.end() ? "blanksquare" : it->second; }

bool Front::interactive() const {
    return link_.interact || link_.roles.offered() || link_.newAgenda() || link_.predictions.offered() || link_.trust.offered();
}

void Front::event(int e) {
    auto lost = [&](State s) { enter(s); sound("app_sfx_gen_disconnect_2"); };
    switch (state_) {
        case PublisherLegal: if (e == 1) enter(SupermassiveLegal); break;
        case SupermassiveLegal: if (e == 1) enter(Title); break;
        case Title: if (e == 8) enter(known ? ServerList : NameEntry); else if (e == 12) enter(NameAgain); else if (e == 13) enter(LogBook); break;
        case NameEntry: if (e == 3) enter(ServerList); else if (e == 11) enter(Title); break;
        case NameAgain: if (e == 3 || e == 11) enter(Title); break;
        case ServerList: if (e == 11) enter(Title); else if (e == 15) enter(InGame); else if (e == 17) enter(Colours); else if (e == 16) lost(Title); break;
        case InGame:
            switch (e) {
                case 4: enter(GoldenAgenda); break;
                case 6: enter(HiddenAgendas); break;
                case 9: enter(Sync); break;
                case 13: enter(BookInGame); break;
                case 16: lost(Reconnect); break;
                case 22: enter(Pause); break;
                case 25: enter(RoleCards); break;
                case 26: enter(TrustCards); break;
                default: break;
            }
            break;
        case HiddenAgendas: if (e == 7 || e == 11) enter(InGame); else if (e == 16) lost(Reconnect); break;
        case GoldenAgenda: case RoleCards: case TrustCards: if (e == 5 || e == 11) enter(InGame); else if (e == 16) lost(Reconnect); break;
        case Sync: if (e == 10) enter(InGame); else if (e == 16) lost(Reconnect); break;
        case LogBook: if (e == 11) enter(Title); break;
        case Colours: if (e == 11) enter(ServerList); else if (e == 16) lost(ServerList); else if (e == 15) { enter(InGame); sound("app_sfx_gen_connect_2"); } break;
        case Pause: if (e == 11) enter(InGame); else if (e == 13) enter(BookPaused); else if (e == 16) lost(Reconnect); else if (e == 23) enter(QuitFromPause); break;
        case QuitFromPause: if (e == 11) enter(Pause); else if (e == 23) { enter(InGame); link_.quit(); } else if (e == 16) lost(Reconnect); break;
        case Reconnect: if (e == 11) enter(Title); else if (e == 13) enter(BookLost); else if (e == 15) enter(InGame); break;
        // Within the log book only the place to return to changes.
        case BookInGame: if (e == 11) enter(InGame); else if (e == 16) { state_ = BookLost; sound("app_sfx_gen_disconnect_2"); } else if (e == 22) state_ = BookPaused; break;
        case BookLost: if (e == 11) enter(Reconnect); else if (e == 15) state_ = BookInGame; break;
        case BookPaused: if (e == 11) enter(Pause); else if (e == 13) state_ = BookInGame; else if (e == 16) { state_ = BookPausedLost; sound("app_sfx_gen_disconnect_2"); } break;
        case BookPausedLost: if (e == 11) enter(Reconnect); else if (e == 15) state_ = BookPaused; break;
        default: break;
    }
}

void Front::enter(State s) {
    hide(state_, s);
    state_ = s;
    show(s);
}

void Front::hide(State from, State to) {
    Widget* w = root_->find(kScreens[from]);
    if (from == InGame) {
        const bool over = (to >= HiddenAgendas && to <= Sync) || to == RoleCards || to == TrustCards;
        if (over) { game_->find("InteractionIcons")->visibility = Hidden; return; }
        shownScore_ = realScore_ = 0;
        scoreMoves_ = false;
    }
    w->visibility = Collapsed;
    if (from == Sync) root_->find("InGame")->visibility = Collapsed;
    if (from == GoldenAgenda) golden_.active = predictions_.active = false;
    if (from == HiddenAgendas) agenda_.active = false;
    if (from == RoleCards) roles_.active = false;
    if (from == TrustCards) trust_.active = false;
    if (from == GoldenAgenda) root_->find("PredictionChoiceCards")->visibility = Collapsed;
    if (from == LogBook || from >= BookInGame) {
        if (!autoEnter_) {
            link_.readSynopsis();
            closePopup();
            book_->find("RulesPopup")->visibility = Collapsed;
        }
    }
    if ((from == NameEntry || from == NameAgain) && onSave) onSave();
}

void Front::show(State s) {
    if (s != PublisherLegal && s != SupermassiveLegal) root_->find("CarWindow")->visibility = SelfUntouchable;
    root_->find(kScreens[s])->visibility = SelfUntouchable;
    timer_ = 0;
    switch (s) {
        case Title: title_->play("Throb Glow", 0, true); break;
        case ServerList:
            clear(servers_->find("ServerListScrollBox"));
            servers_->find("ScanningText")->visibility = SelfUntouchable;
            serverTimer_ = -1;
            break;
        case InGame:
            fingers.enabled = true;
            game_->find("InteractionIcons")->visibility = SelfUntouchable;
            game_->play("Pulse", 0, true);
            realScore_ = shownScore_ = link_.score;
            scoreMoves_ = false;
            game_->find("CardReminder")->visibility = Collapsed;
            break;
        case HiddenAgendas: agenda_.active = true; agenda_.state = 0; revealTo(agenda_, 0); revealTo(agenda_, 1); break;
        case GoldenAgenda: golden_.active = true; golden_.state = 0; revealTo(golden_, 0); revealTo(golden_, 1); break;
        case RoleCards: startCards(roles_); break;
        case TrustCards: startCards(trust_); break;
        case Sync: holding_ = 0; holdingNow_ = false; break;
        case LogBook: case BookInGame: case BookLost: case BookPaused: case BookPausedLost:
            autoExit_ = !interactive();
            // Opened again by itself after a choice: as it was left.
            if (autoEnter_) { autoEnter_ = false; break; }
            bookRefresh_ = 0;
            tickBook(0);
            openTab(0);
            closePopup();
            reconnectIn_ = 5;
            fingers.enabled = false;
            break;
        default: break;
    }
}

// --- cards ------------------------------------------------------------------

void Front::startCards(Cards& c) {
    c.order.clear();
    for (int i = 1; i <= 6; ++i) {
        Widget* w = c.screen->find("SingleCard" + std::to_string(i));
        if (w->screen) { w->screen->number = i - 1; c.order.push_back(w); }
    }
    c.hinted = false;
    c.locked = c.active = true;
    fingers.enabled = false;
    if (Screen* text = c.screen->part("CardChoiceText")) for (const char* n : {"SwipeUpText", "SwipeLeftText"}) text->find(n)->colour[3] = 0;
    c.state = 0;
    cardsTo(c, 1);
}

void Front::cardsTo(Cards& c, int state) {
    c.state = state;
    Screen* text = c.screen->part("CardChoiceText");
    switch (state) {
        case 1:
            for (Widget* w : c.order) w->screen->play("SetOffScreen");
            link_.waitFor(c.deal);
            break;
        case 2:
            for (size_t i = 0; i < c.order.size(); ++i) {
                c.order[i]->slot.order = (int)(c.order.size() - 1 - i);
                c.order[i]->screen->play("AnimateOn", 1.5f + 0.25f * c.order[i]->screen->number);
            }
            c.locked = false;
            cardsTo(c, 3);
            break;
        case 3: if (text) text->play("IntroText"); break;
        case 4: c.screen->play("SwipeUpSuccess"); break;
        case 5: link_.waitFor(c.give); break;
        case 6: if (text) text->play("AnimateOff"); break;
        default: break;
    }
}

void Front::choose(Cards& c, int i) {
    if (&c == &predictions_) link_.choosePrediction(i); else if (&c == &roles_) link_.chooseRole(i); else link_.chooseTrust(i);
}

void Front::cardsEvent(Cards& c, const std::string& e) {
    if (c.order.empty()) return;
    Screen* front = c.order[0]->screen.get();
    Screen* text = c.screen->part("CardChoiceText");
    auto hint = [&] { if (!c.hinted && text) text->play("CrossfadeText"); c.hinted = true; };
    if (e == "MoveFrontCardToBack") toBack(c);
    else if (e == "SlideFrontCardOffLeft") { c.locked = true; front->play("AnimateLeft"); hint(); }
    else if (e == "SlideFrontCardOffRight") { c.locked = true; front->play("AnimateRight"); hint(); }
    else if (e == "SlideFrontCardUp") { c.locked = true; front->play("AnimateUp"); }
    else if (e == "ShowSlideFailAnim") { c.locked = true; front->play("AnimateUpFail"); }
    else if (e == "ClearInputLock") c.locked = false;
    else if (e == "PostPrediction") {
        c.locked = false;
        choose(c, front->number);
        if (text) text->play("AnimateOff");
    }
}

void Front::toBack(Cards& c) {
    const int count = (int)c.deck->cards.size();
    for (size_t tries = 0; tries < c.order.size(); ++tries) {
        std::rotate(c.order.begin(), c.order.begin() + 1, c.order.end());
        if (c.order[0]->screen->number < count) break;
    }
    for (size_t i = 0; i < c.order.size(); ++i) c.order[i]->slot.order = (int)(c.order.size() - 1 - i);
    c.locked = false;
}

// The cards behind the first one get the numbers that follow in the direction of the swipe.
void Front::number(Cards& c, int offset) {
    const int count = (int)c.deck->cards.size();
    if (!count) return;
    int next = offset + count + c.order[0]->screen->number;
    for (size_t i = 1; i < c.order.size(); ++i) {
        Screen* s = c.order[i]->screen.get();
        if (s->number >= count) continue;
        s->number = next % count;
        next = s->number + 1;
    }
}

void Front::swipe(int s) {
    for (Cards* c : {&predictions_, &roles_, &trust_}) {
        if (!c->active || c->locked || c->order.empty()) continue;
        if (s == Fingers::Up) { if (c->state == 3) cardsTo(*c, 4); }
        else if (s == Fingers::Left || s == Fingers::Right) {
            number(*c, s == Fingers::Left ? -1 : 1);
            c->screen->play(s == Fingers::Left ? "SwipeLeft" : "SwipeRight");
        }
    }
    if (s == Fingers::Up) for (Reveal* r : {&agenda_, &golden_}) if (r->active && r->state == 5) revealTo(*r, 6);
}

void Front::cardsTick(Cards& c) {
    if (!c.active) return;
    if (!link_.connected()) { event(16); return; }
    if (!link_.showPause) { event(11); link_.resetCards(); return; }
    if (c.state == 1 && !link_.waiting()) cardsTo(c, 2);
    else if (c.state == 5 && !link_.waiting()) cardsTo(c, 6);
}

void Front::revealTo(Reveal& r, int state) {
    r.state = state;
    Screen& s = *r.screen;
    switch (state) {
        case 0: case 1:
            for (const char* n : {"RevealButton", "DoneText", "CardFront", "CardBack"}) s.find(n)->visibility = Collapsed;
            fingers.enabled = false;
            if (state == 1) link_.waitFor(r.golden ? "holdOnPredictionCardDeal" : "holdOnCardDeal");
            break;
        case 2: s.play("CardIntro"); s.find("CardBack")->visibility = Visible; break;
        case 3: s.find("RevealButton")->visibility = Visible; break;
        case 4: s.play("CardFlip"); s.find("RevealButton")->visibility = Collapsed; break;
        case 5: s.find("DoneText")->visibility = Visible; break;
        case 6: s.play("CardOutro"); s.find("DoneText")->visibility = Collapsed; break;
        case 7:
            if (r.golden) { revealTo(r, 8); break; }
            if (link_.newAgenda()) link_.acknowledgeAgenda();
            link_.waitFor("holdOnCardReturn");
            break;
        case 8: event(r.golden ? 5 : 7); break;
        default: break;
    }
}

void Front::revealTick(Reveal& r) {
    if (!r.active) return;
    if (!link_.connected()) { event(16); return; }
    if (!link_.showPause) { event(11); link_.resetCards(); return; }
    if (r.state == 1 && !link_.waiting()) revealTo(r, 2);
    else if (r.state == 7 && !link_.waiting()) revealTo(r, 8);
}

// --- every picture ----------------------------------------------------------

void Front::tick(float dt, float height) {
    timer_ += dt;
    if (!theme_.chosen && !link_.language.empty() && theme_.language != link_.language) {
        std::string l = link_.language;
        std::replace(l.begin(), l.end(), '_', '-');
        if (theme_.texts.count(l)) theme_.language = l;
        link_.language = theme_.language;
    }
    fingers.tick(dt, link_, height);
    root_->tick(dt);
    switch (state_) {
        case PublisherLegal: case SupermassiveLegal: if (timer_ > 3) event(1); break;
        case ServerList: tickServers(dt); break;
        case InGame: tickInGame(dt); break;
        case HiddenAgendas: revealTick(agenda_); break;
        case GoldenAgenda: revealTick(golden_); break;
        case RoleCards: cardsTick(roles_); break;
        case TrustCards: cardsTick(trust_); break;
        case Sync:
            // The original stayed here for good when the game went away.
            if (!link_.connected()) { event(16); break; }
            if (holdingNow_ && (holding_ += dt) > 1.5f) { link_.acknowledgeSync(); holdingNow_ = false; event(10); }
            break;
        case Colours: if (link_.connected()) event(15); break;
        case Reconnect:
            if (link_.connected()) { event(15); break; }
            if (reconnectIn_ < 0) { link_.reconnect(); reconnectIn_ = 6; }
            reconnectIn_ -= dt;
            break;
        case Pause: if (!link_.connected() || !link_.pause) event(11); break;
        case LogBook: case BookInGame: case BookLost: case BookPaused: case BookPausedLost: tickBook(dt); break;
        default: break;
    }
    if (state_ != Reconnect) reconnectIn_ = state_ >= BookInGame ? reconnectIn_ : -1;
    bind();
}

void Front::tickServers(float dt) {
    if (link_.connected()) { event(15); return; }
    Widget *list = servers_->find("ServerListScrollBox"), *scanning = servers_->find("ScanningText"), *connecting = servers_->find("ConnectingText");
    const int count = (int)link_.servers().size();
    if (link_.canList()) {
        connecting->visibility = Collapsed;
        scanning->show(count <= 1);
        list->show(count > 1);
        if (count < (int)list->children.size()) clear(list);
        while ((int)list->children.size() < count) add(list, "ServerInformation", (int)list->children.size());
    } else {
        list->visibility = scanning->visibility = Collapsed;
        connecting->visibility = Untouchable;
    }
    // A single game is taken by itself after three seconds.
    if (count != 1 || !link_.canList()) { serverTimer_ = -1; return; }
    if (serverTimer_ == -1) serverTimer_ = 3;
    else if ((serverTimer_ -= dt) <= 0) {
        serverTimer_ = -1;
        const bool mine = link_.known(0);
        link_.choose(0);
        if (mine) link_.take(0); else event(17);
    }
}

void Front::tickInGame(float dt) {
    if (!link_.connected()) { event(16); return; }
    if (!link_.hasTakenOver) announced_ = false;
    else if (!announced_) {
        announced_ = true;
        game_->play("TakeoverTriggered");
        game_->find("TakeoverLensFlare")->visibility = SelfUntouchable;
        flare_->play("Main");
    }
    tickScore(dt);
    if (link_.pause == 1 || link_.pause == 2) { event(22); return; }
    if (autoEnter_ && !interactive()) { event(13); return; }
    if (link_.syncing()) { event(9); return; }
    if (link_.newAgenda()) { event(6); return; }
    if (link_.predictions.offered()) event(4);
    else if (link_.roles.offered()) event(25);
    else if (link_.trust.offered()) event(26);
}

void Front::tickScore(float dt) {
    if (link_.score != realScore_) {
        firstScore_ = realScore_;
        realScore_ = link_.score;
        if (!scoreMoves_) { score_->play("ScoreAnimation"); scoreMoves_ = true; scoreTime_ = 0; }
    }
    if (!scoreMoves_) return;
    scoreTime_ += dt;
    const float t = scoreTime_ / 1.5f;
    if (t > 1) { shownScore_ = realScore_; scoreMoves_ = false; return; }
    const float k = t < 0.5f ? 2 * t * t : 1 - 2 * (1 - t) * (1 - t);           // slow at both ends
    shownScore_ = (int)std::floor(firstScore_ + (realScore_ - firstScore_) * k);
}

// --- the log book -----------------------------------------------------------

Widget* Front::add(Widget* to, const char* what, int n) {
    auto w = std::make_unique<Widget>();
    w->kind = Kind::Screen;
    w->owner = to->owner;
    w->parent = to;
    w->visibility = SelfUntouchable;
    w->number = n;
    w->screen = Screen::make(theme_, what);
    w->screen->number = n;
    w->screen->root->parent = w.get();
    to->children.push_back(std::move(w));
    return to->children.back().get();
}

void Front::clear(Widget* w) { w->children.clear(); w->scroll = w->speed = 0; }

void Front::tickBook(float dt) {
    if (state_ == BookInGame || state_ == BookPaused) {
        if (!link_.connected()) { event(16); reconnectIn_ = 5; }
        else if (state_ == BookInGame && link_.pause) event(22);
        else if (state_ == BookPaused && !link_.pause) event(13);
        else if (state_ == BookInGame) {
            const bool busy = interactive();
            if (busy && autoExit_) { autoEnter_ = true; event(11); return; }
            if (!busy && !autoExit_) autoExit_ = true;
        }
    } else if (state_ == BookLost || state_ == BookPausedLost) {
        if (link_.connected()) event(15);
        else if ((reconnectIn_ -= dt) < 0) { link_.reconnect(); reconnectIn_ = 5; }
    }
    if ((bookRefresh_ -= dt) >= 0) return;
    bookRefresh_ = 1;
    for (int b = 0; b < 2; ++b) {
        Widget* grid = book_->find(b ? "RippleGrid" : "BiographyGrid");
        const int count = (int)link_.book[b].size();
        if (count < (int)grid->children.size()) clear(grid);
        while ((int)grid->children.size() < count) {
            const int i = (int)grid->children.size();
            Slot& s = add(grid, "LogBookEntry", i)->slot;
            s.column = i % 2;
            s.row = i / 2;
            s.h = 2;
            s.v = 0;
            for (float& p : s.pad) p = 20;
        }
    }
    Widget* plot = book_->find("SynopsisScroller");
    if (link_.synopsis.size() < plot->children.size()) clear(plot);
    while (plot->children.size() < link_.synopsis.size()) add(plot, "PlotSynopsisEntry", (int)plot->children.size());
    if (entryOpen_ && entry_ < (int)link_.book[entryBook_].size()) {
        Widget* body = book_->find("BioPopupScroller");
        const int count = (int)link_.book[entryBook_][entry_].body.size();
        if (count < (int)body->children.size()) clear(body);
        while ((int)body->children.size() < count) add(body, "LogBookParagraph", (int)body->children.size());
    }
}

void Front::openTab(int tab) {
    static const char* const pages[] = {"StorySynopsis", "Biographies", "Ripples", "RulesLines"};
    static const char* const marks[] = {"StoryTabActive", "BioTabActive", "ChoiceTabActive", "RulesTabActive"};
    for (int i = 0; i < 4; ++i) { book_->find(pages[i])->show(i == tab); book_->find(marks[i])->show(i == tab); }
    if (tab != 1 && tab != 2) return;
    const auto& list = link_.book[tab - 1];
    Widget *grid = book_->find(tab == 1 ? "BiographyGrid" : "RippleGrid"), *scroller = book_->find(tab == 1 ? "BiographyScroller" : "RippleScroller");
    for (size_t i = 0; i < list.size() && i < grid->children.size(); ++i)
        if (list[i].fresh) { if (scroller->h > 0) reveal(scroller, grid->children[i].get()); break; }
}

void Front::openEntry(Book b, int i) {
    if (i < 0 || i >= (int)link_.book[b].size() || link_.book[b][i].picture == 128) return;
    entryBook_ = b;
    entry_ = i;
    entryOpen_ = true;
    clear(book_->find("BioPopupScroller"));
    book_->find("BiographyPopup")->visibility = Visible;
    bookRefresh_ = 0;
    tickBook(0);
}

void Front::closePopup() {
    book_->find("BiographyPopup")->visibility = Collapsed;
    if (entryOpen_) link_.read(entryBook_, entry_);
    entryOpen_ = false;
}

Widget* Front::scroller() {
    if (state_ == ServerList) return servers_->find("ServerListScrollBox");
    if (state_ != LogBook && state_ < BookInGame) return nullptr;
    if (entryOpen_) return book_->find("BioPopupScroller");
    if (book_->find("RulesPopup")->shown()) return book_->find("RulesPopupScroller");
    if (book_->find("StorySynopsis")->shown()) return book_->find("SynopsisScroller");
    if (book_->find("Biographies")->shown()) return book_->find("BiographyScroller");
    if (book_->find("Ripples")->shown()) return book_->find("RippleScroller");
    return book_->find("RulesGridScroller");
}

// --- buttons ----------------------------------------------------------------

void Front::pressed(Widget* w) {
    if (!w->sound.empty()) sound(w->sound.c_str());
    if (w->owner == hold_ && w->name == "Button_0") { holdingNow_ = true; holding_ = 0; }
}

void Front::name(const std::string& typed) {
    if (state_ != NameEntry && state_ != NameAgain) return;
    size_t a = 0, b = typed.size();
    while (a < b && (unsigned char)typed[a] <= ' ') ++a;
    while (b > a && (unsigned char)typed[b - 1] <= ' ') --b;
    std::string s;
    int letters = 0;
    for (size_t i = a; i < b; ++i) {
        if (((unsigned char)typed[i] & 0xC0) != 0x80 && ++letters > 6) break;
        s += typed[i];
    }
    if (s.empty()) return;
    link_.playerName = s;
    known = true;
    event(3);
}

bool Front::released(Widget* w) {
    Screen* s = w->owner;
    const std::string& n = w->name;
    if (s == hold_) { holdingNow_ = false; return true; }
    if (s->name == "ColourChoiceButton") {
        if (s->number < (int)link_.server().seats.size() && link_.server().seats[s->number].free) link_.take(s->number);
    } else if (s->name == "ServerInformation") {
        const bool mine = link_.known(s->number);
        if (link_.choose(s->number)) { if (mine) link_.take(0); else event(17); }
    } else if (s->name == "LogBookEntry") {
        openEntry(state_ >= LogBook && book_->find("Ripples")->shown() ? Ripples : Biographies, s->number);
    } else if (s->name == "RulesEntry") {
        say(*book_, "RuleName", s->title.c_str());
        say(*book_, "RulesDescription", s->description.c_str());
        book_->find("RuleLargeImage")->brush.image = s->largePicture;
        book_->find("RulesPopupScroller")->scroll = 0;
        book_->find("RulesPopup")->visibility = Visible;
    } else if (s == title_) {
        if (n == "PlayButton") event(8); else if (n == "LogBookButton") event(13); else return false;
    } else if (s == nameEntry_) {
        if (n == "BackButton") event(11);
        else if (n == "NextButton") { if (!link_.playerName.empty()) name(link_.playerName); else if (onNameWanted) onNameWanted(); }
        else if (onNameWanted) onNameWanted();
    } else if (s == servers_ || s == colours_) {
        if (n == "BackButton") event(11);
    } else if (s == game_) {
        if (n == "TakeoverButton") { if (link_.canTakeOver()) link_.takeOver(); }
        else if (n == "PauseButton") link_.requestPause(true);
        else if (n == "LogBookButton") { autoEnter_ = false; event(13); }
        else return false;
    } else if (s == agenda_.screen || s == golden_.screen) {
        Reveal& r = s == agenda_.screen ? agenda_ : golden_;
        if (n == "RevealButton" && r.state == 3) revealTo(r, 4);
    } else if (s == pause_) {
        if (n == "BackButton") link_.requestPause(false); else if (n == "LogBookButton") event(13);
    } else if (s == reconnect_) {
        if (n == "BackButton") { link_.cancel(); event(11); } else if (n == "LogBookButton") event(13);
    } else if (s == book_) {
        if (n == "BackButton") event(11);
        else if (n == "ClosePopupButton") closePopup();
        else if (n == "CloseRulesButton") book_->find("RulesPopup")->visibility = Collapsed;
        else if (n == "StoryButton") openTab(0);
        else if (n == "BioButton") openTab(1);
        else if (n == "ChoiceButton") openTab(2);
        else if (n == "RulesButton") openTab(3);
    }
    return true;
}

void Front::back() {
    switch (state_) {
        case NameEntry: case NameAgain: case ServerList: case Colours: event(11); break;
        case Reconnect: link_.cancel(); event(11); break;       // the button for this is missing in the original
        case Pause: if (link_.pause == 1) link_.requestPause(false); break;
        case LogBook: case BookInGame: case BookLost: case BookPaused: case BookPausedLost:
            if (book_->find("RulesPopup")->shown()) book_->find("RulesPopup")->visibility = Collapsed;
            else if (entryOpen_) closePopup();
            else event(11);
            break;
        default: break;
    }
}

bool Front::accept() {
    switch (state_) {
        case PublisherLegal: case SupermassiveLegal: return true;
        case Title: event(8); return true;
        case NameEntry: case NameAgain: if (onNameWanted) onNameWanted(); return true;
        case Sync: holdingNow_ = true; holding_ = 0; return true;
        case HiddenAgendas: case GoldenAgenda: {
            Reveal& r = state_ == HiddenAgendas ? agenda_ : golden_;
            if (r.state == 3) revealTo(r, 4); else if (r.state == 5) revealTo(r, 6);
            return true;
        }
        case RoleCards: case TrustCards: swipe(Fingers::Up); return true;
        default: return false;
    }
}

void Front::menu() {
    if (state_ == InGame) { if (link_.showPause) link_.requestPause(true); }
    else if (state_ == Pause) { if (link_.pause == 1) link_.requestPause(false); }
    else if (state_ == NameEntry || state_ == NameAgain) name(link_.playerName);
}

void Front::takeOver() { if (state_ == InGame && link_.canTakeOver()) link_.takeOver(); }

void Front::logBook() {
    if (state_ == InGame) autoEnter_ = false;
    if (state_ == InGame || state_ == Pause || state_ == Reconnect) event(13);
}

// --- what the widgets show --------------------------------------------------

static std::string upper(const std::string& s);

void Front::bindCard(Screen& s, bool visible) {
    if (!visible) return;
    std::string title, text, time, points, player;
    const Card* c = nullptr;
    if (s.isAgenda) { title = upper(link_.agendaTitle); text = link_.agendaText; points = std::to_string(link_.agendaValue); }
    else if (s.isGoal || s.isPrediction) {
        c = link_.predictions.card(s.number);
        if (c) { title = s.isGoal ? c->text : upper(c->title); text = s.isGoal ? "" : c->text; points = std::to_string(c->value); time = s.isGoal ? "" : c->difficulty; }
    } else if (s.isRole) { c = link_.roles.card(s.number); if (c) { title = upper(c->title); text = c->text; } }
    else if (s.isTrust) { c = link_.trust.card(s.number); if (c) player = c->title; }
    s.set("TextBlock_1", title);
    s.set("TextBlock_0", text);
    s.set("TextBlock_2", time);
    s.set("TextBlock_3", points);
    s.set("PlayerName", player);
    s.find("Score")->show(s.isAgenda || s.isGoal || s.isPrediction);
    s.find("Image")->brush.image = s.isGoal ? "Card_Face_Golden_Agenda" : s.isTrust ? "Card_Face_Trust" : "Card_Face_Hidden_Agenda";
    s.find("Image_1")->colour = s.isTrust && c ? Tint{{c->colour.r, c->colour.g, c->colour.b, c->colour.a}} : Tint{{0, 0, 0, 0}};
    say(s, "TextBlock_6", "REWARD");
    say(s, "TextBlock_5", "TIMETOCOMPLETI");
}

void Front::bind() {
    const Link& l = link_;
    auto on = [](Screen* s, const char* n, bool yes, int as = SelfUntouchable) { s->find(n)->show(yes, as); };

    if (said_ != theme_.language) {             // texts that do not change by themselves
        said_ = theme_.language;
        say(*title_, "TextBlock_169", "JOINGAME");
        say(*title_, "TextBlock_3", "WIFI_WARNING");
        say(*title_, "TextBlock_2", "PRIVACYPOLICY");
        say(*title_, "TextBlock_118", "LICENSE");
        say(*title_, "TextBlock_6", "PRIVACYSETTINGS");
        // These led to pages on the internet and to the consent of the original application.
        for (const char* n : {"Privacybutton", "LicenseButton", "PrivacySettingsButton"}) title_->find(n)->visibility = Collapsed;
        say(*nameEntry_, "TextBlock_1", "ONLYTHEFIRST6");
        say(*nameEntry_, "EnterName_Title", "ENTERYOURNAME");
        nameEntry_->find("TextBlock_0")->colour = {{1, 1, 1, 1}};
        say(*servers_, "ScanningText", "SCANNINGFORGAM");
        say(*servers_, "ConnectingText", "CONNECTING");
        say(*colours_, "TextBlock_0", "CHOOSEACOLOUR");
        say(*colours_, "ConnectingText", "CONNECTING");
        say(*reconnect_, "ConnectingText", "PLEASEWAIT");
        say(*pause_, "TextBlock_0", "PAUSED");
        say(*book_, "TextBlock_0", "LOGBOOK");
        say(*book_, "TextBlock_7", "PLOT");
        say(*book_, "BioHeader", "BIOGRAPHIES");
        say(*book_, "TextBlock_1", "RIPPLEEVENTS");
        say(*book_, "TextBlock_4", "RULES");
        say(*book_, "TextBlock_637", "CLOSE");
        for (Reveal* r : {&agenda_, &golden_}) { say(*r->screen, "DoneText", "SWIPEUPWHENRE"); say(*r->screen, "TextBlock_4", "TAPTOREVEAL"); }
        for (Cards* c : {&predictions_, &roles_, &trust_})
            if (Screen* t = c->screen->part("CardChoiceText")) { say(*t, "SwipeUpText", "SWIPEUPTOCHOO"); say(*t, "SwipeLeftText", "SWIPELEFT_RIGHT"); }
        say(*game_, "TextBlock_306", "TAKEOVERS");
        say(*game_, "TextBlock_5", "HIDDENAGENDA");
        say(*game_, "TextBlock_4", "GOLDENAGENDA");
        say(*game_, "TakeoverNotificationText", "TAKEN_OVER_TEXT");
        say(*score_, "Score", "SCORE");
        for (auto& c : book_->find("RulesGrid")->children) if (c->screen) {
            say(*c->screen, "MainTitle", c->screen->title.c_str());
            c->screen->find("Image_0")->brush.image = c->screen->picture;
        }
        const std::string& t = theme_.language;
        root_->part("CarWindow")->find("Logo")->brush.image = std::string("false_witness_logo_") +
            (t == "ja-JP" ? "japanese" : t == "pl-PL" ? "polish" : t == "ru-RU" ? "russian" : t == "es-ES" ? "spanish" : "en");
    }

    const bool looking = state_ == ServerList && !(servers_->find("ConnectingText")->visibility == Collapsed && servers_->find("ScanningText")->visibility == Collapsed);
    auto wait = [](Widget* w, bool yes) {
        if (yes && !w->shown() && w->screen) w->screen->play("card", 0, true);
        w->show(yes, Untouchable);
    };
    wait(servers_->find("loadingicon_54"), looking);
    wait(reconnect_->find("loadingicon_C_54"), state_ == Reconnect);

    if (state_ == NameEntry || state_ == NameAgain) nameEntry_->set("TextBlock_0", l.playerName);
    if (state_ == ServerList)
        for (auto& c : servers_->find("ServerListScrollBox")->children) {
            const int i = c->number;
            if (i >= (int)l.servers().size()) continue;
            const Server& s = l.servers()[i];
            c->screen->set("TextBlock_5", s.name);
            c->screen->set("TextBlock_6", s.game);
            say(*c->screen, "TextBlock_0", "CONNECT");
            std::string players = theme_.say("CURRENT_MAX_PLAYERS");
            auto put = [&](const std::string& what, size_t n) { const size_t at = players.find(what); if (at != std::string::npos) players.replace(at, what.size(), std::to_string(n)); };
            put("$[Current]", (size_t)std::count_if(s.seats.begin(), s.seats.end(), [](const Seat& o) { return !o.free; }));
            put("$[Maximum]", s.seats.size());
            c->screen->set("TextBlock_7", players);
        }
    if (state_ == Colours) {
        const bool busy = !l.canList();
        on(colours_, "ConnectingText", busy);
        on(colours_, "ColourList", !busy);
        for (const char* n : {"ColourChoiceButton", "ColourChoiceButton_1", "ColourChoiceButton_2", "ColourChoiceButton_3", "ColourChoiceButton_C_0", "ColourChoiceButton_C_1"}) {
            Screen* b = colours_->part(n);
            if (!b) continue;
            const auto& seats = l.server().seats;
            const bool is = b->number < (int)seats.size() && seats[b->number].free;
            b->find("CanvasPanel_0")->visibility = is ? Visible : Hidden;
            if (is) { const Colour& c = seats[b->number].colour; b->find("Border_1")->colour = b->find("Border_3")->colour = {{c.r, c.g, c.b, c.a}}; }
        }
    }

    // The game: also behind the cards.
    if (root_->find("InGame")->shown()) {
        on(game_, "HorizontalBox_0", l.takeovers > 0, Visible);
        game_->set("TextBlock_1", l.takeovers ? std::to_string(l.takeovers) + "x" : "");
        on(game_, "TakeoverHighlight", l.canTakeOver());
        on(game_, "TakeoverButton", l.showPause, Visible);
        on(game_, "PauseButton", l.showPause, Visible);
        const bool touching = fingers.any(), icon = l.interact && !touching;
        for (const char* n : {"Touch_Icon", "Outer_Ring", "Inner_Ring"}) on(game_, n, icon || fingerBefore_, Untouchable);
        fingerBefore_ = icon;
        on(game_, "TextBlock_12", !l.interact, Untouchable);
        game_->set("TextBlock_12", l.hint);
        on(game_, "HintCanvas", l.interact);
        game_->set("TextBlock_0", l.hintTitle);
        game_->set("TextBlock_2", l.hint);
        game_->find("HintIcon")->brush.image = pictureOf(l.hintPicture);
        game_->find("HintIcon")->brush.w = game_->find("HintIcon")->brush.h = 128;
        on(game_, "LogBookHighlight", l.anythingFresh());
        on(game_, "AgendaBorder", l.agendaKnown());
        game_->set("TextBlock_11", upper(l.agendaTitle) + "\n" + l.agendaText);
        on(game_, "GoldenAgendaBorder", l.predictions.held());
        if (const Card* c = l.predictions.current()) game_->set("TextBlock_9", upper(c->title) + "\n" + c->text);
        on(game_, "RoleBorder", l.roles.held());
        if (const Card* c = l.roles.current()) { game_->set("TextBlock_3", upper(c->title)); game_->set("TextBlock_7", c->text); }
        for (const char* n : {"Border_0", "Score"}) on(score_, n, l.showScore);
        score_->set("TextBlock_10", std::to_string(shownScore_));
        score_->find("Border_0")->content = {{1, 1, 1, 1}};
    }

    for (Cards* c : {&predictions_, &roles_, &trust_}) {
        if (!c->active) continue;
        for (Widget* w : c->order) {
            const bool is = w->screen->number < (int)c->deck->cards.size();
            w->show(is, Untouchable);
            bindCard(*w->screen, is);
        }
    }
    for (Reveal* r : {&agenda_, &golden_}) if (r->active) if (Screen* card = r->screen->part("SingleCard")) bindCard(*card, true);

    if (state_ == Sync) hold_->find("ProgressBar_0")->percent = std::clamp(holding_ / 1.5f, 0.f, 1.f);
    if (state_ == Pause) {
        on(pause_, "BackButton", l.pause == 1, Visible);
        pause_->set("HintText", l.hint);
        on(pause_, "LogBookHighlight", l.anythingFresh());
    }
    if (state_ == Reconnect) on(reconnect_, "LogBookHighlight", l.anythingFresh());

    if (state_ == LogBook || state_ >= BookInGame) {
        on(book_, "BioHighlight", l.fresh(Biographies));
        on(book_, "ChoiceHighlight", l.fresh(Ripples));
        for (int b = 0; b < 2; ++b)
            for (auto& c : book_->find(b ? "RippleGrid" : "BiographyGrid")->children) {
                if (c->number >= (int)l.book[b].size()) continue;
                const Entry& e = l.book[b][c->number];
                c->screen->set("MainTitle", e.title);
                c->screen->find("Image_0")->brush.image = pictureOf(e.picture);
                c->screen->find("Image_16")->show(e.fresh);
            }
        auto paragraph = [&](Screen& s, const std::string& text, bool fresh, bool first) {
            s.root->visibility = SelfUntouchable;
            // The first one has no gap above it.
            s.find("Border_1")->show(!first);
            Widget* box = s.find("Border_0");
            box->brush.tint = {{1, 1, 1, fresh ? 1.f : 0.f}};
            box->brush.w = box->brush.h = 32;
            for (float& m : box->brush.margin) m = 0.5f;
            Widget* t = s.find("TextBlock_0");
            t->text = text;
            t->colour = fresh ? Tint{{0, 0, 0, 1}} : Tint{{1, 1, 1, 1}};
        };
        for (auto& c : book_->find("SynopsisScroller")->children)
            if (c->number < (int)l.synopsis.size()) paragraph(*c->screen, l.synopsis[c->number].text, l.synopsis[c->number].fresh, c->number == 0);
        if (entryOpen_ && entry_ < (int)l.book[entryBook_].size()) {
            const Entry& e = l.book[entryBook_][entry_];
            book_->set("Name", e.title);
            book_->set("Subtitle", e.subtitle);
            book_->find("Image_0")->brush.image = pictureOf(e.picture);
            for (auto& c : book_->find("BioPopupScroller")->children)
                if (c->number < (int)e.body.size()) paragraph(*c->screen, e.body[c->number].text, e.body[c->number].fresh, c->number == 0);
        }
    }
}

// Titles of cards are written in capitals.
static std::string upper(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = (unsigned char)s[i], d = i + 1 < s.size() ? (unsigned char)s[i + 1] : 0;
        if (c < 0x80) { out += (char)(c >= 'a' && c <= 'z' ? c - 32 : c); continue; }
        if (c < 0xC0 || c >= 0xE0 || (d & 0xC0) != 0x80) { out += (char)c; continue; }
        unsigned u = (c & 31u) << 6 | (d & 63u);
        ++i;
        if ((u >= 0xE0 && u <= 0xFE && u != 0xF7) || (u >= 0x3B1 && u <= 0x3C9 && u != 0x3C2) || (u >= 0x430 && u <= 0x44F)) u -= 32;
        else if (u == 0xFF) u = 0x178;
        else if (u == 0x3AC) u = 0x386;
        else if (u >= 0x3AD && u <= 0x3AF) u -= 37;
        else if (u == 0x3CC) u = 0x38C;
        else if (u == 0x3CD || u == 0x3CE) u -= 63;
        else if (u >= 0x450 && u <= 0x45F) u -= 80;
        else if (u != 0x131 && u != 0x138 && u != 0x149 && ((u >= 0x100 && u <= 0x137) || (u >= 0x14A && u <= 0x177) || (u >= 0x218 && u <= 0x21B))) u &= ~1u;
        else if ((u >= 0x139 && u <= 0x148) || (u >= 0x179 && u <= 0x17E)) u -= u % 2 == 0;
        else if (u == 0x131) { out += 'I'; continue; }
        out += (char)(0xC0 | u >> 6);
        out += (char)(0x80 | (u & 63));
    }
    return out;
}

} // namespace agenda
