#include "widgets.hpp"

#include <algorithm>
#include <cmath>

namespace agenda {

using kip::Json;

Widget Screen::nowhere_;

uint32_t screenColour(const Tint& t) {
    auto n = [](float v) { return v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(std::min(v, 1.f), 1 / 2.4f) - 0.055f; };
    return playlink::rgba(n(t[0]), n(t[1]), n(t[2]), t[3]);
}

static Tint operator*(const Tint& a, const Tint& b) { return {{a[0] * b[0], a[1] * b[1], a[2] * b[2], a[3] * b[3]}}; }

std::string Theme::say(const std::string& key) const {
    auto it = texts.find(language);
    if (it == texts.end()) it = texts.find("en-US");
    return it == texts.end() ? key : it->second[key.c_str()].asString();
}

// --- building ---------------------------------------------------------------

// ui.json: {"widgets": {class: {"r": root, "a": {animation: {"l": length, "t": [tracks]}}, "p": padding}}, "pictures": {number: name}}.
// What is missing has the default value.
//   Every widget: t type, n name, v visibility, r movement (x, y, angle, scale x and y, shear x and y), o pivot, y children, s slot.
//   Image: b brush, c colour. Border: and k colour of the content, p padding. Button: and b2 brush while pressed, x sound.
//   TextBlock: x text, c colour, f font, z size in points, j alignment, m margin, w wraps by itself, w2 width of a line, w3 least width.
//   ScaleBox: d direction. Spacer: z size. ProgressBar: b, b2 what fills it, c its colour. GridPanel: f, g shares of columns and rows.
//   Another class (name_C): u settings, p padding.
//   Brush: i picture (none: white), z size, d how it is drawn, m margin, c colour.
//   Slot on a canvas: o offsets, a anchors, l alignment, s as large as the content, q order. Others: h, v alignment, p padding,
//   f share, g column and row.
//   Track: k what it changes, w widget, c channels (null: left alone; a number; or keys with interpolation, time, value, slope before
//   and after), e events or sounds with their times.

static bool none(const Json& j) { return j.type() == Json::Null; }
static void numbers(const Json& j, float* to, int n) { for (int i = 0; i < n && i < (int)j.items().size(); ++i) to[i] = j.items()[i].asFloat(); }
static Tint tint(const Json& j) { Tint t{{1, 1, 1, 1}}; numbers(j, t.data(), 4); return t; }

Brush Screen::brush(const Json& j) {
    Brush b;
    b.image = j["i"].asString();
    if (j["z"].items().size() == 2) { b.w = j["z"].items()[0].asFloat(); b.h = j["z"].items()[1].asFloat(); }
    b.draw = j["d"].asInt();
    numbers(j["m"], b.margin, 4);
    b.tint = tint(j["c"]);
    return b;
}

std::unique_ptr<Widget> Screen::build(const Json& j, Widget* parent) {
    static const std::map<std::string, Kind> kinds{
        {"CanvasPanel", Kind::Canvas}, {"Overlay", Kind::Overlay}, {"VerticalBox", Kind::Column}, {"HorizontalBox", Kind::Row}, {"GridPanel", Kind::Grid},
        {"ScaleBox", Kind::Scale}, {"ScrollBox", Kind::Scroll}, {"Border", Kind::Border}, {"Button", Kind::Button}, {"Image", Kind::Image},
        {"TextBlock", Kind::Text}, {"Spacer", Kind::Spacer}, {"ProgressBar", Kind::Progress}, {"SMG014EditableTextBox", Kind::Field}};
    auto w = std::make_unique<Widget>();
    w->owner = this;
    w->parent = parent;
    w->name = j["n"].asString();
    names_[w->name] = w.get();
    w->visibility = j["v"].asInt();
    const std::string type = j["t"].asString();
    auto kind = kinds.find(type);
    w->kind = kind == kinds.end() ? Kind::Screen : kind->second;
    if (j["r"].items().size() == 7) {
        float r[7];
        numbers(j["r"], r, 7);
        w->shift[0] = r[0]; w->shift[1] = r[1]; w->angle = r[2]; w->zoom[0] = r[3]; w->zoom[1] = r[4]; w->shear[0] = r[5]; w->shear[1] = r[6];
    }
    if (w->kind != Kind::Screen) numbers(j["o"], w->pivot, 2);
    const Json& s = j["s"];
    numbers(s["o"], w->slot.offset, 4);
    numbers(s["a"], w->slot.anchor, 4);
    numbers(s["l"], w->slot.align, 2);
    numbers(s["p"], w->slot.pad, 4);
    w->slot.fit = s["s"].asInt() != 0;
    w->slot.order = s["q"].asInt();
    w->slot.h = s["h"].asInt();
    w->slot.v = s["v"].asInt();
    if (!none(s["f"])) w->slot.fill = s["f"].asFloat();
    if (s["g"].items().size() == 2) { w->slot.column = s["g"].items()[0].asInt(); w->slot.row = s["g"].items()[1].asInt(); }

    switch (w->kind) {
        case Kind::Button:
            w->pressed = brush(j["b2"]);
            w->sound = j["x"].asString();
            [[fallthrough]];
        case Kind::Border:
            w->content = tint(j["k"]);
            numbers(j["p"], w->pad, 4);
            [[fallthrough]];
        case Kind::Image:
            w->brush = brush(j["b"]);
            w->colour = tint(j["c"]);
            w->light = w->brush.image.rfind("T_LF_", 0) == 0;
            break;
        case Kind::Text:
            w->text = j["x"].asString();
            w->colour = tint(j["c"]);
            w->font = j["f"].asString() == "main" ? 0 : j["f"].asString() == "sub" ? 1 : 2;
            w->points = j["z"].asFloat();
            w->justify = j["j"].asInt();
            numbers(j["m"], w->pad, 4);
            w->wrap = j["w"].asInt() != 0;
            w->wrapAt = j["w2"].asFloat();
            w->least = j["w3"].asFloat();
            break;
        case Kind::Progress:
            w->brush = brush(j["b"]);
            w->pressed = brush(j["b2"]);
            w->colour = tint(j["c"]);
            break;
        case Kind::Scale: w->stretch = j["d"].asInt(); break;
        case Kind::Spacer: numbers(j["z"], w->size, 2); break;
        case Kind::Grid:
            for (auto& v : j["f"].items()) w->columns.push_back(v.asFloat());
            for (auto& v : j["g"].items()) w->rows.push_back(v.asFloat());
            break;
        case Kind::Screen:
            w->screen = make(*theme, type.substr(0, type.size() - 2), &j["u"]);
            numbers(j["p"], w->pad, 4);
            break;
        default: break;
    }
    for (auto& c : j["y"].items()) w->children.push_back(build(c, w.get()));
    if (w->kind == Kind::Button && w->children.empty()) {       // SButton's own padding, which a child would replace
        w->pad[0] += 4; w->pad[2] += 4;
        w->pad[1] += 2; w->pad[3] += 2;
    }
    return w;
}

std::unique_ptr<Screen> Screen::make(Theme& theme, const std::string& name, const Json* settings) {
    auto s = std::make_unique<Screen>();
    s->name = name;
    s->theme = &theme;
    if (settings) {
        const Json& u = *settings;
        s->number = u["CardNumber"].asInt() + u["SlotID"].asInt();
        s->isAgenda = u["IsHiddenAgenda"].asBool();
        s->isGoal = u["IsGoldenHiddenAgenda"].asBool();
        s->isPrediction = u["IsPossiblePrediction"].asBool();
        s->isRole = u["IsRoleCard"].asBool();
        s->isTrust = u["IsTrustCard"].asBool();
        s->title = u["Name"].asString();
        s->description = u["Description"].asString();
        s->picture = u["Texture"].asString();
        s->largePicture = u["DescriptionTexture"].asString();
    }
    const Json& j = theme.widgets[name.c_str()];
    if (none(j["r"])) { s->root = std::make_unique<Widget>(); s->root->owner = s.get(); return s; }
    s->root = s->build(j["r"], nullptr);
    numbers(j["p"], s->pad, 4);
    for (auto& a : j["a"].members()) {
        Animation& out = s->animations_[a.first];
        out.length = a.second["l"].asFloat();
        for (auto& t : a.second["t"].items()) {
            Track track{t["k"].asString(), nullptr, &t};
            if (!none(t["w"])) {
                auto it = s->names_.find(t["w"].asString());
                if (it == s->names_.end()) continue;
                track.target = it->second;
            }
            out.tracks.push_back(track);
        }
    }
    return s;
}

Widget* Screen::find(const std::string& n) {
    auto it = names_.find(n);
    return it == names_.end() ? &nowhere_ : it->second;
}

// --- animations -------------------------------------------------------------

void Screen::play(const std::string& n, float from, bool forever) {
    if (!animations_.count(n)) return;
    stop(n);
    players_.push_back({n, from, forever, true});
    apply(animations_[n], from);
}

void Screen::stop(const std::string& n) {
    players_.erase(std::remove_if(players_.begin(), players_.end(), [&](const Player& p) { return p.name == n; }), players_.end());
}

bool Screen::playing(const std::string& n) const {
    for (auto& p : players_) if (p.name == n) return true;
    return false;
}

static void ticks(Widget& w, float dt) {
    if (w.screen) w.screen->tick(dt);
    for (auto& c : w.children) ticks(*c, dt);
}

void Screen::tick(float dt) {
    std::vector<Player> now;
    now.swap(players_);
    std::vector<std::string> finished;
    std::vector<std::pair<const Animation*, std::array<float, 3>>> passed;
    for (auto& p : now) {
        const Animation& a = animations_[p.name];
        const float from = p.time;
        p.time += dt;
        const float to = p.time;
        const bool over = !p.forever && p.time >= a.length;
        if (p.forever && a.length > 0) p.time = std::fmod(p.time, a.length); else if (over) p.time = a.length;
        apply(a, p.time);
        passed.push_back({&a, {{from, to, p.fresh ? 1.f : 0.f}}});
        p.fresh = false;
        if (over) finished.push_back(p.name); else players_.push_back(p);
    }
    // The program may start other animations from here.
    for (auto& p : passed) events(*p.first, p.second[0], p.second[1], p.second[2] != 0);
    for (auto& f : finished) if (onFinished) onFinished(f);
    ticks(*root, dt);
}

void Screen::events(const Animation& a, float from, float to, bool first) {
    for (auto& t : a.tracks) {
        if (t.kind != "event" && t.kind != "sound") continue;
        for (auto& e : (*t.data)["e"].items()) {
            const float at = e.items()[0].asFloat();
            if (!((at > from || (first && at == from)) && at <= to)) continue;
            const std::string what = e.items()[1].asString();
            if (t.kind == "sound") { if (theme->play) theme->play(what); }
            else if (onEvent) onEvent(what);
        }
    }
}

// False when the animation leaves this value alone.
static bool sample(const Json& curve, float time, float& out) {
    if (none(curve)) return false;
    const auto& keys = curve.items();
    if (keys.empty()) { out = curve.asFloat(); return true; }
    auto key = [&](size_t i, int n) { return keys[i].items()[n].asFloat(); };
    if (time <= key(0, 1)) { out = key(0, 2); return true; }
    size_t i = 0;
    while (i + 1 < keys.size() && key(i + 1, 1) <= time) ++i;
    out = key(i, 2);
    if (i + 1 == keys.size() || key(i, 0) == 1) return true;
    const float length = key(i + 1, 1) - key(i, 1), t = length > 0 ? (time - key(i, 1)) / length : 1, end = key(i + 1, 2);
    if (key(i, 0) == 0) { out += (end - out) * t; return true; }
    const float a = out, b = a + key(i, 4) * length / 3, c = end - key(i + 1, 3) * length / 3, u = 1 - t;
    out = u * u * u * a + 3 * u * u * t * b + 3 * u * t * t * c + t * t * t * end;
    return true;
}

void Screen::apply(const Animation& a, float time) {
    for (auto& t : a.tracks) {
        Widget* w = t.target;
        if (!w) continue;
        const auto& c = (*t.data)["c"].items();
        auto set = [&](size_t i, float& to) { if (i < c.size()) sample(c[i], time, to); };
        if (t.kind == "move") {
            set(0, w->shift[0]); set(1, w->shift[1]); set(2, w->angle); set(3, w->zoom[0]); set(4, w->zoom[1]); set(5, w->shear[0]); set(6, w->shear[1]);
        } else if (t.kind == "colour") for (int i = 0; i < 4; ++i) set(i, w->colour[i]);
        else if (t.kind == "opacity") set(0, w->opacity);
        else if (t.kind == "offsets") for (int i = 0; i < 4; ++i) set(i, w->slot.offset[i]);
        else if (t.kind == "from") for (int i = 0; i < 2; ++i) set(i, w->slot.anchor[i]);
        else if (t.kind == "to") for (int i = 0; i < 2; ++i) set(i, w->slot.anchor[2 + i]);
        else if (t.kind == "visibility") { float v = (float)w->visibility; set(0, v); w->visibility = (int)(v + 0.5f); }
    }
}

// --- layout -----------------------------------------------------------------

struct Layout {
    Painter& p;

