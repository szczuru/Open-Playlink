#include "gui.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace thatsyou {

Colour hex(const std::string& s) {
    const unsigned long v = std::strtoul(s.c_str(), nullptr, 16);
    return {(float)(v >> 24 & 255) / 255, (float)(v >> 16 & 255) / 255, (float)(v >> 8 & 255) / 255, (float)(v & 255) / 255};
}
Colour mix(const Colour& a, const Colour& b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t}; }
static uint32_t paint(const Colour& c, float alpha) { return rgba(c.r, c.g, c.b, alpha); }

float Curve::at(float t) const {
    const size_t n = keys.size() / 4;
    if (!n) return t;
    if (t <= keys[0]) return keys[1];
    for (size_t i = 1; i < n; ++i) {
        const float *a = &keys[(i - 1) * 4], *b = &keys[i * 4], d = b[0] - a[0];
        if (t > b[0]) continue;
        if (d <= 0) return b[1];
        const float s = (t - a[0]) / d, s2 = s * s, s3 = s2 * s;
        return (2 * s3 - 3 * s2 + 1) * a[1] + (s3 - 2 * s2 + s) * d * a[3] + (3 * s2 - 2 * s3) * b[1] + (s3 - s2) * d * b[2];
    }
    return keys[(n - 1) * 4 + 1];
}

// --- nodes ------------------------------------------------------------------

Matrix Node::local() const {
    Matrix m = Matrix::move(x, y);
    if (turn != 0) m = m * Matrix::turn(turn * 3.14159265f / 180);
    if (sx != 1 || sy != 1) m = m * Matrix::scale(sx, sy);
    return m;
}

Matrix Node::world() const {
    Matrix m = local();
    for (const Node* p = parent; p; p = p->parent) m = p->local() * m;
    return m;
}

bool Node::visible() const {
    for (const Node* p = this; p; p = p->parent) if (!p->on || (p->kind && p->colour.a <= 0.004f) || (p->panel && p->alpha <= 0.004f)) return false;
    return true;
}

static Node* below(Node& n, const char* name, size_t length) {
    std::vector<Node*> level{&n}, next;
    while (!level.empty()) {
        next.clear();
        for (Node* p : level) for (auto& c : p->kids) {
            if (c->name.size() == length && !c->name.compare(0, length, name, length)) return c.get();
            next.push_back(c.get());
        }
        level.swap(next);
    }
    return nullptr;
}

Node& Node::at(const char* path) {
    static Node unused;
    Node* n = this;
    while (n && *path) {
        const char* end = std::strchr(path, '/');
        const size_t length = end ? (size_t)(end - path) : std::strlen(path);
        n = below(*n, path, length);
        path += length + (end ? 1 : 0);
    }
    if (n) return *n;
    // Whatever is hung on it stays: somebody may hold it.
    static std::vector<std::unique_ptr<Node>> aside;
    for (auto& k : unused.kids) aside.push_back(std::move(k));
    unused.kids.clear();
    unused.id = 0;
    unused.name.clear();
    unused.button.reset(); unused.sequence.reset(); unused.line.reset(); unused.transition.reset();
    unused.tap = nullptr;
    return unused;
}

// --- reading ----------------------------------------------------------------

static float num(const Json& j, size_t i, float usual = 0) { return i < j.items().size() ? j.items()[i].asFloat(usual) : usual; }
static const Json& item(const Json& j, size_t i) { static const Json none; return i < j.items().size() ? j.items()[i] : none; }

// Nodes are named by numbers until all of them are read.
static Node* pending(const Json& j) { return reinterpret_cast<Node*>((intptr_t)j.asInt()); }

void Gui::actor(const Json& j, Actor& a) {
    static const char* const kinds[] = {"pos", "to", "scale", "turn", "on", "colour", "size", "sizeof", "fill", "sound", "say", "ground"};
    const std::string& k = j["k"].asString();
    int n = 0;
    while (n < 11 && k != kinds[n]) ++n;
    a.kind = (Actor::Kind)n;
    a.target = pending(j["t"]);
    const Json &out = j["out"], &in = j["in"];
    if (a.kind == Actor::To || a.kind == Actor::SizeOf) { a.outNode = pending(out); a.inNode = pending(in); }
    else if (a.kind == Actor::Tint) {
        const Colour o = hex(out.asString()), i = hex(in.asString());
        const float x[4] = {o.r, o.g, o.b, o.a}, y[4] = {i.r, i.g, i.b, i.a};
        std::copy(x, x + 4, a.out);
        std::copy(y, y + 4, a.in);
    } else if (a.kind == Actor::Say) a.text = in.asString();
    else for (size_t i = 0; i < 4; ++i) {
        a.out[i] = out.items().empty() ? (i ? 0 : out.asFloat()) : num(out, i);
        a.in[i] = in.items().empty() ? (i ? 0 : in.asFloat()) : num(in, i);
    }
    for (auto& c : j["c"].items()) a.curve.keys.push_back(c.asFloat());
    a.now = j["now"].asInt(); a.keep = j["keep"].asInt(); a.hide = j["hide"].asInt(); a.noX = j["noX"].asInt(); a.noY = j["noY"].asInt();
    for (auto& w : j["w"].items()) if (item(w, 0).asString() == "state") a.when = item(w, 1).asInt();
}

