#include "front.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace apes {

using namespace playlink;
using namespace playlink::ugui;
using kip::Json;

static const Names kController{"ColourBackgroundScreen", "VirtualControllerScreen"}, kIdle{"CaeserLogoScreen", "MenuButtonScreen"},
    kOneButton{"ColourBackgroundScreen", "MenuButtonScreen", "OneButtonScreen"}, kTwoButtons{"ColourBackgroundScreen", "MenuButtonScreen", "TwoButtonScreen"};
static constexpr char kGame[] = "planet of the apes";
static constexpr float kUnits = 600;                        // of the height: CanvasScaler

static std::string lower(std::string s) { for (char& c : s) c = (char)std::tolower((unsigned char)c); return s; }

// The values of a message are used as texts, whatever they came as.
static std::string text(const Json& j) {
    switch (j.type()) {
        case Json::String: return j.asString();
        case Json::Bool: return j.asBool() ? "True" : "False";
        case Json::Number: { const double d = j.asDouble(); return d == std::floor(d) ? std::to_string((long long)d) : j.dump(); }
        default: return "";
    }
}

Front::Front(Stage& stage, Link& link, kip::Discovery& finder, Device& device, const Json& screens, Texts texts, bool polish)
    : stage_(stage), link_(link), finder_(finder), device_(device), texts_(std::move(texts)), polish_(polish) {
    for (auto& s : screens.members()) {
        auto n = build(s.second);
        n->active = false;
        bind(*n);
        n->each([&](Node& k) {
            auto t = k.tags.find("say");
            if (t == k.tags.end() || !k.text) return;
            const std::string& key = t->second.empty() ? k.text->say : t->second;
            if (texts_.count(key) && !texts_[key].empty()) k.text->say = texts_[key];
        });
        screens_[s.first] = std::move(n);
    }
    Node& two = screen("TwoButtonScreen");
    left_.button = &two.get("CODE_LeftButton");
    right_.button = &two.get("CODE_RightButton");
    for (Side* s : {&left_, &right_}) { s->circle = &s->button->get("Circle"); s->light = &s->button->get("PressHighlight"); }
    if (auto& logo = screen("JoinScreen").get("Logo").image) logo->sprite = "en";
    Node& list = screen("ConsoleListScreen").get("Content");
    if (!list.kids.empty()) { row_ = std::move(list.kids[0]); list.kids.clear(); }
    finder_.start();
}

bool Front::showing(const std::string& s) const { return std::find(wanted_.begin(), wanted_.end(), s) != wanted_.end(); }

// --- ScreenManager ----------------------------------------------------------

void Front::set(Names screens, float time, std::function<void()> then) {
    wanted_ = screens;
    Change c;
    c.screens = behind_;
    c.screens.insert(c.screens.end(), screens.begin(), screens.end());
    c.time = std::max(time, 0.001f);
    c.then = std::move(then);
    changes_.push_back(std::move(c));
}

void Front::push(const std::string& s) {
    Names n = wanted_;
    n.push_back(s);
    set(n);
}

// Fades out what goes, then in what comes; the next change waits for the end.
void Front::changing(float dt) {
    while (!changes_.empty()) {
        Change& c = changes_.front();
        auto kept = [&](const std::string& n) { return std::find(c.screens.begin(), c.screens.end(), n) != c.screens.end(); };
        if (c.phase == 0) {
            for (auto& s : screens_) {
                if (kept(s.first)) { if (!s.second->active) c.in.push_back(s.second.get()); }
                else if (s.second->active) c.out.push_back(s.second.get());
            }
            if (!c.out.empty() || !c.in.empty()) {          // no input meanwhile
                for (auto& f : fingers_) { release(f.second.node, false); f.second.node = nullptr; }
                for (auto& k : keys_) release(k.second, false);
                keys_.clear();
            }
            c.phase = 1;
            c.alpha = c.out.empty() ? 0 : 1;
            if (!c.out.empty()) return;
        }
        if (c.phase == 1) {
            c.alpha -= c.out.empty() ? 1 : dt / c.time;
            for (Node* n : c.out) n->alpha = std::max(0.f, c.alpha);
            if (c.alpha > 0) return;
            for (auto& s : screens_) {
                const bool on = kept(s.first);
                if (on) order_[s.first] = (int)(std::find(c.screens.begin(), c.screens.end(), s.first) - c.screens.begin());
                if (on == s.second->active) continue;
                s.second->active = on;
                if (on) enabled(*s.second); else disabled(*s.second);
            }
            focus_ = nullptr;
            if (auto then = std::move(c.then)) then();
            for (Node* n : c.in) n->alpha = 0;
            c.alpha = 0;
            c.phase = 2;
            if (!c.in.empty()) return;
        }
        if (!c.in.empty()) {
            c.alpha += dt / c.time;
            for (Node* n : c.in) n->alpha = std::min(1.f, c.alpha);
            if (c.alpha < 1) return;
        }
        changes_.pop_front();
    }
}

