#include "ugui.hpp"
#include "../../apps/knowledge-is-power/port/core/text.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace playlink::ugui {

using kip::Json;

static constexpr float kPi = 3.14159265f;

Colour Colour::hex(const std::string& s) {
    Colour c;
    float* v[4] = {&c.r, &c.g, &c.b, &c.a};
    for (size_t i = 0; i < 4 && i * 2 + 1 < s.size(); ++i) *v[i] = std::strtol(s.substr(i * 2, 2).c_str(), nullptr, 16) / 255.f;
    return c;
}

// --- the tree ---------------------------------------------------------------

static void two(const Json& j, float (&v)[2]) { if (j.items().size() >= 2) { v[0] = j.items()[0].asFloat(); v[1] = j.items()[1].asFloat(); } }

static void graphic(const Json& j, Graphic& g) {
    g.colour = Colour::hex(j["c"].asString());
    g.on = !j["off"].asInt();
    g.through = j["through"].asInt() != 0;
}

std::unique_ptr<Node> build(const Json& j) {
    auto n = std::make_unique<Node>();
    n->name = j["n"].asString();
    n->id = j["id"].asInt();
    n->movesId = j["moves"].asInt(-1);
    n->shape = j["shape"].asInt();
    if (j["x"].isObject()) n->extra = std::make_shared<const Json>(j["x"]);
    n->active = !j["off"].asInt();
    two(j["a"], n->low);
    std::copy_n(n->low, 2, n->high);
    two(j["b"], n->high); two(j["p"], n->at); two(j["s"], n->size); two(j["v"], n->pivot); two(j["k"], n->scale);
    n->turn = j["r"].asFloat();
    n->alpha = j["alpha"].asFloat(1);
    n->mask = j["mask"].asInt() != 0;
    n->own = j["own"].asInt() != 0;
    n->handler = j["handler"].asInt() != 0;
    for (auto& t : j["tags"].members()) n->tags[t.first] = t.second.asString();
    if (const Json& i = j["image"]; i.isObject()) {
        n->image = std::make_unique<Image>();
        graphic(i, *n->image);
        n->image->sprite = i["i"].asString();
        n->image->type = i["t"].asInt();
        n->image->keep = i["keep"].asInt() != 0;
        n->image->hollow = i["hollow"].asInt() != 0;
        if (auto& f = i["fill"].items(); f.size() == 4) { n->image->method = f[0].asInt(); n->image->amount = f[1].asFloat(); n->image->clockwise = f[2].asInt() != 0; n->image->origin = f[3].asInt(); }
    }
    if (const Json& t = j["text"]; t.isObject()) {
        n->text = std::make_unique<Text>();
        graphic(t, *n->text);
        n->text->say = t["w"].asString();
        n->text->font = t["f"].asInt();
        n->text->size = t["z"].asFloat();
        n->text->align = t["l"].asInt();
        n->text->gap = t["gap"].asFloat(1);
        n->text->longer = t["long"].asInt() != 0;
        n->text->taller = t["tall"].asInt() != 0;
        n->text->upper = t["upper"].asInt() != 0;
        n->text->under = t["under"].asInt() != 0;
        n->text->extra = t["extra"].asFloat();
        if (auto& m = t["margin"].items(); m.size() == 4) for (size_t i = 0; i < 4; ++i) n->text->margin[i] = m[i].asFloat();
        if (auto& c = t["c2"].items(); c.size() == 2) { n->text->top = Colour::hex(c[0].asString()); n->text->bottom = Colour::hex(c[1].asString()); n->text->fades = true; n->text->colour = Colour{1, 1, 1, n->text->colour.a > 0 ? 1.f : 0.f}; }
        if (auto& f = t["fit"].items(); f.size() == 2) { n->text->low = f[0].asFloat(); n->text->high = f[1].asFloat(); }
    }
    if (const Json& c = j["circle"]; c.isObject()) {
        n->circle = std::make_unique<Circle>();
        graphic(c, *n->circle);
        n->circle->full = c["full"].asInt() != 0;
        n->circle->thick = c["thick"].asFloat();
    }
    if (const Json& b = j["button"]; b.isObject()) {
        n->button = std::make_unique<Button>();
        n->button->on = !b["off"].asInt();
        n->button->who = b["who"].asInt();
        n->button->moves = b["moves"].asInt() != 0;
        for (auto& c : b["on"].items()) if (c.items().size() == 2) n->button->calls.push_back({c.items()[0].asString(), c.items()[1].asString()});
        for (auto& w : b["target"].items()) n->button->way.push_back(w.asInt());
        if (b["target"].type() == Json::Array && n->button->way.empty()) n->button->way.push_back(-1);        // the root itself
        for (size_t i = 0; i < 4 && i < b["c"].items().size(); ++i) n->button->colours[i] = Colour::hex(b["c"].items()[i].asString());
        for (size_t i = 0; i < 3 && i < b["other"].items().size(); ++i) n->button->others[i] = b["other"].items()[i].asString();
    }
    for (const char* key : {"row", "column"})
        if (auto& g = j[key].items(); g.size() == 10) {
            n->group.on = true;
            n->group.column = key[0] == 'c';
            for (int i = 0; i < 4; ++i) n->group.pad[i] = g[(size_t)i].asFloat();
            n->group.align = g[4].asInt();
            n->group.gap = g[5].asFloat();
            for (int i = 0; i < 2; ++i) { n->group.expand[i] = g[(size_t)(6 + i)].asInt() != 0; n->group.control[i] = g[(size_t)(8 + i)].asInt() != 0; }
        }
    if (auto& g = j["grid"].items(); g.size() == 13) {
        n->grid.on = true;
        for (size_t i = 0; i < 4; ++i) n->grid.pad[i] = g[i].asFloat();
        n->grid.align = g[4].asInt(); n->grid.corner = g[5].asInt(); n->grid.axis = g[6].asInt();
        for (size_t i = 0; i < 2; ++i) { n->grid.cell[i] = g[7 + i].asFloat(); n->grid.gap[i] = g[9 + i].asFloat(); }
        n->grid.limit = g[11].asInt(); n->grid.count = std::max(1, g[12].asInt());
    }
    if (const Json& w = n->script("Shadow"); w.isObject()) {
        auto &c = w["m_EffectColor"].items(), &d = w["m_EffectDistance"].items();
        if (c.size() == 4 && d.size() == 2) n->shadow = {true, {c[0].asFloat(), c[1].asFloat(), c[2].asFloat(), c[3].asFloat()}, d[0].asFloat(), d[1].asFloat()};
    }
    if (auto& f = j["fitter"].items(); f.size() == 2) for (int i = 0; i < 2; ++i) n->fitter[i] = f[(size_t)i].asInt();
    if (auto& a = j["aspect"].items(); a.size() == 2) { n->aspect = a[0].asInt(); n->ratio = a[1].asFloat(1); }
    if (auto& e = j["element"].items(); e.size() == 7) {
        n->element.on = true;
        n->element.ignore = e[0].asInt() != 0;
        for (int i = 0; i < 6; ++i) n->element.v[i] = e[(size_t)(i + 1)].asFloat();
    }
    for (auto& k : j["o"].items()) { n->kids.push_back(build(k)); n->kids.back()->parent = n.get(); }
    return n;
}

