#include "client.hpp"

#include <algorithm>
#include <cmath>

namespace chimparty {

namespace {
constexpr int kLengths[7] = {25, 250, 500, 1000, 2000, 4000, 500}, kPhoto = 256;
const char* const kMechanics[8] = {"", "LAUNCHER", "ROTNMOVE", "TURN", "WOBBLE", "RUNNJUMP", "SWING", "TUG"};
const std::vector<int> kHold{25, 500};
}

Client::Client(World& w, kip::Discovery& finder) : Widget(w.kit), root(w.kit.make(1)), area(Kit::of(*root, 4)), w_(w) {
    for (int id : {637, 445, 415, 417, 419, 27, 34, 81, 20, 23, 18, 390, 454, 529, 617, 631, 638, 724, 137}) n(id).show(false);
    kit.clear(n(80));
    control_ = std::make_unique<ControlUi>(w_, n(80));
    wardrobe_ = std::make_unique<Wardrobe>(w_, area);
    lobby_ = std::make_unique<Lobby>(w_, *root, finder);
    lobby_->opened = [this] { n(526).show(true); n(477).show(true); n(15).show(true); };
    lobby_->help = [this] { helping(1); };

    for (int id : {526, 619, 633}) press(n(id), [this] { settings(true); }, 0);
    n(413).say(kit.say("VERSION") + " 1.2");
    press(n(440), [this] { settings(false); }, 1);
    press(n(430), [this] { overlay(454, true); }, 2);
    press(n(420), [this] { helping(1); }, 3);
    press(n(457), [this] { n(454).show(false); }, 3);
    press(n(467), [this] {
        n(454).show(false);
        n(390).show(false);
        n(617).show(false);
        n(631).show(false);
        leaving_ = true;
        w_.link.disconnect();
        proper_ = tried_ = inside_ = false;
        go(ServerSelect);
        lobby_->open(Lobby::Start);
        leaving_ = false;
    }, 2);
    press(n(547), [this] { helping(2); }, 2);
    press(n(558), [this] { helping(0); settings(false); w_.link.disconnect(); proper_ = inside_ = false; go(ServerSelect); lobby_->open(Lobby::Custom); }, 3);
    press(n(568), [this] { helping(0); }, 1);
    press(n(609), [this] { helping(0); }, 1);
    press(n(614), [this] { helping(1); }, 2);
    press(n(750), [this] { n(724).show(false); }, 5);

    Hands& b = kit.on(n(112));
    b.rank = 10;
    b.down = [this](Vec) { down(); };
    b.up = [this](Vec, bool) { up(); };
    n(126).handler = true;
    Hands& all = kit.on(n(126));
    all.rank = -1;
    all.down = b.down;
    all.up = b.up;

    press(n(49), [this] { take(); }, 10);
    press(n(55), [this] { kit.sound(0x17363019); camera(true); }, 2);
    Hands& c = kit.on(n(59));
    c.rank = 10;
    c.down = [this](Vec) { if (sent_) return; holding_ = true; kit.sound(0x4054512c); };
    c.up = [this](Vec, bool) { if (holding_) { holding_ = false; kit.hush(0x4054512c); ring_ = std::max(ring_, 0.5f); } };
    press(n(30), [this] { games(); }, 1);

    colours();
    go(ServerSelect);
    if (w_.settings.opened) lobby_->open(Lobby::Start);
    else { n(526).show(false); n(477).show(false); n(15).show(false); lobby_->open(Lobby::First); }
}

Client::~Client() { if (camera_) if (auto* c = kit.device.camera()) c->stop(); }

bool Client::over() const {
    for (int id : {390, 454, 529, 617, 631, 638, 724}) if (n(id).active) return true;
    return false;
}

void Client::colours() { kit.paint(*root, w_.link.own()); control_->colours(); before_.clear(); }

// --- the connection ---------------------------------------------------------------

void Client::opened(bool anew) {
    if (inside_ && !anew) { colours(); return; }
    inside_ = true;
    n(617).show(false);
    tried_ = false;
    proper_ = true;
    lobby_->close();
    wardrobe_->send();
    colours();
    if (shown_ == ServerSelect) go(Empty);
}

void Client::closed() {
    inside_ = false;
    if (leaving_) return;
    n(631).show(false);
    if (proper_ && !tried_) {                               // once by itself
        tried_ = true;
        overlay(617, true);
        w_.link.connect(number(w_.settings.address));       // waits for half a second
        return;
    }
    n(617).show(false);
    proper_ = false;
    go(ServerSelect);
    lobby_->open(Lobby::NotFound);
}

// --- the screens --------------------------------------------------------------------

void Client::changed() {
    if (lobby_->seen()) { if (w_.link.own() && w_.link.stage() == Link::Joined) lobby_->close(); else return; }
    const int screen = state().screen();
    if (screen != shown_) go(screen);
    if (state().on("IsServerPaused") != n(631).active) overlay(631, state().on("IsServerPaused"));
    if (shown_ == ActionButton) {
        const int m = std::clamp(state().number("CurrentGameMechanic"), 0, 7);
        const std::string& own = state().text("ActionButtonText");
        n(96).say(!own.empty() ? kit.say(own) : m ? kit.say(std::string("CLIENT_CONTROLS_") + kMechanics[m]) : "");
        n(125).say(kit.say(state().on("ShouldShowTapText") ? "CLIENT_CONTROLS_TAP" : "CLIENT_CONTROLS_HOLD"));
        usable(state().on("ActionButtonInteractable"));
        if (usable_ && state().on("ActionButtonDoAttract") && !glowed_) { glowed_ = true; kit.vibrate(kLengths[6]); glow(true); }
        special();
    }
    if (shown_ == ControlScreen) {
        const std::string& s = state().text("ControlStateJson");
        if (!s.empty()) control_->show(Json::parse(s.data(), s.size()));
    }
}

void Client::leave(int screen) {
    kit.letGo();
    switch (screen) {
        case ActionButton:
            up();
            n(81).show(false);
            break;
        case TakePicture: camera(false); n(34).show(false); break;
        case ControlScreen: control_->hide(); break;
        case ServerSelect: lobby_->close(); break;
        default: break;
    }
}

void Client::go(int screen) {
    if (screen == shown_ && screen != Empty) return;
    leave(shown_);
    const int last = shown_;
    shown_ = screen;
    n(20).show(screen == LookAtTv);
    n(23).show(screen == Wait);
    n(27).show(screen == GameList);
    n(18).show(screen == Win || screen == Lose);
    if (screen == Win) n(18).say("You won the game.");
    if (screen == Lose) n(18).say("You lost the game.");
    switch (screen) {
        case ActionButton:
            n(81).show(true);
            held_ = glowed_ = false;
            glow(false);
            // The animations begin afresh.
            kit.animate(n(112), "Normal");
            kit.animate(n(99), "Idle");
            bongo_ = coconut_ = false;
            param_ = 0;
            n(87).show(false);
            usable_ = true;
            if (state().on("ActionButtonInteractable") && state().on("ActionButtonDoAttract")) { kit.sound(0x13e9b2fe); kit.vibrate(1000); }
            break;
        case TakePicture:
            n(34).show(true);
            kit.vibrate(kLengths[6]);
            camera(true);
            break;
        case GameList: games(); break;
        case Empty: if (last == ActionButton) kit.vibrate(0); break;
        default: break;
    }
}

void Client::vibrate(const std::vector<int>& pattern, int length) {
    if (pattern.empty()) { kit.vibrate(kLengths[length >= 0 && length < 7 ? length : 6]); return; }
    // Android's patterns begin with a pause.
    std::vector<int> p(pattern.begin() + 1, pattern.end());
    int sum = 0;
    for (int ms : p) sum += ms;
    if (sum > 0) kit.vibrate(p, (float)sum / 1000);
}

// --- the big button (PressButton) ------------------------------------------------------

void Client::down() {
    if (!usable_ || held_ || shown_ != ActionButton) return;
    held_ = true;
    w_.link.send(Down, Writer().packed(0).data);
    kit.play(n(112), "Pressed");
    glow(false);
    const int m = state().number("CurrentGameMechanic");
    if (m == 1 || m == 2 || m == 3 || m == 6) kit.vibrate(kHold, 3600); else kit.vibrate(25);
}

void Client::up() {
    if (!held_) return;
    held_ = false;
    kit.play(n(112), "Button_Big_Release");
    kit.vibrate(0);
    w_.link.send(Up, Writer().packed(0).data);
}

void Client::usable(bool on) {
    if (on == usable_) return;
    if (!on) {
        up();
        for (int id : {115, 117}) if (auto* g = n(id).graphic()) { before_[id] = g->colour; g->colour = colourOf(n(112).script("PressButton")["m_DisabledColor"]); }
        kit.play(n(112), "Disabled");
        glow(false);
    } else {
        for (auto& c : before_) if (auto* g = n(c.first).graphic()) g->colour = c.second;
        kit.paint(n(112), w_.link.own());
        kit.animate(n(112), "Normal");
    }
    n(127).show(!on);
    n(128).show(!on);
    usable_ = on;
    kit.on(n(112)).deaf = !on;
}

void Client::special() {
    const bool bongo = state().on("IsInBongoTime"), coconut = state().on("IsOwningCoconut");
    const int param = state().number("GameSpecificParam");
    n(87).show(bongo);
    if (bongo && !bongo_) kit.vibrate(kLengths[6]);
    if (coconut != coconut_) kit.play(n(99), coconut ? "GotCoconut" : "LostCoconut");
    static const char* const names[4] = {"", "Bucket", "Beehive", "Pineapple"};
    if (param != param_) {
        if (param >= 1 && param <= 3) { kit.play(n(99), (std::string("Got") + names[param]).c_str()); if (param == 2) kit.vibrate(kLengths[6]); }
        else if (param_ >= 1 && param_ <= 3) kit.play(n(99), (std::string("Lost") + names[param_]).c_str());
    }
    bongo_ = bongo;
    coconut_ = coconut;
    param_ = param;
}

void Client::accept(bool down) { if (big()) { if (down) this->down(); else up(); } else { if (held_) up(); kit.push(down); } }

// --- the photograph (CustTakePictureScreen) ------------------------------------------------

void Client::ready(bool on) { Kit::enable(n(49), on); kit.on(n(49)).deaf = !on; }

void Client::camera(bool on) {
    playlink::Camera* c = kit.device.camera();
    picture_ = false;
    if (on) {
        sent_ = holding_ = false;
        ring_ = 0;
        side_ = 0;
        frame_.clear();
        if (c && !camera_) { c->start(); camera_ = true; }
        ready(false);                                       // for a second, unless there is a picture before
        kit.later(&photo_, 1, [this] { ready(true); });
    } else {
        kit.forget(&photo_);
        if (c && camera_) c->stop();
        camera_ = false;
    }
    n(44).show(on);
    n(47).show(on);
    n(53).show(false);
    n(42).show(false);
    if (n(45).image) n(45).image->colour.a = 0;
}

void Client::watch() {
    playlink::Camera* c = kit.device.camera();
    if (!camera_ || !c || c->failed() || picture_ || !c->frame(frame_)) return;
    side_ = (int)std::lround(std::sqrt((double)frame_.size()));
    if (side_ < 8) { side_ = 0; return; }
    auto px = playlink::resized(frame_, side_, std::min(side_, kit.device.phone() ? 480 : 240), true);
    const int small = (int)std::lround(std::sqrt((double)px.size()));
    n(44).mask = false;                                     // the picture has the shape already
    if (n(44).image) n(44).image->colour.a = 0;
    if (auto& i = n(45).image) { i->own = kit.shaped("live", std::move(px), small); i->colour = Colour(); }
    ready(true);
}

void Client::face(const Bytes& jpeg) {
    n(42).show(true);
    n(42).mask = false;
    if (n(42).image) n(42).image->colour.a = 0;
    if (auto& i = n(43).image) { i->own = kit.photo("own", jpeg); i->colour = Colour(); }
}

void Client::take() {
    if (shown_ != TakePicture || picture_) return;
    kit.sound(0x78eac155);
    if (side_) photo_ = playlink::toJpeg(playlink::resized(frame_, side_, kPhoto, true), kPhoto, kPhoto);
    else {                                                  // no camera: the picture that the app has for this
        std::vector<uint32_t> px;
        int w = 0, h = 0;
        if (kit.pixels("selfie", px, w, h) && w == h && w > 0) {
            for (auto& p : px) p |= 0xFF000000u;
            photo_ = playlink::toJpeg(w == kPhoto ? px : playlink::resized(px, w, kPhoto, false), kPhoto, kPhoto);
        } else photo_ = playlink::toJpeg(std::vector<uint32_t>(kPhoto * kPhoto, 0xFF606060u), kPhoto, kPhoto);
    }
    camera(false);
    picture_ = true;
    face(photo_);
    n(53).show(true);
}

void Client::ring(float dt) {
    if (shown_ != TakePicture) return;
    if (holding_) {
        if ((ring_ += dt / 0.5f) >= 1) {
            ring_ = 1;
            holding_ = false;
            sent_ = true;
            kit.hush(0x4054512c);
            kit.sound(0x17363019);
            w_.link.send(Photo, Writer().bytes(photo_).data);
        }
    } else if (!sent_) ring_ = std::max(0.f, ring_ - dt / 0.5f);
    if (auto* a = kit.animator(n(64))) { a->speed = 0; a->at(std::min(ring_, 0.999f)); }
}

// --- all games (WrapClientEnabledGamesUI) -------------------------------------------------

void Client::games() {
    kit.clear(n(29));
    n(29).at[1] = 0;
    n(30).show(false);
    std::vector<std::pair<int, const Json*>> all;
    int id = 0;
    for (auto& g : kit.lasting("Games").items()) { if (!g["disabled"].asInt() && g["VisibleOnClient"].asInt()) all.push_back({id, &g}); ++id; }
    std::stable_sort(all.begin(), all.end(), [](auto& a, auto& b) { return (*a.second)["OrderInGameList"].asInt() < (*b.second)["OrderInGameList"].asInt(); });
    for (auto& g : all) {
        Node& b = kit.add(n(29), 772);
        b.element.on = true;
        b.element.v[3] = 400;
        Kit::of(b, 777).say(kit.say((*g.second)["displayName"].asString()));
        press(b, [this, id = g.first] { kit.later(&frame_, 0, [this, id] { themes(id); }); }, 2);
    }
}

void Client::themes(int game) {
    const auto& all = kit.lasting("Games").items();
    if (game < 0 || game >= (int)all.size()) return;
    std::vector<int> some;
    for (auto& t : all[(size_t)game]["themes"].items()) if (t.items().size() > 2 && !t.items()[1].asInt()) some.push_back(t.items()[0].asInt());
    const auto load = [this, game](int theme) { w_.link.send(LoadScene, Writer().packed((uint32_t)game).packed((uint32_t)theme).packed(0).data); };
    if (some.size() < 2) { load(some.empty() ? 0 : some[0]); return; }
    static const char* const names[6] = {"", "Jungle", "Haunted", "Alien", "Pirate", "Wizard"};
    kit.clear(n(29));
    n(29).at[1] = 0;
    n(30).show(true);
    for (int t : some) {
        Node& b = kit.add(n(29), 772);
        b.element.on = true;
        b.element.v[3] = 400;
        Kit::of(b, 777).say(t > 0 && t < 6 ? names[t] : "?");
        press(b, [load, t] { load(t); }, 2);
    }
}

// --- what lies over the screens ------------------------------------------------------------

void Client::settings(bool on) {
    n(430).show(w_.link.stage() == Link::Joined || n(617).active);
    n(420).show(w_.link.stage() != Link::Joined);
    if (on) wardrobe_->close();
    overlay(390, on);
    if (!on) n(454).show(false);
}

void Client::helping(int page) {
    overlay(529, page > 0);
    n(531).show(page == 1);
    n(573).show(page == 2);
}

bool Client::back(bool down) {
    if (!down) { control_->backButton(false); return true; }
    const auto quiet = [this] { kit.sound(0x311c2539); return true; };
    if (n(724).active) { n(724).show(false); return quiet(); }
    if (n(529).active) { helping(n(573).active ? 1 : 0); return quiet(); }
    if (n(454).active) { n(454).show(false); return quiet(); }
    if (n(390).active) { settings(false); return quiet(); }
    if (wardrobe_->back()) return quiet();
    if (n(617).active || n(631).active) return true;
    if (lobby_->seen()) return lobby_->back() ? quiet() : false;
    if (shown_ == ControlScreen) { if (!control_->back()) control_->backButton(true); }
    return true;
}

void Client::tick(float dt) {
    lobby_->tick(dt);
    control_->tick(dt);
    wardrobe_->tick(dt);
    if (shown_ == TakePicture) { watch(); ring(dt); }
    if ((wifi_ += dt) >= 2) {                               // NoWiFiPanel
        wifi_ = 0;
        const bool off = !kit.device.wifi();
        if (off != offline_) { offline_ = off; overlay(724, off); }
    }
}

} // namespace chimparty