void Front::enabled(Node& canvas) {
    if (canvas.name == "TwoButtonScreen") { effect(left_, Idle, false); effect(right_, Idle, false); }
    if (canvas.name == "ConsoleListScreen") nextPoll_ = now_ + 1;
    clock_ = 0;
}

void Front::disabled(Node& canvas) {
    if (canvas.name == "TwoButtonScreen") for (Side* s : {&left_, &right_}) { s->dummy = false; s->pressed = -1; }
}

// --- MessageSource ----------------------------------------------------------

void Front::player() {
    player_ = link_.player();
    Node& two = screen("TwoButtonScreen");
    two.get("CODE_LeftPlayerNumber").say(std::to_string(player_ + 1));
    two.get("CODE_RightPlayerNumber").say(std::to_string(player_ + 1));
    if (Node& b = screen("ColourBackgroundScreen").get("CODE_Background"); b.image) b.image->colour = Colour::hex(link_.colour());
}

void Front::waiting(const std::string& words, bool menu) {
    Node& s = screen("PleaseWaitScreen");
    s.get("CODE_Status").say(words);
    s.get("CODE_MenuButton").show(menu);
}

void Front::wait(const std::string& words, bool menu) { set({"PleaseWaitScreen"}, 0.5f, [this, words, menu] { waiting(words, menu); }); }

void Front::tiebreaker() {
    Node& two = screen("TwoButtonScreen");
    two.get("CODE_TiebreakerLeft").show(breakerState_ && direction_ == 1);
    two.get("CODE_TiebreakerRight").show(breakerState_ && direction_ == 2);
}

