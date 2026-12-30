#include "front.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace ttr {

static const char* const kColours[] = {"Yellow", "Green", "Red", "Blue", "Purple"};
static const uint32_t kInk[] = {0xFF2FC8F5, 0xFF2E9A2A, 0xFF2A2ACB, 0xFFC87A1E, 0xFFA0389A};        // ABGR
static const char* const kCards[] = {"red", "green", "blue", "white", "black", "orange", "purple", "yellow", "loco"};
static const int kHandOrder[] = {Purple, White, Blue, Yellow, Orange, Black, Red, Green, Loco};
static const char* const kTechnos[TechnoCount] = {"BoilerLagging", "Booster", "DoubleHeading", "IrelandFranceConcession", "MechanicalStoker", "Propellers",
    "RightOfWay", "ScotlandConcession", "SteamBoiler", "SteamTurbine", "WalesConcession", "Thermocompressor", "WaterTenders", "RiskyContracts",
    "EqualisingBeam", "DieselPower"};
static const char* const kBots[] = {"loughbotT", "huntingbotT", "stanbotT", "vanderbotT"};
static const int kPlayMaps[] = {Us, Eu, As, In, Ch, U1, U2, U3, Nc, Pa, E1, E2, E3, Uk, Ua, De, Fr, Ow};         // in the order of the menu
static constexpr int kPlayMapCount = 18;
static constexpr uint32_t kWhite = 0xFFFFFFFF, kBrown = 0xFF1C2E4A, kGold = 0xFF6FC8F0;

static const char* colourName(int c) { return kColours[c >= 0 && c < SeatColourCount ? c : SeatGreen]; }
static bool contains(const std::vector<int>& v, int x) { return std::find(v.begin(), v.end(), x) != v.end(); }

Front::Front(Painter& painter, Link& link, const std::string& data) : painter_(painter), link_(link), data_(data) {
    link_.onSeats = [this] {
        if (screen_ == Servers) { screen_ = Lobby; toast_.clear(); play("Intro_J_Connected2", 1); }
        if (game_ && me_ < 0) {
            const auto list = link_.players();
            me_ = link_.me();
            for (int i = 0; i < (int)who_.size() && i < (int)list.size(); ++i) who_[i] = {list[i].name, list[i].bot, list[i].colour, i == me_};
        }
        want({std::string("face_") + colourName(link_.colour), std::string("table_") + colourName(link_.colour)});
    };
    link_.onSettings = [this] {
        const int m = link_.settings().map;
        if (m >= 0 && m < MapCount && m != Mu) want({std::string("thumb_") + kMapNames[m]});
        if (m >= 0 && m < MapCount && m != seenMap_) {               // so that the game can begin at once
            seenMap_ = m;
            choose(m);
            want({"map_" + style_, "frame", "column", "deck_cards", "deck_tickets", "icon_card", "icon_ticket", "banner", "icon_ok", "icon_no"});
            for (const char* c : kCards) want({"card_" + cards_ + "_" + c});
        }
        if (screen_ == Servers && link_.mySeat()) screen_ = Lobby;
    };
    link_.onKicked = [this] {
        game_.reset();
        screen_ = Servers;
        ask(say("Error_KickedOut"), say("Error_KickedOut"), {});
    };
    link_.onNews = [this](const std::string& key, const std::string&) { if (key == "ShowEndOfGame") { scored_ = true; if (screen_ == End) endFor_ = 0; } };
    link_.onGame = [this](Record&& r) { begin(std::move(r)); };
    link_.onEvent = [this](const Event& e) { moved(e, true); };
    want({"station", "notebook", "button_green", "button_blue", "button_red", "wood", "gears", "ring", "bulb", "panel", "namebox", "flag_on", "flag_off", "play_on",
          "play_off", "add", "ring_human", "ring_bot", "ring_floor", "back", "change", "dialog", "deco", "warning"});
    for (const char* c : kColours) want({std::string("choice_") + c, std::string("choice_on_") + c, std::string("face_human_") + c});
}

// --- words ------------------------------------------------------------------

std::string Front::say(const std::string& key) const {
    if (language != "pl") if (auto i = ownTexts().find(key); i != ownTexts().end()) return i->second;
    for (const std::string& l : {language, std::string("en")}) {
        const Texts* t = l == "pl" ? &polishTexts() : nullptr;
        if (auto i = texts.find(l); !t && i != texts.end()) t = &i->second;
        if (t) if (auto i = t->find(key); i != t->end()) return i->second;
    }
    return key;
}

std::string Front::say(const std::string& key, const std::string& value) const {
    std::string s = say(key);
    for (const char* mark : {"%s", "%d"}) if (const size_t p = s.find(mark); p != std::string::npos) return s.replace(p, 2, value);
    return s;
}

void Front::named(const std::string& name) {
    link_.name = name;
    if (link_.mySeat()) link_.tell({{"PlayerName", name}});
    if (onSave) onSave();
}

void Front::toast(const std::string& text, bool bad) { toast_ = text; toastBad_ = bad; toastFor_ = bad ? 3.5f : 3; if (bad) play("IG_F_Cant", 1); }

void Front::ask(const std::string& title, const std::string& text, std::vector<std::pair<std::string, std::function<void()>>> buttons) {
    if (buttons.empty()) buttons.push_back({say("MessageBox_OK"), {}});
    dialog_ = {title, text, std::move(buttons)};
    options_.clear();
}

// --- the game ---------------------------------------------------------------

void Front::loadMap(int id) {
    if (id < 0 || id >= MapCount || known_.count(id)) return;
    std::vector<uint8_t> file;
    auto m = std::make_shared<Map>();
    const std::string path = data_ + "map/" + kMapNames[id] + ".json";
    if (!readFile(path, file)) { if (log) log("no " + path); return; }
    const kip::Json j = kip::Json::parse((const char*)file.data(), file.size());
    if (!m->load(j, id)) { if (log) log("cannot use " + path); return; }
    known_[id] = m;
}

void Front::begin(Record&& r) {
    options_.clear();
    kept_.clear();
    slides_.clear();
    fresh_.clear();
    dug_.clear();
    sent_ = scored_ = showTickets_ = showTechnos_ = showMap_ = showShares_ = picking_ = false;
    looked_ = chosenRoute_ = chosenCity_ = -1;
    zoom_ = 1;
    middle_ = {0.5f, 0.5f};
    endFor_ = 0;
    loadMap(r.settings.map);
    const auto map = known_.find(r.settings.map);
    if (map == known_.end()) { ask(say("GameError_Title"), say("GameError_Message"), {}); return; }

    game_ = std::make_unique<Game>(map->second, r.settings.players, r.settings.first, r.settings.seed);
    who_.assign((size_t)r.settings.players, {});
    const auto list = link_.players();
    me_ = link_.me();
    for (int i = 0; i < (int)who_.size() && i < (int)list.size(); ++i) who_[i] = {list[i].name, list[i].bot, list[i].colour, i == me_};
    if (me_ >= (int)who_.size()) me_ = -1;
    if (log) log("I am player " + std::to_string(me_) + ", first is " + std::to_string(r.settings.first));

    choose(r.settings.map);
    wantGame();

    for (const Event& e : r.events) moved(e, false);
    screen_ = game_->finished() ? End : Table;
    if (!game_->finished()) play("startGame", 1);
    own();
}

// Names of the pictures of a map.
void Front::choose(int id) {
    static const std::map<int, const char*> pictures{{U1, "us"}, {U2, "us"}, {U3, "us"}, {E1, "eu"}, {E2, "eu"}, {E3, "eu"}, {Ua, "uk"}};
    static const std::map<int, const char*> names{{U1, "u2"}, {U2, "u2"}, {U3, "u2"}, {E1, "e2"}, {E2, "e2"}, {E3, "e2"}, {Ua, "uk"}};
    static const std::map<int, const char*> cards{{Eu, "eu"}, {E1, "eu"}, {E2, "eu"}, {E3, "eu"}, {Uk, "uk"}, {Ua, "uk"}, {De, "de"}, {Nc, "nc"}};
    auto pick = [&](const std::map<int, const char*>& from, const char* other) { auto i = from.find(id); return std::string(i == from.end() ? other : i->second); };
    style_ = pick(pictures, kMapNames[id]);
    tickets_ = pick(names, kMapNames[id]);
    cards_ = pick(cards, "us");
}

void Front::wantGame() {
    std::vector<std::string> all{"map_" + style_, std::string("table_") + colourName(link_.colour), "frame", "column", std::string("column_") + colourName(link_.colour),
        "deck_cards", "deck_tickets", "icon_card", "icon_ticket", "banner", "ticket_light", "ticket_done", "ticket_todo", "icon_ok", "icon_no", "wallet", "watch",
        "city_ok", "city_on", "glow_on", "glow_ok"};
    for (const char* c : kCards) all.push_back("card_" + cards_ + "_" + c);
    for (auto& w : who_) {
        const std::string c = colourName(w.colour);
        for (const char* p : {"wagons_", "train_"}) all.push_back(p + c);
        all.push_back((w.bot.empty() ? "opponent_human_" : "opponent_bot_") + c);
        all.push_back("opponent_light_" + c);
        if (game_->map().stations) all.push_back("station_" + c);
    }
    all.push_back(std::string("ribbon_") + colourName(link_.colour));
    waiting_.insert(waiting_.begin(), all.begin(), all.end());
}

void Front::send(Event e) {
    e.player = me_;
    sent_ = true;
    sentFor_ = 0;
    options_.clear();
    chosenRoute_ = chosenCity_ = -1;
    showTechnos_ = false;
    link_.play(e);
}

void Front::own() {
    Event e;
    if (game_ && me_ >= 0 && !sent_ && game_->current() == me_ && game_->automatic(e)) send(e);
}

// Everybody's moves come here in the order of the PS4.
void Front::moved(const Event& e, bool now) {
    if (!game_) return;
    if (e.player < 0 || e.player >= game_->players()) { if (log) log("a move of nobody"); return; }
    const Player before = game_->player(e.player);
    const int turn = game_->current();
    if (e.player == me_) sent_ = false;
    if (!game_->apply(e)) {
        if (log) log("a move that does not fit: type " + std::to_string(e.type) + " of player " + std::to_string(e.player) + ", route " + std::to_string(e.route));
        return;
    }
    if (!now) return;
    happened(e, before);
    if (game_->finished()) {
        screen_ = End;
        endFor_ = 0;
        options_.clear();
        dialog_ = {};
        toastFor_ = 0;
        link_.ended();
        return;
    }
    if (game_->current() == me_ && turn != me_ && me_ >= 0) {
        play("IG_J_PlayerTurnOn", 1);
        std::string text = say("StatusMessage_YourTurn");
        if (game_->lastPlayer() == me_) text = say("StatusMessage_LastTurn_YouFinish");
        else if (game_->lastPlayer() >= 0) text = say("StatusMessage_LastTurn_OtherFinishFormat", who_[game_->lastPlayer()].name);
        toast(text);
        showMap_ = false;
    } else if (turn == me_ && game_->current() != me_ && me_ >= 0) { play("IG_J_PlayerTurnOff", 1); toastFor_ = 0; }
    if (turn >= 0 && game_->lastPlayer() == turn && game_->current() != turn && game_->player(turn).trains < 3)
        toast(turn == me_ ? say("LastTurnMsgBox_YouMessageFormat") : say("LastTurnMsgBox_OtherMessageFormat", who_[turn].name));
    own();
}

