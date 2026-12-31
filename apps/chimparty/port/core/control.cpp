#include "control.hpp"

#include <algorithm>
#include <cmath>

namespace chimparty {

namespace {
constexpr int kPrefab[4] = {1434, 1465, 1487, 1512}, kQueue = 10;
constexpr uint32_t kFill = 0x4054512c, kPressed = 0x3a1213e9;
const char* const kThemes[6] = {"", "Jungle", "Haunted", "Alien", "Pirate", "Wizard"};
constexpr int kThemeButtons[5][2] = {{1031, 1}, {1041, 2}, {1048, 4}, {1055, 3}, {1062, 5}};
}

ControlUi::ControlUi(World& w, Node& holder) : Widget(w.kit), w_(w) {
    Node& remote = kit.add(holder, 764);
    remote.show(false);
    Kit::of(remote, 766).show(false);                       // the list of all games is for those who make them
    root_ = &kit.add(remote, 807);
    for (auto& p : root_->kids) p->show(false);
    containers();
    games();
}

ControlUi::Item& ControlUi::item(Node& node, const Json& s, float time) {
    Node* p = &node;
    while (p->parent && p->parent != root_) p = p->parent;
    auto& list = items_[p->name];
    list.push_back(std::make_unique<Item>());
    Item& i = *list.back();
    i.node = &node;
    i.time = time;
    i.instant = s["m_IsInstant"].asInt() != 0;
    i.icon = node.number(number(s["m_Icon"]));
    // What shows how long it was held lies behind the picture that the original gives its focus.
    i.progress = node.number(number(s["m_PlayerProgressFrameTemplate"]));
    Node* target = node.number(number(s["m_TargetGraphic"]));
    if (Node* t = i.progress) {
        if (target && target->parent == t->parent) {
            auto& kids = t->parent->kids;
            const auto at = [&](Node* n) { return std::find_if(kids.begin(), kids.end(), [n](auto& k) { return k.get() == n; }); };
            auto own = std::move(*at(t));
            kids.erase(std::find(kids.begin(), kids.end(), nullptr));
            kids.insert(at(target), std::move(own));
        }
        t->show(true);
        if (auto* a = kit.animator(*t)) { a->play("Highlight"); a->speed = 0; }
    }
    Hands& h = kit.on(node);
    Item* own = &i;
    h.rank = 3;
    h.down = [this, own](Vec) { down(*own); };
    h.up = [this, own](Vec, bool) { up(*own); };
    return i;
}

// ControlUIButtonContainer: only says where a button is and what it does.
void ControlUi::containers() {
    std::vector<Node*> all;
    root_->each([&](Node& c) { if (c.script("ControlUIButtonContainer").isObject()) all.push_back(&c); });
    const Json& flow = kit.lasting("Flow");
    for (Node* c : all) {
        const Json& s = c->script("ControlUIButtonContainer");
        const int type = std::clamp(s["m_ButtonType"].asInt(), 0, 3);
        auto made = kit.make(kPrefab[type]);
        Node& b = *made;
        Node& parent = *c->parent;
        b.parent = &parent;
        b.active = c->active;
        if (type == 1 || type == 2) { b.at[0] = c->at[0]; b.at[1] = c->at[1]; }
        auto& kids = parent.kids;
        const auto at = std::find_if(kids.begin(), kids.end(), [c](auto& k) { return k.get() == c; });
        // The container stays, out of sight: its script is what `s` refers to.
        c->active = false;
        kids.insert(at, std::move(made));
        const float usual = flow[type == 1 ? "ControlButtonBackPressTime" : "ControlButtonDefaultPressTime"].asFloat(type == 1 ? 0.5f : 1), own = s["m_CustomPressTime"].asFloat();
        const Json& button = b.script("ControlUIButton");
        Item& i = item(b, button, own > 0 ? own : usual);
        i.id = s["m_ControlId"].asString();
        i.arrow = type == 1;
        i.usual = named(s["m_Icon"]);
        i.off = named(s["m_IconDisabled"]);
        if (Node* t = b.number(number(button["m_Title"])); t && t->text) { 
            const std::string& key = s["m_TitleKey"].asString();        // one has no words in any language
            t->say(kit.say(key == "GEN_PRACTICE" && !kit.knows(key) ? "GEN_OPTIONS_TUTORIAL" : key));
            t->text->colour = colourOf(s["m_Tint"]); }
        if (i.icon) { Kit::sprite(i.icon, i.usual); if (i.icon->image) i.icon->image->on = !i.usual.empty(); }
        for (auto& g : button["m_TintableImagesList"].items()) if (Node* t = b.number(number(g))) if (auto* p = t->graphic()) p->colour = colourOf(s["m_ImageTint"]);
        kit.on(b).rank = i.arrow ? 1 : 3;
        enable(i, s["m_InteractableAtStart"].asInt(1) != 0);
    }
}

void ControlUi::games() {
    Node &add = n(931), &remove = n(950);
    if (!add.parent || !remove.parent) return;
    std::vector<const Json*> all;
    for (auto& g : kit.lasting("Games").items()) if (!g["disabled"].asInt() && g["VisibleOnClient"].asInt() && !named(g["GameIcon"]).empty()) all.push_back(&g);
    std::stable_sort(all.begin(), all.end(), [](auto* a, auto* b) { return (*a)["coreMechanic"].asInt() < (*b)["coreMechanic"].asInt(); });
    const auto again = [&](Node& of) -> Node& {
        auto c = of.copy();
        playlink::ugui::bind(*c);
        c->parent = of.parent;
        c->active = true;
        of.parent->kids.push_back(std::move(c));
        return *of.parent->kids.back();
    };
    for (auto* g : all) {
        Node& b = again(add);
        Kit::sprite(b.number(937), named((*g)["GameIcon"]));
        Kit::of(b, 939).say(kit.say((*g)["displayName"].asString()));
        const std::string level = (*g)["levelName"].asString();
        press(Kit::of(b, 933), [this, level] { theme(level); }, 3);
    }
    for (int i = 0; i < kQueue; ++i) {
        Node& b = again(remove);
        const Json& s = b.script("ControlUIGameButton");
        Item& it = item(b, s, s["m_PressTime"].asFloat(0.6f));
        it.id = "Remove_";
        kit.on(b).rank = 1;
        removes_.push_back(&it);
    }
    add.show(false);
    remove.show(false);
    n(943).show(true);

    for (auto& t : kThemeButtons) press(n(t[0]), [this, which = t[1]] { w_.link.send(CustomGame, Writer().string(level_).packed((uint32_t)which).data); }, t[1] == 1 ? 7 : 6);
    for (int id : {1005, 1007, 1033}) { press(n(id), [this] { untheme(); }, id == 1007 ? 5 : -1); }
    press(n(1069), [this] { n(1072).show(!n(1072).active); }, 5);
    n(988).show(false);
}

// --- holding a button ---------------------------------------------------------

void ControlUi::send(const Item& i, float value, bool instant) { w_.link.send(Control, Writer().string(panel_).string(i.id).real(value).u8(instant).data); }

void ControlUi::rest(Item& i) { i.doing = Resting; i.part = i.floor = 0; }
void ControlUi::rest() { for (auto& p : items_) for (auto& i : p.second) rest(*i); kit.hush(kFill); }

void ControlUi::down(Item& i) {
    if (!i.on) return;
    if (auto p = items_.find(panel_); p != items_.end()) for (auto& o : p->second) if (o.get() != &i) rest(*o);
    send(i, 1, i.instant);
    if (i.instant) { done(i); return; }
    i.doing = Filling;
    kit.sound(kFill);
}

void ControlUi::up(Item& i) {
    if (i.doing != Filling) return;
    kit.hush(kFill);
    send(i, 0, false);
    i.doing = Falling;
    const float least = kit.lasting("Flow")["ControlButtonRevertMinValue"].asFloat(0.3f);
    i.floor = i.part < least ? least : 0;
}

void ControlUi::done(Item& i) {
    kit.hush(kFill);
    kit.sound(kPressed);
    rest(i);
}

void ControlUi::enable(Item& i, bool on) {
    if (!on && i.on) { if (i.doing == Filling) up(i); }
    i.on = on;
    if (i.icon && i.icon->image && !i.off.empty()) Kit::sprite(i.icon, on ? i.usual : i.off);
    if (!i.arrow && std::find(removes_.begin(), removes_.end(), &i) == removes_.end()) i.node->alpha = on ? 1 : 0.4f;
    kit.on(*i.node).deaf = !on;
}

// --- what the PS4 says --------------------------------------------------------

void ControlUi::show(const Json& s) {
    root_->parent->show(true);
    const std::string& name = s["PanelName"].asString();
    if (name != panel_) {
        rest();
        panel_ = name;
        for (auto& p : root_->kids) p->show(p->name == name);
        if (name == "CustomGamePanel") {
            keys_.clear();
            scrolled_ = false;
            n(930).at[0] = n(946).at[0] = 0;
            n(988).show(false);
            full_ = false;
            n(940).show(false);
        }
    }
    if (name == "CustomGamePanel") {
        std::vector<std::string> keys;
        for (auto& k : s["CustomGameKeys"].items()) keys.push_back(k.asString());
        queue(keys);
    }
    if (auto p = items_.find(panel_); p != items_.end()) for (auto& i : p->second) {
        bool on = i->there;
        for (auto& d : s["DisabledButtonsOnActivePanel"].items()) if (d.asString() == i->id) on = false;
        if (on != i->on) enable(*i, on);
    }
}

void ControlUi::hide() {
    if (!root_->parent->active) return;
    kit.letGo();
    rest();
    root_->parent->show(false);
}

void ControlUi::colours() { kit.paint(*root_, w_.link.own()); }

void ControlUi::queue(const std::vector<std::string>& keys) {
    const bool full = keys.size() >= (size_t)kQueue;
    if (keys == keys_ && full == full_ && !keys.empty()) return;
    keys_ = keys;
    if (full && !full_) { rest(); untheme(); }
    full_ = full;
    n(940).show(full);
    std::map<std::string, int> count;
    for (size_t i = 0; i < removes_.size(); ++i) {
        Item& r = *removes_[i];
        const bool there = i < keys.size() && keys[i].find('_') != std::string::npos;
        if (there && !r.there) rest(r);
        r.there = there;
        Kit::of(*r.node, 954).show(there);
        Kit::of(*r.node, 951).show(!there);
        if (!there) { r.id = "Remove_"; continue; }
        const std::string &key = keys[i], theme = key.substr(0, key.find('_')), level = key.substr(key.find('_') + 1);
        r.id = "Remove_" + key + "_" + std::to_string(count[key]++);
        int number = std::atoi(theme.c_str());
        for (int t = 1; t < 6; ++t) if (theme == kThemes[t]) number = t;
        auto& looks = kit.lasting("Themes")[std::to_string(number).c_str()].items();
        if (looks.size() > 1) { Kit::sprite(r.node->number(954), named(looks[0])); Kit::sprite(r.node->number(957), named(looks[1])); }
        for (auto& g : kit.lasting("Games").items()) if (g["levelName"].asString() == level) Kit::sprite(r.node->number(956), named(g["GameIcon"]));
    }
    if (!scrolled_) follow_ = 2;
}

// --- choosing where a game takes place -----------------------------------------

void ControlUi::theme(const std::string& level) {
    if (full_) return;
    level_ = level;
    for (auto& g : kit.lasting("Games").items()) if (g["levelName"].asString() == level) { Kit::sprite(&n(1035), named(g["GameIcon"])); n(1025).say(kit.say(g["displayName"].asString())); }
    std::string big = level;
    for (char& c : big) if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    n(1076).say(kit.say("GEN_GAMEDESC_" + big));
    n(1072).show(false);
    Node& p = n(988);
    kit.forget(&p);
    p.show(true);
    kit.over(&p, 0.25f, [&p](float t) { p.alpha = t; });
}

void ControlUi::untheme() {
    Node& p = n(988);
    if (!p.active) return;
    kit.forget(&p);
    n(1072).show(false);
    kit.over(&p, 0.25f, [&p](float t) { p.alpha = 1 - t; }, [&p] { p.show(false); });
}

bool ControlUi::back() {
    if (!root_->parent->active || !n(988).visible()) return false;
    kit.sound(0x311c2539);
    if (n(1072).active) n(1072).show(false); else untheme();
    return true;
}

void ControlUi::backButton(bool down) {
    if (auto p = items_.find(panel_); p != items_.end() && root_->parent->active)
        for (auto& i : p->second) if (i->arrow && i->node->visible()) { if (down) this->down(*i); else up(*i); return; }
}

// --- time ----------------------------------------------------------------------

void ControlUi::bars(int scroll) {
    const Json& s = n(scroll).script("ScrollRect");
    Node &bar = n(number(s["m_HorizontalScrollbar"])), &content = n(number(s["m_Content"]));
    Node* handle = bar.number(number(bar.script("Scrollbar")["m_HandleRect"]));
    if (!handle || !content.parent) return;
    const float most = Kit::room(content, 0), part = content.is[0] > 1 ? std::min(1.f, content.parent->is[0] / content.is[0]) : 1;
    bar.show(most > 1);
    if (most <= 1) return;
    handle->low[0] = std::clamp(-content.at[0] / most, 0.f, 1.f) * (1 - part);
    handle->high[0] = handle->low[0] + part;
}

void ControlUi::tick(float dt) {
    if (!root_->parent->active) return;
    const float falls = kit.lasting("Flow")["ControlButtonRevertSpeed"].asFloat(1.5f);
    if (auto p = items_.find(panel_); p != items_.end()) for (auto& own : p->second) {
        Item& i = *own;
        if (i.doing == Filling && (i.part += dt / i.time) >= 1) done(i);
        if (i.doing == Falling) {
            if (i.floor > 0) { if ((i.part += dt / i.time) >= i.floor) { i.part = i.floor; i.floor = 0; } }
            else if ((i.part -= dt * falls / i.time) <= 0) rest(i);
        }
        if (i.progress) if (auto* a = kit.animator(*i.progress)) { a->speed = 0; a->at(std::min(i.part, 0.999f)); }
    }
    if (panel_ != "CustomGamePanel") return;
    if (kit.dragged(n(946))) scrolled_ = true;
    if (follow_ && --follow_ == 0) {                        // after the queue was laid
        Node& c = n(946);
        const float unit = Kit::room(c, 0) / (float)(kQueue - 1);
        c.at[0] = -unit * (float)std::clamp((int)keys_.size() - 1, 0, kQueue - 1);
    }
    bars(923);
    bars(944);
}

} // namespace chimparty