Timeline* Gui::timeline(const Json& j, std::unique_ptr<Timeline>& to) {
    to = std::make_unique<Timeline>();
    to->length = j["d"].asFloat();
    to->back = j["back"].asInt() != 0;
    for (auto& e : j["e"].items()) {
        Actor a;
        a.start = num(e, 0);
        a.end = num(e, 1);
        actor(item(e, 2), a);
        to->actors.push_back(std::move(a));
    }
    std::stable_sort(to->actors.begin(), to->actors.end(), [](const Actor& a, const Actor& b) {
        return std::fabs(a.start - b.start) < 0.01f ? a.end - a.start < b.end - b.start - 0.01f : a.start < b.start;
    });
    return to.get();
}

std::unique_ptr<Node> Gui::parse(const Json& j, Node* parent) {
    auto o = std::make_unique<Node>();
    Node& n = *o;
    n.parent = parent;
    n.name = j["n"].asString();
    n.id = j["i"].asInt();
    ids_[n.id] = &n;
    n.on = !j["off"].asInt();
    n.x = num(j["p"], 0); n.y = num(j["p"], 1);
    n.turn = j["r"].asFloat();
    n.sx = num(j["s"], 0, 1); n.sy = num(j["s"], 1, 1);
    n.kind = (Node::Kind)std::clamp(j["k"].asInt(), 0, 4);
    n.w = num(j["z"], 0); n.h = num(j["z"], 1);
    n.depth = j["d"].asInt();
    n.pivot = std::clamp(j["v"].asInt(4), 0, 8);
    if (j["c"].type() == Json::String) n.colour = hex(j["c"].asString());
    n.aspectBy = (int)num(j["R"], 0);
    n.aspect = num(j["R"], 1, 1);
    n.type = j["t"].asInt();
    n.flip = j["x"].asInt();
    n.fillWay = (int)num(j["f"], 0);
    n.fill = num(j["f"], 1, 1);
    n.fillBack = item(j["f"], 2).asBool();
    n.frame = j["h"].asInt() != 0;
    n.picture = j["g"].asString();
    for (size_t i = 0; i < 4; ++i) n.uv[i] = num(j["u"], i, i > 1 ? 1.f : 0.f);
    if (j["P"].type() == Json::Number) {
        n.panel = true;
        n.panelDepth = j["P"].asInt();
        n.alpha = j["a"].asFloat(1);
        n.clips = j["C"].items().size() == 4;
        for (size_t i = 0; i < 4; ++i) n.clip[i] = num(j["C"], i) + (i < 2 ? num(j["Co"], i) : 0);
    }
    n.text = j["l"].asString();
    n.textId = j["L"].asString();
    n.font = j["F"].asInt(); n.size = j["S"].asInt(); n.align = j["J"].asInt(); n.overflow = j["O"].asInt(); n.lines = j["N"].asInt(); n.spacing = j["Y"].asInt();
    if (j["E"].items().size() == 4) { n.effect = (int)num(j["E"], 0); n.effectColour = hex(item(j["E"], 1).asString()); n.effectX = num(j["E"], 2); n.effectY = num(j["E"], 3); }
    n.logo = j["logo"].asInt(-1);
    if (j["W"].items().size() == 2) { n.insetEdges = (int)num(j["W"], 0); n.insetWidth = (int)num(j["W"], 1); }
    if (j["A"].items().size() == 5) {
        n.anchored = true;
        n.follows = num(j["A"], 4) == 1;
        for (size_t i = 0; i < 4; ++i) { const Json& a = item(j["A"], i); n.sides[i] = {nullptr, (int)num(a, 0), num(a, 1), num(a, 2)}; }
    }
    if (j["T"].items().size() == 4) {
        n.transition = std::make_unique<Node::Transition>();
        n.transition->type = (int)num(j["T"], 0); n.transition->state = (int)num(j["T"], 1);
        n.transition->runId = (int)num(j["T"], 2); n.transition->resetId = (int)num(j["T"], 3);
    }
    if (j["M"].isObject()) timeline(j["M"], n.line);
    if (j["B"].items().size() >= 2) {
        auto found = looks_.find(item(j["B"], 0).asString());
        n.button = std::make_unique<Button>();
        for (size_t s = 0; s < 2; ++s) {
            if (found != looks_.end()) n.button->looks[s] = &found->second[s];
            for (auto& t : item(j["B"], s + 1).items()) { Button::Part p; p.node = pending(item(t, 0)); p.id = (int)num(t, 1); p.usual = hex(item(t, 2).asString()); n.button->parts[s].push_back(p); }
        }
    }
    for (auto& c : j["o"].items()) n.kids.push_back(parse(c, &n));

    if (const Json& q = j["q"]; q.items().size()) {
        // A step of the sequence above; it is taken from here when that one is put together.
        n.sequence = std::make_unique<Sequence>();
        Step p;
        const std::string& kind = item(q, 0).asString();
        p.owner = &n;
        p.name = kind;
        if (kind == "move") { p.kind = Step::Move; p.to = (int)num(q, 1); p.first = num(q, 2) != 0; timeline(item(q, 3), p.line); }
        else if (kind == "init") {
            p.kind = Step::Init;
            p.to = (int)num(q, 1);
            p.line = std::make_unique<Timeline>();
            for (auto& a : item(q, 2).items()) { p.line->actors.emplace_back(); actor(a, p.line->actors.back()); }
        }
        else if (kind == "start") { p.kind = Step::Start; p.to = (int)num(q, 1); p.nodes.push_back(pending(item(q, 2))); }
        else if (kind == "wait") { p.kind = Step::Wait; p.seconds = num(q, 1); }
        else if (kind == "sound") { p.kind = Step::Heard; p.sound = (int)num(q, 1); p.action = (int)num(q, 2); }
        else if (kind == "show") { p.kind = Step::Show; for (auto& t : item(q, 1).items()) p.nodes.push_back(pending(t)); p.on = num(q, 2) != 0; }
        else if (kind == "after") { p.kind = Step::After; p.nodes.push_back(pending(item(q, 1))); }
        else p.name = item(q, 1).asString();
        n.sequence->steps.push_back(std::move(p));
        n.stamp = -1;                                   // marks a step
    }
    if (j["Q"].items().size() == 2) {
        n.sequence = std::make_unique<Sequence>();
        n.sequence->together = num(j["Q"], 0) != 0;
        n.sequence->reset = num(j["Q"], 1) != 0;
        for (auto& k : n.kids) {
            if (!k->on || !k->sequence) continue;
            if (k->stamp == -1) { n.sequence->steps.push_back(std::move(k->sequence->steps[0])); k->sequence.reset(); }
            else { Step p; p.kind = Step::Inner; p.owner = k.get(); p.nodes.push_back(k.get()); n.sequence->steps.push_back(std::move(p)); }
        }
    }
    return o;
}