    static float pixels(const Widget& w) { return w.points * 96 / 72; }

    // Order of the children on a canvas: the higher ones later.
    static std::vector<Widget*> order(const Widget& w) {
        std::vector<Widget*> list;
        for (auto& c : w.children) list.push_back(c.get());
        if (w.kind == Kind::Canvas) std::stable_sort(list.begin(), list.end(), [](Widget* a, Widget* b) { return a->slot.order < b->slot.order; });
        return list;
    }

    Vec wanted(Widget& w) {
        if (w.visibility == Collapsed) return w.desired = {};
        Vec d;
        for (auto& c : w.children) wanted(*c);
        auto outer = [](const Widget& c) { return Vec{c.desired.x + c.slot.pad[0] + c.slot.pad[2], c.desired.y + c.slot.pad[1] + c.slot.pad[3]}; };
        switch (w.kind) {
            case Kind::Canvas:
                for (auto& c : w.children) {
                    if (c->visibility == Collapsed) continue;
                    const Slot& s = c->slot;
                    const Vec size = s.fit ? c->desired : Vec{s.offset[2], s.offset[3]};
                    auto docked = [&](int i) { return s.anchor[i] == s.anchor[2 + i] && (s.anchor[i] == 0 || s.anchor[i] == 1); };
                    d.x = std::max(d.x, size.x + (docked(0) ? std::fabs(s.offset[0]) : 0));
                    d.y = std::max(d.y, size.y + (docked(1) ? std::fabs(s.offset[1]) : 0));
                }
                break;
            case Kind::Overlay: case Kind::Scale:
                for (auto& c : w.children) if (c->visibility != Collapsed) { d.x = std::max(d.x, outer(*c).x); d.y = std::max(d.y, outer(*c).y); }
                break;
            case Kind::Column: case Kind::Scroll:
                for (auto& c : w.children) if (c->visibility != Collapsed) { d.x = std::max(d.x, outer(*c).x); d.y += outer(*c).y; }
                break;
            case Kind::Row:
                for (auto& c : w.children) if (c->visibility != Collapsed) { d.x += outer(*c).x; d.y = std::max(d.y, outer(*c).y); }
                break;
            case Kind::Grid: {
                std::vector<float> x, y;
                cells(w, x, y);
                for (float v : x) d.x += v;
                for (float v : y) d.y += v;
                break;
            }
            case Kind::Border: case Kind::Button: {
                if (w.kind == Kind::Button || w.children.empty()) { d.x = w.pad[0] + w.pad[2]; d.y = w.pad[1] + w.pad[3]; }
                if (!w.children.empty() && w.children[0]->visibility != Collapsed) { d.x += outer(*w.children[0]).x; d.y += outer(*w.children[0]).y; }
                break;
            }
            case Kind::Image: case Kind::Progress: d = {w.brush.w, w.brush.h}; break;
            case Kind::Spacer: d = {w.size[0], w.size[1]}; break;
            case Kind::Text: {
                const float wrap = w.wrap ? std::max(0.f, w.lastWidth - w.pad[0] - w.pad[2]) : w.wrapAt;
                if (w.measured != w.text || w.measuredWrap != wrap) {
                    w.measured = w.text;
                    w.measuredWrap = wrap;
                    w.measure = p.measure(w.owner->theme->fonts[w.font], pixels(w), w.text, wrap);
                }
                d = {std::max(w.measure.x + w.pad[0] + w.pad[2], w.least), w.measure.y + w.pad[1] + w.pad[3]};
                break;
            }
            case Kind::Screen:
                d = wanted(*w.screen->root);
                d.x += w.screen->pad[0] + w.screen->pad[2];
                d.y += w.screen->pad[1] + w.screen->pad[3];
                break;
            default: break;
        }
        return w.desired = d;
    }

