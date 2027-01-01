#include "client.hpp"

namespace melbits {

using playlink::Button;
static const int kScreens[] = {Lobby::Screen, Menu::Screen, Panels::Pause, Selector::Screen, Controls::Screen, Panels::Face, Panels::Waiting, Panels::Continue, Panels::Accept};

Client::Client(World& w) : world_(w), lobby_(w), menu_(w), panels_(w), profile_(w), selector_(w), controls_(w), viruses_(w, controls_) {
    Kit& k = w.kit;
    // Screens for what the port leaves out: statistics, the scanner of QR codes, questions about the camera.
    for (int id : {1083, 1120, 1135}) k.show(id, false);
    k.swiped = [this](bool next) {
        if (viruses_.on()) return;
        if (lobby_.taught()) lobby_.swipe(next);
        else if (menu_.shown()) menu_.swipe(next);
        else if (selector_.shown() && !world_.covered()) selector_.next(next);
    };
    w.covered = [this] { return lobby_.over() || profile_.shown() || lobby_.first(); };
    k.scene = [this](const Rect&) { selector_.draw(); viruses_.draw(); };
    show(Lobby::Screen);
}

void Client::show(int root) {
    Kit& k = world_.kit;
    for (int id : kScreens) k.show(id, id == root);
    if (screen_ != root) { k.letGo(); k.focus(nullptr); }
    screen_ = root;
    k.lie(root == Controls::Screen && controls_.two());
}

void Client::hideOverlays() {
    lobby_.hide();
    profile_.close();
}

void Client::closed() {
    hideOverlays();
    viruses_.off();
    controls_.clear();
    selector_.reset();
    menu_.reset();
    show(Lobby::Screen);
    if (kicked_) lobby_.start("IDS_APP_CONNECT_FAIL", "IDS_APP_CONNECT_BUTTON");
    else {
        lobby_.start("IDS_APP_DISCONNECTION", "IDS_APP_RECON_BUTTON");
        lobby_.connect();
    }
    kicked_ = false;
}

void Client::wake() {
    // The way to the PS4 is found again by itself, if there was one.
    world_.kit.letGo();
    world_.link.slept();
}

void Client::paint() {
    for (int root : {(int)Panels::Face, (int)Panels::Waiting, (int)Panels::Continue, (int)Panels::Accept, (int)Selector::Screen, (int)Profile::Screen}) {
        const auto& extra = world_.kit[root].extra;
        if (!extra) continue;
        for (auto& s : extra->members()) for (const char* list : {"coloredImages", "coloredTexts"}) world_.kit.paint(s.second[list], world_.colour);
    }
}

void Client::heard(const Link::Event& e) {
    switch (e.type) {
        case Link::Event::Opened:
            lobby_.joined();
            world_.link.send(DeviceInfo, Writer().packed(0).u8(world_.kit.device.moves()).packed(world_.id).data);
            break;
        case Link::Event::Closed: closed(); break;
        case Link::Event::Failed: show(Lobby::Screen); lobby_.failed(e.failure); break;
        case Link::Event::Message: message(e.message, e.data); break;
    }
}

void Client::message(int id, const Bytes& data) {
    Kit& k = world_.kit;
    Reader r(data);
    switch (id) {
        case PlayerIndex: {
            world_.index = (int)r.packed();
            const auto colour = [&r] { Colour c; c.r = r.real(); c.g = r.real(); c.b = r.real(); c.a = r.real(); return c; };
            world_.colour = colour();
            world_.add = colour();
            const bool ask = r.u8() != 0, first = r.u8() != 0;
            if (!r.good()) break;
            paint();
            profile_.changed();
            if (ask) profile_.open(first);
            break;
        }
        case ShowMelbitsMenu: {
            const std::string s = r.string();
            const bool first = r.u8() != 0;
            menu_.state(Json::parse(s), first);
            show(Menu::Screen);
            break;
        }
        case IntroState: menu_.intro((int)r.packed()); break;
        case ShowWaitingScreen: panels_.waiting(r.u8() != 0, "", ""); show(Panels::Waiting); break;
        case ShowWaitingScreenInfo: {
            const bool tv = r.u8() != 0;
            const std::string text = r.string(), info = r.string();
            panels_.waiting(tv, text, info);
            show(Panels::Waiting);
            break;
        }
        case StartGame: {
            const std::string roles = r.string();
            const bool master = r.u8() != 0;
            viruses_.off();
            controls_.start(roles, master);
            selector_.reset();
            show(Controls::Screen);
            hideOverlays();
            break;
        }
        case LevelStatus: {
            const int status = r.i32();
            const bool finished = r.u8() != 0, melbit = r.u8() != 0;
            viruses_.off();
            panels_.status(status, finished, melbit);
            show(Panels::Face);
            hideOverlays();
            break;
        }
        case ShowMelbitSelector: {
            const bool ready = r.u8() != 0, master = r.u8() != 0;
            std::vector<uint32_t> all;
            readList(r, all);
            const bool was = selector_.shown();
            selector_.open(ready, master, all);
            show(Selector::Screen);
            if (!was) selector_.opened();
            break;
        }
        case MelbitSkin: {
            Dna d;
            if (!readDna(r, d)) break;
            selector_.skin(d, (int)r.packed());
            break;
        }
        case ShowPauseScreen: {
            const bool wait = r.u8() != 0;
            if (wait) { panels_.waitingForPause(); show(Panels::Waiting); }
            else { panels_.pause(Json::parse(r.string())); show(Panels::Pause); }
            break;
        }
        case ShowContinuePlaying: { const int n = (int)r.packed(); panels_.left(n, r.u8() != 0); show(Panels::Continue); break; }
        case ShowAcceptMaster: show(Panels::Accept); break;
        case DeadFeedback: k.vibrate((int)std::min<uint64_t>(r.packed(), 5000)); break;
        case NotAllowed: kicked_ = true; world_.link.disconnect(); if (kicked_) closed(); break;
        case VirusAccelStart: if (viruses_.kind() != Viruses::Shaken) viruses_.start(Viruses::Shaken); break;
        case VirusTapStart1: viruses_.start(Viruses::Hit); break;
        case VirusVoxelStart: if (viruses_.kind() != Viruses::Snot) viruses_.start(Viruses::Snot); break;
        case VirusSoundAll: k.sound("app_virus_alarm"); break;
        case FinishVirus: case PassVirus: viruses_.stop(); break;
        case Welcome: break;
        default: k.device.note("message " + std::to_string(id) + " of " + std::to_string(data.size()) + " bytes");
    }
    if (!r.good()) k.device.note("message " + std::to_string(id) + " is too short");
}

void Client::tick(float dt) {
    // As the picture is held: a phone is turned to the left when two controls lie beside each other.
    if (felt_) {
        playlink::Motion m = motion_;
        const int turned = world_.kit.device.phone() ? 1 : world_.kit.device.turned();
        if (world_.kit.lies() && turned)
            for (int i = 0; i < 2; ++i) {
                const float* from = i ? motion_.acceleration : motion_.gravity;
                float* to = i ? m.acceleration : m.gravity;
                to[0] = turned == 1 ? -from[1] : from[1];
                to[1] = turned == 1 ? from[0] : -from[0];
            }
        world_.motion = m;
        float far = 0;
        for (int i = 0; i < 3; ++i) {
            slow_[i] += (motion_.acceleration[i] - slow_[i]) * std::min(1.f, dt);
            const float d = motion_.acceleration[i] - slow_[i];
            far += d * d;
        }
        world_.shaking = far >= 1.21f;
    } else world_.shaking = false;

    lobby_.tick(dt);
    menu_.tick(dt, world_.shaking || spun_);
    panels_.tick(dt);
    profile_.tick(dt);
    if (selector_.shown() && world_.kit.pad) { selector_.turn(right_[0] != 0 || right_[1] != 0 ? right_[0] : left_[0], right_[1], dt); }
    selector_.tick(dt);
    controls_.tick(dt);
    viruses_.tick(dt);
    spun_ = false;
}

// --- the buttons of a console ----------------------------------------------------------

Client::Place Client::place() const {
    if (lobby_.taught()) return Tuto;
    if (world_.covered()) return lobby_.first() ? Start : Other;
    if (viruses_.on()) return Virus;
    if (controls_.shown()) return Game;
    if (selector_.shown()) return selector_.wardrobe() ? Wardrobe : Choice;
    if (panels_.won()) return Won;
    return screen_ == Lobby::Screen ? Start : Other;
}

void Client::game(Button b, bool down) {
    const bool two = controls_.two();
    switch (b) {
        case Button::Accept: controls_.press(two ? 1 : 0, down); break;
        case Button::LeftShoulder: controls_.press(0, down); break;
        case Button::RightShoulder: controls_.press(1, down); break;
        case Button::Left: if (down) controls_.turn(0, -1); break;
        case Button::Right: if (down) controls_.turn(0, 1); break;
        case Button::Up: controls_.info(0, down); break;
        case Button::Down: controls_.info(1, down); break;
        case Button::Extra: controls_.faster(down); break;
        case Button::Back: if (down && two) controls_.swap(); break;
        case Button::View: case Button::Address: if (down) controls_.other(); break;
        case Button::Menu: if (down) controls_.pause(); break;
    }
}

bool Client::button(Button b, bool down) {
    Kit& k = world_.kit;
    const Place p = place();
    if (p != Won) panels_.hold = false;
    if (p == Virus) {
        if (b == Button::Accept || b == Button::LeftShoulder || b == Button::RightShoulder) viruses_.press(down);
        return true;
    }
    if (p == Game) { game(b, down); return true; }
    if (b == Button::Accept) {
        if (down && menu_.wantsShakes() && !world_.covered()) spun_ = true;
        k.push(down);
        return true;
    }
    if (p == Won && b == Button::Extra) { panels_.hold = down; return true; }
    if (!down) return true;
    const auto side = [&](bool next) { if (k.swiped) k.swiped(next); };
    switch (b) {
        case Button::Back:
            if (p == Tuto) { lobby_.swipe(false); return true; }
            return p == Wardrobe ? k.press(k[395]) : k.back();
        case Button::LeftShoulder: if (p == Wardrobe) selector_.section(-1); else side(false); return true;
        case Button::RightShoulder: if (p == Wardrobe) selector_.section(1); else side(true); return true;
        case Button::Left: case Button::Right:
            if (p == Tuto || (p == Choice && k.on(376))) side(b == Button::Right);
            else if (!k.step(b == Button::Left ? -1 : 1, 0)) side(b == Button::Right);
            return true;
        case Button::Up: k.step(0, -1); return true;
        case Button::Down: k.step(0, 1); return true;
        case Button::Extra: if (p == Choice || p == Wardrobe) selector_.dance(); return true;
        case Button::Menu: if (!lobby_.over() && !lobby_.first() && !profile_.shown()) lobby_.settings(true); return true;
        case Button::View: case Button::Address: if (p == Start && !lobby_.first()) lobby_.type(); return true;
        default: return true;
    }
}

void Client::sticks(float lx, float ly, float rx, float ry) {
    const Place p = place();
    const auto dead = [](float& x, float& y) { if (std::hypot(x, y) < 0.15f) x = y = 0; };
    dead(lx, ly);
    dead(rx, ry);
    const bool moved = std::hypot(lx - left_[0], ly - left_[1]) > 0.4f || std::hypot(rx - right_[0], ry - right_[1]) > 0.4f;
    if (moved && menu_.wantsShakes()) spun_ = true;
    // Up is 1 for the controls; a stick says 1 for down.
    const bool right = std::hypot(rx, ry) > std::hypot(lx, ly);
    if (p == Game) {
        if (controls_.two()) { controls_.stick(0, lx, -ly); controls_.stick(1, rx, -ry); }
        else controls_.stick(0, right ? rx : lx, right ? -ry : -ly);
    } else if (p == Virus) viruses_.stick(right ? rx : lx, right ? -ry : -ly);
    left_[0] = lx; left_[1] = ly;
    right_[0] = rx; right_[1] = ry;
}

} // namespace melbits
