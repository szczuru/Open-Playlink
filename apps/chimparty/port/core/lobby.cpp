#include "lobby.hpp"

#include <algorithm>
#include <cstdio>

namespace chimparty {

// Sony's library ends its search by itself; for how long it looks is not known from the app.
static constexpr float kSearch = 10, kOthers = 1.5f;

std::string address(uint32_t ip) {
    char b[20];
    std::snprintf(b, sizeof b, "%u.%u.%u.%u", ip >> 24, ip >> 16 & 255, ip >> 8 & 255, ip & 255);
    return b;
}

uint32_t number(const std::string& ip) {
    unsigned v[4];
    char rest;
    if (std::sscanf(ip.c_str(), "%u.%u.%u.%u%c", v, v + 1, v + 2, v + 3, &rest) != 4) return 0;
    for (unsigned x : v) if (x > 255) return 0;
    return v[0] << 24 | v[1] << 16 | v[2] << 8 | v[3];
}

void Widget::press(Node& n, Call f, int rank) {
    const uint32_t sound = (uint32_t)n.script("PlayButtonSounds")["m_ClientclickSfx"].asInt();
    Hands& h = kit.on(n);
    Node* b = &n;
    const auto show = [this, b](bool down) {
        if (!b->moves || b->moves->values.count("Normal")) return;          // those follow the state of the button
        const std::string end = down ? "Press" : "Normal";
        for (auto& s : b->moves->steps) if (s.name.size() > end.size() && s.name.compare(s.name.size() - end.size(), end.size(), end) == 0) kit.animate(*b, s.name.c_str());
    };
    h.rank = rank;
    h.down = [show](Vec) { show(true); };
    h.up = [show](Vec, bool) { show(false); };
    h.click = [this, sound, f = std::move(f)] {
        static const std::map<uint32_t, uint32_t> kSounds{{389427225, 0x17363019}, {823928121, 0x311c2539}, {451758933, 0x1aed4b55}};
        if (sound) kit.sound(kSounds.count(sound) ? kSounds.at(sound) : sound);
        if (f) f();
    };
}

Lobby::Lobby(World& w, Node& root, kip::Discovery& finder) : Widget(w.kit), w_(w), root_(root), finder_(finder) {
    press(n(337), [this] { go(Second); }, 5);
    press(n(376), [this] { go(First); }, 1);
    press(n(382), [this] {
        w_.settings.opened = true;
        kit.device.remember();
        if (opened) opened();
        go(Searching);
    }, 5);
    press(n(147), [this] { go(Searching); }, 5);
    press(n(159), [this] { go(Custom); }, 1);
    press(n(251), [this] { join(w_.settings.address); }, 3);
    press(n(260), [this] { if (help) help(); }, 2);
    press(n(269), [this] { go(Start); }, 1);
    press(n(214), [this] { join(w_.settings.address); }, 4);
    press(n(138), [this] { back(); }, 0);
    n(192).handler = true;
    kit.click(n(192), [this] { type(); }, 2);
}

Lobby::~Lobby() { finder_.stop(); }

void Lobby::go(Panel p) {
    panel_ = p;
    timer_ = since_ = 0;
    n(307).show(p == First || p == Second);
    n(308).show(p == First);
    n(344).show(p == Second);
    const std::pair<int, Panel> all[] = {{143, Start}, {155, Searching}, {224, NotFound}, {177, Custom}, {276, Selection}, {285, Connecting}};
    for (auto& a : all) n(a.first).show(a.second == p);
    n(138).show(p == Searching || p == Custom || p == Selection || p == Connecting);
    if (p == Searching) { consoles_.clear(); finder_.start(); } else finder_.stop();
    if (p == Custom) { n(195).say(w_.settings.address); n(194).show(w_.settings.address.empty()); }
}

void Lobby::join(const std::string& to, bool aloud) {
    const uint32_t ip = number(to);
    if (aloud) kit.sound(0x17363019);
    if (!ip) { go(NotFound); return; }                      // the original tries, in vain
    w_.settings.address = to;
    kit.device.remember();
    w_.link.connect(ip);
    go(Connecting);
}

void Lobby::type() {
    if (panel_ == None || panel_ == First || panel_ == Second || panel_ == Connecting) return;
    if (panel_ != Custom) go(Custom);
    kit.device.ask({kit.say("CLIENT_LOBBY_ENTER_IP"), w_.settings.address, 15, true}, [this](const std::string& s) {
        w_.settings.address = s;
        n(195).say(s);
        n(194).show(s.empty());
        kit.device.remember();
        if (kit.pad) join(s);
    });
}

void Lobby::rows() {
    go(Selection);
    std::sort(consoles_.begin(), consoles_.end(), [](auto& a, auto& b) { return a.name < b.name; });
    kit.clear(n(279));
    n(279).at[1] = 0;
    for (auto& c : consoles_) {
        Node& b = kit.add(n(279), 772);
        b.element.on = true;
        b.element.v[3] = n(137).script("ServerSelect")["m_ButtonPreferredHeight"].asFloat(360);
        Kit::of(b, 777).say(c.name);
        const std::string to = address(c.ip);
        press(b, [this, to] { join(to); }, 3);
    }
}

void Lobby::tick(float dt) {
    if (panel_ != Searching) return;
    timer_ += dt;
    for (const kip::Console& c : finder_.consoles())
        if (c.awake && std::none_of(consoles_.begin(), consoles_.end(), [&](auto& o) { return o.ip == c.ip; })) { consoles_.push_back(c); since_ = timer_; }
    if (consoles_.empty()) { if (timer_ > kSearch) go(NotFound); return; }
    if (timer_ < since_ + kOthers) return;
    if (consoles_.size() == 1) join(address(consoles_[0].ip)); else rows();
}

bool Lobby::back() {
    switch (panel_) {
        case Second: go(First); return true;
        case Searching: case Custom: case Selection: case NotFound: w_.link.disconnect(); go(Start); return true;
        case Connecting: w_.link.disconnect(); go(Searching); return true;
        default: return false;
    }
}

} // namespace chimparty
