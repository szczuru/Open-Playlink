#include "wire.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace frantics {

Writer& Writer::real(float v) { uint32_t b; std::memcpy(&b, &v, 4); return i32((int32_t)b); }

Writer& Writer::half(float v) {                             // Mathf.FloatToHalf rounds towards zero in the last place
    uint32_t b;
    std::memcpy(&b, &v, 4);
    const uint32_t sign = b >> 16 & 0x8000;
    const int power = (int)(b >> 23 & 0xFF) - 127 + 15;
    uint32_t part = b & 0x7FFFFF;
    if (power >= 31) return u16((int)(sign | 0x7C00));
    if (power <= 0) {
        if (power < -10) return u16((int)sign);
        part = (part | 0x800000) >> (1 - power);
        return u16((int)(sign | part >> 13));
    }
    return u16((int)(sign | (uint32_t)power << 10 | part >> 13));
}

Writer& Writer::packed(uint32_t v) {
    if (v <= 240) return u8((int)v);
    if (v <= 2287) return u8((int)((v - 240) / 256 + 241)).u8((int)((v - 240) % 256));
    if (v <= 67823) return u8(249).u8((int)((v - 2288) / 256)).u8((int)((v - 2288) % 256));
    if (v <= 0xFFFFFF) return u8(250).u8(v & 0xFF).u8(v >> 8 & 0xFF).u8(v >> 16);
    return u8(251).i32((int32_t)v);
}

Writer& Writer::string(const std::string& s) { u16((int)s.size()); data.insert(data.end(), s.begin(), s.end()); return *this; }
Writer& Writer::bytes(const Bytes& b) { u16((int)b.size()); data.insert(data.end(), b.begin(), b.end()); return *this; }

int Reader::u8() {
    if (p_ == end_) { good_ = false; return 0; }
    return *p_++;
}

float Reader::real() { const int32_t v = i32(); float f; std::memcpy(&f, &v, 4); return f; }

uint64_t Reader::packed() {
    const int a = u8();
    if (a < 241) return (uint64_t)a;
    if (a < 249) return (uint64_t)(240 + 256 * (a - 241) + u8());
    if (a == 249) { const int b = u8(); return (uint64_t)(2288 + 256 * b + u8()); }
    uint64_t v = 0;
    for (int i = 0; i < a - 247; ++i) v |= (uint64_t)u8() << 8 * i;
    return v;
}

std::string Reader::text(size_t n) {
    if (n > left()) { good_ = false; p_ = end_; return {}; }
    std::string s((const char*)p_, n);
    p_ += n;
    return s;
}

Bytes Reader::bytes() { const std::string s = text((size_t)u16()); return Bytes(s.begin(), s.end()); }

