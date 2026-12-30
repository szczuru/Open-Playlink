// Who the player is: a photo, an animal and a name, then the crate to be shaken (CustClientUI, CustScreenManager and its screens).
#include "client.hpp"
#include "../../../../shared/core/program.hpp"
#include "../../../knowledge-is-power/port/core/text.hpp"
#include "../../../knowledge-is-power/port/platform/common/camera.hpp"

#include <algorithm>
#include <cmath>

namespace frantics {

using playlink::Vec;

namespace {

// Kept while the program runs (CustClientPlayerStorage): a player who comes back need not do it again.
struct Kept { Bytes photo; std::string name; bool heard = false; } kept;

std::string trimmed(std::string s) {
    while (!s.empty() && (unsigned char)s.back() <= ' ') s.pop_back();
    size_t i = 0;
    while (i < s.size() && (unsigned char)s[i] <= ' ') ++i;
    return s.substr(i);
}

int letters(const std::string& s) { int n = 0; for (unsigned char c : s) n += (c & 0xC0) != 0x80; return n; }

class CustUi : public Special {
    enum { Customize = 22, Finished = 23 };
    enum Screen { TakePicture, Analyze, ShowAnimal, SelectAnimal, Name, Confirm, Shape, Finish, None = -1 };
    static constexpr int kIds[8] = {1340, 1350, 1355, 1360, 1368, 1381, 1399, 1414};
    static constexpr int kPhoto = 256;

    std::unique_ptr<Hold> all_, fox_;
    std::vector<Node*> animals_;
    Screen now_ = None;
    double ready_ = 0, shaken_ = -1;
    int shakes_ = 0, asked_ = -1, loop_ = 0, silhouette_ = 0;
    float speed_ = 1;
    bool confirmed_ = false, live_ = false, started_ = false, seen_ = false;
    std::vector<uint32_t> frame_;
    int side_ = 0;
    std::string name_;

    const Json& script(int id, const char* name) const { return n(id).script(name); }
    const PlayerInfo* own() const { return w.link.own(); }
    int avatar() const { const PlayerInfo* p = own(); return p ? p->avatar : -1; }

    void ring(int id) {
        n(1335).show(id >= 0);
        if (id >= 0) Kit::sprite(&n(1335), kit.animal(id).ring);
        const PlayerInfo* p = own();
        if (n(1334).image) n(1334).image->colour = id >= 0 && p ? kit.colour(p, Kit::Avatar) : Colour();
    }
    void face(const Bytes& jpeg) {
        Node& f = n(1330);
        if (!f.image) return;
        f.image->own = jpeg.empty() ? playlink::Picture() : kit.photo("own", jpeg);
        f.image->colour = f.image->own.texture ? Colour() : Colour{0, 0, 0, 0};
        n(1329).mask = false;                               // the picture has the shape already
        if (n(1329).image) n(1329).image->colour = Colour{0, 0, 0, f.image->own.texture ? 0.f : 1.f};
    }