    static void cells(const Widget& w, std::vector<float>& x, std::vector<float>& y) {
        for (auto& c : w.children) {
            if (c->visibility == Collapsed) continue;
            const Slot& s = c->slot;
            if ((int)x.size() <= s.column) x.resize(s.column + 1);
            if ((int)y.size() <= s.row) y.resize(s.row + 1);
            x[s.column] = std::max(x[s.column], c->desired.x + s.pad[0] + s.pad[2]);
            y[s.row] = std::max(y[s.row], c->desired.y + s.pad[1] + s.pad[3]);
        }
    }

    // Columns or rows with a share take what the others leave.
    static void share(std::vector<float>& sizes, const std::vector<float>& shares, float space) {
        float all = 0, fixed = 0;
        for (size_t i = 0; i < sizes.size(); ++i) { const float k = i < shares.size() ? shares[i] : 0; all += k; if (k <= 0) fixed += sizes[i]; }
        if (all > 0) for (size_t i = 0; i < sizes.size(); ++i) if (i < shares.size() && shares[i] > 0) sizes[i] = std::max(0.f, space - fixed) * shares[i] / all;
    }

    // Position and size on one axis of something within a slot.
    static void align(int how, float space, float before, float after, float desired, float& at, float& size) {
        const float room = space - before - after;
        size = std::max(0.f, how == 0 ? room : std::min(desired, room));
        at = how == 0 || how == 1 ? before : how == 2 ? before + (room - size) / 2 : space - after - size;
    }

