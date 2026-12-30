// What only single minigames have. Screens of their own start with 22; names in capitals are those of the original.
#include "client.hpp"
#include "../../../knowledge-is-power/port/core/text.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace frantics {

using playlink::Vec;

namespace {

// --- the hub between the minigames ------------------------------------------

class WalkUi : public Special {
    enum { GameList = 22, Tactical = 23 };
    std::unique_ptr<Dialogue> talk_;
    bool answered_ = false;
    std::string listed_;
public:
    explicit WalkUi(Client& cl) : Special(cl, 418) {
        for (int i : {419, 423, 431}) n(i).show(false);
        talk_ = std::make_unique<Dialogue>(w, n(431));
        kit.click(n(432), [this] {
            if (answered_) return;
            answered_ = true;
            n(432).show(false);
            talk_->answer();
            kit.sound(0x17363019);
            kit.later(this, 0.5f, [this] { w.link.send(Kind::Ready); });
        }, 8);
    }
    bool has(int s) const override { return s == GameList || s == Tactical; }

    Node& row(const std::string& text) {
        Node& b = kit.add(n(425), 1280);
        kit.paint(b, w.link.own());
        b.element.on = true;
        b.element.v[3] = 400;                               // preferred height
        Kit::of(b, 1284).say(text);
        return b;
    }
    void list() {
        kit.clear(n(425));
        n(425).at[1] = 0;
        const Bytes& ids = state().bytes("EnabledGamesIds");
        for (size_t i = ids.size(); i--;) {
            const int id = ids[i];
            kit.click(row(kit.upper(kit.level(id)["title"].asString())), [this, id] { kit.sound(0x17363019); if (kit.level(id)["modes"].asInt()) modes(id); else load(id, 0); }, 1);
        }
    }
    void modes(int id) {
        kit.clear(n(425));
        n(425).at[1] = 0;
        for (auto& m : {std::pair<int, const char*>{1, "TUTORIAL"}, {2, "NORMAL"}}) {
            const int mode = m.first;
            kit.click(row(m.second), [this, id, mode] { kit.sound(0x17363019); load(id, mode); }, 1);
        }
    }
    void load(int id, int mode) { w.link.send(Kind::LoadScene, Writer().packed((uint32_t)id).packed((uint32_t)mode).data); }

    void enter(int s) override {
        if (s == GameList) { n(423).show(true); kit.portrait(n(426), w.link.own()); list(); }
        if (s != Tactical) return;
        answered_ = false;
        n(431).show(true);
        n(432).show(true);
        tip();
    }
    void tip() {
        const std::string key = state().text("TacticalGameKey");
        const PlayerInfo* other = w.link.player(state().text("OtherPlayerGuid"));
        if (key.empty()) { talk_->fox(kit.say("WALK_GeneralTip")); return; }
        std::string text = kit.say("POSTGAME_" + key);
        if (other) text += "\n" + marked(kit.nameOf(*other));
        talk_->fox(text, other ? kit.animal(other->avatar).message : "");
        if (Node* t = talk_->node.number(1503); t && t->text && other) t->text->accent = kit.colour(other, Kit::Avatar);
    }
    void leave(int) override { n(423).show(false); n(431).show(false); talk_->clear(); kit.forget(this); }
    void changed() override {
        const Bytes& b = state().bytes("EnabledGamesIds");
        const std::string now(b.begin(), b.end());
        if (n(423).active && now != listed_) list();
        listed_ = now;
    }
};

// --- auctions ---------------------------------------------------------------

struct AuctionIds {
    const char* script;
    int bid, name, about, texts, slider, fill, handle, arrow, follow, coins, one, four, oneAt, fourAt, many, manyAt, all, allText, place, result, picture, resultText, resultItem, end, tutorial;
};
const AuctionIds kAuction{"AuctionClientUI", 330, 334, 335, 333, 339, 342, 345, 346, 336, 337, 350, 352, 351, 353, 358, 359, 354, 356, 349, 360, 362, 363, 364, 365, 0};
const AuctionIds kFinal{"FinalClientUI", 552, 555, 556, 554, 560, 563, 566, 567, 557, 558, 572, 607, 573, 608, 605, 606, 600, 603, 571, 609, 612, 613, 614, 615, 570};

class AuctionUi : public Special {
    enum { Auctioning = 22, BidItem = 23, Won = 24, LostIt = 25 };
    const AuctionIds& i_;
    bool final_, begun_ = false, slides_ = false;
    int bid_ = 0, most_ = 0, chosen_ = -1, mode_ = 0;
    std::vector<Node*> buttons_;
    Node* place_ = nullptr;