void bind(Node& root) {
    root.each([&](Node& n) {
        if (!n.button || (n.button->way.empty() && !n.button->who)) return;
        Node* t = n.button->who ? root.number(n.button->who) : root.path(n.button->way);
        if (!t) return;
        n.button->target = t->graphic();
        if (t->image) n.button->usual = t->image->sprite;
    });
}

Node* Node::find(const std::string& what) {
    for (auto& k : kids) if (k->name == what) return k.get();
    for (auto& k : kids) if (Node* n = k->find(what)) return n;
    return nullptr;
}

Node& Node::get(const std::string& what) {
    static Node none;
    if (Node* n = find(what)) return *n;
    // What was hung on the empty node may still be in use (a program without its files builds its screens too): it is
    // put aside, not freed.
    static std::vector<std::unique_ptr<Node>> aside;
    for (auto& k : none.kids) aside.push_back(std::move(k));
    none.kids.clear();
    none.text.reset(); none.image.reset(); none.circle.reset(); none.button.reset();
    return none;
}

Node& Node::kid(const std::string& what) {
    for (auto& k : kids) if (k->name == what) return *k;
    return get(what + "/");             // no name has this in it: gives the empty node
}

Node::Node() = default;
Node::~Node() = default;

Node* Node::number(int what) {
    if (id == what) return this;
    for (auto& k : kids) if (Node* n = k->number(what)) return n;
    return nullptr;
}

const Json& Node::script(const char* what) const { static const Json none; return extra ? (*extra)[what] : none; }

Node* Node::path(const std::vector<int>& way) {
    Node* n = this;
    for (int i : way) {
        if (i < 0) break;
        if (i >= (int)n->kids.size()) return nullptr;
        n = n->kids[(size_t)i].get();
    }
    return n;
}

Graphic* Node::graphic() {
    if (image) return image.get();
    if (text) return text.get();
    return circle.get();
}

bool Node::visible() const {
    for (const Node* n = this; n; n = n->parent) if (!n->active) return false;
    return true;
}