namespace {

const char* const kNames[LevelCount] = {"Cust", "Auction", "AuctionBC", "Kings", "Chair", "Heavy", "Hot", "Psycho", "Flap", "Jog", "Trappy", "Bouncy", "Walk", "Prison",
                                        "Secret", "Ice", "Chu", "Lock", "Rocket", "Bike", "Final", "Pass"};

const std::vector<Kind>& kinds(int level) {
    using K = Kind;
    static const std::vector<Kind> table[LevelCount] = {
        {K::Photo, K::Customize, K::Avatar, K::Select, K::Everybody, K::State, K::Gyro},
        {K::State, K::Bid}, {K::State, K::Bid},
        {K::State, K::Gyro, K::Launch, K::Down},
        {K::State, K::Notify, K::Launch, K::Map, K::Down},
        {K::State, K::Gyro, K::Down},
        {K::State, K::Gyro, K::Down, K::Up, K::Gift},
        {K::State, K::Warning, K::Gyro, K::Down},
        {K::State, K::Gyro, K::Down, K::Up},
        {K::State, K::Swipe},
        {K::State, K::TrapPosition, K::Swipe},
        {K::State, K::Gyro, K::Down},
        {K::State, K::HandOff, K::Gyro, K::LoadScene, K::Ready, K::Down},
        {K::State, K::Gyro, K::Down, K::Up},
        {K::State, K::Gyro, K::CallStarted, K::CallDone, K::AllDone, K::CallAccepted},
        {K::State, K::Gyro, K::Down},
        {K::State, K::Gyro, K::Down, K::Up},
        {K::State, K::Warning, K::Gyro, K::Down},
        {K::State, K::Gyro, K::Down, K::Up, K::Gift},
        {K::State, K::Gyro, K::Down, K::Up},
        {K::State, K::Gyro, K::Down, K::Bid},
        {K::State, K::Gyro, K::Down, K::Up},
    };
    static const std::vector<Kind> none;
    return level >= 0 && level < LevelCount ? table[level] : none;
}

struct Property { const char* name; char type; };           // b byte or truth, i whole, f real, s text, y bytes, l list of texts
const Property kShared[] = {
    {"ActionButtonDoAttract", 'b'}, {"ActionButtonInteractable", 'b'}, {"ActionLauncherInteractable", 'b'}, {"AlivePlayerGUIDs", 'l'}, {"AvatarSelectionValid", 'b'},
    {"ClaimedAvatars", 'y'}, {"CoinsCount", 'i'}, {"CrownsCount", 'i'}, {"GenericTimerCooldown", 'f'}, {"GenericTimerEnabled", 'b'}, {"GyroInputEnabled", 'b'},
    {"HasCustomized", 'b'}, {"IngamePlayerGUIDs", 'l'}, {"IsFullState", 'b'}, {"IsTutorial", 'b'}, {"MustPressReady", 'b'}, {"OrderedPlayersGuids", 'l'},
    {"PlayerDataPanelEnabled", 'b'}, {"PlayerIndex", 'b'}, {"PointEarnedInRound", 'b'}, {"SabotageCooldown", 'f'}, {"SabotagesDisabled", 'b'},
    {"SwipeEnabledDirections", 'b'}, {"UIState", 'b'}};

std::vector<Property> own(int level) {
    switch (level) {
    case Walk: return {{"EnabledGamesIds", 'y'}, {"SelectedGameId", 'b'}, {"OtherPlayerGuid", 's'}, {"TacticalGameKey", 's'}};
    case Trappy: return {{"FieldsSizeX", 'b'}, {"FieldsSizeY", 'b'}, {"TrapCount", 'i'}, {"TrapToPlace", 'b'}, {"PlayersPosition", 'y'}, {"BallonPosition", 'y'},
                         {"ObstaclesPosition", 'y'}, {"SpikesPosition", 'y'}};
    case Secret: return {{"TargetPlayerGuid", 's'}, {"MissionType", 'i'}, {"PlayImportantClientVOOnServer", 'b'}, {"NextGameName", 's'}};
    case Rocket: return {{"IsPlayersTurn", 'b'}, {"CurrentPartString", 's'}, {"CurrentPartPosition", 'b'}, {"CurrentRacePosition", 'b'}};
    case Psycho: return {{"ExplosiveDonutCount", 'i'}};
    case Hot: return {{"IsPlayersTurn", 'b'}, {"CurrentGiftPartString", 's'}, {"PartsOwnedString", 's'}, {"CurrentPartPosition", 'b'}, {"CurrentRacePosition", 'b'},
                      {"UseProgressButton", 'b'}, {"ProgressButtonDuration", 'f'}, {"DoRefreshProgressButton", 'b'}};
    case Final: return {{"Boosts", 'y'}, {"MoneyForBidding", 'i'}, {"Bid", 'i'}, {"SelectedStand", 'i'}, {"PlayFinalGame", 'b'}, {"PlayerType", 'b'}};
    case Cust: return {{"ShakingDisabled", 'b'}, {"ShowAcceptButton", 'b'}};
    case Chu: return {{"PullDuration", 'f'}, {"ShowBombIcon", 'b'}};
    case Chair: return {{"CurrentRound", 'i'}};
    case Bouncy: return {{"CountdownTime", 'i'}};
    case Auction: case AuctionBC: return {{"Boosts", 'y'}, {"MoneyForBidding", 'i'}, {"Bid", 'i'}, {"SelectedStand", 'i'}};
    default: return {};
    }
}

// The number of a property is its place among all, sorted by name; whether capitals count depends on the machine of the sender.
const std::vector<Property>& properties(int level, bool plain) {
    static std::vector<Property> table[LevelCount][2];
    std::vector<Property>& t = table[level][plain];
    if (t.empty()) {
        t = own(level);
        t.insert(t.end(), std::begin(kShared), std::end(kShared));
        std::sort(t.begin(), t.end(), [plain](const Property& a, const Property& b) {
            if (plain) return std::strcmp(a.name, b.name) < 0;
            for (const char *p = a.name, *q = b.name;; ++p, ++q) {
                const int x = *p >= 'A' && *p <= 'Z' ? *p + 32 : *p, y = *q >= 'A' && *q <= 'Z' ? *q + 32 : *q;
                if (x != y) return x < y;
                if (!x) return false;
            }
        });
    }
    return t;
}

} // namespace