    void inside(Widget& c, const Matrix& m, const Rect& slot, const Rect& cut) {
        float x, y, w, h;
        align(c.slot.h, slot.w, c.slot.pad[0], c.slot.pad[2], c.desired.x, x, w);
        align(c.slot.v, slot.h, c.slot.pad[1], c.slot.pad[3], c.desired.y, y, h);
        place(c, m * Matrix::move(slot.x + x, slot.y + y), w, h, cut);
    }

    void place(Widget& w, const Matrix& at, float width, float height, const Rect& cut) {
        w.w = width;
        w.h = height;
        w.cut = cut;
        w.lastWidth = width;
        w.at = at;
        if (w.shift[0] || w.shift[1] || w.angle || w.zoom[0] != 1 || w.zoom[1] != 1 || w.shear[0] || w.shear[1]) {
            const float px = w.pivot[0] * width, py = w.pivot[1] * height, deg = 3.14159265f / 180;
            const Matrix lean{1, std::tan(w.shear[1] * deg), std::tan(w.shear[0] * deg), 1, 0, 0};
            w.at = at * Matrix::move(px + w.shift[0], py + w.shift[1]) * Matrix::turn(w.angle * deg) * lean * Matrix::scale(w.zoom[0], w.zoom[1]) * Matrix::move(-px, -py);
        }
        const Matrix& m = w.at;
        switch (w.kind) {
            case Kind::Canvas:
                for (auto& c : w.children) {
                    if (c->visibility == Collapsed) continue;
                    const Slot& s = c->slot;
                    float pos[2], size[2];
                    const float space[2] = {width, height}, want[2] = {c->desired.x, c->desired.y};
                    for (int i = 0; i < 2; ++i) {
                        const float first = s.anchor[i] * space[i], last = s.anchor[2 + i] * space[i];
                        if (s.anchor[i] != s.anchor[2 + i]) {
                            pos[i] = first + s.offset[i];
                            size[i] = last - pos[i] - s.offset[2 + i];
                        } else {
                            size[i] = s.fit ? want[i] : s.offset[2 + i];
                            pos[i] = first + s.offset[i] - size[i] * s.align[i];
                        }
                    }
                    place(*c, m * Matrix::move(pos[0], pos[1]), size[0], size[1], cut);
                }
                break;
            case Kind::Overlay: case Kind::Border: case Kind::Button: {
                Rect slot{0, 0, width, height};
                if (w.kind == Kind::Button) slot = {w.pad[0], w.pad[1], width - w.pad[0] - w.pad[2], height - w.pad[1] - w.pad[3]};
                for (auto& c : w.children) if (c->visibility != Collapsed) inside(*c, m, slot, cut);
                break;
            }
            case Kind::Column: case Kind::Row: {
                const bool down = w.kind == Kind::Column;
                float shares = 0, fixed = 0, at2 = 0;
                auto along = [&](const Widget& c) { return down ? c.desired.y + c.slot.pad[1] + c.slot.pad[3] : c.desired.x + c.slot.pad[0] + c.slot.pad[2]; };
                for (auto& c : w.children) {
                    if (c->visibility == Collapsed) continue;
                    if (c->slot.fill >= 0) { shares += c->slot.fill; fixed += down ? c->slot.pad[1] + c->slot.pad[3] : c->slot.pad[0] + c->slot.pad[2]; }
                    else fixed += along(*c);
                }
                const float rest = std::max(0.f, (down ? height : width) - fixed);
                for (auto& c : w.children) {
                    if (c->visibility == Collapsed) continue;
                    const float pads = down ? c->slot.pad[1] + c->slot.pad[3] : c->slot.pad[0] + c->slot.pad[2];
                    const float size = c->slot.fill >= 0 ? (shares > 0 ? rest * c->slot.fill / shares : 0) + pads : along(*c);
                    inside(*c, m, down ? Rect{0, at2, width, size} : Rect{at2, 0, size, height}, cut);
                    at2 += size;
                }
                break;
            }
            case Kind::Grid: {
                std::vector<float> x, y;
                cells(w, x, y);
                share(x, w.columns, width);
                share(y, w.rows, height);
                for (auto& c : w.children) {
                    if (c->visibility == Collapsed) continue;
                    Rect slot{0, 0, x[c->slot.column], y[c->slot.row]};
                    for (int i = 0; i < c->slot.column; ++i) slot.x += x[i];
                    for (int i = 0; i < c->slot.row; ++i) slot.y += y[i];
                    inside(*c, m, slot, cut);
                }
                break;
            }
            case Kind::Scale:
                for (auto& c : w.children) {
                    if (c->visibility == Collapsed) continue;
                    float dx = c->desired.x, dy = c->desired.y, k = 1;
                    if (dx > 0 && dy > 0) k = std::min(width / dx, height / dy);
                    if (w.stretch == 1) k = std::min(k, 1.f);
                    if (w.stretch == 2) k = std::max(k, 1.f);
                    if (k <= 0) { c->w = c->h = 0; c->at = m; continue; }
                    const Slot& s = c->slot;
                    auto where = [&](int how, float space, float before, float after, float size) {
                        return how < 2 ? before : how == 2 ? before + (space - before - after - size) / 2 : space - after - size;
                    };
                    const float x = where(s.h, width, s.pad[0], s.pad[2], dx * k), y = where(s.v, height, s.pad[1], s.pad[3], dy * k);
                    if (s.h == 0) dx = width / k;
                    if (s.v == 0) dy = height / k;
                    place(*c, m * Matrix::move(x, y) * Matrix::scale(k, k), dx, dy, cut);
                }
                break;
            case Kind::Scroll: {
                const Vec a = m(0, 0), b = m(width, height);
                Rect view{std::max(cut.x, std::min(a.x, b.x)), std::max(cut.y, std::min(a.y, b.y)), 0, 0};
                view.w = std::max(0.f, std::min(cut.right(), std::max(a.x, b.x)) - view.x);
                view.h = std::max(0.f, std::min(cut.bottom(), std::max(a.y, b.y)) - view.y);
                w.scrollEnd = std::max(0.f, w.desired.y - height);
                w.scroll = std::clamp(w.scroll, 0.f, w.scrollEnd);
                float y = -w.scroll;
                for (auto& c : w.children) {
                    if (c->visibility == Collapsed) continue;
                    const float size = c->desired.y + c->slot.pad[1] + c->slot.pad[3];
                    inside(*c, m, {0, y, width, size}, view);
                    y += size;
                }
                break;
            }
            case Kind::Screen: {
                const float* q = w.screen->pad;
                if (w.screen->root->visibility != Collapsed)
                    place(*w.screen->root, m * Matrix::move(q[0], q[1]), width - q[0] - q[2], height - q[1] - q[3], cut);
                break;
            }
            default: break;
        }
    }