void Front::happened(const Event& e, const Player& before) {
    const Player& after = game_->player(e.player);
    const bool me = e.player == me_;
    if (me)
        for (int c : after.hand) if (!contains(before.hand, c) && slides_.size() < 10) {
            const float y = e.type == PickVisible ? 100.f + 88 * e.slot + 40 : 55.f;
            slides_.push_back({c, {w_ - 75, y}, 0.45f});
        }
    switch (e.type) {
        case PickVisible: case PickDeck: if (me) play("IG_F_WagonCard", 1); else if (screen_ == Table) play("card_dealt3", 0.6f); break;
        case AskForTickets: case AskForFirstTickets: if (me) { kept_.clear(); play("IG_F_GoalCard", 1); } break;
        case ChooseFirstTickets: case ReturnTickets: if (me) { looked_ = -1; play("IG_F_GoalSet", 1); } break;
        case ClaimRoute: case DigTunnel:
            if (e.type == ClaimRoute && !game_->tunnelCards().empty() && game_->map().routes[e.route].tunnel) {
                dug_ = game_->tunnelCards();
                dugFor_ = 2.4f;
                dugExtra_ = game_->digCount();
                if (me) play(dugExtra_ ? "IG_F_TunnelTax" : "IG_F_TunnelFree", 1);
            }
            for (int r : after.routes) if (!contains(before.routes, r)) {
                fresh_ = {r};
                freshFor_ = 1.2f;
                const Route& route = game_->map().routes[r];
                if (route.ferry) play("IG_F_Ferry", 0.8f);
                if (!route.mountains.empty()) play("IG_F_Mountain", 0.8f);
                play("IG_F_Drop_" + std::to_string(std::clamp(route.length, 1, 10)), 1);
                if (!me) break;
                int done = 0;
                for (int t : after.tickets) done += game_->completed(me_, t);
                // The routes of before, without the new one, tell which tickets this one has completed.
                static int known = 0;
                if (before.routes.empty()) known = 0;
                if (done > known) play("ticketCompletedVictory", 1);
                known = done;
                if (done && done == (int)after.tickets.size()) toast(say("AllTicketsValidatedCongratulations_Message"));
            }
            break;
        case ClaimStation: play("IG_F_Station", 1); break;
        case BuyShare: if (me) play("cash_register3", 1); break;
        case PickTechnology: play("cash_register3", 1); if (me) toast(say(kTechnos[e.technology])); break;
        case PutTrackPiece: play("putTrackPiece", 1); break;
    }
}

// --- deciding ---------------------------------------------------------------

void Front::refuse(int answer, int route) {
    std::string t = say("CannotClaimRoute_IncorrectCards");
    switch (answer) {
        case NotYourTurn: case WrongMoment: t = say("Error_NotYourTurn"); break;
        case NoTrains: t = say("CannotClaimRoute_NotEnoughWagons"); break;
        case DoubleClosed: t = say("CannotClaimRoute_NoDoubleRoutes", std::to_string(game_->map().doubleRoutes + 1)); break;
        case WrongColour: t = say("CannotClaimRoute_WrongColor"); break;
        case NotEnoughCards: t = say(route >= 0 && game_->map().routes[route].ferry ? "CannotClaimRoute_MissingFerry" : "CannotClaimRoute_NotEnoughCards"); break;
        case RouteTaken: t = say("CannotClaimRoute_AlreadyClaimedRoute"); break;
        case OwnParallel: t = say("CannotClaimRoute_AlreadyClaimedParallelRoute"); break;
        case StationTaken: t = say("CannotClaimCity_AlreadyClaimed"); break;
        case NoStations: t = say("CannotClaimCity_NoMoreStationsAvailable"); break;
        case NoTrackPiece: t = say("CannotClaimRoute_TrackPieceRequired"); break;
        case CrossesPiece: t = say("CannotClaimRoute_ForbiddenRouteHasTrackPiece"); break;
        case CrossesRoute: t = say("CannotClaimRoute_ForbiddenRouteIsBuild"); break;
        case NeedsWales: case NeedsIreland: case NeedsScotland: case NeedsStoker: case NeedsBoiler: case NeedsPropellers: {
            static const char* const needs[] = {"WalesConcession", "IrelandFranceConcession", "ScotlandConcession", "MechanicalStoker", "SteamBoiler", "Propellers"};
            t = say("CannotClaimRoute_TechnologyRequired_MessageFormat", say(needs[answer - NeedsWales]));
            break;
        }
    }
    toast(t, true);
}

void Front::chooseRoute(int route) {
    if (!canPlay()) return;
    options_.clear();
    chosenCity_ = -1;
    chosenRoute_ = route;
    const Player& p = mine();
    if (p.must == Must::PutTrackPiece || (p.must == Must::Play && game_->map().routes[route].colour == TrackBed && game_->pieceOn(route) < 0)) {
        if (p.must != Must::PutTrackPiece) { refuse(NoTrackPiece, route); chosenRoute_ = -1; return; }
        optionsTitle_ = say("SelectTrackPieceColor");
        int answer = Impossible;
        for (int c : kHandOrder) {
            const int piece = c == Loco ? -1 : game_->pieceFor(route, c);
            if (piece < 0) continue;
            if ((answer = game_->canPutPiece(me_, route, piece)) != Fine) break;
            options_.push_back({std::string("piece_1_") + kCards[c], {}, [this, route, piece] { Event e; e.type = PutTrackPiece; e.route = route; e.piece = piece; send(e); }});
        }
        if (options_.empty()) { refuse(answer == Impossible ? int(WrongMoment) : answer, route); chosenRoute_ = -1; }
        return;
    }
    if (p.must != Must::Play && p.must != Must::SecondRoute) { refuse(WrongMoment, route); chosenRoute_ = -1; return; }
    int answer = WrongColour;
    std::set<std::vector<int>> seen;
    for (int c : kHandOrder) {
        const Offer o = game_->cardsForRoute(me_, route, c);
        if (o.answer != Fine && o.answer != FineWithExtra) { if (o.answer != WrongColour && answer != RouteTaken) answer = o.answer; continue; }
        std::vector<int> kinds;
        for (int x : o.cards) kinds.push_back(game_->colourOf(x));
        std::sort(kinds.begin(), kinds.end());
        if (!seen.insert(kinds).second) continue;
        options_.push_back({"", o.cards, [this, route, cards = o.cards] { Event e; e.type = ClaimRoute; e.route = route; e.cards = cards; send(e); }});
    }
    optionsTitle_ = say("HandBuilderDialog_Title");
    if (options_.empty()) { refuse(answer, route); chosenRoute_ = -1; } else play("ButtonClick", 0.8f);
}

void Front::chooseCity(int city) {
    if (!canPlay()) return;
    options_.clear();
    chosenRoute_ = -1;
    chosenCity_ = city;
    int answer = NotEnoughCards;
    for (int c : kHandOrder) {
        const Offer o = game_->cardsForStation(me_, city, c);
        if (o.answer != Fine) { if (o.answer != Impossible) answer = o.answer; continue; }
        if (c == Loco) for (int x : o.cards) if (game_->colourOf(x) != Loco) goto next;     // the same as an offer of that colour
        options_.push_back({"", o.cards, [this, city, cards = o.cards] { Event e; e.type = ClaimStation; e.city = city; e.cards = cards; send(e); }});
    next:;
    }
    optionsTitle_ = say("ClaimStationDialog_Title");
    if (options_.empty()) { if (answer == NotEnoughCards) toast(say("CannotClaimCity_Illegal"), true); else refuse(answer, -1); chosenCity_ = -1; }
    else play("ButtonClick", 0.8f);
}

// Cards of one colour were pulled from the hand to the map.
void Front::dropped(int colour, Vec at) {
    if (!canPlay()) { toast(say("Error_NotYourTurn"), true); return; }
    const int route = nearRoute(at);
    if (route < 0) {
        if (const int city = nearCity(at); city >= 0 && game_->map().stations) {
            const Offer o = game_->cardsForStation(me_, city, colour);
            if (o.answer == Fine) chooseCity(city); else refuse(o.answer == Impossible ? int(NotEnoughCards) : o.answer, -1);
        }
        return;
    }
    const Offer o = game_->cardsForRoute(me_, route, colour);
    if (o.answer == Fine) { Event e; e.type = ClaimRoute; e.route = route; e.cards = o.cards; send(e); }
    else if (o.answer == FineWithExtra) chooseRoute(route);
    else refuse(o.answer, route);
}

int Front::nearRoute(Vec p) const {
    int best = -1;
    float least = std::max(26 * scale_, 24.f);
    least *= least;
    const auto& routes = game_->map().routes;
    for (int i = 0; i < (int)routes.size(); ++i)
        for (auto& t : routes[i].trains) {
            const Vec q = at(t.x, t.y);
            float d = (q.x - p.x) * (q.x - p.x) + (q.y - p.y) * (q.y - p.y);
            if (game_->routeOwner(i) >= 0) d += 60;                 // of two that lie side by side rather the free one
            if (d < least) { least = d; best = i; }
        }
    return best;
}

int Front::nearCity(Vec p) const {
    int best = -1;
    float least = std::max(20 * scale_, 16.f);
    least *= least;
    const auto& cities = game_->map().cities;
    for (int i = 0; i < (int)cities.size(); ++i) {
        const Vec q = at(cities[i].x, cities[i].y);
        const float d = (q.x - p.x) * (q.x - p.x) + (q.y - p.y) * (q.y - p.y);
        if (d < least && !cities[i].country) { least = d; best = i; }
    }
    return best;
}

Vec Front::routeAt(int route) const {
    const auto& t = game_->map().routes[route].trains;
    return t.empty() ? Vec{} : at(t[t.size() / 2].x, t[t.size() / 2].y);
}
Vec Front::cityAt(int city) const { return at(game_->map().cities[city].x, game_->map().cities[city].y); }

// --- fingers and buttons ----------------------------------------------------

const Front::Zone* Front::zone(const std::string& id) const {
    for (auto i = drawn_.rbegin(); i != drawn_.rend(); ++i) if (i->id == id) return &*i;
    return nullptr;
}

static bool within(const Rect& r, Vec p) { return p.x >= r.x && p.y >= r.y && p.x < r.right() && p.y < r.bottom(); }

void Front::zoom(float by) {
    if (screen_ != Table) return;
    zoom_ = std::clamp(zoom_ * by, 1.f, 3.f);
}

bool Front::pan(float x, float y) {
    if (screen_ != Table || zoom_ <= 1) return false;
    middle_.x += x / std::max(1.f, map_.w);
    middle_.y += y / std::max(1.f, map_.h);
    return true;
}

