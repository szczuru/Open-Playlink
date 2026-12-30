#include "lobby.hpp"

#include <algorithm>
#include <cstdio>

namespace frantics {

static std::string address(uint32_t ip) {
    char b[20];
    std::snprintf(b, sizeof b, "%u.%u.%u.%u", ip >> 24, ip >> 16 & 255, ip >> 8 & 255, ip & 255);
    return b;
}

Lobby::Lobby(World& w, kip::Discovery& finder) : Widget(w.kit), root(w.kit.make(1)), area(Kit::of(*root, 4)), w_(w), finder_(finder) {
    kit.paint(*root, nullptr);
    n(243).show(false);
    n(12).say(root->script("ServerSelect")["m_EULegalText"].asString());
    pages_ = std::make_unique<Pages>(w, n(111));
    n(111).show(false);
    settings_ = std::make_unique<SettingsPanel>(w, area, false);
    settings_->closed = [this] { n(227).show(true); };
    wifi_ = std::make_unique<NoWifi>(kit, area);
    join_ = std::make_unique<Press>(kit, n(59));
    join_->up = [this] { if (!consoles_.empty()) join(address(consoles_[0].ip)); };
    retry_ = std::make_unique<Press>(kit, n(75));
    retry_->up = [this] { consoles_.clear(); go(custom_ ? Custom : List); };
    kit.click(n(33), [this] { go(w_.settings.taught ? List : Teaching); }, 5);
    kit.click(n(49), [this] { kit.sound(0x17363019); go(Custom); }, 1);
    kit.click(n(82), [this] { kit.sound(0x5197cdf9); go(Opening); }, 1);
    kit.click(n(101), [this] { join(w_.settings.address); }, 4);
    n(97).handler = true;
    kit.click(n(97), [this] { type(); }, 2);
    kit.click(n(227), [this] { settings_->open(); n(227).show(false); }, -1);
    kit.click(n(233), [this] { back(); }, -1);
    kit.click(n(247), [this] { kit.sound(0x5197cdf9); n(243).show(false); }, 9);
    go(Loading);
}

Lobby::~Lobby() { finder_.stop(); }

void Lobby::go(Panel p) {
    kit.forget(this);
    root->show(p != Gone);
    const std::pair<int, Panel> all[] = {{9, Loading}, {14, Opening}, {111, Teaching}, {39, List}, {70, Failed}, {86, Connecting}, {90, Connected}, {94, Custom}};
    for (auto& a : all) if (a.first != 111 || p != Teaching) n(a.first).show(a.second == p);
    panel_ = p;
    timer_ = 0;
    n(6).show(p == Failed || p == Connecting || p == Connected);
    for (int i : {221, 222}) n(i).show(false);
    n(223).show(p != Loading && p != Opening);
    n(218).show(p == List || p == Connected);
    n(231).show(p != Loading && p != Opening && p != Teaching && p != Connected);
    top(p != Teaching);
    if (p == List || p == Teaching) finder_.start(); else finder_.stop();
    switch (p) {
        case Opening: consoles_.clear(); shown_.clear(); break;
        case Teaching: pages_->begin([this] { go(List); }); kit.sound(0x17363019); break;
        case List:
            custom_ = false;
            kit.sound(0x17363019);
            bar(false);
            shown_.clear();
            if (!kit.device.wifi()) wifi_->open();
            found();
            break;
        case Custom:
            custom_ = true;
            n(107).show(true);
            n(100).say(w_.settings.address);
            n(99).show(w_.settings.address.empty());
            kit.enable(n(101), true);
            break;
        case Connected:
            n(219).say(kit.say("SIGNUP_Connected"));
            n(222).show(true);
            bar(true);
            // Three seconds, then the bar goes; the minigame is shown when it is there.
            kit.later(this, 3, [this] { bar(false); kit.later(this, 1.5f, [this] { custom_ = false; if (loaded_) go(Gone); else timer_ = 1; }); });
            break;
        case Gone: settings_->close(); n(227).show(true); break;
        default: break;
    }
}

void Lobby::join(const std::string& to) {
    unsigned v[4];
    char rest;
    if (std::sscanf(to.c_str(), "%u.%u.%u.%u%c", v, v + 1, v + 2, v + 3, &rest) != 4) return;
    for (unsigned x : v) if (x > 255) return;
    w_.settings.address = to;
    kit.device.remember();
    kit.sound(0x17363019);
    loaded_ = false;
    w_.link.connect(v[0] << 24 | v[1] << 16 | v[2] << 8 | v[3]);
    go(Connecting);
}

void Lobby::type() {
    if (panel_ != Custom) { if (panel_ == Opening || panel_ == List || panel_ == Failed) go(Custom); else return; }
    n(107).show(false);
    kit.device.ask({kit.say("SIGNUP_EnterIP"), w_.settings.address, 15, true}, [this](const std::string& s) {
        w_.settings.address = s;
        n(100).say(s);
        n(99).show(s.empty());
        kit.device.remember();
        if (kit.pad) join(s);
    });
}

void Lobby::closed(int reason) {
    if (panel_ == Loading || panel_ == Opening) return;
    if (reason == Link::OtherVersion) { go(custom_ ? Custom : List); n(243).show(true); return; }
    go(Failed);
}

void Lobby::level(bool loaded) {
    loaded_ = loaded;
    if (panel_ == Connecting) go(Connected);
    if (panel_ == Connected && timer_ > 0 && loaded_) go(Gone);
}

void Lobby::open() { consoles_.clear(); go(List); }

void Lobby::rows() {
    std::vector<std::string> now;
    for (auto& c : consoles_) now.push_back(c.name + address(c.ip));
    if (now == shown_) return;
    shown_ = now;
    kit.clear(n(44));
    for (auto& c : consoles_) {
        Node& b = kit.add(n(44), 1106);
        b.element.on = true;
        b.element.v[3] = root->script("ServerSelect")["m_ButtonPreferredHeight"].asFloat(360);
        Kit::of(b, 1110).say(c.name);
        const std::string to = address(c.ip);
        kit.click(b, [this, to] { join(to); }, 3);
    }
}

void Lobby::found() {
    // A console once found stays until the list is left, as in the original.
    for (const kip::Console& c : finder_.consoles())
        if (c.awake && std::none_of(consoles_.begin(), consoles_.end(), [&](auto& o) { return o.ip == c.ip; })) consoles_.push_back(c);
    const int count = (int)consoles_.size();
    n(54).show(count == 0);
    n(58).show(count == 1);
    n(40).show(count > 1);
    if (!count) return;
    timer_ = 0;
    n(219).say(kit.say("SIGNUP_GameFound"));
    bar(true);
    if (count > 1) rows();
}

void Lobby::tick(float dt) {
    settings_->tick(dt);
    if (panel_ == Loading && (timer_ += dt) > 2) go(Opening);
    if (panel_ == Teaching) pages_->tick(dt);
    if (panel_ == List) {
        found();
        if (consoles_.empty() && (timer_ += dt) >= kit.flow()["WaitClientFailConnectTime"].asFloat(30)) {
            n(39).show(false);
            n(70).show(true);
            panel_ = Failed;
            finder_.stop();
        }
    }
}

bool Lobby::back() {
    if (n(243).active) { n(243).show(false); return true; }
    if (wifi_->back() || settings_->back()) return true;
    switch (panel_) {
        case Opening: return false;
        case Teaching: go(Opening); return true;
        case List: case Failed: kit.sound(0x5197cdf9); go(Opening); return true;
        case Custom: case Connecting: w_.link.disconnect(); consoles_.clear(); go(List); return true;
        default: return true;
    }
}

bool Lobby::step(int dx, int) {
    if (settings_->isOpen()) return dx && settings_->turn(dx);
    return panel_ == Teaching && dx && pages_->turn(dx);
}

} // namespace frantics