void Front::receive(const Json& message) {
    static const char* const kNames[] = {"state", "choicetype", "hastiebreaker", "istiebreakermode", "choicedirection", "currentnode",
                                         "leftchoicetext", "rightchoicetext", "lefttonetext", "righttonetext", "ispausingplayer", "colorvalue"};
    std::map<std::string, std::string> all;
    for (auto& m : message.members()) all.emplace(lower(m.first), text(m.second));
    auto get = [&](const char* k) { auto i = all.find(k); return i == all.end() ? std::string() : i->second; };
    auto yes = [&](const char* k) { return lower(get(k)) == "true"; };
    const bool game = lower(get("state")) == "game";
    const std::string left = get("leftchoicetext"), right = get("rightchoicetext");
    Node &two = screen("TwoButtonScreen"), &one = screen("OneButtonScreen"), &pad = screen("VirtualControllerScreen");

    for (const char* key : kNames) {
        if (!all.count(key)) continue;
        const std::string value = get(key), what = lower(value), k = key;
        if (k == "state") {
            auto controller = [&] { if (bio()) back_ = kController; else set(kController); pad.get("BioButton").show(true); };
            if (what == "loading") {
                if (bio()) { waiting(say("TEXT_Loading"), false); back_ = {"PleaseWaitScreen"}; } else wait(say("TEXT_Loading"));
            } else if (what == "menu") controller();
            else if (what == "paused") { if (yes("ispausingplayer")) controller(); else push("PausedScreen"); }
            else if (what == "tutorial") { set(kController); pad.get("BioButton").show(false); }
        } else if (k == "choicetype") {
            if (what == "oneshot") {
                if (!game) continue;
                if (!showing("OneButtonScreen")) device_.vibrate(200);
                set(kOneButton, 0.1f);
            } else if (what == "choice") {
                if (!game) continue;
                if (left.empty() && right.empty()) {
                    if (waitingForBreaker_) { device_.vibrate(200); waitingForBreaker_ = false; }
                    set(kIdle);
                    continue;
                }
                if (!showing("TwoButtonScreen")) device_.vibrate(200);
                set(kTwoButtons);
                const bool before = breakerMode_;
                breakerMode_ = yes("istiebreakermode");
                breakerState_ = breakerMode_ && yes("hastiebreaker");
                two.get("CODE_TiebreakerTitle").show(breakerMode_);
                left_.hold = right_.hold = breakerMode_;
                if (!before && breakerMode_) {
                    effect(left_, Idle, left_.again);
                    effect(right_, Idle, right_.again);
                    if (!breakerState_) {
                        const std::string d = lower(get("choicedirection"));
                        if (d == "left") left_.dummy = true; else if (d == "right") right_.dummy = true;
                    }
                }
                tiebreaker();
                if (breakerMode_) waitingForBreaker_ = true;
            } else if (what == "none") {
                if (bio()) { waiting("", false); back_ = {"PleaseWaitScreen"}; } else wait("", true);
            } else if (game) {
                if (bio()) { waiting("", false); back_ = {"PleaseWaitScreen"}; } else set(kIdle);
            }
        } else if (k == "choicedirection") {
            if (what == "left") direction_ = 1; else if (what == "right") direction_ = 2;
            tiebreaker();
        } else if (k == "currentnode") node_ = value;
        else if (k == "leftchoicetext" || k == "rightchoicetext") {
            two.get(k[0] == 'l' ? "CODE_LeftChoice" : "CODE_RightChoice").say(value);
            if (!value.empty()) one.get("CODE_Action").say(value);
        } else if (k == "lefttonetext") two.get("CODE_LeftTone").say(value);
        else if (k == "righttonetext") two.get("CODE_RightTone").say(value);
        else if (k == "colorvalue") { link_.setColour(value); player(); }
    }
    const bool buzz = yes("istiebreakermode") && yes("hastiebreaker") && !(left.empty() && right.empty());
    if (buzz && !buzzing_) nextBuzz_ = now_;
    buzzing_ = buzz;
}

void Front::lost(const char* title, const char* body, const char* right, std::function<void()> close) {
    Node& s = screen("ConnectionLostScreen");
    s.get("Header").say(say(title));
    s.get("SubHeader").say(say(body));
    Node& row = s.get("ButtonLayout (2)");
    row.kid("Button").get("Text").say(say("TEXT_Close"));
    row.kid("Button (1)").get("Text").say(say(right));
    closeLost_ = std::move(close);
    push("ConnectionLostScreen");
}

void Front::join(uint32_t ip) {
    finder_.stop();
    lastIp_ = ip;
    wait(say("TEXT_ConnectingToPlayStation"));
    process_ = false;
    wasConnected_ = false;
    link_.connect(ip);
    flow_ = Connecting;
}

// ConnectFlow of the original.
void Front::joining() {
    const Link::State s = link_.state();
    auto failed = [&] {
        flow_ = Nothing;
        wasConnected_ = false;
        lost("TEXT_FailedToConnect_Title", "TEXT_UnableToConnectToPlayStation", "TEXT_Retry", [this] { finder_.start(); set({"JoinScreen", "ConsoleListScreen"}); });
    };
    switch (flow_) {
        case Connecting:
            if (s == Link::Connecting) return;
            if (s != Link::IsConnected) return failed();
            wasConnected_ = true;
            link_.join();
            flow_ = Joining;
            return;
        case Joining:
            if (s == Link::Joining) return;
            if (s != Link::IsJoined && s != Link::SignedIn) return failed();
            device_.joined(lastIp_);
            player();
            set({});
            process_ = true;
            flow_ = Signing;
            return;
        case Signing:
            if (s == Link::IsJoined) return;
            if (s == Link::SignedIn) player();
            flow_ = Nothing;
            return;
        case Nothing: return;
    }
}

void Front::wake() {
    if (link_.state() == Link::Disconnected) return;
    link_.disconnect();
    join(lastIp_);
}

// --- screens ----------------------------------------------------------------