void Front::touch(int i, bool down, Vec p) {
    if (i < 0 || i > 3) return;
    Finger& f = fingers_[i];
    if (down && !f.down) {
        f = {true, false, p, p};
        if (i > 0 && fingers_[0].down && drag_ == MapDrag) {        // two fingers on the map
            pinch_ = std::hypot(p.x - fingers_[0].at.x, p.y - fingers_[0].at.y);
            held_.clear();
            return;
        }
        if (i > 0) return;
        held_.clear();
        drag_ = NoDrag;
        for (auto z = drawn_.rbegin(); z != drawn_.rend(); ++z)
            if (within(z->r, p)) {
                held_ = z->id;
                if (z->id == "map") drag_ = MapDrag;
                else if (!z->id.compare(0, 5, "hand:")) { drag_ = CardDrag; dragColour_ = atoi(z->id.c_str() + 5); }
                else if (z->drag) drag_ = ListDrag;
                break;
            }
        return;
    }
    if (down) {
        const Vec d{p.x - f.at.x, p.y - f.at.y};
        if (std::hypot(p.x - f.start.x, p.y - f.start.y) > 14) f.moved = true;
        f.at = p;
        if (drag_ == MapDrag && fingers_[0].down && fingers_[1].down && pinch_ > 1) {
            const float now = std::hypot(fingers_[1].at.x - fingers_[0].at.x, fingers_[1].at.y - fingers_[0].at.y);
            zoom(now / pinch_);
            pinch_ = std::max(1.f, now);
            fingers_[0].moved = true;
        } else if (i == 0 && f.moved) {
            if (drag_ == MapDrag) pan(-d.x, -d.y);
            if (drag_ == ListDrag) listAt_ = std::clamp(listAt_ - d.y, 0.f, listEnd_);
        }
        return;
    }
    if (!f.down) return;
    f.down = false;
    if (i > 0) { pinch_ = 0; return; }
    const std::string id = held_;
    const Drag drag = drag_;
    held_.clear();
    drag_ = NoDrag;
    if (drag == CardDrag && f.moved) { if (within(place_, f.at)) dropped(dragColour_, f.at); return; }
    if (f.moved && (drag == MapDrag || drag == ListDrag)) return;
    if (id == "map") {
        const int city = game_ && game_->map().stations ? nearCity(f.at) : -1, route = game_ ? nearRoute(f.at) : -1;
        options_.clear();
        chosenRoute_ = chosenCity_ = -1;
        if (screen_ != Table || !canPlay()) return;
        if (city >= 0 && mine().must == Must::Play) chooseCity(city);
        else if (route >= 0) chooseRoute(route);
        return;
    }
    const Zone* z = zone(id);
    if (!z || !within({z->r.x - 10, z->r.y - 10, z->r.w + 20, z->r.h + 20}, f.at) || !z->tap) return;
    const auto tap = z->tap;                // the list of zones may change meanwhile
    tap();
}

Vec Front::next(Vec from, int dx, int dy) const {
    Vec best = from;
    float least = 1e9f;
    size_t first = 0;
    for (size_t i = 0; i < drawn_.size(); ++i) if (drawn_[i].id == "shade") first = i + 1;
    for (size_t i = first; i < drawn_.size(); ++i) {
        const Zone& z = drawn_[i];
        if (z.id == "map" || !z.tap) continue;
        const Vec c{z.r.x + z.r.w / 2, z.r.y + z.r.h / 2};
        const float along = (c.x - from.x) * dx + (c.y - from.y) * dy, aside = std::fabs((c.x - from.x) * dy) + std::fabs((c.y - from.y) * dx);
        if (along < 6) continue;
        const float d = along + aside * 2.5f;
        if (d < least) { least = d; best = c; }
    }
    return best;
}

void Front::back() {
    if (!dialog_.title.empty()) {
        auto last = dialog_.buttons.back().second;
        dialog_ = {};
        if (last) last();
        return;
    }
    if (!options_.empty()) { options_.clear(); chosenRoute_ = chosenCity_ = -1; return; }
    if (picking_) { picking_ = false; return; }
    if (showTechnos_ && techno_ >= 0) { techno_ = -1; return; }
    if (showTechnos_ || showShares_ || showTickets_) { showTechnos_ = showShares_ = showTickets_ = false; return; }
    if (showMap_) { showMap_ = false; return; }
    if (screen_ == Servers) return;
    ask(say("QuitGame_Title"), say("QuitPlaylink_Message"), {{say("MessageBox_Yes"), [this] {
        link_.leave();
        game_.reset();
        screen_ = Servers;
        play("Intro_J_Disconnected", 1);
    }}, {say("MessageBox_No"), {}}});
}

// --- time -------------------------------------------------------------------

void Front::tick(float dt, float width) {
    w_ = width;
    time_ += dt;
    toastFor_ -= dt;
    flagIn_ -= dt;
    lookedFor_ -= dt;
    freshFor_ -= dt;
    dugFor_ -= dt;
    if (screen_ == End) endFor_ += dt;
    for (auto& s : slides_) s.left -= dt;
    slides_.erase(std::remove_if(slides_.begin(), slides_.end(), [](const Slide& s) { return s.left <= 0; }), slides_.end());
    if (sent_ && (sentFor_ += dt) > 6) sent_ = false;               // it was refused, so another one may be tried
    if (!waiting_.empty() && !painter_.loading()) { painter_.preload(waiting_.front()); waiting_.erase(waiting_.begin()); }
    if (screen_ != Servers && (link_.state() == Link::Lost || link_.state() == Link::Refused || link_.state() == Link::Searching)) {
        if (link_.state() == Link::Lost) { play("Intro_J_ConnectFail", 1); ask(say("LocalGameError_Title"), say("Error_ServerDisconnected"), {}); }
        link_.leave();
        game_.reset();
        screen_ = Servers;
    } else if (screen_ == Servers && link_.state() == Link::Refused) {
        play("Intro_J_ConnectFail", 1);
        ask(say("LocalGameError_Title"), say(link_.refusal() == 2 ? "Error_NoMoreAvailableSeat" : "Error_UnknownError"), {});
        link_.leave();
    } else if (screen_ == Servers && link_.state() == Link::Lost) { toast(say("Error_TimedOut"), true); link_.leave(); }
}

// --- drawing: pieces --------------------------------------------------------

bool Front::pic(const std::string& name, const Rect& r, uint32_t tint, const Rect& from) {
    if (!painter_.ready(name)) return false;
    painter_.image(painter_.picture(name), view_, r, tint, from);
    return true;
}

void Front::centred(const std::string& name, Vec c, float w, uint32_t tint) {
    if (!painter_.ready(name)) return;
    const Picture p = painter_.picture(name);
    if (!p.w) return;
    const float h = w * p.h / p.w;
    painter_.image(p, view_, {c.x - w / 2, c.y - h / 2, w, h}, tint);
}

// Text in the middle of the height of `r`; smaller when it does not fit.
void Front::write(float size, const std::string& text, const Rect& r, uint32_t colour, Align align, bool shadow, bool wrap) {
    if (text.empty()) return;
    Vec m = painter_.measure(font, size, text, wrap ? r.w : 0);
    while ((m.y > r.h + 1 || m.x > r.w + 1) && size > 9) { size *= 0.92f; m = painter_.measure(font, size, text, wrap ? r.w : 0); }
    const Rect to{r.x, r.y + (r.h - m.y) / 2, r.w, m.y + size};
    if (shadow) painter_.text(font, size, text, view_, {to.x + 1.5f, to.y + 1.5f, to.w, to.h}, 0xB0000000, align, wrap);
    painter_.text(font, size, text, view_, to, colour, align, wrap);
}

bool Front::button(const std::string& id, const std::string& look, const Rect& r, const std::string& label, std::function<void()> tap, bool on) {
    const bool down = held(id) && on;
    const Rect to = down ? Rect{r.x + r.w * 0.025f, r.y + r.h * 0.025f, r.w * 0.95f, r.h * 0.95f} : r;
    pic(look, to, on ? kWhite : 0xFF808080);
    if (!label.empty()) write(std::min(26.f, r.h * 0.42f), label, {to.x + to.w * 0.13f, to.y + to.h * 0.1f, to.w * 0.74f, to.h * 0.74f}, kWhite, Align::Centre, true);
    if (on) hot(id, r, [this, tap] { play("ButtonClick", 1); if (tap) tap(); });
    return down;
}

std::string Front::cardName(int colour) const { return "card_" + cards_ + "_" + kCards[std::clamp(colour, 0, 8)]; }

void Front::card(int colour, const Rect& r, uint32_t tint) {
    if (colour < 0) { pic("no_card", r, tint); return; }
    pic(cardName(colour), r, tint);
}

std::string Front::ticketName(int t) const {
    const Map& m = game_->map();
    const Ticket& k = m.tickets[t];
    std::string to = m.cities[k.to[0].first].name;
    if (k.to.size() > 1 || m.cities[k.to[0].first].country) {
        // A ticket to a country: its picture is named after the country without the number of the way in.
        const bool city = !k.to.empty() && k.to.size() == 1;
        if (!city) while (!to.empty() && isdigit((unsigned char)to.back())) to.pop_back();
        if (tickets_ == "pa" && to == "ontario") to += "1";
    }
    return "ticket_" + tickets_ + "-" + m.cities[k.from].name + "-" + to;
}

float Front::ticketShape() const { const int m = game_->map().id; return m == De || m == Nc || m == In || m == Uk || m == Ua || m == Ow ? 250 / 161.f : 161 / 250.f; }

void Front::ticket(int t, const Rect& r, uint32_t tint) {
    if (pic(ticketName(t), r, tint)) return;
    fill(r, rgba(0.9f, 0.86f, 0.75f, 1));
}

void Front::face(const Who& w, Vec c, float size) {
    std::string name = "face_human_", bot = w.bot;
    if (!bot.empty()) { if (bot.back() == 'T') bot.pop_back(); name = "face_" + bot + "_"; }
    const std::string full = name + colourName(w.colour);
    if (!painter_.ready(full)) return;
    const Picture p = painter_.picture(full);
    if (!p.w) return;
    const float h = size * (bot.empty() ? 1.f : 1.1f), width = h * p.w / p.h;
    painter_.image(p, view_, {c.x - width / 2, c.y - h / 2, width, h});
}

void Front::number(int n, Vec c, float size, uint32_t colour) { write(size, std::to_string(n), {c.x - 60, c.y - size, 120, size * 2}, colour, Align::Centre, true, false); }

void Front::background(const std::string& name) { pic(name, {w_ / 2 - 840, 0, 1680, 720}); }

// --- drawing: screens -------------------------------------------------------