const char* levelName(int level) { return level >= 0 && level < LevelCount ? kNames[level] : ""; }

int levelNamed(const std::string& name) {
    for (int i = 0; i < LevelCount; ++i) if (name == kNames[i]) return i;
    return NoLevel;
}

int messageOf(int level, Kind kind) {
    const std::vector<Kind>& k = kinds(level);
    const auto at = std::find(k.begin(), k.end(), kind);
    return at == k.end() ? -1 : FirstOwn + (int)(at - k.begin());
}

Kind kindOf(int level, int message) {
    const std::vector<Kind>& k = kinds(level);
    return message < FirstOwn || message - FirstOwn >= (int)k.size() ? Kind::None : k[(size_t)(message - FirstOwn)];
}

State::State(int level) : level_(level) {
    if (level < 0 || level >= LevelCount) return;
    for (const Property& p : properties(level, false)) values_[p.name];
    for (const char* n : {"ActionButtonDoAttract", "ActionButtonInteractable", "ActionLauncherInteractable", "GenericTimerEnabled", "GyroInputEnabled", "PlayerDataPanelEnabled",
                          "GenericTimerCooldown"}) values_[n].number = 1;
    values_["UIState"].number = LookAtTv;
    values_["SwipeEnabledDirections"].number = 15;
}

bool State::read(const Bytes& data, bool plain, std::map<std::string, Value>& out) const {
    const std::vector<Property>& table = properties(level_, plain);
    Reader r(data);
    while (r.left()) {
        const size_t i = (size_t)r.u8();
        if (i >= table.size()) return false;
        Value& v = out[table[i].name];
        v = Value();
        switch (table[i].type) {
        case 'b': v.number = r.u8(); break;
        case 'i': v.number = r.i32(); break;
        case 'f': v.number = r.real(); if (!std::isfinite(v.number)) return false; break;
        case 's': { const int there = r.u8(); if (there > 1) return false; if (there) v.text = r.string(); break; }
        case 'y': v.bytes = r.bytes(); break;
        default: for (int n = r.u16(); n > 0 && r.good(); --n) v.list.push_back(r.string());
        }
        if (!r.good()) return false;
    }
    return true;
}

bool State::read(const Bytes& data, std::vector<std::string>* changed) {
    if (level_ < 0 || level_ >= LevelCount) return false;
    std::map<std::string, Value> got;
    if (!read(data, false, got)) {
        got.clear();
        if (!read(data, true, got)) return false;
    }
    for (auto& [name, value] : got) {
        values_[name] = std::move(value);
        if (changed) changed->push_back(name);
    }
    return true;
}

Bytes State::write(const std::vector<std::string>& names) const {
    Writer w;
    const std::vector<Property>& table = properties(level_, false);
    for (size_t i = 0; i < table.size(); ++i) {
        if (std::find(names.begin(), names.end(), table[i].name) == names.end()) continue;
        const Value& v = values_.at(table[i].name);
        w.u8((int)i);
        switch (table[i].type) {
        case 'b': w.u8((int)v.number); break;
        case 'i': w.i32((int32_t)v.number); break;
        case 'f': w.real((float)v.number); break;
        case 's': w.u8(1).string(v.text); break;
        case 'y': w.bytes(v.bytes); break;
        default: w.u16((int)v.list.size()); for (const std::string& s : v.list) w.string(s);
        }
    }
    return w.data;
}