    // --- drawing ---

    void draw(const Brush& b, const Widget& w, const Tint& t, float opacity, const Rect& to) {
        if (b.draw == Nothing) return;
        Tint all = t * b.tint;
        all[3] *= opacity;
        const uint32_t colour = screenColour(all);
        if (!(colour >> 24)) return;
        if (!p.ready(b.image)) return;                  // it is being read; no frame waits for the disk
        const auto picture = p.picture(b.image);
        if (b.draw == Whole || b.image.empty()) { p.image(picture, w.at, to, colour, {0, 0, 1, 1}, w.light); return; }
        p.box(picture, w.at, to, b.margin, b.w, b.h, colour, b.draw == Box);
    }

    void paint(Widget& w, Tint t, const Widget* held) {
        if (!w.shown()) return;
        const Rect all{0, 0, w.w, w.h};
        switch (w.kind) {
            case Kind::Image: draw(w.brush, w, t * w.colour, w.opacity, all); break;
            case Kind::Border: draw(w.brush, w, t * w.colour, 1, all); t = t * w.content; break;
            case Kind::Button: draw(held == &w ? w.pressed : w.brush, w, t * w.colour, 1, all); t = t * w.content; break;
            case Kind::Progress:
                draw(w.brush, w, t, 1, all);
                if (w.percent > 0) {            // from the left, cut and not squeezed
                    const Vec a = w.at(0, 0), b = w.at(w.w * w.percent, w.h);
                    p.clip({std::min(a.x, b.x), std::min(a.y, b.y), std::fabs(b.x - a.x), std::fabs(b.y - a.y)});
                    draw(w.pressed, w, t * w.colour, 1, all);
                    p.unclip();
                }
                break;
            case Kind::Text: {
                const uint32_t colour = screenColour(t * w.colour);
                if (w.text.empty() || !(colour >> 24)) break;
                const int font = w.owner->theme->fonts[w.font];
                const float size = pixels(w), room = w.w - w.pad[0] - w.pad[2];
                float y = w.pad[1] + p.ascent(font, size);
                for (auto& l : p.lay(font, size, w.text, w.wrap ? room : w.wrapAt)) {
                    const float free = std::max(0.f, room - l.width);
                    p.line(font, size, l.text, w.at, w.pad[0] + (w.justify == 0 ? 0 : w.justify == 1 ? free / 2 : free), y, colour);
                    y += p.lineHeight(font, size);
                }
                break;
            }
            case Kind::Screen: paint(*w.screen->root, t, held); break;
            default: break;
        }
        if (w.children.empty()) return;
        const bool cut = w.kind == Kind::Scroll;
        if (cut) {
            const Vec a = w.at(0, 0), b = w.at(w.w, w.h);
            p.clip({std::min(a.x, b.x), std::min(a.y, b.y), std::fabs(b.x - a.x), std::fabs(b.y - a.y)});
        }
        for (Widget* c : order(w)) {
            if (cut) {                          // long lists: only what can be seen
                const float top = w.at(0, 0).y, bottom = w.at(w.w, w.h).y, y0 = c->at(0, 0).y, y1 = c->at(c->w, c->h).y;
                if (w.at.b == 0 && (y1 < top || y0 > bottom)) continue;
            }
            paint(*c, t, held);
        }
        if (cut) p.unclip();
    }