void Front::draw(const Matrix& view) {
    view_ = view;
    zones_.clear();
    switch (screen_) {
        case Servers: servers(); break;
        case Lobby: lobby(); break;
        case Table: table(); break;
        case Waiting: waiting(); break;
        case End: end(); break;
    }
    if (link_.givingUpIn() > 0 && screen_ != Servers && dialog_.title.empty()) {
        shade(0.6f);
        sheet(say("PlayLink_Reconnecting_Title"), 340, 640);
        write(24, say("PlayLink_Reconnecting_Message", std::to_string((int)std::ceil(link_.givingUpIn()))), {w_ / 2 - 240, 250, 480, 150}, kBrown);
        button("quit", "button_red", {w_ / 2 - 105, 420, 210, 92}, say("GameError_QuitButton"), [this] { link_.leave(); game_.reset(); screen_ = Servers; });
    }
    drawToast();
    drawDialog();
    drawn_.swap(zones_);
}

void Front::servers() {
    pic("station", {w_ / 2 - 780, 0, 1560, 720});
    const float x = w_ / 2 - 408, y = 97;
    pic("notebook", {x, y, 816, 526});
    pic("deco", {x + 72, y + 15, 671, 144});
    write(32, say("MainScreen_PlayLink_WelcomeTitle"), {x + 130, y + 30, 555, 110}, 0xFF181818);
    const auto& list = link_.servers();
    if (link_.state() == Link::Connecting) {
        write(28, link_.server().name, {x + 100, y + 210, 600, 60}, 0xFF181818);
        write(24, "...", {x + 100, y + 280, 600, 60}, 0xFF181818);
        button("cancel", "button_red", {x + 303, y + 385, 210, 92}, say("MessageBox_Cancel"), [this] { link_.leave(); });
        return;
    }
    if (list.empty()) {
        write(28, say("PlayLink_SearchingServersLabel"), {x + 100, y + 185, 600, 60}, 0xFF181818);
        for (int i = 0; i < 8; ++i) {
            const float a = i * 0.7854f, s = 0.25f + 0.75f * std::fmod(i / 8.f + 1 - std::fmod(time_, 1.f), 1.f);
            const Vec c{x + 400 + std::cos(a) * 26, y + 290 + std::sin(a) * 26};
            fill({c.x - 4, c.y - 4, 8, 8}, rgba(0.1f, 0.1f, 0.1f, 1 - s));
        }
        write(20, say("PlayLink_ConnectionTip_1"), {x + 110, y + 340, 580, 90}, 0xFF303030);
        return;
    }
    write(28, say("LocalPlay_PickServerLabel"), {x + 100, y + 165, 600, 50}, 0xFF181818);
    for (int i = 0; i < (int)list.size() && i < 3; ++i) {
        const Rect r{x + 200, y + 220 + 72 * i, 400, 66};
        const std::string id = "server:" + std::to_string(i);
        fill(r, held(id) ? 0xFF2E9A2A : list[i].state == 3 ? 0x30000000 : 0x18000000);
        write(26, list[i].name, {r.x + 16, r.y, r.w - 32, r.h}, 0xFF181818);
        hot(id, r, [this, i] { play("ButtonClick", 1); link_.join(i); });
    }
    if (const int to = link_.joiningTo(); link_.joiningIn() >= 0 && to >= 0) {
        std::string s = say("MainScreen_PlayLink_AutoConnection", list[to].name);
        if (const size_t p = s.find("%d"); p != std::string::npos) s.replace(p, 2, std::to_string((int)std::ceil(link_.joiningIn())));
        write(20, s, {x + 100, y + 440, 600, 50}, 0xFF303030);
    }
}

void Front::lobby() {
    background("wood");
    pic("gears", {0, 0, 406, 150});
    flipped("gears", {w_ - 406, 0, 406, 150});
    write(32, say("CreateGameSetupPanel_PlayLink_Title"), {w_ / 2 - 280, 14, 560, 50}, kGold, Align::Centre, true);
    const Seat* me = link_.mySeat();
    const bool master = me && me->master;
    const int map = link_.settings().map;

    // my face within the ribbons of the colours
    const float x = (w_ - 1280) / 4;
    static const Rect ribbons[] = {{168, 72, 123, 129}, {104, 240, 101, 83}, {104, 138, 130, 124}, {106, 304, 129, 123}, {173, 361, 124, 130}};
    for (int c = 0; c < SeatColourCount; ++c) {
        const Rect r{ribbons[c].x + x, ribbons[c].y, ribbons[c].w, ribbons[c].h};
        const std::string id = "colour:" + std::to_string(c);
        pic((link_.colour == c || held(id) ? "choice_on_" : "choice_") + std::string(kColours[c]), r);
        hot(id, r, [this, c] { play("ButtonClick", 1); if (c != link_.colour) link_.tell({{"PlayerColorIndex", std::to_string(c)}}); if (onSave) onSave(); });
    }
    pic("ring", {171 + x, 141, 281, 281});
    pic(std::string("face_") + colourName(link_.colour), {193 + x, 68, 232, 328});
    pic("bulb", {207 + x, 177, 209, 208});
    const bool first = me && link_.settings().first == link_.me();
    button("flag", first ? "flag_on" : "flag_off", {462 + x, 304, 116, 116}, "", [this, first] {
        if (flagIn_ > 0) return;
        flagIn_ = 0.5f;
        link_.tell({{"FirstToPlay", first ? "false" : "true"}});
    });
    pic("namebox", {42 + x, 462, 540, 92});
    write(30, link_.name, {90 + x, 478, 444, 56}, kBrown, Align::Centre, false, false);
    hot("name", {42 + x, 462, 540, 92}, [this] { play("ButtonClick", 1); if (onNameWanted) onNameWanted(); });

    // everybody
    const auto& seats = link_.seats();
    const int count = std::clamp(link_.seatCount() > 0 ? link_.seatCount() : 5, 2, 5);
    for (int i = 0; i < count; ++i) {
        const Seat* s = nullptr;
        for (auto& o : seats) if (o.index == i && o.taken()) s = &o;
        const Vec c{62 + x + 100 * i + 50, 622};
        const std::string id = "seat:" + std::to_string(i);
        if (s) {
            centred("ring_floor", c, 80);
            face({s->name, s->bot, s->colour, false}, c, 70);
            centred(s->bot.empty() ? "ring_human" : "ring_bot", c, 118, s->connected || !s->bot.empty() ? kWhite : 0xFF707070);
            write(16, s->name, {c.x - 49, 674, 98, 26}, kWhite, Align::Centre, true, false);
            if (s->master) fill({c.x - 5, 566, 10, 5}, kGold);
        } else if (master) centred("add", c, held(id) ? 70 : 78, 0xE0FFFFFF);
        else centred("ring_bot", c, 118, 0x80FFFFFF);
        if (!master || (s && s->uuid == link_.uuid)) continue;
        // Like in the original a tap goes on to the next kind of player: nobody, then the bots one after another.
        std::string next = kBots[0];
        if (s && !s->bot.empty()) {
            next = "empty";
            const int bots = map == As || map == Ch || map == Eu || map == In || map == Us || map == Nc || map == Pa ? 4 : 3;
            for (int b = 0; b + 1 < bots; ++b) if (s->bot == kBots[b]) next = kBots[b + 1];
        }
        const bool person = s && s->bot.empty();
        const std::string name = s ? s->name : "";
        hot(id, {c.x - 48, 570, 96, 110}, [this, i, next, person, name] {
            auto change = [this, i](const std::string& to) { link_.tell({{"SeatIndex", std::to_string(i)}, {"SeatName", to}}); };
            if (person) ask(say("KickedOutTitle"), say("KickedOutMessage_Format", name), {{say("MessageBox_Yes"), [change] { change("empty"); }}, {say("MessageBox_No"), {}}});
            else { play(next == "empty" ? "GSU_F_BotOff" : "GSU_F_BotOn", 1); change(next); }
        });
    }

    // the map
    const float mx = w_ - 640 - x;
    pic("panel", {mx + 5, 120, 613, 481});
    if (map >= 0 && map < MapCount && map != Mu) {
        const std::string thumb = std::string("thumb_") + kMapNames[map];
        if (painter_.ready(thumb)) {
            const Picture p = painter_.picture(thumb);
            if (p.w) {
                const float k = std::min(500.f / p.w, 324.f / p.h), w = p.w * k, h = p.h * k;
                painter_.image(p, view_, {mx + 312 - w / 2, 360 - h / 2, w, h});
                if (master) hot("maps", {mx + 312 - w / 2, 360 - h / 2, w, h}, [this] { play("ButtonClick", 1); picking_ = true; });
            }
        }
        write(28, say(std::string("MapName_") + kMapNames[map]), {mx + 100, 136, 420, 50}, kGold, Align::Centre, true);
        if (!link_.allowed(map)) centred("warning", {mx + 470, 240}, 73);
    }
    int taken = 0;
    for (auto& s : seats) taken += s.taken();
    const int most = map == Ch || map == Nc ? 3 : map == In || map == Uk || map == Ua ? 4 : 5;
    if (master) {
        button("change", "change", {mx + 62, 546, 154, 54}, say("MapSelection_ChangeMap_Small_Button"), [this] { picking_ = true; });
        const bool ready = taken >= 2 && taken <= most && link_.allowed(map);
        button("play", ready ? "play_on" : "play_off", {mx + 235, 575, 295, 130}, "", [this] { link_.tell({{"StartGame", "true"}}); }, ready);
        write(30, say("AsyncGame_YourTurn_PlayButton"), {mx + 300, 622, 165, 50}, ready ? kWhite : 0xFFA0A0A0, Align::Centre, true);
        if (taken > most) centred("warning", {mx + 560, 600}, 70);
        if (taken < 2) write(18, say("PlayScreen_PlayLink_PlayerInstructionOneHumanAlone"), {mx + 20, 610, 210, 90}, kWhite, Align::Centre, true);
        else write(20, say("MaxPlayerLabel", std::to_string(most)), {mx + 30, 620, 190, 70}, taken > most ? 0xFF4040FF : kWhite, Align::Centre, true);
    } else {
        write(22, say("GameDetailsController_Waiting_Label"), {mx + 60, 610, 500, 80}, kWhite, Align::Centre, true);
    }
    button("back", "back", {4, 2, 73, 73}, "", [this] { back(); });
    if (!link_.solo().empty() && dialog_.title.empty()) {
        ask(say("ResumeGame_Title"), say("ResumeGame_SoloMessage"), {{say("MessageBox_Yes"), [this] { link_.resume(true); }}, {say("MessageBox_No"), [this] { link_.resume(false); }}});
    }
    if (picking_ && master) maps();
}