    int boost(int k) const { const Bytes& b = state().bytes("Boosts"); return k >= 0 && k < (int)b.size() ? b[(size_t)k] : -1; }
    bool crowns() const { return final_ ? c.data("PlayFinalGame") == 2 : c.level == AuctionBC; }

    void value(int v) {
        bid_ = std::clamp(v, 0, std::max(0, most_));
        const float part = most_ > 0 ? (float)bid_ / (float)most_ : 0;
        Node &f = n(i_.fill), &h = n(i_.handle);
        f.high[0] = part;
        h.low[0] = h.high[0] = part;
        n(i_.coins).say(std::to_string(bid_) + "/" + std::to_string(most_));
        // It follows the handle and stays on the screen (AttemptFollowUI).
        Node& follow = n(i_.follow);
        const float room = std::max(0.f, kit.wide() / 2 - follow.size[0] / 2 - 50);
        follow.at[0] = std::clamp(n(i_.slider).at[0] - 5 + (part - 0.5f) * (n(i_.slider).size[0] - 20), -room, room);
    }
    void sliding(bool on) {
        slides_ = on;
        kit.enable(n(i_.slider), on);
        n(i_.follow).show(on);
        n(i_.arrow).show(on);
    }
    void begin() {
        n(i_.result).show(false);
        n(i_.end).show(false);
        for (int p : {i_.all, i_.one, i_.four, i_.many}) n(p).show(false);
        n(i_.slider).show(false);
        sliding(false);
        n(i_.bid).show(true);
        n(i_.texts).show(true);
        n(i_.name).show(true);
        n(i_.about).show(true);
        n(i_.about).say("");
        most_ = c.data("MoneyForBidding");
        chosen_ = -1;
        if (!begun_) { begun_ = true; bid_ = final_ ? most_ : 0; }
        value(bid_);
        n(i_.name).say(kit.say("AUCTION_ChooseItem"));
        n(i_.place).show(true);
        kit.enable(*place_, false);
        kit.interacted(*place_);
        const int count = (int)state().bytes("Boosts").size();
        mode_ = count <= 3 ? 0 : count == 4 ? 1 : 2;
        if (mode_ == 0) n(i_.slider).show(true);
        n(i_.allText).say(kit.say("AUCTION_AllCoins", std::to_string(most_)));
        Node& at = n(mode_ == 0 ? i_.oneAt : mode_ == 1 ? i_.fourAt : i_.manyAt);
        n(i_.texts).at[0] = at.at[0];
        n(i_.texts).at[1] = at.at[1];
        Node& panel = n(mode_ == 0 ? i_.one : mode_ == 1 ? i_.four : i_.many);
        kit.clear(panel);
        panel.show(true);
        buttons_.clear();
        const float size = top->script(i_.script)["m_ButtonScale"].asFloat(1);
        for (int k = 0; k < count; ++k) {
            Node& b = kit.add(panel, crowns() ? 1309 : 1320);
            kit.paint(b, w.link.own());
            if (size > 0) Kit::scale(b, size);
            if (crowns()) {
                const int t = boost(k), which = t == 5 || t == 0x2a ? 0 : t == 6 || t == 0x2b ? 1 : t == 0x2c ? 2 : -1;
                for (int q = 0; q < 3; ++q) Kit::of(b, 1317 + q).show(q == which);
                const auto& colours = b.script("AuctionBCButton")["m_PillowColors"].items();
                if (Node& p = Kit::of(b, 1316); p.image && k < (int)colours.size()) p.image->colour = colourOf(colours[(size_t)k]);
            } else Kit::sprite(&Kit::of(b, 1326), kit.item(boost(k)).sprite);
            buttons_.push_back(&b);
            kit.click(b, [this, k] { pick(k); }, 3);
        }
    }
    void pick(int k) {
        chosen_ = k;
        const Item it = kit.item(boost(k));
        n(i_.name).say(kit.say(it.name));
        n(i_.about).say(kit.say(it.about));
        if (i_.tutorial) { kit.clear(n(i_.tutorial)); if (it.tutorial) kit.add(n(i_.tutorial), it.tutorial); }
        kit.enable(*place_, true);
        kit.interacted(*place_, false);
        for (size_t q = 0; q < buttons_.size(); ++q) { kit.play(*buttons_[q], "Clicked", (int)q == k); Kit::of(*buttons_[q], crowns() ? 1314 : 1325).show((int)q == k); }
        if (mode_ == 0) sliding(true);
        else {
            // Below the item, not beyond the edge.
            Node &all = n(i_.all), &b = *buttons_[(size_t)k];
            all.show(true);
            const Vec p = b.world(b.is[0] / 2, b.is[1] / 2);
            const float size = b.scale[0], x = (p.x - kit.safe().x) / kit.units() - kit.wide() / 2, y = kit.high() / 2 - (p.y - kit.safe().y) / kit.units();
            const float room = std::max(0.f, kit.wide() / 2 - 10 - all.size[0] / 2), to = std::clamp(x, -room, room);
            Kit::at(all, to, y - 300 * size - n(i_.bid).at[1]);
            if (Node* arrow = all.number(final_ ? 604 : 357)) arrow->at[0] = 23.7f + x - to;
            // Above the panel (it had been moved to the button and back).
            auto& kids = all.parent->kids;
            for (size_t q = 0; q + 1 < kids.size(); ++q) if (kids[q].get() == &all) std::swap(kids[q], kids[q + 1]);
        }
        value(bid_);
    }
    void bid() {
        if (chosen_ < 0) return;
        w.link.send(Kind::Bid, Writer().packed((uint32_t)(mode_ == 0 ? bid_ : most_)).packed((uint32_t)chosen_).data);
        result(chosen_);
        kit.interacted(*place_);
    }
    void result(int k) {
        n(i_.bid).show(false);
        n(i_.place).show(false);
        n(i_.result).show(true);
        Node& p = n(i_.picture);
        p.show(k >= 0);
        if (k >= 0) {
            const Item it = kit.item(boost(k));
            Kit::sprite(&p, it.sprite);
            n(i_.resultText).say(kit.say("AUCTION_YouBidOn"));
            n(i_.resultItem).say(kit.say(it.name));
        } else { n(i_.resultText).say(kit.say("AUCTION_YouDidNotBid")); n(i_.resultItem).say(""); }
    }
    void hide() {
        for (int p : {i_.result, i_.end, i_.all, i_.one, i_.four, i_.many, i_.slider, i_.bid, i_.place}) n(p).show(false);
        sliding(false);
        if (i_.tutorial) kit.clear(n(i_.tutorial));
    }
public:
    explicit AuctionUi(Client& cl) : Special(cl, cl.level == Final ? 551 : 329), i_(c.level == Final ? kFinal : kAuction), final_(c.level == Final) {
        place_ = &kit.add(n(i_.place), 1280);
        Kit::at(*place_, 0, 0);
        Kit::of(*place_, 1284).say(kit.say("AUCTION_PlaceBid"));
        kit.click(*place_, [this] { bid(); }, 2);
        Node& s = n(i_.slider);
        s.handler = true;
        Hands& h = kit.on(s);
        auto drag = [this](Vec at) { if (slides_) value((int)std::lround((at.x / std::max(1.f, n(i_.slider).is[0] - 20) + 0.5f) * (float)most_)); };
        h.down = [drag, this](Vec at) { if (!kit.pad) drag(at); };
        h.move = drag;
        h.rank = 0;
        hide();
    }
    bool has(int s) const override { return s >= Auctioning && s <= LostIt; }
    int help(int s) const override { return s == Auctioning ? 1 : 0; }
    void enter(int s) override {
        if (s == Auctioning) begin();
        if (s == BidItem) result(c.data("SelectedStand"));
        if (s == Won || s == LostIt) { hide(); n(i_.end).show(true); n(i_.end).say(kit.say(s == Won ? "AUCTION_YOU_WON_BID" : "AUCTION_YOU_LOST_BID")); }
    }
    void leave(int) override { hide(); }
    void changed() override {
        if (final_) {
            const auto& icons = (*c.settings)["ButtonIcons"].items();
            const size_t t = (size_t)c.data("PlayerType");
            if (t < icons.size()) c.pressIcon(named(icons[t]));
        }
        if (c.shown() == Auctioning && n(i_.bid).active && (c.data("MoneyForBidding") != most_ || state().bytes("Boosts").size() != buttons_.size())) begin();
    }
    bool step(int dx, int) override {
        // With the slider chosen, left and right move it.
        if (!dx || !slides_ || c.shown() != Auctioning || kit.chosen() != &n(i_.slider)) return false;
        value(bid_ + dx * std::max(1, most_ / 20));
        return true;
    }
};

// --- chairs: a trap on the map ----------------------------------------------

class ChairUi : public Special {
    enum { Mine = 22 };
    Node* confirm_;
    std::vector<uint32_t> mask_;
    int wide_ = 0, high_ = 0, round_ = -2;
    Vec at_, cursor_;
    bool sure_ = false;
public:
    explicit ChairUi(Client& cl) : Special(cl, 389), confirm_(&kit.add(*top, 1280)) {
        top->show(false);
        Kit::of(*confirm_, 1284).say(kit.say("CHAIR_PlaceMineButtonText"));
        n(393).show(false);
        Node& map = n(390);
        map.handler = true;
        Hands& h = kit.on(map);
        h.deaf = true;
        h.up = [this](Vec at, bool still) { if (still) place(at); };
        kit.click(*confirm_, [this] {
            if (sure_) return;
            sure_ = true;
            kit.sound(0x5197cdf9);
            kit.sound(0x17363019);
            kit.enable(*confirm_, false);
            w.link.send(Kind::Map, Writer().real(at_.x).real(at_.y).data);
        }, 2);
    }
    bool has(int s) const override { return s == Mine; }
    int help(int s) const override { return s == Mine ? 2 : 0; }
    void place(Vec at) {
        Node& map = n(390);
        const Vec p{at.x / std::max(1.f, map.is[0]) + 0.5f, at.y / std::max(1.f, map.is[1]) + 0.5f};
        if (p.x < 0 || p.y < 0 || p.x >= 1 || p.y >= 1 || sure_) return;
        if (wide_) {
            const uint32_t c = mask_[(size_t)((1 - p.y) * (float)(high_ - 1)) * wide_ + (size_t)(p.x * (float)wide_)];
            const float grey = ((float)(c & 255) * 0.299f + (float)(c >> 8 & 255) * 0.587f + (float)(c >> 16 & 255) * 0.114f) / 255 * ((float)(c >> 24) / 255);
            if (grey <= 0.5f) return;
        }
        kit.sound(0x3f76420e);
        at_ = p;
        cursor_ = at;
        n(391).show(true);
        Kit::at(n(391), at.x, at.y);
        confirm_->show(true);
        kit.enable(*confirm_, true);
    }
    void level() {
        const Json& s = top->script("ChairClientUI");
        const int r = state().on("IsTutorial") ? -1 : std::clamp(c.data("CurrentRound"), 0, (int)s["m_LevelData"].items().size() - 1);
        if (r == round_) return;
        round_ = r;
        const Json& l = r < 0 ? s["m_TutorialLevelData"] : s["m_LevelData"].items()[(size_t)r];
        Kit::sprite(&n(390), named(l["MapSprite"]));
        wide_ = 0;
        kit.pixels(named(l["MapMaskSprite"]), mask_, wide_, high_);
    }
    void changed() override { level(); }
    void enter(int s) override {
        top->show(s == Mine);
        if (s != Mine) return;
        sure_ = false;
        cursor_ = {};
        n(391).show(false);
        confirm_->show(false);
        level();
        c.look();
    }
    void leave(int) override { top->show(false); }
    bool step(int dx, int dy) override {                    // a mark for those who have no finger
        if (c.shown() != Mine || sure_) return false;
        for (int k = 1; k < 12; ++k) {
            const Vec to{cursor_.x + (float)(dx * 70 * k), cursor_.y - (float)(dy * 70 * k)};
            const Vec old = at_;
            place(to);
            if (at_.x != old.x || at_.y != old.y) break;
        }
        return true;
    }
    void players() override { kit.interacted(*confirm_); }
};

// --- traps on a field -------------------------------------------------------

class TrappyUi : public Special {
    enum { Place = 22 };
    static constexpr float kCell = 136, kLeft = 35, kDown = 425;
    static constexpr int kFrom = 2;
    Node* confirm_;
    std::vector<std::pair<int, int>> blocked_;
    std::vector<Node*> marks_;
    int x_ = -1, y_ = -1, sizeX_ = 0, sizeY_ = 0;
    std::pair<int, int> pressed_{-9, -9};

