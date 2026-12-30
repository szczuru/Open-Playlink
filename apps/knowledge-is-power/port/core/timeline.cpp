#include "timeline.hpp"

#include <algorithm>
#include <cmath>

namespace kip {

float curveAt(const std::vector<float>& k, float t) {
    const size_t n = k.size() / 4;
    if (!n) return t;
    if (t <= k[0]) return k[1];
    for (size_t i = 1; i < n; ++i) {
        const float *a = &k[(i - 1) * 4], *b = &k[i * 4];
        if (t > b[0]) continue;
        const float d = b[0] - a[0];
        if (d <= 0) return b[1];
        const float s = (t - a[0]) / d, s2 = s * s, s3 = s2 * s;
        return (2 * s3 - 3 * s2 + 1) * a[1] + (s3 - 2 * s2 + s) * d * a[3] + (3 * s2 - 2 * s3) * b[1] + (s3 - s2) * d * b[2];
    }
    return k[(n - 1) * 4 + 1];
}

static Node* marked(Node& n, int mark) {
    if (n.mark == mark) return &n;
    for (auto& c : n.children) if (Node* f = marked(*c, mark)) return f;
    return nullptr;
}

static void apply(const Timeline::Entry& e, Node& n, float t, const Assets& assets) {
    if (e.kind == Timeline::On) { if (t >= e.start) n.active = e.to[0] != 0; return; }
    if (e.kind == Timeline::Frames) {
        const auto pictures = assets.frames(e.prefix);
        if (pictures.empty()) return;
        const int count = (int)pictures.size(), at = (int)(std::max(0.f, t - e.start) * e.to[0]);
        n.look.picture = n.look.picture.substr(0, n.look.picture.find(':') + 1) + pictures[e.to[1] != 0 ? at % count : std::min(at, count - 1)];
        return;
    }
    const float share = e.end > e.start ? std::clamp((t - e.start) / (e.end - e.start), 0.f, 1.f) : t >= e.start ? 1.f : 0.f;
    const float k = curveAt(e.curve, share);
    auto mix = [&](int i, float now) { const float from = e.relative ? now : e.from[i]; return from + (e.to[i] - from) * k; };
    switch (e.kind) {
    case Timeline::Pos: n.x = mix(0, n.x); n.y = mix(1, n.y); break;
    case Timeline::Rot: n.turn = mix(0, n.turn); break;
    case Timeline::Scale: n.sx = mix(0, n.sx); n.sy = mix(1, n.sy); break;
    case Timeline::Tint: n.colour = {mix(0, n.colour.r), mix(1, n.colour.g), mix(2, n.colour.b), mix(3, n.colour.a)}; break;
    case Timeline::Alpha: n.colour.a = mix(0, n.colour.a); if (n.panel) n.alpha = n.colour.a; break;
    case Timeline::Size: n.look.w = mix(0, n.look.w); n.look.h = mix(1, n.look.h); break;
    default: break;
    }
}

void Timeline::play(Node& root, float t, const Assets& assets) const {
    for (size_t i = entries.size(); i-- > 0;)       // the first of several changes sets the value from which all begin
        if (entries[i].begins && t < entries[i].start) if (Node* n = marked(root, entries[i].mark)) apply(entries[i], *n, entries[i].start, assets);
    for (auto& e : entries) if (t >= e.start) if (Node* n = marked(root, e.mark)) apply(e, *n, t, assets);
}

} // namespace kip