    // --- the camera
    void camera(bool on) {
        n(1332).show(on && seen_);
        live_ = on;
        playlink::Camera* c = kit.device.camera();
        if (on && c && !started_) { started_ = true; seen_ = false; side_ = 0; c->start(); }
        if (!on && started_) { started_ = false; seen_ = false; if (c) c->stop(); n(1332).show(false); }
    }
    void check() {                                          // CheckCameraAvailable
        camera(true);
        playlink::Camera* c = kit.device.camera();
        if (!c || c->failed()) none();
    }
    void none() { camera(false); n(1425).show(true); }
    void watch() {
        playlink::Camera* c = kit.device.camera();
        if (!live_ || !started_ || !c) return;
        if (c->failed()) { none(); return; }
        if (!c->frame(frame_)) return;
        side_ = (int)std::lround(std::sqrt((double)frame_.size()));
        if (side_ < 8) return;
        auto px = playlink::resized(frame_, side_, std::min(side_, kit.device.phone() ? 480 : 240), true);
        Node& i = n(1333);
        const int small = (int)std::lround(std::sqrt((double)px.size()));
        if (i.image) { i.image->own = kit.shaped("live", std::move(px), small); i.image->colour = Colour(); }
        n(1332).mask = false;
        if (n(1332).image) n(1332).image->colour = {0, 0, 0, 0};
        seen_ = true;
        n(1332).show(true);
    }
    void take() {
        if (!live_ || side_ < 8 || now_ != TakePicture) return;
        kept.photo = playlink::toJpeg(playlink::resized(frame_, side_, kPhoto, true), kPhoto, kPhoto);
        face(kept.photo);
        camera(false);
        kit.play(n(1336), "Flash");
        if (n(1336).animator) n(1336).animator->restart();
        n(1331).show(true);
        if (n(1331).animator) n(1331).animator->restart();
        kit.sound(0x4ab80e3e);                              // the original asks for another number of it, which only the PS4 has
        const Json& s = script(1340, "CustTakePictureScreen");
        kit.later(this, s["m_DelayBeforeScanningSound"].asFloat(0.7f), [this] { kit.sound(0x25a21155); });
        n(1342).show(false);
        n(1346).show(false);
        n(1349).show(true);
        n(1349).say(kit.say("CUST_C_Analyzing"));
        w.link.send(Kind::Photo);
        taken(s["m_MinTakePhotoDelay"].asFloat(2.1f));
    }
    void taken(float delay) { ready_ = kit.now + delay; show(name_.empty() ? Analyze : Confirm); }