void Front::rows() {
    Node& list = screen("ConsoleListScreen").get("Content");
    if (!row_) return;
    focus_ = nullptr;
    for (auto& f : fingers_) f.second.node = nullptr;
    keys_.clear();
    list.kids.clear();
    auto add = [&](const std::string& name, uint32_t ip) {
        auto n = row_->copy();
        n->active = true;
        n->parent = &list;
        bind(*n);                                           // ways to the pictures begin at the screen: none here
        Node& b = n->kid("Button");
        b.tags["join"] = std::to_string(ip);
        b.get("Name").say(name);
        if (b.button && b.image) b.button->target = b.image.get();
        list.kids.push_back(std::move(n));
    };
    for (auto& c : found_) add(c.first, c.second);
    add(polish_ ? "Wpisz adres IP PS4" : "Enter the IP address of the PS4", 0);
}

void Front::consoles() {
    if (!visible("ConsoleListScreen")) return;
    Node& s = screen("ConsoleListScreen");
    Node &list = s.get("Content"), &view = s.get("Scroll");
    const float most = std::max(0.f, list.is[1] - view.is[1]);
    scroll_ = std::clamp(scroll_, 0.f, most);
    list.at[1] = view.is[1] / 2 + scroll_;
    if (Node* bar = s.find("Scrollbar")) {
        bar->show(most > 1);
        Node& handle = bar->get("Handle");
        const float part = list.is[1] > 0 ? std::min(1.f, view.is[1] / list.is[1]) : 1, from = most > 0 ? scroll_ / most * (1 - part) : 0;
        handle.high[1] = 1 - from; handle.low[1] = 1 - from - part;
        handle.low[0] = 0; handle.high[0] = 1;
    }
    if (now_ < nextPoll_) return;
    nextPoll_ = now_ + 1;
    bool more = false;
    for (auto& c : finder_.consoles()) {
        if (lower(c.app).find(kGame) == std::string::npos) continue;
        if (std::any_of(found_.begin(), found_.end(), [&](auto& f) { return f.first == c.name; })) continue;
        found_.push_back({c.name, c.ip});
        more = true;
    }
    if (more) rows();
    if (found_.empty() && !device_.wifi() && showing("ConsoleListScreen")) set({"NoWifiScreen"});
}

void Front::select(const std::string& faction, int count) {
    faction_ = faction;
    count_ = count;
    Node& s = screen("BioCharacterSelect");
    s.get("Title").say(say("TEXT_FactionTitle_" + faction));
    Node& area = s.get("ButtonArea (1)");
    for (size_t i = 0; i < area.kids.size(); ++i) {
        Node& k = *area.kids[i];
        k.show((int)i < count);
        if ((int)i >= count) continue;
        k.get("CODE_Text").say(say("TEXT_Name_" + faction + std::to_string(i)));
        if (Node& p = k.get("CODE_Image"); p.image) { p.image->sprite = "thumbnails-" + faction + std::to_string(i); stage_.painter.preload(p.image->sprite); }
    }
    set({"BioCharacterSelect"});
}

void Front::character(int index) {
    index_ = index;
    Node& s = screen("BioCharacter");
    const std::string who = faction_ + std::to_string(index), about = say("TEXT_Description_" + who);
    s.get("Bg").image->sprite = "backgrounds-" + who;
    s.get("Title").say(say("TEXT_Name_" + who));
    s.get("Description").say(about);
    s.get("CODE_QuestionMark").show(about.empty());
    Node& dots = s.get("PageIndicator");
    for (size_t i = 0; i < dots.kids.size(); ++i) {
        dots.kids[i]->show((int)i < count_);
        if (dots.kids[i]->circle) dots.kids[i]->circle->colour = (int)i == index ? Colour{} : Colour{0.4f, 0.4f, 0.4f, 1};
    }
    for (int i : {index - 1, index + 1}) if (i >= 0 && i < count_) stage_.painter.preload("backgrounds-" + faction_ + std::to_string(i));
}

void Front::turn(int by) {
    const int to = index_ + by;
    if (to < 0 || to >= count_) return;
    index_ = to;
    if (noSwipe_) return;
    noSwipe_ = true;
    set({});
    set({"BioCharacter"}, 0.5f, [this] { noSwipe_ = false; character(index_); });
}

