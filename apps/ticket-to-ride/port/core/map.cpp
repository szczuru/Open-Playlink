#include "engine.hpp"

#include <algorithm>

namespace ttr {

const char* const kMapNames[MapCount] = {"as", "ch", "eu", "in", "us", "u1", "u2", "u3", "nc", "pa", "e1", "e2", "e3", "uk", "de", "ua", "fr", "ow", "mu"};

namespace {

// Companies whose shares a route of the Pennsylvania map offers: bit n is company n. The original keeps this in its code.
const uint16_t kRailroads[] = {328, 328, 72, 72, 328, 328, 217, 217, 24, 24, 64, 64, 8, 8, 392, 392, 328, 328, 449, 457, 320, 457, 256, 473,
    80, 64, 336, 64, 0, 64, 64, 72, 72, 64, 392, 392, 392, 448, 0, 65, 256, 0, 96, 336, 0, 82, 82, 50, 306, 306, 2, 2, 256, 256, 128, 384, 384,
    384, 0, 256, 256, 388, 0, 256, 256, 288, 256, 288, 32, 256, 256, 260, 32, 50, 288, 288, 32, 256, 256, 132, 260, 132, 292, 0, 288, 260, 260,
    256, 260, 384, 384, 418, 418, 290, 290};

int colourNamed(const std::string& s) {
    static const std::pair<const char*, int> names[] = {{"red", Red}, {"green", Green}, {"blue", Blue}, {"white", White}, {"black", Black},
        {"orange", Orange}, {"brown", Orange}, {"purple", Purple}, {"yellow", Yellow}, {"loco", Loco}, {"tunnel", Loco}, {"wild", Wild},
        {"track-bed", TrackBed}};
    for (auto& n : names) if (s == n.first) return n.second;
    return Wild;
}

} // namespace

int Map::score(int length) const {
    static const int points[] = {0, 1, 2, 4, 7, 10, 15, 18, 21, 27, 40};
    return points[std::max(0, std::min(length, 10))];
}

bool Map::load(const kip::Json& j, int id_) {
    id = id_;
    const kip::Json& g = j["global"];
    if (!g.isObject()) return false;
    width = g["largeboard"]["width"].asInt(); height = g["largeboard"]["height"].asInt();
    stations = g["stations"].asInt();
    trains = g["trains"].asInt(45);
    startShort = id == In ? 4 : g["ticketstart_short"].asInt(3);
    startLong = g["ticketstart_long"].asInt();
    startMin = g["ticketminstart"].asInt(2);
    keepMin = g["ticketmin"].asInt(1);
    offered = g["ticket"].asInt(3);
    startCards = g["cardstart"].asInt();
    for (const kip::Json& s : g["cardstart_special"].items()) startLocos += s["quantity"].asInt();
    doubleRoutes = g["doubleroutes"].asInt(3);
    maxPlayers = g["maxplayers"].asInt(5);
    longDeck = g["long_tickets"].asBool();
    // Do refused tickets return under the deck? The original decides by map and not by the fields that its data has for this.
    recycle = id != Ch && id != Nc;
    recycleStart = recycle && !longDeck;
    locoAnywhere = g["lococard"].asBool();
    technologies = id == Uk || id == Ua;
    if (technologies) locosTooMany = 6;                         // never
    for (const kip::Json& b : g["bonus"].items()) {
        const std::string& n = b["name"].asString();
        int score = b["score"].asInt();
        if (n == "longest") longest = score;
        else if (n == "explorer") explorer = score;
        else if (n == "tickets" || n == "globeTrotterBonus") globeTrotter = score;
        else if (n == "india-loops") mandala = true;
    }
    for (const kip::Json& q : g["deck"]["quantity"].items())
        cards.insert(cards.end(), std::max(0, q["quantity"].asInt()), colourNamed(q["color"].asString()));

    auto cityNamed = [&](const std::string& n) {
        for (size_t i = 0; i < cities.size(); i++) if (cities[i].name == n) return (int)i;
        return -1;
    };
    for (const kip::Json& c : j["city"].items()) {
        City city;
        city.name = c["name"].asString(); city.x = c["x"].asInt(); city.y = c["y"].asInt();
        city.country = c["is_country"].asBool(); city.land = c["land"].asString();
        cities.push_back(city);
    }
    for (const kip::Json& r : j["route"].items()) {
        Route route;
        route.a = cityNamed(r["city1"].asString()); route.b = cityNamed(r["city2"].asString());
        if (route.a < 0 || route.b < 0) return false;
        route.length = r["nbr_train"].asInt();
        route.colour = colourNamed(r["color"].asString());
        const kip::Json& o = r["options"];
        route.ferry = o["ferry"].asInt(); route.tunnel = o["tunnel"].asBool();
        for (const kip::Json& m : o["mountain"].items()) route.mountains.push_back(m.asInt());
        for (const kip::Json& p : r["position"].items()) route.trains.push_back({p["centerx"].asInt(), p["centery"].asInt(), p["orientation"].asInt()});
        routes.push_back(route);
    }
    const auto& source = j["route"].items();
    auto between = [&](const Route& r, int a, int b) { return (r.a == a && r.b == b) || (r.a == b && r.b == a); };
    for (size_t i = 0; i < routes.size(); i++) {
        for (size_t k = 0; k < routes.size(); k++)
            if (k != i && between(routes[k], routes[i].a, routes[i].b) && !source[i]["options"]["ignore_other_route"].asBool()
                && !source[k]["options"]["ignore_other_route"].asBool()) routes[i].parallel.push_back((int)k);
        for (const kip::Json& f : source[i]["options"]["forbidden_route"].items()) {
            int a = cityNamed(f["city1"].asString()), b = cityNamed(f["city2"].asString());
            for (size_t k = 0; k < routes.size(); k++) if (between(routes[k], a, b)) routes[i].forbidden.push_back((int)k);
        }
    }
    for (const kip::Json& t : j["ticket"].items()) {
        Ticket ticket;
        ticket.from = cityNamed(t["city1"].asString());
        ticket.isLong = longDeck && t["type"].asInt() == 2;
        auto to = [&](const kip::Json& name, int score) { int c = cityNamed(name.asString()); if (c >= 0) ticket.to.emplace_back(c, score); };
        if (!t["city2"].asString().empty()) to(t["city2"], t["score"].asInt());
        for (const kip::Json& c : t["country"].items()) to(c["country"], c["score"].asInt());
        if (ticket.from < 0 || ticket.to.empty()) return false;
        tickets.push_back(ticket);
    }
    for (const kip::Json& p : j["trackpiece"].items()) pieces.push_back({p["nbr_train"].asInt(), colourNamed(p["color"].asString())});
    return !cities.empty() && !routes.empty() && cards.size() > 20;
}

std::vector<int> Game::railroads(int route) const {
    std::vector<int> out;
    if (map_->id == Pa && route >= 0 && route < (int)(sizeof kRailroads / sizeof *kRailroads))
        for (int i = 0; i < 9; i++) if (kRailroads[route] >> i & 1) out.push_back(i);
    return out;
}

} // namespace ttr
