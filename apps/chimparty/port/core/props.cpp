#include "props.hpp"

#include <algorithm>
#include <cmath>

namespace chimparty {

namespace {
constexpr int kNever = 15;                                  // never offered
constexpr int kButtons[3] = {655, 663, 671}, kIcons[3] = {660, 668, 676}, kBadges[3] = {661, 669, 677}, kCounts[3] = {662, 670, 678};
const char* const kNames[3] = {"GEN_HEADGEAR", "GEN_ACCESSORIES", "GEN_FOOTWEAR"};
bool has(const std::vector<int>& v, int id) { return std::find(v.begin(), v.end(), id) != v.end(); }
void drop(std::vector<int>& v, int id) { v.erase(std::remove(v.begin(), v.end(), id), v.end()); }
}

Wardrobe::Wardrobe(World& w, Node& root) : Widget(w.kit), w_(w), root_(root) {
    for (auto& p : kit.data("AvatarCustomizeProps")["m_Props"].items())
        props_.push_back({p["Id"].asInt(), std::clamp(p["Part"].asInt(), 0, 2), p["ForFemaleChimp"].asInt() != 0, named(p["ClientIcon"]), number(p["ClientIconPrefab"])});
    for (auto& t : kit.data("ChimpClientUISettings")["ItemStarRequirementProgression"].items()) tiers_.push_back(std::max(1, t.asInt()));
    if (tiers_.empty()) tiers_ = {10, 15, 20};

    Settings& s = w_.settings;
    const size_t before = s.unlocked.size();
    for (int i = (int)before; i < kAll; ++i) if (const int id = unlock(i > 5, i < 6); id >= 0) drop(s.wrapped, id);
    if (s.unlocked.size() != before) kit.device.remember();

    press(n(491), [this] { kit.sound(0x569bb648); if (seen()) close(); else open(); }, 0);
    press(n(719), [this] { close(); }, 1);
    for (int i = 0; i < 3; ++i) press(n(kButtons[i]), [this, i] { kit.sound(0x17363019); part(i); }, 3 - i);
    press(n(703), [this] { kit.sound(0x17363019); back(); }, 2);
    press(n(695), [this] { present(); }, 5);
    // FlexibleGridLayout: three to a row, as large as there is room.
    Node& grid = n(702);
    const float wide = std::min(300.f, (1020 - 50 - 2 * 55) / 3.f);
    grid.grid.on = true;
    const float pad[4] = {25, 25, 25, 50};
    std::copy(pad, pad + 4, grid.grid.pad);
    grid.grid.cell[0] = grid.grid.cell[1] = wide;
    grid.grid.gap[0] = grid.grid.gap[1] = 55;
    grid.grid.align = 1;
    grid.grid.limit = 1;
    grid.grid.count = 3;
    bar(s.stars);
    gifts();
}

bool Wardrobe::all() const {
    size_t count = 0;
    for (auto& p : props_) count += p.id != kNever;
    return w_.settings.unlocked.size() >= count;
}

// The part of the body with the fewest things gets the next one.
int Wardrobe::unlock(bool female, bool male) {
    Settings& s = w_.settings;
    int order[3] = {0, 1, 2}, count[3] = {};
    for (int i = 2; i > 0; --i) std::swap(order[i], order[kit.chance(0, i)]);
    for (int id : s.unlocked) if (const Prop* p = prop(id)) ++count[p->part];
    std::stable_sort(order, order + 3, [&](int a, int b) { return count[a] < count[b]; });
    for (int slot : order) {
        std::vector<int> some;
        for (auto& p : props_) if (p.part == slot && p.id != kNever && !has(s.unlocked, p.id) && !(female && !p.female) && !(male && p.female)) some.push_back(p.id);
        if (some.empty()) continue;
        const int id = some[(size_t)kit.chance(0, (int)some.size() - 1)];
        s.unlocked.push_back(id);
        s.wrapped.push_back(id);
        return id;
    }
    return -1;
}

void Wardrobe::send() {
    Writer w;
    w.u16((uint16_t)w_.settings.equipped.size());
    for (int id : w_.settings.equipped) w.packed((uint32_t)id);
    w_.link.send(Props, w.data);
}

// --- the bar --------------------------------------------------------------------

// The steps come round again and again.
Wardrobe::Tier Wardrobe::tier(int stars) const {
    int whole = 0;
    for (int t : tiers_) whole += t;
    int rest = stars % whole;
    for (int t : tiers_) { if (rest < t) return {rest, t, false}; rest -= t; }
    return {0, tiers_[0], false};
}

void Wardrobe::bar(int stars) {
    shown_ = stars;
    if (all()) {
        n(480).show(false);
        n(489).say(std::to_string(w_.settings.starsAfter));
        return;
    }
    const Tier t = tier(stars);
    n(481).size[0] = 546 * (float)t.number / (float)t.of;
    n(489).say(std::to_string(t.number) + " / " + std::to_string(t.of));
}

void Wardrobe::stars(int count) {
    if (count <= 0) return;
    Settings& s = w_.settings;
    if (all() || s.starsAfter > 0) {
        s.starsAfter += count;
        kit.device.remember();
        bar(s.stars);
        return;
    }
    // Stars that are still on their way arrive at once.
    if (shown_ != s.stars) { kit.forget(&flying_); while (shown_ < s.stars) { bar(shown_ + 1); if (tier(shown_).number == 0) unlock(false, false); } gifts(); }
    const int from = s.stars;
    s.stars += count;
    kit.device.remember();
    kit.play(n(477), "Stars", (float)std::min(count, 4));
    kit.play(n(477), "StarCountStart");
    fly(from, count);
}

void Wardrobe::fly(int from, int count) {
    if (count <= 0) { bar(from); kit.device.remember(); return; }
    const Tier t = tier(from);
    kit.over(&flying_, 0.7f, [this, t](float x) { n(481).size[0] = 546 * std::min(1.f, ((float)t.number + x) / (float)t.of); }, [this, t, from, count] {
        shown_ = from + 1;
        n(489).say(std::to_string(t.number + 1) + " / " + std::to_string(t.of));
        if (t.number + 1 < t.of) { fly(from + 1, count - 1); return; }
        kit.later(&flying_, 0.5f, [this, from, count] {
            unlock(false, false);
            bar(from + 1);
            kit.sound(0x493da674);
            gifts();
            if (seen() && doing_ == Closed) update();
            kit.vibrate(500);
            kit.device.remember();
            if (all()) { w_.settings.starsAfter += count - 1; bar(from + 1); kit.device.remember(); return; }
            kit.later(&flying_, 0.25f, [this, from, count] { fly(from + 1, count - 1); });
        });
    });
}

void Wardrobe::gifts() {
    const size_t c = w_.settings.wrapped.size();
    n(510).show(c > 0);
    n(511).say(std::to_string(c));
    n(499).show(c > 0);
}

// --- presents --------------------------------------------------------------------

void Wardrobe::picture(Node& image, Node* holder, const Prop* p, const std::string& none) {
    if (holder) kit.clear(*holder);
    const std::string name = p ? p->icon : none;
    if (image.image) image.image->on = !name.empty();
    if (!name.empty()) Kit::sprite(&image, name);
    if (holder && p && name.empty() && p->prefab) kit.paint(kit.add(*holder, p->prefab), w_.link.own());
}

void Wardrobe::open() {
    n(638).show(true);
    n(653).show(true);
    n(700).show(false);
    n(653).alpha = 1;
    kit.animate(n(653), "Shown");
    part_ = -1;
    update();
}

void Wardrobe::close() {
    if (!seen()) return;
    kit.forget(&presents_);
    if (doing_ != Closed) { drop(w_.settings.wrapped, gift_); kit.device.remember(); }
    doing_ = Closed;
    n(638).show(false);
    gifts();
}

bool Wardrobe::back() {
    if (!seen()) return false;
    if (part_ < 0) { close(); return true; }
    part_ = -1;
    kit.animate(n(700), "Hide");
    update();
    kit.play(n(653), "Show");
    kit.animate(n(653), "Show");
    kit.forget(&part_);
    n(653).show(true);
    kit.later(&part_, 0.4f, [this] { n(700).show(false); });
    return true;
}

void Wardrobe::update() {
    kit.forget(&presents_);
    doing_ = Closed;
    const auto& wrapped = w_.settings.wrapped;
    const bool some = !wrapped.empty(), done = all() && !some;
    n(679).show(some);
    n(654).show(!done);
    n(695).show(some);
    n(696).show(!some && !done);
    n(697).show(done);
    if (some) {
        gift_ = wrapped.back();
        picture(n(686), &n(687), prop(gift_));
        kit.play(n(680), "Enter");
        kit.animate(n(680), "CustomizationGift@In");
    }
    icons();
    gifts();
}

void Wardrobe::icons() {
    const Settings& s = w_.settings;
    for (int part = 0; part < 3; ++part) {
        const Prop* worn = nullptr;
        for (int id : s.equipped) if (const Prop* p = prop(id); p && p->part == part) worn = p;
        Node& icon = n(kIcons[part]);
        // Some things are made of several pictures; they lie on the icon.
        kit.clear(icon);
        if (icon.image) icon.image->on = !worn || !worn->icon.empty();
        if (worn && worn->icon.empty() && worn->prefab) kit.paint(kit.add(icon, worn->prefab), w_.link.own());
        else Kit::sprite(&icon, worn ? worn->icon : "C_Icon_NoItemSelected");
        int fresh = 0;
        for (int id : s.untried) if (const Prop* p = prop(id)) fresh += p->part == part;
        n(kBadges[part]).show(fresh > 0);
        n(kCounts[part]).say(std::to_string(fresh));
    }
}

void Wardrobe::present() {
    Settings& s = w_.settings;
    const Prop* p = prop(gift_);
    if (!p) return;
    if (doing_ == Closed) {
        if (s.wrapped.empty()) return;
        doing_ = Opened;
        kit.sound(0x28d498f2);
        kit.play(n(680), "Open");
        kit.animate(n(680), "CustomizationGift@Opening");
        drop(s.wrapped, gift_);
        s.untried.push_back(gift_);
        kit.device.remember();
        gifts();
        // Left alone, it goes to the others of its kind.
        kit.later(&presents_, 2, [this, part = p->part] {
            doing_ = Moving;
            kit.animate(n(680), ("CustomizationGift@MoveTo" + std::to_string(part + 1) + "Cat").c_str());
            kit.later(&presents_, 1.6f, [this] { update(); });
        });
    } else if (doing_ == Opened) {
        kit.forget(&presents_);
        kit.sound(0x1aed4b55);
        kit.animate(n(680), "CustomizationGift@TakeItem");
        wear(gift_);
        update();
    }
}

void Wardrobe::wear(int id) {
    const Prop* p = prop(id);
    if (!p) return;
    Settings& s = w_.settings;
    drop(s.untried, id);
    drop(s.wrapped, id);
    s.equipped.erase(std::remove_if(s.equipped.begin(), s.equipped.end(), [&](int o) { const Prop* q = prop(o); return !q || q->part == p->part; }), s.equipped.end());
    s.equipped.push_back(id);
    kit.device.remember();
    send();
}

void Wardrobe::states() {
    const Settings& s = w_.settings;
    for (auto& t : things_) {
        const int id = t.second;
        const bool locked = !has(s.unlocked, id) || has(s.wrapped, id), worn = has(s.equipped, id);
        Kit::of(*t.first, 799).show(locked);
        Kit::of(*t.first, 806).show(locked);
        Kit::of(*t.first, 800).show(worn);
        Kit::of(*t.first, 804).show(!locked && !worn && has(s.untried, id));
        Kit::enable(*t.first, !locked);
        Hands& h = kit.on(*t.first);
        h.deaf = locked;
        h.rank = worn ? 3 : 1;
    }
}

// ChimpClientPropsPanel: everything for one part of the body.
void Wardrobe::part(int which) {
    const bool first = part_ != which;
    part_ = which;
    kit.forget(&part_);
    if (doing_ != Closed) { kit.forget(&presents_); doing_ = Closed; }
    n(701).say(kit.say(kNames[which]));
    n(718).say(kit.say(kNames[which]));
    kit.letGo();
    kit.clear(n(702));
    things_.clear();
    std::vector<const Prop*> list;
    for (auto& p : props_) if (p.part == which && p.id != kNever) list.push_back(&p);
    std::stable_sort(list.begin(), list.end(), [](auto* a, auto* b) { return (a->id >= 19 && a->id <= 21) > (b->id >= 19 && b->id <= 21); });
    for (const Prop* p : list) {
        Node& b = kit.add(n(702), 797);
        Node& icon = Kit::of(b, 803);
        picture(icon, &icon, p);
        things_.push_back({&b, p->id});
        press(b, [this, id = p->id] {
            if (has(w_.settings.equipped, id)) return;
            kit.sound(0x1aed4b55);
            wear(id);
            states();
        });
    }
    states();
    if (!first) return;
    kit.animate(n(653), "Hide");
    n(700).show(true);
    kit.animate(n(700), "Show");
    kit.later(&part_, 0.4f, [this] { if (part_ >= 0) n(653).show(false); });
}

void Wardrobe::colours() { kit.paint(n(477), w_.link.own()); }

} // namespace chimparty