std::unique_ptr<Node> Node::copy() const {
    auto n = std::make_unique<Node>();
    n->name = name;
    n->active = active; n->mask = mask; n->own = own; n->handler = handler;
    std::copy_n(low, 2, n->low); std::copy_n(high, 2, n->high); std::copy_n(at, 2, n->at); std::copy_n(size, 2, n->size);
    std::copy_n(pivot, 2, n->pivot); std::copy_n(scale, 2, n->scale); std::copy_n(fitter, 2, n->fitter);
    n->turn = turn; n->alpha = alpha; n->aspect = aspect; n->ratio = ratio;
    if (image) n->image = std::make_unique<Image>(*image);
    if (text) n->text = std::make_unique<Text>(*text);
    if (circle) n->circle = std::make_unique<Circle>(*circle);
    if (button) { n->button = std::make_unique<Button>(*button); n->button->target = nullptr; }
    n->tags = tags; n->group = group; n->element = element; n->grid = grid; n->shadow = shadow;
    n->id = id; n->extra = extra; n->movesId = movesId; n->moves = moves; n->shape = shape;
    for (auto& k : kids) { n->kids.push_back(k->copy()); n->kids.back()->parent = n.get(); }
    return n;
}

void Stage::read(const Json& j) {
    for (auto& s : j.members()) {
        auto& v = s.second.items();
        if (v.size() < 8) continue;
        Sprite p{v[0].asString(), v[1].asFloat(), v[2].asFloat(), v[3].asFloat(1), {}};
        for (int i = 0; i < 4; ++i) p.border[i] = v[(size_t)(4 + i)].asFloat();
        sprites[s.first] = p;
    }
}

// --- layout: the rules of Unity's LayoutRebuilder ---------------------------

static bool grouped(const Node& k) { return k.active && !(k.element.on && k.element.ignore); }

void Stage::fit(Text& t, float w, float h) {
    const std::string words = t.upper ? kip::toUpper(t.say) : t.say;
    const float wrap = t.longer ? 0 : std::max(w, 1.f);
    if (t.laid == words && t.wrap == wrap && t.room == h && t.asked == (int)t.size) return;
    t.laid = words; t.wrap = wrap; t.room = h; t.asked = (int)t.size;
    const int font = t.font < (int)fonts.size() ? fonts[(size_t)t.font] : 0;
    const bool far = painter.distances(font);
    auto lay = [&](float size) { t.used = size; t.lines = painter.lay(font, size, words, wrap); };
    auto widest = [&](float size) {
        float w = 0;
        for (size_t a = 0, b; a < words.size(); a = b + 1) { b = std::min(words.find_first_of(" \n", a), words.size()); w = std::max(w, painter.measure(font, size, words.substr(a, b - a)).x); }
        return w;
    };
    if (t.high <= 0) {
        const float word = t.whole && wrap > 0 ? widest(t.size) : 0;
        lay(word > wrap ? t.size * wrap / word * 0.98f : t.size);
        return;
    }
    auto fits = [&](float size) {
        if (t.whole && wrap > 0 && widest(size) > wrap) return false;
        lay(size);
        const float line = painter.lineHeight(font, size);
        const float step = far ? painter.lineStep(font, size) * t.gap + t.extra * painter.unit(font) * size : line * t.gap;
        if (line + (float)(t.lines.size() - 1) * step > h + 0.5f) return false;
        for (auto& l : t.lines) if (l.width > w + 0.5f || (far && l.cut)) return false;
        return true;
    };
    if (far) {                              // any size, not only whole ones
        float a = t.low, b = std::max(t.low, t.high);
        if (fits(b)) return;
        for (int i = 0; i < 9; ++i) { const float m = (a + b) / 2; if (fits(m)) a = m; else b = m; }
        lay(a);
        return;
    }
    int a = std::max(1, (int)t.low), b = std::max(a, (int)t.high);
    if (fits((float)b)) return;
    while (a < b) { const int m = (a + b + 1) / 2; if (fits((float)m)) a = m; else b = m - 1; }
    lay((float)a);
}

void Stage::wants(Text& t, int axis, float width, float& least, float& wanted) {
    const int font = t.font < (int)fonts.size() ? fonts[(size_t)t.font] : 0;
    least = 0;
    const float size = t.high > 0 ? t.high : t.size;
    const float gaps = std::max(0.f, t.margin[axis]) + std::max(0.f, t.margin[axis + 2]);       // negative ones do not count here
    const float wrap = axis == 0 || t.longer ? 0 : std::max(width - t.margin[0] - t.margin[2], 1.f);
    Text::Need& k = t.need[axis];
    if (k.font != font || k.size != size || k.wrap != wrap || k.upper != t.upper || k.say != t.say) {
        const auto lines = painter.lay(font, size, t.upper ? kip::toUpper(t.say) : t.say, wrap);
        float widest = 0;
        for (auto& l : lines) widest = std::max(widest, l.width);
        k = {t.say, font, size, wrap, axis == 0 ? widest : (float)lines.size(), t.upper};
    }
    if (axis == 0) { wanted = std::ceil(k.result) + gaps; return; }
    const float n = k.result;
    if (painter.distances(font)) wanted = painter.lineHeight(font, size) + (n - 1) * (painter.lineStep(font, size) * t.gap + t.extra * painter.unit(font) * size) + gaps;
    else wanted = painter.lineHeight(font, size) * (1 + (n - 1) * t.gap);
}