    bool taken(int x, int y) const { return std::find(blocked_.begin(), blocked_.end(), std::make_pair(x, y)) != blocked_.end(); }
    bool free(int x, int y) const { return x >= kFrom && x < sizeX_ && y > 1 && y < sizeY_ && y != sizeY_ - 1 && !taken(x, y); }
    std::pair<int, int> cell(Vec at) const {
        const Node& m = n(445);
        return {(int)std::floor((at.x + m.is[0] / 2 - kLeft) / kCell) + kFrom, (int)std::floor((at.y + m.is[1] / 2 - kDown) / kCell)};
    }
public:
    explicit TrappyUi(Client& cl) : Special(cl, 443), confirm_(&kit.add(n(445), 1280)) {
        Kit::at(*confirm_, 0, -870);
        Kit::of(*confirm_, 1284).say(kit.say("TRAPPY_Place_A_Mine"));
        Node& map = n(445);
        map.handler = true;
        Hands& h = kit.on(map);
        h.deaf = true;
        h.down = [this](Vec at) { pressed_ = cell(at); };
        h.up = [this](Vec at, bool still) { if (still && cell(at) == pressed_) pick(pressed_.first, pressed_.second); };
        kit.click(*confirm_, [this] {
            if (x_ < 0) return;
            kit.sound(0x5197cdf9);
            w.link.send(Kind::TrapPosition, Writer().packed((uint32_t)x_).packed((uint32_t)y_).i32(c.data("TrapToPlace")).data);
        }, 2);
        n(445).show(false);
    }
    bool has(int s) const override { return s == Place; }
    void pick(int x, int y) {
        if (!free(x, y)) return;
        kit.sound(0x3f76420e);
        x_ = x;
        y_ = y;
        const bool spring = c.data("TrapToPlace") != 0;
        Node& t = n(spring ? 451 : 448);
        t.show(true);
        Kit::at(t, kLeft + kCell * (float)(x - kFrom) + (spring ? 0 : 0), kDown + kCell * (float)y);
        kit.enable(*confirm_, true);
        kit.interacted(*confirm_, false);
    }
    void items(const char* name, bool safe) {
        const Bytes& b = state().bytes(name);
        for (size_t i = 0; i + 1 < b.size(); i += 2) {
            const int x = b[i], y = b[i + 1];
            if (!taken(x, y)) blocked_.push_back({x, y});
            if (!safe) continue;
            for (auto& d : {std::pair<int, int>{-1, 0}, {1, 0}, {0, 1}, {0, -1}}) {
                const int p = x + d.first, q = y + d.second;
                if (p >= 0 && q >= 0 && p < sizeX_ && q < sizeY_ && !taken(p, q)) blocked_.push_back({p, q});
            }
        }
    }
    void enter(int s) override {
        n(445).show(s == Place);
        if (s != Place) return;
        kit.vibrate(250);
        sizeX_ = c.data("FieldsSizeX");
        sizeY_ = c.data("FieldsSizeY");
        blocked_.clear();
        items("BallonPosition", true);
        items("ObstaclesPosition", false);
        items("SpikesPosition", false);
        items("PlayersPosition", true);
        for (Node* m : marks_) kit.destroy(*m);
        marks_.clear();
        // One mark for a row of cells that no trap may be on.
        Node& map = n(445);
        for (int y = 0; y < sizeY_; ++y)
            for (int x = kFrom; x < sizeX_;) {
                int to = x;
                while (to < sizeX_ && !free(to, y)) ++to;
                if (to > x) {
                    auto copy = n(452).copy();
                    copy->id = -1;
                    copy->show(true);
                    copy->size[0] = kCell * (float)(to - x);
                    Kit::at(*copy, kLeft + kCell * (float)(x - kFrom), kDown + kCell * (float)y);
                    copy->parent = &map;
                    marks_.push_back(copy.get());
                    map.kids.insert(map.kids.begin() + 1, std::move(copy));
                }
                x = to + 1;
            }
        x_ = y_ = -1;
        for (int i : {448, 450, 451, 452}) n(i).show(false);
        kit.enable(*confirm_, false);
        kit.interacted(*confirm_);
    }
    void leave(int) override { n(445).show(false); }
    bool step(int dx, int dy) override {
        if (c.shown() != Place) return false;
        int x = x_ < 0 ? (kFrom + sizeX_) / 2 : x_, y = y_ < 0 ? sizeY_ / 2 : y_;
        for (int k = 0; k < 30; ++k) {
            x += dx;
            y -= dy;
            if (x < kFrom || y < 0 || x >= sizeX_ || y >= sizeY_) break;
            if (free(x, y)) { pick(x, y); break; }
        }
        return true;
    }
};

// --- cars and rockets made of presents --------------------------------------

class PartsUi : public Special {
    enum { RaceComplete = 100 };
    const bool hot_;
    std::unique_ptr<Hold> gas_;
    bool refresh_ = false;
    int panel() const { return hot_ ? 396 : 548; }
    int text() const { return hot_ ? 397 : 549; }
public:
    explicit PartsUi(Client& cl) : Special(cl, cl.level == Hot ? 395 : 546), hot_(c.level == Hot) {
        n(panel()).show(false);
        if (!hot_) return;
        Node& b = kit.add(*top, 1452);
        Kit::at(b, 0, -520);
        Kit::sprite(&Kit::of(b, 1459), named((*c.settings)["ButtonSprite2D"]));
        gas_ = std::make_unique<Hold>(kit, b, 1);
        gas_->noise = gas_->once = false;
        gas_->down = [this] { w.link.send(Kind::Down, Writer().packed(0).data); };
        gas_->up = [this] { w.link.send(Kind::Up, Writer().packed(0).data); };
        b.show(false);
    }
    bool has(int s) const override { return s == RaceComplete; }
    int help(int s) const override { return s == PlayerChoice ? 3 : 0; }