    // --- one after another
    void show(Screen s) {
        if (kit.now < ready_) { kit.later(this, (float)(ready_ - kit.now), [this, s] { show(s); }); return; }
        const bool same = now_ == s;
        now_ = s;
        for (int i = 0; i < 8; ++i) n(kIds[i]).show(i == s);
        if (s == None) return;
        n(1331).show(false);
        static const char* const names[8] = {"CustTakePictureScreen", "CustAnalyzeScreen", "CustShowAnimalScreen", "CustGetAnimalScreen", "CustNameScreen", "CustConfirmScreen", "CustShapeScreen", "CustFinishScreen"};
        const Json& me = script(kIds[s], names[s]);
        const bool widget = me["m_ShowAvatarWidget"].asInt() != 0;
        n(1328).show(widget);
        if (widget && !same) {
            Node &a = n(1328), &to = n(number(me["m_WidgetPosition"]));
            const float x = a.at[0], y = a.at[1], z = a.scale[0], tx = to.at[0], ty = to.at[1], tz = to.scale[0];
            kit.over(&n(1328), 0.3f, [this, x, y, z, tx, ty, tz](float t) {
                const float k = 1 - (1 - t) * (1 - t);
                Kit::at(n(1328), x + (tx - x) * k, y + (ty - y) * k);
                Kit::scale(n(1328), z + (tz - z) * k);
            });
        }
        switch (s) {
            case TakePicture:
                ring(-1);
                n(1342).show(true);
                n(1346).show(true);
                n(1349).say("");
                kit.interacted(n(1342), false);
                if (kept.heard) check(); else n(1417).show(true);
                break;
            case Analyze:
                ring(-1);
                loop_ = silhouette_ = 0;
                speed_ = 1;
                wobble();
                break;
            case ShowAnimal:
                ring(-1);
                Kit::sprite(&n(1357), kit.animal(avatar()).sticker);
                if (auto* a = n(1356).animator.get()) a->play("SingleWobble");
                if (auto* a = n(1358).animator.get()) a->play("Wobble");
                kit.later(this, me["m_ScreenShowDuration"].asFloat(4), [this] { if (now_ == ShowAnimal) show(Name); });
                break;
            case SelectAnimal:
                ring(-1);
                n(1361).show(true);
                n(1366).show(false);
                claimed();
                break;
            case Name: ring(avatar()); n(1376).show(true); typed(name_); break;
            case Confirm:
                if (own()) ring(avatar());
                n(1383).say(kit.say(name_));
                n(1386).show(true);
                kit.interacted(n(1386), false);
                break;
            case Shape: shape(); break;
            default: break;
        }
    }
    void wobble() {
        const auto& all = script(1350, "CustAnalyzeScreen")["m_AnimalSilhoutteSprites"].items();
        if (all.empty()) { show(ShowAnimal); return; }
        Kit::sprite(&n(1352), named(all[(size_t)silhouette_]));
        auto* a = n(1351).animator.get();
        if (a) { a->set("Speed", speed_); a->play("Wobble"); }
        n(1351).show(true);
    }
    void wobbling() {
        auto* a = n(1351).animator.get();
        if (now_ != Analyze || (a && a->part() < 1)) return;
        const Json& s = script(1350, "CustAnalyzeScreen");
        speed_ += s["m_SpeedUpPerLoop"].asFloat(0.5f);       // after every animal, whatever its name says
        if (++silhouette_ >= (int)s["m_AnimalSilhoutteSprites"].items().size()) {
            silhouette_ = 0;
            if (++loop_ >= s["m_AmountAnimalLoops"].asInt(3)) { n(1351).show(false); show(ShowAnimal); return; }
        }
        wobble();
    }
    void claimed() {
        const Bytes& b = state().bytes("ClaimedAvatars");
        const Json& s = script(1362, "CustSelectAnimalButton");
        for (size_t i = 0; i < animals_.size(); ++i) {
            const bool can = (int)i == avatar() || std::find(b.begin(), b.end(), (uint8_t)i) == b.end();
            Node& a = *animals_[i];
            kit.enable(a, can);
            Kit::of(a, 1365).show(!can);
            const Colour c = can ? Colour() : colourOf(s["m_DisabledColor"]);
            for (int k : {1363, 1364}) if (Node& p = Kit::of(a, k); p.image) p.image->colour = c;
        }
    }
    void select(int i) {
        if (asked_ >= 0) return;
        if (i == avatar()) { show(Confirm); return; }
        asked_ = i;
        w.link.send(Kind::Select, Writer().packed((uint32_t)i).data);
        n(1361).show(false);
        n(1366).show(true);
    }
    void answered() {                                       // ChosenAvatarResponse
        if (now_ != SelectAnimal || asked_ < 0) return;
        kit.vibrate(500);
        const bool ok = state().on("AvatarSelectionValid");
        asked_ = -1;
        if (ok) { ring(avatar()); show(Confirm); return; }
        c.bar(kit.say("CUST_C_AlreadyTaken"));
        n(1361).show(true);
        n(1366).show(false);
        claimed();
    }
    void typed(const std::string& s) {
        name_ = trimmed(s).empty() ? "" : s;
        n(1371).say(name_);
        n(1372).say(std::to_string(16 - letters(name_)));
        kit.enable(n(1376), !name_.empty());
        kit.interacted(n(1376), name_.empty());
    }
    void type() { kit.device.ask({kit.say("CUST_C_WriteName"), name_, 16, false}, [this](const std::string& s) { if (now_ == Name) typed(s); }); }
    void shape() { n(1400).show(shakes_ < 3); n(1404).show(shakes_ >= 3); }
    void shake() {
        if (now_ != Shape || state().on("ShakingDisabled") || c.still() || kit.now - shaken_ < script(1327, "CustScreenManager")["m_LastShakeMinDelay"].asFloat(0.25f)) return;
        shaken_ = kit.now;
        w.link.send(Kind::Customize);
        ++shakes_;
        shape();
        kit.sound(0x370704ff);
    }

public:
    explicit CustUi(Client& cl) : Special(cl) {
        top = &kit.add(c.slot(257), 366);
        kit.add(*top, 1327);
        for (int i : {1337, 1417, 1425, 1433, 1441, 1332, 1331}) n(i).show(false);
        for (int i : kIds) n(i).show(false);
        n(1336).show(true);

        kit.click(n(1342), [this] { take(); }, 5);
        kit.click(n(1421), [this] { kept.heard = true; n(1417).show(false); kit.sound(0x5197cdf9); check(); }, 9);
        kit.click(n(1429), [this] {
            kit.sound(0x5197cdf9);
            n(1425).show(false);
            kept.photo = playlink::toJpeg(std::vector<uint32_t>(kPhoto * kPhoto, 0xFF000000u), kPhoto, kPhoto);
            face(kept.photo);
            w.link.send(Kind::Photo);
            taken(0);
        }, 9);
        kit.click(n(1338), [this] { camera(false); show(Confirm); }, 1);
        Node& field = n(1369);
        field.handler = true;
        kit.click(field, [this] { type(); }, 1);
        n(1370).handler = true;
        kit.click(n(1370), [this] { type(); }, 1);
        kit.on(n(1370)).deaf = true;
        kit.click(n(1376), [this] {
            name_ = trimmed(name_);
            if (name_.empty()) return;
            n(1376).show(false);
            kit.sound(0x17363019);
            kept.name = name_;
            show(Confirm);
        }, 5);
        kit.click(n(1386), [this] {
            confirmed_ = true;
            Writer m;
            m.bytes(kept.photo);
            m.string(name_);
            w.link.send(Kind::Avatar, m.data);
            kit.sound(0x17363019);
            n(1386).show(false);
            show(Shape);
        }, 5);
        kit.click(n(1391), [this] { show(SelectAnimal); }, 1);
        kit.click(n(1394), [this] { show(TakePicture); }, 1);
        kit.click(n(1397), [this] { show(Name); }, 1);

        for (size_t i = 0; i < kit.animals().size(); ++i) {
            auto copy = n(1362).copy();
            Node& b = *copy;
            b.parent = &n(1361);
            n(1361).kids.push_back(std::move(copy));
            b.show(true);
            Kit::sprite(&Kit::of(b, 1364), kit.animal((int)i).message);
            kit.click(b, [this, i] { select((int)i); }, 1);
            animals_.push_back(&b);
        }

        Node& r = kit.add(*top, 1452);
        const Json& s = top->script("CustClientUI");
        Kit::at(r, 0, s["m_EverybodyReadyOffsetY"].asFloat(-350));
        Kit::sprite(&Kit::of(r, 1459), "Button_Icon_CheckMark");
        r.show(false);
        all_ = std::make_unique<Hold>(kit, r, s["m_PressButtonDuration"].asFloat(1.5f));
        all_->done = [this] { w.link.send(Kind::Everybody); kit.sound(0x3229b96); };
        fox_ = std::make_unique<Hold>(kit, n(1444), 1.5f);
        fox_->done = [this] { w.link.send(Skip); kit.sound(0x3229b96); n(1441).show(false); };
    }
    ~CustUi() override { camera(false); kit.forget(&n(1328)); }