// ButtonCircleEffect
void Front::effect(Side& s, Effect e, bool again) {
    s.effect = e;
    s.again = again;
    s.t = 0;
    if (s.light && s.light->circle) s.light->circle->on = e == Hold;
    if (s.circle && s.circle->circle) s.circle->circle->colour = {};
    if (s.circle) s.circle->size[0] = s.circle->size[1] = 120;
    if (e == Activated) effect(&s == &left_ ? right_ : left_, Shrink, again);
}

void Front::sides(float dt) {
    if (!visible("TwoButtonScreen")) return;
    for (Side* s : {&left_, &right_}) {
        if (s->pressed >= 0 && now_ - s->pressed >= link_.holdTime()) {
            s->pressed = -1;
            if (!s->dummy) {
                effect(*s, Activated, false);
                link_.choose(s->button->tags["choice"], node_, player_);
            }
        }
        if (!s->circle || !s->circle->circle || s->effect == Hold) continue;
        if (s->effect == Idle) s->t = std::fmod(s->t + dt, 1.f);
        else if (s->t >= 1) { if (s->again) effect(*s, Idle, true); continue; }
        else s->t = std::min(1.f, s->t + dt * 2);
        s->circle->circle->colour.a = 1 - s->t;
        s->circle->size[0] = s->circle->size[1] = s->effect == Shrink ? 120 + (1 - 120) * s->t : 120 + 60 * s->t;
    }
}

// --- fingers ----------------------------------------------------------------

Node* Front::under(float x, float y) {
    std::vector<std::pair<int, Node*>> list;
    for (auto& s : screens_) if (s.second->active) list.push_back({order_[s.first], s.second.get()});
    std::sort(list.begin(), list.end(), [](auto& a, auto& b) { return a.first > b.first; });
    for (auto& s : list) if (Node* n = stage_.hit(*s.second, x, y)) return handler(n);
    return nullptr;
}

std::string Front::canvasOf(const Node* n) const {
    while (n && n->parent) n = n->parent;
    return n ? n->name : "";
}

void Front::press(Node* n) {
    if (!n) return;
    if (auto k = n->tags.find("key"); k != n->tags.end()) link_.key(k->second, true, player_);
    if (n->tags.count("choice")) {
        Side& s = n == left_.button ? left_ : right_;
        if (!s.hold) {
            effect(s, Activated, s.dummy);
            link_.choose(n->tags["choice"], node_, player_);
            device_.vibrate(20);
        } else {
            if (s.effect == Idle) effect(s, Hold, s.again);
            s.pressed = now_;
        }
    }
}

void Front::release(Node* n, bool clicked) {
    if (!n) return;
    if (auto k = n->tags.find("key"); k != n->tags.end()) { link_.key(k->second, false, player_); device_.vibrate(20); }
    if (n->tags.count("choice")) {
        Side& s = n == left_.button ? left_ : right_;
        if (s.effect == Hold) effect(s, Idle, s.again);
        s.pressed = -1;
    }
    if (clicked) click(*n);
}

void Front::click(Node& n) {
    if (auto j = n.tags.find("join"); j != n.tags.end()) {
        const uint32_t ip = (uint32_t)std::strtoul(j->second.c_str(), nullptr, 10);
        if (ip) { join(ip); device_.vibrate(20); } else device_.askAddress();
        return;
    }
    if (!n.button) return;
    const auto calls = n.button->calls;
    const std::string canvas = canvasOf(&n);
    for (auto& c : calls) call(canvas, c.first, c.second);
}