void Stage::ask(Node& n, int axis) {
    for (auto& k : n.kids) if (k->active) ask(*k, axis);
    float least = 0, wanted = 0, stretch = 0;
    if (n.image && n.image->on) {
        auto s = sprites.find(n.image->sprite);
        if (s != sprites.end()) {
            const Sprite& p = s->second;
            wanted = (n.image->type == Image::Sliced || n.image->type == Image::Tiled ? p.border[axis] + p.border[axis + 2] : axis ? p.h : p.w) / p.unit;
        }
    }
    if (n.text && n.text->on) { float a, b; wants(*n.text, axis, n.is[0], a, b); wanted = std::max(wanted, b); }
    if (n.group.on) {
        const Node::Group& g = n.group;
        const float pad = g.pad[axis * 2] + g.pad[axis * 2 + 1];
        const bool across = g.column != (axis == 1);
        float a = pad, b = pad, c = 0;
        int count = 0;
        for (auto& k : n.kids) {
            if (!grouped(*k)) continue;
            ++count;
            const float ka = g.control[axis] ? k->least[axis] : k->size[axis], kb = g.control[axis] ? k->wanted[axis] : k->size[axis];
            float kc = g.control[axis] ? k->stretch[axis] : 0;
            if (g.expand[axis]) kc = std::max(kc, 1.f);
            if (across) { a = std::max(a, ka + pad); b = std::max(b, kb + pad); c = std::max(c, kc); }
            else { a += ka + g.gap; b += kb + g.gap; c += kc; }
        }
        if (!across && count) { a -= g.gap; b -= g.gap; }
        least = std::max(least, a); wanted = std::max(wanted, std::max(a, b)); stretch = c;
    }
    if (n.grid.on) {
        const Node::Grid& g = n.grid;
        const int count = (int)std::count_if(n.kids.begin(), n.kids.end(), [](auto& k) { return grouped(*k); });
        const float pad = g.pad[axis * 2] + g.pad[axis * 2 + 1], one = g.cell[axis] + g.gap[axis];
        int few = 1, many = 1;
        if (axis == 0) {
            few = many = g.limit == 1 ? g.count : (count + g.count - 1) / g.count;
            if (!g.limit) { few = 1; many = (int)std::ceil(std::sqrt((float)count)); }
        } else {
            const int across = g.limit == 1 ? g.count : std::max(1, (int)((n.is[0] - g.pad[0] - g.pad[1] + g.gap[0] + 0.001f) / (g.cell[0] + g.gap[0])));
            few = many = g.limit == 2 ? g.count : (count + across - 1) / across;
        }
        least = std::max(least, pad + one * (float)few - g.gap[axis]);
        wanted = std::max(wanted, pad + one * (float)many - g.gap[axis]);
    }
    // Set by hand: goes before what the contents want.
    if (n.element.on) {
        if (n.element.v[axis] >= 0) least = n.element.v[axis];
        if (n.element.v[2 + axis] >= 0) wanted = n.element.v[2 + axis];
        if (n.element.v[4 + axis] >= 0) stretch = n.element.v[4 + axis];
    }
    if (n.own && axis == 1) least = n.aspect == 1 ? n.is[0] / n.ratio : n.is[1];
    n.least[axis] = least; n.wanted[axis] = std::max(least, wanted); n.stretch[axis] = stretch;
}

Stage::Cells Stage::cells(const Node& n, int count) {
    const Node::Grid& g = n.grid;
    if (g.limit == 1) return {g.count, (count + g.count - 1) / g.count};
    if (g.limit == 2) return {(count + g.count - 1) / g.count, g.count};
    auto many = [&](int i) { return g.cell[i] + g.gap[i] <= 0 ? 9999 : std::max(1, (int)std::floor((n.is[i] - g.pad[i * 2] - g.pad[i * 2 + 1] + g.gap[i] + 0.001f) / (g.cell[i] + g.gap[i]))); };
    return {many(0), many(1)};
}