    bool has(int s) const override { return s == Customize || s == Finished; }
    void enter(int s) override {
        if (s == Customize) {
            kit.vibrate(500);
            const PlayerInfo* p = own();
            if (!state().on("HasCustomized")) {
                name_ = kept.name;
                face(kept.photo);
                if (!kept.photo.empty() && !name_.empty()) show(Confirm);
                else show(kept.photo.empty() ? TakePicture : Analyze);
            } else {
                if (p) { name_ = p->name; if (!p->photo.empty()) kept.photo = p->photo; }
                face(kept.photo);
                show(confirmed_ ? Shape : Confirm);
            }
        }
        if (s == Finished) { camera(false); show(Finish); all_->node.show(true); kit.interacted(all_->node, false); }
    }
    void leave(int s) override {
        if (s == Finished) all_->node.show(false);
        if (s == Customize) { kit.forget(this); camera(false); ready_ = 0; for (int i : {1417, 1425}) n(i).show(false); }
        show(None);
    }
    void changed() override {
        claimed();
        answered();
        n(1441).show(state().on("ShowAcceptButton"));
        kit.enable(all_->node, state().on("ActionButtonInteractable"));
    }
    void players() override { if (now_ == Name || now_ == Confirm) ring(avatar()); if (now_ == ShowAnimal) Kit::sprite(&n(1357), kit.animal(avatar()).sticker); }
    void paused(bool) override {}
    void tick(float dt) override {
        watch();
        wobbling();
        all_->tick(dt, dt == 0);
        fox_->tick(dt, dt == 0);
        const float limit = kit.device.phone() ? script(1327, "CustScreenManager")["m_ShakeMinDetectionAccelThreshold"].asFloat(4) : 2.5f;     // a console is heavier
        if (dt > 0 && w.senses.shaken > limit) shake();
    }
    void accept() override { shake(); }
};

} // namespace

std::unique_ptr<Special> customize(Client& c) { return std::make_unique<CustUi>(c); }

} // namespace frantics
