#include "match.hpp"
#include "hand.hpp"
#include "menu.hpp"

#include <algorithm>
#include <cmath>

namespace uno {

namespace {
enum class State { Deal, Out, Play, Draw, Challenge, ChallengeOrStack, Stack, JumpIn, JumpSaid, Choose, Keep, KeepSpecial, Skip, Swap, Over };
enum { Top, Right, Bottom, Left };                          // the places at the table

const V3 kBottom{0, -1.47f, -0.24f}, kFar{0, 6, 0}, kPile{0, 7, 10.97f}, kKeep{-0.09f, 0.55f, -1.25f}, kDeck{-4.48f, 2.22f, 3.56f}, kOther{0, 0, -1.13f};
const Quat kFlat{1, 0, 0, 0}, kDeckTurn{-0.234f, 0.229f, -0.443f, -0.835f}, kKeepTurn{0.981f, -0.069f, -0.103f, -0.147f};

// What lies over what. Within one of these the distance decides, as in the original.
enum { OverArrow = 1, OverDeck = 2, OverMask = 3, OverHand = 10, OverTable = 300, OverChoice = 400, OverTop = 500, OverShown = 600, OverText = 1000, OverTv = 1100 };

struct Who { int type = 1, uid = -1, team = 0; std::string name, head; };
struct Hand {
    int place = -1;
    bool mine = false, shown = false;
    State state = State::Deal;
    std::vector<Card*> cards;
    Card* picked = nullptr;
    int open = 0;                                           // the colour that is spread when there are many cards
};
}

struct Match::Inside {
    World& w;
    Kit& k;
    Waiting& waiting;
    const bool lesson;
    bool dropIn, ready = false, started = false;
    float waited = 0;
    Layer* l;
    Node *game, *table, *backUi, *middleUi, *viewUi, *topUi, *tvUi, *mask, *background, *deck, *deckMesh, *finger, *drawBox, *stackBox, *hintButton, *arrows[2];
    std::unique_ptr<Cards> all;
    Lie lie;
    Who who[4];
    Hand hands[3];                                          // mine, that of the partner, and that of somebody whose cards are shown
    Card *pile = nullptr, *under = nullptr, *keep = nullptr, *challenged = nullptr, *dragged = nullptr;
    Node *popup = nullptr, *wild = nullptr, *seven = nullptr, *hint = nullptr, *about = nullptr, *texts[3] = {};
    bool wildIsJoker = false, sevenIsEscape = false, wildOpen = false;
    bool pairs = false, showsPartner = false, clockwise = true, arrowShown = false, yourTurn = false, callOpen = false, challengeOpen = false, deckShown = true, mayDrag = false;
    bool canDraw = false, canKeepStack = false, hasRules = false;
    std::vector<int> playable, allowed;                     // numbers of cards
    int lastColour = 4, jump = 255, masks = 0, round = 0, buzz = 0, next = -1;
    Kind stackKind = Kind::Draw2;
    float buzzWait = 0, hintTime = -1, deckTime = -1, notMine = 0, deckLight = 1;
    Tv tv = Tv::None;
    Layer *pause = nullptr, *book = nullptr, *wait = nullptr, *lessonLayer = nullptr, *score = nullptr;
    std::unique_ptr<RuleBook> rules;
    std::unique_ptr<Menu> options;
    std::vector<int> choice;                                // of the lesson: the cards that may be played now
    int step = 0, stepDone = 0;

    Inside(World& world, Waiting& waits, bool drop, bool teach) : w(world), k(world.kit), waiting(waits), lesson(teach), dropIn(drop), l(&world.kit.open("match/GameScene")), lie(world.kit.wide) {
        Node& r = l->root;
        game = &r.at("GameManager");
        l->camera = &r.at("Cameras/Depth_Camera_Front");
        game->at("PlaceHolders").show(false);
        background = &game->add(k.space.tree("prefabs/ingame/player"));
        background->at("PlayerInfoView").show(false);
        background->at("WhichPlayerName").show(false);
        static const char* const grounds[6] = {"Classic", "Rayman", "Rabbids", "JustDance", "Winter", "Classic"};
        background->at("Background/bg").picture = std::string("GameBgUI/game_bg_") + grounds[(int)w.theme];
        mask = &background->at("MaskSprite");
        mask->layer = OverMask;
        mask->show(false);
        table = &game->empty("Table");
        all = std::make_unique<Cards>(w, *table);

        for (const char* n : {"GameBackUI/MainPlayerInfo/Portrait/HUD", "GameBackUI/PlayerTurnInfo/CurrentPlayer/Portrait/HUD", "GameBackUI/PlayerTurnInfo/NextPlayer/Portrait/HUD"}) game->at(n).layer = 1;
        Node& turn = game->at("TurnDirectionArrow");
        turn.layer = OverArrow;
        for (int i = 0; i < 2; ++i) {
            arrows[i] = &turn.add(k.space.tree(i ? "theme/common/arrow/arrows_02" : "theme/common/arrow/arrows_01"));
            arrows[i]->s = arrows[i]->s * (1 / 0.6f);
            arrows[i]->show(false);
        }
        deck = &game->add(k.space.tree("theme/common/carddeck/drawcard"));
        deck->p = kDeck;
        deck->q = kDeckTurn;
        deck->layer = OverDeck;
        deckMesh = &deck->at("DrawCard/DrawCard");
        for (Node* n : {deckMesh->find("DrawCard")}) if (n) deckMesh = n;
        const auto& looks = k.space.data("tables")["draw"].items();
        if ((size_t)w.theme < looks.size()) deckMesh->materials = {looks[(size_t)w.theme].asInt()};
        finger = &deck->at("Finger");
        finger->show(false);

        backUi = &game->at("GameBackUI");
        backUi->layer = OverTable;
        for (const char* n : {"DrawCardPad", "StackDraw2KeepPad", "StackDraw4KeepPad", "StackDraw4Keep"}) backUi->kid(n).show(false);
        drawBox = &backUi->kid("DrawCard");
        stackBox = &backUi->kid("StackDraw2Keep");
        drawBox->tap = [this] { if (!deckShown) return; chooseDraw(); middle("begin"); callOpen = false; };
        stackBox->tap = [this] { keepStack(); };
        backUi->at("MainPlayerInfo/PauseButton").tap = [this] { k.play("ui_common_tab"); askPause(); };
        Node& mine = game->at("MainPlayerUI");
        mine.layer = OverTable;
        hintButton = &mine.at("CardHint");
        hintButton->tap = [this] { useHint(); };
        middleUi = &game->at("MainPlayerMiddleUI");
        middleUi->layer = OverChoice;
        middleUi->at("CallUNO/CallUNO").tap = [this] { callUno(); };
        middleUi->at("ChallengeUNO/ChallengeUNO").tap = [this] { challengeUno(); };
        viewUi = &game->at("GameMiddleUI");
        viewUi->layer = OverTable;
        viewUi->at("ShowMainPlayer/Button/ShowMainPlayer").tap = [this] { view(false); };
        viewUi->at("ShowPartnerPlayer/Button/ShowPartnerPlayer").tap = [this] { view(true); };
        topUi = &game->at("MainPlayerTopUI");
        topUi->layer = OverTop;
        Node& over = game->at("GameTopUI");
        over.layer = OverText;
        tvUi = &over.at("LookUpToTV");
        tvUi->layer = OverTv - OverText;
        over.at("CountDownPlace").show(false);
        calm();

        l->tick = [this](float dt) { tick(dt); };
        l->finger = [this](Phase p, float x, float y) { return touch(p, x, y); };
        l->button = [this](Button b, bool down) { return pad(b, down); };
        l->back = [this] { askPause(); };
        w.link.send(EnterGame, Data::object("UNOPlayLink.MobileEnterGame"));
        for (const char* n : {"card/Card_R_0", "theme/classic/cards/cards_material"}) k.space.named(n);
    }
    ~Inside() {
        options = nullptr;
        for (Layer* x : {book, pause, wait, lessonLayer, score, l}) k.close(x);
    }

    // --- small things
    Hand& me() { return hands[0]; }
    Hand* at(int place) { for (int i = 0; i < 2; ++i) if (hands[i].place == place && place >= 0) return &hands[i]; return nullptr; }
    void later(float seconds, std::function<void()> f) { l->time.after(seconds, [this, n = round, f] { if (n == round) f(); }); }
    CardAbout card(int index) const { return CardAbout::byIndex(index, w.theme, w.rules.themeCards); }
    CardAbout card(int index, int guid, bool teaser) const { if (!teaser) return card(index); CardAbout a = CardAbout::byGuid(guid); a.index = index; return a; }
    static void set(Node& n, const std::string& trigger) { if (n.animator) for (const char* t : {"begin", "start", "start02", "end", "call", "end1", "end2", "end3", "end4", "challenge", "challenge1", "challenge2"}) n.animator->set(t, 0); n.trigger(trigger); }
    void middle(const std::string& trigger) { set(*middleUi, trigger); }
    void vibrate(int times = 3) { buzz = times; buzzWait = 0; }
    void still() { buzz = 0; }
    void cover(bool on) { masks = std::max(0, masks + (on ? 1 : -1)); middleUi->at("BgMask/MaskSprite").show(masks > 0); }
    std::string nameOf(int place) const {
        if (place < 0 || place > 3) return {};
        const Who& p = who[place];
        if (p.type == 0) return k.words(p.name);
        if (w.isOnline()) return p.name;
        Person* x = w.person(p.uid);
        return x ? x->name : p.name;
    }
    void face(Node& hud, int place) {
        const Who& p = who[place];
        if (p.type == 1 || !k.space.picture("HUDResources/" + p.head)) showFace(w, hud, p.uid);
        if (p.type == 1 && w.person(p.uid)) return;
        hud.at("Avatar").show(false);
        Node& n = hud.at("AI_Portrait").show();
        n.picture = k.space.picture("HUDResources/" + p.head) ? "HUDResources/" + p.head : "HUDResources/DefaultPlayer";
    }
    int colourOf(int place) const { return pairs ? place == Top || place == Bottom ? Bottom : Left : place; }
    void flags(Node& n, int place) {
        n.kid("YellowFlag").show(pairs && who[place].team == 0);
        n.kid("BlueFlag").show(pairs && who[place].team != 0);
    }

