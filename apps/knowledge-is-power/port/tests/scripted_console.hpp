// A scripted console on an in-memory network that can lose packets.
#pragma once
#include "../core/client.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace kip;

static int failures = 0, checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); } } while (0)

struct Net {
    struct Packet { int port; wire::Bytes data; };
    std::deque<Packet> toServer, toClient;
    int loss = 0;       // percent
    unsigned seed = 1;
    uint32_t ip = 1;    // of the console
    bool dropped() { seed = seed * 1103515245 + 12345; return (int)((seed >> 16) % 100) < loss; }
};
struct Port : IUdp {
    Net& net;
    int port = -1;
    explicit Port(Net& n) : net(n) {}
    bool open(int p) override { port = p; return true; }
    void close() override { port = -1; }
    bool sendTo(uint32_t, int p, const uint8_t* d, int n) override {
        if (!net.dropped()) net.toServer.push_back({p, wire::Bytes(d, d + n)});
        return true;
    }
    int receive(uint8_t* b, int cap, uint32_t& ip) override {
        while (!net.toClient.empty()) {
            auto p = net.toClient.front();
            net.toClient.pop_front();
            if (p.port != port || (int)p.data.size() > cap) continue;
            memcpy(b, p.data.data(), p.data.size());
            ip = net.ip;
            return (int)p.data.size();
        }
        return 0;
    }
};

// Console side, written directly against the packet formats.
struct Server {
    Net& net;
    std::string uid = {};
    int offset = 0, nextPart = 0;
    bool answerJoin = true, silent = false;
    int heartbeats = 0;
    std::map<int, std::map<int, wire::Bytes>> partial = {};
    std::set<int> done = {};
    struct Out { int id; std::vector<wire::Bytes> parts; std::set<int> acked; double sent; };
    std::deque<Out> out = {};
    std::vector<Json> got = {};

    void send(const std::string& type, Json m) {
        m.set("TypeString", type);
        std::string s = m.dump();
        sendTransfer({wire::kJsonTransferId, wire::Bytes(s.begin(), s.end())});
    }
    void sendTransfer(const wire::Transfer& t) { sendRaw(wire::makeEnvelope(t)); }
    void sendRaw(const wire::Bytes& b) {
        Out o{++nextPart, {}, {}, -10};
        int n = ((int)b.size() + wire::kMaxPayload - 1) / wire::kMaxPayload;
        for (int i = 0; i < n; ++i) {
            int at = i * wire::kMaxPayload;
            o.parts.push_back(wire::makePart(o.id, n, i, at, &b[at], std::min(wire::kMaxPayload, (int)b.size() - at)));
        }
        out.push_back(o);
    }
    void emit(const wire::Bytes& b) { if (!net.dropped()) net.toClient.push_back({wire::kClientPort + offset, b}); }
    void tick(double now) {
        while (!net.toServer.empty()) {
            auto p = net.toServer.front();
            net.toServer.pop_front();
            if (silent) continue;
            const uint8_t* d = p.data.data();
            int n = (int)p.data.size();
            static const uint8_t join[7] = {0x0c, 0x89, 0xe8, 0x84, 0x61, 0x03, 0xf4};
            if (n >= 12 && !memcmp(d, join, 7)) {
                uid.assign(p.data.begin() + 12, p.data.end());
                CHECK(p.port == 9066);
                if (answerJoin) emit({0x4e, 0xdd, 0x96, 0x66, 0x3b, 0x27, 0x4f, d[7]});
                else emit({0xe5, 0x58, 0xfc, 0x89, 0x5c, 0x8d, 0xf0, 2});
                continue;
            }
            if (p.port != 9066 + offset) continue;
            wire::Part part;
            wire::Ack ack;
            if (wire::parsePart(d, n, part)) {
                wire::Ack a;
                a.transferId = part.transferId;
                if (!done.count(part.transferId)) {
                    auto& have = partial[part.transferId];
                    have[part.index] = wire::Bytes(part.data, part.data + part.size);
                    for (int i = 0; i < part.numParts; ++i) if (!have.count(i)) a.missing[i >> 6] |= 1ull << (i & 63);
                    if ((int)have.size() == part.numParts) {
                        wire::Bytes all;
                        for (auto& h : have) all.insert(all.end(), h.second.begin(), h.second.end());
                        done.insert(part.transferId);
                        partial.erase(part.transferId);
                        std::vector<wire::Transfer> ts;
                        CHECK(wire::parseTransfers(all, ts));
                        for (auto& t : ts) {
                            if (t.id == wire::kJsonTransferId) got.push_back(Json::parse((char*)t.data.data(), t.data.size()));
                            else images[t.id] = t.data;
                        }
                    }
                }
                emit(wire::makeAck(a));
            } else if (wire::parseAck(d, n, ack)) {
                if (ack.transferId == wire::kHeartbeatId) { ++heartbeats; emit(wire::makeAck(ack)); }
                else if (!out.empty() && out.front().id == ack.transferId) {
                    if (ack.complete()) out.pop_front();
                    else for (size_t i = 0; i < out.front().parts.size(); ++i) if (!ack.isMissing((int)i)) out.front().acked.insert((int)i);
                }
            }
        }
        if (!silent && !out.empty() && now - out.front().sent > 0.2) {
            out.front().sent = now;
            for (size_t i = 0; i < out.front().parts.size(); ++i) if (!out.front().acked.count((int)i)) emit(out.front().parts[i]);
        }
    }
    std::map<int, wire::Bytes> images{};
    const Json* last(const char* type) const {
        for (size_t i = got.size(); i-- > 0;) if (got[i]["TypeString"].asString() == type) return &got[i];
        return nullptr;
    }
    int count(const char* type) const { int n = 0; for (auto& g : got) n += g["TypeString"].asString() == type; return n; }
};

