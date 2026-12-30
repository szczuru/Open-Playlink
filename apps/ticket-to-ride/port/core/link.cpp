#include "link.hpp"

#include <algorithm>
#include <cstring>

namespace ttr {

static constexpr int kDiscoveryPort = 987, kNamesPort = 12100;
static constexpr char kService[] = "_t2rdaysofwonder._tcp.local";
static constexpr char kSearch[] = "SRCH * HTTP/1.1\ndevice-discovery-protocol-version:00020020\n";
static constexpr double kPing = 3, kSilence = 20, kReturn = 2;
static constexpr float kServerTimeout = 6, kConsoleTimeout = 15, kJoinDelay = 3, kReconnect = 30;
static constexpr size_t kPiece = 100000;
enum Frame : uint32_t { Data = 1, Ping, Introduction, Fragment };

// --- messages ---------------------------------------------------------------

Event readEvent(const std::string& data) {
    Event e;
    e.player = -1;
    for (Reader r(data); r.next();) {
        const int v = (int)r.number;
        switch (r.field) {
            case 1: e.type = v; break;
            case 2: e.player = v - 1; break;
            case 3: e.route = v; break;
            case 4: e.city = v; break;
            case 5: r.numbers([&](int64_t n) { e.cards.push_back((int)n); }); break;
            case 6: e.slot = v - 1; break;
            case 8: r.numbers([&](int64_t n) { e.tickets.push_back((int)n); }); break;
            case 9: e.railroad = v; break;
            case 10: e.dummy = v != 0; break;
            case 11: e.nbrShort = v; break;
            case 12: e.nbrLong = v; break;
            case 13: if (v >= 0 && v < TechnoCount) e.technology = kTechnoOrder[v]; break;
            case 14: e.piece = v; break;
        }
    }
    return e;
}

Writer writeEvent(const Event& e) {
    Writer w;
    w.number(1, e.type).number(2, e.player + 1);
    if (e.route >= 0) w.number(3, e.route);
    if (e.city >= 0) w.number(4, e.city);
    for (int c : e.cards) w.number(5, c);
    if (e.slot >= 0) w.number(6, e.slot + 1);
    for (int t : e.tickets) w.number(8, t);
    if (e.railroad >= 0) w.number(9, e.railroad);
    if (e.dummy) w.number(10, 1);
    if (e.type == AskForTickets || e.type == AskForFirstTickets) w.number(11, e.nbrShort).number(12, e.nbrLong);
    for (int i = 0; i < TechnoCount; ++i) if (kTechnoOrder[i] == e.technology) w.number(13, i);
    if (e.piece >= 0) w.number(14, e.piece);
    return w;
}

Settings readSettings(const std::string& data) {
    Settings s;
    for (Reader r(data); r.next();) switch (r.field) {
        case 1: s.seed = (uint32_t)r.number; break;
        case 2: s.map = (int)r.number; break;
        case 3: s.players = (int)r.number; break;
        case 4: s.first = (int)r.number; break;
        case 5: {
            int colour = -1;
            for (Reader p(r.bytes); p.next();) if (p.field == 1) colour = (int)p.number;
            s.colours.push_back(colour);
            break;
        }
    }
    return s;
}

bool readRecord(const std::string& data, Record& out) {
    out = {};
    out.settings.map = -1;
    std::vector<Event> asked, chosen;
    Reader r(data);
    while (r.next()) switch (r.field) {
        case 1: out.settings = readSettings(r.bytes); break;
        case 2: out.events.push_back(readEvent(r.bytes)); break;
        case 6:
            for (Reader p(r.bytes); p.next();)
                if (p.field == 2) chosen.push_back(readEvent(p.bytes)); else if (p.field == 3) asked.push_back(readEvent(p.bytes));
            break;
        case 7: out.over = r.number != 0; break;
    }
    out.events.insert(out.events.begin(), chosen.begin(), chosen.end());
    out.events.insert(out.events.begin(), asked.begin(), asked.end());
    return r.ok && out.settings.map >= 0 && out.settings.map < MapCount && out.settings.players > 0;
}

static bool same(const Event& a, const Event& b) {
    return a.type == b.type && a.player == b.player && a.route == b.route && a.city == b.city && a.slot == b.slot && a.railroad == b.railroad
        && a.technology == b.technology && a.piece == b.piece && a.cards == b.cards && a.tickets == b.tickets;
}

static std::string big(uint32_t v) { return {(char)(v >> 24), (char)(v >> 16), (char)(v >> 8), (char)v}; }
static uint32_t big(const std::string& s, size_t at) {
    return (uint32_t)(uint8_t)s[at] << 24 | (uint32_t)(uint8_t)s[at + 1] << 16 | (uint32_t)(uint8_t)s[at + 2] << 8 | (uint8_t)s[at + 3];
}
static std::string dotted(uint32_t ip) {
    return std::to_string(ip >> 24) + "." + std::to_string(ip >> 16 & 255) + "." + std::to_string(ip >> 8 & 255) + "." + std::to_string(ip & 255);
}

// --- finding a game ---------------------------------------------------------

void Link::open(uint32_t own, uint32_t mask, uint32_t extra) {
    own_ = own;
    mask_ = mask ? mask : 0xFFFFFF00;
    extra_ = extra;
    if (!udp_.open(0)) note("cannot open a socket");
    searchIn_ = 0;
}

void Link::close() { udp_.close(); tcp_.close(); }

void Link::search(float dt) {
    auto look = [&](uint32_t ip) { udp_.sendTo(ip, kDiscoveryPort, (const uint8_t*)kSearch, (int)sizeof kSearch - 1); };
    if ((searchIn_ -= dt) <= 0) {
        searchIn_ = 1;
        look(0xFFFFFFFF);
        if (own_) look(own_ | ~mask_);
        if (extra_) { look(extra_); consoles_[extra_] = now_; }

        std::string q(12, '\0');
        q[5] = 1;                                           // one question
        for (const char* p = kService; *p;) {
            const size_t n = std::strcspn(p, ".");
            q += (char)n;
            q.append(p, n);
            p += n + (p[n] == '.');
        }
        q += std::string("\0\0\x0c\0\x01", 5);
        for (auto it = consoles_.begin(); it != consoles_.end();) {
            if (now_ > it->second + kConsoleTimeout) { it = consoles_.erase(it); continue; }
            udp_.sendTo(it->first, kNamesPort, (const uint8_t*)q.data(), (int)q.size());
            ++it;
        }
    }
    const uint32_t hosts = std::min<uint32_t>(~mask_, 255);     // some routers drop what is meant for everybody
    if (own_ && hosts > 2 && consoles_.empty())
        for (int i = 0; i < 2; ++i) {
            next_ = next_ % (hosts - 1) + 1;
            const uint32_t ip = (own_ & ~hosts) + next_;
            if (ip != own_) look(ip);
        }
}

void Link::answers() {
    uint8_t b[2048];
    uint32_t ip = 0;
    for (int n, i = 0; i < 64 && (n = udp_.receive(b, sizeof b, ip)) > 0; ++i) {
        if (n > 8 && !std::memcmp(b, "HTTP/1.1", 8)) {
            if (!consoles_.count(ip)) { note("a PS4 at " + dotted(ip)); searchIn_ = 0; }
            consoles_[ip] = now_;
        } else if (n >= 12) dns(b, n, ip);
    }
}

void Link::dns(const uint8_t* p, int n, uint32_t ip) {
    auto u16 = [&](int at) { return at + 2 <= n ? p[at] << 8 | p[at + 1] : 0; };
    auto name = [&](int& at, bool& ok) {
        std::string s;
        int q = at, jumps = 0;
        bool away = false;
        for (;;) {
            if (q >= n) { ok = false; return s; }
            const int c = p[q];
            if (c >= 0xC0) {
                if (q + 1 >= n || ++jumps > 20) { ok = false; return s; }
                if (!away) at = q + 2;
                away = true;
                q = (c & 63) << 8 | p[q + 1];
                continue;
            }
            ++q;
            if (!c) { if (!away) at = q; return s; }
            if (q + c > n) { ok = false; return s; }
            if (!s.empty()) s += '.';
            s.append((const char*)p + q, (size_t)c);
            q += c;
        }
    };
    bool ok = true;
    int at = 12;
    for (int i = u16(4); i > 0 && ok; --i) { name(at, ok); at += 4; }
    Server s;
    s.ip = ip;
    s.left = kServerTimeout;
    bool gone = false;
    for (int i = u16(6) + u16(8) + u16(10); i > 0 && ok; --i) {
        name(at, ok);
        const int type = u16(at), size = u16(at + 8);
        const bool removed = !u16(at + 4) && !u16(at + 6);
        at += 10;
        if (!ok || at + size > n) return;
        int q = at;
        if (type == 12) {
            const std::string instance = name(q, ok), end = std::string(".") + kService;
            if (instance.size() <= end.size() || instance.compare(instance.size() - end.size(), end.size(), end)) return;
            s.id = instance.substr(0, instance.size() - end.size());
            gone = removed;
        } else if (type == 33 && size > 6) s.port = u16(at + 4);
        else if (type == 16)
            while (q < at + size) {
                const int c = p[q++];
                if (q + c > at + size) break;
                const std::string pair((const char*)p + q, (size_t)c);
                q += c;
                const size_t eq = pair.find('=');
                if (eq == std::string::npos) continue;
                const std::string key = pair.substr(0, eq), value = pair.substr(eq + 1);
                if (key == "gameStatus") s.state = atoi(value.c_str());
                else if (key == "expectedPlayers") s.expected = value;
                else if (key == "name" || key == "displayName" || key == "display_name") s.name = value;
            }
        at += size;
    }
    if (!ok || s.id.empty()) return;
    consoles_[ip] = now_;
    if (s.name.empty()) s.name = "PlayStation 4";
    auto it = std::find_if(servers_.begin(), servers_.end(), [&](const Server& o) { return o.id == s.id || o.ip == ip; });
    if (gone) { if (it != servers_.end() && it->id == s.id) servers_.erase(it); return; }
    if (!s.port) return;
    if (it == servers_.end()) { note("a game at " + dotted(ip) + ":" + std::to_string(s.port) + ", state " + std::to_string(s.state)); servers_.push_back(s); }
    else *it = s;
    if (server_.ip == ip && (state_ == Lobby || state_ == Playing)) server_.port = s.port;
}

int Link::joiningTo() const {
    int only = -1, count = 0;
    for (int i = 0; i < (int)servers_.size(); ++i) {
        if (!uuid.empty() && servers_[i].expected.find(uuid) != std::string::npos) return i;
        if (servers_[i].state != 3) { only = i; ++count; }
    }
    for (int i = 0; i < (int)servers_.size(); ++i) if (servers_[i].state != 3 && !wanted.empty() && servers_[i].id == wanted) return i;
    return count == 1 ? only : -1;
}

void Link::join(int i) {
    if (i < 0 || i >= (int)servers_.size()) return;
    server_ = servers_[i];
    wanted = server_.id;
    joinedOnce_ = true;
    joining_ = -1;
    seats_.clear();
    waiting_.clear();
    mine_.clear();
    early_.clear();
    settings_ = {};
    settings_.map = Us;
    solo_.clear();
    inGame_ = entitled_ = resuming_ = seated_ = false;
    refusal_ = 0;
    givingUp_ = 0;
    state_ = Connecting;
    retryAt_ = 0;
    began_ = now_;
}

void Link::leave() {
    tcp_.close();
    in_.clear();
    out_.clear();
    sent_ = 0;
    state_ = Searching;
    searchIn_ = 0;
    joining_ = -1;
}

// --- the connection ---------------------------------------------------------

void Link::tick(float dt) {
    dt = std::min(dt, 0.25f);
    now_ += dt;
    if (state_ == Searching || state_ == Refused || state_ == Lost || givingUp_ > 0) search(dt);
    answers();
    for (auto& s : servers_) s.left -= dt;
    servers_.erase(std::remove_if(servers_.begin(), servers_.end(), [](const Server& s) { return s.left < 0; }), servers_.end());

    if (state_ == Searching) {
        const int to = joinedOnce_ ? -1 : joiningTo();
        if (to < 0) joining_ = -1;
        else if (joining_ < 0) joining_ = kJoinDelay;
        else if ((joining_ -= dt) <= 0) join(to);
        return;
    }
    if (state_ == Refused || state_ == Lost) return;

    if (givingUp_ > 0 && (givingUp_ -= dt) <= 0) { givingUp_ = 0; tcp_.close(); state_ = Lost; note("gave up"); return; }

    if (tcp_.state() == ITcp::Closed) {
        if (introduced_) lose("the connection was closed");
        if (state_ == Connecting && now_ > began_ + 10) { state_ = Lost; return; }
        if (now_ >= retryAt_) {
            retryAt_ = now_ + kReturn;
            in_.clear(); out_.clear(); whole_.clear();
            sent_ = 0;
            introduced_ = greeted_ = false;
            tcp_.connect(server_.ip, server_.port);
        }
        return;
    }
    if (tcp_.state() != ITcp::Open) { if (now_ > retryAt_ + 4) tcp_.close(); return; }

    if (!introduced_) {
        introduced_ = true;
        heard_ = wrote_ = now_;
        frame(Introduction, Writer().bytes(2, name).number(3, (int64_t)peer).bytes(4, "").data());
    }
    if (!greeted_ && now_ > wrote_ + 1) hello();

    uint8_t b[16384];
    for (int n, i = 0; i < 64 && (n = tcp_.receive(b, sizeof b)) > 0; ++i) { in_.append((const char*)b, (size_t)n); heard_ = now_; }
    size_t at = 0;
    while (in_.size() - at >= 8) {
        const uint32_t type = big(in_, at), size = big(in_, at + 4);
        if (size > (64u << 20)) { lose("not the expected protocol"); return; }
        if (in_.size() - at - 8 < size) break;
        const std::string body = in_.substr(at + 8, size);
        at += 8 + size;
        if (type == Data) handle(body);
        else if (type == Introduction) hello();
        else if (type == Fragment && size >= 8) {
            whole_.append(body, 8, std::string::npos);
            if (whole_.size() >= big(body, 4)) { const std::string all = std::move(whole_); whole_.clear(); handle(all); }
        }
        if (state_ != Connecting && state_ != Lobby && state_ != Playing) return;      // it has ended meanwhile
    }
    in_.erase(0, at);

    if (now_ > heard_ + kSilence) { lose("silence"); return; }
    if (now_ > wrote_ + kPing) frame(Ping, "");
    while (sent_ < out_.size()) {
        const int n = tcp_.send((const uint8_t*)out_.data() + sent_, (int)std::min<size_t>(out_.size() - sent_, 16384));
        if (n <= 0) break;
        sent_ += (size_t)n;
    }
    if (sent_ == out_.size()) { out_.clear(); sent_ = 0; }

    // Every move comes back from the PS4. Should one not, the game goes on without it.
    while (!mine_.empty() && now_ > mine_.front().second + kReturn) {
        const Event e = mine_.front().first;
        mine_.erase(mine_.begin());
        early_.push_back(e);
        note("a move did not come back");
        apply(e);
    }
}

void Link::lose(const char* why) {
    note(why);
    tcp_.close();
    introduced_ = false;
    retryAt_ = now_ + 0.5;
    mine_.clear();
    early_.clear();
    if (state_ == Connecting) return;
    if (givingUp_ <= 0) givingUp_ = kReconnect;
}

void Link::frame(uint32_t type, const std::string& body) {
    out_ += big(type) + big((uint32_t)body.size()) + body;
    wrote_ = now_;
}

void Link::query(const Writer& w) {
    const std::string& d = w.data();
    if (d.size() < kPiece) { frame(Data, d); return; }
    static uint32_t id = 0;
    ++id;
    for (size_t i = 0; i < d.size(); i += kPiece) frame(Fragment, big(id) + big((uint32_t)d.size()) + d.substr(i, kPiece));
}

void Link::hello() {
    if (greeted_) return;
    greeted_ = true;
    Writer w;
    w.bytes(1, name).bytes(2, uuid).number(3, colour).number(4, 1);
    for (int m = 0; m < MapCount; ++m) w.bytes(5, Writer().number(1, m).number(2, m == Pa || m == De || m == Fr).data());
    query(Writer().message(1, w));
}

void Link::handle(const std::string& body) {
    std::string part[10];
    bool has[10] = {};
    for (Reader r(body); r.next();) if (r.field < 10) { part[r.field] = r.bytes; has[r.field] = true; }
    if (has[1]) welcome(part[1]);
    if (state_ != Lobby && state_ != Playing) return;
    if (has[8]) {
        for (Reader r(part[8]); r.next();) if (r.field == 1) settings_ = readSettings(r.bytes);
        if (onSettings) onSettings();
    }
    if (has[2] && !inGame_) { note("the game begins"); begin(""); }
    if (has[7]) news(part[7]);
    if (has[3]) seatsChanged(part[3]);
    if (has[5]) action(part[5]);
    if (has[6]) {
        note("removed by the master");
        leave();
        if (onKicked) onKicked();
        return;
    }
    if (has[9]) begin(part[9]);
}

void Link::welcome(const std::string& body) {
    int error = 0;
    std::string state;
    resuming_ = false;
    for (Reader r(body); r.next();) switch (r.field) {
        case 1: error = (int)r.number; break;
        case 2: state = r.bytes; break;
        case 3: settings_ = readSettings(r.bytes); break;
        case 5: resuming_ = r.number != 0; break;
    }
    if (error) {
        note("refused: " + std::to_string(error));
        refusal_ = error;
        tcp_.close();
        introduced_ = false;
        givingUp_ = 0;
        state_ = Refused;
        return;
    }
    givingUp_ = 0;
    if (state_ == Connecting) { state_ = Lobby; note(resuming_ ? "joined, a game to resume" : "joined"); }
    if (onSettings) onSettings();
    Record record;
    if (!state.empty() && readRecord(state, record) && (inGame_ || resuming_ || !record.events.empty())) {
        // One person and bots: the original asks first. With more people the PS4 has already asked.
        int people = 0;
        for (Reader r(state); r.next();)
            if (r.field == 1) for (Reader q(r.bytes); q.next();) if (q.field == 5) { bool bot = false; for (Reader i(q.bytes); i.next();) bot = bot || (i.field == 3 && i.number); people += !bot; }
        if (resuming_ && !inGame_ && people == 1) solo_ = state; else begin(state);
    }
}

void Link::resume(bool yes) {
    const std::string state = std::move(solo_);
    solo_.clear();
    if (state.empty()) return;
    if (yes) { begin(state); return; }
    resuming_ = false;
    tell({{"WithdrawGame", "true"}});
}

void Link::begin(const std::string& commit) {
    Record record;
    if (commit.empty()) record.settings = settings_;
    else if (!readRecord(commit, record)) { note("a game that cannot be read"); return; }
    if (record.settings.players <= 0) record.settings.players = (int)players().size();
    settings_ = record.settings;
    count_ = (int)record.events.size();
    mine_.clear();
    early_.clear();
    inGame_ = true;
    state_ = Playing;
    note("game on " + std::string(settings_.map >= 0 && settings_.map < MapCount ? kMapNames[settings_.map] : "?") + ", players " + std::to_string(settings_.players)
         + ", moves " + std::to_string(count_));
    if (onGame) onGame(std::move(record));
}

void Link::seatsChanged(const std::string& body) {
    std::vector<Seat> all;
    for (Reader r(body); r.next();) {
        if (r.field == 3) seatCount_ = (int)r.number;
        if (r.field != 1) continue;
        Seat s;
        for (Reader p(r.bytes); p.next();) switch (p.field) {
            case 1: s.uuid = p.bytes; break;
            case 2: s.name = p.bytes; break;
            case 3: s.connected = p.number != 0; break;
            case 4: s.bot = p.bytes; break;
            case 5: s.index = (int)p.number; break;
            case 6: s.master = p.number != 0; break;
            case 7: s.colour = (int)p.number; break;
        }
        all.push_back(s);
    }
    seats_ = std::move(all);
    if (const Seat* s = mySeat()) {
        if (s->colour >= 0 && s->colour < SeatColourCount) colour = s->colour;
        if (!seated_) {
            seated_ = true;
            note("seat " + std::to_string(s->index) + (s->master ? ", master" : ""));
            auto w = std::move(waiting_);
            waiting_.clear();
            if (!w.empty()) tell(w);
        }
    }
    if (onSeats) onSeats();
}

const Seat* Link::mySeat() const {
    for (auto& s : seats_) if (s.uuid == uuid) return &s;
    return nullptr;
}

std::vector<Seat> Link::players() const {
    std::vector<Seat> list, sorted;
    for (auto& s : seats_) if (s.taken()) list.push_back(s);
    if (settings_.colours.size() == list.size())
        for (int c : settings_.colours) for (auto& s : list) if (s.colour == c) { sorted.push_back(s); break; }
    return sorted.size() == list.size() ? sorted : list;
}

int Link::me() const {
    const auto list = players();
    for (int i = 0; i < (int)list.size(); ++i) if (list[i].uuid == uuid) return i;
    return -1;
}

void Link::news(const std::string& body) {
    for (Reader r(body); r.next();) {
        if (r.field != 2) continue;
        std::string key, value;
        for (Reader p(r.bytes); p.next();) if (p.field == 1) key = p.bytes; else if (p.field == 2) value = p.bytes;
        if (key.compare(0, 4, "Data")) note("news " + key + " = " + value.substr(0, 200));
        if (key == "ConsoleEntitlements") { entitled_ = true; entitlements_ = ";" + value + ";"; }
        if (onNews) onNews(key, value);
    }
}

bool Link::allowed(int map) const {
    static const char* const packs[MapCount] = {"asia", "switzerland", "europe", "india", "usa", "usa1910", "usa1910", "usa1910", "nordiccountries", "pennsylvania",
                                                "europe", "europe", "europe", "unitedkingdom", "germany", "unitedkingdom", "france", "oldwest", "miniusa"};
    if (map < 0 || map >= MapCount) return false;
    if (map == Us || !entitled_) return true;
    auto owns = [&](const std::string& p) { return entitlements_.find(";" + p + ";") != std::string::npos; };
    return owns(packs[map]) || owns("complete_pack") || (map == Nc && owns("nordic_special_pack"));
}

// --- moves ------------------------------------------------------------------

void Link::tell(const std::vector<std::pair<std::string, std::string>>& messages) {
    if (!seated_ || givingUp_ > 0) { waiting_.insert(waiting_.end(), messages.begin(), messages.end()); return; }
    Writer w;
    w.bytes(1, uuid);
    for (auto& m : messages) w.message(2, Writer().bytes(1, m.first).bytes(2, m.second));
    query(Writer().message(3, w));
}

void Link::play(const Event& e) {
    const int index = count_ + (int)mine_.size();
    Writer move;
    move.number(1, index).number(2, e.player).message(4, writeEvent(e));
    query(Writer().message(2, Writer().bytes(1, move.data()).number(2, index)));
    mine_.push_back({e, now_});
}

void Link::action(const std::string& body) {
    std::string data, inner;
    int player = -1;
    for (Reader r(body); r.next();) if (r.field == 1) data = r.bytes;
    for (Reader r(data); r.next();) if (r.field == 2) player = (int)r.number; else if (r.field == 4) inner = r.bytes;
    if (inner.empty()) return;
    Event e = readEvent(inner);
    if (e.player < 0) e.player = player;
    for (auto it = early_.begin(); it != early_.end(); ++it) if (same(*it, e)) { early_.erase(it); return; }
    for (auto it = mine_.begin(); it != mine_.end(); ++it) if (same(it->first, e)) { mine_.erase(it); break; }
    apply(e);
}

void Link::apply(const Event& e) { ++count_; if (onEvent) onEvent(e); }

} // namespace ttr