    // --- touches ---

    static Widget* touched(Widget& w, float x, float y) {
        if (!w.shown() || w.visibility == Untouchable) return nullptr;
        if (w.kind == Kind::Scroll) {
            Matrix back;
            if (!w.at.invert(back)) return nullptr;
            const Vec q = back(x, y);
            if (q.x < 0 || q.y < 0 || q.x > w.w || q.y > w.h) return nullptr;
        }
        if (w.screen) if (Widget* hit = touched(*w.screen->root, x, y)) return hit;
        auto list = order(w);
        for (auto it = list.rbegin(); it != list.rend(); ++it) if (Widget* hit = touched(**it, x, y)) return hit;
        if (w.visibility != Visible) return nullptr;
        if (w.kind != Kind::Image && w.kind != Kind::Border && w.kind != Kind::Button && w.kind != Kind::Scroll) return nullptr;
        Matrix back;
        if (!w.at.invert(back)) return nullptr;
        const Vec q = back(x, y);
        return q.x >= 0 && q.y >= 0 && q.x < w.w && q.y < w.h ? &w : nullptr;
    }
};

void arrange(Screen& s, Painter& p, const Matrix& at, float w, float h) {
    Layout l{p};
    // The second time around the texts know how wide they are.
    for (int i = 0; i < 2; ++i) { l.wanted(*s.root); l.place(*s.root, at, w, h, {-1e6f, -1e6f, 2e6f, 2e6f}); }
}

void paint(Screen& s, Painter& p, const Widget* held) { Layout{p}.paint(*s.root, {{1, 1, 1, 1}}, held); }

Widget* touched(Screen& s, float x, float y) { return Layout::touched(*s.root, x, y); }

Widget* above(Widget* w, Kind kind) {
    while (w && w->kind != kind) w = w->parent;     // buttons and lists always lie within one screen
    return w;
}

void reveal(Widget* scroller, Widget* child) {
    Matrix back;
    if (!scroller->at.invert(back)) return;
    const Vec q = child->at(0, 0), here = back(q.x, q.y);
    if (here.y < 0) scroller->scroll += here.y;
    else if (here.y + child->h > scroller->h) scroller->scroll += std::min(here.y, here.y + child->h - scroller->h);
    scroller->speed = 0;
}

} // namespace agenda