void Stage::give(Node& n, int axis) {
    const float room = n.is[axis];
    for (auto& k : n.kids) k->placed[axis] = false;
    if (n.group.on) {
        const Node::Group& g = n.group;
        const float before = g.pad[axis * 2], pad = before + g.pad[axis * 2 + 1];
        const float align = axis ? (float)(g.align / 3) * 0.5f : (float)(g.align % 3) * 0.5f;
        auto start = [&](float size) { return before + (room - size - pad) * align; };
        auto put = [&](Node& k, float at, float size) {
            k.placed[axis] = true;
            if (g.control[axis]) { k.is[axis] = size; k.corner[axis] = at; }
            else { k.is[axis] = k.size[axis]; k.corner[axis] = at + (size - k.size[axis]) * align; }
        };
        struct Want { float a, b, c; };
        auto want = [&](Node& k) {
            Want w = g.control[axis] ? Want{k.least[axis], k.wanted[axis], k.stretch[axis]} : Want{k.size[axis], k.size[axis], 0};
            if (g.expand[axis]) w.c = std::max(w.c, 1.f);
            return w;
        };
        if (g.column != (axis == 1)) {
            for (auto& k : n.kids) {
                if (!grouped(*k)) continue;
                const Want w = want(*k);
                const float inner = room - pad, size = std::min(std::max(inner, w.a), w.c > 0 ? std::max(room, w.a) : std::max(w.b, w.a));
                put(*k, start(size), size);
            }
        } else {
            const float least = n.least[axis], wanted = n.wanted[axis];
            float flex = 0, sum = 0, low = 0;
            int count = 0;
            for (auto& k : n.kids) if (grouped(*k)) { const Want w = want(*k); flex += w.c; sum += w.b; low += w.a; ++count; }
            const float all = pad + sum + g.gap * (float)std::max(0, count - 1), few = pad + low + g.gap * (float)std::max(0, count - 1);
            (void)least; (void)wanted;
            float at = flex == 0 && all < room ? start(all - pad) : before;
            const float t = few != all ? std::clamp((room - few) / (all - few), 0.f, 1.f) : 0, more = room > all && flex > 0 ? (room - all) / flex : 0;
            for (auto& k : n.kids) {
                if (!grouped(*k)) continue;
                const Want w = want(*k);
                const float size = w.a + (w.b - w.a) * t + w.c * more;
                put(*k, at, size);
                at += size + g.gap;
            }
        }
    }
    if (n.grid.on) {
        const Node::Grid& g = n.grid;
        const int count = (int)std::count_if(n.kids.begin(), n.kids.end(), [](auto& k) { return grouped(*k); });
        const Cells c = cells(n, count);
        const int along = g.axis ? c.y : c.x, first = std::clamp(along, 1, std::max(1, count)), second = (count + along - 1) / std::max(1, along);
        const int used = (axis == 1) == (g.axis == 1) ? first : second;
        const float pad = g.pad[axis * 2] + g.pad[axis * 2 + 1], one = g.cell[axis] + g.gap[axis], all = one * (float)used - g.gap[axis];
        const float align = axis ? (float)(g.align / 3) * 0.5f : (float)(g.align % 3) * 0.5f, start = g.pad[axis * 2] + (room - all - pad) * align;
        int i = 0;
        for (auto& k : n.kids) {
            if (!grouped(*k)) continue;
            int at = (axis == 1) == (g.axis == 1) ? i % along : i / along;
            if (axis ? g.corner / 2 : g.corner % 2) at = used - 1 - at;
            k->placed[axis] = true;
            k->is[axis] = g.cell[axis];
            k->corner[axis] = start + one * (float)at;
            ++i;
        }
    }
    for (auto& child : n.kids) {
        Node& k = *child;
        if (!k.active) continue;
        const float up = axis ? 1 - k.pivot[1] : k.pivot[0];        // of the pivot from the upper left corner
        if (!k.placed[axis]) {
            const float a = axis ? 1 - k.high[1] : k.low[0], b = axis ? 1 - k.low[1] : k.high[0];
            k.is[axis] = room * (b - a) + k.size[axis];
            k.corner[axis] = room * (a + (b - a) * up) + (axis ? -k.at[1] : k.at[0]) - up * k.is[axis];
        }
        auto resize = [&](float size) { k.corner[axis] += up * (k.is[axis] - size); k.is[axis] = size; };
        if (k.fitter[axis]) resize(k.fitter[axis] == 1 ? k.least[axis] : k.wanted[axis]);
        if (k.aspect == 1 && axis == 1) resize(k.is[0] / k.ratio);
        if (k.aspect == 2 && axis == 0) resize(k.is[1] * k.ratio);
        if (k.aspect >= 3) {
            const float w = n.is[0], h = n.is[1];
            const bool wide = (h * k.ratio < w) != (k.aspect == 4);         // its height is the parent's
            k.is[axis] = axis ? (wide ? h : w / k.ratio) : wide ? h * k.ratio : w;
            k.corner[axis] = (room - k.is[axis]) * up;
        }
        give(k, axis);
    }
}

