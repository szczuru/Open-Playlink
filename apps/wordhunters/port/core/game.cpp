#include "game.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace wordhunters {

std::string base64(const std::vector<uint8_t>& b) {
    static const char t[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string s;
    s.reserve(b.size() * 4 / 3 + 4);
    for (size_t i = 0; i < b.size(); i += 3) {
        const uint32_t v = (uint32_t)b[i] << 16 | (i + 1 < b.size() ? b[i + 1] : 0u) << 8 | (i + 2 < b.size() ? b[i + 2] : 0u);
        s += t[v >> 18];
        s += t[v >> 12 & 63];
        s += i + 1 < b.size() ? t[v >> 6 & 63] : '=';
        s += i + 2 < b.size() ? t[v & 63] : '=';
    }
    return s;
}

std::vector<uint8_t> unbase64(const std::string& s) {
    std::vector<uint8_t> out;
    uint32_t v = 0;
    int bits = 0;
    for (char c : s) {
        const int d = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
        if (d < 0) continue;
        v = v << 6 | (uint32_t)d;
        if ((bits += 6) >= 8) { bits -= 8; out.push_back((uint8_t)(v >> bits)); }
    }
    return out;
}

Colour hexColour(const std::string& s) {
    if (s.size() < 7 || s[0] != '#') return {0.2f, 0.6f, 0.9f, 0.5f};
    const unsigned long v = std::strtoul((s.substr(1) + "ff").substr(0, 8).c_str(), nullptr, 16);
    return {(float)(v >> 24 & 255) / 255, (float)(v >> 16 & 255) / 255, (float)(v >> 8 & 255) / 255, (float)(v & 255) / 255};
}

State::State(Game& game) : g(game), kit(game.kit) {}
void State::back() { g.go("LeaveGameState_Device"); }
void State::closed() { g.go("MainMenuState_Device"); g.notify(kit.say("ID_DISCONNECTED_FROM_PS4")); }

Game::Game(Kit& k, Link& l, Finder& f, Settings& s, const std::string& dataFolder, const std::string& savesFolder, const std::string& language_)
    : kit(k), link(l), finder(f), settings(s), words(dataFolder), timer(k), score(k, 29), score2(k, 33), lives(k, 37), data(dataFolder), saves(savesFolder), exit_(k, 10, -1),
      peek_(k, 447, 0) {
    own = language_ == "fr" ? 2 : language_ == "de" ? 3 : language_ == "it" ? 4 : language_ == "es" || language_ == "es-us" ? 5 : language_ == "en-us" ? 1 : 0;
    addMenus(*this, states_);
    addRounds(*this, states_);
    addSolo(*this, states_);
    exit_.pressed = [this] { if (now_) now_->back(); };
    peek_.pressed = [this] { reveal(true); };
    peek_.released = [this] { reveal(false); };
    secretWord_ = std::make_unique<Anagram>(kit, 448);
    go("MainMenuState_Device");
    tick(0);
}

Game::~Game() { if (now_) now_->end(); }

void Game::language(int l) {
    static const char* const files[9] = {"en", "us", "fr", "de", "it", "es", "", "", "es"};     // the app has no words in Polish and Russian
    puzzle = std::clamp(l, 0, 8);
    words.language(files[puzzle]);
}

std::string Game::cityLanguage() const {
    static const char* const files[9] = {"en", "us", "fr", "de", "it", "es", "en", "en", "es"};
    return files[puzzle];
}

std::string Out::real(double v) {
    char b[48];
    snprintf(b, sizeof b, "%.4f", v);
    std::string s = b;
    while (s.back() == '0' && s[s.size() - 2] != '.') s.pop_back();
    return s;
}

Out& Out::set(const char* name, const std::array<double, 4>& v) {
    std::string s = "[";
    for (double d : v) s += (s.size() > 1 ? "," : "") + real(d);
    return raw(name, s + "]");
}

void Game::send(const char* listener, const Out& fields) {
    link.send(std::string("{\"_msgtype_\":\"listener\",\"listener\":\"") + listener + "\"" + fields.text() + "}");
}

void Game::go(const std::string& name) {
    if (!states_.count(name)) { kit.device.note("the PS4 wants an unknown screen: " + name); return; }
    reveal(false);
    if (now_) { kit.letGo(); now_->end(); kit.forget(now_); }
    now_ = states_[name].get();
    if (shown_ != name) kit.device.note("screen: " + name);
    shown_ = name;
    tv_ = 1e9f;
    now_->begin();
}

void Game::heard(Link::Event& e) {
    if (e.type == Link::Event::Opened) { go("HandshakeSignInState_Device"); return; }
    if (e.type == Link::Event::Closed) { if (now_) now_->closed(); return; }
    const std::string kind = e.json["_msgtype_"].asString();
    if (kind == "state") { go(e.json["state"].asString()); return; }
    if (kind != "listener") return;
    const std::string to = e.json["listener"].asString();
    if (!e.json["tsync"].isNull() && now_ && to == shown_) timer.sync(e.json["tsync"].asDouble());
    if (to == "GameManager_Device") { if (!e.json["language"].isNull()) language(e.json["language"].asInt()); return; }
    auto s = states_.find(to);
    if (s != states_.end()) s->second->receive(e.json);
    else kit.device.note("a message for an unknown screen: " + to);
}

void Game::notify(const std::string& s) {
    Node& box = kit.of(438);
    kit.of(445).say(s);
    note_ = 0;
    kit.of(437).show(true);
    kit.off(box);
    // Where nothing was found, a finger on the message lets the player type the address.
    if (shown_ == "MainMenuState_Device") kit.on(box).press = [this] { ask(); };
    kit.on(box).rank = -1;
}

void Game::back() { if (now_ && exit_.node) now_->back(); }
void Game::wake() { if (now_ && link.stage() != Link::Off) link.slept(); }

void Game::reveal(bool on) {
    if (on == secretWord_->begun || (on && (!peek_.node || secret.empty()))) return;
    if (peek_.node) peek_.style(on ? Highlight : Normal);
    if (!on) { secretWord_->end(); return; }
    const Word w = letters(secret), have = letters(progress);
    // The button lies over the first letters of a long word.
    kit.of(448).at[0] = std::max(0.f, (float)(w.size() - 1) * 80 - 230);
    secretWord_->begin({}, (int)w.size(), (int)w.size(), w);
    for (size_t i = 0; i < w.size() && i < have.size(); ++i) if (have[i] != U' ' && have[i] != U'_') secretWord_->place((int)i, have[i]);
    for (auto& s : secretWord_->spaces) Kit::write(*s.node, s.wants);
}

void Game::tick(float dt) {
    timer.tick(dt);
    if (now_) now_->update(dt);
    if (now_) {
        if (now_->leaves() != (exit_.node != nullptr)) exit_.begin(now_->leaves());
        const bool peek = now_->reveals() && !secret.empty();
        if (peek != (peek_.node != nullptr)) { if (!peek) reveal(false); peek_.begin(peek); }
    }
    // Everything of a game lies above the picture of a television; one or the other is seen.
    tv_ -= dt;
    const bool away = tv_ <= 0;
    if (away != away_) { away_ = away; if (away) kit.letGo(); }
    scroll_ = std::clamp(scroll_ + (away_ ? dt : -dt) * 2, 0.f, 1.f);
    kit.of(13).at[1] = 1000 * ease(scroll_);
    if (note_ >= 0) {
        note_ += dt;
        kit.of(438).at[1] = ease(std::min({note_ * 2, (5 - note_) * 2, 1.f})) * 275;
        if (note_ >= 5) { note_ = -1; kit.of(437).show(false); }
    }
}

// --- the photo --------------------------------------------------------------

std::vector<uint8_t> Game::jpeg() const { return unbase64(settings.photo); }

void Game::photo(std::vector<uint8_t> j) { settings.photo = base64(j); kit.device.remember(); }

void Game::face(Node& n, const char* name, const std::vector<uint32_t>& px, int side) {
    if (!n.image || side < 1 || px.size() < (size_t)side * side) return;
    n.image->own = kit.stage.painter.keep(name, side, side, px.data());
    n.image->colour = Colour();
}

void Game::showPhoto(Node& n) {
    std::vector<uint32_t> px;
    int w = 0, h = 0;
    if (settings.photo.empty() || !playlink::fromJpeg(jpeg(), px, w, h) || w != h) return;
    face(n, "passport", px, w);
}

} // namespace wordhunters