void Front::call(const std::string& canvas, const std::string& method, const std::string& with) {
    if (method == "OnBio") {
        back_ = canvas == "JoinScreen" ? Names{"JoinScreen"} : kController;
        set({"BioFactionSelect"});
    } else if (method == "OnJoin") {
        if (!device_.wifi()) return set({"NoWifiScreen"});
        found_.clear();
        scroll_ = 0;
        rows();
        finder_.start();
        set({"JoinScreen", "ConsoleListScreen"});
    } else if (method == "RefreshList") { found_.clear(); rows(); }
    else if (method == "OnHelp") set({found_.empty() ? "NoWifiScreen" : "WifiHotspotScreen"});
    else if (method == "CloseScreen" || method == "OnClose") set({"JoinScreen"});
    else if (method == "OnHotspot") set({"WifiHotspotScreen"});
    else if (method == "LeftButton") { if (closeLost_) closeLost_(); }
    else if (method == "RightButton") join(lastIp_);
    else if (method == "OnLeftFaction") select("human", 6);
    else if (method == "OnRightFaction") select("ape", 8);
    else if (method == "OnCharacterClicked") { character(std::atoi(with.c_str())); set({"BioCharacter"}); }
    else if (method == "OnBack") {
        if (canvas == "WifiHotspotScreen") set({"JoinScreen"});
        else if (canvas == "BioFactionSelect") set(back_);
        else if (canvas == "BioCharacterSelect") set({"BioFactionSelect"});
        else if (canvas == "BioCharacter") set({"BioCharacterSelect"});
    }
}

void Front::touch(int number, bool down, float x, float y) {
    if (!down) {
        auto i = fingers_.find(number);
        if (i == fingers_.end()) return;
        const Finger f = i->second;
        fingers_.erase(i);
        release(f.node, f.node && !f.dragging && !moving() && under(f.at.x, f.at.y) == f.node);
        return;
    }
    padUsed = false;
    Finger& f = fingers_[number];
    f.at = {x, y};
    const Vec went{x - f.start.x, y - f.start.y};
    if (!f.down) {
        f.down = true;
        f.start = f.at;
        f.scroll = scroll_;
        f.swipe = true;
        if (moving()) return;
        f.node = under(x, y);
        press(f.node);
        return;
    }
    if (visible("ConsoleListScreen") && (f.dragging || std::fabs(went.y) > height_ * 0.03f)) {
        if (!f.dragging && f.node && !f.node->tags.count("join")) return;
        f.dragging = true;
        f.node = nullptr;
        scroll_ = f.scroll - went.y / scale_;
    }
    // Half an inch, of a phone that is about two and a half high.
    if (visible("BioCharacter") && f.swipe && std::fabs(went.x) > height_ * 0.2f) {
        const int by = went.x > 0 ? -1 : 1;
        if (index_ + by < 0 || index_ + by >= count_) return;
        f.swipe = false;
        f.dragging = true;
        turn(by);
    }
}

std::vector<Node*> Front::handlers() {
    std::vector<Node*> list;
    for (auto& s : screens_) {
        if (!s.second->active) continue;
        s.second->each([&](Node& n) {
            if ((!n.handler && !n.button) || !n.visible() || n.is[0] <= 0) return;
            if (n.tags.count("join") && canvasOf(&n) != "ConsoleListScreen") return;
            const Vec c = n.world(n.is[0] / 2, n.is[1] / 2);
            if (under(c.x, c.y) == &n || n.tags.count("join")) list.push_back(&n);
        });
    }
    return list;
}

Node* Front::first() {
    const std::vector<Node*> all = handlers();
    for (const char* wish : {"RightButton", "join", "OnJoin", "OnLeftFaction", "OnCharacterClicked", "OnHotspot"})
        for (Node* n : all) {
            if (n->tags.count(wish)) return n;
            if (n->button) for (auto& c : n->button->calls) if (c.first == wish) return n;
        }
    return all.empty() ? nullptr : all.front();
}

void Front::focus(int dx, int dy) {
    if (!focus_ || !focus_->visible()) { focus_ = first(); return; }
    const Vec from = focus_->world(focus_->is[0] / 2, focus_->is[1] / 2);
    Node* best = nullptr;
    float least = 1e9f;
    for (Node* n : handlers()) {
        if (n == focus_) continue;
        const Vec c = n->world(n->is[0] / 2, n->is[1] / 2);
        const float along = (c.x - from.x) * (float)dx + (c.y - from.y) * (float)dy, across = std::fabs((c.x - from.x) * (float)dy) + std::fabs((c.y - from.y) * (float)dx);
        if (along < height_ * 0.02f) continue;
        const float far = along + across * 2;
        if (far < least) { least = far; best = n; }
    }
    if (best) focus_ = best;
    // Brings a row of the list into view.
    if (focus_->tags.count("join")) {
        const Node& view = screen("ConsoleListScreen").get("Scroll");
        const Vec c = focus_->world(focus_->is[0] / 2, focus_->is[1] / 2), top = view.world(0, 0), bottom = view.world(0, view.is[1]);
        const float half = 41 * scale_;
        if (c.y - half < top.y) scroll_ -= (top.y - c.y + half) / scale_;
        if (c.y + half > bottom.y) scroll_ += (c.y + half - bottom.y) / scale_;
    }
}