    void calm() {                                           // all buttons as between two rounds
        middle("begin");
        callOpen = challengeOpen = false;
        drawBox->show(false); stackBox->show(false);
        canDraw = canKeepStack = false;
        viewUi->at("ShowMainPlayer").show(false); viewUi->at("ShowPartnerPlayer").show(false);
        deckHint(false);
        backUi->at("PlayerTurnInfo").show(false);
        backUi->at("MainPlayerInfo").show(false);
        set(backUi->at("CallUNOSuccess"), "begin");
        hintOff();
        showTv(Tv::None);
        for (Node* a : arrows) a->show(false);
        arrowShown = false;
    }

    // --- the players
    void people(const Data& list) {
        for (const Data& p : list.items) {
            const int at = p["Position"].asInt(-1);
            if (at < 0 || at > 3) continue;
            who[at] = {p["Type"].asInt(1), p["Uid"].asInt(-1), p["TeamIndex"].asInt(), p["Name"].asText(), p["AIHead"].asText()};
        }
        names();
    }
    void seat(int mine, int partner) {
        pairs = partner >= 0 && partner < 4 && partner != mine;
        hands[0].place = mine; hands[0].mine = true;
        hands[1].place = pairs ? partner : -1;
        showsPartner = false;
        view(false);
        names();
        if (pairs) showTv(Tv::Normal);
    }
    void names() {
        const int p = me().place;
        if (p < 0) return;
        Node& i = backUi->at("MainPlayerInfo").show(who[p].type != 0);
        i.picture = "GameUI/main_player_info_bar_" + std::to_string(colourOf(p));
        i.kid("Name").say(nameOf(p));
        face(i.at("Portrait/HUD"), p);
        flags(i, p);
        if (pairs) {
            Node &a = viewUi->kid("ShowPartnerPlayer"), &b = viewUi->kid("ShowMainPlayer");     // the one shows whose hand one sees now
            a.kid("PlayerColor").picture = "GameUI/ui_name_bg_" + std::to_string(colourOf(p));
            b.kid("PlayerColor").picture = "GameUI/ui_name_bg_" + std::to_string(colourOf(hands[1].place));
            std::string t = k.words("UI_CONSOLE_VERSUS_MEMBERS_HAND");
            if (const size_t n = t.find("{0}"); n != std::string::npos) t.replace(n, 3, nameOf(hands[1].place));
            b.kid("Label").say(t);
        }
    }
    void view(bool partner) {
        showsPartner = partner && pairs;
        viewUi->at("ShowMainPlayer").show(pairs && showsPartner);
        viewUi->at("ShowPartnerPlayer").show(pairs && !showsPartner);
        middleUi->alpha = game->at("MainPlayerUI").alpha = topUi->alpha = showsPartner ? 0 : 1;
        for (Hand& h : hands) order(h);
        maskNow();
    }
    bool visible(const Hand& h) const { return &h == &hands[2] || (&h == &hands[1]) == showsPartner; }

    // --- the hand
    void order(Hand& h) {
        for (size_t i = 0; i < h.cards.size(); ++i) {
            Card& c = *h.cards[i];
            c.node->layer = (&h == &hands[2] ? OverShown : OverHand) + 2 * (int)i + (c.held ? 250 : 0);
            c.node->show(visible(h));
        }
    }
    void sort(Hand& h) { std::stable_sort(h.cards.begin(), h.cards.end(), [](Card* a, Card* b) { return a->about.guid < b->about.guid; }); order(h); }
    int openColour(Hand& h) {
        for (Card* c : h.cards) if (c->about.colour == h.open) return h.open;
        if (!h.cards.empty()) h.open = h.cards[0]->about.colour;
        return h.open;
    }
    int placeOf(Hand& h, Card* c) const { const auto i = std::find(h.cards.begin(), h.cards.end(), c); return i == h.cards.end() ? -1 : (int)(i - h.cards.begin()); }
    Quat tilted() const { return kFlat * Quat::euler(0, 5, 0); }
    void arrange(Hand& h, float seconds = 0.2f) {
        sort(h);
        const auto at = lie.places(h.cards, placeOf(h, h.picked), openColour(h));
        for (size_t i = 0; i < at.size(); ++i) {
            Card& c = *h.cards[i];
            if (c.held || &c == dragged) continue;
            V3 p = at[i];
            if (&h == &hands[2]) p = p - kBottom + kOther;
            if (&c == h.picked) p.y += 0.5f * std::cos(0.698132f);
            c.fly(p, tilted(), seconds, 1);
        }
    }
    bool dark(const Hand& h, const Card& c) const {
        if (&h == &hands[1]) return true;
        if (&h == &hands[2]) return false;
        if (lesson && h.state != State::Out) return callOpen || std::find(choice.begin(), choice.end(), c.about.guid) == choice.end();
        return h.state == State::Out;
    }
    void lights(Hand& h) { for (Card* c : h.cards) all->light(*c, dark(h, *c), &h == &hands[0] ? 1.5f : 0); }
    Card* inHand(Hand& h, int index) { for (Card* c : h.cards) if (c->about.index == index) return c; return nullptr; }
    void insert(Hand& h, Card& c) { h.cards.push_back(&c); all->light(c, dark(h, c), &h == &hands[0] ? 1.5f : 0); }
    void clear(Hand& h) {
        unpick(h, false);
        for (Card* c : h.cards) all->give(*c);
        h.cards.clear();
        if (&h == &hands[0]) keep = dragged = nullptr;
    }
    Card& make(Hand& h, const CardAbout& a) {
        Card& c = all->take(a);
        c.p = kDeck; c.q = kDeckTurn;
        c.node->layer = OverHand + 240;
        c.node->show(visible(h));
        return c;
    }
    void fill(Hand& h, const std::vector<int>& cards) {     // at once
        clear(h);
        for (int i : cards) insert(h, make(h, card(i)));
        arrange(h, 0);
    }

    void unpick(Hand& h, bool moves = true) {
        if (h.picked) { h.picked->chosen = false; h.picked->shakes = 32; all->glow(*h.picked, false); }
        h.picked = nullptr;
        dragged = nullptr;
        mayDrag = false;
        describe("");
        if (moves) arrange(h);
    }
    bool mayPick(int index) const { return allowed.empty() || std::find(allowed.begin(), allowed.end(), index) != allowed.end(); }
    void pick(Hand& h, Card& c) {
        if (placeOf(h, &c) < 0 || !mayPick(c.about.index) || h.picked == &c) return;
        unpick(h, false);
        h.picked = &c;
        c.chosen = true;
        h.open = c.about.colour;
        if (h.mine) { turnText(false); k.play("ui_choose_card"); }
        arrange(h);
        describe(c.about.action);
        if (h.mine && h.state != State::Out) all->glow(c, true);
        if (h.mine && (h.state == State::Stack || h.state == State::ChallengeOrStack)) cardHint(c, true);
    }
    void pickOpen(Card& c) {                                // ... after its colour is spread
        if ((int)me().cards.size() > lie.most && openColour(me()) != c.about.colour) { me().open = c.about.colour; unpick(me()); }
        pick(me(), c);
    }
    bool mayTap() const { const State s = hands[0].state; return !pause && !keep && s != State::Deal && s != State::Draw && s != State::JumpSaid && s != State::Over; }
    bool mayChoose() const { const State s = hands[0].state; return mayTap() && s != State::Challenge && s != State::ChallengeOrStack && s != State::Choose && s != State::Skip && s != State::Swap; }
    bool dragState() const { const State s = hands[0].state; return s == State::Play || s == State::Stack || s == State::ChallengeOrStack || s == State::JumpIn; }

    void shake(Card& c) { if (c.shakes >= 32) { k.play("ui_common_nagetive_card"); c.shakes = 16; c.shook = 0; } }

    void become(Hand& h, State s) {
        if (h.state == s) return;
        const State was = h.state;
        if (h.mine) {
            if (was == State::Play) { hasRules = false; playable.clear(); drawOff(); middle("end3"); }
            if (was == State::JumpIn || was == State::Stack || was == State::ChallengeOrStack) hintOffCard();
        }
        h.state = s;
        if (s == State::Out && (was == State::JumpIn || was == State::JumpSaid || was == State::Stack || was == State::ChallengeOrStack)) { if (h.mine) allowed.clear(); unpick(h); }
        if (s == State::Draw || s == State::Keep || s == State::KeepSpecial || s == State::Skip) {
            unpick(h);
            if (h.mine) { hasRules = false; playable.clear(); drawOff(); middle("end3"); }
        }
        if (h.mine) maskNow(was != State::Out);
        lights(h);
        if (h.picked && h.mine) all->glow(*h.picked, s != State::Out);
    }
    void out(Hand& h) { become(h, State::Out); if (h.mine) turnText(false); }
    void maskNow(bool fade = false) {
        const bool on = showsPartner || me().state == State::Out;
        if (on && !mask->on && fade) { mask->alpha = 0; l->time.run(0.5f, [this](float t) { mask->alpha = t; }); } else mask->alpha = 1;
        mask->colour.a = 0.627f;
        mask->show(on);
    }

