#include "link.hpp"

#include <algorithm>
#include <cmath>

namespace agenda {

static constexpr int kBeaconPort = 8889, kAnswerPort = 8890, kFirstGamePort = 8891;
static constexpr uint32_t kVersion = 1012;
static constexpr float kServerTimeout = 5, kGameTimeout = 5, kRepeat = 1;
static constexpr int kTries = 5;

static std::string address(uint32_t ip) {
    return std::to_string(ip >> 24) + "." + std::to_string(ip >> 16 & 255) + "." + std::to_string(ip >> 8 & 255) + "." + std::to_string(ip & 255);
}

void Link::open() {
    if (!beacons_.open(kBeaconPort)) note("cannot open port 8889");
    if (!talk_.open(kAnswerPort)) note("cannot open port 8890");
}

void Link::send(Writer& w, int port) {
    const auto& b = w.bytes();
    if (server_.ip) talk_.sendTo(server_.ip, port, b.data(), (int)b.size());
}

// The original only asks two fixed addresses of an access point; the PS4 answers from anywhere.
void Link::ping(float dt) {
    Writer w(Ping);
    const auto& b = w.bytes();
    auto ask = [&](uint32_t ip) { talk_.sendTo(ip, kAnswerPort, b.data(), (int)b.size()); };
    if ((pingIn_ -= dt) < 0) {
        pingIn_ = kRepeat;
        if (extra_) ask(extra_);
        if (own_) ask(own_ | ~mask_);
        for (auto& s : servers_) ask(s.ip);
    }
    const uint32_t hosts = std::min<uint32_t>(~mask_, 255);         // of a large network only the part around this device
    if (own_ && hosts > 2)
        for (int i = 0; i < 2; ++i) {
            next_ = next_ % (hosts - 1) + 1;
            const uint32_t ip = (own_ & ~hosts) + next_;
            if (ip != own_) ask(ip);
        }
}

void Link::tick(float dt) {
    dt = std::min(dt, 0.25f);
    now_ += dt;
    buffer_.resize(65536);          // pages of the log book come in large packets
    uint32_t ip = 0;
    for (kip::IUdp* s : {&beacons_, &talk_})
        for (int n, i = 0; i < 64 && (n = s->receive(buffer_.data(), (int)buffer_.size(), ip)) > 0; ++i) {
            Reader in(buffer_.data(), (size_t)n);
            if (!in.ok) continue;
            if (in.type == Broadcast) beacon(in, ip);
            else if (ip == server_.ip) handle(in, ip);
        }

    if (state_ == Connecting) {
        if (now_ > triedAt_ + kRepeat) {
            if (--retries_ < 1) disconnect(); else connect(seat_);
        }
    } else if (state_ == Playing) {
        if (now_ > beatSent_ + kRepeat) { Writer w(Heartbeat); send(w); beatSent_ = now_; }
        if (now_ > beatHeard_ + kGameTimeout) { note("the game is silent"); disconnect(); }
        if (introducing_ && now_ > introducedAt_ + kRepeat) introduce();
        if ((pausing_ || quitting_) && now_ > askedAt_ + kRepeat) {
            askedAt_ = now_;
            if (pausing_) { Writer w(Pause); send(w.u8(wantPause_)); }
            if (quitting_) { Writer w(Quit); send(w.i32(quitId_)); }
        }
        if (waiting_ && (waitIn_ -= dt) < 0) askToWait();
    }

    for (auto& s : servers_) s.timeout -= dt;
    servers_.erase(std::remove_if(servers_.begin(), servers_.end(), [](const Server& s) { return s.timeout < 0; }), servers_.end());
    if (state_ == Scanning && servers_.empty()) state_ = Idle;
    if (canList()) ping(dt);
}

// --- finding a game ---------------------------------------------------------

void Link::beacon(Reader& in, uint32_t ip) {
    if (state_ == Playing || in.u32() != kVersion) return;
    Server s;
    s.ip = ip;
    s.timeout = kServerTimeout;
    s.name = in.text();
    s.game = in.text();
    bool mine = false;
    for (int n = in.u8(); n > 0; --n) {
        Seat seat;
        seat.colour = in.colour();
        seat.free = in.flag();
        seat.player = in.text();
        seat.id = in.text();
        mine = mine || (!id.empty() && seat.id == id);
        s.seats.push_back(seat);
    }
    const bool closed = in.u8() & 1;            // the game has begun
    if (!in.ok) return;
    // The name alone is not enough: every PS4 is called "PS4" at first. The original did not tell them apart.
    auto it = std::find_if(servers_.begin(), servers_.end(), [&](const Server& o) { return o.name == s.name && o.ip == ip; });
    if (it != servers_.end() && closed && !mine) {
        servers_.erase(it);
        return;
    }
    if (it == servers_.end()) { note("found " + s.name + " at " + address(ip)); servers_.push_back(s); }
    else *it = s;
    if (state_ == Idle) state_ = Scanning;
    if (server_.ip == ip) server_.seats = s.seats;
}

bool Link::choose(int i) {
    if (i < 0 || i >= (int)servers_.size()) return false;
    server_ = servers_[i];
    return true;
}

bool Link::known(int i) const {
    if (i < 0 || i >= (int)servers_.size()) return false;
    for (auto& s : servers_[i].seats) if (!id.empty() && s.id == id) return true;
    return false;
}

void Link::connect(int seat) {
    seat_ = seat;
    if (state_ == Scanning) retries_ = kTries;
    triedAt_ = now_;
    state_ = Connecting;
    Writer w(Connect);
    for (uint32_t m : machine) w.u32(m);
    send(w.text(playerName).u8((uint8_t)seat).text(id), kAnswerPort);
}

bool Link::take(int seat) {
    if (state_ != Scanning && state_ != Connecting && state_ != Lost) return false;
    if (state_ == Lost) retries_ = kTries;      // the original went on with whatever was left of the last attempt
    connect(seat);
    return true;
}

void Link::reconnect() {
    if (!server_.ip) return;
    state_ = Connecting;
    retries_ = kTries;
    connect(seat_);
}

void Link::cancel() { if (state_ == Connecting) disconnect(); }

void Link::disconnect() {
    state_ = Lost;
    resetCards();
    syncKey_.clear();
    quitId_ = 0;
    introducing_ = pausing_ = quitting_ = syncing_ = waiting_ = false;
}

// There is no farewell in the protocol: the game notices the silence.
void Link::leave() { beacons_.close(); talk_.close(); state_ = Idle; }

void Link::introduce() {
    Writer w(InitialData);
    send(w.u32(0).text(playerName));
    introducedAt_ = now_;
}

// --- the game ---------------------------------------------------------------

void Link::handle(Reader& in, uint32_t) {
    if (in.type == Handshake) {
        if (state_ != Connecting) return;
        in.i32();
        const uint32_t port = in.u32();
        in.colour();
        if (!in.ok) return;
        port_ = port ? (int)port : kFirstGamePort + seat_;
        state_ = Playing;
        beatHeard_ = now_;
        introducing_ = true;
        note("connected, port " + std::to_string(port_));
        introduce();
        return;
    }
    if (in.type == Heartbeat) {
        beatHeard_ = now_;
        if (state_ == Loading) state_ = Playing;
        return;
    }
    if (state_ != Playing) return;
    switch (in.type) {
        case Diagnostic: {
            const int n = in.i32();
            const float sent = in.fixed();
            if (n < 100) { Writer w(Diagnostic); send(w.i32(n + 1).fixed(sent).fixed(now_)); }
            break;
        }
        case Transition: state_ = Loading; break;
        case Sync: {
            const std::string key = in.text();
            if (key != syncKey_) { syncKey_ = key; syncing_ = true; } else if (!syncing_) acknowledgeSync();
            break;
        }
        case WaitResponse: if (in.text() == waitKey_) waiting_ = false; break;
        case Status: status(in); break;
        case Agenda: agenda(in); break;
        case Prediction: cards(in, predictions, PredictionAck); break;
        case Role: cards(in, roles, RoleAck); break;
        case Trust: cards(in, trust, TrustAck); break;
        case InitialReply: initial(in); break;
        case PauseReply: if (in.flag() == wantPause_) pausing_ = false; break;
        case QuitReply: if (in.i32() == quitId_) quitting_ = false; break;
        case Biography: pages(in, Biographies, BiographyAck); break;
        case Ripple: pages(in, Ripples, RippleAck); break;
        case Clue: pages(in, Clues, ClueAck); break;
        case Language: {
            language = in.text();
            setSynopsis(in.text(), true);
            Writer w(LanguageAck);
            send(w.text(language));
            break;
        }
        case ClearLogBook: {
            for (auto& b : book) b.clear();
            synopsis.clear();
            Writer w(ClearLogBookAck);
            send(w);
            break;
        }
        default: break;
    }
}

void Link::status(Reader& in) {
    int total = 0;
    for (int n = in.i32(); n > 0 && in.ok; --n) total += in.i32();
    const uint32_t credits = in.u32();
    in.fixed();
    const bool icon = in.flag();
    const std::string text = in.text();
    const bool may = in.flag(), taken = in.flag();
    const uint8_t agendaIs = in.u8(), goal = in.u8(), paused = in.u8();
    const std::string plot = in.text(), title = in.text();
    const uint8_t picture = in.u8();
    const bool scoreShown = in.flag(), pauseShown = in.flag();
    if (!in.ok) return;
    score = total;
    takeovers = credits;
    interact = icon;
    hint = text;
    mayTakeOver = may;
    hasTakenOver = taken;
    agendaStatus_ = agendaIs;
    pause = paused;
    setSynopsis(plot, false);
    hintTitle = title;
    hintPicture = picture;
    showScore = scoreShown;
    showPause = pauseShown;
    if (goal == 3 && goalStatus_ != 3) { predictions.chosen = -1; predictions.status = Choice::Settled; }
    goalStatus_ = goal;
}

void Link::agenda(Reader& in) {
    const uint32_t number = in.u32();
    const std::string text = in.text();
    const bool has = in.flag();
    const int value = in.i32();
    const uint8_t picture = in.u8();
    const std::string title = in.text();
    if (!in.ok) return;
    if (number == agenda_) {
        if (lastAgenda_ == number) acknowledgeAgenda();
        return;
    }
    agenda_ = number;
    agendaText = text;
    hasAgenda = has;
    agendaValue = value;
    agendaPicture = picture;
    agendaTitle = title;
    if (!number) acknowledgeAgenda();
    else if (agendaStatus_ == 3) agendaStatus_ = 0;
}

void Link::acknowledgeAgenda() {
    lastAgenda_ = agenda_;
    Writer w(AgendaAck);
    send(w.u32(agenda_));
}

void Link::cards(Reader& in, Deck& d, Packet ack) {
    const bool prediction = ack == PredictionAck;
    int number = 0;
    if (!prediction) number = in.i32();
    const uint32_t n = in.u32();
    std::vector<Card> list;
    for (uint32_t i = 0; i < n && in.ok; ++i) {
        Card c;
        c.id = in.u32();
        if (ack == TrustAck) { c.title = in.text(); c.colour = in.colour(); }
        else { c.text = in.text(); c.title = in.text(); }
        if (prediction) { c.difficulty = in.text(); c.value = in.i32(); c.picture = in.u8(); }
        list.push_back(c);
    }
    if (prediction) number = in.i32();
    if (!in.ok) return;
    if (!prediction && number != d.last) d.status = Choice::Settled;
    if (!n) {
        if (d.status == Choice::Settled) acknowledgeCard(d, ack); else d.status = Choice::None;
    } else if (d.status == Choice::Chosen && number == d.last) {
        acknowledgeCard(d, ack);
    } else if (d.status != Choice::Offered || number != d.last) {
        d.cards = std::move(list);
        d.status = Choice::Offered;
        d.chosen = -1;
    }
    d.last = number;
}

void Link::acknowledgeCard(Deck& d, Packet ack) {
    const Card* c = d.current();
    Writer w(ack);
    send(w.u32(c ? c->id : 0xFFFFFFFFu));
}

void Link::chooseCard(Deck& d, int i, Packet ack) {
    d.chosen = i;
    acknowledgeCard(d, ack);
    if (d.status == Choice::None) d.status = Choice::Settled;
    else if (d.status == Choice::Offered) d.status = Choice::Chosen;
}

void Link::resetCards() {
    for (Deck* d : {&predictions, &roles, &trust}) { d->status = Choice::None; d->chosen = -1; d->cards.clear(); }
    agenda_ = lastAgenda_ = 0;
    goalStatus_ = agendaStatus_ = 0;
}

void Link::initial(Reader& in) {
    if (!in.u8()) return;
    hint = in.text();
    agenda_ = lastAgenda_ = in.u32();
    agendaTitle = in.text();
    Card goal, role;
    predictions.chosen = in.i32();
    goal.text = in.text();
    goal.title = in.text();
    goal.difficulty = in.text();
    goal.value = in.i32();
    roles.chosen = in.i32();
    role.text = in.text();
    role.title = in.text();
    hasAgenda = in.flag();
    takeovers = in.u32();
    setSynopsis(in.text(), false);
    hintTitle = in.text();
    hintPicture = in.u8();
    goal.picture = in.u8();
    language = in.text();
    if (!in.ok) return;
    // The game sends only the card that has been chosen, whatever its number was.
    auto put = [](Deck& d, const Card& c) {
        const bool chosen = d.chosen != -1;
        d.cards = {c};
        d.status = chosen ? Choice::Chosen : Choice::Settled;
        if (chosen) d.chosen = 0;
    };
    put(predictions, goal);
    put(roles, role);
    introducing_ = false;
}

void Link::takeOver() { if (state_ == Playing) { Writer w(Takeover); send(w); } }

// The coordinates are those of a phone with 1080 pixels across, whatever the real size of the screen.
void Link::move(bool touching, float x, float y, float w, float h, int finger) {
    if (state_ != Playing) return;
    const float k = 2 * 1080.f / w;
    Writer out(Movement);
    send(out.fixed(now_).u32(touching).fixed(x * k).fixed(y * k).fixed(x / w).fixed(y / h).i32(finger));
}

void Link::requestPause(bool on) {
    if (state_ != Playing) return;
    pausing_ = true;
    wantPause_ = on;
    askedAt_ = now_;
    Writer w(Pause);
    send(w.u8(on));
}

void Link::quit() {
    if (state_ != Playing) return;
    quitting_ = true;
    askedAt_ = now_;
    Writer w(Quit);
    send(w.i32(++quitId_));
}

void Link::acknowledgeSync() {
    if (state_ == Playing) { Writer w(Sync); send(w.text(syncKey_)); }
    syncing_ = false;
}

void Link::waitFor(const char* key) {
    waiting_ = true;
    waitKey_ = key;
    ++waitIndex_;
    askToWait();
}

void Link::askToWait() {
    waitIn_ = kRepeat;
    Writer w(WaitRequest);
    if (state_ == Playing) send(w.text(waitKey_).i32(waitIndex_));
}

// --- the log book -----------------------------------------------------------

// Pairs of a name and a text, all separated by a bar.
void Link::setSynopsis(const std::string& s, bool translate) {
    std::vector<std::string> parts;
    for (size_t from = 0, to; from <= s.size() && !s.empty(); from = to + 1) {
        to = std::min(s.find('|', from), s.size());
        if (to > from) parts.push_back(s.substr(from, to - from));
    }
    if (parts.size() < synopsis.size() * 2) synopsis.clear();
    for (size_t i = 0; i + 1 < parts.size(); i += 2) {
        auto it = std::find_if(synopsis.begin(), synopsis.end(), [&](const Synopsis& o) { return o.key == parts[i]; });
        if (it == synopsis.end()) synopsis.push_back({parts[i + 1], parts[i], true});
        else if (translate) it->text = parts[i + 1];
    }
}

void Link::pages(Reader& in, Book b, Packet ack) {
    const uint32_t number = in.u32();
    const int locked = in.i32();
    std::vector<Entry> news;
    for (int n = in.u8(); n > 0 && in.ok; --n) {
        Entry e;
        e.id = in.u32();
        e.picture = in.u8();
        e.title = in.text();
        e.subtitle = in.text();
        e.order = in.i32();
        for (int p = in.i32(); p > 0 && in.ok; --p) e.body.push_back({in.text(), false});
        news.push_back(std::move(e));
    }
    if (!in.ok) return;
    auto& list = book[b];
    for (auto& e : news) {
        auto it = std::find_if(list.begin(), list.end(), [&](const Entry& o) { return o.id == e.id && !o.locked; });
        if (it == list.end()) {
            e.fresh = true;
            list.push_back(std::move(e));
            continue;
        }
        bool changed = false;
        for (size_t i = 0; i < e.body.size(); ++i) {
            if (i < it->body.size()) {
                if (it->body[i].text != e.body[i].text) { it->body[i].text = e.body[i].text; changed = true; }
            } else { it->body.push_back({e.body[i].text, true}); changed = true; }
        }
        it->title = e.title;
        it->subtitle = e.subtitle;
        it->fresh = it->fresh || changed;
    }
    // Entries that the players have yet to find.
    list.erase(std::remove_if(list.begin(), list.end(), [](const Entry& e) { return e.locked; }), list.end());
    for (int i = 0; i < std::min(locked, 256); ++i) {
        Entry e;
        e.id = 0xFFFF0000u + i;
        e.locked = true;
        e.picture = 0x80;
        list.push_back(e);
    }
    sort(list);
    Writer w(ack);
    send(w.u32(number));
}

void Link::sort(std::vector<Entry>& list) {
    std::stable_sort(list.begin(), list.end(), [](const Entry& a, const Entry& b) {
        if (a.locked != b.locked) return b.locked;
        if (a.fresh != b.fresh) return a.fresh;
        return a.order < b.order;
    });
}

void Link::read(Book b, int i) {
    if (i < 0 || i >= (int)book[b].size()) return;
    book[b][i].fresh = false;
    for (auto& p : book[b][i].body) p.fresh = false;
    sort(book[b]);
}

} // namespace agenda