void Stage::place(Node& n, const Rect& within, float alpha) {
    n.strength = alpha * n.alpha;
    n.seen = within;
    if (n.mask) {
        const Vec a = n.world(0, 0), b = n.world(n.is[0], n.is[1]), c = n.world(n.is[0], 0), d = n.world(0, n.is[1]);
        const float x0 = std::max(within.x, std::min({a.x, b.x, c.x, d.x})), y0 = std::max(within.y, std::min({a.y, b.y, c.y, d.y}));
        n.seen = {x0, y0, std::max(0.f, std::min(within.right(), std::max({a.x, b.x, c.x, d.x})) - x0), std::max(0.f, std::min(within.bottom(), std::max({a.y, b.y, c.y, d.y})) - y0)};
    }
    for (auto& k : n.kids) {
        if (!k->active) continue;
        const float px = k->pivot[0] * k->is[0], py = (1 - k->pivot[1]) * k->is[1];
        Matrix m = n.world * Matrix::move(k->corner[0] + px, k->corner[1] + py);
        if (k->turn != 0) m = m * Matrix::turn(-k->turn * kPi / 180);
        if (k->scale[0] != 1 || k->scale[1] != 1) m = m * Matrix::scale(k->scale[0], k->scale[1]);
        k->world = m * Matrix::move(-px, -py);
        place(*k, n.seen, n.strength);
    }
}

void Stage::arrange(Node& canvas, const Matrix& view, float w, float h, const Rect* beyond) {
    canvas.is[0] = w;
    canvas.is[1] = h;
    canvas.world = view;
    // Some sizes across depend on heights: those are right in the second round.
    for (int i = 0; i < 2; ++i) for (int axis = 0; axis < 2; ++axis) { ask(canvas, axis); give(canvas, axis); }
    const Vec a = view(0, 0), b = view(w, h);
    place(canvas, beyond ? *beyond : Rect{std::min(a.x, b.x), std::min(a.y, b.y), std::fabs(b.x - a.x), std::fabs(b.y - a.y)}, 1);
}

void Stage::arrange(Node& canvas, float w, float h, float scale) { arrange(canvas, Matrix::scale(scale, scale), w / scale, h / scale); }

// --- drawing ----------------------------------------------------------------

void Stage::ring(const Matrix& m, float cx, float cy, float outer, float thick, uint32_t colour) {
    if (outer <= 0 || !(colour >> 24)) return;
    // A picture of an edge: nothing, then full. Pieces of the circle are laid along it, so any thickness has a soft edge.
    static constexpr int kSize = 256;
    const float pixels = std::sqrt(std::fabs(m.a * m.d - m.b * m.c));
    if (thick >= outer) {
        if (!disc_.texture) {
            std::vector<uint32_t> px(kSize * kSize);
            for (int y = 0; y < kSize; ++y)
                for (int x = 0; x < kSize; ++x)
                    px[(size_t)y * kSize + (size_t)x] = 0xFFFFFF | (uint32_t)(std::clamp(126.5f - std::hypot((float)x - 127.5f, (float)y - 127.5f), 0.f, 1.f) * 255) << 24;
            disc_ = painter.keep("a full circle", kSize, kSize, px.data());
        }
        const float r = outer * 128 / 126.5f;
        painter.image(disc_, m, {cx - r, cy - r, r * 2, r * 2}, colour);
        return;
    }
    const int n = std::clamp((int)(outer * pixels * 0.35f), 24, 96);
    painter.band(m, cx, cy, outer - thick, outer, n, colour);
}