// From numbers to nodes.
void Gui::link(Node& n) {
    auto real = [&](Node*& p) { p = number((int)reinterpret_cast<intptr_t>(p)); };
    auto line = [&](Timeline* t) { if (t) for (Actor& a : t->actors) { real(a.target); real(a.outNode); real(a.inNode); } };
    for (auto& s : n.sides) s.to = number(s.id);
    if (n.transition) { n.transition->run = number(n.transition->runId); n.transition->reset = number(n.transition->resetId); }
    line(n.line.get());
    if (n.button) for (auto& s : n.button->parts) for (auto& p : s) real(p.node);
    if (n.sequence) for (Step& p : n.sequence->steps) {
        line(p.line.get());
        if (p.kind != Step::Inner) for (Node*& t : p.nodes) real(t);
        p.nodes.erase(std::remove(p.nodes.begin(), p.nodes.end(), nullptr), p.nodes.end());
    }
    for (auto& k : n.kids) link(*k);
}

bool Gui::read(const Json& j, const std::function<std::string(const std::string&)>& words, const std::string& language) {
    words_ = words;
    language_ = language;
    for (auto& p : j["pictures"].members()) {
        Size s;
        s.w = (int)num(p.second, 0); s.h = (int)num(p.second, 1);
        for (size_t i = 0; i < 4; ++i) { s.border[i] = num(p.second, 2 + i); s.pad[i] = num(p.second, 6 + i); }
        sizes_[p.first] = s;
    }
    for (auto& p : j["buttons"].members()) {
        auto& to = looks_[p.first];
        for (size_t s = 0; s < 2; ++s) {
            const Json& q = item(p.second, s);
            to[s].in = num(q, 0);
            to[s].out = num(q, 1);
            for (auto& part : item(q, 2).members()) {
                Button::Change c;
                const Json& v = part.second;
                if (v["c"].type() == Json::String) { c.c = true; c.colour = hex(v["c"].asString()); }
                if (v["s"].type() == Json::Number) { c.s = true; c.shrink = v["s"].asFloat(); }
                if (v["p"].items().size() == 2) { c.p = true; c.x = num(v["p"], 0); c.y = num(v["p"], 1); }
                to[s].parts[std::atoi(part.first.c_str())] = c;
            }
        }
    }
    data = Json::object();
    data.set("cards", j["cards"]).set("scenarios", j["scenarios"]);
    if (!j["tree"].isObject()) return false;
    auto t = parse(j["tree"], nullptr);
    root.kids.push_back(std::move(t));
    root.kids[0]->parent = &root;
    root.id = -1;
    link(*root.kids[0]);
    std::function<void(Node&)> settle = [&](Node& n) {
        n.stamp = 0;
        if (n.kind == Node::Label && !n.textId.empty()) { n.text = words_(n.textId); n.textId.clear(); }
        if (n.logo >= 0 && n.logo < 2) {
            const std::string base = n.logo ? "stickerlogo_" : "mainlogo_", mine = base + language_.substr(0, 2);
            n.picture = sizes_.count(mine) ? mine : base + "en";
        }
        // Widgets as wide as the screen allows.
        if (n.insetEdges >= 0) n.w = std::min((float)n.insetWidth, kWidth - 2 * (float)n.insetEdges);
        for (auto& k : n.kids) settle(*k);
    };
    settle(root);
    anchor(root, true);
    return true;
}