void Front::maps() {
    shade(0.93f);
    write(30, say("MapSelection_SelectMap_Button"), {w_ / 2 - 300, 8, 600, 50}, kGold, Align::Centre, true);
    const float cw = (w_ - 80) / 6, x = 40;
    for (int i = 0; i < kPlayMapCount; ++i) {
        const int m = kPlayMaps[i];
        const Rect r{x + cw * (i % 6), 66 + 214.f * (i / 6), cw - 12, 204};
        const std::string id = std::string("map:") + kMapNames[m], thumb = std::string("thumb_") + kMapNames[m];
        const bool on = link_.allowed(m);
        fill(r, held(id) ? 0xFF3A5A2E : m == link_.settings().map ? 0xFF2E6F2A : 0xC0202830);
        if (painter_.ready(thumb)) {
            const Picture p = painter_.picture(thumb);
            if (p.w) {
                const float k = std::min((r.w - 14) / p.w, 150.f / p.h);
                painter_.image(p, view_, {r.x + r.w / 2 - p.w * k / 2, r.y + 82 - p.h * k / 2, p.w * k, p.h * k}, on ? kWhite : 0xFF606060);
            }
        }
        write(17, say(std::string("MapName_") + kMapNames[m]), {r.x + 4, r.y + 160, r.w - 8, 42}, on ? kWhite : 0xFF909090);
        if (!on) centred("warning", {r.x + r.w / 2, r.y + 82}, 56);
        hot(id, r, [this, m, on] {
            play("ButtonClick", 1);
            if (!on) { toast(say("ForbiddenOpenGame_NotOwnMap", say(std::string("MapName_") + kMapNames[m])), true); return; }
            picking_ = false;
            link_.tell({{"MapName", std::string(kMapNames[m]) + "Map"}});
        });
    }
    button("back", "back", {4, 2, 73, 73}, "", [this] { picking_ = false; });
}

// --- drawing: the game ------------------------------------------------------

void Front::table() {
    if (!game_) return;
    const bool turn = game_->current() == me_ && me_ >= 0, choosing = me_ >= 0 && !mine().choice.empty() && !sent_;
    const bool first = me_ >= 0 && mine().must == Must::AskForFirstTickets && !sent_;
    if (!turn && !choosing && !first && !showMap_ && freshFor_ <= 0 && dugFor_ <= 0) { waiting(); return; }
    background(std::string("table_") + colourName(link_.colour));
    board();
    if (showTickets_ && !choosing) tickets(); else players();
    if (choosing) chooser(); else column();
    if (me_ >= 0) hand(636, 172, w_ - 160);

    std::string status = turn ? say("StatusMessage_YourTurn") : game_->current() >= 0 ? who_[game_->current()].name : "";
    if (choosing || first) {
        status = say("StatusMessage_ChooseTickets");
        const int f = game_->firstPlayer();
        if (!game_->started() && f >= 0 && f < (int)who_.size()) status += " \xE2\x80\x93 " + (f == me_ ? say("StatusMessage_YouPlayFirst") : say("StatusMessage_OtherPlayFirst", who_[f].name));
    } else if (turn) switch (mine().must) {
        case Must::SecondCard: status = say("StatusMessage_PickSecondCard"); break;
        case Must::ThirdCard: status = say("WaterTenders"); break;
        case Must::SecondRoute: status = say("StatusMessage_claimSecondRoute"); break;
        case Must::PutTrackPiece: status = say("StatusMessage_PickTrackPiece"); break;
        case Must::BuyShare: status = say("StatusMessage_BuyStockShares"); break;
        default: break;
    }
    for (char& c : status) if (c == '\n') c = ' ';
    pic("banner", {w_ / 2 - 330, 3, 660, 50});
    write(24, status, {w_ / 2 - 300, 5, 600, 44}, turn ? kGold : kWhite, Align::Centre, false, false);
    button("back", "back", {4, 2, 64, 64}, "", [this] { back(); });

    // giving up what a technology would still allow
    if (turn && !sent_ && (mine().must == Must::SecondRoute || (mine().must == Must::Play && (game_->has(me_, RightOfWay) || game_->has(me_, Thermocompressor)))))
        button("pass", "button_red", {place_.right() - 150, place_.y + 6, 140, 62}, say("Pass"), [this] {
            const bool right = game_->has(me_, RightOfWay);
            ask(say(right ? "RightOfWay_DialogBox_Title" : "Pass_DialogBox_Title"), say(right ? "RightOfWay_DialogBox_Message" : "Thermocompressor_DialogBox_Message"),
                {{say("Pass"), [this] { Event e; e.type = RemoveTechnologies; send(e); }}, {say("MessageBox_Cancel"), {}}});
        });
    if (showMap_ && !turn) button("watch", "button_blue", {place_.right() - 150, place_.y + 6, 140, 62}, say("Return"), [this] { showMap_ = false; });

    if (first) firstMix();
    else if (turn && mine().must == Must::Dig && !sent_) tunnel();
    else if (turn && mine().must == Must::BuyShare && !sent_) shares();
    else if (showTechnos_) technologies();
    else if (showShares_) shares();
    else if (!options_.empty()) options();
    else if (dugFor_ > 0) tunnel();
}

void Front::cars(int route, const std::string& atlas, float grow, uint32_t tint) {
    if (!painter_.ready(atlas)) return;
    const Picture p = painter_.picture(atlas);
    const Map& m = game_->map();
    // A car of the original is 113 of the 160 pixels of its place; on the board its length is about 1/28 of the longer side.
    const float s = std::max(m.width, m.height) / 28.f * 160 / 113 * 1.12f * scale_ * grow;
    for (auto& t : m.routes[route].trains) {
        const int f = ((t.turn % 180 + 180) % 180) / 5;
        const Vec c = at(t.x, t.y);
        painter_.image(p, view_, {c.x - s / 2, c.y - s / 2, s, s}, tint, {(f % 6 + 0.01f) / 6, (f / 6 + 0.01f) / 6, 0.98f / 6, 0.98f / 6});
    }
}

void Front::board() {
    const Map& m = game_->map();
    place_ = {178, 66, w_ - 178 - 158, 560};
    const float fit = std::min(place_.w / m.width, place_.h / m.height);
    scale_ = fit * zoom_;
    map_.w = m.width * scale_;
    map_.h = m.height * scale_;
    const Rect window{place_.x + std::max(0.f, (place_.w - map_.w) / 2), place_.y + std::max(0.f, (place_.h - map_.h) / 2), std::min(place_.w, map_.w), std::min(place_.h, map_.h)};
    const float hx = window.w / map_.w / 2, hy = window.h / map_.h / 2;
    middle_.x = std::clamp(middle_.x, hx, 1 - hx);
    middle_.y = std::clamp(middle_.y, hy, 1 - hy);
    map_.x = window.x + window.w / 2 - middle_.x * map_.w;
    map_.y = window.y + window.h / 2 - middle_.y * map_.h;

    const Vec a = view_(window.x, window.y), b = view_(window.right(), window.bottom());
    painter_.clip({a.x, a.y, b.x - a.x, b.y - a.y});
    if (!pic("map_" + style_, map_)) fill(map_, 0xFF8FB0C0);
    hot("map", window, {});

    const float pulse = 0.5f + 0.5f * std::sin(time_ * 6);
    const float unit = std::max(m.width, m.height) / 28.f * scale_;         // length of a car
    if (m.id == Fr)                                                         // coloured tracks that somebody has laid
        for (int r = 0; r < (int)m.routes.size(); ++r) {
            const int piece = game_->pieceOn(r);
            if (piece < 0 || game_->routeOwner(r) >= 0) continue;
            const std::string name = std::string("piece_1_") + kCards[std::clamp(m.pieces[piece].colour, 0, 7)];
            if (!painter_.ready(name)) continue;
            const Picture p = painter_.picture(name);
            for (auto& t : m.routes[r].trains) {
                const Vec c = at(t.x, t.y);
                painter_.image(p, view_ * Matrix::move(c.x, c.y) * Matrix::turn(-t.turn * 0.0174533f), {-unit * 0.52f, -unit * 0.2f, unit * 1.04f, unit * 0.4f});
            }
        }
    if (chosenRoute_ >= 0)
        for (auto& t : m.routes[chosenRoute_].trains) {
            const Vec c = at(t.x, t.y);
            painter_.fill(view_ * Matrix::move(c.x, c.y) * Matrix::turn(-t.turn * 0.0174533f), {-unit * 0.58f, -unit * 0.26f, unit * 1.16f, unit * 0.52f}, rgba(1, 0.95f, 0.4f, 0.55f + 0.35f * pulse));
        }
    for (int r = 0; r < (int)m.routes.size(); ++r) {
        const int owner = game_->routeOwner(r);
        if (owner < 0) continue;
        const bool isNew = freshFor_ > 0 && contains(fresh_, r);
        cars(r, std::string("wagons_") + colourName(who_[owner].colour), isNew ? 1 + 0.5f * std::max(0.f, freshFor_ - 0.7f) : 1, kWhite);
    }
    // the ends of the tickets
    std::vector<int> show;
    if (me_ >= 0 && !mine().choice.empty()) show = looked_ >= 0 ? std::vector<int>{looked_} : mine().choice;
    else if (looked_ >= 0) show = {looked_};
    std::set<int> cities;
    for (int t : show) { cities.insert(m.tickets[t].from); for (auto& to : m.tickets[t].to) cities.insert(to.first); }
    for (int c : cities) {
        if (!m.cities[c].x && !m.cities[c].y) continue;            // a country without a place
        centred(looked_ >= 0 ? "glow_on" : "glow_ok", cityAt(c), std::max(unit * (1.9f + 0.4f * pulse), 34.f), 0xD0FFFFFF);
        centred(looked_ >= 0 ? "city_on" : "city_ok", cityAt(c), std::max(unit * 0.75f, 16.f));
    }
    if (chosenCity_ >= 0) centred("glow_on", cityAt(chosenCity_), unit * (1.8f + 0.5f * pulse));
    for (int c = 0; m.stations && c < (int)m.cities.size(); ++c)
        if (const int o = game_->stationOwner(c); o >= 0) { const Vec p = cityAt(c); centred(std::string("station_") + colourName(who_[o].colour), {p.x, p.y - unit * 0.35f}, unit * 0.75f); }
    painter_.unclip();

    static const float margin[4] = {0.36f, 0.36f, 0.36f, 0.36f};
    if (painter_.ready("frame")) painter_.box(painter_.picture("frame"), view_, {window.x - 6, window.y - 6, window.w + 12, window.h + 12}, margin, 220, 220, kWhite, false);
}