void Stage::draw(const Node& n, const Image& i, const Matrix& world, uint32_t colour) {
    if (!(colour >> 24)) return;
    Rect to{0, 0, n.is[0], n.is[1]};
    if (to.w <= 0 || to.h <= 0) return;
    if (i.own.texture) { painter.image(i.own, world, to, colour); return; }
    auto s = sprites.find(i.sprite);
    if (i.sprite.empty() || s == sprites.end()) { if (i.sprite.empty()) painter.fill(world, to, colour); return; }
    const Sprite& p = s->second;
    const Picture picture = painter.picture(p.file);
    if (!picture.texture) return;
    if (i.keep && p.w > 0 && p.h > 0 && i.type != Image::Sliced && i.type != Image::Tiled) {
        const float k = std::min(to.w / p.w, to.h / p.h);
        // It stays at the pivot of its rectangle.
        const Rect r{(to.w - p.w * k) * n.pivot[0], (to.h - p.h * k) * (1 - n.pivot[1]), p.w * k, p.h * k};
        to = r;
    }
    const bool edges = p.border[0] + p.border[1] + p.border[2] + p.border[3] > 0;
    if (i.type == Image::Sliced && edges) {
        const float m[4] = {p.border[0] / p.w, p.border[1] / p.h, p.border[2] / p.w, p.border[3] / p.h};
        painter.box(picture, world, to, m, p.w / p.unit, p.h / p.unit, colour, !i.hollow);
    } else if (i.type == Image::Tiled) {
        const float w = p.w / p.unit, h = p.h / p.unit;             // from the lower left corner
        for (float y = to.h; y > 0.01f; y -= h)
            for (float x = 0; x < to.w - 0.01f; x += w) {
                const float a = std::min(w, to.w - x), b = std::min(h, y);
                painter.image(picture, world, {x, y - b, a, b}, colour, {0, 1 - b / h, a / w, b / h});
            }
    } else if (i.type == Image::Filled && i.amount < 1) {
        const float a = std::clamp(i.amount, 0.f, 1.f);
        if (a <= 0) return;
        if (i.method == 0) {
            const float x = i.origin ? 1 - a : 0;
            painter.image(picture, world, {to.x + x * to.w, to.y, a * to.w, to.h}, colour, {x, 0, a, 1});
        } else if (i.method == 1) {
            const float y = i.origin ? 0 : 1 - a;                   // 0: from the bottom
            painter.image(picture, world, {to.x, to.y + y * to.h, to.w, a * to.h}, colour, {0, y, 1, a});
        } else painter.pie(picture, world, to, i.method, i.origin, a, i.clockwise, colour);
    } else if (Matrix back; slant_ && world.invert(back)) {
        // A mask that is turned cannot be left to the chip. What lies in it is turned the same way, so a part of the picture is enough.
        const Matrix m = back * slant_->world;
        const Vec a = m(0, 0), b = m(slant_->is[0], slant_->is[1]);
        const float x0 = std::max(to.x, std::min(a.x, b.x)), y0 = std::max(to.y, std::min(a.y, b.y)), x1 = std::min(to.right(), std::max(a.x, b.x)), y1 = std::min(to.bottom(), std::max(a.y, b.y));
        if (x1 > x0 && y1 > y0) painter.image(picture, world, {x0, y0, x1 - x0, y1 - y0}, colour, {(x0 - to.x) / to.w, (y0 - to.y) / to.h, (x1 - x0) / to.w, (y1 - y0) / to.h});
    } else painter.image(picture, world, to, colour);
}

void Stage::lines(const Node& n, Text& t, int font, float left, float y, float step, size_t count, const Matrix& m, uint32_t colour, float room, size_t first) {
    (void)n;
    painter.accented = false;
    for (size_t i = first; i < count; ++i, y += step) {
        float width = t.lines[i].width;
        for (size_t c = t.lines[i].text.size(); c && t.lines[i].text[c - 1] == ' '; --c) width -= painter.measure(font, t.used, " ").x;
        const float x = left + (room - width) * (float)(t.align % 3) * 0.5f;
        painter.line(font, t.used, t.lines[i].text, m, x, y, colour);
        if (t.under) painter.fill(m, {x, y + t.used * 0.08f, width, t.used * 0.05f}, colour);
    }
}

void Stage::draw(const Node& n, Text& t, float alpha) {
    const int kind = t.font < (int)fonts.size() ? fonts[(size_t)t.font] : 0;
    if (painter.distances(kind)) {
        const Shade shade = t.font < (int)shades.size() ? shades[(size_t)t.font] : Shade();
        const Colour full = t.colour * t.tint * shade.face;
        if (t.say.empty() || full.a * alpha < 0.003f) return;
        const float w = n.is[0] - t.margin[0] - t.margin[2], h = n.is[1] - t.margin[1] - t.margin[3];
        fit(t, w, h);
        const float line = painter.lineHeight(kind, t.used), step = painter.lineStep(kind, t.used) * t.gap + t.extra * painter.unit(kind) * t.used;
        size_t count = t.lines.size();
        if (!t.taller) while (count > 1 && line + step * (float)(count - 1) > h + line * 0.3f) --count;
        const float high = line + step * (float)(count - 1), y = t.margin[1] + (h - high) * (float)(t.align / 3) * 0.5f + painter.ascent(kind, t.used);
        if (shade.font >= 0) {
            const Colour c{shade.colour.r, shade.colour.g, shade.colour.b, shade.colour.a * full.a};
            lines(n, t, shade.font, t.margin[0] + shade.x * t.used, y - shade.y * t.used, step, count, n.world, c.pack(alpha), w);
        }
        if (!t.fades) {
            painter.accent = t.accent.a > 0 ? t.accent.pack(alpha) : 0;
            lines(n, t, kind, t.margin[0], y, step, count, n.world, full.pack(alpha), w);
            painter.accent = 0;
            return;
        }
        static constexpr int kBands = 8;                            // the chip knows one colour at a time
        for (size_t l = 0; l < count; ++l) for (int i = 0; i < kBands; ++i) {       // every letter has the whole of it
            const float own = y + step * (float)l, top = own - painter.ascent(kind, t.used);
            const Vec a = n.world(0, top + line * (float)i / kBands), b = n.world(0, top + line * (float)(i + 1) / kBands);
            const Rect c = painter.clipped();
            const float from = i ? a.y : c.y, to = i + 1 < kBands ? b.y : c.bottom();
            painter.clip({c.x, from, c.w, std::max(0.f, to - from)});
            lines(n, t, kind, t.margin[0], own, step, l + 1, n.world, (full * mix(t.top, t.bottom, ((float)i + 0.5f) / kBands)).pack(alpha), w, l);
            painter.unclip();
        }
        return;
    }
    const uint32_t colour = (t.colour * t.tint).pack(alpha);
    if (t.say.empty() || !(colour >> 24)) return;
    fit(t, n.is[0], n.is[1]);
    const int font = t.font < (int)fonts.size() ? fonts[(size_t)t.font] : 0;
    const float line = painter.lineHeight(font, t.used), step = line * t.gap;
    size_t count = t.lines.size();
    if (!t.taller) while (count > 1 && line + step * (float)(count - 1) > n.is[1] + line * 0.3f) --count;
    if (!t.taller && n.is[1] < line * 0.3f) return;
    const float high = line + step * (float)(count - 1);
    float y = (n.is[1] - high) * (float)(t.align / 3) * 0.5f + painter.ascent(font, t.used);
    for (size_t i = 0; i < count; ++i, y += step) {
        float width = t.lines[i].width;
        for (size_t c = t.lines[i].text.size(); c && t.lines[i].text[c - 1] == ' '; --c) width -= painter.measure(font, t.used, " ").x;
        painter.line(font, t.used, t.lines[i].text, n.world, (n.is[0] - width) * (float)(t.align % 3) * 0.5f, y, colour);
    }
}