    // --- texts over the table
    void text(int n, const char* tree, const std::string& trigger) {
        if (!texts[n]) {
            texts[n] = &game->at("GameTopUI/YourTurnPlace").add(k.space.tree(tree));
            texts[n]->p = {};
            const float s = std::min(1.f, k.wide);
            texts[n]->s = {s, s, s};
        }
        set(*texts[n], trigger);
    }
    void turnText(bool on) {
        if (on == yourTurn) return;
        yourTurn = on;
        text(0, "theme/common/yourturn/yourturn", on ? "start" : "end");
        if (on) { if (texts[1]) set(*texts[1], "begin"); vibrate(); } else still();
    }
    void wrong(bool turn) {                                 // not your turn, or a card that does not fit
        const int n = turn ? 1 : 2;
        if (turn && texts[0]) set(*texts[0], "begin");
        text(n, turn ? "theme/common/yourturn/notyourturn" : "theme/common/yourturn/inconsistentwithrules", "start");
        l->time.after(0.5f, [this, n] { if (texts[n]) set(*texts[n], "end"); });
    }
    void describe(const std::string& action) {
        if (action.empty()) { if (about) about->show(false); return; }
        if (!about) { about = &topUi->at("ThemeCardDescPlace").add(k.space.tree("theme/common/themedesc/themecarddescpage")); about->p = {}; }
        about->show();
        about->at("TitleText").say(k.words("UI_TUTORIAL_THEME_POP-UP_" + action + "_NAME"));
        about->at("DescContentText").say(k.words("UI_TUTORIAL_THEME_POP-UP_" + action));
    }
    void cardHint(Card& c, bool stack) {
        hintOffCard();
        hint = &table->add(k.space.tree(stack ? "theme/common/jump_in/stack" : "theme/common/jump_in/jump_in"));
        hint->q = Quat::euler(0, 180, 180);
        hint->layer = OverTable - 2;
        hinted = &c;
        hint->tap = [this, stack] { if (stack) stackCard(nullptr); else jumpIn(); };
        if (!stack) hint->trigger("begin");
    }
    void hintOffCard() { if (hint) { hint->show(false); hint->tap = nullptr; } hint = nullptr; }
    Card* hinted = nullptr;
    void effect(const char* tree, const std::string& trigger, const V3& p, const Quat& q, float seconds) {
        Node& n = table->empty("Effect");                   // its own movements may put the tree itself elsewhere
        n.p = p; n.q = q;
        n.layer = OverChoice;
        Node& t = n.add(k.space.tree(tree));
        for (auto& x : t.kids) if ((x->name == "Succeed" || x->name == "Failed") && x->name != trigger) x->show(false);
        if (!trigger.empty()) t.trigger(trigger);
        l->time.after(seconds, [&n] { n.show(false); });
    }
    void count(int cards) {                                 // +4
        Node& n = table->add(k.space.tree("theme/common/drawcards_animation/number"));
        n.layer = OverChoice;
        const auto digit = [&](int v) { return k.space.named("digit/" + std::to_string(v)); };
        n.p = {cards < 10 ? 0 : -0.55f, -0.675f, -2.5f};
        Node& in = n.kid("Number");
        in.kid("1").mesh = digit(cards < 10 ? cards : cards / 10 % 10);
        in.kid("2").mesh = digit(cards % 10);
        in.kid("2").show(cards >= 10);
        in.trigger("mobile");
        l->time.after(1.2f, [&n] { n.show(false); });
    }

    // --- the deck and the button that helps
    void deckHint(bool on) {
        set(deck->at("DrawCard"), on ? "start" : "begin");
        finger->show(false);
        deckTime = on ? 5 : -1;
    }
    void drawOn(bool canPlay) {
        canDraw = true;
        drawBox->show();
        deckHint(!canPlay);
        hintOn();
    }
    void drawOff(bool hintToo = true) { canDraw = false; drawBox->show(false); deckHint(false); if (hintToo) hintOff(); }
    void hintOn() {
        if (!w.rules.hints || hintButton->on) return;
        hintTime = 0;
        hintButton->show();
        for (const char* n : {"Normal", "Glow", "Label"}) hintButton->kid(n).show(false);
    }
    void hintOff() { hintTime = -1; hintButton->show(false); }
    void useHint() {
        if (hintTime < 3) return;
        Card* best = nullptr;
        for (int i : me().state == State::Stack ? allowed : playable) if (Card* c = inHand(me(), i)) if (!best || better(*c, *best)) best = c;
        if (best) pickOpen(*best); else if (me().state != State::Stack) chooseDraw();
    }
    // What the original would rather play.
    bool better(const Card& a, const Card& b) const {
        const bool ca = a.about.colour == lastColour, cb = b.about.colour == lastColour;
        if (ca != cb) return ca;
        const auto rank = [&](const Card& c) {
            const Kind x = c.about.kind;
            if (ca) return x == Kind::Skip ? 3 : x == Kind::Draw2 ? 2 : x == Kind::Reverse ? 1 : 0;
            return x == Kind::Joker ? 0 : x == Kind::Wild ? 1 : 2;
        };
        return rank(a) != rank(b) ? rank(a) > rank(b) : a.about.index > b.about.index;
    }

    // --- what the player does
    void chooseDraw() {
        if (!canDraw || (lesson && !choice.empty())) return;
        turnText(false);
        drawOff();
        view(false);
        become(me(), State::Draw);
        w.link.send(MyDraw);
    }
    void challengeSay(int type, bool yes, int index = 255) {
        w.link.send(MyChallenge, Data::object("UNOPlayLink.MobileChallengeDraw4").add("Type", Data::choice("UNOPlayLink.StackOrChallengeType", type)).add("Param", yes).add("IndexOfGuid", Data::byte(index)));
    }
    void keepStack() {
        if (!canKeepStack) return;
        const int type = stackKind == Kind::Draw2 ? 3 : 4;
        stackOff();
        view(false);
        become(me(), State::Draw);
        challengeSay(type, false);
    }
    void stackOff() { turnText(false); canKeepStack = false; stackBox->show(false); hintOff(); }
    void stackCard(Card* c) {
        if (me().state != State::Stack && me().state != State::ChallengeOrStack) return;
        if (!c && !allowed.empty()) c = inHand(me(), allowed[0]);
        if (!c) return;
        hintOffCard();
        stackOff();
        if (challenged) { toPile(*challenged); challenged = nullptr; }
        popupOff();
        const int i = c->about.index;
        if (me().state == State::ChallengeOrStack) challengeSay(2, true, i); else challengeSay(stackKind == Kind::Draw2 ? 3 : 4, true, i);
        allowed.clear();
        unpick(me());
    }
    void jumpIn() {
        hintOffCard();
        if (me().state != State::JumpIn) return;
        allowed.clear();
        become(me(), State::JumpSaid);
        transition(2, jump);
    }
    void transition(int op, int index) { w.link.send(MyTransition, Data::object("UNOPlayLink.MobileTurnTransition").add("Op", Data::choice("UNOPlayLink.TransitionOp", op)).add("IndexOfGuid", Data::byte(index))); }
    void callUno() {
        if (!callOpen) return;
        callOpen = false;
        drawOff(false);
        const State s = me().state;
        middle(s == State::Play || s == State::Keep || s == State::KeepSpecial ? "end2" : "end1");
        transition(0, 0);
        if (lesson) { lights(me()); stepOver(); }
    }
    void challengeUno() {
        if (!challengeOpen) return;
        challengeOpen = false;
        middle("challenge1");
        transition(1, 0);
        if (lesson && step == 8) stepOver();
    }
    bool play(Card& c, bool dragged_) {
        if (me().state != State::Play) return false;
        if (std::find(playable.begin(), playable.end(), c.about.index) != playable.end()) {
            if (lesson) {
                if (callOpen || std::find(choice.begin(), choice.end(), c.about.guid) == choice.end()) return false;
                stepOver();
            }
            const int i = c.about.index;
            out(me());
            unpick(me(), false);
            w.link.send(MyCard, Data::object("UNOPlayLink.MobilePlayCard").add("IndexOfGuid", Data::byte(i)));
            return true;
        }
        if (!dragged_ && !lesson) { shake(c); wrong(false); }
        return false;
    }
    void tapCard(Card& c) {
        if (showsPartner || placeOf(me(), &c) < 0) {        // the cards of the partner are only to be looked at
            Hand& h = hands[1];
            if (showsPartner && (int)h.cards.size() > lie.most && openColour(h) != c.about.colour) { h.open = c.about.colour; arrange(h); }
            else if (showsPartner) viewUi->at("ShowMainPlayer").trigger("start");
            return;
        }
        if (!mayTap()) return;
        Hand& h = me();
        if (h.picked != &c) {
            if (!mayChoose()) return;
            if ((int)h.cards.size() > lie.most && openColour(h) != c.about.colour) { h.open = c.about.colour; unpick(h); return; }
            pick(h, c);
            return;
        }
        if (h.state == State::Stack || h.state == State::ChallengeOrStack) stackCard(&c);
        else if (h.state == State::JumpIn) jumpIn();
        else if (h.state == State::Play) play(c, false);
        else if (mayChoose()) { shake(c); wrong(true); }
    }

