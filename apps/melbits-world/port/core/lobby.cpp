#include "lobby.hpp"

namespace melbits {

// The usual way of writing an address; 0 when it is none.
uint32_t ipOf(const std::string& s) {
    unsigned a, b, c, d;
    char rest;
    return std::sscanf(s.c_str(), " %u.%u.%u.%u %c", &a, &b, &c, &d, &rest) == 4 && a < 256 && b < 256 && c < 256 && d < 256 ? a << 24 | b << 16 | c << 8 | d : 0;
}

Lobby::Lobby(World& w) : world_(w) {
    Kit& k = w.kit;
    k.handle("ClientWelcomeScreen.PlayButtonClicked", [this](const Json&, Node&, Node&) {
        start("IDS_APP_FIRSTSCR", "IDS_APP_CONNECT_BUTTON");
        world_.kit.fade(19, false, 0.35f, [this] { world_.kit.show(Welcome, false); });
        if (!world_.settings.taught) teach();
    });
    k.handle("ClientInputManager.InitClientInputManager", [this](const Json&, Node&, Node&) { connect(); });
    k.handle("ClientInputManager.StartConnectionFlowFromQR", [this](const Json&, Node&, Node&) { type(); });
    k.handle("ClientInputManager.ShowSettingsScreen", [this](const Json&, Node&, Node&) { settings(true); });
    k.handle("ClientInputManager.HideSettingsScreen", [this](const Json&, Node&, Node&) { settings(false); });
    k.handle("ClientTutorialIntro.OpenTutorial", [this](const Json&, Node&, Node&) { teach(); });
    k.handle("ClientTutorialIntro.SwipeFunction", [this](const Json& a, Node&, Node&) { slide(a.asInt() ? 1 : -1); });
    k.handle("ClientTutorialIntro.Skip", [this](const Json&, Node&, Node&) { closeTutorial(); });
    for (auto& n : k[1004].kids) slides_.push_back(n.get());
    // What the port does not do: the shop, other apps, and settings for what it does not send.
    for (int id : {74, 969, 1115}) k.show(id, false);
    k[67].say(k.say("IDS_APP_ENTERIP_BUTTON"));
    // The three that are left stand at equal distances.
    k[971].at[1] = k[969].at[1];
    k[1117].say(k.say("IDS_ABOUT_VERSIONNUMBER", "version_number", "1.9"));
    // Above everything at the beginning.
    k.show(Welcome, true);
    k.fade(19, true, 0.35f);
    start("IDS_APP_FIRSTSCR", "IDS_APP_CONNECT_BUTTON");
}

void Lobby::start(const char* text, const char* button) {
    Kit& k = world_.kit;
    k[43].say(k.say(text));
    k[42].say(k.say(button));
    panel(30);
}

void Lobby::connect(uint32_t only) {
    Kit& k = world_.kit;
    by_ = only;
    k[55].say(k.say(only ? "IDS_APP_SEARCHING" : "IDS_APP_SEARCHING_INWIFI", "wifiname", ""));
    panel(44);
    world_.link.begin(only);
}

void Lobby::failed(Link::Failure f) {
    Kit& k = world_.kit;
    k.sound("button_error");
    if (f == Link::OldApp) { panel(70); return; }
    k[65].say(k.say(f == Link::NoWifi ? "IDS_APP_CONNECT_FAIL_3" : f == Link::NotFound ? "IDS_APP_CONNECT_FAIL_4" : "IDS_APP_CONNECT_FAIL_2", "wifiname", ""));
    panel(60);
}

void Lobby::type() {
    playlink::TextRequest r;
    r.title = "PS4 IP";
    r.initial = world_.settings.address;
    r.maxLength = 15;
    r.address = true;
    world_.kit.device.ask(r, [this](const std::string& s, bool ok) {
        if (!ok) return;
        if (const uint32_t ip = ipOf(s)) {
            world_.settings.address = s;
            world_.kit.device.remember();
            connect(ip);
        } else world_.kit.sound("button_error");
    });
}

void Lobby::settings(bool on) { world_.kit.show(Settings, on); }

void Lobby::hide() {
    for (int id : {(int)Settings, (int)Tutorial, (int)About}) world_.kit.show(id, false);
    closing_ = false;
}

// --- how to play ----------------------------------------------------------------------

void Lobby::teach() {
    Kit& k = world_.kit;
    slide_ = 0;
    closing_ = false;
    k[1004].at[0] = 0;
    k.show(Tutorial, true);
    k.fade(1003, true, 0.5f);
    page();
}

void Lobby::page() {
    Kit& k = world_.kit;
    k[1081].say(std::to_string(slide_ + 1) + " / " + std::to_string(slides_.size()));
    k.show(1076, slide_ > 0);
    // Only what is seen moves: the others wait at their beginning.
    for (size_t i = 0; i < slides_.size(); ++i) slides_[i]->active = std::abs((int)i - slide_) <= 1;
}

void Lobby::slide(int by) {
    if (closing_) return;
    if (slide_ + by < 0) return;
    if (slide_ + by >= (int)slides_.size()) return closeTutorial();
    slide_ += by;
    page();
}

void Lobby::closeTutorial() {
    if (closing_) return;
    closing_ = true;
    world_.settings.taught = true;
    world_.kit.device.remember();
    world_.kit.fade(1003, false, 0.5f, [this] { if (closing_) world_.kit.show(Tutorial, false); closing_ = false; });
}

void Lobby::swipe(bool next) { if (taught() && !world_.kit.on(973)) slide(next ? 1 : -1); }

void Lobby::tick(float dt) {
    Kit& k = world_.kit;
    if (taught()) { float& x = k[1004].at[0]; x += (-2000.f * (float)slide_ - x) * std::min(1.f, dt * 10); }
    if (stage_ != world_.link.stage()) {
        stage_ = world_.link.stage();
        if (stage_ == Link::Trying) k[55].say(k.say("IDS_APP_SEARCHING"));
    }
}

} // namespace melbits
