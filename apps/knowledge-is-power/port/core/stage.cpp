#include "stage.hpp"
#include "json.hpp"
#include "timeline.hpp"

#include <algorithm>
#include <cstring>

namespace kip {

// --- nodes ------------------------------------------------------------------

static Node* below(Node& n, const char* name, size_t len) {
    // The nearest level wins, as names such as "Label" repeat in deeper parts.
    std::vector<Node*> level{&n}, next;
    while (!level.empty()) {
        next.clear();
        for (Node* p : level)
            for (auto& c : p->children) {
                if (c->name.size() == len && c->name.compare(0, len, name, len) == 0) return c.get();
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
        const char* end = strchr(path, '/');
        size_t len = end ? (size_t)(end - path) : strlen(path);
        n = below(*n, path, len);
        path += len + (end ? 1 : 0);
    }
    if (n) return *n;
    unused = Node();
    return unused;
}

Node& Node::grow(float dw, float dh) {
    if (look.kind != Widget::Label) { look.w += dw; look.h += dh; }
    for (auto& c : children) c->grow(dw, dh);
    return *this;
}

Node& Node::deeper(int by) {
    if (panel) panelDepth += by;
    for (auto& c : children) c->deeper(by);
    return *this;
}

Node& Node::tag(const char* what, Colour c) {
    if (name == what) tint(c);
    for (auto& k : children) k->tag(what, c);
    return *this;
}

void Node::only(const char* keep) {
    for (auto& c : children) c->active = c->name == keep;
}

// Every frame copies its screens. Nodes that are used again keep the memory of their texts, which saves most of that time.
static std::vector<std::unique_ptr<Node>> spare;
static constexpr size_t kSpare = 1500;

static void putBack(std::unique_ptr<Node> n) {
    for (auto& c : n->children) putBack(std::move(c));
    n->children.clear();
    if (spare.size() < kSpare) spare.push_back(std::move(n));
}

void Stage::recycle(std::vector<std::unique_ptr<Node>>& trees) {
    for (auto& t : trees) if (t) putBack(std::move(t));
    trees.clear();
}

static std::unique_ptr<Node> cloneOf(const Node& n, Node* parent) {
    std::unique_ptr<Node> o;
    if (spare.empty()) o = std::make_unique<Node>();
    else { o = std::move(spare.back()); spare.pop_back(); }
    o->name = n.name; o->active = n.active;
    o->x = n.x; o->y = n.y; o->turn = n.turn; o->sx = n.sx; o->sy = n.sy;
    o->panel = n.panel; o->clips = n.clips; o->panelDepth = n.panelDepth; o->depth = n.depth; o->alpha = n.alpha;
    o->clipX = n.clipX; o->clipY = n.clipY; o->clipW = n.clipW; o->clipH = n.clipH;
    o->colour = n.colour; o->look = n.look; o->textId = n.textId;
    o->mark = n.mark; o->palette = n.palette; o->keepAlpha = n.keepAlpha;
    o->parent = parent;
    for (auto& c : n.children) o->children.push_back(cloneOf(*c, o.get()));
    return o;
}

Node& Node::copyTo(Node& to) {
    to.children.push_back(cloneOf(*this, &to));
    Node& n = *to.children.back();
    n.active = true;
    return n;
}

static Affine local(const Node& n) {
    float a = n.turn * 3.14159265f / 180, s = std::sin(a), c = std::cos(a);
    return {c * n.sx, s * n.sx, -s * n.sy, c * n.sy, n.x, n.y};
}

Affine Node::world() const {
    Affine m = local(*this);
    for (const Node* p = parent; p; p = p->parent) m = local(*p).then(m);
    constexpr float k = rules::kUnit;
    return Affine{k, 0, 0, -k, Stage::centre, 540}.then(m);
}

Rect Node::rect() const {
    Affine m = world();
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (int i = 0; i < 4; ++i) {
        float x, y;
        m.at(look.left() + (i & 1) * look.w, look.bottom() + (i >> 1) * look.h, x, y);
        x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y);
    }
    return {x0, y0, x1 - x0, y1 - y0};
}

// --- loading ----------------------------------------------------------------

static float num(const Json& j, size_t i, float fallback = 0) { return i < j.items().size() ? j.items()[i].asFloat(fallback) : fallback; }
static Colour rgba(const Json& j, size_t at = 0) { return {num(j, at, 1), num(j, at + 1, 1), num(j, at + 2, 1), num(j, at + 3, 1)}; }

static std::unique_ptr<Node> parse(const Json& j, Node* parent, const std::vector<Material>& materials) {
    auto o = std::make_unique<Node>();
    Node& n = *o;
    n.parent = parent;
    n.name = j["n"].asString();
    n.active = j["a"].asInt(1) != 0;
    n.x = num(j["p"], 0); n.y = num(j["p"], 1);
    n.turn = j["r"].asFloat();
    n.sx = num(j["s"], 0, 1); n.sy = num(j["s"], 1, 1);
    if (j["P"].type() == Json::Number) {
        n.panel = true;
        n.panelDepth = j["P"].asInt();
        n.alpha = j["A"].asFloat(1);
        const Json& c = j["C"];
        n.clips = c.items().size() >= 4;
        n.clipX = num(c, 0); n.clipY = num(c, 1); n.clipW = num(c, 2); n.clipH = num(c, 3);
    }
    n.mark = j["I"].asInt();
    n.palette = (int)num(j["q"], 0);
    n.keepAlpha = num(j["q"], 1) != 0;
    Widget& w = n.look;
    w.kind = (Widget::Kind)std::clamp(j["k"].asInt(), 0, 4);
    if (w.kind) {
        w.w = num(j["z"], 0); w.h = num(j["z"], 1);
        n.depth = j["d"].asInt();
        w.pivot = std::clamp(j["v"].asInt(4), 0, 8);
        n.colour = rgba(j["c"]);
        w.type = j["m"].asInt(); w.flip = j["x"].asInt();
        if (j["f"].items().size() >= 3) {
            w.fillDirection = (int)num(j["f"], 0); w.fill = num(j["f"], 1);
            w.fillInvert = j["f"].items()[2].asBool();
        }
        w.radius = j["R"].asFloat();
        w.inner = num(j["i"], 0); w.outer = num(j["i"], 1, 1);
        w.centreX = num(j["o"], 0, 0.5f); w.centreY = num(j["o"], 1, 0.5f);
        w.picture = w.kind == Widget::Texture ? j["t"].asString() : j["g"].asString();
        w.light = w.kind == Widget::Sprite && w.picture.compare(0, 12, "GUIAdditive:") == 0;
        w.tone = j["T"].asInt();
        int m = j["M"].asInt(-1);
        if (m >= 0 && m < (int)materials.size()) w.material = materials[m];
        w.size = j["S"].asInt(); w.align = j["J"].asInt(); w.overflow = j["O"].asInt(); w.lines = j["N"].asInt();
        w.spacing = j["Y"].asFloat();
        n.textId = j["L"].asString();
        w.text = j["l"].asString();
        w.effect = (int)num(j["E"], 0);
        w.effectColour = rgba(j["E"], 1);
        w.effectX = num(j["E"], 5, 1); w.effectY = num(j["E"], 6, 1);
    }
    for (auto& c : j["ch"].items()) n.children.push_back(parse(c, &n, materials));
    return o;
}

static std::shared_ptr<Timeline> parseTimeline(const Json& j) {
    static const char* const kinds[] = {"pos", "rot", "scale", "on", "colour", "alpha", "size", "frames"};
    auto t = std::make_shared<Timeline>();
    t->length = num(j, 0);
    if (j.items().size() < 2) return t;
    for (auto& l : j.items()[1].items()) {
        const auto& v = l.items();
        if (v.size() < 7) continue;
        Timeline::Entry e;
        e.start = v[0].asFloat(); e.end = v[1].asFloat();
        int kind = 0;
        while (kind < 8 && v[2].asString() != kinds[kind]) ++kind;
        if (kind == 8) continue;
        e.kind = (Timeline::Kind)kind;
        e.mark = v[3].asInt();
        e.relative = v[4].type() == Json::Null;
        e.prefix = v[4].asString();
        for (size_t i = 0; i < 4; ++i) { e.from[i] = num(v[4], i); e.to[i] = num(v[5], i); }
        e.begins = v[6].asInt() != 0;
        if (v.size() > 7) for (auto& c : v[7].items()) e.curve.push_back(c.asFloat());
        t->entries.push_back(std::move(e));
    }
    return t;
}

const Timeline* Stage::timeline(const std::string& screen, const std::string& path) const {
    auto s = timelines_.find(screen);
    if (s == timelines_.end()) return nullptr;
    for (auto& t : s->second)
        if (t.first.size() >= path.size() && t.first.compare(t.first.size() - path.size(), path.size(), path) == 0) return t.second.get();
    return nullptr;
}

bool Stage::load(Assets& assets) {
    screens_.clear();
    timelines_.clear();
    palettes_.clear();
    wire::Bytes data;
    if (!assets.present() || !assets.files().read("ui.json", data)) return false;
    Json j = Json::parse((const char*)data.data(), data.size());
    if (j["format"].asInt() != 1) return false;
    std::vector<Material> materials;
    for (auto& m : j["materials"].items()) {
        Material o;
        const std::string& k = m["k"].asString();
        o.kind = k == "rays" ? Material::Rays : k == "circle" ? Material::Circle : k == "glitter" ? Material::Glitter : Material::Plain;
        o.segments = m["n"].asFloat(); o.curve = m["curve"].asFloat(); o.twist = m["twist"].asFloat();
        o.inner = m["in"].asFloat(); o.outer = m["out"].asFloat(); o.stretch = m["stretch"].asFloat();
        o.x = num(m["o"], 0, 0.5f); o.y = num(m["o"], 1, 0.5f);
        o.a = rgba(m["a"]); o.b = rgba(m["b"]); o.c = rgba(m["c"]);
        materials.push_back(o);
    }
    for (auto& s : j["screens"].members()) screens_[s.first] = parse(s.second, nullptr, materials);
    for (auto& s : j["timelines"].members())
        for (auto& t : s.second.members()) timelines_[s.first][t.first] = parseTimeline(t.second);
    for (auto& p : j["palette"].items()) {
        Palette& to = palettes_[(int)num(p, 0)];
        for (size_t i = 0; i < to.size(); ++i) to[i] = rgba(p, 1 + i * 4);
    }
    return ready();
}

Node& Stage::operator[](const std::string& name) {
    auto& n = screens_[name];
    if (!n) n = std::make_unique<Node>();
    return *n;
}

std::unique_ptr<Node> Stage::copy(const std::string& name) {
    auto n = cloneOf((*this)[name], nullptr);
    n->active = true;
    return n;
}

float Stage::centre = 960;

// --- drawing ----------------------------------------------------------------

namespace {
struct Item { int panel, depth; Node* node; Affine m; float alpha; Rect clip; bool clipped; };

void collect(Node& n, const Affine& parent, int panel, float alpha, Rect clip, bool clipped, std::vector<Item>& out) {
    if (!n.active) return;
    Affine m = parent.then(local(n));
    if (n.panel) {
        panel = n.panelDepth;
        alpha *= n.alpha;
        if (n.clips) {
            float x0, y0, x1, y1;
            m.at(n.clipX - n.clipW / 2, n.clipY + n.clipH / 2, x0, y0);
            m.at(n.clipX + n.clipW / 2, n.clipY - n.clipH / 2, x1, y1);
            Rect r{std::min(x0, x1), std::min(y0, y1), std::fabs(x1 - x0), std::fabs(y1 - y0)};
            if (clipped) {
                float l = std::max(r.x, clip.x), t = std::max(r.y, clip.y);
                r = {l, t, std::max(0.f, std::min(r.x + r.w, clip.x + clip.w) - l), std::max(0.f, std::min(r.y + r.h, clip.y + clip.h) - t)};
            }
            clip = r;
            clipped = true;
        }
    }
    if (n.look.kind) alpha *= n.colour.a;
    if (alpha < 0.004f) return;
    if (n.look.kind > Widget::Area) out.push_back({panel, n.depth, &n, m, alpha, clip, clipped});
    for (auto& c : n.children) collect(*c, m, panel, alpha, clip, clipped, out);
}

// Buttons that the original colours by adding light to a grey picture, or by dividing it by what the colour lacks.
void toned(ICanvas& c, const Node& n, const Item& i) {
    Widget w = n.look;
    c.widget(w, i.m, {1, 1, 1, i.alpha});
    w.light = true;
    Colour more = n.colour;
    if (w.tone == 2) {
        w.adds = true;
        for (float* k : {&more.r, &more.g, &more.b}) *k = 1 / std::clamp(1 - *k, 0.001f, 1.f) - 1;
    }
    for (int pass = 0; pass < 3 && more.r + more.g + more.b > 0.01f; ++pass) {
        c.widget(w, i.m, {std::min(1.f, more.r), std::min(1.f, more.g), std::min(1.f, more.b), i.alpha});
        for (float* k : {&more.r, &more.g, &more.b}) *k = std::max(0.f, *k - 1);
    }
}
} // namespace

void Stage::draw(ICanvas& c, const std::vector<Node*>& roots, const Assets& assets) {
    std::vector<Item> items;
    for (Node* r : roots) collect(*r, {rules::kUnit, 0, 0, -rules::kUnit, centre, 540}, 0, 1, {}, false, items);
    std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
        return a.panel != b.panel ? a.panel < b.panel : a.depth < b.depth;
    });
    for (Item& i : items) {
        Node& n = *i.node;
        if (!n.textId.empty()) { n.look.text = assets.text(n.textId); n.textId.clear(); }
        c.clip(i.clipped ? &i.clip : nullptr);
        if (n.look.tone) toned(c, n, i); else c.widget(n.look, i.m, {n.colour.r, n.colour.g, n.colour.b, i.alpha});
    }
    c.clip(nullptr);
}

} // namespace kip
