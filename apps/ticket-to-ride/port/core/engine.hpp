// The rules. Every device in a game keeps its own copy of the whole game: all start from the same seed and apply the
// same events in the same order, so hands, decks and scores never travel over the network. Everything here, down to
// the order of cards in the decks, has to agree with the original.
#pragma once
#include "../../../knowledge-is-power/port/core/json.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace ttr {

enum Colour { Red, Green, Blue, White, Black, Orange, Purple, Yellow, Loco, Wild, TrackBed, NoColour = -1 };

enum MapId { As, Ch, Eu, In, Us, U1, U2, U3, Nc, Pa, E1, E2, E3, Uk, De, Ua, Fr, Ow, Mu, MapCount };
extern const char* const kMapNames[MapCount];

enum Techno { BoilerLagging, Booster, DoubleHeading, IrelandFrance, MechanicalStoker, Propellers, RightOfWay, Scotland, SteamBoiler,
              SteamTurbine, Wales, Thermocompressor, WaterTenders, RiskyContracts, EqualisingBeam, DieselPower, TechnoCount };
extern const int kTechnoOrder[TechnoCount];
int technoPrice(int techno);                                // in locomotives

struct City { std::string name; int x = 0, y = 0; bool country = false; std::string land; };
struct Train { int x = 0, y = 0, turn = 0; };
struct Route {
    int a = 0, b = 0, length = 0, colour = Wild, ferry = 0;
    bool tunnel = false;
    std::vector<int> mountains;                             // which of its trains are lost
    std::vector<int> parallel, forbidden;
    std::vector<Train> trains;
};
struct Ticket { int from = 0; std::vector<std::pair<int, int>> to; bool isLong = false; };     // city, score; best first
struct TrackPiece { int length = 0, colour = 0; };

struct Map {
    int id = Us, width = 0, height = 0;
    std::vector<City> cities;
    std::vector<Route> routes;
    std::vector<Ticket> tickets;
    std::vector<TrackPiece> pieces;
    std::vector<int> cards;                                 // colour of every train card
    int stations = 0, trains = 45, startShort = 0, startLong = 0, startMin = 0, keepMin = 1, offered = 3, startCards = 4, startLocos = 0, locosTooMany = 3;
    int doubleRoutes = 3, maxPlayers = 5;
    int longest = 0, explorer = 0, globeTrotter = 0;        // bonuses
    bool mandala = false, longDeck = false, recycle = true, recycleStart = true, locoAnywhere = true, technologies = false;
    bool load(const kip::Json& j, int id);
    int score(int length) const;
};

enum EventType { ClaimRoute = 1, ClaimStation, AskForTickets, PickVisible, PickDeck, ReturnTickets = 7, DigTunnel = 14, ChooseFirstTickets,
                 BuyShare, AskForFirstTickets, PickTechnology, RemoveTechnologies, PutTrackPiece, PassTrackPiece };
struct Event {
    int type = 0, player = 0;                               // from 0
    int route = -1, city = -1, slot = -1, railroad = -1, technology = -1, piece = -1, nbrShort = 0, nbrLong = 0;
    bool dummy = false;
    std::vector<int> cards, tickets;
};

enum class Must { Nothing = -1, ChooseFirstTickets, Play, SecondCard, ThirdCard, SecondRoute, ReturnTickets, Dig, BuyShare,
                  AskForFirstTickets, RemoveTechnologies, PutTrackPiece, PassTrackPiece };

// Why a move is not possible; numbers of the original.
enum Answer { Fine = 0, FineWithExtra = 1, Impossible = 2, NotYourTurn = 3, NotInHand = 4, NoTrains = 5, DoubleClosed = 6, WrongMoment = 7,
              WrongColour = 9, LocoNotAllowed = 8, NotEnoughCards = 11, NoStations = 12, RouteTaken = 13, OwnParallel = 14, StationTaken = 15, NoTickets = 16,
              TooManyLong = 17, NeedsWales = 18, NeedsIreland = 19, NeedsScotland = 20, NeedsStoker = 21, NeedsBoiler = 22, NeedsPropellers = 23,
              TechnoOwned = 24, TechnoTwice = 25, TechnoGone = 26, NoTrackPiece = 27, CrossesPiece = 28, CrossesRoute = 29 };
struct Offer { int answer = Impossible; std::vector<int> cards; };

struct Player {
    std::vector<int> hand, tickets, choice, firstChoice;    // choice: tickets to choose from
    std::vector<int> routes, stations;
    std::vector<int> shares[9];
    uint32_t technologies = 0;
    int trains = 0, stationsLeft = 0, score = 0;
    Must must = Must::Nothing;
    bool pickedTechno = false, claimedTwice = false, chosen = false, blind = false;
};

struct Bonus { enum Kind { Routes, Tickets, Longest, Explorer, GlobeTrotter, Mandala, Stations, Shares, DoubleHeading, Risky, Beam } kind; int player, score; };
struct Result { int score = 0, rank = 0, completed = 0; };

class Game {
public:
    Game(std::shared_ptr<const Map> map, int players, int first, uint32_t seed);
    bool apply(const Event& e);                             // false: does not belong here, nothing has changed