void Front::column() {
    const float x = w_ - 146;
    pic("column", {x - 11, -30, 160, 700});
    const bool turn = canPlay();
    const Player* p = me_ >= 0 ? &mine() : nullptr;
    auto slot = [&](int i) { return Rect{x + 8, 10 + 88.f * i, 125, 81}; };
    // Cards to draw without seeing them, the five open ones, tickets.
    const Rect deck = slot(0);
    const bool can = turn && game_->canPickDeck(me_) == Fine;
    pic("deck_cards", {deck.x - 11, deck.y - 11, 156, 102}, can || !turn ? kWhite : 0xFF909090);
    write(20, std::to_string(game_->deckSize()), {deck.x + 70, deck.y + 50, 52, 28}, kWhite, Align::Right, true, false);
    if (can) hot("deck", deck, [this] { Event e; e.type = PickDeck; send(e); });
    for (int i = 0; i < 5; ++i) {
        const Rect r = slot(i + 1);
        const std::string id = "open:" + std::to_string(i);
        const int answer = p ? game_->canPickVisible(me_, i) : int(NotYourTurn);
        const bool good = turn && answer == Fine;
        const float push = held(id) ? 6 : 0;
        card(game_->colourOf(game_->visible(i)), {r.x - push, r.y, r.w, r.h}, good || !turn ? kWhite : 0xFF808080);
        if (good) hot(id, r, [this, i] { Event e; e.type = PickVisible; e.slot = i; send(e); });
        else if (turn) hot(id, r, [this, answer] { if (answer == LocoNotAllowed) toast(say("StatusMessage_OneCardPicked"), true); });
    }
    const Rect t = slot(6);
    const bool ask1 = turn && game_->canAskForTickets(me_) == Fine;
    if (game_->ticketsLeft()) pic("deck_tickets", {t.x - 11, t.y - 11, 156, 102}, ask1 || !turn ? kWhite : 0xFF909090);
    write(20, std::to_string(game_->ticketsLeft()), {t.x + 70, t.y + 50, 52, 28}, kWhite, Align::Right, true, false);
    if (!ask1) return;
    hot("tickets", t, [this] {
        const Map& m = game_->map();
        if (m.longDeck && m.id == De) {
            // four in any mix of short and long ones
            std::vector<std::pair<std::string, std::function<void()>>> buttons;
            const int all = std::min(4, game_->ticketsLeft());
            for (int s = 0; s <= all; ++s) {
                if (s > game_->shortLeft() || all - s > game_->longLeft()) continue;
                buttons.push_back({std::to_string(s) + " + " + std::to_string(all - s), [this, s, all] { Event e; e.type = AskForTickets; e.nbrShort = s; e.nbrLong = all - s; send(e); }});
            }
            buttons.push_back({say("MessageBox_Cancel"), {}});
            ask(say("NewTicketsMessageBox_Title"), say("AskForTicketsMessageBoxController_Message") + "\n" + say("AskForTicketsMessageBoxController_ShortTickets") + " + "
                + say("AskForTicketsMessageBoxController_LongTickets"), std::move(buttons));
            return;
        }
        ask(say("NewTicketsMessageBox_Title"), say("NewTicketsMessageBox_Message"),
            {{say("MessageBox_Yes"), [this] { Event e; e.type = AskForTickets; e.nbrShort = game_->map().offered; send(e); }}, {say("MessageBox_No"), {}}});
    });
}

// The first tickets of Germany: everybody says how many of each kind to look at.
void Front::firstMix() {
    shade(0.6f);
    sheet(say("FirstTicketsMessageBox_Title"), 340, 760);
    write(22, say("AskForTicketsMessageBoxController_Message"), {w_ / 2 - 300, 236, 600, 54}, kBrown);
    for (int s = 0; s <= 4; ++s) {
        const Rect r{w_ / 2 - 320 + 130.f * s, 300, 120, 170};
        const std::string id = "mix:" + std::to_string(s);
        fill(r, held(id) ? 0x602E9A2A : 0x20000000);
        for (int i = 0; i < 4; ++i) pic(i < s ? "deck_short" : "deck_long", {r.x + 10 + 8 * i, r.y + 8 + 22 * i, 76, 49});
        write(22, std::to_string(s) + " + " + std::to_string(4 - s), {r.x, r.y + 132, r.w, 36}, kBrown);
        hot(id, r, [this, s] { Event e; e.type = AskForFirstTickets; e.nbrShort = s; e.nbrLong = 4 - s; send(e); });
    }
    write(20, say("AskForTicketsMessageBoxController_ShortTickets") + " + " + say("AskForTicketsMessageBoxController_LongTickets"), {w_ / 2 - 300, 474, 600, 40}, kBrown);
}

void Front::chooser() {
    const Player& p = mine();
    const float x = w_ - 152;
    pic(std::string("column_") + colourName(link_.colour), {x, 2, 148, 628});
    const int n = (int)p.choice.size();
    const float shape = ticketShape();
    const bool tall = shape > 1;
    const int columns = tall && n > 3 ? 2 : 1;
    const int rows = (n + columns - 1) / columns;
    float w = columns == 2 ? 66 : tall ? 100 : 130, h = w * shape;
    const float step = std::min(h + 10, 520.f / std::max(1, rows));
    if (h > step - 4) { h = step - 4; w = h / shape; }
    const float top = 14 + (530 - rows * step) / 2;
    for (int i = 0; i < n; ++i) {
        const int t = p.choice[i];
        const bool in = contains(kept_, t);
        const float cx = x + 74 + (columns == 2 ? (i % 2 ? 34 : -34) : 0);
        const Rect r{cx - w / 2, top + step * (i / columns), w, h};
        const std::string id = "ticket:" + std::to_string(i);
        ticket(t, r, in ? kWhite : 0xFFB0B0B0);
        if (in) pic(tall ? "" : "ticket_light", tall ? Rect{} : Rect{r.x - 3, r.y - 3, r.w + 6, r.h + 6});
        if (in) centred("icon_ok", {r.right() - 14, r.y + 14}, 34);
        hot(id, r, [this, t] {
            play("IG_F_GoalCard", 1);
            if (contains(kept_, t)) kept_.erase(std::find(kept_.begin(), kept_.end(), t)); else kept_.push_back(t);
            looked_ = t;
            lookedFor_ = 3;
        });
    }
    if (looked_ >= 0 && lookedFor_ <= 0) looked_ = -1;
    if (looked_ >= 0) {                                                     // large, beside the column
        const float bw = tall ? 200 : 300, bh = bw * shape;
        ticket(looked_, {x - bw - 14, 80, bw, bh});
    }
    const int answer = game_->canChoose(me_, kept_);
    const bool good = answer == Fine;
    button("done", "button_green", {x + 2, 556, 144, 68}, say("DoneButtonTitle"), [this] {
        Event e;
        if (mine().must == Must::ChooseFirstTickets) { e.type = ChooseFirstTickets; e.tickets = kept_; }
        else { e.type = ReturnTickets; for (int t : mine().choice) if (!contains(kept_, t)) e.tickets.push_back(t); }
        send(e);
        kept_.clear();
    }, good);
    if (!good) {
        const int least = std::min(mine().must == Must::ChooseFirstTickets ? game_->map().startMin : game_->map().keepMin, n);
        write(20, say("RulesPoint_SelectMoreTicket", std::to_string(std::max(0, least - (int)kept_.size()))), {place_.x + 20, place_.bottom() - 44, place_.w - 40, 38}, kWhite, Align::Centre, true);
    }
}

void Front::players() {
    const int n = game_->players();
    const float step = std::min(112.f, 540.f / n);
    for (int i = 0; i < n; ++i) {
        const Player& p = game_->player(i);
        const Who& w = who_[i];
        const std::string c = colourName(w.colour);
        const Rect r{2, 70 + step * i, 168, 119};
        if (game_->current() == i) pic("opponent_light_" + c, {r.x - 4, r.y - 4, r.w + 8, r.h + 8}, rgba(1, 1, 1, 0.6f + 0.4f * std::sin(time_ * 4)));
        pic((w.bot.empty() ? "opponent_human_" : "opponent_bot_") + c, r);
        write(16, w.name, {r.x + 8, r.y + 3, r.w - 20, 22}, kWhite, Align::Left, true, false);
        face(w, {r.x + 27, r.y + 86}, 50);
        write(26, std::to_string(p.score), {r.x + 52, r.y + 26, 70, 36}, kWhite, Align::Centre, true, false);
        pic("train_" + c, {r.x + 118, r.y + 26, 42, 26});
        write(17, std::to_string(p.trains), {r.x + 116, r.y + 48, 46, 22}, kWhite, Align::Centre, true, false);
        pic("icon_card", {r.x + 52, r.y + 66, 32, 20});
        write(17, std::to_string(p.hand.size()), {r.x + 86, r.y + 64, 28, 24}, kWhite, Align::Centre, true, false);
        pic("icon_ticket", {r.x + 52, r.y + 88, 32, 20});
        write(17, std::to_string(p.tickets.size()), {r.x + 86, r.y + 86, 28, 24}, kWhite, Align::Centre, true, false);
        if (game_->map().stations) {
            pic("station_" + c, {r.x + 122, r.y + 72, 18, 26});
            write(17, std::to_string(p.stationsLeft), {r.x + 140, r.y + 74, 22, 24}, kWhite, Align::Centre, true, false);
        }
        if (i == me_) hot("mine", r, [this] { play("ButtonClick", 1); showTickets_ = true; listAt_ = 0; });
    }
}

// My tickets instead of the players.
void Front::tickets() {
    const Player& p = mine();
    const float shape = ticketShape(), w = shape > 1 ? 104 : 150, h = w * shape, step = h + 8;
    listEnd_ = std::max(0.f, step * p.tickets.size() - 545);
    listAt_ = std::clamp(listAt_, 0.f, listEnd_);
    const Rect area{4, 72, 166, 552};
    hot("list", area, [this] { showTickets_ = false; looked_ = -1; }, true);
    const Vec a = view_(area.x, area.y), b = view_(area.right(), area.bottom());
    painter_.clip({a.x, a.y, b.x - a.x, b.y - a.y});
    for (int i = 0; i < (int)p.tickets.size(); ++i) {
        const int t = p.tickets[i];
        const Rect r{area.x + 83 - w / 2, area.y + 4 + step * i - listAt_, w, h};
        if (r.bottom() < area.y || r.y > area.bottom()) continue;
        ticket(t, r, looked_ < 0 || looked_ == t ? kWhite : 0xFFA0A0A0);
        if (game_->completed(me_, t)) { if (shape < 1) pic("ticket_done", {r.x - 3, r.y - 3, r.w + 6, r.h + 6}); else centred("icon_ok", {r.right() - 14, r.y + 14}, 36); }
        const Rect seen{r.x, std::max(r.y, area.y), r.w, std::min(r.bottom(), area.bottom()) - std::max(r.y, area.y)};
        hot("own:" + std::to_string(i), seen, [this, t] { play("ButtonClick", 1); looked_ = looked_ == t ? -1 : t; lookedFor_ = 1e9f; }, true);
    }
    painter_.unclip();
}

