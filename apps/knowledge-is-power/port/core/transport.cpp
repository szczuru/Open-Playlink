#include "transport.hpp"

#include <algorithm>
#include <cstring>

namespace kip {
using namespace wire;

static constexpr int kMaxIncoming = 16, kRememberCompleted = 10, kPartsPerWindow = 65536 / kMaxDatagram;

void Transport::connect(uint32_t ip, const std::string& uid, uint8_t userData) {
    ip_ = ip;
    uid_ = uid;
    userData_ = userData;
    offset_ = 0;
    queue_.clear();
    resetLink();
    heartbeat_ = closing_ = false;
    if (!in_.open(kClientPort) || !out_.open(0)) {
        close(ConnectionStatus::Failed);
        if (onConnectFailed) onConnectFailed();
        return;
    }
    status_ = ConnectionStatus::Trying;
    begin_ = true;
}

void Transport::resetLink() {
    state_ = Idle;
    current_.clear();
    pieces_.clear();
    sendFrom_ = 0;
    cooldown_ = 0;
    ackTimeout_.value = 0.5f;
    sendCooldown_.value = 0.1f;
    incoming_.clear();
    completed_.clear();
    acks_.clear();
    big_ = {0, 0};
    bigData_.clear();
    resetLife();
}

void Transport::flushAcks() {
    for (auto& a : acks_) {
        Bytes b = makeAck(a.second);
        out_.sendTo(ip_, serverPort(), b.data(), (int)b.size());
    }
    acks_.clear();
}

void Transport::setPortOffset(int offset) {
    if (!heartbeat_) lastHeartbeat_ = now_;
    heartbeat_ = true;
    if (offset == offset_) return;      // the first player stays on the base ports: nothing to reset
    flushAcks();    // the message that carried the new offset must be acknowledged on the old port
    offset_ = offset;
    // Only the receiving side starts over. Whatever is being sent continues on the new port.
    incoming_.clear();
    completed_.clear();
    big_ = {0, 0};
    bigData_.clear();
    for (auto& p : pieces_) if (!p.acked) p.sent = false;
    if (state_ == Waiting) state_ = Sending;
    resetLife();
    bool ok = in_.open(kClientPort + offset);
    if (log) log("port offset " + std::to_string(offset) + (ok ? "" : ": bind failed"));
}

void Transport::close(ConnectionStatus s) {
    status_ = s;
    heartbeat_ = closing_ = false;
    queue_.clear();
    resetLink();
    in_.close();
    out_.close();
}

void Transport::disconnect(float flushSeconds) {
    if (status_ == ConnectionStatus::Connected && flushSeconds > 0 && !idle()) {
        closing_ = true;
        flushUntil_ = now_ + flushSeconds;
        return;
    }
    close(ConnectionStatus::NotTrying);
}

void Transport::send(int id, Bytes data) {
    if (status_ != ConnectionStatus::Connected || closing_) return;
    if (data.empty() || data.size() >= (size_t)kBigThreshold) return;   // nothing we send is that large
    queue_.push_back({id, std::move(data)});
}

void Transport::sendJson(const std::string& s) { send(kJsonTransferId, Bytes(s.begin(), s.end())); }

void Transport::tick(double now) {
    float dt = haveNow_ ? (float)std::max(0.0, now - now_) : 0;
    now_ = now;
    haveNow_ = true;
    if (status_ != ConnectionStatus::Trying && status_ != ConnectionStatus::Connected) { resetLife(); return; }

    if (begin_) {
        begin_ = false;
        started_ = now;
        lastJoin_ = now - kJoinInterval;
    }

    uint8_t buf[2048];
    uint32_t from = 0;
    for (int budget = 512; budget > 0; --budget) {
        int n = in_.receive(buf, sizeof buf, from);
        if (n <= 0) break;
        if (from == ip_) handleDatagram(buf, n, now);
        if (status_ != ConnectionStatus::Trying && status_ != ConnectionStatus::Connected) return;
    }

    if (status_ == ConnectionStatus::Trying) {
        if (now - started_ >= kConnectTimeout) {
            close(ConnectionStatus::Failed);
            if (onConnectFailed) onConnectFailed();
            return;
        }
        if (now - lastJoin_ >= kJoinInterval) {
            lastJoin_ = now;
            Bytes b = makeJoin(userData_, uid_);
            out_.sendTo(ip_, serverPort(), b.data(), (int)b.size());
        }
        return;
    }

    bool acked = !acks_.empty();
    flushAcks();
    if (heartbeat_ && !acked && now - lastHeartbeat_ >= kHeartbeatInterval) {
        lastHeartbeat_ = now;
        Ack beat;
        beat.transferId = kHeartbeatId;
        Bytes b = makeAck(beat);
        out_.sendTo(ip_, serverPort(), b.data(), (int)b.size());
    }

    tickSender(now, dt);
    if (closing_) {
        if (idle() || now >= flushUntil_) close(ConnectionStatus::NotTrying);
        return;
    }
    tickHealth(dt);
}

void Transport::tickHealth(float dt) {
    life_ -= dt;
    indicator_ = life_ < kBadThreshold && life_ < indicator_ ? life_ : 0.999f * indicator_ + 0.001f * life_;
    good_ = indicator_ > kBadThreshold;
    if (life_ <= 0) {
        close(ConnectionStatus::Failed);
        if (onLost) onLost();
    }
}

void Transport::handleDatagram(const uint8_t* p, int n, double now) {
    uint8_t user;
    int reason;
    Part part;
    Ack ack;
    if (status_ == ConnectionStatus::Trying) {
        if (parseJoinResponse(p, n, user) && user == userData_) {
            status_ = ConnectionStatus::Connected;
            if (log) log("connected");
            resetLife();
            if (onConnected) onConnected();
        } else if (parseJoinRefusal(p, n, reason)) {
            close(ConnectionStatus::Failed);
            if (onRefused) onRefused(reason);
        }
        return;
    }
    if (parsePart(p, n, part)) { resetLife(); handlePart(part, now); }
    else if (parseAck(p, n, ack)) { resetLife(); if (ack.transferId != kHeartbeatId) handleAck(ack); }
}

void Transport::handlePart(const Part& part, double now) {
    if (closing_) return;
    if (std::find(completed_.begin(), completed_.end(), part.transferId) != completed_.end()) {
        Ack done;
        done.transferId = part.transferId;
        acks_[part.transferId] = done;
        return;
    }
    auto it = std::find_if(incoming_.begin(), incoming_.end(), [&](const Incoming& i) { return i.id == part.transferId; });
    if (it == incoming_.end()) {
        if ((int)incoming_.size() >= kMaxIncoming)
            incoming_.erase(std::min_element(incoming_.begin(), incoming_.end(),
                [](const Incoming& a, const Incoming& b) { return a.last < b.last; }));
        incoming_.push_back({part.transferId, part.numParts, 0, 0, {}, std::vector<bool>(part.numParts), now});
        it = incoming_.end() - 1;
    }
    Incoming& in = *it;
    if (in.numParts != part.numParts) return;
    in.last = now;
    if (!in.got[part.index]) {
        in.got[part.index] = true;
        ++in.have;
        size_t end = part.offset + part.size;
        if (in.data.size() < end) in.data.resize(end);
        memcpy(&in.data[part.offset], part.data, part.size);
        if (part.index == part.numParts - 1) in.size = (int)end;
    }
    // The original ANDs mask words 2 and 3 with word 0. We report the correct words instead:
    // it only differs for transfers of more than 128 parts and avoids losing them.
    Ack ack;
    ack.transferId = part.transferId;
    for (int i = 0; i < in.numParts; ++i) if (!in.got[i]) ack.missing[i >> 6] |= 1ull << (i & 63);
    acks_[part.transferId] = ack;

    if (in.have == in.numParts) {
        Bytes data = std::move(in.data);
        data.resize(in.size);
        completed_.push_back(in.id);
        if (completed_.size() > (size_t)kRememberCompleted) completed_.pop_front();
        incoming_.erase(it);
        deliver(std::move(data));
    }
}

void Transport::deliver(Bytes&& b) {
    std::vector<Transfer> ts;
    if (!parseTransfers(b, ts)) {
        if (log) log("! unreadable transfer, " + std::to_string(b.size()) + " B");
        return;
    }
    for (auto& t : ts) {
        // Large transfers arrive as envelopes numbered -1, -2, ... ; the first starts with a header.
        BigHeader head;
        Bytes rest;
        if (t.id == -1 && parseBigHeader(t.data, head, rest)) {
            big_ = head;
            bigData_ = std::move(rest);
            bigNext_ = -2;
        } else if (big_.size > 0 && t.id == bigNext_) {
            bigData_.insert(bigData_.end(), t.data.begin(), t.data.end());
            --bigNext_;
        } else {
            if (onTransfer) onTransfer(std::move(t));
            if (status_ != ConnectionStatus::Connected) return;
            continue;
        }
        if ((int)bigData_.size() >= big_.size) {
            bigData_.resize(big_.size);
            Transfer whole{big_.transferId, std::move(bigData_)};
            big_ = {0, 0};
            bigData_.clear();
            if (onTransfer) onTransfer(std::move(whole));
            if (status_ != ConnectionStatus::Connected) return;
        }
    }
}

void Transport::handleAck(const Ack& ack) {
    if (state_ == Idle || ack.transferId != partId_) return;
    for (size_t i = 0; i < pieces_.size(); ++i) {
        bool acked = !ack.isMissing((int)i);
        if (acked && !pieces_[i].acked) { ackTimeout_.success(); sendCooldown_.success(); }
        pieces_[i].acked = acked;
    }
    if (ack.complete()) state_ = Idle;
}

void Transport::tickSender(double now, float dt) {
    if (state_ == Idle && !queue_.empty()) {
        // The original may batch small messages. One envelope per message is equally valid and simpler.
        current_ = makeEnvelope(queue_.front());
        queue_.pop_front();
        pieces_.clear();
        for (int o = 0; o < (int)current_.size(); o += kMaxPayload)
            pieces_.push_back({o, std::min(kMaxPayload, (int)current_.size() - o), false, false});
        partId_ = partId_ == 0x7fffffff ? 1 : partId_ + 1;
        sendFrom_ = 0;
        cooldown_ = 0;
        state_ = Sending;
    }
    if (state_ == Sending) {
        if (cooldown_ > 0) cooldown_ -= dt;
        if (cooldown_ <= 0) {
            sentAt_ = now;
            bool all = true;
            int n = (int)pieces_.size();
            for (int k = 0; k < n; ++k) {
                int i = (k + sendFrom_) % n;
                Piece& p = pieces_[i];
                if (p.sent) continue;
                Bytes b = makePart(partId_, n, i, p.offset, &current_[p.offset], p.size);
                if (out_.sendTo(ip_, serverPort(), b.data(), (int)b.size())) {
                    p.sent = true;
                    cooldown_ = sendCooldown_.value;
                } else all = false;
            }
            if (all) state_ = Waiting;
            sendFrom_ = (sendFrom_ + kPartsPerWindow) % n;
        }
    } else if (state_ == Waiting && now - sentAt_ > ackTimeout_.value) {
        for (auto& p : pieces_) if (!p.acked) { ackTimeout_.failure(); sendCooldown_.failure(); p.sent = false; }
        state_ = Sending;
    }
}

} // namespace kip
