// What all screens share: how they come and go, sounds, photos, the background, fingers and the pad.
#include "view.hpp"
#include "../../../../shared/core/photo.hpp"

#include <cmath>

namespace thatsyou {

// --- work beside the picture ------------------------------------------------

Worker::Worker() { started_ = thread_.start([](void* w) { static_cast<Worker*>(w)->loop(); }, this); }

Worker::~Worker() {
    lock_.lock();
    ending_ = true;
    jobs_.clear();
    lock_.unlock();
    waiting_.add();
    thread_.join();
}

void Worker::run(std::function<void()> work, std::function<void()> then) {
    if (!started_) { work(); done_.push_back({nullptr, std::move(then)}); return; }     // slower, but it works
    lock_.lock();
    jobs_.push_back({std::move(work), std::move(then)});
    lock_.unlock();
    waiting_.add();
}

void Worker::loop() {
    for (;;) {
        waiting_.take();
        lock_.lock();
        if (ending_ || jobs_.empty()) { const bool end = ending_; lock_.unlock(); if (end) return; continue; }
        Job j = std::move(jobs_.front());
        jobs_.pop_front();
        lock_.unlock();
        j.work();
        lock_.lock();
        done_.push_back(std::move(j));
        lock_.unlock();
    }
}

void Worker::tick() {
    std::deque<Job> d;
    lock_.lock();
    d.swap(done_);
    lock_.unlock();
    for (auto& j : d) if (j.then) j.then();
}

// --- screens and overlays ---------------------------------------------------

void View::change(Screen to, int out, int in, bool small) {
    ask_ = {true, to, out, in, small};
    if (!small) small_ = false;
}

// Puts everything where it begins and starts to move it.
Node* View::arrive(Node& n, int type, int state) {
    Node::Transition* t = gui_.transition(n, type, state);
    if (!t) return nullptr;
    if (t->reset && t->reset->sequence) { gui_.begin(*t->reset->sequence); for (int i = 0; i < 200 && !gui_.advance(*t->reset->sequence, 0.05f); ++i) {} }
    if (!t->run || !t->run->sequence) return nullptr;
    gui_.begin(*t->run->sequence);
    return t->run;
}

void View::stage(float dt) {
    since_ += dt;
    if (ask_.wanted && !leaving_) {
        leaving_ = true;
        since_ = 0;
        intro_ = nullptr;
        letGo();
        if (screen_ != NoScreen) { outro_ = arrive(on(screen_), ask_.out, 3); if (screen_ == Joined) hear(4); }
    }
    if (leaving_) {
        if (outro_ && since_ < 2 && !gui_.advance(*outro_->sequence, dt)) return;
        outro_ = nullptr;
        leaving_ = false;
        const Ask a = ask_;
        ask_.wanted = false;
        if (screen_ != NoScreen) { left(screen_); on(screen_).on = false; }
        screen_ = a.to;
        small_ = a.small;
        since_ = 0;
        focus_ = nullptr;
        Node& n = on(screen_);
        n.on = true;
        gui_.anchor(n, true);
        enter(screen_, a.in);
        intro_ = arrive(n, a.in, 1);
        device_.note("screen " + n.name);
    }
    if (intro_ && gui_.advance(*intro_->sequence, dt)) intro_ = nullptr;
}

void View::set(Over o, bool v, int type) {
    Overlay& x = overs_[o];
    if (v == x.open || !x.node) return;
    x.open = v;
    if (v) { x.node->on = true; gui_.anchor(*x.node, true); }
    x.run = arrive(*x.node, type, v ? 1 : 2);
    if (!v && !x.run) x.node->on = false;
    letGo();
}

void View::line(Node& n, bool in) {
    if (!n.line) return;
    stopLine(n.line.get());
    gui_.start(*n.line, in);
    lines_.push_back({n.line.get(), in});
}

Node& View::add(Node& to, Node::Kind kind, const std::string& picture, float w, float h, float x, float y, int depth, Colour c) {
    auto n = std::make_unique<Node>();
    n->id = -1;
    n->kind = kind; n->picture = picture; n->w = w; n->h = h; n->x = x; n->y = y; n->depth = depth; n->colour = c;
    n->parent = &to;
    to.kids.push_back(std::move(n));
    return *to.kids.back();
}

Node& View::label(Node& to, int font, int size, float w, float h, float x, float y, int depth, Colour c) {
    Node& n = add(to, Node::Label, "", w, h, x, y, depth, c);
    n.font = font;
    n.size = size;
    n.align = 2;
    n.overflow = 0;
    return n;
}

void View::tap(Node& n, std::function<void()> f, int sound) {
    n.tap = [this, f = std::move(f), sound] { if (sound >= 0) hear(sound); f(); };
}

// --- sounds -----------------------------------------------------------------

void View::hear(int event, float volume) {
    auto s = sounds_.find(event);
    if (settings_.muted || s == sounds_.end() || s->second.second.empty()) return;
    static uint32_t dice = 7;
    dice = dice * 1664525 + 1013904223;
    const auto& all = s->second.second;
    sound_.play(all[(dice >> 16) % all.size()], volume, s->second.first);
}

void View::hush(int event) {
    auto s = sounds_.find(event);
    if (s != sounds_.end()) for (auto& c : s->second.second) sound_.stop(c);
}

// --- photos -----------------------------------------------------------------

void View::got(const std::string& guid, const Bytes& jpeg) {
    if (guid.empty() || jpeg.empty()) return;
    jpegs_[guid] = jpeg;
    auto s = shown_.find(guid);
    if (s != shown_.end()) { freeNames_.push_back(s->second.name); shown_.erase(s); }
    asked_.erase(guid);
    picture(guid);
}

std::string View::picture(const std::string& guid) {
    auto s = shown_.find(guid);
    if (s != shown_.end()) { s->second.used = ++uses_; return s->second.name; }
    auto j = jpegs_.find(guid);
    if (j == jpegs_.end() || !asked_.insert(guid).second) return "";
    struct Work { Bytes file; std::vector<uint32_t> px; int w = 0, h = 0; };
    auto k = std::make_shared<Work>();
    k->file = j->second;
    worker_.run([k] { if (!fromJpeg(k->file, k->px, k->w, k->h)) k->px.clear(); },
                [this, k, guid] { if (asked_.erase(guid) && !k->px.empty() && jpegs_.count(guid)) keep(guid, k->px, k->w, k->h); });
    return "";
}

void View::keep(const std::string& guid, const std::vector<uint32_t>& px, int w, int h) {
    if (shown_.size() >= 20) {                              // the one unused for longest makes room; its file stays
        auto old = shown_.begin();
        for (auto i = shown_.begin(); i != shown_.end(); ++i) if (i->second.used < old->second.used) old = i;
        freeNames_.push_back(old->second.name);
        shown_.erase(old);
    }
    if (freeNames_.empty()) freeNames_.push_back("*photo" + std::to_string(names_++));
    Shown s;
    s.name = freeNames_.back();
    freeNames_.pop_back();
    s.texture = painter_.keep(s.name, w, h, px.data()).texture;
    s.w = w; s.h = h; s.used = ++uses_;
    shown_[guid] = s;
}

void View::show(Node& n, const std::string& guid, const char* otherwise) {
    const std::string p = guid.empty() ? "" : picture(guid);
    n.picture = p.empty() ? otherwise : p;
}

void View::pack(std::vector<uint32_t> px, std::function<void(const Bytes&)> then) {
    struct Work { std::vector<uint32_t> px; Bytes file; };
    auto k = std::make_shared<Work>();
    k->px = std::move(px);
    worker_.run([k] { k->file = toJpeg(k->px, Photos::kW, Photos::kH, 75); },
                [k, then = std::move(then)] { then(k->file); });
}

// --- the picture ------------------------------------------------------------

void View::ground(float width, float height) {
    const int wanted = client_.party().playing ? client_.party().scenario : 0;
    const Json& all = gui_.data["scenarios"];
    const int now = all[std::to_string(wanted).c_str()].items().empty() ? 0 : wanted;
    if (now != ground_) { before_ = ground_; ground_ = now; groundShare_ = before_ == -2 ? 1.f : 0.f; }
    groundShare_ = std::min(1.f, groundShare_ + dt_ / 0.6f);
    const float side = std::max(width, height), k = side / kHeight;
    for (int pass = groundShare_ < 1 ? 0 : 1; pass < 2; ++pass) {
        const auto& s = all[std::to_string(pass ? ground_ : before_).c_str()].items();
        if (s.size() < 6) continue;
        const Picture p = painter_.picture(s[0].asString());
        const int times = std::max(1, (int)std::lround(s[4].asFloat(1)));
        const float one = std::max(side, s[1].asFloat() * k) / (float)times;
        const uint32_t c = rgba(1, 1, 1, pass && groundShare_ < 1 ? groundShare_ : 1);
        for (int y = 0; y < times; ++y) for (int x = 0; x < times; ++x)
            painter_.image(p, {}, {width / 2 + ((float)x - (float)times / 2) * one, height / 2 + ((float)y - (float)times / 2) * one, one, one}, c);
    }
}

void View::draw(float width, float height, float top, float bottom) {
    painter_.fill({}, {0, 0, width, height}, 0xFF241F17);
    ground(width, height);
    // The screen of the original in the middle, in its own shape; on a turned picture along the long side.
    const float w = upright ? height : width, h = (upright ? width : height) - top - bottom;
    const float k = std::min(w / kWidth, h / kHeight), cy = top + h / 2;
    Matrix m = Matrix::move(w / 2, cy) * Matrix::scale(k, -k);
    if (upright) m = Matrix{0, -1, 1, 0, 0, height} * m;
    gui_.frame(m, {0, 0, width, height});
    right = upright ? width : width / 2 + kWidth / 2 * k;
    gui_.draw(gui_.root);
    if (!pad) return;
    auto ring = [&](Vec c, float r, float thick) {
        painter_.band({}, c.x, c.y, r - thick * k, r + thick * k, 32, 0xFF101010);
        painter_.band({}, c.x, c.y, r - thick * 0.5f * k, r + thick * 0.5f * k, 32, 0xFF21D3FF);
    };
    if (drawing()) { const Vec c = gui_.view()(cursor_.x, cursor_.y); ring(c, 18 * k, 6); }
    else if (focus_ && focus_->visible()) {
        // A frame around what the pad has chosen.
        const Matrix at = gui_.view() * focus_->world();
        const float l = focus_->left() - 8, b = focus_->bottom() - 8, fw = focus_->w + 16, fh = focus_->h + 16, t = 8;
        for (int pass = 0; pass < 2; ++pass) {
            const float o = pass ? 0 : 4, q = t + o * 2;
            const uint32_t c = pass ? 0xFF21D3FF : 0x80101010;
            painter_.fill(at, {l - o, b - o, fw + o * 2, q}, c); painter_.fill(at, {l - o, b + fh - t - o, fw + o * 2, q}, c);
            painter_.fill(at, {l - o, b, q, fh}, c); painter_.fill(at, {l + fw - t - o, b, q, fh}, c);
        }
    }
}

// --- fingers ----------------------------------------------------------------

void View::letGo() {
    for (auto& f : fingers_) released(f.first, true);
    fingers_.clear();
}

void View::touch(int finger, bool down, float x, float y) {
    auto known = fingers_.find(finger);
    if (down && known == fingers_.end()) {
        Finger f;
        f.x = f.x0 = x; f.y = f.y0 = y;
        if (!leaving_) f.tap = gui_.hit(x, y);
        fingers_[finger] = f;
        if (f.tap && f.tap->button) f.tap->button->pressed = true;
        if (!leaving_ && free()) grab(finger, x, y);
        else if (chatOpen_ && !modal()) fingers_[finger].does = ScrollsTalk;
        return;
    }
    if (known == fingers_.end()) return;
    Finger& f = known->second;
    if (down) {
        const Vec a = gui_.units(f.x0, f.y0), b = gui_.units(x, y);
        if (!f.moved && std::hypot(b.x - a.x, b.y - a.y) > 14) {
            f.moved = true;
            // What is dragged is not pressed.
            if (f.does && f.tap) { if (f.tap->button) f.tap->button->pressed = false; f.tap = nullptr; }
        }
        if (f.tap && f.tap->button) f.tap->button->pressed = gui_.inside(*f.tap, x, y);
        moved(finger, x, y);
        f.x = x; f.y = y;
        return;
    }
    Node* t = f.tap && f.tap->visible() && gui_.inside(*f.tap, f.x, f.y) ? f.tap : nullptr;
    if (f.tap && f.tap->button) f.tap->button->pressed = false;
    released(finger, false);
    fingers_.erase(finger);
    if (t && t->tap && !leaving_) { auto g = t->tap; g(); }
}

// --- the pad ----------------------------------------------------------------

std::vector<Node*> View::targets() {
    std::vector<Node*> all;
    std::function<void(Node&)> walk = [&](Node& n) {
        if (!n.on || (n.kind && n.colour.a <= 0.004f)) return;
        if (n.tap && n.w > 0) {
            const Vec c = middle(n), u = gui_.units(c.x, c.y);
            if (std::fabs(u.x) < kWidth && std::fabs(u.y) < kHeight / 2 + 60) {
                Node* top = gui_.hit(c.x, c.y);
                if (top == &n || (&n == focus_ && top)) all.push_back(&n);
            }
        }
        for (auto& k : n.kids) walk(*k);
    };
    walk(gui_.root);
    return all;
}

void View::step(int dx, int dy) {
    if (drawing()) {
        if (dx) { static const int order[14] = {1, 7, 12, 5, 13, 6, 8, 4, 14, 9, 3, 11, 2, 10}; int i = 0; while (i < 13 && order[i] != colour_) ++i; colour(order[((i + dx) % 14 + 14) % 14]); }
        if (dy && tool_) { size_[tool_] = std::clamp(size_[tool_] - dy, 0, 2); tools(); hear(33); }
        return;
    }
    const auto all = targets();
    if (all.empty()) { focus_ = nullptr; return; }
    if (!focus_ || std::find(all.begin(), all.end(), focus_) == all.end()) {
        focus_ = all[0];
        float best = 1e9f;                                  // the one nearest to the middle
        for (Node* n : all) { const Vec c = middle(*n), u = gui_.units(c.x, c.y); const float d = std::hypot(u.x, u.y); if (d < best) { best = d; focus_ = n; } }
    } else {
        const Vec a = middle(*focus_), from = gui_.units(a.x, a.y);
        Node* to = nullptr;
        float best = 1e9f;
        for (Node* n : all) {
            if (n == focus_) continue;
            const Vec c = middle(*n), u = gui_.units(c.x, c.y);
            const float x = u.x - from.x, y = from.y - u.y, along = dx ? x * (float)dx : y * (float)dy, aside = std::fabs(dx ? y : x);
            if (along < 12) continue;
            const float d = along + aside * 2.2f;
            if (d < best) { best = d; to = n; }
        }
        if (to) focus_ = to;
    }
    // The list follows.
    for (size_t i = 0; i < cards_.size(); ++i) if (focus_ == cards_[i]) { const Vec c = middle(*focus_), u = gui_.units(c.x, c.y); if (std::fabs(u.x) > 330) scroll_ -= u.x; }
    for (Node* n : fx_) if (focus_ == n) { const Vec c = middle(*n), u = gui_.units(c.x, c.y); if (std::fabs(u.x) > 420) fxScroll_ -= u.x; }
}

void View::push(bool down) {
    const int mine = -7;
    if (drawing()) { const Vec p = gui_.view()(cursor_.x, cursor_.y); touch(mine, down, p.x, p.y); return; }
    if (!down) {
        auto f = fingers_.find(mine);
        if (f == fingers_.end()) return;
        Node* t = f->second.tap;
        if (t && t->button) t->button->pressed = false;
        fingers_.erase(f);
            if (t && t->tap && t->visible() && !leaving_) { auto g = t->tap; g(); }
        return;
    }
    if (leaving_) return;
    const auto all = targets();
    if (!focus_ || std::find(all.begin(), all.end(), focus_) == all.end()) {
        // What the screen is about needs no choice.
        Node* main = nullptr;
        for (Node* n : all) if (n->name == "StartGameButton" || n->name == "ContinueButton" || n->name == "consoleBUTTON" || n->name == "CaptureButton" || n->name == "DismissButtonOwner") main = n;
        if (all.size() == 1) main = all[0];
        focus_ = nullptr;
        if (!main) { step(0, 1); return; }
        focus_ = main;
    }
    Finger f;
    f.tap = focus_;
    if (focus_->button) focus_->button->pressed = true;
    fingers_[mine] = f;
}

void View::pointer(float x, float y, float dt) {
    if (!drawing() || (std::fabs(x) < 0.12f && std::fabs(y) < 0.12f)) return;
    const float speed = 900 / std::sqrt(zoom_);
    auto part = [](float v) { return v * std::fabs(v); };
    const Vec turned = upright ? Vec{-part(y), part(x)} : Vec{part(x), part(y)};      // with the picture
    cursor_.x = std::clamp(cursor_.x + turned.x * speed * dt, -kWidth / 2, kWidth / 2);
    cursor_.y = std::clamp(cursor_.y - turned.y * speed * dt, -kHeight / 2, kHeight / 2);
    if (fingers_.count(-7)) { const Vec p = gui_.view()(cursor_.x, cursor_.y); touch(-7, true, p.x, p.y); }
}

} // namespace thatsyou