void Front::button(Button b, bool down) {
    if (!down) {
        auto k = keys_.find(b);
        if (k == keys_.end()) return;
        Node* n = k->second;
        keys_.erase(k);
        release(n, n && !moving() && n->visible());
        return;
    }
    padUsed = true;
    if (moving()) return;
    auto hold = [&](Node* n) { if (n && n->visible() && !keys_.count(b)) { keys_[b] = n; press(n); } };
    auto key = [&](const char* canvas, const char* name) {
        Node* found = nullptr;
        if (visible(canvas)) screen(canvas).each([&](Node& n) { auto t = n.tags.find("key"); if (t != n.tags.end() && t->second == name) found = &n; });
        return found;
    };
    auto called = [&](const char* method) {
        for (Node* n : handlers()) if (n->button) for (auto& c : n->button->calls) if (c.first == method) return n;
        return (Node*)nullptr;
    };
    const bool lostOne = visible("ConnectionLostScreen");
    if (!lostOne && b == Button::Menu) { hold(key("MenuButtonScreen", "Gamepad_Special_Right") ? key("MenuButtonScreen", "Gamepad_Special_Right") : key("PleaseWaitScreen", "Gamepad_Special_Right")); return; }
    if (!lostOne && visible("TwoButtonScreen")) {
        if (b == Button::Left || b == Button::LeftShoulder) hold(left_.button);
        if (b == Button::Right || b == Button::RightShoulder) hold(right_.button);
        return;
    }
    if (!lostOne && visible("OneButtonScreen")) { if (b == Button::Accept) hold(key("OneButtonScreen", "Enter")); return; }
    if (!lostOne && visible("VirtualControllerScreen")) {
        static const std::pair<Button, const char*> keys[] = {{Button::Up, "Gamepad_DPad_Up"}, {Button::Down, "Gamepad_DPad_Down"}, {Button::Left, "Gamepad_DPad_Left"},
                                                              {Button::Right, "Gamepad_DPad_Right"}, {Button::Accept, "Enter"}, {Button::Back, "BackSpace"}};
        for (auto& k : keys) if (k.first == b) hold(key("VirtualControllerScreen", k.second));
        if (b == Button::LeftShoulder || b == Button::RightShoulder || b == Button::View) hold(called("OnBio"));
        return;
    }
    if (visible("BioCharacter")) {
        if (b == Button::Left || b == Button::LeftShoulder) turn(-1);
        if (b == Button::Right || b == Button::RightShoulder) turn(1);
        if (b == Button::Back || b == Button::Accept) call("BioCharacter", "OnBack", "");
        return;
    }
    switch (b) {
        case Button::Left: focus(-1, 0); break;
        case Button::Right: focus(1, 0); break;
        case Button::Up: focus(0, -1); break;
        case Button::Down: focus(0, 1); break;
        case Button::Accept:
            if (!focus_ || !focus_->visible()) focus_ = first();
            hold(focus_);
            break;
        case Button::Back:
            if (lostOne) call("ConnectionLostScreen", "LeftButton", "");
            else if (visible("ConsoleListScreen")) call("ConsoleListScreen", "CloseScreen", "");
            else if (visible("NoWifiScreen")) call("NoWifiScreen", "OnClose", "");
            else if (visible("JoinScreen")) device_.quit();
            else for (const char* s : {"WifiHotspotScreen", "BioFactionSelect", "BioCharacterSelect"}) if (visible(s)) { call(s, "OnBack", ""); break; }
            break;
        case Button::Address: if (link_.state() == Link::Disconnected) device_.askAddress(); break;
        default: break;
    }
}

// --- every picture ----------------------------------------------------------

