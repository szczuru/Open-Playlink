// The title, the list of consoles and the first words with the one that was chosen.
#include "world.hpp"

namespace uno {

static const char kView[] = "prefabs/ui/titlescreen/connectionlistembeddedview";

Front::Front(World& w, bool search) : w_(w) {
    Kit& k = w.kit;
    l_ = &k.open("prefabs/ui/titlescreen");
    Node& r = *l_->root.kids[0];
    r.kind = Node::Texture;
    r.picture = "t_title_page";
    Node& bg = r.at("BgNoLogo"), & light = r.at("BgLight");
    bg.kind = light.kind = Node::Texture;
    bg.picture = "t_UI_bg_nologo";
    light.picture = "t_ui_bg_light";
    view_ = &l_->root.add(k.space.tree(kView));
    Node& place = r.at("MenuDesManagerObj");
    line_ = std::make_unique<Headline>(k, *l_, place, 1.f);
    r.at("PlayGameBtn").tap = [this] { start(); };
    Node& v = *view_;
    v.at("LeftRefreshButton").tap = v.at("RightRefreshButton").tap = [this] { w_.kit.play("ui_common_confirm"); this->search(); };
    v.at("OkButton").tap = [this] { w_.kit.play("ui_common_confirm"); join(); };
    v.at("SimpleVerticalScrollBar").show(false);
    l_->finger = [this](Phase p, float x, float y) { return state_ == List && scroll_.finger(w_.kit, p, x, y); };
    l_->tick = [this](float dt) { tick(dt); };
    l_->back = [this] { if (state_ != Title && state_ != Joining && state_ != Entering) { set(Title); w_.finder.stop(); } };
    k.choose(&r.at("PlayGameBtn"));
    set(Title);
    if (search) this->search();
}

Front::~Front() { w_.finder.stop(); w_.kit.close(l_); }

// What is shown in which state.
void Front::set(State s) {
    state_ = s;
    Node& r = l_->root, & v = *view_;
    const bool listing = s == Searching || s == NoWifi || s == NoGame || s == List || s == Joining || s == Failed;
    r.at("BgNoLogo").show(listing || s == Tips || s == Choosing);
    r.at("BgLight").show(listing);
    r.at("Menu_UNO_Panel").show(listing);
    r.at("MenuDesManagerObj").show(listing);
    if (listing && line_->text().empty()) line_->one("UI_TITLESCREEN_CONNECTION_LIST", 0.25f);
    r.at("BtnTipBg").show(s == Title);
    r.at("PlayGameBtn").show(s == Title);
    r.at("LoadingPanel").show(s == Entering);
    v.show(listing);
    v.at("SearchingSystemLabel").show(s == Searching);
    v.at("ConnectingSystemLabel").show(s == Joining);
    v.at("NoWifi").show(s == NoWifi);
    v.at("NoGameFound").show(s == NoGame);
    v.at("ConncetedError").show(s == Failed);
    v.at("ConnectionList").show(s == List);
    v.at("LeftRefreshButton").show(s == List);
    v.at("OkButton").show(s == List);
    v.at("RightRefreshButton").show(s == NoWifi || s == NoGame || s == Failed);
    dots_ = 0;
    Kit& k = w_.kit;
    k.choose(s == Title ? &r.at("PlayGameBtn") : s == List ? &v.at("OkButton") : s == NoWifi || s == NoGame || s == Failed ? &v.at("RightRefreshButton") : nullptr);
}

void Front::start() {
    Kit& k = w_.kit;
    k.play("ui_common_confirm");
    if (w_.settings.tipSeen) return search();
    set(Tips);
    w_.settings.tipSeen = true;
    k.device.remember();
    k.question("UI_PLAYLINK_MODE_TIPS_TITLE", "UI_PLAYLINK_MODE_TIPS_CONTENT", "UI_OPTION_OK", "", [this] { search(); });
}

void Front::search() {
    found_.clear();
    if (!w_.kit.device.wifi() && !w_.finder.known) return set(NoWifi);
    set(Searching);
    w_.finder.begin(w_.link.now());
}

void Front::list() {
    set(List);
    Kit& k = w_.kit;
    Node& grid = view_->at("ConnectionList/Grid");
    grid.clear();
    for (size_t i = 0; i < found_.size(); ++i) {
        Node& c = grid.add(k.space.tree("prefabs/ui/titlescreen/connectionlistcell"));
        c.p = {0, -145.f * i, 0};
        c.at("PSName").say(found_[i].name);
        c.tap = [this, i] { w_.kit.play("ui_common_tab"); pick((int)i); };
    }
    scroll_ = {};
    scroll_.content = &grid;
    scroll_.least = grid.p.y;
    scroll_.most = grid.p.y + std::max(0.f, 145.f * found_.size() - 550);
    pick(0);
}

void Front::direct(const Ps4& to) {
    w_.finder.stop();
    found_ = {to};
    list();
    join();
}

void Front::pick(int n) {
    picked_ = n;
    Node& grid = view_->at("ConnectionList/Grid");
    for (size_t i = 0; i < grid.kids.size(); ++i) { grid.kids[i]->at("Normal").show((int)i != n); grid.kids[i]->at("Selected").show((int)i == n); }
}

void Front::join() {
    if (state_ != List || picked_ >= (int)found_.size()) return;
    const auto go = [this] { set(Joining); w_.forget(); w_.link.connect(found_[picked_]); };
    if (w_.settings.named) return go();
    set(Choosing);
    openPlayer(w_, [this, go](bool ok) {
        if (!ok) return search();
        w_.settings.named = true;
        w_.kit.device.remember();
        go();
    });
}

void Front::tick(float dt) {
    scroll_.tick(dt);
    dots_ += dt;
    const std::string dots((size_t)(dots_ / 0.5f) % 3 + 1, '.');
    Kit& k = w_.kit;
    if (state_ == Searching) {
        view_->at("SearchingSystemLabel").say(k.words("UI_MOBILE_CONNECT_SEARCHING") + dots);
        if (!w_.finder.searching()) { found_ = w_.finder.found; if (found_.empty()) set(NoGame); else list(); }
    }
    if (state_ == Joining) {
        std::string t = k.words("UI_MOBILE_CONNECT_CONNECTING");
        const size_t at = t.find("{0}");
        if (at != std::string::npos) t.replace(at, 3, found_.empty() ? "" : found_[picked_].name);
        view_->at("ConnectingSystemLabel").say(t + dots);
        if (w_.link.failed()) set(Failed);
    }
    if (state_ == Entering) { waited_ += dt; enter(); }
}

void Front::opened() {
    const Settings& s = w_.settings;
    Data d = Data::object("UNOPlayLink.MobilePlaylinkRequestLogin");
    d.add("PlayerName", s.name).add("PlayerAvatarIndex", w_.avatar()).add("mid", w_.id).add("platform", w_.kit.device.platform());
    d.add("osVersion", w_.kit.device.platform()).add("hardware", "Open PlayLink").add("appVersion", "1.0.2");
    w_.link.send(Login, d);
    told_ = allowed_ = ended_ = false;
    waited_ = 0;
    set(Entering);
}

void Front::closed() { if (state_ == Joining || state_ == Entering) set(Failed); }

// Once the console has said who is who: the one with the first phone begins, the others say that they are there.
void Front::enter() {
    if (!told_ && allowed_ && !w_.waitsForHost && w_.link.self >= 0 && (w_.host >= 0 || waited_ > 2)) {
        told_ = true;
        w_.awaited = w_.isHost() ? w_.tell(EnterTitle, "MobileEnterTitleScreen", Pad::None, {}) : w_.say(Pad::None);
    }
    if (told_ && ended_ && w_.toMenu) { auto f = w_.toMenu; f(""); }      // this object is gone then
}

void Front::heard(int id, const Data& d) {
    if (id == TooMany) {
        if (d.asInt() <= 4) { allowed_ = true; return; }
        w_.leaving = true;
        w_.link.close("too many players");
        set(Tips);
        w_.kit.question("UI_MOBILE_CONNECT_ERROR_UNABLE", "UI_MOBILE_CONNECT_ERROR_TOOMANYTEXT", "UI_OPTION_OK", "", [this] { search(); });
    } else if (id == LoadingEnd) ended_ = d.asBool();
    else if (id == SelfJoinsLobby && !d["IsHostInLocalLobby"].asBool()) ended_ = true;
}

} // namespace uno
