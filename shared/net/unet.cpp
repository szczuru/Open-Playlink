#include "unet.hpp"

#include <algorithm>
#include <cstring>

namespace playlink {

static constexpr size_t kHeader = 12;
static uint16_t two(const uint8_t* p) { return (uint16_t)(p[0] << 8 | p[1]); }
static uint32_t four(const uint8_t* p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static void put4(Bytes& b, uint32_t v) { for (int i = 24; i >= 0; i -= 8) b.push_back((uint8_t)(v >> i)); }
static uint32_t milliseconds(double t) { return (uint32_t)(int64_t)(t * 1000); }

static void putLength(Bytes& b, size_t n) {
    if (n >= 0x80) b.push_back((uint8_t)(0x80 | n >> 8));
    b.push_back((uint8_t)n);
}
static bool getLength(const uint8_t*& p, const uint8_t* end, size_t& n) {
    if (p >= end) return false;
    n = *p++;
    if (n & 0x80) { if (p >= end) return false; n = (n & 0x7F) << 8 | *p++; }
    return n <= (size_t)(end - p);
}

void Unet::reset() {
    queue_.clear(); loose_.clear(); flying_.clear(); early_.clear(); pieces_.clear(); packets_.assign(512, false);
    nextId_ = 1; sendEnd_ = takeEnd_ = 32; sendBits_ = takeBits_ = 0;
    orderNumber_ = stateNumber_ = 0; wantedNumber_ = 1;
    anyPacket_ = anyState_ = false;
    acksLeft_ = 0; attempts_ = 0; theirs_ = theirSession_ = 0; theirTime_ = 0; theirTimeAt_ = 0; trip_ = 0.1;
    uint16_t r[2] = {1, 1};
    if (random) random(r, sizeof r);
    packet_ = r[0]; session_ = r[1];
}

bool Unet::connect(uint32_t ip, const Settings& s) {
    close();
    if (!udp_.open(0)) return false;
    reset();
    events_.clear();
    ip_ = ip; settings_ = s;
    state_ = Connecting;
    tried_ = -1;
    return true;
}

bool Unet::listen(const Settings& s) {
    close();
    if (!udp_.open(s.port)) return false;
    reset();
    settings_ = s;
    state_ = Listening;
    return true;
}

void Unet::system(uint8_t type) {
    out_.clear();
    push(0); out_.push_back(type); push(packet_++); push(session_); push(own_); push(theirs_);
}

void Unet::flush() {
    if (!out_.empty()) udp_.sendTo(ip_, settings_.port, out_.data(), (int)out_.size());
    out_.clear();
}

void Unet::close() {
    if (state_ == Open) {
        system(3); put4(out_, 0); out_.push_back(0);
        flush();
    }
    if (state_ != Closed) udp_.close();
    state_ = Closed;
}

void Unet::end(Error e) {
    if (state_ == Closed) return;
    udp_.close();
    state_ = Closed;
    events_.push_back({Event::Disconnected, 0, {}, e});
}

bool Unet::next(Event& e) {
    if (events_.empty()) return false;
    e = std::move(events_.front());
    events_.pop_front();
    return true;
}

bool Unet::send(int channel, Bytes data) {
    if (state_ != Open || data.empty() || data.size() > settings_.largest()) return false;
    if (channel) { if (settings_.states && !settings_.sequenced) loose_.clear(); loose_.push_back(std::move(data)); }
    else queue_.push_back(std::move(data));
    return true;
}

double Unet::resend() const { return std::min(kResend, trip_ * 1.14 + 0.033 * 1.5 + 0.002); }

void Unet::header() {
    out_.clear();
    push(theirs_); push(packet_++); push(session_); push(takeEnd_); put4(out_, takeBits_);
}

void Unet::ping(double now) {
    system(4);
    put4(out_, milliseconds(now)); put4(out_, theirTime_); put4(out_, theirTime_ ? milliseconds(now - theirTimeAt_) : 0);
    out_.push_back(0); out_.push_back(0);                   // packets dropped and lost, in percent
    out_.push_back((uint8_t)theirSession_); out_.push_back((uint8_t)(theirSession_ >> 8));
    flush();
    pinged_ = now;
}

void Unet::tick(double now) {
    now_ = now;
    if (state_ == Closed) return;
    uint8_t buffer[2048];
    uint32_t ip;
    for (int n, i = 0; i < 256 && state_ != Closed && (n = udp_.receive(buffer, sizeof buffer, ip)) > 0; ++i) take(buffer, (size_t)n, ip);

    if (state_ == Connecting) {
        if (tried_ >= 0 && now - tried_ < settings_.connectTimeout) return;
        if (attempts_++ >= settings_.attempts) { end(Timeout); return; }
        tried_ = now;
        const uint16_t keep = packet_;
        system(1); put4(out_, 0); put4(out_, settings_.check);
        packet_ = (uint16_t)(keep + 1);
        flush();
        return;
    }
    if (state_ != Open) return;
    if (now - heard_ > settings_.disconnectTimeout) { end(Timeout); return; }
    if (now - pinged_ >= pingEvery_) { ping(now); pingEvery_ = settings_.ping; }
    if (now - flushed_ < kSendDelay) return;
    flushed_ = now;

    // Messages that are due again first, then new ones while the other side can still acknowledge them.
    const double due = resend();
    bool any = false;
    auto room = [&](size_t n) {
        if (any && out_.size() + n > settings_.packet - 28) { flush(); any = false; }
        if (!any) { header(); any = true; }
    };
    for (auto& f : flying_) {
        if (now - f.sent < due) continue;
        room(f.body.size());
        out_.insert(out_.end(), f.body.begin(), f.body.end());
        f.sent = now;
    }
    std::vector<Bytes> inners;
    while (!queue_.empty()) {
        const size_t whole = queue_[0].size(), piece = settings_.fragment ? settings_.fragment : whole, pieces = (whole + piece - 1) / piece;
        const uint16_t room32 = (uint16_t)(sendEnd_ - nextId_);
        if (room32 >= 32 || (size_t)room32 + 1 < pieces) break;
        // Several small ones share a number.
        size_t count = 1, size = whole + 2;
        while (count < queue_.size() && count < 10 && whole <= 100 && queue_[count].size() <= 100 && size + queue_[count].size() + 2 < std::min<size_t>(1300, settings_.packet - 60))
            size += queue_[count++].size() + 2;
        const uint8_t number = ++orderNumber_;
        inners.assign(1, {});
        if (count > 1) {
            Bytes all{number};
            for (size_t i = 0; i < count; ++i) { putLength(all, queue_[i].size()); all.insert(all.end(), queue_[i].begin(), queue_[i].end()); }
            inners[0] = {0xFE, 0};
            putLength(inners[0], all.size());
            inners[0].insert(inners[0].end(), all.begin(), all.end());
        } else {
            inners.assign(pieces, {});
            for (size_t i = 0; i < pieces; ++i) {
                const auto from = queue_[0].begin() + (ptrdiff_t)(i * piece), to = queue_[0].begin() + (ptrdiff_t)std::min(whole, (i + 1) * piece);
                Bytes& b = inners[i];
                b.push_back(0);
                putLength(b, (size_t)(to - from) + (settings_.fragment ? 3 : 1));
                b.push_back(number);
                if (settings_.fragment) { b.push_back((uint8_t)i); b.push_back((uint8_t)pieces); }
                b.insert(b.end(), from, to);
            }
        }
        queue_.erase(queue_.begin(), queue_.begin() + (ptrdiff_t)count);
        for (const Bytes& inner : inners) {
            Flying f{nextId_++, {0xFF}, now};
            putLength(f.body, inner.size() + 2);
            f.body.push_back((uint8_t)(f.id >> 8)); f.body.push_back((uint8_t)f.id);
            f.body.insert(f.body.end(), inner.begin(), inner.end());
            room(f.body.size());
            out_.insert(out_.end(), f.body.begin(), f.body.end());
            flying_.push_back(std::move(f));
        }
    }
    for (; !loose_.empty(); loose_.pop_front()) {
        const Bytes& b = loose_.front();
        room(b.size() + 4);
        out_.push_back(1);
        putLength(out_, b.size() + settings_.numbered());
        if (settings_.numbered()) out_.push_back(++stateNumber_);
        out_.insert(out_.end(), b.begin(), b.end());
    }
    if (!any && acksLeft_ && now >= ackAt_) { header(); any = true; }
    if (any) {
        if (acksLeft_) { --acksLeft_; ackAt_ = now + settings_.ackDelay; }
        flush();
    }
}

// --- receiving --------------------------------------------------------------

void Unet::take(const uint8_t* p, size_t n, uint32_t ip) {
    if (n < kHeader || (ip != ip_ && state_ != Listening)) return;
    if (two(p) == 0) { systemPacket(p, n, ip); return; }
    if (state_ != Open || two(p) != own_ || two(p + 4) != theirSession_) return;
    // Each packet once.
    const uint16_t number = two(p + 2);
    const int16_t ahead = (int16_t)(number - lastPacket_);
    if (!anyPacket_) { anyPacket_ = true; lastPacket_ = number; packets_.assign(512, false); }
    else if (ahead > 0) {
        for (int i = 1; i <= std::min<int>(ahead, 512); ++i) packets_[(uint16_t)(lastPacket_ + i) % 512] = false;
        lastPacket_ = number;
    } else if (ahead <= -512 || packets_[number % 512]) return;
    packets_[number % 512] = true;
    heard_ = now_;
    acknowledged(two(p + 6), four(p + 8));
    messages(p + kHeader, n - kHeader);
}

void Unet::systemPacket(const uint8_t* p, size_t n, uint32_t ip) {
    const uint8_t type = p[2];
    if (type == 1 && state_ == Listening && n >= 19) {
        ip_ = ip; theirSession_ = two(p + 5); theirs_ = two(p + 7);
        if (four(p + 15) != settings_.check) { system(3); put4(out_, 0x01000300); out_.push_back(10); flush(); theirs_ = 0; return; }
        heard_ = now_;
        state_ = Open;                                      // the game waits for a ping; a test does not mind
        pingEvery_ = kReducedPing;
        ping(now_);
        events_.push_back({Event::Connected, 0, {}, None});
        return;
    }
    if (state_ != Connecting && state_ != Open) return;
    if (two(p + 9) != own_) return;
    if (state_ == Open && two(p + 5) != theirSession_) return;
    if (type == 3 && n >= 16) {
        end(p[15] == 10 || p[15] == 9 ? Mismatch : p[15] == 4 ? Refused : None);
        return;
    }
    if (type != 4 || n < 27) return;
    heard_ = now_;
    theirTime_ = four(p + 11); theirTimeAt_ = now_;
    if (const uint32_t mine = four(p + 15)) {
        const double t = (double)(int32_t)(milliseconds(now_) - mine - four(p + 19)) / 1000;
        if (t >= 0 && t < 10) trip_ = trip_ * 0.7 + t * 0.3;
    }
    if (state_ == Connecting) {
        theirs_ = two(p + 7); theirSession_ = two(p + 5);
        state_ = Open;
        ping(now_);
        pingEvery_ = kReducedPing;
        events_.push_back({Event::Connected, 0, {}, None});
    }
}

void Unet::acknowledged(uint16_t end, uint32_t bits) {
    const int behind = (int16_t)(sendEnd_ - end);
    if (behind < 0 || behind >= 32) return;
    sendBits_ |= bits << behind;
    flying_.erase(std::remove_if(flying_.begin(), flying_.end(), [&](const Flying& f) {
        const uint16_t back = (uint16_t)(sendEnd_ - f.id);
        return back < 32 && sendBits_ >> back & 1;
    }), flying_.end());
    while (sendBits_ >> 24 == 0xFF) { sendBits_ <<= 8; sendEnd_ = (uint16_t)(sendEnd_ + 8); }
}

bool Unet::fresh(uint16_t id) {
    acksLeft_ = 3;
    if (ackAt_ < now_) ackAt_ = now_ + settings_.ackDelay;
    while ((int16_t)(id - takeEnd_) > 0) { takeBits_ <<= 8; takeEnd_ = (uint16_t)(takeEnd_ + 8); }
    const uint16_t back = (uint16_t)(takeEnd_ - id);
    if (back >= 32 || takeBits_ >> back & 1) return false;
    takeBits_ |= 1u << back;
    return true;
}

void Unet::messages(const uint8_t* p, size_t n) {
    const uint8_t* end = p + n;
    while (p < end) {
        const uint8_t channel = *p++;
        size_t size;
        if (channel == 0xFE) {
            if (p >= end || *p > settings_.sequenced) return;
            const bool state1 = *p++ == 1;
            if (!getLength(p, end, size) || !size) return;
            const uint8_t *q = p + 1, *stop = p + size;
            std::vector<Bytes> parts;
            for (size_t k; q < stop && getLength(q, stop, k); q += k) parts.emplace_back(q, q + k);
            if (state1) state(*p, parts);
            else ordered(*p, std::move(parts));
        } else {
            if (!getLength(p, end, size)) return;
            if (channel == 0xFF) { if (size > 2 && fresh(two(p))) messages(p + 2, size - 2); }
            else message(channel, p, size);
        }
        p += size;
    }
}

void Unet::message(int channel, const uint8_t* p, size_t n) {
    if (!n) return;
    if (channel == 0 && settings_.fragment) piece(p, n);
    else if (channel == 0) ordered(*p, {Bytes(p + 1, p + n)});
    else if (channel == 1 && !settings_.numbered()) deliver(1, Bytes(p, p + n));
    else if (channel == 1) state(*p, {Bytes(p + 1, p + n)});
}

void Unet::state(uint8_t number, const std::vector<Bytes>& parts) {
    if (anyState_ && (int8_t)(number - seenState_) <= 0) return;
    anyState_ = true; seenState_ = number;
    for (auto& b : parts) deliver(1, b);
}

void Unet::piece(const uint8_t* p, size_t n) {              // order, which piece, how many, contents
    if (n < 4 || p[1] >= p[2]) return;
    auto& all = pieces_[p[0]];
    all.resize(p[2]);
    all[p[1]].assign(p + 3, p + n);
    Bytes whole;
    for (auto& b : all) { if (b.empty()) return; whole.insert(whole.end(), b.begin(), b.end()); }
    pieces_.erase(p[0]);
    ordered(p[0], {std::move(whole)});
}

void Unet::ordered(uint8_t number, std::vector<Bytes> parts) {
    early_[number] = std::move(parts);
    for (auto it = early_.find(wantedNumber_); it != early_.end(); it = early_.find(++wantedNumber_)) {
        for (auto& b : it->second) deliver(0, std::move(b));
        early_.erase(it);
    }
}

} // namespace playlink