Node& Gui::copy(const Node& what, Node& to) {
    std::map<const Node*, Node*> made;
    std::function<std::unique_ptr<Node>(const Node&, Node*)> clone = [&](const Node& n, Node* parent) {
        auto o = std::make_unique<Node>();
        Node& c = *o;
        made[&n] = &c;
        c.name = n.name; c.id = 1000000 + ++copies_; c.on = n.on; c.x = n.x; c.y = n.y; c.turn = n.turn; c.sx = n.sx; c.sy = n.sy;
        c.kind = n.kind; c.w = n.w; c.h = n.h; c.pivot = n.pivot; c.depth = n.depth; c.colour = n.colour; c.picture = n.picture; c.type = n.type; c.flip = n.flip;
        c.fillWay = n.fillWay; c.fill = n.fill; c.fillBack = n.fillBack; c.frame = n.frame; c.aspectBy = n.aspectBy; c.aspect = n.aspect;
        std::copy(n.uv, n.uv + 4, c.uv);
        c.panel = n.panel; c.clips = n.clips; c.panelDepth = n.panelDepth; c.alpha = n.alpha;
        std::copy(n.clip, n.clip + 4, c.clip);
        c.text = n.text; c.font = n.font; c.size = n.size; c.align = n.align; c.overflow = n.overflow; c.lines = n.lines; c.spacing = n.spacing;
        c.effect = n.effect; c.effectColour = n.effectColour; c.effectX = n.effectX; c.effectY = n.effectY;
        std::copy(n.sides, n.sides + 4, c.sides);
        c.anchored = n.anchored; c.follows = n.follows;
        c.parent = parent;
        if (n.button) c.button = std::make_unique<Button>(*n.button);
        if (n.line) c.line = std::make_unique<Timeline>(*n.line);
        ids_[c.id] = &c;
        for (auto& k : n.kids) c.kids.push_back(clone(*k, &c));
        return o;
    };
    to.kids.push_back(clone(what, &to));
    auto swap = [&](Node*& p) { auto f = made.find(p); if (f != made.end()) p = f->second; };
    for (auto& m : made) {
        Node& c = *m.second;
        if (c.follows && marked_) followers_.push_back(&c);
        for (auto& s : c.sides) swap(s.to);
        if (c.button) for (auto& s : c.button->parts) for (auto& p : s) swap(p.node);
        if (c.line) for (Actor& a : c.line->actors) { swap(a.target); swap(a.outNode); swap(a.inNode); }
    }
    return *to.kids.back();
}

// --- places -----------------------------------------------------------------

// Left, right, bottom and top of a widget, a panel or a bare point, as the parent of `n` sees them.
bool Gui::sidesOf(const Node& to, const Node& n, float out[4]) const {
    float l, r, b, t;
    if (to.panel) {
        if (to.clips) { l = to.clip[0] - to.clip[2] / 2; r = l + to.clip[2]; b = to.clip[1] - to.clip[3] / 2; t = b + to.clip[3]; }
        else { l = -kWidth / 2; r = kWidth / 2; b = -kHeight / 2; t = kHeight / 2; }
    } else if (to.kind) { l = to.left(); r = l + to.w; b = to.bottom(); t = b + to.h; }
    else l = r = b = t = 0;
    Matrix back;
    if (!n.parent || !n.parent->world().invert(back)) return false;
    const Matrix m = back * to.world();
    const Vec left = m(l, (b + t) / 2), right = m(r, (b + t) / 2), bottom = m((l + r) / 2, b), top = m((l + r) / 2, t);
    out[0] = left.x; out[1] = right.x; out[2] = bottom.y; out[3] = top.y;
    return true;
}

void Gui::place(Node& n) {
    if (n.stamp == stamp_) return;
    n.stamp = stamp_;
    if (!n.anchored) return;
    for (auto& s : n.sides) if (s.to) for (Node* p = s.to; p; p = p->parent) if (p->anchored && p != &n) place(*p);
    // Where it is now, for the sides that are free.
    float px = (float)(n.pivot % 3) * 0.5f, py = 1 - (float)(n.pivot / 3) * 0.5f;
    float side[4];
    if (n.panel) { side[0] = n.x + n.clip[0] - n.clip[2] / 2; side[1] = side[0] + n.clip[2]; side[2] = n.y + n.clip[1] - n.clip[3] / 2; side[3] = side[2] + n.clip[3]; }
    else { side[0] = n.x - px * n.w; side[1] = side[0] + n.w; side[2] = n.y - py * n.h; side[3] = side[2] + n.h; }
    for (int i = 0; i < 4; ++i) {
        const Node::Side& s = n.sides[i];
        float of[4];
        if (!s.to || !sidesOf(*s.to, n, of)) continue;
        const int base = i & 2;
        side[i] = of[base] + (of[base + 1] - of[base]) * s.part + s.plus;
    }
    const bool across = n.sides[0].to || n.sides[1].to, up = n.sides[2].to || n.sides[3].to;
    if (n.panel) {
        if (across) { n.clip[0] = (side[0] + side[1]) / 2 - n.x; n.clip[2] = side[1] - side[0]; }
        if (up) { n.clip[1] = (side[2] + side[3]) / 2 - n.y; n.clip[3] = side[3] - side[2]; }
        return;
    }
    if (across) {
        if (!n.sides[1].to) side[1] = side[0] + n.w; else if (!n.sides[0].to) side[0] = side[1] - n.w;
        n.w = std::max(2.f, side[1] - side[0]);
        n.x = side[0] + px * n.w;
    }
    if (up) {
        if (!n.sides[3].to) side[3] = side[2] + n.h; else if (!n.sides[2].to) side[2] = side[3] - n.h;
        n.h = std::max(2.f, side[3] - side[2]);
        n.y = side[2] + py * n.h;
    }
}

void Gui::anchor(Node& n, bool all) {
    ++stamp_;
    std::function<void(Node&)> walk = [&](Node& o) { if (o.anchored) place(o); for (auto& k : o.kids) walk(*k); };
    if (!all) {     // those that are placed only once count as placed
        if (!marked_) { std::function<void(Node&)> f = [&](Node& o) { if (o.follows) followers_.push_back(&o); for (auto& k : o.kids) f(*k); }; f(root); marked_ = &root; }
        for (Node* f : followers_) { for (auto& s : f->sides) for (Node* p = s.to; p; p = p->parent) if (!p->follows) p->stamp = stamp_; }
        for (Node* f : followers_) { bool seen = true; for (Node* p = f; p && seen; p = p->parent) seen = p->on; if (seen) place(*f); }
        return;
    }
    walk(n);
}