void Front::hand(float y, float left, float right) {
    const Player& p = mine();
    int count[9] = {}, kinds = 0;
    for (int c : p.hand) {
        bool flying = false;
        for (auto& s : slides_) flying = flying || s.card == c;
        if (!flying && game_->colourOf(c) >= 0) ++count[game_->colourOf(c)];
    }
    for (int c : count) kinds += c > 0;
    const float w = 125, h = 81, step = kinds > 1 ? std::min(w + 6, (right - left - w) / (kinds - 1)) : 0;
    float x = (left + right) / 2 - (step * (kinds - 1) + w) / 2;
    for (int c : kHandOrder) {
        if (!count[c]) continue;
        const std::string id = "hand:" + std::to_string(c);
        const bool pulled = drag_ == CardDrag && dragColour_ == c && fingers_[0].moved;
        const Rect r{x, y, w, h};
        for (int i = std::min(count[c], 4) - 1; i >= 0; --i) card(c, {r.x + 3.f * i, r.y - 3.f * i, w, h}, pulled ? 0x80FFFFFF : i ? 0xFFC8C8C8 : kWhite);
        fill({r.x + 4, r.y + 4, 34, 30}, 0xD0201810);
        write(23, std::to_string(count[c]), {r.x + 4, r.y + 4, 34, 30}, kWhite, Align::Centre, false, false);
        if (screen_ == Table) hot(id, {r.x, r.y - 6, kinds > 1 ? std::min(w, step) : w, h + 8}, [] {}, true);
        for (auto& s : slides_) if (game_->colourOf(s.card) == c) {
            const float k = 1 - s.left / 0.45f, e = k * k * (3 - 2 * k);
            card(c, {s.from.x + (r.x + w / 2 - s.from.x) * e - w / 2, s.from.y + (r.y + h / 2 - s.from.y) * e - h / 2, w, h});
        }
        x += step;
    }
    for (auto& s : slides_) if (!count[std::clamp(game_->colourOf(s.card), 0, 8)] && game_->colourOf(s.card) >= 0) {        // the first of its colour
        const float k = 1 - s.left / 0.45f, e = k * k * (3 - 2 * k);
        card(game_->colourOf(s.card), {s.from.x + ((left + right) / 2 - s.from.x) * e - w / 2, s.from.y + (y + h / 2 - s.from.y) * e - h / 2, w, h});
    }
    if (screen_ != Table) return;

    // beside the hand: my tickets, and what only some maps have
    int done = 0;
    for (int t : p.tickets) done += game_->completed(me_, t);
    const Rect box{8, 640, 150, 70};
    fill(box, held("mytickets") ? 0xE0404040 : 0xC0181410);
    pic("icon_no", {box.x + 8, box.y + 4, 48, 34});
    pic("icon_ok", {box.x + 88, box.y + 4, 48, 34});
    write(24, std::to_string(p.tickets.size() - done), {box.x + 4, box.y + 36, 56, 32}, 0xFF4848FF, Align::Centre, false, false);
    write(24, std::to_string(done), {box.x + 84, box.y + 36, 56, 32}, 0xFF40E040, Align::Centre, false, false);
    hot("mytickets", box, [this] { play("ButtonClick", 1); showTickets_ = !showTickets_; looked_ = -1; listAt_ = 0; });
    if (game_->map().technologies) button("technos", "button_blue", {w_ - 152, 640, 148, 70}, say("BuyButton"), [this] { showTechnos_ = !showTechnos_; techno_ = -1; options_.clear(); });
    if (game_->map().id == Pa) button("shares", "button_blue", {w_ - 152, 640, 148, 70}, say("StockShareHistogramPanelController_Title"), [this] { showShares_ = !showShares_; options_.clear(); });

    if (drag_ == CardDrag && fingers_[0].moved && canPlay()) {
        const Vec at = fingers_[0].at;
        const int route = within(place_, at) ? nearRoute(at) : -1;
        chosenRoute_ = options_.empty() ? route : chosenRoute_;
        for (int i = std::min(count[std::clamp(dragColour_, 0, 8)], 4) - 1; i >= 0; --i) card(dragColour_, {at.x - w / 2 + 5 * i, at.y - h - 20 - 5 * i, w, h}, 0xE8FFFFFF);
    } else if (options_.empty() && !held("map")) chosenRoute_ = -1;
}

// Which cards to pay with.
void Front::options() {
    const int n = (int)options_.size();
    const bool pieces = !options_[0].note.empty();
    float width = 0;
    for (auto& o : options_) width = std::max(width, pieces ? 120.f : 74 + 34.f * (o.cards.size() - 1));
    width += 24;
    const int columns = std::max(1, std::min(n, (int)((w_ - 80) / (width + 10))));
    const int rows = (n + columns - 1) / columns;
    const float h = 66, total = 58 + rows * (h + 8) + 8, w = std::max(420.f, columns * (width + 10) + 10);
    const Rect box{w_ / 2 - w / 2, 632 - total, w, total};
    fill({box.x - 3, box.y - 3, box.w + 6, box.h + 6}, 0xFF4A9AC8);
    fill(box, 0xF0181C28);
    hot("options", box, [] {});
    write(22, optionsTitle_, {box.x + 14, box.y + 6, box.w - 80, 46}, kGold, Align::Left);
    write(30, "\xC3\x97", {box.right() - 54, box.y + 4, 46, 46}, kWhite);
    hot("close", {box.right() - 60, box.y, 60, 54}, [this] { play("ButtonClick", 1); options_.clear(); chosenRoute_ = chosenCity_ = -1; });
    for (int i = 0; i < n; ++i) {
        const Rect r{box.x + (box.w - columns * (width + 10) + 10) / 2 + (i % columns) * (width + 10), box.y + 58 + (i / columns) * (h + 8), width, h};
        const std::string id = "option:" + std::to_string(i);
        fill(r, held(id) ? 0xFF2E7A2A : 0xFF3A3428);
        if (pieces) pic(options_[i].note, {r.x + 22, r.y + 14, r.w - 44, 36});
        for (int k = 0; k < (int)options_[i].cards.size(); ++k) card(game_->colourOf(options_[i].cards[k]), {r.x + 12 + 34.f * k, r.y + 9, 74, 48});
        hot(id, r, options_[i].take);
    }
}

void Front::tunnel() {
    const bool deciding = canPlay() && mine().must == Must::Dig;
    const auto& cards = deciding ? game_->tunnelCards() : dug_;
    if (deciding) shade(0.5f);
    sheet(say("TunnelDialog_Title"), 330, 760);
    const int extra = deciding ? game_->digCount() : dugExtra_;
    for (int i = 0; i < (int)cards.size(); ++i) card(game_->colourOf(cards[i]), {w_ / 2 - 215 + 145.f * i, 222, 137, 89});
    write(34, "+" + std::to_string(extra), {w_ / 2 - 100, 312, 200, 40}, extra ? 0xFF2020C0 : 0xFF208020);
    if (!deciding) return;
    write(22, say("TunnelDialog_Message"), {w_ / 2 - 280, 350, 560, 34}, kBrown);
    const Offer plain = game_->cardsForTunnel(me_, false), locos = game_->cardsForTunnel(me_, true);
    auto pay = [this](const Offer& o) { Event e; e.type = DigTunnel; e.cards = o.cards; send(e); dugFor_ = 0; };
    float x = w_ / 2 - 330;
    const bool two = plain.answer == Fine && locos.answer == Fine && [&] {
        int a = 0, b = 0;
        for (int c : plain.cards) a += game_->colourOf(c) == Loco;
        for (int c : locos.cards) b += game_->colourOf(c) == Loco;
        return a != b;
    }();
    if (!two) x += 110;
    auto offer = [&](const char* id, const Offer& o) {
        for (int k = 0; k < (int)o.cards.size(); ++k) card(game_->colourOf(o.cards[k]), {x + 105 - (74 + 34.f * (o.cards.size() - 1)) / 2 + 34 * k, 386, 74, 48});
        button(id, "button_green", {x, 440, 210, 92}, say("MessageBox_Yes"), [pay, o] { pay(o); }, o.answer == Fine);
        x += 225;
    };
    offer("pay", plain.answer == Fine ? plain : locos);
    if (two) offer("paylocos", locos);
    button("giveup", "button_red", {x, 440, 210, 92}, say("MessageBox_No"), [this] { Event e; e.type = DigTunnel; send(e); dugFor_ = 0; });
}

void Front::shares() {
    const bool buying = canPlay() && mine().must == Must::BuyShare;
    const auto offered = buying ? game_->railroads(game_->buyingFor()) : std::vector<int>();
    const bool dummy = buying && game_->buyingForDummy();
    if (!buying) shade(0.6f, [this] { showShares_ = false; });
    const float bw = 760, x = w_ / 2 - bw / 2;
    fill({x - 3, 97, bw + 6, 516}, 0xFF4A9AC8);
    fill({x, 100, bw, 510}, 0xF0181C28);
    hot("sharesbox", {x, 100, bw, 510}, [this, buying] { if (!buying) showShares_ = false; });
    write(24, buying ? say(dummy ? "StatusMessage_BuyStockShares_ForDummyPlayer" : "StatusMessage_BuyStockShares") : say("StockShareHistogramPanelController_Title"),
          {x + 20, 106, bw - 40, 48}, kGold);
    for (int i = 0; i < 9; ++i) {
        const Rect r{x + 14 + 247.f * (i % 3), 160 + 148.f * (i / 3), 238, 140};
        const std::string id = "share:" + std::to_string(i);
        const int left = game_->sharesLeft(i);
        const bool on = buying && contains(offered, i) && left > 0;
        fill(r, held(id) ? 0xFF2E7A2A : on ? 0xFF4A5A38 : 0xFF2A2820);
        centred("railroad_" + std::to_string(i), {r.x + 58, r.y + 60}, 88, !buying || on ? kWhite : 0xFF606060);
        write(18, left ? std::to_string(left) : say("SoldOutShareLabel"), {r.x + 6, r.y + 106, 104, 30}, left ? kWhite : 0xFF6060FF);
        float y = r.y + 8;
        for (int p = 0; p < game_->players(); ++p) {
            fill({r.x + 116, y + 4, 16, 16}, kInk[std::clamp(who_[p].colour, 0, 4)]);
            write(18, std::to_string(game_->player(p).shares[i].size()), {r.x + 138, y, 40, 24}, kWhite, Align::Left, false, false);
            y += 25;
        }
        if (on) hot(id, r, [this, i, dummy] { Event e; e.type = BuyShare; e.railroad = i; e.dummy = dummy; send(e); });
    }
}