    // --- the finger
    V3 spot(float x, float y) const {                       // where it points to, just before the hand
        const View v = k.view(*l);
        const float away = kBottom.z - 0.2f + 8;
        return {(x - v.cx) / v.focus * away, -(y - v.cy) / v.focus * away, kBottom.z - 0.2f};
    }
    Card* cardAt(float x, float y) { return all->of(k.space.hit(l->root, k.view(*l), x, y)); }
    Card* held = nullptr;
    V3 from;
    bool moved = false;
    bool touch(Phase p, float x, float y) {
        if (p == Phase::Down) { held = tappable(k.space.hit(l->root, k.view(*l), x, y)) ? nullptr : cardAt(x, y); from = spot(x, y); moved = false; mayDrag = dragState(); return false; }
        if (wild && p == Phase::Up) { if (const int c = quarter(x, y); c >= 0) { chooseColour(c); return true; } }
        if (!held) return false;
        if (p == Phase::Move) {
            const V3 at = spot(x, y);
            if (!moved && (at - from).length() < 0.12f) return false;
            moved = true;
            if (showsPartner || !mayChoose()) { if (me().state != State::ChallengeOrStack || showsPartner) return true; }
            Hand& h = me();
            if (at.y > 0) {
                if (mayDrag && h.picked) { dragged = h.picked; dragged->way.on = false; dragged->p = at; dragged->q = tilted(); hintOffCard(); return true; }
                if (h.picked && !dragState()) { shake(*h.picked); wrong(true); }
            } else {
                if (!mayDrag) mayDrag = dragState();
                undrag();
                if (Card* c = cardAt(x, y)) if (c != h.picked && placeOf(h, c) >= 0 && ((int)h.cards.size() <= lie.most || openColour(h) == c->about.colour)) pick(h, *c);
            }
            return true;
        }
        Card* c = held;
        held = nullptr;
        if (!moved) { if (c->used) tapCard(*c); return true; }
        if (!dragged) return true;
        Card& d = *dragged;
        const State s = me().state;
        if (s == State::Stack || s == State::ChallengeOrStack) { dragged = nullptr; stackCard(&d); }
        else if (s == State::JumpIn) { dragged = nullptr; jumpIn(); }
        else if (s == State::Play && play(d, true)) dragged = nullptr;
        else { const bool tell = s == State::Play; undrag(); if (tell) wrong(false); }
        return true;
    }
    void undrag() {
        if (!dragged) return;
        Card* c = dragged;
        dragged = nullptr;
        mayDrag = false;
        arrange(me(), 0.1f);
        if (me().state == State::JumpIn && c == me().picked) cardHint(*c, false);
        if ((me().state == State::Stack || me().state == State::ChallengeOrStack) && c == me().picked) cardHint(*c, true);
    }

    // --- the buttons
    bool plays() const { return !pause && !book && !options && !wait && !score && tv == Tv::None && started; }
    bool pad(Button b, bool down) {
        if (!down) return false;
        if (tv != Tv::None) { if (b == Button::Menu) askPause(); return b != Button::Accept; }
        if (wild) { static const int ways[4][2] = {{(int)Button::Up, 0}, {(int)Button::Right, 1}, {(int)Button::Down, 2}, {(int)Button::Left, 3}}; for (auto& x : ways) if ((int)b == x[0]) chooseSide(x[1]); if (b == Button::Accept && wildSide >= 0) chooseColour(wildSide); return b != Button::Back; }
        if (seven) {
            const int to = b == Button::Up ? Top : b == Button::Right ? Right : b == Button::Down ? Bottom : b == Button::Left ? Left : -1;
            if (to >= 0 && to != me().place) k.choose(cursor(to));
            return b != Button::Accept && b != Button::Back;
        }
        if (popup && (b == Button::Up || b == Button::Down)) {
            Node &yes = popup->at("Bg/Confirm"), &no = popup->at("Bg/Cancel");
            const bool up = (b == Button::Up) == (yes.p.y > no.p.y);
            Node& to = up ? yes : no;
            if (to.tap) k.choose(&to);
            return true;
        }
        if (popup && b == Button::Accept && k.chosen()) return false;
        Hand& h = showsPartner ? hands[1] : me();
        switch (b) {
            case Button::Left: case Button::Right: {
                if (showsPartner || h.cards.empty() || !(mayChoose() || h.state == State::ChallengeOrStack)) return true;
                if (popup) k.choose(nullptr);
                const int n = (int)h.cards.size(), by = b == Button::Left ? -1 : 1, now = placeOf(h, h.picked);
                for (int i = now < 0 ? by > 0 ? n / 2 : (n - 1) / 2 : now + by, left = n; left--; i += by) { const int j = (i % n + n) % n; if (mayPick(h.cards[(size_t)j]->about.index)) { pick(h, *h.cards[(size_t)j]); break; } }
                return true;
            }
            case Button::Accept: if (h.picked && !showsPartner) tapCard(*h.picked); return true;
            case Button::Up: if (pairs) view(!showsPartner); return true;
            case Button::Down: if (mayChoose() && allowed.empty()) unpick(me()); return true;
            case Button::Extra: if (hintButton->on && !showsPartner) useHint(); return true;
            case Button::LeftShoulder: if (challengeOpen) challengeUno(); else callUno(); return true;
            case Button::RightShoulder: if (canKeepStack) keepStack(); else if (canDraw && drawBox->tap) k.press(*drawBox); return true;
            case Button::Menu: case Button::Back: askPause(); return true;
            default: return true;
        }
    }

    // --- cards come and go
    void toPile(Card& c) {                                  // it lies above what the phone shows
        if (under && under != &c) all->give(*under);
        under = pile == &c ? under : pile;
        pile = &c;
        c.held = false;
        c.chosen = false;
        c.s = 1;
        all->glow(c, false);
        all->light(c, false, 0);
        c.node->layer = OverHand + 242;
        c.fly(kPile, kFlat, 0.4f);
    }
    void putDown(Hand& h, Card& c) {                        // out of the hand
        if (h.mine) { hasRules = false; playable.clear(); drawOff(); middle("end3"); describe(""); }
        if (h.picked == &c) unpick(h, false);
        h.open = c.about.colour;
        h.cards.erase(std::remove(h.cards.begin(), h.cards.end(), &c), h.cards.end());
        if (keep == &c) keep = nullptr;
        if (visible(h)) toPile(c); else all->give(c);
        arrange(h);
        out(h);
    }
    void deal(Hand& h, const std::vector<int>& cards, int place) {
        if (h.place < 0 || h.state != State::Deal) return;
        const float start = 0.12f * (float)std::max(0, place);
        for (size_t i = 0; i < cards.size(); ++i) later(start + 0.48f * (float)i, [this, &h, n = cards[i]] {
            Card& c = make(h, card(n));
            all->draw(c, kDeck, kDeckTurn, 0, [this, &h, &c] { insert(h, c); arrange(h); });
        });
        const float over = start + 0.48f * (float)cards.size() + 0.8f;
        later(over, [this, &h] { fold(h.cards, kBottom, 0.4f); });
        later(over + 0.5f, [this, &h] {
            sort(h);
            for (Card* c : h.cards) c->q = tilted();
            arrange(h, 0.4f);
        });
        later(over + 0.7f, [this, &h] {
            if (h.mine && hasRules) become(h, State::Play); else if (h.state == State::Deal) out(h);
            if (h.mine) arrow(true);
        });
    }
    void fold(const std::vector<Card*>& cards, const V3& at, float seconds) {
        for (size_t i = 0; i < cards.size(); ++i) cards[i]->fly(at + V3{1, 0, -1} * (0.2f * (float)i / (float)cards.size()), kFlat, seconds, 1);
    }
    void draw(Hand& h, const CardAbout& a, int status) {    // 0 keep, 1 play, 2 ask
        become(h, status == 2 ? State::Keep : State::Draw);
        Card& c = make(h, a);
        if (status) { c.held = true; insert(h, c); order(h); if (status == 2) { if (h.mine) keep = &c; else partnerKeep = &c; } }
        all->draw(c, kDeck, kDeckTurn, status == 0 ? 0.2f : status == 1 ? 0.8f : 1.f, [this, &h, &c, status] {
            c.held = status == 2;
            if (status == 0) { insert(h, c); arrange(h); }
            else if (status == 1) putDown(h, c);
            else ask(h, c);
        });
    }
    Card* partnerKeep = nullptr;
    void punish(Hand& h, const std::vector<int>& cards) {
        if (!visible(h)) {} else if (!cards.empty()) count((int)cards.size());
        if (h.state != State::Play) become(h, State::Draw);
        for (size_t i = 0; i < cards.size(); ++i) later(0.36f * (float)i, [this, &h, n = cards[i]] {
            become(h, State::Draw);
            Card& c = make(h, card(n));
            all->draw(c, kDeck, kDeckTurn, 0, [this, &h, &c] { insert(h, c); arrange(h); });
        });
    }
    void popupOff() { if (!popup) return; popup->show(false); popup = nullptr; if (popupMask) cover(false); popupMask = false; k.choose(nullptr); }
    bool popupMask = false;
    void open(const char* tree, bool masked, std::function<void(bool)> then) {
        popupOff();
        popup = &middleUi->add(k.space.tree(tree));
        popup->p = {};
        popupMask = masked;
        if (masked) cover(true);
        for (bool yes : {true, false}) popup->at(yes ? "Bg/Confirm" : "Bg/Cancel").tap = [this, yes, then] { k.play(yes ? "ui_common_confirm" : "ui_common_cancel"); popupOff(); then(yes); };
        if (k.pad) k.choose(&popup->at("Bg/Confirm"));
    }
    void ask(Hand& h, Card& c) {                            // play it or keep it
        if (!h.mine) return;
        describe(c.about.action);
        open("theme/common/popup/playorkeep", true, [this](bool yes) {
            describe("");
            const int type = me().state == State::KeepSpecial ? w.theme == Theme::Rabbids ? 1 : 2 : 0;
            w.link.send(MyKeep, Data::object("UNOPlayLink.BothSidePlayOrKeep").add("PlayOrKeepType", Data::choice("UNOPlayLink.PLAY_OR_KEEP_TYPE", type)).add("Position", Data::byte(me().place)).add("IsPlayCard", yes));
        });
    }
    void kept(int place, bool plays_, int type) {
        Hand* h = at(place);
        if (!h) return;
        if (type == 3) {                                    // the answer to a wild draw four
            if (h->mine) { popupOff(); if (challenged) { toPile(*challenged); challenged = nullptr; } hintOffCard(); }
            return;
        }
        if ((type == 0 && h->state != State::Keep) || (type != 0 && h->state != State::KeepSpecial)) return;
        if (h->mine) popupOff();
        Card*& c = h->mine ? keep : partnerKeep;
        if (!c) return;
        Card* x = c;
        c = nullptr;
        x->held = false;
        if (plays_) putDown(*h, *x); else { describe(""); arrange(*h); lights(*h); }
    }
    void askSpecial(int index) {
        Card* c = inHand(me(), index);
        if (!c) return;
        become(me(), State::KeepSpecial);
        keep = c;
        c->held = true;
        order(me());
        c->fly(kKeep, kKeepTurn, 0.6f, 0, 1, [this, c] { ask(me(), *c); });
    }