void Front::tick(double now, float dt, float width, float height) {
    now_ = now;
    width_ = width; height_ = height; scale_ = height / kUnits;
    if (began_ < 0) began_ = now;
    clock_ += dt;
    const double since = now - began_;
    if (boot_ == 0 && since >= 0.1) { boot_ = 1; set({"ImaginariumScreen"}); }
    if (boot_ == 1 && since >= 2.1) { boot_ = 2; set({"ImaginatiScreen"}); }
    if (boot_ == 2 && since >= 4.1) { boot_ = 3; behind_ = {"TexturedBackgroundScreen"}; set({"JoinScreen"}); }

    finder_.tick(now);
    joining();
    while (process_ && link_.hasMessage()) receive(link_.next());
    if (wasConnected_ && link_.state() == Link::Disconnected) {
        wasConnected_ = false;
        buzzing_ = false;
        flow_ = Nothing;
        lost("TEXT_LostConnectionToServer_Title", "TEXT_LostConnectionToServer_Body", "TEXT_Reconnect", [this] { finder_.start(); set({"JoinScreen"}); });
    }
    if (buzzing_ && now >= nextBuzz_) { nextBuzz_ = now + 0.5; device_.vibrate(25); }

    changing(dt);
    consoles();
    sides(dt);

    // The three clips of the app: values go softly from one to the next.
    auto soft = [](double t) { const float x = (float)std::clamp(t, 0.0, 1.0); return x * x * (3 - 2 * x); };
    const double two = std::fmod(clock_, 2.0);
    for (auto& s : screens_) {
        if (!s.second->active) continue;
        for (const char* name : {"Dots", "Dots (1)"})
            if (Node* dots = s.second->find(name))
                for (size_t i = 0; i < dots->kids.size(); ++i) {
                    const double t = (two - 0.5 * (double)i) * 2;
                    dots->kids[i]->scale[0] = dots->kids[i]->scale[1] = 1 + (t < 1 ? soft(t) : soft(2 - t));
                }
    }
    if (visible("OneButtonScreen")) {
        Node& b = screen("OneButtonScreen").get("Button").kid("Image");
        const float t = soft(std::fmod(clock_, 1.0));
        b.size[0] = b.size[1] = 120 + 60 * t;
        if (b.image) b.image->colour.a = 1 - t;
    }

    Node* pressed = nullptr;
    for (auto& k : keys_) if (k.second) pressed = k.second;
    for (auto& f : fingers_) if (f.second.node) pressed = f.second.node;
    for (auto& s : screens_) if (s.second->active) { stage_.look(*s.second, pressed, dt); stage_.arrange(*s.second, width, height, scale_); }
    if (padUsed && !focus_ && !moving()) focus_ = first();
}

void Front::draw() {
    std::vector<std::pair<int, Node*>> list;
    for (auto& s : screens_) if (s.second->active) list.push_back({order_[s.first], s.second.get()});
    std::sort(list.begin(), list.end(), [](auto& a, auto& b) { return a.first < b.first; });
    for (auto& s : list) stage_.draw(*s.second);
    const bool direct = !visible("ConnectionLostScreen") && (visible("TwoButtonScreen") || visible("OneButtonScreen") || visible("VirtualControllerScreen"));
    if (!padUsed || !focus_ || moving() || direct || visible("BioCharacter") || !focus_->visible()) return;
    // A frame around what the pad has chosen.
    const float t = 3, g = 5;
    const Matrix& m = focus_->world;
    const float w = focus_->is[0], h = focus_->is[1];
    const uint32_t c = 0xFFFFFFFF;
    if (focus_->tags.count("join")) stage_.painter.clip(screen("ConsoleListScreen").get("Scroll").seen);
    stage_.painter.fill(m, {-g - t, -g - t, w + 2 * (g + t), t}, c);
    stage_.painter.fill(m, {-g - t, h + g, w + 2 * (g + t), t}, c);
    stage_.painter.fill(m, {-g - t, -g, t, h + 2 * g}, c);
    stage_.painter.fill(m, {w + g, -g, t, h + 2 * g}, c);
    if (focus_->tags.count("join")) stage_.painter.unclip();
}

} // namespace apes