namespace { const Value kNothing; }
double State::number(const char* n) const { const auto i = values_.find(n); return i == values_.end() ? 0 : i->second.number; }
const std::string& State::text(const char* n) const { const auto i = values_.find(n); return i == values_.end() ? kNothing.text : i->second.text; }
const Bytes& State::bytes(const char* n) const { const auto i = values_.find(n); return i == values_.end() ? kNothing.bytes : i->second.bytes; }
const std::vector<std::string>& State::list(const char* n) const { const auto i = values_.find(n); return i == values_.end() ? kNothing.list : i->second.list; }

namespace { constexpr int kPiece = 17; constexpr size_t kMost = 1400, kPieceSize = kMost - 32, kTooMuch = 4u << 20; }

std::vector<Bytes> frame(int type, const Bytes& contents) {
    Writer w;
    w.u16((int)std::min<size_t>(contents.size(), 0xFFFF)).u16(type);
    w.data.insert(w.data.end(), contents.begin(), contents.end());
    if (w.data.size() <= kMost) return {w.data};
    std::vector<Bytes> out;
    for (size_t at = 0; at < w.data.size(); at += kPieceSize) {
        const Bytes part(w.data.begin() + (ptrdiff_t)at, w.data.begin() + (ptrdiff_t)std::min(w.data.size(), at + kPieceSize));
        Writer p;
        p.u16((int)part.size() + 3).u16(kPiece).u8(0).bytes(part);
        out.push_back(p.data);
    }
    out.push_back(Writer().u16(1).u16(kPiece).u8(1).data);
    return out;
}

bool Unframer::take(const Bytes& packet, std::vector<Message>& out) {
    Reader r(packet);
    while (r.left()) {
        const int size = r.u16(), type = r.u16();
        if (!r.good() || (size_t)size > r.left()) return false;
        const uint8_t* at = packet.data() + (packet.size() - r.left());
        Bytes data(at, at + size);
        for (int i = 0; i < size; ++i) r.u8();
        if (type != kPiece) { out.push_back({type, std::move(data)}); continue; }
        Reader p(data);
        if (p.u8() == 0) {
            const Bytes part = p.bytes();
            if (!p.good() || pieces_.size() + part.size() > kTooMuch) return false;
            pieces_.insert(pieces_.end(), part.begin(), part.end());
            continue;
        }
        if (pieces_.size() < 4) return false;               // its size is cut to 16 bits, so everything after the type counts
        out.push_back({pieces_[2] | pieces_[3] << 8, Bytes(pieces_.begin() + 4, pieces_.end())});
        pieces_.clear();
    }
    return true;
}

PlayerInfo readPlayer(Reader& r, bool second) {
    PlayerInfo p;
    const auto whole = [&] { return second ? r.i32() : (int32_t)r.packed(); };
    p.guid = r.string(); p.avatar = whole(); p.colour = whole(); p.photo = r.bytes(); p.gone = r.u8(); p.again = r.u8();
    p.name = r.string(); p.sku = r.string(); p.build = whole(); p.session = r.string(); p.computer = r.u8();
    if (second) p.game = r.string();
    return p;
}

void writePlayer(Writer& w, const PlayerInfo& p, bool second) {
    const auto whole = [&](int v) { if (second) w.i32(v); else w.packed((uint32_t)v); };
    w.string(p.guid); whole(p.avatar); whole(p.colour); w.bytes(p.photo).u8(p.gone).u8(p.again).string(p.name).string(p.sku); whole(p.build);
    w.string(p.session).u8(p.computer);
    if (second) w.string(p.game);
}

std::vector<Scene> readScenes(Reader& r) {
    std::vector<Scene> out;
    for (int n = r.u16(); n > 0 && r.good(); --n) {
        Scene s;
        s.name = r.string(); s.additive = r.u8(); s.loading = r.u8(); s.started = r.u8();
        out.push_back(s);
    }
    return out;
}

} // namespace frantics