    // --- a wild card that gives four
    void challengeAsked(int colour, bool stack) {
        unpick(me());
        become(me(), stack ? State::ChallengeOrStack : State::Challenge);
        if (stack) { stackKind = Kind::Joker; stackable(); }
        vibrate();
        if (!pile) pile = &all->take(card(104));
        Card& c = *pile;
        pile = nullptr;
        challenged = &c;
        all->look(c, c.about.coloured(colour));
        c.node->show();
        c.node->layer = OverTable + 50;
        c.p = kPile; c.q = kFlat;
        c.fly(kKeep, kKeepTurn, 0.6f, 0, 0.5f, [this, stack] {
            k.device.vibrate(400);
            open("theme/common/popup/challengedraw4", !stack, [this, stack](bool yes) {
                still();
                turnText(false);
                if (lesson) stepOver();
                if (challenged) { toPile(*challenged); challenged = nullptr; }
                challengeSay(stack ? 1 : 0, yes);
                allowed.clear();
                out(me());
            });
            if (lesson) { Node& no = popup->at("Bg/Cancel"); no.tap = nullptr; if (no.button) no.button->enabled = false; no.at("Label").colour = {0.5f, 0.5f, 0.5f, 1}; }
        });
    }
    void stackable() {
        allowed.clear();
        for (Card* c : me().cards) if (c->about.kind == stackKind) allowed.push_back(c->about.index);
        if (!allowed.empty()) if (Card* c = inHand(me(), allowed[0])) pickOpen(*c);
    }
    void stack(Kind kind) {
        become(me(), State::Stack);
        stackKind = kind;
        stackable();
        vibrate();
        canKeepStack = true;
        stackBox->show();
        hintOn();
    }
    void shown(const std::vector<int>& cards, int place, int guid, float seconds, std::function<void()> then) {     // the hand of somebody else, for a while
        Hand* known = at(place);
        Hand& h = hands[2];
        vibrate();
        topUi->at("BgMask/MaskSprite").show();
        topMask(true);
        if (!known) {
            h.place = place;
            h.open = 0;
            fill(h, cards);
            lights(h);
            for (Card* c : h.cards) { c->s = 0.8f; if (guid < 0) { c->way.on = false; c->p = c->p * 0.8f; } }
        } else if (known != &me()) { for (Hand* x : {known}) { fill(h, cards); h.place = x->place; } lights(h); }
        else { fill(me(), cards); }
        Hand& s = known == &me() ? me() : h;
        if (guid >= 0) { for (Card* c : s.cards) if (c->about.guid == guid) { const auto keepAllowed = allowed; allowed.clear(); pick(s, *c); allowed = keepAllowed; break; } }
        else for (Card* c : s.cards) { c->shakes = 16; c->shook = 0; }
        later(seconds, [this, &s, then] {
            topMask(false);
            if (&s == &hands[2]) { clear(s); s.place = -1; } else unpick(s);
            still();
            if (then) then();
        });
    }
    void topMask(bool on) { Node& m = topUi->at("BgMask/MaskSprite"); m.show(on); m.layer = on ? OverShown - OverTop - 1 : 0; }