void Front::technologies() {
    shade(0.6f, [this] { showTechnos_ = false; });
    const bool advanced = game_->map().id == Ua;
    std::vector<int> all;
    for (int t : kTechnoOrder) if (advanced || (t != DieselPower && t != RiskyContracts && t != EqualisingBeam && t != WaterTenders)) all.push_back(t);
    const float cw = 230, x = w_ / 2 - cw * 2 - 5;
    hot("technobox", {x - 10, 40, cw * 4 + 20, 640}, [this] { if (techno_ >= 0) techno_ = -1; else showTechnos_ = false; });
    for (int i = 0; i < (int)all.size(); ++i) {
        const int t = all[i], left = game_->technosLeft(t);
        const Rect r{x + cw * (i % 4), 44 + 158.f * (i / 4), 218, 140};
        const std::string id = "techno:" + std::to_string(t), name = kTechnos[t];
        const bool own = me_ >= 0 && game_->has(me_, t);
        std::string low;
        for (char c : name) low += (char)tolower((unsigned char)c);
        pic("ticket_techno-" + low, r, left || own ? kWhite : 0xFF606060);
        if (own) pic("taken", {r.x - 3, r.y - 3, r.w + 6, r.h + 6});
        for (int p = 0, k = 0; p < game_->players(); ++p) if (game_->has(p, t)) fill({r.x + 8 + 20.f * k++, r.bottom() - 18, 16, 14}, kInk[std::clamp(who_[p].colour, 0, 4)]);
        hot(id, r, [this, t] { play("ButtonClick", 1); techno_ = t; });
    }
    if (techno_ < 0) return;
    shade(0.5f, [this] { techno_ = -1; });
    sheet(say(kTechnos[techno_]), 340, 760);
    std::string low;
    for (const char* c = kTechnos[techno_]; *c; ++c) low += (char)tolower((unsigned char)*c);
    pic("ticket_techno-" + low, {w_ / 2 - 320, 232, 218, 140});
    write(20, say(std::string("TechnologyDescription_") + kTechnos[techno_]), {w_ / 2 - 85, 228, 405, 146}, kBrown, Align::Left);
    const int price = technoPrice(techno_);
    write(20, price == 1 ? say("TechnologyCost_Singular") : say("TechnologyCost_Plural", std::to_string(price)), {w_ / 2 - 320, 378, 218, 40}, kBrown);
    const Offer o = me_ >= 0 ? game_->cardsForTechnology(me_, techno_) : Offer{};
    const bool can = canPlay() && (o.answer == Fine || o.answer == FineWithExtra);
    for (int k = 0; can && k < (int)o.cards.size(); ++k) card(game_->colourOf(o.cards[k]), {w_ / 2 - 80 + std::min(34.f, 300.f / o.cards.size()) * k, 380, 74, 48});
    button("buy", "button_green", {w_ / 2 - 225, 442, 210, 92}, say("BuyButton"), [this, o] {
        Event e;
        e.type = PickTechnology;
        e.technology = techno_;
        e.cards = o.cards;
        send(e);
        techno_ = -1;
    }, can);
    button("technoback", "button_red", {w_ / 2 + 15, 442, 210, 92}, say("Return"), [this] { techno_ = -1; });
    if (!can) {
        const char* why = o.answer == TechnoOwned ? "CannotClaimTechnology_AlreadyPickTechnology" : o.answer == TechnoTwice ? "CannotClaimTechnology_AlreadyOwnTechnology"
            : o.answer == TechnoGone ? "CannotClaimTechnology_NoMoreTechnology" : !canPlay() ? "CannotClaimTechnology_NotYourTurn" : "CannotClaimTechnology_NotEnoughCards";
        write(18, say(why), {w_ / 2 - 80, 376, 390, 62}, 0xFF2020A0, Align::Left);
    }
}

// While the others play: my own things on a wooden table.
void Front::waiting() {
    background("wood");
    pic("wallet", {w_ - 727, 60, 900, 694});
    pic("gears", {0, 0, 508, 187});
    flipped("gears", {w_ - 508, 0, 508, 187});
    if (me_ < 0) return;
    const Player& p = mine();
    const std::string c = colourName(link_.colour);
    centred("ring_floor", {123, 134}, 176);
    face(who_[me_], {123, 134}, 162);
    centred("ring_human", {117, 133}, 258);
    pic("ribbon_" + c, {w_ - 452, 62, 301, 164});
    write(60, std::to_string(p.score), {w_ - 436, 75, 250, 125}, kWhite, Align::Centre, true, false);
    pic("watch", {w_ - 232, -1, 218, 299});
    pic("train_" + c, {w_ - 206, 83, 138, 83});
    write(36, std::to_string(p.trains), {w_ - 168, 165, 90, 54}, 0xFF181818, Align::Centre, false, false);

    const int now = game_->current();
    std::string status = !game_->started() ? say("LocalGameParticipantsDialog_ResumingGame") : now >= 0 ? who_[now].name : "";
    if (!game_->started()) status = say("LookAtTheTV_Message");
    pic("banner", {w_ / 2 - 390, 22, 560, 50});
    if (now >= 0 && now < (int)who_.size()) {
        face(who_[now], {w_ / 2 - 350, 46}, 52);
        write(24, status, {w_ / 2 - 310, 24, 440, 44}, kWhite, Align::Centre, false, false);
    } else write(24, status, {w_ / 2 - 360, 24, 500, 44}, kWhite, Align::Centre, false, false);

    // tickets in rows, as large as they can be
    const int n = (int)p.tickets.size();
    const float shape = ticketShape(), aw = w_ - 200, ah = 330, top = 236;
    if (n) {
        int columns = 1;
        float w = 0;
        for (int k = 1; k <= n; ++k) {
            const int rows = (n + k - 1) / k;
            const float size = std::min({(aw - 12 * (k - 1)) / k, (ah - 12 * (rows - 1)) / rows / shape, shape > 1 ? 190.f : 280.f});
            if (size > w) { w = size; columns = k; }
        }
        const float h = w * shape;
        const int rows = (n + columns - 1) / columns;
        for (int i = 0; i < n; ++i) {
            const int row = i / columns, inRow = std::min(columns, n - row * columns);
            const Rect r{w_ / 2 + ((i % columns) - inRow / 2.f) * (w + 12) + 6, top + (ah - rows * (h + 12) + 12) / 2 + row * (h + 12), w, h};
            fill({r.x + 4, r.y + 5, r.w, r.h}, 0x60000000);
            ticket(p.tickets[i], r);
            if (game_->completed(me_, p.tickets[i])) { if (shape < 1) pic("ticket_done", {r.x - 4, r.y - 4, r.w + 8, r.h + 8}); else centred("icon_ok", {r.right() - 20, r.y + 18}, 50); }
        }
    }
    const Screen was = screen_;
    screen_ = Waiting;                              // a hand to look at, not to play from
    hand(622, 40, w_ - 200);
    screen_ = was;
    button("look", "button_blue", {w_ - 180, 628, 170, 76}, say("ViewMap"), [this] { showMap_ = true; });
    button("back", "back", {4, 646, 64, 64}, "", [this] { back(); });
}

void Front::end() {
    background("wood");
    pic("gears", {0, 0, 508, 187});
    flipped("gears", {w_ - 508, 0, 508, 187});
    if (!game_) return;
    if (!scored_ && endFor_ < 90) {                 // the PS4 counts the points on the television first
        sheet(say("AsyncGame_GameOver_Title"), 340, 700);
        write(28, say("LookAtTheTV_Message"), {w_ / 2 - 260, 260, 520, 120}, kBrown);
        button("skip", "button_green", {w_ / 2 - 105, 430, 210, 92}, say("MessageBox_OK"), [this] { scored_ = true; endFor_ = 0; });
        return;
    }
    if (scored_ && endFor_ < 0.1f) { play("victoryJingle", 1); endFor_ = 0.2f; }
    write(34, say("AsyncGame_GameOver_Title"), {w_ / 2 - 280, 14, 560, 54}, kGold, Align::Centre, true);
    const auto& results = game_->results();
    std::vector<int> order;
    for (int i = 0; i < (int)results.size(); ++i) order.push_back(i);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return results[a].rank < results[b].rank; });
    const float x = w_ / 2 - 560;
    for (int k = 0; k < (int)order.size(); ++k) {
        const int i = order[k];
        const Who& w = who_[i];
        const std::string c = colourName(w.colour);
        const Rect r{x, 84 + 86.f * k, 1120, 78};
        fill(r, i == me_ ? 0xD0304028 : 0xB0181410);
        fill({r.x, r.y, 8, r.h}, kInk[std::clamp(w.colour, 0, 4)]);
        centred("place_" + std::to_string(std::clamp(results[i].rank, 1, 5)), {r.x + 48, r.y + 39}, 46);
        face(w, {r.x + 112, r.y + 39}, 62);
        write(24, w.name, {r.x + 156, r.y, 230, r.h}, kWhite, Align::Left, true, false);
        // what the points were for
        float bx = r.x + 400;
        int routes = 0, tickets = 0, other = 0;
        for (auto& b : game_->bonuses()) if (b.player == i) (b.kind == Bonus::Routes ? routes : b.kind == Bonus::Tickets ? tickets : other) += b.score;
        auto part = [&](const std::string& icon, float iw, int score) {
            centred(icon, {bx + 30, r.y + 39}, iw);
            write(24, (score > 0 ? "+" : "") + std::to_string(score), {bx + 62, r.y, 80, r.h}, score < 0 ? 0xFF6060FF : kWhite, Align::Left, true, false);
            bx += 148;
        };
        part("train_" + c, 56, routes);
        part("icon_ticket", 44, tickets);
        if (other) part("halo", 50, other);
        write(38, std::to_string(results[i].score), {r.right() - 130, r.y, 116, r.h}, kGold, Align::Right, true, false);
    }
    if (me_ >= 0) {
        const Player& p = mine();
        const float shape = ticketShape(), h = shape > 1 ? 120 : 92, w = h / shape;
        const int n = (int)p.tickets.size();
        const float step = n > 1 ? std::min(w + 8, (w_ - 460 - w) / (n - 1)) : 0;
        for (int i = 0; i < n; ++i) {
            const Rect r{w_ / 2 - 80 - (step * (n - 1) + w) / 2 + step * i, 706 - h, w, h};
            const bool done = game_->completed(me_, p.tickets[i]);
            ticket(p.tickets[i], r, done ? kWhite : 0xFFB0B0B0);
            centred(done ? "icon_ok" : "icon_no", {r.right() - 16, r.y + 14}, 34);
        }
    }
    button("leaveend", "button_green", {w_ - 224, 618, 210, 92}, say("DoneButtonTitle"), [this] { game_.reset(); screen_ = link_.mySeat() ? Lobby : Servers; });
}

void Front::drawToast() {
    if (toastFor_ <= 0 || toast_.empty() || (screen_ == Table && dugFor_ > 0 && !toastBad_)) return;
    const float a = std::min(1.f, toastFor_ * 2);
    const Vec m = painter_.measure(font, 26, toast_, 640);
    const Rect r{w_ / 2 - m.x / 2 - 26, 330 - m.y / 2 - 16, m.x + 52, m.y + 32};
    fill({r.x - 3, r.y - 3, r.w + 6, r.h + 6}, faded(toastBad_ ? 0xFF3030C8 : 0xFF4A9AC8, a));
    fill(r, faded(0xF0181C28, a));
    painter_.text(font, 26, toast_, view_, {r.x + 26, r.y + 16, m.x + 2, m.y + 30}, faded(kWhite, a), Align::Centre);
}

void Front::sheet(const std::string& title, float y, float width) {
    centred("dialog", {w_ / 2, y}, width);
    const float h = width * 0.62f;
    write(28, title, {w_ / 2 - width * 0.38f, y - h * 0.42f, width * 0.76f, h * 0.16f}, kGold, Align::Centre, true);
}

void Front::drawDialog() {
    if (dialog_.title.empty()) return;
    shade(0.6f);
    sheet(dialog_.title, 330, 760);
    write(25, dialog_.text, {w_ / 2 - 320, 226, 640, 190}, kBrown);
    const int n = (int)dialog_.buttons.size();
    const float bw = n > 3 ? 118 : 210, bh = n > 3 ? 62 : 92, step = bw + 12;
    for (int i = 0; i < n; ++i) {
        const Rect r{w_ / 2 + (i - n / 2.f) * step + 6, 470 - bh / 2, bw, bh};
        button("answer:" + std::to_string(i), i + 1 == n && n > 1 ? "button_red" : "button_green", r, dialog_.buttons[i].first, [this, i] {
            const auto what = dialog_.buttons[i].second;
            dialog_ = {};
            if (what) what();
        });
    }
}

} // namespace ttr