void Stage::draw(Node& n, float alpha) {
    if (!n.active) return;
    const float all = n.strength * alpha;
    if (all <= 0.002f) return;
    const Node* const slant = slant_;
    if (n.mask) {
        painter.clip(n.seen);
        if (std::fabs(n.world.b) + std::fabs(n.world.c) > 0.01f * std::sqrt(std::fabs(n.world.a * n.world.d - n.world.b * n.world.c))) slant_ = &n;
    }
    if (n.image && n.image->on && n.shape != 1) {
        if (n.shadow.on) {
            Colour c = n.shadow.colour;
            c.a *= n.image->colour.a * n.image->tint.a;
            draw(n, *n.image, n.world * Matrix::move(n.shadow.x, -n.shadow.y), c.pack(all));
        }
        draw(n, *n.image, all);
    }
    if (n.circle && n.circle->on) {
        const float r = n.is[0] / 2;                                // the script takes the width for both
        ring(n.world, r, n.is[1] / 2, r, n.circle->full ? r : std::min(n.circle->thick, r), (n.circle->colour * n.circle->tint).pack(all));
    }
    if (n.text && n.text->on) draw(n, *n.text, all);
    for (auto& k : n.kids) draw(*k, alpha);
    if (n.mask) painter.unclip();
    slant_ = slant;
}

void Stage::look(Node& root, const Node* pressed, float dt) {
    root.each([&](Node& n) {
        if (n.button && n.button->moves) {
            Button& b = *n.button;
            const int state = !b.on ? 3 : &n == pressed ? 2 : 0;
            if (n.animator && state != b.shown) {
                static const char* const names[4] = {"Normal", "Highlighted", "Pressed", "Disabled"};
                for (const char* s : names) n.animator->clear(s);
                n.animator->set(names[state]);
                b.shown = state;
            }
            return;
        }
        if (!n.button || !n.button->target) return;
        Button& b = *n.button;
        const int state = !b.on ? 3 : &n == pressed ? 2 : 0;
        const Colour& to = b.colours[state];
        float* now[4] = {&b.target->tint.r, &b.target->tint.g, &b.target->tint.b, &b.target->tint.a};
        const float want[4] = {to.r, to.g, to.b, to.a}, step = dt / 0.1f;
        for (int i = 0; i < 4; ++i) *now[i] += std::clamp(want[i] - *now[i], -step, step);
        if (b.others[1].empty()) return;
        static_cast<Image*>(b.target)->sprite = state && !b.others[state - 1].empty() ? b.others[state - 1] : b.usual;
    });
}

Node* Stage::hit(Node& n, float x, float y) {
    if (!n.active) return nullptr;
    if (x < n.seen.x || y < n.seen.y || x >= n.seen.right() || y >= n.seen.bottom()) return nullptr;
    for (size_t i = n.kids.size(); i--;) if (Node* h = hit(*n.kids[i], x, y)) return h;
    const Graphic* g = n.graphic();
    Matrix back;
    if (!g || !g->on || g->through || !n.world.invert(back)) return nullptr;
    const Vec v = back(x, y);
    return v.x >= 0 && v.y >= 0 && v.x < n.is[0] && v.y < n.is[1] ? &n : nullptr;
}

Node* handler(Node* n) {
    while (n && !n->handler && !(n->button && n->button->on)) n = n->parent;
    return n;
}

} // namespace playlink::ugui
