// Conversation with the game on the PS4: the phone's side of the original protocol (ASocketConnection of libUE4.so).
// docs/PROTOCOL.md describes the packets.
#pragma once
#include "../../../knowledge-is-power/port/core/transport.hpp"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace agenda {

struct Colour { float r = 1, g = 1, b = 1, a = 1; };

// --- packets ----------------------------------------------------------------

enum Packet : uint32_t {
    Broadcast, Heartbeat, Connect, Handshake, Diagnostic, Transition, Sync, WaitRequest, WaitResponse, Ping,
    Movement = 1000, Takeover = 1002, Status, Agenda, AgendaAck, Prediction, PredictionAck, InitialData, InitialReply,
    Pause, PauseReply, Quit, QuitReply, Role, RoleAck, Trust, TrustAck, Biography, BiographyAck, Ripple, RippleAck, Clue, ClueAck,
    Language, LanguageAck, ClearLogBook, ClearLogBookAck, GameId = 2000, GameEnd
};

// Little endian numbers behind a header of type + 1000 and total length.
class Writer {
public:
    explicit Writer(uint32_t type) { u32(type + 1000); u32(0); }
    Writer& u8(uint8_t v) { out_.push_back(v); return *this; }
    Writer& u32(uint32_t v) { for (int i = 0; i < 4; ++i) out_.push_back((uint8_t)(v >> 8 * i)); return *this; }
    Writer& i32(int32_t v) { return u32((uint32_t)v); }
    Writer& fixed(float v) { return i32((int32_t)(v * 4096.f)); }
    Writer& colour(const Colour& c) { return i32((int)(c.r * 1024)).i32((int)(c.g * 1024)).i32((int)(c.b * 1024)).i32((int)(c.a * 1024)); }
    Writer& text(const std::string& s) { u32((uint32_t)s.size()); out_.insert(out_.end(), s.begin(), s.end()); return *this; }
    const std::vector<uint8_t>& bytes() {
        for (int i = 0; i < 4; ++i) out_[4 + i] = (uint8_t)(out_.size() >> 8 * i);
        return out_;
    }
private:
    std::vector<uint8_t> out_;
};

// Reading past the end gives zeros and clears `ok`.
class Reader {
public:
    Reader(const uint8_t* p, size_t n) : p_(p), n_(n) {
        const uint32_t head = u32(), length = u32();
        ok = ok && head >= 1000 && length >= 8 && length <= n;
        type = head - 1000;
        if (ok) n_ = length;
    }
    bool ok = true;
    uint32_t type = 0;
    uint8_t u8() { return need(1) ? p_[at_++] : 0; }
    bool flag() { return u8() == 1; }
    uint32_t u32() {
        if (!need(4)) return 0;
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) v |= (uint32_t)p_[at_++] << 8 * i;
        return v;
    }
    int32_t i32() { return (int32_t)u32(); }
    float fixed() { return i32() / 4096.f; }
    Colour colour() { Colour c; c.r = i32() / 1024.f; c.g = i32() / 1024.f; c.b = i32() / 1024.f; c.a = i32() / 1024.f; return c; }
    std::string text() {
        const uint32_t n = u32();
        if (!need(n)) return {};
        std::string s((const char*)p_ + at_, n);
        at_ += n;
        while (!s.empty() && !s.back()) s.pop_back();
        return s;
    }
private:
    bool need(size_t n) { if (n > n_ - at_) { ok = false; at_ = n_; } return ok; }
    const uint8_t* p_;
    size_t n_, at_ = 0;
};

// --- what the game has told -------------------------------------------------

struct Seat { Colour colour; bool free = false; std::string player, id; };
struct Server { std::string name, game; std::vector<Seat> seats; uint32_t ip = 0; float timeout = 0; };

// Offered: to be chosen now. Settled: the PS4 knows about the choice of an earlier session, or that there was none.
enum class Choice : uint8_t { Offered, Chosen, None, Settled };

struct Card { uint32_t id = 0; std::string title, text, difficulty; int value = 0; uint8_t picture = 0; Colour colour; };
struct Deck {
    Choice status = Choice::None;
    int chosen = -1, last = -1;
    std::vector<Card> cards;
    bool offered() const { return status == Choice::Offered; }
    bool held() const { return status == Choice::Chosen && chosen >= 0 && chosen < (int)cards.size(); }
    const Card* card(int i) const { return i >= 0 && i < (int)cards.size() ? &cards[i] : nullptr; }
    const Card* current() const { return card(chosen); }
};

struct Paragraph { std::string text; bool fresh = false; };
struct Entry { uint32_t id = 0; int order = 0; bool fresh = false, locked = false; uint8_t picture = 0; std::string title, subtitle; std::vector<Paragraph> body; };
struct Synopsis { std::string text, key; bool fresh = true; };
enum Book { Biographies, Ripples, Clues };

