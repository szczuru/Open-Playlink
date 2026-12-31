#include "wire.hpp"

#include <algorithm>

namespace chimparty {

namespace {

// Their number in a message is the place in this list. b: a byte, s: a text, y: bytes, l: a list of texts.
struct Property { const char* name; char type; };
const Property kProperties[] = {
    {"ActionButtonDoAttract", 'b'}, {"ActionButtonInteractable", 'b'}, {"ActionButtonText", 's'}, {"AlivePlayerGUIDs", 'l'}, {"ControlStateJson", 's'},
    {"CurrentGameMechanic", 'b'}, {"DifficultyAvailable", 'b'}, {"EnabledGamesIds", 'y'}, {"GameSpecificParam", 'b'}, {"IsFullState", 'b'},
    {"IsInBongoTime", 'b'}, {"IsOwningCoconut", 'b'}, {"IsServerPaused", 'b'}, {"OrderedPlayersGuids", 'l'}, {"PlayerIndex", 'b'},
    {"SelectedGameId", 'b'}, {"ShouldShowTapText", 'b'}, {"UIState", 'b'}};
constexpr size_t kCount = sizeof kProperties / sizeof *kProperties;
const Value kNothing;

} // namespace

State::State() {
    for (const Property& p : kProperties) values_[p.name];
    values_["ActionButtonDoAttract"].number = values_["ActionButtonInteractable"].number = 1;
}

bool State::read(const Bytes& data, std::vector<std::string>* changed) {
    std::map<std::string, Value> got;
    Reader r(data);
    while (r.left()) {
        const size_t i = (size_t)r.u8();
        if (i >= kCount) return false;
        Value v;
        switch (kProperties[i].type) {
        case 'b': v.number = r.u8(); break;
        case 's': { const int there = r.u8(); if (there > 1) return false; if (there) v.text = r.string(); break; }
        case 'y': v.bytes = r.bytes(); break;
        default: for (int n = r.u16(); n > 0 && r.good(); --n) v.list.push_back(r.string());
        }
        if (!r.good()) return false;
        got[kProperties[i].name] = std::move(v);
    }
    for (auto& g : got) {
        if (changed) changed->push_back(g.first);
        values_[g.first] = std::move(g.second);
    }
    return true;
}

Bytes State::write(const std::vector<std::string>& names) const {
    Writer w;
    for (size_t i = 0; i < kCount; ++i) {
        if (std::find(names.begin(), names.end(), kProperties[i].name) == names.end()) continue;
        const Value& v = values_.at(kProperties[i].name);
        w.u8((int)i);
        switch (kProperties[i].type) {
        case 'b': w.u8(v.number); break;
        case 's': w.u8(1).string(v.text); break;
        case 'y': w.bytes(v.bytes); break;
        default: w.u16((int)v.list.size()); for (const std::string& s : v.list) w.string(s);
        }
    }
    return w.data;
}

int State::number(const char* n) const { const auto i = values_.find(n); return i == values_.end() ? 0 : i->second.number; }
const std::string& State::text(const char* n) const { const auto i = values_.find(n); return i == values_.end() ? kNothing.text : i->second.text; }
const Bytes& State::bytes(const char* n) const { const auto i = values_.find(n); return i == values_.end() ? kNothing.bytes : i->second.bytes; }
int State::screen() const { const int s = number("UIState"); return s > ControlScreen || s == 8 ? Empty : s; }

PlayerInfo readPlayer(Reader& r) {
    PlayerInfo p;
    p.guid = r.string(); p.avatar = (int32_t)r.packed(); p.photo = r.bytes(); p.again = r.u8() != 0; p.session = r.string(); p.language = r.string();
    return p;
}

void writePlayer(Writer& w, const PlayerInfo& p) { w.string(p.guid).packed((uint32_t)p.avatar).bytes(p.photo).u8(p.again).string(p.session).string(p.language); }

} // namespace chimparty