    // --- colours and players to choose
    int wildSide = -1;
    void openWild(bool joker) {
        become(me(), State::Choose);
        closeWild();
        wildIsJoker = joker;
        wild = &table->add(k.space.tree(joker ? "theme/common/cardanimation/joker" : "theme/common/cardanimation/wild"));
        wild->p = {0, -0.04f, -2};
        wild->q = {0.539f, 0, 0, -0.842f};
        wild->layer = OverChoice + 1;
        wildOpen = false;
        wildSide = -1;
        cover(true);
        l->time.after(1, [this, x = wild] { if (x == wild) { wildOpen = true; if (k.pad && wildSide < 0) chooseSide(0); } });
    }
    void closeWild() { if (!wild) return; wild->show(false); wild = nullptr; wildOpen = false; cover(false); k.choose(nullptr); }
    static const char* colourName(int c) { static const char* const names[4] = {"Red", "Green", "Yellow", "Blue"}; return names[std::clamp(c, 0, 3)]; }
    Vec sideOf(int colour) const {                          // where a quarter is seen
        static const char* const bones[4] = {"Bone_R_glow", "Bone_G_glow", "Bone_Y_glow", "Bone_B_glow"};
        const View v = k.view(*l);
        Vec a, b;
        v.point(wild->world()({}), a);
        v.point(wild->at(bones[colour]).world()({}), b);
        return {b.x - a.x, b.y - a.y};
    }
    int quarter(float x, float y) const {
        if (!wildOpen) return -1;
        const View v = k.view(*l);
        Vec a;
        v.point(wild->world()({}), a);
        const float dx = x - a.x, dy = y - a.y, far = std::sqrt(dx * dx + dy * dy);
        int best = -1;
        float most = 0.5f;
        for (int c = 0; c < 4; ++c) {
            const Vec s = sideOf(c);
            const float length = std::max(1.f, std::sqrt(s.x * s.x + s.y * s.y)), cosine = (dx * s.x + dy * s.y) / (length * std::max(1.f, far));
            if (far < (float)v.focus * 0.55f && cosine > most) { most = cosine; best = c; }
        }
        return best;
    }
    void chooseSide(int way) {                              // the cross: up, right, down, left
        static const float ways[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
        float most = -1e9f;
        for (int c = 0; c < 4; ++c) { const Vec s = sideOf(c); const float d = (s.x * ways[way][0] + s.y * ways[way][1]) / std::max(1.f, std::sqrt(s.x * s.x + s.y * s.y)); if (d > most) { most = d; wildSide = c; } }
        for (int c = 0; c < 4; ++c) wild->at(std::string("Wild_") + colourName(c)).tint = c == wildSide ? Colour{1, 1, 1, 1} : Colour{0.45f, 0.45f, 0.45f, 1};
        k.play("ui_common_tab");
    }
    void chooseColour(int c) {
        if (!wildOpen) return;
        wildOpen = false;
        for (int i = 0; i < 4; ++i) wild->at(std::string("Wild_") + colourName(i)).tint = Colour();
        if (lesson) l->time.after(0.4f, [this] { stepOver(); });
        w.link.send(MyWild, Data::object("UNOPlayLink.MobileChooseWild").add("Color", Data::byte(c)).add("Type", Data::choice("UNOPlayLink.WildType", wildIsJoker ? 1 : 0)));
    }
    void coloured(int c) {
        if (pile) all->look(*pile, pile->about.coloured(c));
        if (!wild) return;
        wildOpen = false;
        wild->trigger(std::string("Choose") + colourName(c));
        l->time.after(1, [this, x = wild] { if (x == wild) { closeWild(); out(me()); } });
    }

    static const char* side(int place) { static const char* const names[4] = {"Top", "Right", "Bottom", "Left"}; return names[place]; }
    Node* cursor(int place) { const std::string n = std::string("Seven_Cursor_") + side(place); return &seven->at("Seven_Cursor").kid(n).kid(n); }
    void openSeven(int colour, bool escape) {
        become(me(), State::Choose);
        closeSeven(-1);
        seven = &table->add(k.space.tree(escape ? "theme/rayman/cardanimation/chooseescape" : "theme/common/cardanimation/sevenzero/choosesevennew"));
        sevenIsEscape = escape;
        seven->p = {0, -0.3f, -2};
        seven->q = {-0.539f, 0, 0, 0.842f};
        seven->layer = OverChoice + 1;
        cover(true);
        static const char* const colours[4] = {"red", "green", "yellow", "blue"};
        seven->kid("SevenZero_7").trigger(colours[std::clamp(colour, 0, 3)]);
        Node& c = seven->at("Seven_Cursor");
        c.trigger("start");
        const int own = me().place;
        for (int i = 0; i < 4; ++i) {
            Node& n = *cursor(i);
            n.show(i != own);
            n.layer = 1;
            n.at("Name").say(nameOf(i));
            face(n.at("Portrait/HUD"), i);
            n.tap = [this, i] { chosen(i); };
        }
        pointers(-1);
        if (k.pad) k.choose(cursor(own == Top ? Bottom : Top));
    }
    void pointers(int only) {                               // the arrows to the players
        Node& c = seven->at("Seven_Cursor");
        const int own = me().place;
        const auto on = [&](int place) { return place != own && (only < 0 || only == place); };
        c.kid("Seven_Cursor_T").show(on(Top) && !pairs); c.kid("Seven_Cursor_TY").show(on(Top) && pairs);
        c.kid("Seven_Cursor_R").show(on(Right) && !pairs); c.kid("Seven_Cursor_RB").show(on(Right) && pairs);
        c.kid("Seven_Cursor_B").show(on(Bottom)); c.kid("Seven_Cursor_L").show(on(Left));
    }
    void point(int place) {
        for (int i = 0; i < 4; ++i) { cursor(i)->show(i == place); cursor(i)->tap = nullptr; }
        pointers(place);
        seven->at("Seven_Cursor").trigger("3");
        k.choose(nullptr);
    }
    void chosen(int place) {
        if (!seven) return;
        k.play("ui_common_confirm");
        point(place);
        l->time.after(0.6f, [this, x = seven, place] {
            if (x != seven) return;
            const bool escape = sevenIsEscape;
            closeSeven(-1);
            out(me());
            w.link.send(escape ? MyEscape : MySeven, Data::object(escape ? "UNOPlayLink.BothSideRaymanEscape" : "UNOPlayLink.MobileChooseSeven").add("Position", Data::byte(place)));
        });
    }
    void closeSeven(int place) {                            // the console has chosen
        if (!seven) return;
        Node* x = seven;
        if (place >= 0 && place < 4) { point(place); l->time.after(0.6f, [this, x] { if (x == seven) { closeSeven(-1); out(me()); } }); return; }
        seven = nullptr;
        x->show(false);
        cover(false);
        k.choose(nullptr);
    }

    void swap(Hand& h, const std::vector<int>& cards) {
        become(h, State::Swap);
        unpick(h);
        auto fresh = std::make_shared<std::vector<Card*>>();
        for (int i : cards) { Card& c = make(h, card(i)); c.p = kFar; c.q = kFlat; c.node->layer = OverHand + 2 * (int)fresh->size(); fresh->push_back(&c); }
        fold(*fresh, kFar, 0);
        later(0.1f, [&h] { for (Card* c : h.cards) c->fly(c->p + V3{0, 0.5f, 0}, c->q, 0.1f, 1); });
        later(0.2f, [this, &h] { fold(h.cards, kBottom, 0.1f); });
        later(0.4f, [&h, fresh] {
            const auto bend = [](Card& c, const V3& to, const V3& by) { c.fly(to, kFlat, 0.5f, 2); c.way.bends = true; c.way.by = by; };
            for (Card* c : *fresh) bend(*c, kBottom, {-2.2f, 2.3f, -0.24f});
            for (Card* c : h.cards) bend(*c, kFar, {2.2f, 2.3f, -0.24f});
        });
        later(1, [this, &h, fresh] { clear(h); for (Card* c : *fresh) insert(h, *c); arrange(h, 0.1f); });
        later(1.3f, [this, &h] { lights(h); });
    }
    void remove(Hand& h, std::vector<int> cards, bool everything) {
        if (everything) { cards.clear(); for (Card* c : h.cards) cards.push_back(c->about.index); }
        for (size_t i = 0; i < cards.size(); ++i) later(0.1f * (float)i, [this, &h, n = cards[i]] {
            Card* c = inHand(h, n);
            if (!c) return;
            if (h.picked == c) unpick(h, false);
            h.cards.erase(std::remove(h.cards.begin(), h.cards.end(), c), h.cards.end());
            c->fly(kFar, kFlat, 0.4f, 0, 0, [this, c] { all->give(*c); });
        });
        later(0.1f * (float)cards.size(), [this, &h] { arrange(h); });
    }
    void add(Hand& h, const std::vector<int>& cards, bool number) {
        if (number && visible(h) && !cards.empty()) count((int)cards.size());
        for (size_t i = 0; i < cards.size(); ++i) later(0.1f * (float)i, [this, &h, n = cards[i]] { Card& c = make(h, card(n)); c.p = kFar; c.q = kFlat; insert(h, c); arrange(h, 0.4f); });
    }

    // --- the turn
    void arrow(bool right) {
        const auto in = [this](int n, float delay) {
            arrows[n]->show();
            tintArrow(n, 0);
            l->time.run(1, [this, n](float t) { tintArrow(n, t); }, nullptr, delay);
        };
        if (!arrowShown) { arrowShown = true; clockwise = right; in(right ? 0 : 1, 0.5f); return; }
        if (right == clockwise) return;
        clockwise = right;
        const int old = right ? 1 : 0;
        l->time.run(0.8f, [this, old](float t) { tintArrow(old, 1 - t); }, [this, old, in] { arrows[old]->show(false); if ((clockwise ? 1 : 0) == old) in(1 - old, 0.5f); });
        effect("theme/common/cardanimation/reverse/reverseicon", "reverse", {0, 0, -2.74f}, tilted(), 1.2f);
    }
    void tintArrow(int n, float a) { arrows[n]->each([a](Node& x) { x.tint.a = a; }); }
    void turnOf(bool right, int place, int after) {
        if (tv != Tv::EndOfRound) showTv(Tv::None);
        arrow(right);
        Node& info = backUi->at("PlayerTurnInfo");
        Node &now = info.kid("CurrentPlayer"), &then = info.kid("NextPlayer");
        info.show();
        now.show(false);
        const bool mine = place == me().place;
        next = mine && after >= 0 && after < 4 ? after : -1;
        then.show(next >= 0);
        if (next >= 0) {
            then.picture = "GameUI/ui_turn_bg_" + std::to_string(colourOf(next));
            then.kid("CurrentPlayer").say(k.words("UI_MOBILE_HUD_NEXTPLAYER") + ":");
            then.kid("PlayerName").say(nameOf(next));
            face(then.at("Portrait/HUD"), next);
            flags(then, next);
        }
        for (int i = 0; i < 2; ++i) {
            if (hands[i].place < 0 || hands[i].place == place) continue;
            if (hands[i].state != State::Deal) out(hands[i]);
            if (!i) drawOff();
        }
    }
    void mayPlay(const Data& d, const std::vector<int>& cards, int colour) {
        playable.clear();
        const auto yes = d["Playable"].ints();
        if (yes.size() == cards.size()) for (size_t i = 0; i < cards.size(); ++i) if (yes[i]) playable.push_back(cards[i]);
        const auto may = playable;
        drawOn(!may.empty());
        lastColour = colour;
        allowed.clear();
        if (me().state == State::Deal) { hasRules = true; }
        else { become(me(), State::Play); hasRules = true; playable = may; }
        if (me().picked) all->glow(*me().picked, true);
        lights(me());
        turnText(true);
        static const char* const sounds[4] = {"sfx_active_player_turn_able_play01", "sfx_active_player_turn_able_play02", "sfx_active_player_turn_able_play03", "sfx_active_player_turn_able_play04"};
        if (me().place >= 0) k.play(sounds[me().place]);
    }
    void skip(Hand& h, bool picture) {
        become(h, State::Skip);
        if (picture && visible(h)) effect("theme/common/gfx/skip_icon_hand", "", {0, 0, -2.74f}, tilted() * Quat::euler(90, 0, 0), 1.2f);
    }
    void nextRound() {
        ++round;
        l->time.clear();
        for (Hand& h : hands) { clear(h); h.state = State::Deal; }
        for (Card** c : {&pile, &under, &challenged}) { if (*c) all->give(**c); *c = nullptr; }
        keep = partnerKeep = nullptr;
        popupOff(); closeWild(); closeSeven(-1); hintOffCard();
        topMask(false);
        masks = 0;
        cover(false);
        hasRules = false;
        playable.clear(); allowed.clear();
        mask->show(false);
        calm();
    }

    // --- "look at the TV"
    void showTv(Tv type) {
        if (type == tv) return;
        tv = type;
        tvUi->show(type != Tv::None);
        for (const char* n : {"QuitButton", "ChangeAvatarButton", "ChangeNameButton"}) tvUi->at(n).show(false);
        k.choose(nullptr);
        if (type == Tv::None) return;
        Node& moving = tvUi->at("Mask/Background");
        set(moving, "begin");
        moving.trigger("start");
        tvUi->at("LookTV_Light").show(type == Tv::EndOfRound);
        tvUi->at("Message").say("");
        if (type != Tv::EndOfRound && type != Tv::Continue) return;
        Node& q = tvUi->at("QuitButton").show();
        q.at("Label").word(type == Tv::Continue ? "UI_TRIIAL_BUTTON_CONTINUE" : "PAUSE_OPTION_QUIT");
        if (type == Tv::Continue) q.at("Label").size = 90;
        q.tap = [this] {
            k.play("ui_common_confirm");
            if (tv == Tv::Continue) { w.say(Pad::B); return; }
            k.question("PAUSE_QUIT_TITLE", "UI_MOBILE_PAUSE_QUIT_CONTENT", "PAUSE_QUIT_CONFIRM", "PAUSE_POP_CANCEL", [this] { w.link.send(QuitMatch, w.link.self); });
        };
        if (k.pad) k.choose(&q);
    }

    // --- the pause
    void askPause() { if (!pause && started) w.link.send(MyOptions); }
    void openPause() {
        if (pause) return;
        undrag();
        pause = &k.open("prefabs/ingame/pausemenuview", true);
        Node& r = pause->root;
        r.s = {4.936f, 4.936f, 1};
        Node& bg = r.at("Bg");
        const V3 s = bg.s;
        k.play("ui_common_tab");
        pause->time.run(0.2f, [&bg, s](float t) { t -= 1; const float e = t * t * (2.70158f * t + 1.70158f) + 1, a = 0.25f + 0.75f * e; bg.s = {s.x * a, s.y * a, s.z}; });
        pause->back = [this] { closePause(); };
        fillPause();
    }
    void fillPause() {
        if (!pause) return;
        Node& r = pause->root;
        Node &host = r.at("HostView"), &other = r.at("NonHostView");
        host.show(w.isHost());
        other.show(!w.isHost());
        for (Node* v : {&host, &other}) {
            v->kid("RuleButtons").show(false);
            Node& book_ = v->kid("RuleBookButton").show();
            book_.tap = [this] { k.play("ui_common_tab"); openBooks(); };
            v->kid("ResumeButton").tap = [this] { k.play("ui_common_tab"); closePause(); };
        }
        const bool one = w.isOnline();
        host.kid("QuitButton").show(one);
        host.kid("QuitButtons").show(!one);
        const auto quit = [this] { k.question("UI_MOBILE_MENU_QUIT", "UI_MOBILE_MENU_QUIT_DETAIL", "UI_OPTION_OK", "PAUSE_POP_CANCEL", [this] { option(4); closePause(); }); };
        host.kid("QuitButton").tap = host.at("QuitButtons/QuitButton").tap = other.kid("QuitButton").tap = quit;
        host.at("QuitButtons/EndButton").tap = [this] { k.question("UI_MOBILE_MENU_END", "UI_MOBILE_MENU_END_DETAIL", "UI_OPTION_OK", "PAUSE_POP_CANCEL", [this] { option(6); closePause(); }); };
        host.kid("OptionsButton").tap = [this] { k.play("ui_common_tab"); option(1); };
        host.kid("UClubButton").tap = [this] { k.play("ui_common_tab"); option(2); closePause(); };
        if (k.pad) k.choose(&(w.isHost() ? host : other).kid("ResumeButton"));
    }
    void option(int what) { w.link.send(MyOption, Data::object("UNOPlayLink.BothSideGameOptionHandle").add("Handle", Data::choice("UNOPlayLink.GameOptionHandle", what))); }
    void closePause() {
        closeBook();
        closeOptions();
        k.close(pause);
        pause = nullptr;
    }
    void closeBook() { rules = nullptr; k.close(book); book = nullptr; }
    void openBooks() {                                      // which one
        closeBook();
        if (pause) pause->on = false;
        book = &k.open("prefabs/ingame/rulebookselector", true);
        Node& r = book->root;
        Node& all_ = *r.kids[0];
        all_.s = {0.987f, 0.987f, 1};
        static const char* const names[3] = {"HouseRuleBookShaine", "ClassicRuleBookBgShaine", "SpecialRuleBookShaine"};
        for (int i = 0; i < 3; ++i) { Node& n = r.at(names[i]); n.tap = [this, i] { k.play("ui_common_tab"); openBook(i, false); }; if (i == 1 && k.pad) k.choose(&n); }
        r.each([](Node& n) { if (n.name == "BackBtn") n.show(); });
        r.at("BackBtn/Pic").tap = book->back = [this] { k.play("ui_common_cancel"); closeBook(); if (pause) { pause->on = true; fillPause(); } };
    }
    void openBook(int kind, bool first) {                   // 0 house rules, 1 the game, 2 special cards
        closeBook();
        if (pause) pause->on = false;
        book = &k.open("item/H&OMenu", true);
        Node& m = *book->root.kids[0];
        m.s = {0.13f, 0.13f, 1};
        Node& scene = book->root.add(k.space.tree("prefabs/ingame/newpausemenuscene"));
        for (auto& n : scene.kids) n->show(n->name == "PauseMenuRoot");
        book->camera = &scene.at("PauseMenuCamera");
        for (auto& n : m.kids) n->show(false);
        Node& c = m.at("TutorialContainer").show();
        for (auto& n : c.kids) n->show(false);
        static const char* const names[3] = {"HouseRuleContainer", "ClassicRuleContainer", "SpecialRuleContainer"};
        static const char* const titles[3] = {"UI_TUTORIAL_HOUSE_OPTION_HEADER", "UI_TUTORIAL_RULEBOOK_HEADER", "UI_HELPOPTIONS_04_OPTIOND_TITLE"};
        Node& box = c.kid(names[kind]).show();
        box.kids[0]->p = box.kids[0]->p + V3{-0.1f, first ? 0.5f : -0.4f, 0};
        rules = std::make_unique<RuleBook>(k, *box.kids[0], kind, nullptr);
        const auto shut = [this, first] { k.play("ui_common_cancel"); if (first) closePause(); else openBooks(); };
        for (const char* n : {"BackBtn", "ContinueBtn"}) { Node& b = box.at(n); const bool on = first == (std::string(n) == "ContinueBtn"); b.show(on); if (on) { Node* t = &b; b.each([&](Node& x) { if (x.box && !t->box) t = &x; }); t->tap = shut; } }
        box.at("TitleLable").show().say(k.words(titles[kind]));
        book->back = shut;
        book->finger = [this](Phase p, float x, float y) { return rules && rules->finger(p, x, y); };
        book->tick = [this](float dt) { if (rules) rules->tick(dt); };
        book->button = [this](Button b, bool down) { return down && rules && rules->pad(b); };
    }
    void openOptions() {
        openPause();
        pause->on = false;
        if (w.isHost()) { if (!options) options = std::make_unique<Menu>(w, waiting, "helpoption_display", [this] { l->time.after(0.01f, [this] { closeOptions(); }); }); return; }
        if (!wait) { wait = &k.question("", "UI_MOBILE_MENU_PAUSE_HOST_OPTIONS", "", "", nullptr); wait->root.at("SingleConfrimButton").show(false); wait->back = nullptr; }
    }
    void closeOptions() {
        options = nullptr;
        if (wait) k.close(wait);
        wait = nullptr;
        if (pause) { pause->on = true; fillPause(); }
    }

    // --- the lesson
    void lessonStep(const Data& d) {
        choice = d["choiceCards"].ints();
        lights(me());
        const int n = d["curStep"].asInt(-1);
        if (n == 9) { scores(); return; }
        if (n < 1 || n > 8) return;
        step = n;
        later(d["delay"].asFloat() + 0.001f, [this, n] {
            if (stepDone >= n) return;
            if (!lessonLayer) { lessonLayer = &k.open("tutorial/Tutorial_Root"); lessonLayer->camera = &lessonLayer->root.at("Camera"); lessonLayer->deaf = true; }
            for (int i = 1; i < 9; ++i) { Node& s = lessonLayer->root.at("step_" + std::to_string(i)); if (i == n && !s.on) { s.p.x *= k.wide; s.s = V3{1.35f, 1.35f, 1}; } s.show(i == n); }
        });
    }
    void stepOver() {
        stepDone = std::max(stepDone, step);
        if (lessonLayer) for (int i = 1; i <= stepDone; ++i) lessonLayer->root.at("step_" + std::to_string(i)).show(false);
    }
    void scores() {
        if (score) return;
        score = &k.open("prefabs/tutorial/tutorialcardsscore", true);
        score->root.at("CloseButton").tap = score->back = [this] { k.play("ui_common_cancel"); k.close(score); score = nullptr; showTv(Tv::Continue); w.say(Pad::A); };
        if (k.pad) k.choose(&score->root.at("CloseButton"));
    }

    // --- time
    void tick(float dt) {
        if (!started) {
            waited += dt;
            if (waited >= 1) {
                waited = 0;
                if (dropIn && !ready) w.link.send(DropInLoaded, Data::object("UNOPlayLink.MobileDropInLoaded")); else w.link.send(LoadedGame);
                ready = true;
            }
        }
        all->tick(dt);
        if (hint && hinted) { hint->p = hinted->p + hinted->q * V3{0, -2, 0}; hint->q = hinted->q * Quat::euler(0, 180, 180); hint->on = visible(me()); }
        if (buzz && (buzzWait -= dt) <= 0) { --buzz; buzzWait += 1; k.device.vibrate(400); }
        if (hintTime >= 0) {                                // three times on and off, then it stays
            hintTime += dt;
            const float t = hintTime - 3;
            const bool glows = t >= 0 && (t > 1.98f || (int)(t / 0.33f) % 2 == 1);
            hintButton->kid("Label").show(t >= 0);
            hintButton->kid("Normal").show(t >= 0 && !glows);
            hintButton->kid("Glow").show(glows);
        }
        if (deckTime > 0 && (deckTime -= dt) <= 0) { deck->at("DrawCard").trigger("start02"); }
        const float to = deckShown ? 1.f : 0.f;
        deckLight += std::clamp(to - deckLight, -dt / 2, dt / 2);
        deckMesh->tint.a = deckLight;
    }

    // --- the console
    void begins() { started = true; if (!w.settings.hintSeen && !lesson) { w.settings.hintSeen = true; k.device.remember(); openPause(); openBook(1, true); } }
    void restore(const Data& d, bool whole) {
        const int mine = d["Position"].asInt(-1), partner = d["PartnerPlayerPosition"].asInt(-1), colour = d["Color"].asInt(4);
        const auto cards = d["IndexOfGuids"].ints(), others = d["PartnerPlayerIndexOfGuids"].ints(), stacked = d["IndexOfPileGuids"].ints();
        if (whole) { people(d["PlayerInfos"]); nextRound(); seat(mine, partner); }
        const auto one = [&](Hand& h, const std::vector<int>& now) {
            std::vector<int> have;
            for (Card* c : h.cards) have.push_back(c->about.index);
            auto want = now;
            std::sort(have.begin(), have.end()); std::sort(want.begin(), want.end());
            if (!whole && have == want) return;
            fill(h, now);
            h.state = State::Deal;
            out(h);
        };
        one(hands[0], cards);
        if (pairs) one(hands[1], others);
        if (!stacked.empty()) { if (pile) all->give(*pile); pile = &all->take(card(stacked.back())); pile->p = kPile; pile->q = kFlat; all->look(*pile, pile->about.coloured(colour)); }
        if (whole) { if (!started) begins(); showTv(Tv::Normal); return; }
        if (d["TurnPlayerPosition"].asInt(-1) == mine) { showTv(Tv::None); mayPlay(d, cards, colour); }
    }
    void heard(int id, const Data& d) {
        if (options) options->heard(id, d);
        switch (id) {
            case InMatch: if (!started && !d["IsInMatch"].asBool(true) && w.toMenu) w.toMenu("mainmenu"); break;
            case StartMatch: people(d["PlayerInfos"]); if (!started) begins(); break;
            case Reorder:
                if (me().state != State::Deal || !me().cards.empty()) nextRound();
                people(d["PlayerInfos"]);
                seat(d["Position"].asInt(-1), d["PartnerPlayerPosition"].asInt(-1));
                if (!started) begins();
                deal(hands[0], d["Cards"].ints(), d["MyDealIndex"].asInt());
                if (pairs) deal(hands[1], d["PartnerPlayerCards"].ints(), d["PartnerPlayerDealIndex"].asInt());
                break;
            case RestoreDropIn: restore(d, true); break;
            case CompleteDropIn: restore(d, false); break;
            case RefreshPlayers: people(d["PlayerInfos"]); break;
            case PlayerAbout: names(); break;
            case HostId: fillPause(); break;
            case CurrentTurn: turnOf(d["IsClockwiseDirection"].asBool(), d["Position"].asInt(-1), d["NextPosition"].asInt(-1)); break;
            case PlayerTurn: {
                const int place = d["TurnPlayerPosition"].asInt(-1), how = d["Punishment"].asInt(8);
                Hand* h = at(place);
                if (!h) break;
                if (how == 1 || how == 2) { skip(*h, how == 1); break; }
                if (how == 0 || how == 3 || !h->mine) break;
                if (how == 4) stack(Kind::Draw2);
                else if (how == 5) challengeAsked(d["ChallengeDraw4Color"].asInt(4), true);
                else if (how == 6) stack(Kind::Joker);
                else if (how == 7) challengeAsked(d["ChallengeDraw4Color"].asInt(4), false);
                else mayPlay(d, d["IndexOfGuids"].ints(), d["LastPlayedCardColor"].asInt(4));
                break;
            }
            case PunishDraw: if (Hand* h = at(d["Position"].asInt(-1))) punish(*h, d["PunishCards"].ints()); break;
            case DrawCard: if (Hand* h = at(d["Position"].asInt(-1))) draw(*h, card(d["IndexOfGuid"].asInt(), d["CardGUID"].asInt(), d["isTeaser"].asBool()), d["CardStatus"].asInt()); break;
            case Transition: {
                const bool on = d["Enabled"].asBool();
                const int op = d["Op"].asInt();
                if (op == 0) { callOpen = on; middle(on ? "call" : "end4"); if (lesson) lights(me()); }
                else if (op == 1) { challengeOpen = on; middle(on ? "challenge" : "challenge2"); if (!on && lesson && step == 8) stepOver(); }
                else if (on) {
                    jump = d["IndexOfGuid"].asInt(255);
                    Card* c = inHand(me(), jump);
                    if (!c) break;
                    become(me(), State::JumpIn);
                    allowed = {jump};
                    pickOpen(*c);
                    cardHint(*c, false);
                    k.device.vibrate(400);
                } else if (me().state == State::JumpIn || me().state == State::JumpSaid) { allowed.clear(); out(me()); }
                break;
            }
            case ChooseWild: openWild(d["Type"].asInt() == 1); break;
            case WildResult: coloured(d["Color"].asInt(4)); break;
            case ChooseSeven: openSeven(d["Color"].asInt(), false); break;
            case SevenResult: closeSeven(d["ChosenPlayerPosition"].asInt(-1)); break;
            case Escape: openSeven(0, true); break;
            case SwapHands: if (Hand* h = at(d["Position"].asInt(-1))) swap(*h, d["SwitchHandCards"].ints()); break;
            case PlayCard: {
                const int place = d["PlayerPosition"].asInt(-1), i = d["PlayCardIndexOfGuid"].asInt();
                Hand* h = at(place);
                if (Card* c = h ? inHand(*h, i) : nullptr) { putDown(*h, *c); break; }
                if (h && h->mine) break;
                closeWild();
                if (me().state == State::JumpIn || me().state == State::JumpSaid) { allowed.clear(); out(me()); }
                Card& c = all->take(card(i));
                c.p = kFar; c.q = kFlat;
                toPile(c);
                break;
            }
            case PlayResult:
                if (d["Type"].asInt() == 1) {
                    allowed.clear();
                    hintOffCard();
                    Card* c = inHand(me(), jump);
                    if (d["PlayCardSucceed"].asBool()) { if (c) putDown(me(), *c); jump = 255; } else if (me().state == State::JumpSaid) out(me());
                } else if (!d["PlayCardSucceed"].asBool()) unpick(me());
                break;
            case KeepResult: kept(d["Position"].asInt(-1), d["IsPlayCard"].asBool(), d["PlayOrKeepType"].asInt()); break;
            case Challenge: {
                if (!at(d["ChallengePosition"].asInt(-1))) break;
                const int guid = d["JokerResultGuid"].asInt(-1);
                shown(d["IndexOfGuid"].ints(), d["ChallengedPosition"].asInt(-1), guid, 2, [this, guid] { effect("theme/common/challenge_wilddraw4/challenge_01", guid >= 0 ? "Succeed" : "Failed", {0, -1.5f, 2}, {}, 1.2f); });
                break;
            }
            case CallStatus: set(backUi->at("CallUNOSuccess"), d.asBool() ? "start" : "end"); break;
            case DeckStatus: deckShown = d.asBool(true); break;
            case ThemeCardEffect: {
                if (d["effect"].asInt() != 0) break;
                Node& c = game->at("GameTopUI/CountDownPlace");
                const bool on = d["effectOper"].asInt() == 0;
                if (on && !c.on) if (Node& t = c.at("Hurryup_Timer"); t.animator) t.animator->restart();
                c.show(on);
                break;
            }
            case ThemeCardResult: {
                const int place = d["PlayerPosition"].asInt(-1), type = d["ThemeCardResultType"].asInt();
                const auto cards = d["IndexOfGuids"].ints();
                Hand* h = at(place);
                if (type == 7) {
                    const int other = d["OtherPlayerPosition"].asInt(-1);
                    if (!h || other == me().place) break;
                    if (h->mine) closeSeven(other);
                    shown(cards, other, 0, 3, nullptr);
                    break;
                }
                if (!h) break;
                if (type == 2 || type == 11 || type == 12) add(*h, cards, true);
                else if ((type == 3 || type == 8) && h->mine && !cards.empty()) askSpecial(cards[0]);
                else if (type == 5) remove(*h, {}, true);
                else if (type == 6) add(*h, cards, false);
                else if (type == 9) swap(*h, cards);
                else if (type == 10) remove(*h, cards, false);
                break;
            }
            case TutorialCards: lessonStep(d); break;
            case GameOption: openPause(); break;
            case GameOptionDone: { const int n = d["Handle"].asInt(-1); if (n == 1) openOptions(); else if (n == 5) closeOptions(); else if (n == 0 || n == 3 || n == 4) closePause(); break; }
            case ClosePause: closePause(); break;
            case StartRound: if (!d.asBool()) nextRound(); else showTv(Tv::None); break;
            case EndRound:
                closePause();
                for (Hand& h : hands) if (h.place >= 0) h.state = State::Over;
                if (!d.asBool()) { calm(); turnText(false); showTv(Tv::EndOfRound); }
                break;
            default: break;
        }
    }
};

Match::Match(World& w, Waiting& waiting, bool dropIn, bool lesson) : in_(std::make_unique<Inside>(w, waiting, dropIn, lesson)) {}
Match::~Match() = default;
void Match::heard(int id, const Data& d) { in_->heard(id, d); }
bool Match::begun() const { return in_->started; }
bool Match::plays() const { return in_->plays(); }

} // namespace uno