// --- fingers ----------------------------------------------------------------

Vec Gui::units(float x, float y) const { Matrix back; return view_.invert(back) ? back(x, y) : Vec{}; }

bool Gui::inside(const Node& n, float x, float y) const {
    Matrix back;
    if (!(view_ * n.world()).invert(back)) return false;
    const Vec p = back(x, y);
    float l = n.left(), b = n.bottom(), w = n.w, h = n.h;
    if (!n.kind) return false;
    if (w < 80) { l -= (80 - w) / 2; w = 80; }
    if (h < 80) { b -= (80 - h) / 2; h = 80; }
    if (p.x < l || p.x > l + w || p.y < b || p.y > b + h) return false;
    for (const Node* c = n.parent; c; c = c->parent) if (c->clips) {        // behind the edge of its list
        if (!(view_ * c->world()).invert(back)) return false;
        const Vec q = back(x, y);
        if (std::fabs(q.x - c->clip[0]) > c->clip[2] / 2 || std::fabs(q.y - c->clip[1]) > c->clip[3] / 2) return false;
    }
    return true;
}

Node* Gui::hit(float x, float y) {
    Node* best = nullptr;
    int bestPanel = 0, bestDepth = 0;
    std::function<void(Node&, int)> walk = [&](Node& n, int panel) {
        if (!n.on || (n.kind && n.colour.a <= 0.004f)) return;
        if (n.panel) panel = n.panelDepth;
        const int depth = n.wall ? -100000 : n.depth;       // a wall is below everything else of its panel
        if ((n.tap || n.wall) && (!best || panel > bestPanel || (panel == bestPanel && depth >= bestDepth)) && (n.wall || inside(n, x, y))) {
            best = &n; bestPanel = panel; bestDepth = depth;
        }
        for (auto& k : n.kids) walk(*k, panel);
    };
    walk(root, 0);
    return best && best->tap && (!best->button || best->button->enabled) ? best : nullptr;
}

void Gui::look(Button& b, float dt) {
    for (int s = 0; s < 2; ++s) {
        const Button::Look* look = b.looks[s];
        if (!look) continue;
        const bool on = s ? b.chosen : b.pressed;
        const float time = on ? look->in : look->out, before = b.share[s];
        b.share[s] = std::clamp(before + (on ? dt : -dt) / std::max(0.001f, time), 0.f, 1.f);
        if (b.share[s] == before && !(before > 0)) continue;
        for (auto& p : b.parts[s]) {
            auto c = look->parts.find(p.id);
            if (!p.node || c == look->parts.end()) continue;
            Node& n = *p.node;
            if (!p.known) { p.known = true; p.usual = n.colour; p.x = n.x; p.y = n.y; }
            const Button::Change& g = c->second;
            const float t = b.share[s];
            if (g.c) n.colour = mix(p.usual, g.colour, t);
            if (g.s && n.w > 0 && n.h > 0) { n.sx = 1 - 2 * g.shrink / n.w * t; n.sy = 1 - 2 * g.shrink / n.h * t; }
            if (g.p) { n.x = p.x + (g.x - p.x) * t; n.y = p.y + (g.y - p.y) * t; }
        }
        if (b.share[s] == 0) for (auto& p : b.parts[s]) p.known = false;
    }
}

void Gui::tick(float dt) {
    std::function<void(Node&)> walk = [&](Node& n) { if (n.button) look(*n.button, dt); if (n.on) for (auto& k : n.kids) walk(*k); };
    walk(root);
    anchor(root, false);
}

// --- sequences --------------------------------------------------------------

Node::Transition* Gui::transition(Node& screen, int type, int state) {
    Node::Transition* usual = nullptr;
    std::function<Node::Transition*(Node&)> walk = [&](Node& n) -> Node::Transition* {
        if (n.transition && n.transition->state == state) {
            if (n.transition->type == type) return n.transition.get();
            if (n.transition->type == 0 && !usual) usual = n.transition.get();
        }
        for (auto& k : n.kids) if (auto* t = walk(*k)) return t;
        return nullptr;
    };
    auto* t = walk(screen);
    return t ? t : usual;
}

