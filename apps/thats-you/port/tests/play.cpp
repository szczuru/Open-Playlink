// Plays through the application with a made-up PS4 and checks what each side receives.
//   play                                       only the protocol: needs no files
//   play <data folder> [out] [switch|vita|phone|broken] [language]
//                                              all screens, with the files made from an APK; pictures of them go to `out`
#include "../core/client.hpp"
#include "../core/canvas.hpp"
#include "../core/flick.hpp"
#include "../../../../shared/core/painter.hpp"
#include "../../../../shared/core/photo.hpp"
#include "../../../../shared/platform/common/raster.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <thread>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../../../knowledge-is-power/port/third_party/stb_image_write.h"
#pragma GCC diagnostic pop

using namespace thatsyou;
using namespace playlink;
namespace wire = kip::wire;

static int checks = 0, failures = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; printf("line %d: %s\n", __LINE__, #x); } } while (0)

static constexpr uint32_t kPs4 = 0xC0A80110, kMe = 0xC0A80122;

static struct Net {
    struct Packet { int port; Bytes data; };
    int loss = 0, consoles = 1;
    bool reachable = true;
    std::deque<Packet> toServer, toClient;
    std::deque<Bytes> found;
    bool lost() const { return !reachable || rand() % 100 < loss; }
} net;

struct Socket : kip::IUdp {
    int port = -1;
    bool open(int p) override { port = p; return true; }
    void close() override { port = -1; }
    bool sendTo(uint32_t ip, int to, const uint8_t* d, int n) override {
        if (to == 987) {
            net.found.clear();
            for (int i = 0; i < net.consoles; ++i) { const std::string s = "HTTP/1.1 200 Ok\nhost-id:1\nhost-type:PS4\nhost-name:PS4-" + std::to_string(932 + i) + "\nrunning-app-name:It's Who You Know\n"; net.found.emplace_back(s.begin(), s.end()); }
            return true;
        }
        CHECK(ip == kPs4);
        if (!net.lost()) net.toServer.push_back({to, Bytes(d, d + n)});
        return true;
    }
    int receive(uint8_t* b, int room, uint32_t& ip) override {
        if (port < 9060) {
            if (net.found.empty()) return 0;
            const Bytes s = net.found.front();
            net.found.pop_front();
            ip = kPs4 + (uint32_t)net.found.size();
            std::memcpy(b, s.data(), s.size());
            return (int)s.size();
        }
        while (!net.toClient.empty()) {
            const Net::Packet p = net.toClient.front();
            net.toClient.pop_front();
            if (p.port != port || (int)p.data.size() > room) continue;
            std::memcpy(b, p.data.data(), p.data.size());
            ip = kPs4;
            return (int)p.data.size();
        }
        return 0;
    }
};

// The side of the console, written against the format of the datagrams.
struct Console {
    int offset = 0, part = 0, refuse = 0, joins = 0, action = 0;
    std::string uid;
    std::map<int, std::map<int, Bytes>> open;
    std::set<int> done;
    struct Out { int id; std::vector<Bytes> parts; std::set<int> acked; double sent; };
    std::deque<Out> out;
    std::vector<Json> got;
    std::map<int, Bytes> images;
    double now = 0;

    void transfer(const wire::Transfer& t) {
        const Bytes b = wire::makeEnvelope(t);
        Out o{++part, {}, {}, -10};
        const int n = ((int)b.size() + wire::kMaxPayload - 1) / wire::kMaxPayload;
        for (int i = 0; i < n; ++i) { const int at = i * wire::kMaxPayload; o.parts.push_back(wire::makePart(o.id, n, i, at, &b[(size_t)at], std::min(wire::kMaxPayload, (int)b.size() - at))); }
        out.push_back(o);
    }
    void send(const char* type, Json m = Json::object()) {
        m.set("TypeString", std::string("Iwyk.Messages.") + type);
        const std::string s = m.dump();
        transfer({wire::kJsonTransferId, Bytes(s.begin(), s.end())});
    }
    void order(int what, Json m = Json::object()) { send("PartyCommand", m.set("action", what).set("time", 0)); }
    void image(const std::string& guid, const Bytes& jpeg) {
        const int id = 5000 + ++action;
        send("ImageResourceContentTransferMessage", Json::object().set("TransferID", id).set("ImageGUID", guid).set("ClientUID", "").set("Acknowledge", true));
        transfer({id, jpeg});
    }
    void emit(const Bytes& b) { if (!net.lost()) net.toClient.push_back({wire::kClientPort + offset, b}); }
    void tick(double t) {
        now = t;
        while (!net.toServer.empty()) {
            const Net::Packet p = net.toServer.front();
            net.toServer.pop_front();
            const uint8_t* d = p.data.data();
            const int n = (int)p.data.size();
            static const uint8_t join[7] = {0xc1, 0x7c, 0xdc, 0x01, 0x43, 0xcf, 0x93};
            if (n >= 12 && !std::memcmp(d, join, 7)) {
                uid.assign(p.data.begin() + 12, p.data.end());
                ++joins;
                offset = 0;
                CHECK(p.port == 9066);
                if (refuse) emit({0x98, 0xab, 0x64, 0x59, 0x44, 0x4e, 0x2d, (uint8_t)refuse});
                else emit({0x6a, 0xe4, 0x41, 0x2e, 0xb9, 0x41, 0xc1, d[7]});
                continue;
            }
            if (p.port != 9066 + offset) continue;
            wire::Part q;
            wire::Ack ack;
            if (wire::parsePart(d, n, q)) {
                wire::Ack a;
                a.transferId = q.transferId;
                if (!done.count(q.transferId)) {
                    auto& have = open[q.transferId];
                    have[q.index] = Bytes(q.data, q.data + q.size);
                    for (int i = 0; i < q.numParts; ++i) if (!have.count(i)) a.missing[i >> 6] |= 1ull << (i & 63);
                    if ((int)have.size() == q.numParts) {
                        Bytes all;
                        for (auto& h : have) all.insert(all.end(), h.second.begin(), h.second.end());
                        done.insert(q.transferId);
                        open.erase(q.transferId);
                        std::vector<wire::Transfer> ts;
                        CHECK(wire::parseTransfers(all, ts));
                        for (auto& x : ts) if (x.id == wire::kJsonTransferId) got.push_back(Json::parse((const char*)x.data.data(), x.data.size())); else images[x.id] = x.data;
                    }
                }
                emit(wire::makeAck(a));
            } else if (wire::parseAck(d, n, ack)) {
                if (ack.transferId == wire::kHeartbeatId) emit(wire::makeAck(ack));
                else if (!out.empty() && out.front().id == ack.transferId) {
                    if (ack.complete()) out.pop_front();
                    else for (size_t i = 0; i < out.front().parts.size(); ++i) if (!ack.isMissing((int)i)) out.front().acked.insert((int)i);
                }
            }
        }
        if (!out.empty() && now - out.front().sent > 0.2) {
            out.front().sent = now;
            for (size_t i = 0; i < out.front().parts.size(); ++i) if (!out.front().acked.count((int)i)) emit(out.front().parts[i]);
        }
    }
    void again() { open.clear(); done.clear(); out.clear(); part = 0; offset = 0; }
    int count(const char* type) const { int n = 0; for (auto& g : got) n += g["TypeString"].asString() == type; return n; }
    const Json& last(const char* type) const { static const Json none; for (size_t i = got.size(); i-- > 0;) if (got[i]["TypeString"].asString() == type) return got[i]; return none; }
    // The newest picture of a kind; also its size.
    bool pictureOf(int kind, int& w, int& h, std::vector<uint32_t>& px) const {
        for (size_t i = got.size(); i-- > 0;) {
            if (got[i]["TypeString"].asString() != "ClientImageResourceContentTransferMessage" || got[i]["ImgType"].asInt() != kind) continue;
            auto j = images.find(got[i]["TransferID"].asInt());
            return j != images.end() && fromJpeg(j->second, px, w, h);
        }
        return false;
    }
    void welcome() {
        send("InterfaceVersionMessage", Json::object().set("InterfaceVersion", "2016_07_12_1645"));
        send("SessionStateMessage");
    }
    void seat() {
        send("AssignPlayerIDAndSlotMessage", Json::object().set("PlayerID", 1).set("SlotID", 0).set("UDPPortOffset", 3));
    }
    void other() {
        for (int i = 2; i < 4; ++i) {
            send("PlayerJoinedMessage", Json::object().set("CurrentPlayerID", i).set("OldPlayerID", i).set("SlotID", i - 1));
            send("PlayerNameQuizStateMessage", Json::object().set("PlayerID", i).set("PlayerName", i == 2 ? "Basia" : "Łukasz"));
        }
        send("SyncJokersQuizStateMessage", Json::object().set("NumJokers", 3));
    }
};

static Bytes painted(int seed) {
    std::vector<uint32_t> px(480 * 640);
    for (int y = 0; y < 640; ++y) for (int x = 0; x < 480; ++x) {
        const float d = std::hypot((float)x - 240, (float)y - 280);
        px[(size_t)y * 480 + x] = d < 150 ? 0xFF9ABCF0u : 0xFF000000u | (uint32_t)(seed * 70 + y / 4) << 16 | (uint32_t)(x / 3 + seed * 30) << 8 | (uint32_t)(200 - seed * 40);
    }
    return toJpeg(px, 480, 640, 80);
}

static Json answers(std::initializer_list<const char*> guids, int round, bool jokers) {
    Json list = Json::array();
    for (auto* g : guids) list.push(g);
    return Json::object().set("ImageGUIDs", list).set("roundID", round).set("jokersEnabled", jokers).set("questionBarText", "");
}
static Json hold(int type, const std::string& text = "") { return Json::object().set("HoldingScreenType", type).set("HoldingScreenText", text); }

// --- only the protocol ------------------------------------------------------

static void protocol(int loss) {
    net = {};
    net.loss = loss;
    Socket a, b;
    kip::Transport link(a, b);
    Client c(link, {"uid-1", "Model", "OS", "en"});
    Console ps4;
    std::vector<Screen> seen;
    std::vector<Message> popups;
    std::map<std::string, size_t> pictures;
    int finished = 0;
    c.show = [&](Screen s, int, int, bool) { seen.push_back(s); };
    c.popup = [&](Message m) { popups.push_back(m); };
    c.image = [&](const std::string& g, const Bytes& j) { pictures[g] = j.size(); };
    c.finish = [&] { ++finished; if (c.party().round == TopDrawer) c.drawing("late", painted(1), 2, false); else c.words("unfinished", false); };
    double t = 0;
    auto run = [&](double s) { for (const double end = t + s; t < end; t += 0.02) { c.tick(t); ps4.tick(t); } };
    c.connect(kPs4);
    run(4);
    CHECK(c.connected() && ps4.joins >= 1 && ps4.uid == "uid-1");
    ps4.welcome();
    run(3);
    CHECK(ps4.count("ClientRequestPlayerIDMessage") == 1);
    ps4.seat();
    run(4);
    CHECK(c.party().player == 1 && c.party().slot == 0 && c.screen() == Joined);
    ps4.offset = 3;
    ps4.other();
    ps4.order(31);
    run(8);
    CHECK(c.screen() == CardEntry && ps4.count("DeviceInfoMessage") == 1);
    c.party().name = "Ola";
    c.party().card = "CARD_3";
    const Bytes me = painted(3);
    c.portrait("me", me, true);
    c.at(ConfirmProfile);
    c.profileDone();
    run(8);
    CHECK(ps4.last("ClientPlayerProfileMessage")["playerName"].asString() == "Ola" && ps4.last("ClientPlayerProfileMessage")["playerCardId"].asString() == "CARD_3");
    CHECK(!ps4.images.empty() && ps4.images.rbegin()->second == me);
    CHECK(c.screen() == Holding);
    Json need = Json::array();
    need.push(Json::object().set("GUID", "p2").set("Rqrmnt", 1));
    ps4.send("ResourceRequirementsMessage", Json::object().set("Requirements", need));
    run(3);
    CHECK(ps4.last("RequestResourceMessage")["ResourceGUID"].asString() == "p2" && !ps4.count("AllResourcesReceivedMessage"));
    const Bytes p2 = painted(2);
    ps4.image("p2", p2);
    run(8);
    CHECK(pictures["p2"] == p2.size() && ps4.count("AllResourcesReceivedMessage") == 1 && ps4.count("AcknowledgeContentTransferMessage") == 1);
    ps4.send("QuestionDataMessage", Json::object().set("RoundType", 2));
    ps4.order(3, answers({"p1", "p2", "p3"}, 2, true));
    run(4);
    CHECK(c.screen() == ChooseAnswer && c.party().answers.size() == 3 && c.party().answers[1].name == "Basia" && c.party().answers[0].guid == "me");
    c.choose(2);
    c.joker(true);
    c.answer();
    c.answered();
    run(3);
    CHECK(ps4.last("AnswerIndexResponseMessage")["AnswerIndex"].asInt() == 2 && c.screen() == ChooseAnswer);
    ps4.order(17);
    run(3);
    CHECK(ps4.last("JokerConsumedResponseMessage")["jokerConsumed"].asBool());
    ps4.order(5, hold(4));
    run(2);
    CHECK(c.screen() == LookAtTv);
    ps4.send("QuestionDataMessage", Json::object().set("RoundType", 1));
    ps4.order(7, Json::object().set("CanvasGUID", "p2"));
    run(3);
    CHECK(c.screen() == Drawing && c.party().canvas == "p2");
    ps4.order(19);
    run(8);
    CHECK(finished == 1 && ps4.last("ClientImageResourceContentTransferMessage")["ImageGUID"].asString() == "late");
    ps4.order(8, Json::object().set("TitleText", ""));
    run(3);
    CHECK(c.screen() == TextEntry);
    c.words("My answer", true);
    run(3);
    CHECK(ps4.last("TextAnswerReponseMessage")["Text"].asString() == "My answer");
    ps4.order(29);
    run(2);
    CHECK(c.party().paused);
    ps4.order(30);
    run(2);
    CHECK(!c.party().paused);
    ps4.order(15);
    run(2);
    CHECK(c.screen() == Joined && c.party().name == "Ola");
    ps4.send("DisconnectCommandMessage", Json::object().set("Msg", 2));
    run(3);
    CHECK(!c.connected() && c.screen() == Initial && popups.size() == 1 && popups[0] == Message::GameFull);
    ps4.again();
    ps4.refuse = 1;
    c.connect(kPs4);
    run(6);
    CHECK(popups.back() == Message::Started);
    ps4.refuse = 0;
    c.connect(kPs4);
    run(5);
    CHECK(c.connected());
    net.reachable = false;
    run(20);
    CHECK(popups.back() == Message::Lost && !c.connected());
    c.connect(kPs4);
    run(12);
    CHECK(popups.back() == Message::NoGame);
}

static void parts() {
    Canvas c;
    c.begin({});
    int x, y, w, h;
    CHECK(c.changed(x, y, w, h) && w == Canvas::kW && h == Canvas::kH && !c.changed(x, y, w, h));
    c.colour(0x0000FF);
    c.down(Canvas::Brush, 0.5f, 0.5f, 0.55f, 1);
    CHECK(c.picture()[320 * 480 + 240] == 0xFF0000FF && c.picture()[0] == 0xFFFFFFFF && c.steps() == 1);
    CHECK(c.changed(x, y, w, h) && w < 60 && h < 60);
    c.move(0.9f, 0.5f, 0.1f);
    CHECK(c.picture()[320 * 480 + 400] == 0xFF0000FF);
    c.up();
    c.down(Canvas::Eraser, 0.5f, 0.5f, 0.55f, 1);
    c.up();
    CHECK(c.picture()[320 * 480 + 240] == 0xFFFFFFFF && c.steps() == 2);
    CHECK(c.undo() && c.picture()[320 * 480 + 240] == 0xFF0000FF);
    c.paper(std::vector<uint32_t>(480 * 640, 0xFF00FF00));
    CHECK(c.picture()[0] == 0xFF00FF00 && c.picture()[320 * 480 + 240] == 0xFF0000FF);
    CHECK(c.undo() && !c.undo() && c.picture()[320 * 480 + 240] == 0xFF00FF00);
    c.down(Canvas::Spray, 0.0f, 1.0f, 0.8f, 1);
    c.move(-0.5f, 1.5f, 0.1f);                              // beside the sheet
    for (int i = 0; i < 5; ++i) c.down(Canvas::Brush, 0.1f, 0.1f, 0.08f, 3);
    CHECK(c.steps() == 3);

    Flick f;
    f.take(0, 0);
    for (int i = 1; i <= 10; ++i) { f.drag(0, (float)i * 3); f.tick(1 / 60.f); }
    f.release();
    for (int i = 0; i < 60; ++i) f.tick(1 / 60.f);
    CHECK(f.state == Flick::Rest && f.y == 0);              // slowly and not far: it falls back
    f.take(0, 0);
    for (int i = 1; i <= 8; ++i) { f.drag(30, (float)i * 60); f.tick(1 / 60.f); }
    f.release();
    CHECK(f.thrown);
    int n = 0;
    while (f.state != Flick::Gone && ++n < 200) f.tick(1 / 60.f);
    CHECK(f.state == Flick::Gone && n < 120);
}

// --- all of it --------------------------------------------------------------

struct Lens : Camera {
    bool on = false, broken = false;
    int starts = 0, n = 0;
    void start() override { on = true; ++starts; }
    void stop() override { on = false; }
    bool failed() override { return broken; }
    bool frame(std::vector<uint32_t>& px) override {
        if (!on || broken || ++n % 2) return false;
        px.resize((size_t)live * live);
        for (int y = 0; y < live; ++y) for (int x = 0; x < live; ++x) {
            const float u = (float)x / (float)live - 0.5f, v = (float)y / (float)live - 0.45f;
            uint32_t c = 0xFF604020u + (uint32_t)(y * 100 / live);
            if (std::hypot(u, v * 0.8f) < 0.24f) c = 0xFF90B8F0;
            if (std::hypot(u - 0.09f, v + 0.06f) < 0.03f || std::hypot(u + 0.09f, v + 0.06f) < 0.03f) c = 0xFF202020;
            if (std::fabs(u) < 0.1f && std::fabs(v - 0.1f) < 0.015f) c = 0xFF2020C0;
            if (u > 0.2f && v < -0.3f) c = 0xFF20FFFF;      // shows whether it is mirrored
            px[(size_t)y * live + x] = c;
        }
        if (filter) filter(px);
        return true;
    }
};
struct Speaker : playlink::Sound {
    int played = 0;
    void play(const std::string&, float, bool) override { ++played; }
    void stop(const std::string&) override {}
    void stopAll() override {}
};

struct Hands {
    std::string out, prefix;
    System system;
    Raster gpu;
    Speaker speaker;
    Lens lens;
    Console ps4;
    std::unique_ptr<Program> app;
    std::vector<uint32_t> px;
    double t = 0;
    std::string answer = "Zosia";
    int asked = 0;
    float k = 1, slowest = 0;

    Hands(const std::string& data, std::string o, int w, int h, bool phone, std::string p, const char* language, bool camera) : out(std::move(o)), prefix(std::move(p)) {
        system.data = data;
        system.saves = (out.empty() ? "." : out) + "/" + prefix + "saves/";
        std::remove((system.saves + "settings.json").c_str());
        system.width = w; system.height = h;
        system.phone = phone;
        system.device = phone ? "iPhone" : "Nintendo Switch";
        system.nintendo = !phone;
        system.language = language;
        system.ip = kMe; system.mask = 0xFFFFFF00;
        system.random = [](void* to, size_t n) { for (size_t i = 0; i < n; ++i) ((uint8_t*)to)[i] = (uint8_t)rand(); };
        system.pictureMemory = 96u << 20;
        system.camera = camera ? &lens : nullptr;
        k = std::min((float)w / 1152, (float)h / 2048);
        px.resize((size_t)w * h);
        app = createProgram({system, gpu, speaker, [] { return std::make_unique<Socket>(); }});
        CHECK(!data.empty());
    }
    void run(double s) {
        for (const double end = t + s; t < end; t += 1 / 30.0) {
            const auto a = std::chrono::steady_clock::now();
            app->update(t);
            slowest = std::max(slowest, std::chrono::duration<float>(std::chrono::steady_clock::now() - a).count());
            ps4.tick(t);
            TextRequest r;
            if (app->textWanted(r)) { ++asked; app->network(t); app->entered(answer, true); }
            if ((int)(t * 30) % 10 == 0) app->draw();
            if ((int)(t * 30) % 6 == 0) std::this_thread::sleep_for(std::chrono::microseconds(500)); else std::this_thread::yield();
        }
    }
    void shot(const std::string& name) {
        gpu.again();
        app->draw();
        if (out.empty()) return;
        gpu.finish(px.data(), system.width, system.height, system.width);
        for (auto& p : px) p |= 0xFF000000;
        stbi_write_png((out + "/" + prefix + name + ".png").c_str(), system.width, system.height, 4, px.data(), system.width * 4);
    }
    Vec at(float x, float y) const { return {(float)system.width / 2 + x * k, (float)system.height / 2 - y * k}; }
    void finger(bool down, float x, float y, int id = 1) { const Vec p = at(x, y); app->touch(id, down, p.x, p.y); }
    void tap(float x, float y) { finger(true, x, y); run(0.07); finger(false, x, y); run(0.07); }
    void press(playlink::Button b, double s = 0.07) { app->button(b, true); run(s); app->button(b, false); run(0.07); }
    void flick(float x, float y) { finger(true, x, y); for (int i = 1; i <= 7; ++i) { run(0.02); finger(true, x, y + (float)i * 90); } finger(false, x, y + 630); run(1.2); }
    void line(float x0, float y0, float x1, float y1) { finger(true, x0, y0); for (int i = 1; i <= 12; ++i) { run(0.02); finger(true, x0 + (x1 - x0) * (float)i / 12, y0 + (y1 - y0) * (float)i / 12); } finger(false, x1, y1); run(0.07); }
};

using playlink::Button;

static void screens(const std::string& data, const std::string& out, int w, int h, bool phone, const std::string& prefix, const char* language, bool camera, bool broken = false) {
    net = {};
    net.consoles = 0;
    Hands p(data, out, w, h, phone, prefix, language, camera);
    p.lens.broken = broken;
    Console& ps4 = p.ps4;
    int iw = 0, ih = 0;
    std::vector<uint32_t> px;
    p.run(2); p.shot("00-menu");

    // --- options, no console
    p.tap(510, 954); p.run(0.4); p.shot("01-options");
    p.tap(510, 954); p.run(0.4);
    net.consoles = 0;
    p.tap(0, 127); p.run(3); p.shot("02-searching");
    p.run(9); p.shot("03-nothing");
    p.tap(0, -213); p.run(1.2); p.shot("04-help");
    p.tap(0, -842); p.run(1.5); p.shot("05-address");
    p.app->button(Button::Back, true); p.run(0.6); p.shot("05b-address");
    p.answer = "192.168.1.16"; p.tap(0, 490); p.run(1); p.shot("06-entered");
    p.app->button(Button::Back, true); p.run(1.2);
    net.consoles = 2;
    p.tap(0, 127); p.run(3.5); p.shot("07-two");
    CHECK(!ps4.joins);
    p.app->button(Button::Back, true); p.run(1);
    net.consoles = 1; p.app->update(p.t); p.run(12);
    p.tap(0, 127); p.run(4);
    CHECK(ps4.joins >= 1 && p.app->playing());
    ps4.welcome(); p.run(0.6); ps4.seat(); p.run(0.8); ps4.offset = 3; ps4.other(); p.run(1); p.shot("10-joined");

    // --- the profile
    ps4.order(31); p.run(2.5); p.shot("11-cards");
    p.line(300, 0, -500, 0); p.run(0.5); p.shot("12-scrolled");
    p.tap(0, 330); p.run(0.8); p.shot("13-card");
    p.answer = "Zosia";
    p.tap(391, -893); p.run(2.5); p.shot("14-selfie");
    if (camera && !broken) {
        CHECK(p.lens.on);
        p.tap(0, -593); p.run(1); p.shot("15-effects");
        p.tap(-100 + 612, -330); p.run(0.5); p.shot("16-effect");
    }
    p.tap(0, -839); p.run(1.5); p.shot("17-taken");
    p.tap(-440, -830); p.run(1.2); p.shot("18-again");
    p.tap(0, -839); p.run(1.5);
    const int asked = p.asked;
    p.tap(388, -890); p.run(2.2); p.shot("19-name");
    p.tap(0, 480); p.run(1.2); p.shot("20-named");
    CHECK(p.asked == asked + 1);
    p.tap(390, -883); p.run(3); p.shot("21-confirm");
    p.app->button(Button::Back, true); p.run(0.8);
    CHECK(!ps4.count("ClientPlayerProfileMessage"));
    p.flick(0, -100); p.run(1.5); p.shot("22-waiting");
    CHECK(ps4.count("ClientPlayerProfileMessage") == 1 && ps4.last("ClientPlayerProfileMessage")["playerName"].asString() == "Zosia");
    CHECK(ps4.last("ClientPlayerProfileMessage")["playerCardId"].asString().size() > 5);
    p.run(1);
    CHECK(ps4.pictureOf(PortraitImage, iw, ih, px) && iw == 480 && ih == 640);
    if (camera && !broken) { p.tap(0, -839); p.run(1); p.shot("23-small-camera"); CHECK(ps4.count("ClientImageResourceContentTransferMessage") == 2); p.run(3); p.shot("24-small-later"); }

    // --- the start
    ps4.order(14); p.run(2.2); p.shot("25-start");
    p.finger(true, 0, 46); p.run(1); p.shot("26-held"); p.finger(false, 0, 46); p.run(1);
    CHECK(!ps4.count("StartGameButtonPressedResponseMessage"));
    p.finger(true, 0, 46); p.run(2.3); p.finger(false, 0, 46); p.run(1.5); p.shot("27-tv");
    CHECK(ps4.count("StartGameButtonPressedResponseMessage") == 1);
    ps4.order(9, Json::object().set("Scenario", 7)); ps4.order(5, hold(6, "Trwa przygotowanie")); p.run(2); p.shot("28-scenario");

    // --- answers
    for (int i = 1; i < 7; ++i) ps4.image("p" + std::to_string(i), painted(i));
    ps4.send("QuestionDataMessage", Json::object().set("RoundType", 2));
    p.run(2);
    ps4.order(3, answers({"p1", "p2", "p3"}, 2, true)); p.run(2.5); p.shot("30-answers"); p.app->button(Button::Back, true); p.run(0.5);
    p.tap(276, 404); p.run(0.5); p.shot("31-chosen");
    CHECK(!ps4.count("AnswerIndexResponseMessage"));
    p.tap(330, -931); p.run(0.5); p.shot("32-joker");
    p.flick(230, 380); p.run(0.8); p.shot("33-answered");
    CHECK(ps4.last("AnswerIndexResponseMessage")["AnswerIndex"].asInt() == 2);
    ps4.order(17); p.run(0.5);
    CHECK(ps4.last("JokerConsumedResponseMessage")["jokerConsumed"].asBool());
    ps4.order(2, Json::object().set("PreNumJokers", 2).set("CurNumJokers", 3)); p.run(1.6); p.shot("34-earned"); p.run(1.5); p.shot("35-earned");
    ps4.order(3, answers({"p1", "p2", "p3", "p4", "p5", "p6"}, 8, false)); p.run(2.5); p.shot("36-six");
    ps4.order(4); p.run(2); p.shot("37-continue"); p.tap(0, 200); p.run(1.5);
    CHECK(ps4.count("ContinuePressedResponseMessage") == 1);
    if (!phone) {                                           // with the pad
        ps4.order(3, answers({"p1", "p2"}, 4, false)); p.run(2.5);
        p.press(Button::Right); p.press(Button::Right); p.press(Button::Accept); p.run(0.5); p.shot("38-pad");
        p.press(Button::Extra); p.run(1.5);
        CHECK(ps4.last("AnswerIndexResponseMessage")["AnswerIndex"].asInt() == 2 && ps4.count("AnswerIndexResponseMessage") == 2);
    }

    // --- drawing
    ps4.send("QuestionDataMessage", Json::object().set("RoundType", 1));
    ps4.order(5, hold(3, "ŁUKASZ")); p.run(1.8); p.shot("40-other-photo");
    ps4.order(12, Json::object().set("CommandText", "TU0001_PhotoInstructions")); p.run(2.2); p.shot("41-take");
    p.tap(0, -839); p.run(1); p.shot("42-taken");
    if (camera && !broken) CHECK(p.lens.on);
    p.app->button(Button::Back, true); p.run(0.4); p.tap(0, -839); p.run(1);
    p.flick(0, 0); p.run(1.5);
    CHECK(ps4.pictureOf(CanvasImage, iw, ih, px) && ps4.count("UsePicPressedResponseMessage") == 1);
    ps4.order(7, Json::object().set("CanvasGUID", "p2")); p.run(2.8); p.shot("43-lesson"); p.app->button(Button::Back, true); p.run(0.5); p.shot("44-drawing");
    p.line(-300, 500, 300, 200); p.tap(308, -919); p.run(0.2); p.line(-300, 100, 300, 400); p.shot("45-lines");
    p.tap(-92, -592); p.run(0.3); p.tap(-92, -592 + 416); p.run(0.2); p.line(-200, -100, 200, -100); p.shot("46-spray");
    p.tap(92, -592); p.run(0.2); p.tap(92, -592); p.line(0, 600, 0, 0); p.shot("47-eraser");
    p.tap(-462, -592); p.run(0.3); p.shot("48-undone");
    p.finger(true, -100, 100, 1); p.finger(true, 100, 200, 2); p.run(0.1); p.finger(true, -200, 0, 1); p.finger(true, 250, 350, 2); p.run(0.1); p.finger(false, 0, 0, 1); p.finger(false, 0, 0, 2); p.run(0.2); p.shot("49-zoomed");
    p.tap(462, -592); p.run(1.5); p.shot("50-ready");
    CHECK(ps4.count("TrophyDrawingColouringInfoMessage") == 0);
    p.flick(0, 200); p.run(1.5); p.shot("51-sent");
    CHECK(ps4.pictureOf(DrawingImage, iw, ih, px) && iw == Canvas::kW && ih == Canvas::kH);
    if (!px.empty()) { int red = 0; for (uint32_t c : px) red += (c & 255) > 180 && (c >> 8 & 255) < 110 && (c >> 16 & 255) < 110; CHECK(red > 500); }
    ps4.order(5, hold(2, "BASIA RYSUJE")); p.run(1.8); p.shot("52-other-drawing");
    ps4.send("QuestionDataMessage", Json::object().set("RoundType", 8)); ps4.order(7, Json::object().set("CanvasGUID", "p4")); p.run(2.5); p.line(-300, 500, 300, 200); p.shot("53-newspaper");
    ps4.order(19); p.run(1.5);
    CHECK(ps4.count("TrophyDrawingColouringInfoMessage") == 2);

    // --- mimic, quick drawing, words
    ps4.send("QuestionDataMessage", Json::object().set("RoundType", 64)); ps4.order(23, Json::object().set("MimicPictureGUID", "p5")); p.run(2.2); p.shot("54-mimic");
    ps4.order(24); p.run(1.5);
    CHECK(ps4.pictureOf(MimicImage, iw, ih, px));
    ps4.send("QuestionDataMessage", Json::object().set("RoundType", 256));
    ps4.order(25, Json::object().set("CommandText", "Zrób groźną minę")); p.run(3); p.tap(0, -839); p.run(1); p.shot("55-quick-photo"); p.flick(0, 0); p.run(1.5);
    CHECK(ps4.pictureOf(QuickDrawImage, iw, ih, px));
    ps4.order(5, hold(5).set("NumberOfDrawingsRemaining", 2).set("ImageGUID", "p3").set("Heading", "x").set("Description", "Dorysuj {0} wąsy").set("PlayerName", "Basi")); p.run(2); p.shot("56-get-ready");
    ps4.order(27); p.run(2.2); p.shot("57-quick-drawing");
    ps4.order(28); p.run(1.5);
    p.answer = "Moja mała odpowiedź na bardzo długie pytanie";
    ps4.send("QuestionDataMessage", Json::object().set("RoundType", 32)); ps4.order(8, Json::object().set("TitleText", "")); p.run(3.5); p.shot("58-words");
    p.flick(0, 0); p.run(1);
    CHECK(ps4.last("TextAnswerReponseMessage")["Text"].asString().find("Moja") == 0);
    ps4.send("AnswerTextQuizStateMessage", Json::object().set("PlayerID", 2).set("AnswerText", "Kot w butach"));
    ps4.send("AnswerTextQuizStateMessage", Json::object().set("PlayerID", 3).set("AnswerText", "Nie wiem"));
    p.run(0.5); ps4.order(3, answers({}, 32, true)); p.run(2.5); p.shot("60-written");
    ps4.order(29); p.run(1); p.shot("61-paused"); ps4.order(30); p.run(1);
    ps4.send("ClientOnlineStateMessage", Json::object().set("IsOnline", true));
    ps4.send("ClientReceiveChatLogMessage", Json::object().set("PlayerId", 2).set("SlotID", 1).set("Message", "Cześć! Gotowi na następną rundę? Tym razem na pewno wygram.").set("ClientUID", "p2"));
    p.run(1.5); p.shot("62-message"); p.tap(-512, 954); p.run(1.5); p.shot("63-chat"); p.app->button(Button::Back, true); p.run(0.4); p.shot("63b-chat"); p.app->button(Button::Back, true); p.run(1); p.shot("64-back"); p.app->button(Button::Back, true); p.run(0.5);

    // --- the end
    ps4.order(15); p.run(2); p.shot("70-over");
    p.tap(510, 954); p.run(0.5); p.shot("71-options"); p.app->button(Button::Back, true); p.run(0.4);
    p.app->button(Button::Back, true); p.run(0.8); p.shot("72-leave"); p.app->button(Button::Back, true); p.run(0.6);
    if (!phone) for (const char* n : {"73-turned", "73b-back"}) { std::swap(p.system.width, p.system.height); p.app->resized(p.system); p.run(0.3); p.shot(n); }        // held upright
    net.reachable = false; p.run(14); p.shot("74-bad"); p.run(8); p.shot("75-lost");
    CHECK(!p.app->playing() && !p.app->quitting());
    printf("%s: %zu MB of pictures, slowest update %.0f ms, %d sounds\n", prefix.c_str(), p.gpu.bytes >> 20, p.slowest * 1000, p.speaker.played);
}

// Without the files of the game nothing is seen, but nothing breaks either.
static void empty() {
    net = {};
    Hands p("no-such-folder/", "", 320, 180, false, "e-", "de", false);
    p.run(3);
    for (Button b : {Button::Accept, Button::Menu, Button::Menu, Button::View, Button::Up, Button::Left, Button::Back, Button::Extra}) { p.press(b); p.tap(0, 0); }
    p.run(3);
    if (p.app->playing()) { p.ps4.welcome(); p.ps4.seat(); p.run(1); p.ps4.offset = 3; for (int a : {31, 14, 3, 7, 8, 12, 23, 2, 4}) { p.ps4.order(a); p.run(1); p.press(Button::Accept); p.press(Button::Extra); } }
}

int main(int argc, char** argv) {
    parts();
    if (argc > 1) {
        const std::string out = argc > 2 ? argv[2] : "", device = argc > 3 ? argv[3] : "switch";
        const char* language = argc > 4 ? argv[4] : "pl";
        if (device == "switch") screens(argv[1], out, 1280, 720, false, "s-", language, false);
        if (device == "vita") screens(argv[1], out, 960, 544, false, "v-", language, true);
        if (device == "broken") screens(argv[1], out, 960, 544, false, "b-", language, true, true);
        if (device == "phone") screens(argv[1], out, 576, 1024, true, "i-", language, true);
    } else {
        for (int loss : {0, 8, 20}) protocol(loss);
        empty();
    }
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