    void part() {
        const std::string all = state().text(hot_ ? "CurrentGiftPartString" : "CurrentPartString");
        const int category = std::atoi(all.c_str());
        const size_t colon = all.find(':');
        if (colon == std::string::npos) return;
        const int type = std::atoi(all.c_str() + colon + 1);
        static const char* const hot[] = {"m_FrameDefinitions", "m_EngineDefinitions", "m_WheelDefinitions", "m_BoostItemDefinitions"};
        static const char* const rocket[] = {"m_FrameDefinitions", "m_BoosterDefinitions", "m_SpecialDefinitions", "m_BoostItemDefinitions"};
        if (category < 0 || category > 3) return;
        for (auto& d : (*c.rules)[(hot_ ? hot : rocket)[category]].items()) {
            if (d["Type"].asInt() != type) continue;
            std::string name = d["DisplayName"].asString();
            if (hot_ && category == 2) { const int at = c.data("CurrentPartPosition"); if (at == 2) name += "Rear"; if (at == 3) name += "Front"; }
            c.choice().about(named(d["UISprite"]), kit.say(name), d["Description"].asString().empty() ? "" : kit.say(d["Description"].asString()));
            return;
        }
    }
    void remind() { c.look(); kit.later(this, 7, [this] { remind(); }); }
    void players() override { if (c.shown() == PlayerChoice) part(); }
    void enter(int) override {
        const int s = c.shown();
        kit.forget(this);
        if (gas_) {
            const bool on = s == ActionButton && state().on("UseProgressButton");
            gas_->node.show(on);
            if (on) {
                c.showPress(false);
                gas_->seconds = (float)state().number("ProgressButtonDuration");
                kit.vibrate((*c.rules)["RaceStartVibrationLength"].asInt(500));
            }
        }
        if (s == PlayerChoice) {
            if (!state().on("IsPlayersTurn")) { c.go(WaitForOthers); return; }
            part();
            kit.later(this, 7, [this] { remind(); });
        }
        n(panel()).show(s == RaceComplete);
        if (s == RaceComplete) {
            static const char* const places[] = {"GEN_FinishedNot", "GEN_Finished1st", "GEN_Finished2nd", "GEN_Finished3rd", "GEN_Finished4th"};
            const int at = c.data("CurrentRacePosition");
            n(text()).say(kit.say(places[at >= 1 && at <= 4 ? at : 0]));
        }
    }
    void leave(int) override { n(panel()).show(false); }
    void chosen(const std::string& guid) override { kit.forget(this); w.link.send(Kind::Gift, Writer().string(guid).u8(1).data); }
    void changed() override {
        if (gas_) {
            const bool r = state().on("DoRefreshProgressButton");
            if (r && !refresh_) gas_->fill(0);
            refresh_ = r;
            gas_->seconds = (float)state().number("ProgressButtonDuration");
            kit.enable(gas_->node, state().on("ActionButtonInteractable"));
        }
        if (c.shown() == PlayerChoice) { if (state().on("IsPlayersTurn")) part(); else c.go(WaitForOthers); }
    }
    void tick(float dt) override { if (gas_) gas_->tick(dt, dt == 0); }
};

// --- boxers with doughnuts --------------------------------------------------

class PsychoUi : public Special {
public:
    explicit PsychoUi(Client& cl) : Special(cl, 398) { show(); }
    void show() {
        const int count = c.data("ExplosiveDonutCount"), s = c.shown();
        const bool on = s != WinGame && s != LoseGame;
        n(399).show(on && count == 1);
        n(403).show(on && count > 1);
    }
    void enter(int) override { show(); }
    void changed() override { show(); }
};

// --- one text ---------------------------------------------------------------

class FlapUi : public Special {
public:
    explicit FlapUi(Client& cl) : Special(cl, 412) {}
    bool has(int s) const override { return s == 22; }
    void enter(int s) override { n(413).show(s == 22); if (s == 22) n(413).say(kit.say("SECRET_C_AnimalResponse")); }
    void leave(int) override { n(413).show(false); }
};

class PrisonUi : public Special {
public:
    explicit PrisonUi(Client& cl) : Special(cl, 455) { enter(0); }
    bool has(int s) const override { return s >= 22 && s <= 27; }
    void enter(int s) override {
        n(456).show(s == 26);
        n(460).show(s == 23);
        n(462).show(s == 24);
        n(458).show(s == 25);
        n(464).show(s == 27);
    }
    void leave(int) override { enter(0); }
};

// --- parachutes -------------------------------------------------------------

class ChuUi : public Special {
    enum { Tumbling = 0x17, Pulled = 0x19, Fallen = 0x1a, Pull = 0x1b };
    std::unique_ptr<Hold> pull_;
    bool glowed_ = false;
    void bomb() { const int s = c.shown(); n(543).show((s == Tumbling || s == Pull) && state().on("ShowBombIcon")); }
public:
    explicit ChuUi(Client& cl) : Special(cl, 534) {
        Node& b = kit.add(n(542), 1452);
        const Json& s = top->script("ChuClientUI");
        Kit::at(b, 0, s["m_ButtonOffsetY"].asFloat(-520));
        Kit::sprite(&Kit::of(b, 1459), named(s["m_ButtonImage"]));
        pull_ = std::make_unique<Hold>(kit, b, 1);
        pull_->down = [this] { w.link.send(Kind::Down, Writer().packed(0).data); };
        pull_->up = [this] { w.link.send(Kind::Up, Writer().packed(0).data); };
        enter(0);
    }
    bool has(int s) const override { return s == Tumbling || (s >= Pulled && s <= Pull); }
    void enter(int s) override {
        n(540).show(s == Tumbling);
        n(535).show(s == Pulled);
        n(538).show(s == Fallen);
        n(542).show(s == Pull);
        c.pointer = s == Pull;
        if (s == Pull) { glowed_ = false; pull_->fill(0); }
        changed();
    }
    void leave(int) override { enter(0); }
    void changed() override {
        bomb();
        const bool can = state().on("ActionButtonInteractable");
        kit.enable(pull_->node, can);
        pull_->seconds = std::max(0.05f, (float)state().number("PullDuration") - 0.1f);
        if (c.shown() == Pull && can && state().on("ActionButtonDoAttract") && !glowed_) { glowed_ = true; kit.vibrate(500); kit.interacted(pull_->node, false); }
    }
    void tick(float dt) override { pull_->tick(dt, dt == 0); }
};

// --- the fox calls ----------------------------------------------------------

class SecretUi : public Special {
    enum { FoxCall = 22, FoxTalk = 23, AcceptMessage = 24, ReadMessage = 25 };
    std::unique_ptr<Dialogue> talk_;
    double begun_ = -1;
    int step_ = 0;
    void ring() { kit.vibrate((*c.rules)["CallVibrationDuration"].asInt(2000)); kit.later(this, (*c.rules)["CallVibrationInterval"].asFloat(2.5f), [this] { ring(); }); }
    void quiet() { kit.hush(0x1cef8cf0); kit.hush(0x360942d5); kit.forget(this); }
public:
    explicit SecretUi(Client& cl) : Special(cl, 479) {
        talk_ = std::make_unique<Dialogue>(w, n(504));
        for (int i : {480, 492, 504, 506, 511, 516, 521, 532}) n(i).show(false);
        talk_->node.show(false);
        kit.click(n(488), [this] {
            if (c.shown() != FoxCall) return;
            kit.enable(n(488), false);
            quiet();
            kit.sound(0x733695e);
            w.link.send(Kind::CallAccepted);
        }, 9);
        kit.click(n(506), [this] { kit.sound(0x17363019); n(506).show(false); c.go(ReadMessage); }, 9);
        kit.click(n(511), [this] { if (step_ != 1) return; step_ = 2; n(511).show(false); kit.later(this, 0.5f, [this] { n(516).show(true); }); }, 9);
        kit.click(n(516), [this] {
            if (step_ != 2) return;
            step_ = 3;
            n(516).show(false);
            talk_->answer();
            kit.later(this, 0.5f, [this] { w.link.send(Kind::AllDone); });
        }, 9);
    }
    ~SecretUi() override { quiet(); }
    bool has(int s) const override { return s >= FoxCall && s <= ReadMessage; }
    void mission() {
        const Json* m = nullptr;
        for (auto& i : (*c.rules)["Missions"].items()) if (i["Type"].asInt() == c.data("MissionType")) m = &i;
        if (!m) return;
        const PlayerInfo* other = w.link.player(state().text("TargetPlayerGuid"));
        std::string text;
        if ((*m)["Type"].asInt() == 4) text = kit.say((*m)["MessageText"].asString() + "_" + kip::toUpper(state().text("NextGameName")));
        else text = kit.say((*m)["MessageText"].asString(), other ? marked(kit.say(kit.animal(other->avatar).name)) : "");
        talk_->fox(text, (*m)["ShowImage"].asInt() && other ? kit.animal(other->avatar).message : "");
        if (Node* t = talk_->node.number(1503); t && t->text && other) t->text->accent = kit.colour(other, Kit::Avatar);
        kit.vibrate((*c.rules)["MessageVibrationDuration"].asInt(1000));
    }
    void enter(int s) override {
        if (s == FoxCall) { n(480).show(true); kit.enable(n(488), true); kit.interacted(n(488), false); kit.sound(0x1cef8cf0); ring(); }
        if (s == FoxTalk) {
            n(492).show(true);
            n(496).say("00:00");
            begun_ = kit.now + 0.5;
            kit.later(this, 0.5f, [this] {
                w.link.send(Kind::CallStarted);
                const bool there = state().on("PlayImportantClientVOOnServer");
                const float length = kit.voice(0x360942d5, !there);
                kit.later(this, length, [this] { w.link.send(Kind::CallDone); });
            });
        }
        if (s == AcceptMessage) {
            n(504).show(true);
            n(532).show(false);
            talk_->node.show(false);
            mission();
            kit.play(n(526), "In");
            n(506).show(true);
            kit.interacted(n(506), false);
        }
        if (s == ReadMessage) {
            n(504).show(true);
            step_ = 1;
            kit.play(n(526), "Out");
            kit.later(this, 1.2f, [this] {
                n(532).show(true);
                talk_->node.show(true);
                kit.later(this, 0.5f, [this] { n(511).show(true); });
            });
        }
    }
    void leave(int s) override {
        if (s == FoxCall) { quiet(); n(480).show(false); }
        if (s == FoxTalk) { quiet(); n(492).show(false); begun_ = -1; }
        if (s >= AcceptMessage) { kit.forget(this); for (int i : {506, 511, 516}) n(i).show(false); if (s == ReadMessage || c.shown() != ReadMessage) n(504).show(false); }
    }
    void paused(bool on) override { if (on) { kit.hush(0x1cef8cf0); } else if (c.shown() == FoxCall) kit.sound(0x1cef8cf0); }
    void tick(float) override {
        if (begun_ < 0) return;
        const int s = std::max(0, (int)(kit.now - begun_));
        char t[24];
        std::snprintf(t, sizeof t, "%02d:%02d", s / 60 % 100, s % 60);
        n(496).say(t);
    }
};

class PlainUi : public Special {
public:
    explicit PlainUi(Client& cl) : Special(cl) {}
};

} // namespace

std::unique_ptr<Special> special(Client& c) {
    switch (c.level) {
        case Walk: return std::make_unique<WalkUi>(c);
        case Auction: case AuctionBC: case Final: return std::make_unique<AuctionUi>(c);
        case Chair: return std::make_unique<ChairUi>(c);
        case Trappy: return std::make_unique<TrappyUi>(c);
        case Hot: case Rocket: return std::make_unique<PartsUi>(c);
        case Psycho: return std::make_unique<PsychoUi>(c);
        case Flap: return std::make_unique<FlapUi>(c);
        case Prison: return std::make_unique<PrisonUi>(c);
        case Chu: return std::make_unique<ChuUi>(c);
        case Secret: return std::make_unique<SecretUi>(c);
        default: return std::make_unique<PlainUi>(c);       // Kings, Heavy, Jog, Bouncy, Ice, Lock, Bike, Pass: only what all have
    }
}

} // namespace frantics