// Between the two ends of the move; `first` takes what moves on from where it is.
void Gui::apply(Actor& a, float share, bool in, bool first) {
    if (a.when >= 0 && a.when != (in ? 0 : 1)) return;
    if (a.kind == Actor::Sound) { if (!a.sent && share > 0) { a.sent = true; if (sound) sound((int)a.out[0], (int)a.in[0]); } return; }
    if (a.kind == Actor::Ground) { if (ground) { float v[4]; const float k = a.curve.at(share); for (int i = 0; i < 4; ++i) v[i] = in ? a.out[i] + (a.in[i] - a.out[i]) * k : a.in[i] + (a.out[i] - a.in[i]) * k; ground(v); } return; }
    if (!a.target) return;
    Node& n = *a.target;
    if (a.kind == Actor::On) { if (share > 0 || !first) n.on = (a.in[0] != 0) == in; return; }
    if (a.kind == Actor::Say) { if (share > 0) n.text = words_ ? words_(a.text) : a.text; return; }
    float from[4], to[4];
    const float *f = in ? a.out : a.in, *t = in ? a.in : a.out;
    std::copy(f, f + 4, from);
    std::copy(t, t + 4, to);
    if (a.kind == Actor::To || a.kind == Actor::SizeOf) {
        const Node *o = in ? a.outNode : a.inNode, *i = in ? a.inNode : a.outNode;
        if (a.kind == Actor::SizeOf) { if (!o || !i) return; from[0] = o->w; from[1] = o->h; to[0] = i->w; to[1] = i->h; }
        else {
            Matrix back;
            if (!i || !n.parent || !n.parent->world().invert(back)) return;
            const Vec e = back(i->world().tx, i->world().ty);
            to[0] = e.x; to[1] = e.y;
            if (o) { const Vec s = back(o->world().tx, o->world().ty); from[0] = s.x; from[1] = s.y; } else a.now = true;
        }
    }
    if (a.now) {
        if (first) { const float c[4] = {n.colour.r, n.colour.g, n.colour.b, n.colour.a}; if (a.kind == Actor::Tint) std::copy(c, c + 4, a.from); else if (a.kind == Actor::Scale) { a.from[0] = n.sx; a.from[1] = n.sy; } else { a.from[0] = n.x; a.from[1] = n.y; } }
        std::copy(a.from, a.from + 4, from);
    }
    const float k = a.curve.at(share);
    auto at = [&](int i) { return from[i] + (to[i] - from[i]) * k; };
    switch (a.kind) {
    case Actor::Pos: case Actor::To: n.x = at(0); n.y = at(1); break;
    case Actor::Scale: n.sx = at(0); n.sy = at(1); break;
    case Actor::Turn: n.turn = at(0); break;
    case Actor::Tint: n.colour = {at(0), at(1), at(2), at(3)}; if (a.hide) n.on = n.colour.a > 0; break;
    case Actor::Size: case Actor::SizeOf: if (!a.noX) n.w = std::round(at(0)); if (!a.noY) n.h = std::round(at(1)); break;
    case Actor::Fill: n.fill = at(0); break;
    default: break;
    }
}

void Gui::start(Timeline& t, bool in) {
    t.share = 0;
    // From the last to the first: what several move stands where the first one takes it.
    for (size_t i = t.actors.size(); i-- > 0;) { t.actors[i].sent = false; if (t.actors[i].now) apply(t.actors[i], 0, in, true); }
    for (size_t i = t.actors.size(); i-- > 0;) if (!t.actors[i].keep && !t.actors[i].now && t.actors[i].kind != Actor::On) apply(t.actors[i], 0, in, true);
}

void Gui::play(Timeline& t, float time, bool in) {
    const bool back = t.back && !in;
    if (back) time = t.length - time;
    for (Actor& a : t.actors) {
        if (time < a.start && !back) continue;
        if (a.now && time <= a.start + 1e-4f) apply(a, 0, in, true);
        const float share = a.end > a.start ? std::clamp((time - a.start) / (a.end - a.start), 0.f, 1.f) : 1.f;
        apply(a, back ? 1 - share : a.kind == Actor::Sound || a.kind == Actor::On || a.kind == Actor::Say ? std::max(share, 0.001f) : share, in, false);
    }
}

void Gui::pose(Timeline& t, bool in) {
    for (size_t i = t.actors.size(); i-- > 0;) if (t.actors[i].kind != Actor::Sound && t.actors[i].start <= 0.01f) apply(t.actors[i], 1, in, false);
    for (Actor& a : t.actors) if (a.kind != Actor::Sound) apply(a, 1, in, false);
    t.share = 1;
}

bool Gui::step(Timeline& t, bool in, float dt) {
    if (t.share >= 1) return true;
    t.share = t.length > 0 ? std::min(1.f, t.share + std::min(dt, 0.05f) / t.length) : 1;
    play(t, t.share * t.length, in);
    return t.share >= 1;
}

void Gui::begin(Sequence& s) {
    s.at = -1;
    s.next = 1;
    s.beside.clear();
    s.running = true;
}

bool Gui::stepStart(Sequence& s, Step& p) {
    (void)s;
    p.time = 0;
    p.done = false;
    switch (p.kind) {
    case Step::Move:
        if (p.first) start(*p.line, p.to == 0); else { p.line->share = 0; for (auto& a : p.line->actors) { a.sent = false; if (a.now) apply(a, 0, p.to == 0, true); } }
        break;
    case Step::Init: for (Actor& a : p.line->actors) if (a.kind != Actor::Sound) apply(a, 1, p.to == 0, false); p.done = true; break;
    case Step::Start:
        for (Node* n : p.nodes) if (n) { if (n->line) pose(*n->line, p.to == 0); }
        p.done = true;
        break;
    case Step::Heard: if (sound) sound(p.sound, p.action); p.done = true; break;
    case Step::Show: for (Node* n : p.nodes) n->on = p.on; p.done = true; break;
    case Step::Inner: if (!p.nodes.empty() && p.nodes[0]->sequence) begin(*p.nodes[0]->sequence); break;
    case Step::Other: p.done = !other || other(p); break;
    default: break;
    }
    return stepDone(p);
}

bool Gui::stepDone(Step& p) {
    if (p.done) return true;
    if (p.kind == Step::Inner) return p.nodes.empty() || !p.nodes[0]->sequence || p.nodes[0]->sequence->finished();
    if (p.kind == Step::After) return p.nodes.empty() || !p.nodes[0]->sequence || !p.nodes[0]->sequence->running || p.nodes[0]->sequence->finished();
    return false;
}