    const Map& map() const { return *map_; }
    int players() const { return (int)players_.size(); }
    const Player& player(int i) const { return players_[i]; }
    int current() const { return current_; }                // -1 before the first turn and after the last one
    int firstPlayer() const { return first_; }
    bool started() const { return started_; }
    bool finished() const { return finished_; }
    int lastPlayer() const { return last_; }                // who takes the last turn; -1 until somebody is short of trains
    int turn() const { return turn_; }
    int visible(int slot) const { return visible_[slot]; }  // a card, or -1
    int deckSize() const { return (int)deck_.size(); }
    int ticketsLeft() const { return (int)(short_.size() + long_.size()); }
    int shortLeft() const { return (int)short_.size(); }
    int longLeft() const { return (int)long_.size(); }
    int colourOf(int card) const { return card < 0 ? int(NoColour) : map_->cards[card]; }
    int routeOwner(int route) const { return owner_[route]; }
    int stationOwner(int city) const { return station_[city]; }
    int pieceOn(int route) const { return pieceOn_[route]; }
    const std::vector<int>& pieces() const { return pieces_; }              // still available
    int technosLeft(int t) const { return technos_[t]; }
    int sharesLeft(int railroad) const;
    bool has(int player, int techno) const { return players_[player].technologies >> techno & 1; }
    std::vector<int> railroads(int route) const;
    bool buyingForDummy() const { return dummyShare_; }     // two players: also one for a player who does not exist
    int buyingFor() const { return shareRoute_; }           // route whose shares are offered
    bool completed(int player, int ticket) const;
    int ticketScore(int player, int ticket) const;          // what it counts now

    // tunnel in progress
    const std::vector<int>& tunnelCards() const { return tunnel_; }
    int digCount() const { return digCount_; }
    int digColour() const { return digColour_; }
    int digRoute() const { return digRoute_; }

    // questions of the screens; `colour` is that of the card that was dragged, or NoColour
    Offer cardsForRoute(int player, int route, int colour) const;
    Offer cardsForStation(int player, int city, int colour) const;
    Offer cardsForTunnel(int player, bool locos) const;
    Offer cardsForTechnology(int player, int techno) const;
    int canPickVisible(int player, int slot) const;
    int canPickDeck(int player) const;
    int canAskForTickets(int player) const;
    int canChoose(int player, const std::vector<int>& kept) const;
    int canPutPiece(int player, int route, int piece) const;
    int pieceFor(int route, int colour = NoColour) const;   // first available one, or -1
    // What the current player's device sends without being asked; false when a decision is needed.
    bool automatic(Event& e) const;

    const std::vector<Bonus>& bonuses() const { return bonuses_; }          // after the end
    const std::vector<Result>& results() const { return results_; }

    uint32_t randomState() const { return random_; }        // for the tests
    const std::vector<int>& deck() const { return deck_; }
    const std::vector<int>& discard() const { return discard_; }

private:
    struct Drop { int colour = NoColour, locos = 0, coloured = 0, others = 0; int total() const { return locos + coloured + others; } };
    struct Histogram { int n[9] = {}; int best() const; };
    uint32_t random(uint32_t n);
    void secondDeck();
    void prepare(int n);
    int draw();
    void discardCards(const std::vector<int>& cards);
    void refill(int tries);
    void start();
    void offerTickets(int player, int nbrShort, int nbrLong);
    void returnTickets(const std::vector<int>& tickets);
    void finishClaim(int player, int route, const std::vector<int>& cards);
    void noSecondCard(int player);
    void afterCards(int player);
    void endTurn();
    void nextPlayer();
    void finish();
    int routeProblem(int player, int route) const;
    int neededTechno(int player, const Route& r) const;
    Drop pay(const Drop& d, const Route& r, int colour, bool booster, bool diesel) const;
    Drop potential(const Drop& d, const Route& r, int colour, bool diesel) const;
    std::vector<int> select(const std::vector<int>& hand, const Drop& d) const;
    Histogram count(const std::vector<int>& cards) const;
    bool pieceFits() const;
    std::vector<int> reach(const std::vector<int>& routes, int from) const;
    int valueOf(const Ticket& t, const std::vector<int>& routes) const;
    int longestPath(const std::vector<int>& routes) const;
    bool take(Player& p, const std::vector<int>& cards);

    std::shared_ptr<const Map> map_;
    std::vector<Player> players_;
    uint32_t random_ = 1, seed_ = 0;
    int first_ = 0, current_ = -1, last_ = -1, turn_ = 0;
    bool started_ = false, finished_ = false;
    std::vector<int> deck_, discard_, short_, long_, firstOffers_;
    int visible_[5] = {-1, -1, -1, -1, -1};
    std::vector<int> owner_, station_, pieceOn_, pieces_;
    int technos_[TechnoCount] = {}, sharesTaken_[9] = {}, shareRoute_ = -1;
    std::vector<std::pair<int, int>> dummyShares_;
    std::vector<int> tunnel_, digPaid_;
    bool dummyShare_ = false;
    int digCount_ = 0, digColour_ = NoColour, digRoute_ = -1;
    std::vector<Bonus> bonuses_;
    std::vector<Result> results_;
};

} // namespace ttr