class Link {
public:
    enum State { Idle, Scanning, Connecting, Playing, Loading, Lost };

    // `beacons` is bound to the port of the broadcasts, `talk` to that of the answers.
    Link(kip::IUdp& beacons, kip::IUdp& talk) : beacons_(beacons), talk_(talk) {}

    std::string playerName, id;                 // id: made once and kept with the settings
    uint32_t machine[4] = {};
    std::string language;                       // set by the PS4, like "pl-PL"
    std::function<void(const std::string&)> log;

    void open();
    // Besides waiting for broadcasts, asks for them: some networks do not let them through.
    void search(uint32_t ownIp, uint32_t mask, uint32_t extra = 0) { own_ = ownIp; mask_ = mask; extra_ = extra; }
    void tick(float dt);

    // --- finding a game ---
    const std::vector<Server>& servers() const { return servers_; }
    bool choose(int server);
    const Server& server() const { return server_; }
    bool known(int server) const;               // this device has a seat there already
    bool take(int seat);
    void reconnect();
    void cancel();                              // stops looking for the last game
    bool connected() const { return (state_ == Playing || state_ == Loading) && !introducing_; }
    bool canList() const { return state_ == Idle || state_ == Scanning || state_ == Lost; }
    State state() const { return state_; }
    void leave();

    // --- the game ---
    int score = 0;
    uint32_t takeovers = 0;
    bool interact = false, mayTakeOver = false, hasTakenOver = false, showScore = false, showPause = false, hasAgenda = false;
    std::string hint, hintTitle;
    uint8_t hintPicture = 0, pause = 0;
    bool canTakeOver() const { return takeovers && mayTakeOver; }
    void takeOver();
    void move(bool touching, float x, float y, float w, float h, int finger);  // of a screen of w x h
    void requestPause(bool on);
    void quit();

    // The hidden agenda.
    std::string agendaTitle, agendaText;
    int agendaValue = 0;
    uint8_t agendaPicture = 0;
    bool newAgenda() const { return agenda_ && agenda_ != lastAgenda_; }
    bool agendaKnown() const { return agenda_ && agenda_ == lastAgenda_ && agendaStatus_ != 3; }
    void acknowledgeAgenda();

    Deck predictions, roles, trust;
    void choosePrediction(int i) { chooseCard(predictions, i, PredictionAck); }
    void chooseRole(int i) { chooseCard(roles, i, RoleAck); }
    void chooseTrust(int i) { chooseCard(trust, i, TrustAck); }
    void resetCards();

    // Waiting until all players are ready.
    bool syncing() const { return syncing_; }
    void acknowledgeSync();
    void waitFor(const char* key);
    bool waiting() const { return waiting_; }

    // The log book.
    std::vector<Entry> book[3];
    std::vector<Synopsis> synopsis;
    bool fresh(Book b) const { for (auto& e : book[b]) if (e.fresh) return true; return false; }
    bool anythingFresh() const { return fresh(Biographies) || fresh(Ripples) || fresh(Clues); }
    void read(Book b, int entry);
    void readSynopsis() { for (auto& s : synopsis) s.fresh = false; }

private:
    void send(Writer& w, int port);
    void send(Writer& w) { send(w, port_); }
    void ping(float dt);
    void connect(int seat);
    void disconnect();
    void handle(Reader& in, uint32_t ip);
    void beacon(Reader& in, uint32_t ip);
    void status(Reader& in);
    void agenda(Reader& in);
    void cards(Reader& in, Deck& d, Packet ack);
    void initial(Reader& in);
    void pages(Reader& in, Book b, Packet ack);
    void setSynopsis(const std::string& s, bool translate);
    void chooseCard(Deck& d, int i, Packet ack);
    void acknowledgeCard(Deck& d, Packet ack);
    void introduce();
    void askToWait();
    static void sort(std::vector<Entry>& list);
    void note(const std::string& s) { if (log) log(s); }

    kip::IUdp& beacons_;
    kip::IUdp& talk_;
    uint32_t own_ = 0, mask_ = 0, extra_ = 0, next_ = 0;
    float pingIn_ = 0;
    std::vector<uint8_t> buffer_;
    std::vector<Server> servers_;
    Server server_;
    State state_ = Idle;
    int seat_ = 0, retries_ = 0, port_ = 8891;
    float now_ = 0, triedAt_ = 0, beatSent_ = 0, beatHeard_ = 0, introducedAt_ = 0, askedAt_ = 0, waitIn_ = 0;
    bool introducing_ = false, pausing_ = false, wantPause_ = false, quitting_ = false, syncing_ = false, waiting_ = false;
    int quitId_ = 0, waitIndex_ = 0;
    std::string syncKey_, waitKey_;
    uint32_t agenda_ = 0, lastAgenda_ = 0;
    uint8_t agendaStatus_ = 0, goalStatus_ = 0;
};

} // namespace agenda
