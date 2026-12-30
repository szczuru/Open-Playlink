#include "engine.hpp"

#include <algorithm>
#include <functional>
#include <set>

namespace ttr {

const int kTechnoOrder[TechnoCount] = {IrelandFrance, Scotland, Wales, MechanicalStoker, BoilerLagging, Booster, Propellers, SteamBoiler,
    SteamTurbine, DoubleHeading, RightOfWay, Thermocompressor, EqualisingBeam, RiskyContracts, WaterTenders, DieselPower};

namespace {

// The order in which the original goes through the colours: it decides which cards are picked and which colour wins a draw.
const int kOrder[9] = {Black, White, Blue, Green, Orange, Purple, Red, Yellow, Loco};
const int kShares[9] = {2, 3, 4, 5, 6, 7, 8, 10, 15};
const std::vector<int> kShareScores[9] = {{7, 4}, {8, 5}, {9, 5}, {10, 6, 3}, {12, 7, 3}, {14, 9, 5}, {16, 10, 5, 1}, {20, 14, 9, 5, 2}, {30, 21, 14, 9, 6}};
const int kTechnoStock[TechnoCount] = {4, 4, 4, 4, 4, 4, 1, 4, 4, 4, 4, 1, 2, 1, 1, 1};
const uint32_t kSingleUse = 1u << RightOfWay | 1u << Thermocompressor;

bool contains(const std::vector<int>& v, int x) { return std::find(v.begin(), v.end(), x) != v.end(); }

} // namespace

int technoPrice(int t) {
    static const int price[TechnoCount] = {2, 2, 4, 1, 1, 2, 4, 1, 2, 2, 1, 1, 2, 2, 2, 3};
    return price[t];
}

// ---- chance: minstd, and the way Boost makes a number below n of it

uint32_t Game::random(uint32_t n) {
    if (n < 2) return 0;
    const uint32_t span = 2147483645u, range = n - 1;
    uint32_t bucket = span / n;
    if (span % n == range) bucket++;
    for (;;) {
        random_ = (uint32_t)((uint64_t)random_ * 48271u % 2147483647u);
        uint32_t r = (random_ - 1) / bucket;
        if (r <= range) return r;
    }
}

// Two technologies can only be had until the train cards have run out for the first time.
void Game::secondDeck() { technos_[RiskyContracts] = technos_[EqualisingBeam] = 0; }

// Before `n` cards are taken the discarded ones go under the deck, unless more than `n` are left in it.
void Game::prepare(int n) {
    if ((int)deck_.size() > n) return;
    secondDeck();
    deck_.insert(deck_.end(), discard_.begin(), discard_.end());
    discard_.clear();
}

int Game::draw() {
    if (deck_.empty()) return -1;
    uint32_t i = random((uint32_t)deck_.size());
    int card = deck_[i];
    deck_.erase(deck_.begin() + i);
    return card;
}

void Game::discardCards(const std::vector<int>& cards) {
    for (int c : cards) if (c >= 0) discard_.push_back(c);
    if (!deck_.empty()) return;
    secondDeck();
    deck_.swap(discard_);
    for (int& c : visible_) if (c < 0) c = draw();              // places that had stayed empty
}

// Too many locomotives on the table: all five are replaced.
void Game::refill(int tries) {
    for (int t = 0; t < tries; t++) {
        int locos = 0;
        for (int c : visible_) locos += c >= 0 && colourOf(c) == Loco;
        if (locos < map_->locosTooMany) return;
        for (int c : visible_) if (c >= 0) discard_.push_back(c);
        prepare(5);
        for (int& c : visible_) c = draw();
    }
}

Game::Game(std::shared_ptr<const Map> map, int players, int first, uint32_t seed)
    : map_(std::move(map)), players_(players), first_(first) {
    seed_ = seed;
    random_ = seed % 2147483647u;
    if (!random_) random_ = 1;
    const Map& m = *map_;
    owner_.assign(m.routes.size(), -1);
    station_.assign(m.cities.size(), -1);
    pieceOn_.assign(m.routes.size(), -1);
    for (size_t i = 0; i < m.pieces.size(); i++) pieces_.push_back((int)i);
    std::copy(kTechnoStock, kTechnoStock + TechnoCount, technos_);
    for (size_t i = 0; i < m.cards.size(); i++) deck_.push_back((int)i);
    auto shuffled = [&](bool isLong) {
        std::vector<int> all, out;
        for (size_t i = 0; i < m.tickets.size(); i++) if (m.tickets[i].isLong == isLong) all.push_back((int)i);
        while (!all.empty()) { uint32_t i = random((uint32_t)all.size()); out.push_back(all[i]); all.erase(all.begin() + i); }
        return out;
    };
    short_ = shuffled(false);
    long_ = shuffled(true);
    for (Player& p : players_) { p.trains = m.trains; p.stationsLeft = m.stations; }
    start();
}

void Game::start() {
    const Map& m = *map_;
    for (int& c : visible_) c = draw();
    refill(3);
    for (Player& p : players_) {
        for (int k = 0; k < m.startLocos; k++)
            for (size_t i = 0; i < deck_.size(); i++)
                if (colourOf(deck_[i]) == Loco) { p.hand.push_back(deck_[i]); deck_.erase(deck_.begin() + i); break; }
        for (int k = 0; k < m.startCards; k++) p.hand.push_back(draw());
    }
    for (int i = 0; i < (int)players_.size(); i++) {
        if (m.id == De) { players_[i].must = Must::AskForFirstTickets; continue; }
        offerTickets(i, m.startShort, m.startLong);
        players_[i].must = Must::ChooseFirstTickets;
    }
}

void Game::offerTickets(int player, int nbrShort, int nbrLong) {
    auto take = [&](std::vector<int>& deck, int n) {
        for (; n > 0 && !deck.empty(); n--) { players_[player].choice.push_back(deck.front()); deck.erase(deck.begin()); }
    };
    take(short_, nbrShort);
    take(long_, nbrLong);
}

void Game::returnTickets(const std::vector<int>& tickets) {
    if (!map_->recycle) return;
    for (int t : tickets) (map_->tickets[t].isLong ? long_ : short_).push_back(t);
}

// ---- cards that pay for something

Game::Histogram Game::count(const std::vector<int>& cards) const {
    Histogram h;
    for (int c : cards) if (c >= 0) h.n[map_->cards[c]]++;
    return h;
}

int Game::Histogram::best() const {
    int best = Black, most = 0;
    for (int c : kOrder) if (c != Loco && n[c] >= most) { most = n[c]; best = c; }
    return best;
}

std::vector<int> Game::select(const std::vector<int>& hand, const Drop& d) const {
    Histogram left = count(hand);
    int want[9] = {};
    want[Loco] += d.locos; left.n[Loco] -= d.locos;
    if (d.colour >= 0) { want[d.colour] += d.coloured; left.n[d.colour] -= d.coloured; }
    int others = d.others;
    for (int c : kOrder) {                                  // locomotives are last
        int n = std::min(others, std::max(0, left.n[c]));
        want[c] += n; others -= n;
    }
    std::vector<int> out;
    for (int c : kOrder)
        for (int card : hand) if (want[c] > 0 && colourOf(card) == c) { out.push_back(card); want[c]--; }
    return out;
}

static int extraForLoco(const Map& m, const Route& r) { return m.id == Nc ? (r.ferry > 0 ? 3 : 0) : m.technologies ? 4 : 0; }
static int extraForColour(const Map& m, const Route& r) { return m.id == Nc ? (r.length == 9 ? 4 : 0) : m.technologies ? 4 : 0; }
static bool locoAllowed(const Map& m, const Route& r) { return m.locoAnywhere || r.tunnel || r.ferry > 0; }

Game::Drop Game::pay(const Drop& d, const Route& r, int colour, bool booster, bool diesel) const {
    const bool loco = locoAllowed(*map_, r);
    int forLoco = booster ? 3 : extraForLoco(*map_, r), forColour = booster ? 3 : extraForColour(*map_, r);
    Drop out; out.colour = d.colour;
    if (colour == Loco && r.tunnel && r.length <= d.locos) { out.locos = r.length; return out; }
    int need = r.length - r.ferry - (diesel && r.length > 1 && r.ferry < r.length ? 1 : 0);
    int locos = d.locos, others = d.others;
    out.coloured = std::max(0, std::min(d.coloured, need));
    int spare = d.coloured - out.coloured, got = out.coloured;
    if (loco && locos && got < need) { out.locos = std::min(locos, need - got); locos -= out.locos; got += out.locos; }
    int ferry = 0;
    if (forColour && got < need) {
        others += spare + locos;
        int n = std::min(others / forColour, need - got);
        out.others = n * forColour; others -= out.others; got += n;
        spare = locos = 0;
    } else if (r.ferry && locos) { ferry = std::min(r.ferry, locos); out.locos += ferry; }
    if (forLoco) {
        int n = std::min(others / forLoco, std::max(0, r.ferry - ferry));
        out.others += n * forLoco; others -= n * forLoco; ferry += n;
        if (ferry < r.ferry) {
            n = std::min((others + spare) / forLoco, r.ferry - ferry);
            out.others += n * forLoco; ferry += n;
        }
    }
    if (ferry < r.ferry || got < need) return {d.colour};
    if (out.coloured && r.colour != Wild && r.colour != TrackBed && r.colour != d.colour) return {d.colour};
    if (colour == Loco && loco && out.coloured && !out.locos) { out.locos++; out.coloured--; }
    return out;
}

// The best that can be shown when there are not enough cards.
Game::Drop Game::potential(const Drop& d, const Route& r, int colour, bool diesel) const {
    const bool loco = locoAllowed(*map_, r);
    int need = r.length - r.ferry - (diesel && r.length > 1 && r.ferry < r.length ? 1 : 0), locos = d.locos;
    Drop out; out.colour = d.colour;
    out.coloured = std::max(0, std::min(d.coloured, need));
    if (loco && locos && out.coloured < need) { out.locos = std::min(locos, need - out.coloured); locos -= out.locos; }
    if (r.ferry && locos) out.locos += std::min(r.ferry, locos);
    if (colour == Loco && loco && out.coloured && !out.locos) { out.locos = 1; out.coloured--; }
    return out;
}

int Game::neededTechno(int player, const Route& r) const {
    if (!map_->technologies || r.length > 9) return Fine;
    if (r.length == 3 && !has(player, MechanicalStoker)) return NeedsStoker;
    if (r.length > 3 && r.length < 7 && !has(player, SteamBoiler)) return NeedsBoiler;
    if (r.ferry && !has(player, Propellers)) return NeedsPropellers;
    const City &a = map_->cities[r.a], &b = map_->cities[r.b];
    auto in = [&](const char* land) { return a.land == land || b.land == land; };
    if (in("Wales") && !has(player, Wales)) return NeedsWales;
    if (in("Scotland") && !has(player, Scotland)) return NeedsScotland;
    if ((in("Ireland") || a.country || b.country) && !has(player, IrelandFrance)) return NeedsIreland;
    return Fine;
}

int Game::routeProblem(int player, int route) const {
    const Player& p = players_[player];
    const Route& r = map_->routes[route];
    if (p.must != Must::Play && p.must != Must::SecondRoute) return Fine;
    if (owner_[route] == player || (owner_[route] >= 0 && !has(player, RightOfWay))) return RouteTaken;
    for (int o : r.parallel) {
        if (owner_[o] == player) return OwnParallel;
        if (owner_[o] >= 0 && (int)players_.size() <= map_->doubleRoutes) return DoubleClosed;
    }
    for (int o : r.forbidden) {
        if (owner_[o] >= 0) return CrossesRoute;
        if (pieceOn_[o] >= 0) return CrossesPiece;
    }
    return Fine;
}

Offer Game::cardsForRoute(int player, int route, int colour) const {
    Offer out;
    const Player& p = players_[player];
    const Route& r = map_->routes[route];
    if ((out.answer = routeProblem(player, route)) != Fine) return out;
    Histogram h = count(p.hand);
    if (colour < 0 || !h.n[colour]) { out.answer = WrongColour; return out; }
    if (colour != Loco && r.ferry == r.length && !extraForLoco(*map_, r)) { out.answer = Impossible; return out; }
    int base = r.colour;
    if (base == TrackBed) {
        if (pieceOn_[route] < 0) { out.answer = NoTrackPiece; return out; }
        base = map_->pieces[pieceOn_[route]].colour;
    }
    if (base == Wild) base = colour != Loco ? colour : NoColour;
    if (r.colour != Wild && colour != Loco && base != Wild && base != colour && !extraForColour(*map_, r) && !extraForLoco(*map_, r)) {
        out.answer = WrongColour; return out;
    }
    if (base == NoColour) base = h.best();
    const bool booster = has(player, Booster), diesel = has(player, DieselPower);
    int all = 0;
    for (int c = 0; c < 8; c++) all += h.n[c];
    Drop hand;
    if (colour == Loco) { hand.colour = Red; hand.locos = h.n[Loco]; hand.others = all; }
    if (colour != Loco || hand.locos < r.length - (diesel && r.length > 1 && r.ferry < r.length ? 1 : 0)) {
        hand.colour = base; hand.locos = h.n[Loco]; hand.coloured = h.n[base]; hand.others = all - h.n[base];
    }
    Drop d = pay(hand, r, colour, booster, diesel);
    if (!d.total() && r.colour == Wild && colour != Loco && map_->technologies) {
        const int other = h.best();                             // another colour may do
        Drop hand2 = hand;
        hand2.colour = other; hand2.coloured = h.n[other]; hand2.others = all - h.n[other];
        d = pay(hand2, r, colour, booster, diesel);
        if (d.total() || potential(hand2, r, colour, diesel).total() > potential(hand, r, colour, diesel).total()) { base = other; hand = hand2; }
    }
    if (!d.total()) {
        out.answer = NotEnoughCards;
        out.cards = select(p.hand, potential(hand, r, colour, diesel));
        return out;
    }
    std::vector<int> cards = select(p.hand, d);
    out.answer = p.must == Must::Nothing ? NotYourTurn : p.must != Must::Play && p.must != Must::SecondRoute ? WrongMoment : Fine;
    if (out.answer != Fine) return out;
    out.answer = p.trains < r.length + (int)r.mountains.size() ? int(NoTrains) : neededTechno(player, r);
    if (out.answer != Fine) return out;
    out.cards = cards;
    bool mixed = d.others > 0 || (colour == Loco ? !d.locos && r.colour == Wild && (map_->id == Nc || map_->technologies) : base != colour);
    if (mixed) out.answer = FineWithExtra;
    return out;
}

Offer Game::cardsForStation(int player, int city, int colour) const {
    Offer out;
    const Player& p = players_[player];
    if (!p.stationsLeft || colour < 0) { out.answer = NoStations; return out; }
    if (station_[city] >= 0) { out.answer = StationTaken; return out; }
    int need = map_->stations - p.stationsLeft + 1;
    Histogram h = count(p.hand);
    int first = std::min(h.n[colour], need), other = 0, otherColour = Loco;
    if (first < need) {
        if (colour == Loco) otherColour = h.best();
        other = std::min(h.n[otherColour], need - first);
    }
    std::vector<int> cards;
    for (int c : p.hand) {
        if (colourOf(c) == colour) { if (first) { first--; cards.push_back(c); } }
        else if (other && colourOf(c) == otherColour) { other--; cards.push_back(c); }
    }
    if ((int)cards.size() != need) out.answer = Impossible;
    else if (p.must == Must::Nothing) out.answer = NotYourTurn;
    else if (p.must != Must::Play) out.answer = WrongMoment;
    else if (current_ != player) out.answer = NotYourTurn;
    else { out.answer = Fine; out.cards = cards; }
    return out;
}

Offer Game::cardsForTunnel(int player, bool locos) const {
    Offer out;
    const Player& p = players_[player];
    if (p.must != Must::Dig) { out.answer = p.must == Must::Nothing ? NotYourTurn : WrongMoment; return out; }
    std::vector<int> left;
    for (int c : p.hand) if (!contains(digPaid_, c)) left.push_back(c);
    Histogram h = count(left);
    Drop d; d.colour = digColour_;
    int coloured = digColour_ == Loco ? 0 : h.n[digColour_];
    d.locos = std::min(h.n[Loco], locos ? digCount_ : std::max(0, digCount_ - coloured));
    d.coloured = std::min(coloured, digCount_ - d.locos);
    if (d.colour == Loco) d.colour = NoColour;
    out.cards = select(left, d);
    out.answer = (int)out.cards.size() == digCount_ ? Fine : Impossible;
    if (out.answer != Fine) out.cards.clear();
    return out;
}

Offer Game::cardsForTechnology(int player, int techno) const {
    Offer out;
    const Player& p = players_[player];
    Histogram h = count(p.hand);
    int price = technoPrice(techno), each = has(player, Booster) ? 3 : 4, all = 0;
    for (int c = 0; c < 8; c++) all += h.n[c];
    Drop d; d.colour = Red;
    if (h.n[Loco] >= price) d.locos = price;
    else if (h.n[Loco] + all / each >= price) { d.locos = h.n[Loco]; d.others = (price - d.locos) * each; }
    if (!d.total()) { out.answer = NotEnoughCards; return out; }
    if (has(player, techno)) out.answer = TechnoTwice;
    else if (p.pickedTechno) out.answer = TechnoOwned;
    else if (!technos_[techno]) out.answer = TechnoGone;
    else if (p.must != Must::Play) out.answer = NotYourTurn;
    else { out.answer = d.others ? FineWithExtra : Fine; out.cards = select(p.hand, d); }
    return out;
}

int Game::canPickVisible(int player, int slot) const {
    const Player& p = players_[player];
    if (p.must == Must::Nothing) return NotYourTurn;
    if (p.must == Must::Play || visible_[slot] < 0) return Fine;
    if (p.must == Must::ThirdCard) return WrongMoment;
    if (p.must != Must::SecondCard) return WrongMoment;
    return map_->locoAnywhere && colourOf(visible_[slot]) == Loco ? int(LocoNotAllowed) : int(Fine);
}

int Game::canPickDeck(int player) const {
    const Player& p = players_[player];
    if (p.must == Must::Nothing) return NotYourTurn;
    if (p.must != Must::Play && p.must != Must::SecondCard && p.must != Must::ThirdCard) return WrongMoment;
    return Fine;
}

int Game::canAskForTickets(int player) const {
    const Player& p = players_[player];
    if (p.must == Must::Nothing) return NotYourTurn;
    if (p.must != Must::Play) return WrongMoment;
    return !short_.empty() || (map_->id == De && !long_.empty()) ? Fine : NoTickets;
}

int Game::canChoose(int player, const std::vector<int>& kept) const {
    const Player& p = players_[player];
    if (p.choice.empty() || (p.must != Must::ChooseFirstTickets && p.must != Must::ReturnTickets)) return WrongMoment;
    int longs = 0;
    for (int t : kept) { if (!contains(p.choice, t)) return Impossible; longs += map_->tickets[t].isLong; }
    if (p.must == Must::ChooseFirstTickets && map_->id == E2 && longs > 1) return TooManyLong;
    int least = p.must == Must::ChooseFirstTickets ? map_->startMin : map_->keepMin;
    return (int)kept.size() < std::min(least, (int)p.choice.size()) ? NoTickets : Fine;
}

// ---- track pieces of the French map

int Game::pieceFor(int route, int colour) const {
    for (int i : pieces_)
        if (map_->pieces[i].length == map_->routes[route].length && (colour < 0 || map_->pieces[i].colour == colour)) return i;
    return -1;
}

int Game::canPutPiece(int player, int route, int piece) const {
    const Player& p = players_[player];
    const Route& r = map_->routes[route];
    if (p.must == Must::Nothing) return NotYourTurn;
    if (p.must != Must::PutTrackPiece) return WrongMoment;
    if (r.colour != TrackBed) return 31;
    if (owner_[route] >= 0) return RouteTaken;
    if (piece < 0) return 32;
    if (map_->pieces[piece].length != r.length) return Impossible;
    if (pieceOn_[route] >= 0) return 30;
    for (int o : r.parallel)
        if ((owner_[o] >= 0 || pieceOn_[o] >= 0) && (int)players_.size() <= map_->doubleRoutes) return DoubleClosed;
    for (int o : r.forbidden) {
        if (pieceOn_[o] >= 0) return CrossesPiece;
        if (owner_[o] >= 0) return CrossesRoute;
    }
    return contains(pieces_, piece) ? Fine : 32;
}

bool Game::pieceFits() const {
    for (size_t i = 0; i < map_->routes.size(); i++) {
        const Route& r = map_->routes[i];
        if (r.colour != TrackBed || owner_[i] >= 0 || pieceOn_[i] >= 0 || pieceFor((int)i) < 0) continue;
        bool open = true;
        for (int o : r.parallel) if ((owner_[o] >= 0 || pieceOn_[o] >= 0) && (int)players_.size() <= map_->doubleRoutes) open = false;
        for (int o : r.forbidden) if (owner_[o] >= 0 || pieceOn_[o] >= 0) open = false;
        if (open) return true;
    }
    return false;
}

int Game::sharesLeft(int railroad) const { return kShares[railroad] - sharesTaken_[railroad]; }

// ---- events

bool Game::take(Player& p, const std::vector<int>& cards) {
    std::vector<int> hand = p.hand;
    for (int c : cards) {
        auto i = std::find(hand.begin(), hand.end(), c);
        if (i == hand.end()) return false;
        hand.erase(i);
    }
    p.hand = hand;
    return true;
}

bool Game::automatic(Event& e) const {
    if (current_ < 0) return false;
    Must m = players_[current_].must;
    e = {};
    e.player = current_;
    if (m == Must::RemoveTechnologies) e.type = RemoveTechnologies;
    else if (m == Must::PassTrackPiece) e.type = PassTrackPiece;
    else return false;
    return true;
}

bool Game::apply(const Event& e) {
    if (e.player < 0 || e.player >= (int)players_.size() || finished_) return false;
    Player& p = players_[e.player];
    const Map& m = *map_;
    const bool turn = current_ == e.player;

    switch (e.type) {
    case AskForFirstTickets:
        if (p.must != Must::AskForFirstTickets || e.nbrShort + e.nbrLong != 4 || e.nbrShort < 0 || e.nbrLong < 0) return false;
        // Everybody takes from his own four of each kind, so the order in which the players answer does not matter.
        for (int i = 0; i < e.nbrShort; i++) p.choice.push_back(short_[e.player * 4 + i]);
        for (int i = 0; i < e.nbrLong; i++) p.choice.push_back(long_[e.player * 4 + i]);
        p.must = Must::ChooseFirstTickets;
        return true;

    case ChooseFirstTickets: {
        // Here `tickets` are the ones that stay; later in the game they are the ones that go back.
        if (p.must != Must::ChooseFirstTickets || p.chosen) return false;
        for (int t : e.tickets) if (!contains(p.choice, t)) return false;
        p.tickets = e.tickets;
        if (m.id != De && m.recycleStart)
            for (int t : p.choice) if (!contains(e.tickets, t)) returnTickets({t});
        p.chosen = true;
        p.must = Must::Nothing;
        if (m.id == De) { firstOffers_.insert(firstOffers_.end(), p.choice.begin(), p.choice.end()); p.firstChoice = p.choice; }
        p.choice.clear();
        for (const Player& o : players_) if (!o.chosen) return true;
        for (int t : firstOffers_) {
            auto& deck = m.tickets[t].isLong ? long_ : short_;
            deck.erase(std::find(deck.begin(), deck.end(), t));
        }
        if (m.id == De)
            for (const Player& o : players_) for (int t : o.firstChoice) if (!contains(o.tickets, t)) returnTickets({t});
        started_ = true;
        turn_ = 1;
        current_ = first_;
        players_[current_].must = Must::Play;
        return true;
    }

    case AskForTickets: {
        if (!turn || canAskForTickets(e.player) != Fine) return false;
        offerTickets(e.player, e.nbrShort, e.nbrLong);
        p.must = Must::ReturnTickets;
        return true;
    }

    case ReturnTickets:
        if (!turn || p.must != Must::ReturnTickets) return false;
        for (int t : e.tickets) if (!contains(p.choice, t)) return false;
        for (int t : p.choice) if (!contains(e.tickets, t)) p.tickets.push_back(t);
        p.choice.clear();
        returnTickets(e.tickets);
        endTurn();
        return true;

    case PickVisible: {
        if (!turn || e.slot < 0 || e.slot > 4 || canPickVisible(e.player, e.slot) != Fine) return false;
        const int card = visible_[e.slot];
        const bool whole = p.must == Must::Play && m.locoAnywhere && colourOf(card) == Loco;
        if (card >= 0) p.hand.push_back(card);
        prepare(1);
        visible_[e.slot] = draw();
        refill(3);
        p.blind = false;
        if (whole || p.must != Must::Play) afterCards(e.player);
        else { p.must = Must::SecondCard; noSecondCard(e.player); }
        return true;
    }

    case PickDeck: {
        if (!turn || canPickDeck(e.player) != Fine) return false;
        prepare(1);
        if (int card = draw(); card >= 0) p.hand.push_back(card);
        if (p.must == Must::Play) { p.must = Must::SecondCard; p.blind = true; noSecondCard(e.player); }
        else afterCards(e.player);
        return true;
    }

    case ClaimRoute: {
        if (!turn || e.route < 0 || e.route >= (int)m.routes.size() || (p.must != Must::Play && p.must != Must::SecondRoute)
            || routeProblem(e.player, e.route) != Fine) return false;
        for (int c : e.cards) if (!contains(p.hand, c)) return false;
        const Route& r = m.routes[e.route];
        if (r.tunnel) {
            tunnel_.clear();
            prepare(3);
            for (int i = 0; i < 3; i++) { int c = draw(); if (c >= 0) tunnel_.push_back(c); }
            discardCards(tunnel_);
            digColour_ = Loco;
            for (int c : e.cards) if (colourOf(c) != Loco) { digColour_ = colourOf(c); break; }
            digCount_ = 0;
            for (int c : tunnel_) digCount_ += colourOf(c) == Loco || colourOf(c) == digColour_;
            if (digCount_) {
                digRoute_ = e.route; digPaid_ = e.cards;
                p.must = Must::Dig;
                return true;
            }
        }
        finishClaim(e.player, e.route, e.cards);
        return true;
    }

    case DigTunnel: {
        if (!turn || p.must != Must::Dig) return false;
        int route = digRoute_;
        std::vector<int> cards = digPaid_;
        digRoute_ = -1; digPaid_.clear();
        if (e.cards.empty()) { endTurn(); return true; }
        cards.insert(cards.end(), e.cards.begin(), e.cards.end());
        finishClaim(e.player, route, cards);
        return true;
    }

    case ClaimStation:
        if (!turn || p.must != Must::Play || e.city < 0 || e.city >= (int)m.cities.size() || station_[e.city] >= 0 || !p.stationsLeft || !take(p, e.cards))
            return false;
        station_[e.city] = e.player;
        p.stations.push_back(e.city);
        p.stationsLeft--;
        discardCards(e.cards);
        endTurn();
        return true;

    case BuyShare: {
        if (!turn || p.must != Must::BuyShare || e.railroad < 0 || e.railroad > 8 || e.dummy != dummyShare_) return false;
        if (sharesLeft(e.railroad)) {
            int number = ++sharesTaken_[e.railroad];
            if (e.dummy) dummyShares_.push_back({e.railroad, number});
            else p.shares[e.railroad].push_back(number);
        }
        // Two players: one more share goes to a player who does not exist.
        if (players_.size() == 2 && !e.dummy) { dummyShare_ = true; return true; }
        endTurn();
        return true;
    }

    case PickTechnology:
        if (!turn || p.must != Must::Play || e.technology < 0 || e.technology >= TechnoCount || !technos_[e.technology] || !take(p, e.cards)) return false;
        technos_[e.technology]--;
        p.technologies |= 1u << e.technology;
        p.pickedTechno = true;
        discardCards(e.cards);
        return true;

    case RemoveTechnologies:
        // Also how a player gives up what such a technology would still allow.
        if (!turn || (p.must != Must::RemoveTechnologies && p.must != Must::SecondRoute && !(p.must == Must::Play && p.technologies & kSingleUse))) return false;
        for (int t : {int(RightOfWay), int(Thermocompressor)}) if (has(e.player, t)) technos_[t]++;
        p.technologies &= ~kSingleUse;
        nextPlayer();
        return true;

    case PutTrackPiece:
        if (!turn || e.route < 0 || e.route >= (int)m.routes.size() || canPutPiece(e.player, e.route, e.piece) != Fine) return false;
        pieceOn_[e.route] = e.piece;
        pieces_.erase(std::find(pieces_.begin(), pieces_.end(), e.piece));
        endTurn();
        return true;

    case PassTrackPiece:
        if (!turn || (p.must != Must::PassTrackPiece && p.must != Must::PutTrackPiece)) return false;
        endTurn();
        return true;
    }
    return false;
}

// The turn is over when nothing is left that could be the second card.
void Game::noSecondCard(int player) {
    if (!deck_.empty() || !discard_.empty()) return;
    for (int i = 0; i < 5; i++) if (visible_[i] >= 0 && canPickVisible(player, i) == Fine) return;
    afterCards(player);
}

void Game::afterCards(int player) {
    Player& p = players_[player];
    if (has(player, WaterTenders) && p.blind && p.must == Must::SecondCard) { p.must = Must::ThirdCard; return; }
    if (map_->id == Fr) { p.must = pieceFits() ? Must::PutTrackPiece : Must::PassTrackPiece; return; }
    endTurn();
}

void Game::finishClaim(int player, int route, const std::vector<int>& cards) {
    Player& p = players_[player];
    const Route& r = map_->routes[route];
    take(p, cards);
    discardCards(cards);
    owner_[route] = player;                                     // with the right of way it may have been somebody else's
    p.routes.push_back(route);
    p.trains -= r.length + (int)r.mountains.size();
    p.score += map_->score(r.length) + 2 * (int)r.mountains.size();
    if (has(player, BoilerLagging)) p.score += 1;
    if (r.ferry && has(player, SteamTurbine)) p.score += 2;
    if (pieceOn_[route] >= 0) { pieces_.push_back(pieceOn_[route]); pieceOn_[route] = -1; }
    if (map_->id == Pa) {
        bool any = false;
        for (int s : railroads(route)) any = any || sharesLeft(s) > 0;
        if (any) { shareRoute_ = route; dummyShare_ = false; p.must = Must::BuyShare; return; }
    }
    if (has(player, Thermocompressor) && !p.claimedTwice) { p.claimedTwice = true; p.must = Must::SecondRoute; return; }
    endTurn();
}

void Game::endTurn() {
    if (map_->technologies) players_[current_].must = Must::RemoveTechnologies;
    else nextPlayer();
}

void Game::nextPlayer() {
    Player& p = players_[current_];
    p.must = Must::Nothing;
    p.pickedTechno = p.claimedTwice = false;
    if (last_ == current_) { finish(); return; }
    if (last_ < 0 && p.trains < 3) last_ = current_;
    current_ = (current_ + 1) % (int)players_.size();
    if (current_ == first_) turn_++;
    players_[current_].must = Must::Play;
}

// ---- tickets and the final count

// Cities that can be reached; a country is an end, not a way through.
std::vector<int> Game::reach(const std::vector<int>& routes, int from) const {
    std::vector<int> found{from};
    for (size_t i = 0; i < found.size(); i++) {
        if (i && map_->cities[found[i]].country) continue;
        for (int r : routes) {
            const Route& q = map_->routes[r];
            int other = q.a == found[i] ? q.b : q.b == found[i] ? q.a : -1;
            if (other >= 0 && !contains(found, other)) found.push_back(other);
        }
    }
    return found;
}

int Game::valueOf(const Ticket& t, const std::vector<int>& routes) const {
    std::vector<int> cities = reach(routes, t.from);
    int best = -1, worst = 1 << 20;
    for (auto& d : t.to) {
        if (contains(cities, d.first)) best = std::max(best, d.second);
        worst = std::min(worst, d.second);
    }
    return best >= 0 ? best : -worst;
}

bool Game::completed(int player, int ticket) const { return valueOf(map_->tickets[ticket], players_[player].routes) >= 0; }
int Game::ticketScore(int player, int ticket) const { return valueOf(map_->tickets[ticket], players_[player].routes); }

int Game::longestPath(const std::vector<int>& routes) const {
    std::vector<bool> used(routes.size());
    std::vector<std::vector<std::pair<int, int>>> at(map_->cities.size());
    for (size_t i = 0; i < routes.size(); i++) {
        const Route& r = map_->routes[routes[i]];
        at[r.a].emplace_back((int)i, r.b); at[r.b].emplace_back((int)i, r.a);
    }
    int best = 0;
    std::function<void(int, int)> walk = [&](int city, int length) {
        best = std::max(best, length);
        if (length && map_->cities[city].country) return;       // a country is an end here too
        for (auto& e : at[city]) if (!used[e.first]) {
            used[e.first] = true;
            walk(e.second, length + map_->routes[routes[e.first]].length);
            used[e.first] = false;
        }
    };
    for (size_t c = 0; c < at.size(); c++) if (!at[c].empty()) walk((int)c, 0);
    return best;
}

void Game::finish() {
    finished_ = true;
    current_ = -1;
    const Map& m = *map_;
    const int n = (int)players_.size();
    results_.assign(n, {});
    std::vector<int> longest(n), explored(n);
    auto add = [&](Bonus::Kind k, int player, int score) { bonuses_.push_back({k, player, score}); results_[player].score += score; };
    for (int i = 0; i < n; i++) {
        const Player& p = players_[i];
        add(Bonus::Routes, i, p.score);
        std::vector<int> routes = p.routes;
        if (!p.stations.empty()) {
            // Each station borrows one route of somebody else; the best choice counts.
            std::vector<int> best = routes;
            int bestScore = -(1 << 20);
            std::function<void(size_t)> borrow = [&](size_t s) {
                if (s == p.stations.size()) {
                    int score = 0;
                    for (int t : p.tickets) score += valueOf(m.tickets[t], routes);
                    if (score > bestScore) { bestScore = score; best = routes; }
                    return;
                }
                bool any = false;
                for (size_t r = 0; r < m.routes.size(); r++) {
                    if (owner_[r] < 0 || owner_[r] == i || contains(routes, (int)r)) continue;
                    if (m.routes[r].a != p.stations[s] && m.routes[r].b != p.stations[s]) continue;
                    any = true;
                    routes.push_back((int)r);
                    borrow(s + 1);
                    routes.pop_back();
                }
                if (!any) borrow(s + 1);
            };
            borrow(0);
            routes = best;
        }
        int value = 0, heads = 0, loops = 0;
        for (int t : p.tickets) {
            int v = valueOf(m.tickets[t], routes);
            value += v;
            if (v >= 0) { results_[i].completed++; heads += v > 0 ? 2 : 0; }
        }
        add(Bonus::Tickets, i, value);
        if (has(i, DoubleHeading) && heads) add(Bonus::DoubleHeading, i, heads);
        if (m.stations) add(Bonus::Stations, i, 4 * p.stationsLeft);
        if (m.mandala) {
            // Two ways without a common route between the ends of a ticket.
            for (int t : p.tickets) {
                const Ticket& ticket = m.tickets[t];
                std::vector<int> left = p.routes, capacity;
                std::vector<int> flow(p.routes.size());
                int ways = 0;
                for (; ways < 2; ways++) {
                    std::vector<int> from(m.cities.size(), -2), queue{ticket.from};
                    from[ticket.from] = -1;
                    for (size_t q = 0; q < queue.size(); q++)
                        for (size_t k = 0; k < left.size(); k++) {
                            const Route& r = m.routes[left[k]];
                            int c = queue[q], other = r.a == c ? r.b : r.b == c ? r.a : -1;
                            if (other < 0 || from[other] != -2 || flow[k] == (r.a == c ? 1 : -1)) continue;
                            from[other] = (int)k; queue.push_back(other);
                        }
                    int c = ticket.to[0].first;
                    if (from[c] == -2) break;
                    while (from[c] >= 0) {
                        const Route& r = m.routes[left[from[c]]];
                        int k = from[c];
                        if (r.b == c) { flow[k]++; c = r.a; } else { flow[k]--; c = r.b; }
                    }
                }
                loops += ways == 2;
            }
            static const int points[] = {0, 5, 10, 20, 30, 40};
            if (loops) add(Bonus::Mandala, i, points[std::min(loops, 5)]);
        }
        if (m.longest || has(i, EqualisingBeam) || m.technologies) longest[i] = longestPath(p.routes);
        if (m.explorer)
            for (int r : p.routes) explored[i] = std::max(explored[i], (int)reach(p.routes, m.routes[r].a).size());
    }
    auto best = [&](Bonus::Kind k, int score, const std::vector<int>& v) {
        int most = *std::max_element(v.begin(), v.end());
        for (int i = 0; i < n; i++) if (v[i] == most) add(k, i, score);
    };
    if (m.longest) best(Bonus::Longest, m.longest, longest);
    if (m.explorer) best(Bonus::Explorer, m.explorer, explored);
    if (m.globeTrotter) {
        std::vector<int> v;
        for (Result& r : results_) v.push_back(r.completed);
        best(Bonus::GlobeTrotter, m.globeTrotter, v);
    }
    for (int i = 0; i < n; i++) {
        if (has(i, RiskyContracts)) {
            bool most = true;
            for (int k = 0; k < n; k++) if (k != i && results_[k].completed >= results_[i].completed) most = false;
            add(Bonus::Risky, i, most ? 20 : -20);
        }
        if (has(i, EqualisingBeam)) {
            bool most = true;
            for (int k = 0; k < n; k++) if (k != i && longest[k] >= longest[i]) most = false;
            add(Bonus::Beam, i, most ? 15 : -15);
        }
    }
    if (m.id == Pa) {
        // Two players: half of the shares of the third one, who does not exist, take part.
        uint32_t chance = seed_;
        for (size_t k = dummyShares_.size(); k > 1; k--) {
            chance = chance * 0x19660du + 0x3c6ef35fu;
            std::swap(dummyShares_[k - 1], dummyShares_[chance % k]);
        }
        dummyShares_.resize((dummyShares_.size() + 1) / 2);
        for (int s = 0; s < 9; s++) {
            std::vector<std::pair<int, std::vector<int>>> order;
            for (int i = 0; i < n; i++) if (!players_[i].shares[s].empty()) order.push_back({i, players_[i].shares[s]});
            std::vector<int> dummy;
            for (auto& d : dummyShares_) if (d.first == s) dummy.push_back(d.second);
            std::sort(dummy.begin(), dummy.end());
            if (!dummy.empty()) order.push_back({-1, dummy});
            std::sort(order.begin(), order.end(), [](auto& a, auto& b) {       // more shares, then the earliest one
                return a.second.size() != b.second.size() ? a.second.size() > b.second.size() : a.second[0] < b.second[0];
            });
            for (size_t k = 0; k < order.size() && k < kShareScores[s].size(); k++)
                if (order[k].first >= 0) add(Bonus::Shares, order[k].first, kShareScores[s][k]);
        }
    }
    auto better = [&](int a, int b) {
        const Result &x = results_[a], &y = results_[b];
        if (x.score != y.score) return x.score > y.score;
        if (x.completed != y.completed) return x.completed > y.completed;
        return longest[a] > longest[b];
    };
    for (int i = 0; i < n; i++) {
        results_[i].rank = 1;
        for (int k = 0; k < n; k++) if (better(k, i)) results_[i].rank++;
    }
}

} // namespace ttr
