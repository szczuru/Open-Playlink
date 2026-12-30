// Plays whole games with a made-up PS4: what the phone sends must fit the rules, and both sides must end with the same points.
//   play                                    the protocol, with a made-up map: needs no files
//   play <data folder> <out> <device>       all screens, with the files made from an APK; device: switch, vita, phone
//   play <data folder> <out> maps <n> <of>  whole games on the maps, a part of them
#include "../core/front.hpp"
#include "../../../../shared/platform/common/raster.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <thread>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../../../knowledge-is-power/port/third_party/stb_image_write.h"
#pragma GCC diagnostic pop

using namespace ttr;

static int checks = 0, failures = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; printf("line %d: %s\n", __LINE__, #x); } } while (0)

static constexpr uint32_t kPs4 = 0xC0A80110, kMe = 0xC0A80122;
static constexpr int kPort = 41234;

struct Net {
    std::deque<std::string> udp;                // to the phone
    std::vector<std::pair<int, std::string>> asked;
    std::string up, down;                       // the connection
    bool reachable = true, open = false, slow = false;
    int connects = 0;
} net;

struct Udp : playlink::IUdp {
    bool open(int) override { return true; }
    void close() override {}
    bool sendTo(uint32_t ip, int port, const uint8_t* d, int n) override { if (ip == kPs4) net.asked.push_back({port, std::string((const char*)d, (size_t)n)}); return true; }
    int receive(uint8_t* b, int room, uint32_t& ip) override {
        if (net.udp.empty()) return 0;
        const std::string s = net.udp.front();
        net.udp.pop_front();
        const int n = std::min(room, (int)s.size());
        std::memcpy(b, s.data(), (size_t)n);
        ip = kPs4;
        return n;
    }
};

struct Tcp : ITcp {
    bool connect(uint32_t ip, int port) override {
        CHECK(ip == kPs4 && port == kPort);
        net.up.clear(); net.down.clear();
        net.open = net.reachable;
        ++net.connects;
        return net.open;
    }
    State state() override { return net.open ? Open : Closed; }
    int send(const uint8_t* d, int n) override { if (net.slow) n = std::min(n, 7); net.up.append((const char*)d, (size_t)n); return n; }
    int receive(uint8_t* d, int n) override {
        n = std::min({n, (int)net.down.size(), net.slow ? 5 : 1 << 30});
        std::memcpy(d, net.down.data(), (size_t)n);
        net.down.erase(0, (size_t)n);
        return n;
    }
    void close() override { net.open = false; }
};
std::unique_ptr<ITcp> playlink::createTcp() { return std::make_unique<Tcp>(); }

static std::string big(uint32_t v) { return {(char)(v >> 24), (char)(v >> 16), (char)(v >> 8), (char)v}; }

// The side of the console, with the rules of the port itself (tested against the original apart from this).
struct Console {
    std::string mapsFolder;
    std::map<int, std::shared_ptr<const Map>> maps;
    int map = Us, first = 0;
    uint32_t seed = 12345;
    std::string uuid, name, owned = "europe;asia";
    int colour = -1, hellos = 0, pings = 0;
    std::vector<Seat> seats;
    std::unique_ptr<Game> game;
    std::vector<Event> events;
    std::string in;
    bool introduced = false, answering = true, cutInPieces = false, resume = false, withdrawn = false, idle = false, keepMoves = false;
    int state = 0, bad = 0, moves = 0;
    double ping = 0, next = 0, pace = 0.05;
    std::map<std::string, std::string> told;

    void frame(uint32_t type, const std::string& b) { net.down += big(type) + big((uint32_t)b.size()) + b; }
    void response(const Writer& w) {
        const std::string& d = w.data();
        if (!cutInPieces || d.size() < 40) { frame(1, d); return; }
        for (size_t i = 0; i < d.size(); i += 33) frame(4, big(9) + big((uint32_t)d.size()) + d.substr(i, 33));
    }
    Writer settings() const {
        Writer w;
        w.number(1, seed).number(2, map).number(3, (int)seats.size()).number(4, first);
        for (auto& s : seats) w.message(5, Writer().number(1, s.colour).number(3, !s.bot.empty()));
        return w;
    }
    std::string record() const {
        Writer w;
        w.message(1, settings());
        std::map<int, Writer> players;
        std::vector<int> order;                                 // refused tickets go back in the order of the choices
        for (auto& e : events) {
            if (e.type == ChooseFirstTickets) { players[e.player].message(2, writeEvent(e)); order.push_back(e.player); }
            else if (e.type == AskForFirstTickets) players[e.player].message(3, writeEvent(e));
            else w.message(2, writeEvent(e));
        }
        for (auto& p : players) if (std::find(order.begin(), order.end(), p.first) == order.end()) order.push_back(p.first);
        for (int p : order) if (players.count(p)) w.message(6, players[p].number(1, p));
        return w.data();
    }
    void lobby() {
        Writer w;
        for (auto& s : seats)
            w.message(1, Writer().bytes(1, s.uuid).bytes(2, s.name).number(3, s.connected).bytes(4, s.bot).number(5, s.index).number(6, s.master).number(7, s.colour));
        response(Writer().message(3, w.number(3, 5)));
        response(Writer().message(8, Writer().message(1, settings())));
    }
    void news(const std::string& k, const std::string& v) { response(Writer().message(7, Writer().bytes(1, "x").message(2, Writer().bytes(1, k).bytes(2, v)))); }

    void announce(bool gone = false) {
        std::string s("\0\0\x84\0\0\0\0\1\0\0\0\3", 12);
        auto label = [](const std::string& t) { return std::string(1, (char)t.size()) + t; };
        const std::string service = label("_t2rdaysofwonder") + label("_tcp") + label("local") + std::string(1, '\0');
        auto rr = [&](const std::string& n, int type, const std::string& data) {
            s += n + std::string({0, (char)type, 0, 1, 0, 0, 0, (char)(gone ? 0 : 60)}) + std::string({(char)(data.size() >> 8), (char)data.size()}) + data;
        };
        const std::string me = label("PS4-932") + std::string("\xC0\x0C", 2);
        rr(service, 12, me);
        rr(me, 33, std::string({0, 0, 0, 0, (char)(kPort >> 8), (char)(kPort & 255)}) + label("host") + std::string(1, '\0'));
        rr(me, 16, label("platform=generic") + label("gameStatus=" + std::to_string(state)) + label("expectedPlayers="));
        rr(label("host") + std::string(1, '\0'), 1, std::string({(char)192, (char)168, 1, 16}));
        net.udp.push_back(s);
    }

    void tick(double now) {
        for (auto& a : net.asked) {
            if (a.first == 987 && answering) net.udp.push_back("HTTP/1.1 200 Ok\nhost-type:PS4\n");
            if (a.first == 12100 && answering) announce();
        }
        net.asked.clear();
        if (!net.open) { introduced = false; in.clear(); return; }
        if (!introduced) { introduced = true; frame(3, Writer().bytes(2, "PS4-932").number(3, 77).bytes(4, "").data()); }
        in += net.up;
        net.up.clear();
        while (in.size() >= 8) {
            auto u32 = [&](size_t at) { return (uint32_t)(uint8_t)in[at] << 24 | (uint32_t)(uint8_t)in[at + 1] << 16 | (uint32_t)(uint8_t)in[at + 2] << 8 | (uint8_t)in[at + 3]; };
            const uint32_t type = u32(0), size = u32(4);
            if (in.size() < 8 + size) break;
            const std::string body = in.substr(8, size);
            in.erase(0, 8 + size);
            if (type == 1) hear(body);
            else if (type == 2) ++pings;
            else CHECK(type == 3);
        }
        if (now >= ping) { ping = now + 3; frame(2, ""); }
        if (game && !idle && now >= next) { next = now + pace; others(); }
    }

    void hear(const std::string& body) {
        for (Reader q(body); q.next();) {
            if (q.field == 1) {
                ++hellos;
                int versions = 0;
                for (Reader h(q.bytes); h.next();) switch (h.field) {
                    case 1: name = h.bytes; break;
                    case 2: uuid = h.bytes; break;
                    case 3: colour = (int)h.number; break;
                    case 4: CHECK(h.number == 1); break;
                    case 5: ++versions; break;
                }
                CHECK(versions == MapCount);
                Seat* mine = nullptr;
                for (auto& s : seats) if (s.uuid == uuid) mine = &s;
                if (!mine) { Seat s; s.uuid = uuid; s.index = 0; s.master = true; seats.insert(seats.begin(), s); mine = &seats[0]; }
                mine->name = name;
                mine->connected = true;
                mine->colour = colour;
                Writer w;
                w.number(1, 0);
                if (game || resume) w.bytes(2, record());
                w.message(3, settings()).number(4, colour).number(5, resume).number(6, 1);
                response(Writer().message(1, w));
                lobby();
                news("ConsoleEntitlements", owned);
            } else if (q.field == 2) {
                std::string data, event;
                int player = -1;
                for (Reader a(q.bytes); a.next();) if (a.field == 1) data = a.bytes;
                for (Reader a(data); a.next();) if (a.field == 2) player = (int)a.number; else if (a.field == 4) event = a.bytes;
                const Event e = readEvent(event);
                CHECK(e.player == player && player == me());
                ++moves;
                if (!keepMoves) play(e);
            } else if (q.field == 3) {
                int seat = -1;
                for (Reader m(q.bytes); m.next();) {
                    if (m.field == 1) { CHECK(m.bytes == uuid); continue; }
                    std::string k, v;
                    for (Reader p(m.bytes); p.next();) (p.field == 1 ? k : v) = p.bytes;
                    told[k] = v;
                    if (k == "PlayerName") mySeat().name = v;
                    if (k == "PlayerColorIndex") mySeat().colour = atoi(v.c_str());
                    if (k == "FirstToPlay") first = v == "true" ? me() : 0;
                    if (k == "MapName") for (int i = 0; i < MapCount; ++i) if (v == std::string(kMapNames[i]) + "Map") map = i;
                    if (k == "WithdrawGame") { withdrawn = true; resume = false; game.reset(); events.clear(); }
                    if (k == "SeatIndex") seat = atoi(v.c_str());
                    if (k == "SeatName") {
                        seats.erase(std::remove_if(seats.begin(), seats.end(), [&](const Seat& s) { return s.index == seat; }), seats.end());
                        if (v != "empty") add(seat, v, v);
                    }
                    if (k == "StartGame") start();
                }
                if (!game) lobby();
            }
        }
    }
    Seat& mySeat() { for (auto& s : seats) if (s.uuid == uuid) return s; return seats[0]; }
    int me() const { for (int i = 0; i < (int)seats.size(); ++i) if (seats[i].uuid == uuid) return i; return -1; }
    void add(int index, const std::string& bot, const std::string& who) {
        Seat s;
        s.index = index;
        s.bot = bot;
        s.name = bot.empty() ? who : bot.substr(0, bot.size() - 1);
        if (bot.empty()) { s.uuid = "id-" + who; s.connected = true; }
        for (int c = 0; c < 5; ++c) if (std::none_of(seats.begin(), seats.end(), [&](const Seat& o) { return o.colour == c; }) && c != colour) { s.colour = c; break; }
        seats.push_back(s);
        std::sort(seats.begin(), seats.end(), [](const Seat& a, const Seat& b) { return a.index < b.index; });
    }
    std::unique_ptr<Game> fresh() {
        auto& m = maps[map];
        if (!m) {
            std::vector<uint8_t> f;
            auto n = std::make_shared<Map>();
            CHECK(playlink::readFile(mapsFolder + kMapNames[map] + ".json", f) && n->load(kip::Json::parse((const char*)f.data(), f.size()), map));
            m = n;
        }
        return std::make_unique<Game>(m, (int)seats.size(), first, seed);
    }
    void start() {
        game = fresh();
        events.clear();
        state = 3;
        response(Writer().message(8, Writer().message(1, settings())));
        response(Writer().message(2, Writer().number(1, 1)));
    }
    void play(const Event& e) {
        if (!game || !game->apply(e)) {
            if (++bad < 5) printf("%s: a move against the rules: type %d, player %d, must %d, route %d\n", kMapNames[map], e.type, e.player, game ? (int)game->player(e.player).must : -9, e.route);
            return;
        }
        events.push_back(e);
        Writer m;
        m.number(1, (int)events.size() - 1).number(2, e.player).number(3, 0).message(4, writeEvent(e));
        response(Writer().message(5, Writer().bytes(1, m.data())));
    }
    // One move of somebody else.
    void others() {
        for (int p = 0; p < game->players(); ++p) {
            Event e;
            if (p == me() || !decide(*game, p, e)) continue;
            play(e);
            return;
        }
    }
    // Any sensible move.
    static bool decide(const Game& g, int p, Event& e) {
        const Player& me = g.player(p);
        e = {};
        e.player = p;
        if (g.finished()) return false;
        if (g.current() == p && g.automatic(e)) { e.player = p; return true; }
        switch (me.must) {
            case Must::Nothing: return false;
            case Must::AskForFirstTickets: e.type = AskForFirstTickets; e.nbrShort = 2; e.nbrLong = 2; return true;
            case Must::ChooseFirstTickets: {
                e.type = ChooseFirstTickets;
                for (int t : me.choice) { if (g.canChoose(p, e.tickets) == Fine) break; e.tickets.push_back(t); }
                return true;
            }
            case Must::ReturnTickets: {
                std::vector<int> kept;
                e.type = ReturnTickets;
                for (int t : me.choice) if (g.canChoose(p, kept) != Fine) kept.push_back(t); else e.tickets.push_back(t);
                return true;
            }
            case Must::Dig: e.type = DigTunnel; e.cards = g.cardsForTunnel(p, false).cards; return true;
            case Must::BuyShare: {
                e.type = BuyShare;
                e.dummy = g.buyingForDummy();
                for (int r : g.railroads(g.buyingFor())) if (g.sharesLeft(r)) { e.railroad = r; return true; }
                e.railroad = 0;
                return true;
            }
            case Must::PutTrackPiece:
                e.type = PutTrackPiece;
                for (int r = rand() % (int)g.map().routes.size(), i = 0; i < (int)g.map().routes.size(); ++i, r = (r + 1) % (int)g.map().routes.size()) {
                    const int piece = g.pieceFor(r);
                    if (piece >= 0 && g.canPutPiece(p, r, piece) == Fine) { e.route = r; e.piece = piece; return true; }
                }
                return false;
            default: break;
        }
        if (g.current() != p) return false;
        if (me.must == Must::Play || me.must == Must::SecondRoute) {
            const int n = (int)g.map().routes.size();
            for (int i = 0, r = rand() % n; i < n; ++i, r = (r + 1) % n) {
                if (g.map().routes[r].length < 3 && me.hand.size() < 16) continue;
                for (int c = 0; c <= Loco; ++c) {
                    const Offer o = g.cardsForRoute(p, r, c);
                    if (o.answer != Fine) continue;
                    e.type = ClaimRoute; e.route = r; e.cards = o.cards;
                    return true;
                }
            }
            if (g.map().technologies && me.must == Must::Play && !me.pickedTechno)
                for (int t : {int(MechanicalStoker), int(SteamBoiler), int(Propellers)}) {
                    const Offer o = g.cardsForTechnology(p, t);
                    if (o.answer != Fine || g.has(p, t)) continue;
                    e.type = PickTechnology; e.technology = t; e.cards = o.cards;
                    return true;
                }
            if (me.must == Must::SecondRoute) { e.type = RemoveTechnologies; return true; }
        }
        for (int s = 0; s < 5; ++s) if (rand() % 3 == 0 && g.visible(s) >= 0 && g.canPickVisible(p, s) == Fine) { e.type = PickVisible; e.slot = s; return true; }
        if (g.canPickDeck(p) == Fine && g.deckSize() + (int)g.discard().size()) { e.type = PickDeck; return true; }
        for (int s = 0; s < 5; ++s) if (g.visible(s) >= 0 && g.canPickVisible(p, s) == Fine) { e.type = PickVisible; e.slot = s; return true; }
        if (g.canAskForTickets(p) == Fine) { e.type = AskForTickets; e.nbrShort = std::min(g.map().id == De ? 4 : g.map().offered, g.shortLeft()); e.nbrLong = g.map().id == De ? std::min(4 - e.nbrShort, g.longLeft()) : 0; return true; }
        for (int r = 0; r < (int)g.map().routes.size(); ++r) for (int c = 0; c <= Loco; ++c) {
            const Offer o = g.cardsForRoute(p, r, c);
            if (o.answer == Fine || o.answer == FineWithExtra) { e.type = ClaimRoute; e.route = r; e.cards = o.cards; return true; }
        }
        for (int t = 0; g.map().technologies && t < TechnoCount; ++t) {
            const Offer o = g.cardsForTechnology(p, t);
            if (o.answer == Fine || o.answer == FineWithExtra) { e.type = PickTechnology; e.technology = t; e.cards = o.cards; return true; }
        }
        return false;
    }
};

static bool alike(const Game& a, const Game& b) {
    if (a.players() != b.players() || a.randomState() != b.randomState() || a.current() != b.current() || a.deck() != b.deck()) return false;
    for (int i = 0; i < a.players(); ++i) {
        const Player &x = a.player(i), &y = b.player(i);
        if (x.hand != y.hand || x.tickets != y.tickets || x.routes != y.routes || x.score != y.score || x.trains != y.trains || x.stations != y.stations) return false;
    }
    return a.finished() == b.finished();
}

// --- without files ----------------------------------------------------------

static std::shared_ptr<const Map> square() {
    // Nine cities in rows of three, a route between any two neighbours. So few trains that three players cannot take every
    // route before somebody runs out: a full board with no cards left would never end.
    std::string s = R"({"global":{"largeboard":{"width":300,"height":300},"trains":8,"cardstart":4,"ticketstart_short":3,"ticketminstart":2,"ticketmin":1,"ticket":3,"lococard":true,"deck":{"quantity":[)";
    for (const char* c : {"red", "green", "blue", "white", "black", "orange", "purple", "yellow", "loco"}) s += std::string("{\"color\":\"") + c + "\",\"quantity\":10},";
    s.back() = ']';
    s += "}},\"city\":[";
    for (int i = 0; i < 9; ++i) s += "{\"name\":\"c" + std::to_string(i) + "\",\"x\":" + std::to_string(50 + 100 * (i % 3)) + ",\"y\":" + std::to_string(50 + 100 * (i / 3)) + "},";
    s.back() = ']';
    s += ",\"route\":[";
    static const char* const colours[] = {"red", "wild", "blue", "green", "wild", "black"};
    for (int i = 0, n = 0; i < 9; ++i) for (int to : {i % 3 < 2 ? i + 1 : -1, i < 6 ? i + 3 : -1}) if (to >= 0) {
        const int length = 1 + n % 3;
        s += "{\"city1\":\"c" + std::to_string(i) + "\",\"city2\":\"c" + std::to_string(to) + "\",\"nbr_train\":" + std::to_string(length) + ",\"color\":\"" + colours[n++ % 6] + "\",\"position\":[]},";
    }
    s.back() = ']';
    s += ",\"ticket\":[";
    for (int i = 0; i < 9; ++i) for (int k = i + 2; k < 9; ++k) s += "{\"city1\":\"c" + std::to_string(i) + "\",\"city2\":\"c" + std::to_string(k) + "\",\"score\":5},";
    s.back() = ']';
    auto m = std::make_shared<Map>();
    CHECK(m->load(kip::Json::parse(s + "}"), Us));
    return m;
}

static void protocol() {
    net = {};
    const auto map = square();
    Console ps4;
    ps4.maps[Us] = map;
    Udp udp;
    Tcp tcp;
    Link link(udp, tcp);
    link.name = "Tomek";
    link.uuid = "me";
    link.colour = SeatRed;
    std::unique_ptr<Game> mine;
    int games = 0, wrong = 0;
    link.onGame = [&](Record&& r) {
        ++games;
        mine = std::make_unique<Game>(map, r.settings.players, r.settings.first, r.settings.seed);
        for (auto& e : r.events) wrong += !mine->apply(e);
    };
    bool sent = false;
    link.onEvent = [&](const Event& e) { wrong += !mine || !mine->apply(e); if (e.player == link.me()) sent = false; };
    double t = 0;
    auto run = [&](double s, bool play = true) {
        for (const double end = t + s; t < end; t += 0.02) {
            ps4.tick(t);
            link.tick(0.02f);
            Event e;
            if (play && mine && !sent && link.givingUpIn() <= 0 && link.state() == Link::Playing && Console::decide(*mine, link.me(), e)) { sent = true; link.play(e); }
        }
    };
    net.slow = ps4.cutInPieces = true;
    link.open(kMe, 0xFFFFFF00, 0);
    run(2);
    CHECK(link.servers().size() == 1 && link.joiningIn() > 0);
    run(4);
    CHECK(link.state() == Link::Lobby && ps4.name == "Tomek" && ps4.colour == SeatRed && ps4.hellos == 1);
    CHECK(link.mySeat() && link.mySeat()->master && link.allowed(Eu) && link.allowed(Us) && !link.allowed(De));
    link.tell({{"SeatIndex", "1"}, {"SeatName", "huntingbotT"}});
    link.tell({{"SeatIndex", "3"}, {"SeatName", "stanbotT"}});
    run(1);
    CHECK(link.players().size() == 3);
    run(5);
    CHECK(ps4.pings > 0);
    link.tell({{"StartGame", "true"}});
    run(1.5);
    CHECK(games == 1 && mine && ps4.game);
    net.slow = false;
    run(6);
    net.open = false;                       // the network goes away and comes back
    net.reachable = false;
    run(3);
    CHECK(link.givingUpIn() > 20 && link.givingUpIn() < 30);
    net.reachable = true;
    sent = false;
    run(3);
    CHECK(link.state() == Link::Playing && link.givingUpIn() <= 0 && ps4.hellos == 2 && games == 2);
    CHECK(mine && ps4.game && alike(*mine, *ps4.game));
    ps4.pace = 0.02;
    for (int i = 0; i < 100 && !ps4.game->finished(); ++i) run(2);
    run(1);
    CHECK(ps4.game->finished() && mine->finished() && alike(*mine, *ps4.game) && !ps4.bad && !wrong);
    if (!mine->finished() || !ps4.game->finished()) return;
    for (int i = 0; i < mine->players(); ++i) CHECK(mine->results()[i].score == ps4.game->results()[i].score);
    // Broken packets must do no harm.
    link.ended();
    ps4.idle = true;
    for (int i = 0; i < 400; ++i) {
        std::string s;
        for (int k = rand() % 60; k > 0; --k) s += (char)(rand() % (k % 3 ? 20 : 256));
        ps4.frame(rand() % 6, s);
        net.udp.push_back(s);
        net.udp.push_back(std::string("\0\0\x84\0\0\1\0\3\0\0\0\0", 12) + s);
        run(0.04, false);
        if (link.state() != Link::Lobby && link.state() != Link::Playing) { link.leave(); if (!link.servers().empty()) link.join(0); run(0.5, false); }
    }
    net.reachable = net.open = false;
    run(40, false);
    CHECK(link.state() == Link::Lost || link.state() == Link::Searching);
}

// --- with the files ---------------------------------------------------------

struct Silent : playlink::Sound {
    std::map<std::string, int> played;
    void play(const std::string& n, float, bool) override { ++played[n]; }
    void stop(const std::string&) override {}
    void stopAll() override {}
};

struct Phone {
    Console ps4;
    playlink::Raster gpu;
    Silent sound;
    playlink::System system;
    std::unique_ptr<playlink::Program> app;
    std::vector<uint32_t> screen;
    std::string out, prefix;
    double t = 0, slowest = 0, all = 0;
    int frames = 0;
    bool watched = true;
    float scale = 1, left = 0, top = 0;

    Phone(const std::string& data, const std::string& o, const std::string& p, int w, int h, bool phone, const char* language = "pl") : out(o), prefix(p) {
        net = {};
        ps4.mapsFolder = data + "map/";
        system.data = data;
        system.saves = o + "/saves-" + p + "/";
        system.width = w;
        system.height = h;
        system.phone = phone;
        system.device = "test";
        system.language = language;
        system.ip = kMe;
        system.mask = 0xFFFFFF00;
        system.pictureMemory = 80u << 20;
        system.random = [](void* to, size_t n) { for (size_t i = 0; i < n; ++i) ((uint8_t*)to)[i] = (uint8_t)rand(); };
        remove((system.saves + "settings.json").c_str());
        screen.resize((size_t)w * h);
        scale = h / 720.f;
        app = playlink::createProgram({system, gpu, sound, [] { return std::make_unique<Udp>(); }});
        for (auto& f : playlink::soundFiles(system)) { std::vector<uint8_t> b; CHECK(playlink::readFile(f.second, b) && b.size() > 100); }
    }
    Front& front() { return frontOf(*app); }
    void step() {
        ps4.tick(t);
        app->update(t);
        const auto from = std::chrono::steady_clock::now();
        app->draw();
        const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count();
        slowest = std::max(slowest, took);
        all += took;
        ++frames;
        if (watched) gpu.finish(screen.data(), system.width, system.height, system.width); else gpu.drop();
        t += 1 / 30.0;
    }
    void run(double s) { for (const double end = t + s; t < end;) step(); }
    void shot(const std::string& name) {
        const bool was = watched;
        watched = true;
        for (int i = 0; i < 400 && (i < 3 || !front().loaded()); ++i) {         // the pictures come from another thread
            std::this_thread::sleep_for(std::chrono::milliseconds(4));
            app->update(t);
            app->draw();
            gpu.drop();
        }
        step();
        gpu.again();
        app->draw();
        gpu.finish(screen.data(), system.width, system.height, system.width);
        watched = was;
        stbi_write_png((out + "/" + prefix + "-" + name + ".png").c_str(), system.width, system.height, 4, screen.data(), system.width * 4);
    }
    void tapAt(playlink::Vec p) {
        const float x = left + p.x * scale, y = top + p.y * scale;
        app->touch(0, true, x, y);
        step();
        app->touch(0, false, x, y);
        step();
        step();
    }
    bool tap(const std::string& id) {
        const auto* z = front().zone(id);
        if (!z) return false;
        tapAt({z->r.x + z->r.w / 2, z->r.y + z->r.h / 2});
        return true;
    }
    void drag(playlink::Vec from, playlink::Vec to, const char* name = nullptr) {
        for (int i = 0; i <= 6; ++i) { app->touch(0, true, left + (from.x + (to.x - from.x) * i / 6) * scale, top + (from.y + (to.y - from.y) * i / 6) * scale); step(); }
        if (name) shot(name);
        app->touch(0, false, left + to.x * scale, top + to.y * scale);
        step();
    }
    void connect() { run(5); }

    // Does by taps what `decide` finds right. False: nothing to do now.
    bool act() {
        const Game* g = front().game();
        const int me = front().me();
        if (!g || me < 0 || g->finished()) return false;
        if (front().dialog()) return tap("answer:0");
        Event e;
        if (!Console::decide(*g, me, e)) return false;
        const Player& p = g->player(me);
        const int before = ps4.moves;
        if (special && (e.type == BuyShare || e.type == DigTunnel)) { special = false; shot("special"); }
        switch (e.type) {
            case AskForFirstTickets: tap("mix:" + std::to_string(e.nbrShort)); break;
            case ChooseFirstTickets: case ReturnTickets: {
                for (int i = 0; i < (int)p.choice.size(); ++i) {
                    const bool listed = std::find(e.tickets.begin(), e.tickets.end(), p.choice[i]) != e.tickets.end();
                    if (listed == (e.type == ChooseFirstTickets)) CHECK(tap("ticket:" + std::to_string(i)));
                }
                CHECK(tap("done"));
                break;
            }
            case PickDeck: CHECK(tap("deck")); break;
            case PickVisible: CHECK(tap("open:" + std::to_string(e.slot))); break;
            case AskForTickets: CHECK(tap("tickets")); tap("answer:0"); break;
            case DigTunnel: if (e.cards.empty()) CHECK(tap("giveup")); else CHECK(tap("pay")); break;
            case BuyShare: CHECK(tap("share:" + std::to_string(e.railroad))); break;
            case PickTechnology: CHECK(tap("technos")); CHECK(tap("techno:" + std::to_string(e.technology))); CHECK(tap("buy")); break;
            case PutTrackPiece: case ClaimRoute:
                tapAt(front().routeAt(e.route));
                if (special && e.type == PutTrackPiece) { special = false; shot("special"); }
                if (!tap("option:0")) {                     // two routes too close: pulling the cards goes the same way, so take a card
                    ++missed;
                    app->touch(0, false, 0, 0);
                    if (e.type == PutTrackPiece) { for (int r = 0; r < (int)g->map().routes.size() && ps4.moves == before; ++r) { tapAt(front().routeAt(r)); tap("option:0"); } }
                    else if (!tap("deck") && front().zone("open:0")) for (int i = 0; i < 5 && ps4.moves == before; ++i) { tap("open:" + std::to_string(i)); step(); }
                } else ++claimed;
                break;
            case RemoveTechnologies: if (tap("pass")) tap("answer:0"); break;
        }
        step();
        return ps4.moves > before;
    }
    int missed = 0, claimed = 0;
    bool special = false;                       // a picture of what only this map has
    // To the end of the game.
    void finish() {
        int stuck = 0;
        for (int i = 0; i < 40000 && !ps4.game->finished(); ++i) {
            const int before = (int)ps4.events.size();
            act();
            step();
            stuck = (int)ps4.events.size() == before ? stuck + 1 : 0;
            if (stuck > 400) { const Game& g = *ps4.game; const int c = std::max(0, g.current()); printf("%s: stuck, player %d must %d, me %d, hand %d, deck %d, tickets %d, trains %d\n", kMapNames[ps4.map], g.current(), (int)g.player(c).must, front().me(), (int)g.player(c).hand.size(), g.deckSize(), g.ticketsLeft(), g.player(c).trains); break; }
        }
        run(0.5);
    }
};

static void maps(const std::string& data, const std::string& out, int part, int of) {
    for (int m = 0; m < MapCount; ++m) {
        if (m == Mu || m % of != part) continue;
        srand((unsigned)m + 1);
        Phone p(data, out, std::string("map-") + kMapNames[m], 960, 544, false);
        p.watched = false;
        p.ps4.map = m;
        p.ps4.seed = 1000u + m;
        p.ps4.pace = 0;
        p.ps4.colour = SeatGreen;
        p.ps4.add(1, "stanbotT", "");
        if (m % 2) p.ps4.add(2, "", "Ola");
        p.connect();
        CHECK(p.app->playing());
        p.ps4.start();
        p.run(1);
        CHECK(p.front().screen() == Front::Table);
        if (m == De) p.shot("mix");
        for (int i = 0; i < 100 && (int)p.ps4.game->turn() < 4; ++i) { p.act(); p.step(); }
        for (int i = 0; i < 200 && !(p.ps4.game->current() == p.front().me()); ++i) p.step();
        p.shot("turn");
        if (m == Uk || m == Ua) { CHECK(p.tap("technos")); p.shot("technos"); CHECK(p.tap("techno:" + std::to_string(MechanicalStoker))); p.shot("techno"); p.tap("technoback"); p.tapAt({20, 690}); CHECK(!p.front().zone("technobox")); }
        if (m == Pa) { CHECK(p.tap("shares")); p.shot("shares"); p.tapAt({640, 690}); CHECK(!p.front().zone("sharesbox")); }
        p.special = m == Pa || m == Fr || m == Eu;
        p.finish();
        const Game *a = p.front().game(), *b = p.ps4.game.get();
        CHECK(a && b->finished() && alike(*a, *b));
        CHECK(!p.ps4.bad);
        printf("%s: %d moves, %d routes claimed, %d taps on the wrong one, points", kMapNames[m], (int)p.ps4.events.size(), p.claimed, p.missed);
        for (auto& r : b->results()) printf(" %d", r.score);
        printf("\n");
        CHECK(p.claimed > 5);
        p.ps4.news("ShowEndOfGame", "true");
        p.run(0.5);
        p.shot("end");
        CHECK(p.tap("leaveend"));
        CHECK(p.front().screen() == Front::Lobby);
    }
}

static void screens(const std::string& data, const std::string& out, const std::string& device) {
    const bool phone = device == "phone", vita = device == "vita";
    Phone p(data, out, device, phone ? 1792 : vita ? 960 : 1280, phone ? 828 : vita ? 544 : 720, phone);
    p.ps4.answering = false;
    p.run(1); p.shot("01-search");
    p.ps4.answering = true;
    p.run(1.5); p.shot("02-found");
    p.run(6);
    CHECK(p.front().screen() == Front::Lobby && p.app->playing());
    p.shot("03-lobby");
    CHECK(p.tap("seat:1") && p.tap("seat:2"));
    p.run(0.3);
    CHECK(p.ps4.seats.size() == 3);
    p.tap("seat:2"); p.run(0.2); p.tap("colour:3"); p.run(0.2); p.tap("flag"); p.run(0.2);
    CHECK(p.ps4.mySeat().colour == SeatBlue && p.ps4.told["FirstToPlay"] == "false");
    p.tap("name");
    playlink::TextRequest r;
    CHECK(p.app->textWanted(r) && !r.address);
    p.app->entered("Tomeczek", true);
    p.run(0.3);
    CHECK(p.ps4.mySeat().name == "Tomeczek");
    p.ps4.add(4, "", "Ola"); p.ps4.lobby(); p.run(0.3); p.shot("04-lobby-full");
    p.tap("seat:4"); p.shot("05-kick"); p.tap("answer:1");
    p.tap("maps"); p.shot("06-maps");
    p.tap("map:de"); p.shot("07-not-owned"); p.run(4);
    CHECK(p.ps4.map == Us);
    p.tap("map:eu"); p.run(0.5);
    CHECK(p.ps4.map == Eu);
    p.shot("08-europe");
    p.tap("maps"); p.tap("map:us"); p.run(0.5);
    CHECK(p.tap("play"));
    p.ps4.pace = 0.3;
    p.run(0.7); p.shot("09-first-tickets");
    p.tap("ticket:0"); p.shot("10-ticket-chosen");
    p.tap("ticket:1"); p.shot("11-two");
    CHECK(p.tap("done"));
    p.run(2); p.shot("12-turn");
    CHECK(p.tap("open:1") || p.tap("open:0"));
    p.step(); p.step(); p.step(); p.shot("13-card-flies");
    p.tap("deck"); p.ps4.idle = true; p.run(0.8); p.shot("14-waiting");
    CHECK(p.tap("look")); p.shot("15-map-meanwhile"); CHECK(p.tap("watch"));
    p.ps4.idle = false;
    for (int i = 0; i < 900 && p.claimed < 4; ++i) { p.act(); p.step(); }
    CHECK(p.claimed == 4);
    for (int i = 0; i < 300 && p.ps4.game->current() != p.front().me(); ++i) p.step();
    p.run(3.5);
    const Game& g = *p.front().game();
    for (int route = 0, seen = 0; route < (int)g.map().routes.size() && !seen; ++route)
        for (int c = 0; c < 8; ++c) if (g.cardsForRoute(p.front().me(), route, c).answer == Fine) {
            p.tapAt(p.front().routeAt(route)); p.shot("16-options"); p.app->button(playlink::Button::Back, true);
            const auto* z = p.front().zone("hand:" + std::to_string(c));
            const int before = p.ps4.moves;
            if (z) p.drag({z->r.x + 30, z->r.y + 40}, p.front().routeAt(route), "17-drag");
            p.run(0.3); p.shot("18-claimed");
            CHECK(p.ps4.moves > before);
            seen = 1;
            break;
        }
    for (int i = 0; i < 300 && p.ps4.game->current() != p.front().me(); ++i) p.step();
    p.run(3.5);
    p.tap("mytickets"); p.shot("19-tickets"); p.tap("own:0"); p.shot("20-own-ticket"); p.tap("mytickets");
    p.app->button(playlink::Button::RightShoulder, true); p.app->button(playlink::Button::RightShoulder, true); p.shot("21-zoomed");
    p.drag({640, 300}, {500, 200}); p.shot("22-moved");
    p.app->button(playlink::Button::LeftShoulder, true); p.app->button(playlink::Button::LeftShoulder, true); p.app->button(playlink::Button::LeftShoulder, true);
    p.tap("tickets"); p.shot("23-ask-tickets"); p.tap("answer:1");
    // buttons only
    p.app->button(playlink::Button::Accept, true); p.app->button(playlink::Button::Accept, false);
    for (int i = 0; i < 20; ++i) p.app->button(playlink::Button::Right, true);
    p.step(); p.shot("24-cursor");
    p.app->stick(0, 0, 10);
    p.ps4.keepMoves = true;                                   // the PS4 does not answer in time
    const int had = (int)g.player(p.front().me()).hand.size();
    p.tap("deck"); p.run(2.5);
    CHECK((int)g.player(p.front().me()).hand.size() == had + 1);
    p.ps4.keepMoves = false;
    net.reachable = net.open = false; p.run(1); p.shot("25-reconnect");
    net.reachable = true; p.run(4);
    CHECK(p.app->playing() && alike(*p.front().game(), *p.ps4.game));
    p.ps4.pace = 0;
    p.watched = false;
    p.finish();
    p.watched = true;
    CHECK(p.front().screen() == Front::End && alike(*p.front().game(), *p.ps4.game) && !p.ps4.bad);
    p.shot("26-look-at-tv");
    p.ps4.news("ShowEndOfGame", "true"); p.run(0.5); p.shot("27-end");
    CHECK(p.sound.played["victoryJingle"] == 1);
    p.tap("leaveend");
    CHECK(p.front().screen() == Front::Lobby);
    // an unfinished game alone
    p.app->button(playlink::Button::Back, true); p.step(); p.tap("answer:0");
    p.ps4.seats.resize(1); p.ps4.add(1, "stanbotT", "");
    p.ps4.start(); p.ps4.idle = true; p.ps4.resume = true;
    net.open = false;
    p.ps4.introduced = false;
    p.run(5); CHECK(p.tap("server:0")); p.run(1); p.shot("28-resume");
    CHECK(p.front().screen() == Front::Lobby && p.front().dialog());
    p.tap("answer:0"); p.run(0.5);
    CHECK(p.front().screen() == Front::Table);
    printf("%s: %zu MB of pictures, collecting a picture takes %.2f ms, at most %.1f\n", device.c_str(), p.gpu.bytes >> 20, p.all / p.frames * 1000, p.slowest * 1000);
}

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc == 2) srand((unsigned)atoi(argv[1]));           // another game
    if (argc < 4) protocol();
    else if (!strcmp(argv[3], "maps")) maps(argv[1], argv[2], argc > 4 ? atoi(argv[4]) : 0, argc > 5 ? atoi(argv[5]) : 1);
    else screens(argv[1], argv[2], argv[3]);
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