void Gui::stepTick(Step& p, float dt) {
    if (p.done) return;
    p.time += dt;
    if (p.kind == Step::Move) p.done = step(*p.line, p.to == 0, dt);
    else if (p.kind == Step::Wait) p.done = p.time >= p.seconds;
    else if (p.kind == Step::Inner) { if (!p.nodes.empty() && p.nodes[0]->sequence) advance(*p.nodes[0]->sequence, dt); }
    else if (p.kind == Step::Other) p.done = !other || other(p);
}

void Gui::next(Sequence& s) {
    while (true) {
        s.at = s.at < 0 ? 0 : s.at + s.next;
        s.next = 1;
        if (s.at >= (int)s.steps.size()) return;
        if (stepStart(s, s.steps[(size_t)s.at])) continue;
        for (int i = s.at + 1; i < (int)s.steps.size(); ++i) {
            Step& p = s.steps[(size_t)i];
            if (p.kind != Step::Inner || p.nodes.empty() || !p.nodes[0]->sequence || !p.nodes[0]->sequence->together) break;
            stepStart(s, p);
            s.beside.push_back(i);
            ++s.next;
        }
        return;
    }
}

bool Gui::advance(Sequence& s, float dt) {
    if (!s.running) return s.finished();
    if (s.at < 0) next(s);
    if (s.at < (int)s.steps.size()) {
        Step& p = s.steps[(size_t)s.at];
        if (!stepDone(p)) stepTick(p, dt);
        for (int i : s.beside) if (!stepDone(s.steps[(size_t)i])) stepTick(s.steps[(size_t)i], dt);
        s.beside.erase(std::remove_if(s.beside.begin(), s.beside.end(), [&](int i) { return stepDone(s.steps[(size_t)i]); }), s.beside.end());
        if (stepDone(p) && s.beside.empty()) next(s);
    }
    if (s.finished()) s.running = false;
    return s.finished();
}

// --- drawing ----------------------------------------------------------------

void Gui::collect(const Node& n, const Matrix& parent, int panel, float alpha, Rect clip, bool clipped, std::vector<Item>& out) const {
    if (!n.on) return;
    const Matrix m = parent * n.local();
    if (n.panel) {
        panel = n.panelDepth;
        alpha *= n.alpha;
        if (n.clips) {
            const float l = n.clip[0] - n.clip[2] / 2, b = n.clip[1] - n.clip[3] / 2;
            const Vec p = m(l, b), q = m(l + n.clip[2], b + n.clip[3]);
            Rect r{std::min(p.x, q.x), std::min(p.y, q.y), std::fabs(q.x - p.x), std::fabs(q.y - p.y)};
            if (clipped) {
                const float x = std::max(r.x, clip.x), y = std::max(r.y, clip.y);
                r = {x, y, std::max(0.f, std::min(r.right(), clip.right()) - x), std::max(0.f, std::min(r.bottom(), clip.bottom()) - y)};
            }
            clip = r;
            clipped = true;
        }
    }
    if (n.kind) alpha *= n.colour.a;
    if (alpha < 0.004f) return;
    if (n.kind > Node::Area && n.w > 0) out.push_back({panel, n.depth, &n, m, alpha, clip, clipped});
    for (auto& k : n.kids) collect(*k, m, panel, alpha, clip, clipped, out);
}

void Gui::draw(const Node& what) {
    items_.clear();
    collect(what, what.parent ? view_ * what.parent->world() : view_, 0, 1, {}, false, items_);
    std::stable_sort(items_.begin(), items_.end(), [](const Item& a, const Item& b) { return a.panel != b.panel ? a.panel < b.panel : a.depth < b.depth; });
    for (const Item& i : items_) {
        // What lies outside the screen costs nothing.
        const Node& n = *i.node;
        const float reach = (std::fabs(n.w) + std::fabs(n.h)) * std::max(std::hypot(i.m.a, i.m.b), std::hypot(i.m.c, i.m.d));
        if (i.m.tx + reach < pixels_.x || i.m.tx - reach > pixels_.right() || i.m.ty + reach < pixels_.y || i.m.ty - reach > pixels_.bottom()) continue;
        if (i.clipped) painter_.clip(i.clip);
        if (n.kind == Node::Label) label(i); else sprite(i);
        if (i.clipped) painter_.unclip();
    }
}