static const char* const kTestAvatar = kDecades ? "ROCKER" : "COWGIRL";

struct World {
    Net net;
    Port a{net}, b{net};
    Transport link{a, b};
    Client client{link, {"test-uid", "Model", "Handheld", "OS", "en-GB", 2, 1}};
    Server server{net};
    double now = 100;
    void run(double seconds) { for (double end = now + seconds; now < end; now += 1 / 60.0) { client.tick(now); server.tick(now); } }
    void command(int action, double delay = 0) {
        server.send("ClientQuizCommandMessage", Json::object().set("action", action).set("time", (float)delay));
    }
    void join() {
        client.connect(1);
        run(2);
        handshake();
    }
    void handshake() {      // what the console sends once the connection stands
        server.send("InterfaceVersionMessage", Json::object().set("InterfaceVersion", kInterfaceVersion));
        server.send("SessionStateMessage", Json::object().set("SessionID", 5));
        run(4);
        CHECK(server.last("ClientRequestPlayerIDMessage") && (*server.last("ClientRequestPlayerIDMessage"))["UID"].asString() == "test-uid");
        server.send("AssignPlayerIDAndSlotMessage", Json::object().set("PlayerID", 3).set("SlotID", 1).set("UDPPortOffset", 4));
        run(4);
        server.offset = 4;
        run(1);
    }
    wire::Bytes sentPortrait;
    void profile() {
        auto draw = client.portrait;
        client.portrait = [this, draw] { return sentPortrait = draw ? draw() : wire::Bytes(30000, 7); };
        command(31);
        run(3);
        client.submitName("Żółw");
        client.selectAvatar(kTestAvatar);
        client.lockAvatar();
        run(3);
        const Json* r = server.last("KnowledgeIsPower.ClientRequestAvatarMessage");
        CHECK(r && (*r)["Request"].asBool() && (*r)["AvatarID"].asString() == kTestAvatar);
        if (!r) return;
        server.send("KnowledgeIsPower.ServerAvatarRequestResponseMessage",
            Json::object().set("RequestID", (*r)["RequestID"].asString()).set("AvatarID", kTestAvatar).set("Available", true));
        run(3);
        CHECK(client.state().screen == Screen::ConfirmProfile);
        client.confirmProfile();
        run(1.8);
        CHECK(!server.last("ClientPlayerProfileMessage"));
        run(3);
        const Json* p = server.last("ClientPlayerProfileMessage");
        CHECK(p && (*p)["uppercasePlayerName"].asString() == "ŻÓŁW" && (*p)["playerCardId"].asString() == kTestAvatar);
        double sent = now;
        while (server.images.empty() && now < sent + 15) run(0.1);
        const Json* image = server.last("ClientImageResourceContentTransferMessage");
        CHECK(image && (*image)["ImageGUID"].asString().size() == 36 && (*image)["ImgType"].asInt() == 2);
        CHECK(image && server.images.count((*image)["TransferID"].asInt()) && server.images[(*image)["TransferID"].asInt()] == sentPortrait);
        command(1);
        run(3);
        CHECK(client.state().stage == PlayingStage::Holding);
    }
};

static Json answers(int correct) {
    Json a = Json::array();
    const char* t[] = {"Kraken", "Megalodon", "Sea horse", "Mermaid"};
    for (int i = 0; i < 4; ++i) a.push(Json::object().set("DisplayIndex", i).set("DisplayText", t[i]).set("IsCorrect", i == correct));
    return a;
}
static Json trivia(int round, float seconds, std::vector<std::pair<int, int>> powers = {}) {
    Json p = Json::array();
    for (auto& x : powers) p.push(Json::object().set("PowerType", x.first).set("Count", x.second).set("Culprits", Json::array()));
    return Json::object().set("QuestionID", "Q1").set("QuestionText", "Which?").set("QuestionDuration", seconds)
        .set("Answers", answers(0)).set("PowerPlays", p).set("PowerPlayPlayers", Json::array()).set("RoundType", round);
}
