#include "link.hpp"

#include <algorithm>

namespace frantics {

namespace { constexpr int kReady = 35; }

void Link::connect(uint32_t ip) {
    net_.close();
    ip_ = ip;
    old_ = false;
    events_.clear();
    stage_ = Waiting;
    since_ = now_;
}

void Link::disconnect() {
    if (stage_ == Off) return;
    net_.close();
    stage_ = Off;
    note("left");
}

void Link::end(Reason r, const std::string& why) {
    note("disconnected: " + why);
    net_.close();
    stage_ = Off;
    level_ = NoLevel;
    Event e(Event::Closed);
    e.number = r;
    events_.push_back(e);
}

const PlayerInfo* Link::player(const std::string& who) const {
    for (const PlayerInfo& p : players_) if (p.guid == who) return &p;
    return nullptr;
}

void Link::put(int channel, int type, const Bytes& data) {
    if (stage_ != Joined) return;
    for (Bytes& b : frame(type, data)) net_.send(channel, std::move(b));
}

void Link::send(int message, const Bytes& data) { if (level_ != NoLevel && message >= 0) put(0, typeOf(level_, message), data); }
void Link::send(Kind kind, const Bytes& data) { send(messageOf(level_, kind), data); }

void Link::gyro(float x, float y, bool upsideDown) {
    const int m = messageOf(level_, Kind::Gyro);
    if (m >= 0) put(1, typeOf(level_, m), Writer().half(x).half(y).u8(upsideDown).data);
}

void Link::tick(double now) {
    now_ = now;
    if (stage_ == Off) return;
    if (stage_ == Waiting) {                                // the app waits as long before it begins
        if (now - since_ < 1) return;
        for (Unframer& u : unframer_) u.clear();
        scenes_.clear();
        players_.clear();
        paused_ = background_ = false;
        level_ = NoLevel;
        stage_ = Trying;
        if (!net_.connect(ip_, old_ ? Unet::kFirst : Unet::kPatched)) return end(NotFound, "no socket");
    }
    net_.tick(now);
    Unet::Event e;
    while (stage_ != Off && net_.next(e)) {
        if (e.kind == Unet::Event::Connected) {
            note(std::string("connected") + (old_ ? " to the first version" : ""));
            stage_ = Joined;
            put(0, kReady, {});
            put(0, typeOf(Manager, Introduction), Writer().string(guid).string(kSku).packed(kBuild).data);
            events_.push_back(Event::Opened);
        } else if (e.kind == Unet::Event::Data) {
            std::vector<Unframer::Message> got;
            const bool good = unframer_[e.channel & 1].take(e.data, got);
            for (auto& m : got) if (stage_ != Off) take(m);
            if (!good) note("a damaged message");
        } else if (stage_ == Trying && e.error == Unet::Mismatch && !old_) {
            note("another version of the network settings");
            old_ = true;
            stage_ = Waiting;
            since_ = now;
        } else end(e.error == Unet::Mismatch ? OtherVersion : NotFound, "error " + std::to_string(e.error));
    }
}

bool Link::next(Event& e) {
    if (events_.empty()) return false;
    e = std::move(events_.front());
    events_.pop_front();
    return true;
}

void Link::take(const Unframer::Message& m) {
    const int level = (m.type - 100) / 100, message = m.type % 100;
    if (m.type < 100) { if (m.type != kReady) note("system message " + std::to_string(m.type)); return; }
    if (level == Manager) return manage(message, m.data);
    if (level != level_) { note(std::string("late message of ") + levelName(level)); return; }
    Reader r(m.data);
    if (message == Vibrate) {
        Event e(Event::Vibrate);
        for (int n = r.u16(); n > 0 && r.good(); --n) e.pattern.push_back((int)std::min<uint64_t>(r.packed(), 10000));
        e.number = r.i32();
        if (r.good()) events_.push_back(e);
        return;
    }
    const Kind kind = kindOf(level, message);
    if (kind == Kind::State) {
        Event e(Event::Changed);
        const int before = state_.whole("UIState");
        if (!state_.read(m.data, &e.names)) return note("a state that cannot be read, " + std::to_string(m.data.size()) + " bytes");
        if (state_.whole("UIState") != before) note("screen " + std::to_string(state_.whole("UIState")));
        events_.push_back(e);
        return;
    }
    Event e(Event::Own);
    e.number = message;
    e.data = m.data;
    events_.push_back(e);
}

void Link::manage(int message, const Bytes& data) {
    Reader r(data);
    if (message == PlayerData || message == PlayerData2) {
        const PlayerInfo p = readPlayer(r, message == PlayerData2);
        if (!r.good()) return note("a player that cannot be read");
        auto at = std::find_if(players_.begin(), players_.end(), [&](const PlayerInfo& q) { return q.guid == p.guid; });
        if (p.gone) { if (at != players_.end()) players_.erase(at); }
        else if (at == players_.end()) players_.push_back(p);
        else {
            Bytes photo = std::move(at->photo);
            *at = p;
            if (p.photo.empty() && !p.again) at->photo = std::move(photo);
        }
        note(std::string("player ") + (p.guid == guid ? "(own) " : "") + "avatar " + std::to_string(p.avatar) + " colour " + std::to_string(p.colour) + (p.gone ? " gone" : ""));
        events_.push_back(Event::Players);
    } else if (message == LoadScenes) {
        const std::vector<Scene> s = readScenes(r);
        if (r.good()) load(s); else note("scenes that cannot be read");
    } else if (message == Pause || message == Background) {
        (message == Pause ? paused_ : background_) = r.u8() != 0;
        events_.push_back(Event::Paused);
    }
}

void Link::load(const std::vector<Scene>& wanted) {
    const auto among = [](const std::vector<Scene>& list, const std::string& name) {
        return std::any_of(list.begin(), list.end(), [&](const Scene& s) { return s.name == name; });
    };
    scenes_.erase(std::remove_if(scenes_.begin(), scenes_.end(), [&](const Scene& s) { return !among(wanted, s.name); }), scenes_.end());
    for (const Scene& s : wanted) {
        if (!s.additive) scenes_.erase(std::remove_if(scenes_.begin(), scenes_.end(), [&](const Scene& o) { return o.name != s.name; }), scenes_.end());
        const bool fresh = !among(scenes_, s.name);
        if (fresh) scenes_.push_back(s);
        note("minigame " + s.name + (fresh ? "" : " again"));
        Writer w;                                           // after every single one, as the app does
        w.u16((int)scenes_.size());
        for (const Scene& o : scenes_) w.string(o.name);
        const int level = levelNamed(scenes_.back().name);
        if (fresh || level != level_) {
            level_ = level;
            state_ = State(level);
            Event e(Event::Level);
            e.number = level;
            events_.push_back(e);
        }
        put(0, typeOf(Manager, Loaded), w.data);
    }
}

} // namespace frantics