void Gui::sprite(const Item& i) {
    const Node& n = *i.node;
    if (n.picture.empty()) return;
    auto known = sizes_.find(n.picture);
    const Size plain, &s = known == sizes_.end() ? plain : known->second;
    const Picture p = painter_.picture(n.picture);
    if (!p.texture) return;
    const uint32_t tint = paint(n.colour, i.alpha);
    float w = n.w, h = n.h, l = n.left(), t = -(n.bottom() + n.h);              // from here y goes down
    const bool whole = n.type == 0 || n.type == 3;
    if (n.kind == Node::Sprite && n.type != 2) {
        const float kx = whole && s.w ? w / ((float)s.w + s.pad[0] + s.pad[2]) : 1, ky = whole && s.h ? h / ((float)s.h + s.pad[1] + s.pad[3]) : 1;
        l += s.pad[0] * kx; t += s.pad[1] * ky;
        w -= (s.pad[0] + s.pad[2]) * kx; h -= (s.pad[1] + s.pad[3]) * ky;
    }
    const Matrix m = i.m * Matrix::scale(1, -1);
    if ((n.type == 1 || n.type == 4) && s.w && s.border[0] + s.border[1] + s.border[2] + s.border[3] > 0) {
        const float margin[4] = {s.border[0] / (float)s.w, s.border[1] / (float)s.h, s.border[2] / (float)s.w, s.border[3] / (float)s.h};
        painter_.box(p, m, {l, t, w, h}, margin, (float)s.w, (float)s.h, tint, !n.frame);
        return;
    }
    Rect from{n.uv[0], 1 - n.uv[1] - n.uv[3], n.uv[2], n.uv[3]};
    if (n.type == 2 && s.w) {
        for (float y = 0; y < h; y += (float)s.h) for (float x = 0; x < w; x += (float)s.w) {
            const float cw = std::min((float)s.w, w - x), ch = std::min((float)s.h, h - y);
            painter_.image(p, m, {l + x, t + y, cw, ch}, tint, {0, 0, cw / (float)s.w, ch / (float)s.h});
        }
        return;
    }
    if (n.type == 3) {
        const float f = std::clamp(n.fill, 0.f, 1.f);
        if (n.fillWay > 1) { painter_.pie(p, m, {l, t, w, h}, n.fillWay, n.fillWay == 4 ? 2 : 0, f, !n.fillBack, tint); return; }
        if (n.fillWay == 0) { if (n.fillBack) { l += w * (1 - f); from.x += from.w * (1 - f); } w *= f; from.w *= f; }
        else { if (!n.fillBack) { t += h * (1 - f); from.y += from.h * (1 - f); } h *= f; from.h *= f; }
    }
    if (n.flip & 1) { from.x += from.w; from.w = -from.w; }
    if (n.flip & 2) { from.y += from.h; from.h = -from.h; }
    painter_.image(p, m, {l, t, w, h}, tint, from);
}

std::string Gui::laidOut(const Node& n, float& size, std::vector<Painter::Line>& lines) const {
    Fit& f = fits_[&n];
    if (f.text != n.text || f.w != n.w || f.h != n.h || f.lines.empty()) {
        f.text = n.text; f.w = n.w; f.h = n.h;
        const int font = n.font < (int)fonts.size() ? fonts[(size_t)n.font] : more;
        const bool free = n.overflow == 2;
        float s = (float)n.size;
        for (int tries = 0; tries < 60; ++tries) {
            f.lines = painter_.lay(font, s, n.text, free || n.lines == 1 ? 0 : n.w);
            bool fits = true;
            if (n.overflow == 0 || n.overflow == 3) for (auto& l : f.lines) if (l.cut || l.width > n.w + 0.5f) fits = false;
            if (n.overflow == 0) { if (n.lines && (int)f.lines.size() > n.lines) fits = false; if ((float)f.lines.size() * (s + (float)n.spacing) - (float)n.spacing > n.h + 0.5f) fits = false; }
            if (fits || n.overflow == 1 || free || s < 8) break;
            s = std::max(6.f, std::floor(s * 0.96f - 0.5f));
        }
        if (n.overflow == 1 && n.h > 0) while (f.lines.size() > 1 && ((float)f.lines.size() * (s + (float)n.spacing) > n.h + s * 0.3f || (n.lines && (int)f.lines.size() > n.lines))) f.lines.pop_back();
        f.size = s;
    }
    size = f.size;
    lines = f.lines;
    return f.text;
}

float Gui::textWidth(const Node& n) const {
    float size = 0, w = 0;
    std::vector<Painter::Line> lines;
    laidOut(n, size, lines);
    for (auto& l : lines) w = std::max(w, l.width);
    return w;
}

void Gui::label(const Item& i) {
    const Node& n = *i.node;
    if (n.text.empty()) return;
    float size = 0;
    std::vector<Painter::Line> lines;
    laidOut(n, size, lines);
    const int font = n.font < (int)fonts.size() ? fonts[(size_t)n.font] : more;
    const float step = size + (float)n.spacing, all = step * (float)lines.size() - (float)n.spacing;
    const int column = n.align ? n.align - 1 : n.pivot % 3, row = n.pivot / 3;
    float w = n.w, l = n.left(), top = -(n.bottom() + n.h);
    if (n.overflow == 2) { w = 0; for (auto& x : lines) w = std::max(w, x.width); l = -(float)(n.pivot % 3) * 0.5f * w; top = -(float)row * -0.0f - (row == 0 ? 0 : row == 1 ? all / 2 : all); }
    else if (n.overflow == 3) top = row == 0 ? 0 : row == 1 ? -all / 2 : -all;
    else top += ((float)n.h - all) * (float)row * 0.5f;
    const float base = n.font < (int)baselines.size() ? baselines[(size_t)n.font] : 0.86f;
    const Matrix m = i.m * Matrix::scale(1, -1);
    auto all4 = [&](float dx, float dy, uint32_t c) {
        float y = top;
        for (auto& x : lines) {
            painter_.line(font, size, x.text, m, l + (column == 1 ? (w - x.width) / 2 : column == 2 ? w - x.width : 0) + dx, y + size * base + dy, c);
            y += step;
        }
    };
    if (n.effect) {
        const uint32_t c = paint(n.effectColour, n.effectColour.a * i.alpha);
        all4(n.effectX, n.effectY, c);
        if (n.effect > 1) { all4(-n.effectX, n.effectY, c); all4(n.effectX, -n.effectY, c); all4(-n.effectX, -n.effectY, c); }
    }
    all4(0, 0, paint(n.colour, i.alpha));
}

} // namespace thatsyou
