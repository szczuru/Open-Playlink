#include "profile.hpp"

namespace melbits {

Profile::Profile(World& w) : world_(w) {
    Kit& k = w.kit;
    k.handle("ClientProfileScreen.TakeSelfie", [this](const Json&, Node&, Node&) { shoot(); });
    k.handle("ClientProfileScreen.OpenKeyboard", [this](const Json&, Node&, Node&) { name(); });
    k.handle("ClientProfileScreen.Toggle", [this](const Json&, Node&, Node&) { ok(); });
    k.handle("ClientInputManager.ShowProfileScreen", [this](const Json& a, Node&, Node&) { open(a.asInt() != 0); });
    playlink::readFile(w.models.folder + "avatar.jpg", usual_);
    // One thing to press is enough for the buttons of a console: the round one.
    for (int id : {982, 988}) k.hands(k[id]).rank = -1;
}

Profile::~Profile() { if (live_ && world_.kit.device.camera()) world_.kit.device.camera()->stop(); }

void Profile::icon(const char* sprite) { for (int id : {986, 990}) Kit::sprite(world_.kit[id], sprite); }

void Profile::open(bool first) {
    Kit& k = world_.kit;
    (void)first;
    k.show(Screen, true);
    waiting_ = false;
    broken_ = !k.device.camera();
    live(false);
    changed();
    k.show(983, !shot_.empty());
    k.show(985, shot_.empty());
    k.play(k[979], "Resized", 0);
    // Whoever has no name yet is asked for it at once.
    if (world_.settings.name.empty() && !asked_) { asked_ = true; name(); }
}

void Profile::close() {
    live(false);
    world_.kit.show(Screen, false);
}

void Profile::changed() { world_.kit[994].say(world_.name()); }

void Profile::live(bool on) {
    Kit& k = world_.kit;
    if (live_ && !on && k.device.camera()) k.device.camera()->stop();
    if (on && !live_) { begun_ = k.now; last_.clear(); k.device.camera()->start(); }
    live_ = on;
    icon(on ? "okphoto_icon" : broken_ ? "nophoto_icon" : "photo_icon");
    k.show(989, !broken_);
    k.show(984, on && !last_.empty());
    if (on) k.show(985, false);
    k.show(996, !on);
}

void Profile::show(std::vector<uint32_t> px, int side, Node& n, bool mirror) {
    if (!n.image || px.empty()) return;
    if (mirror) for (int y = 0; y < side; ++y) std::reverse(px.begin() + (long)y * side, px.begin() + (long)(y + 1) * side);
    // Round, as the mask of the game is.
    for (int y = 0; y < side; ++y) {
        const float r = (float)side / 2, h = (float)y + 0.5f - r;
        const int gone = std::clamp((int)std::ceil(r - std::sqrt(std::max(0.f, r * r - h * h))), 0, side / 2);
        std::fill_n(px.begin() + (long)y * side, gone, 0u);
        std::fill_n(px.begin() + (long)(y + 1) * side - gone, gone, 0u);
    }
    n.image->own = world_.kit.stage.painter.keep(n.id == 984 ? "live" : "shot", side, side, px.data());
}

void Profile::shoot() {
    Kit& k = world_.kit;
    if (broken_ || !shown()) return;
    if (!live_) { live(true); return; }
    if (last_.empty()) return;                              // nothing seen yet
    shot_ = playlink::resized(last_, lastSide_, kSide);
    live(false);
    show(shot_, kSide, k[983], true);
    k.show(983, true);
    k.show(985, false);
    k.play(k[987], "Trigger");
    k.sound("camera-shutter-click-01");
}

void Profile::name() {
    Kit& k = world_.kit;
    playlink::TextRequest r;
    r.title = k.say("IDS_APP_AVATAR_INFO");
    r.initial = world_.name();
    r.maxLength = 10;
    k.play(k[979], "Resized", 1);
    k.device.ask(r, [this](const std::string& text, bool ok) {
        Kit& kit = world_.kit;
        kit.play(kit[979], "Resized", 0);
        if (!ok) return;
        const size_t a = text.find_first_not_of(" \t\r\n"), b = text.find_last_not_of(" \t\r\n");
        std::string s = a == std::string::npos ? "" : text.substr(a, b - a + 1);
        if (s.rfind("Player ", 0) == 0 && s.size() == 8) s.clear();          // the usual one: it goes with the number
        if (!s.empty() || world_.settings.name.empty()) world_.settings.name = s;
        kit.device.remember();
        changed();
    });
}

void Profile::ok() {
    if (live_) return;
    if (world_.link.stage() != Link::Joined) { close(); return; }
    std::vector<uint8_t> file = shot_.empty() ? usual_ : playlink::toJpeg(shot_, kSide, kSide);
    Writer w;
    w.string(world_.settings.guid).string(world_.name()).packed(0).u8(1).bytes(file);
    world_.link.send(PlayerProfile, w.data);
    close();
}

void Profile::tick(float) {
    if (!shown() || !live_) return;
    Kit& k = world_.kit;
    playlink::Camera* c = k.device.camera();
    std::vector<uint32_t> px;
    if (c->frame(px) && !px.empty()) {
        lastSide_ = (int)std::lround(std::sqrt((double)px.size()));
        last_ = px;
        show(std::move(px), lastSide_, k[984], true);
        k.show(984, true);
        k.show(983, false);
        begun_ = k.now;
    } else if (c->waiting()) begun_ = k.now;
    if (c->failed() || k.now - begun_ > 8) {
        k.device.note("the camera does not work");
        broken_ = true;
        live(false);
        k.show(985, shot_.empty());
        k.show(983, !shot_.empty());
    }
}

} // namespace melbits
