// Host tests: wire formats, transport under packet loss, and a full session against a scripted console.
#include "scripted_console.hpp"
#include <map>
#include <cmath>
#include "../core/discovery.hpp"
#include "../core/redaction.hpp"
#include "../core/text.hpp"

#include <cmath>

static void testWire() {
    auto j = wire::makeJoin(9, "ab");
    const uint8_t want[] = {0x0c, 0x89, 0xe8, 0x84, 0x61, 0x03, 0xf4, 9, 2, 0, 0, 0, 'a', 'b'};
    CHECK(j == wire::Bytes(want, want + sizeof want));
    uint8_t d[3] = {1, 2, 3};
    auto p = wire::makePart(7, 2, 1, 1002, d, 3);
    const uint8_t head[] = {0xae, 0x7f, 7, 0, 0, 0, 2, 0, 0, 0, 1, 0, 0, 0, 3, 0, 0, 0, 0xea, 3, 0, 0, 1, 2, 3};
    CHECK(p == wire::Bytes(head, head + sizeof head));
    wire::Part q;
    CHECK(wire::parsePart(p.data(), (int)p.size(), q) && q.offset == 1002 && q.size == 3);
    CHECK(!wire::parsePart(p.data(), (int)p.size() - 1, q));
    p[6] = 0;
    CHECK(!wire::parsePart(p.data(), (int)p.size(), q));
    wire::Ack a;
    a.transferId = -1;
    CHECK(wire::makeAck(a).size() == 38);
    wire::Transfer x{5, {1, 2}}, y{6, {3}};
    auto b = wire::makeBatch(35, {&x, &y});
    CHECK(b.size() == 10 + 2 + 1 + 16 + 6);
    std::vector<wire::Transfer> ts;
    CHECK(wire::parseTransfers(b, ts) && ts.size() == 2 && ts[1].id == 6 && ts[1].data[0] == 3);
    // Truncated and random input must be rejected without reading out of bounds.
    for (size_t n = 0; n < b.size(); ++n) { ts.clear(); CHECK(!wire::parseTransfers(wire::Bytes(b.begin(), b.begin() + n), ts)); }
    unsigned seed = 7;
    for (int i = 0; i < 20000; ++i) {
        wire::Bytes r(seed % 60);
        for (auto& c : r) { seed = seed * 1664525 + 1013904223; c = (uint8_t)(seed >> 24); }
        if (r.size() > 4 && i % 2) { memcpy(r.data(), b.data(), std::min(r.size(), (size_t)14)); }
        ts.clear();
        wire::parseTransfers(r, ts);
        wire::parsePart(r.data(), (int)r.size(), q);
        Json::parse((char*)r.data(), r.size());
        seed = seed * 1664525 + 1013904223;
    }
}

static void testJson() {
    Json j = Json::parse("{\"a\":[1,-2.5,true,null],\"s\":\"\\u017b\\n\\ud83d\\ude00\"}");
    CHECK(j["a"].items().size() == 4 && j["a"].items()[1].asFloat() == -2.5f);
    CHECK(j["s"].asString() == "Ż\n😀");
    CHECK(Json::parse(j.dump()).dump() == j.dump());
    CHECK(Json(0.1f).dump() == "0.1" && Json(3.f).dump() == "3.0" && Json(7).dump() == "7");
    CHECK(Json::parse("{\"a\":").type() == Json::Null && Json::parse("[1]x").type() == Json::Null);
    CHECK(Json::parse(std::string(5000, '[')).type() == Json::Null);
}

static void testRules() {
    CHECK(rules::bombCount(1) == 6 && rules::bombCount(5) == 12);
    CHECK(rules::guessValue(0, 10, 20, 1) == 10 && rules::guessValue(1, 10, 20, 1) == 20);
    CHECK(rules::guessValue(0.5f, 10, 20, 1) == 15);
    // A stroke cleans everything between two samples; two strokes across a splat are enough for 60%.
    for (auto& layout : kPaintLayoutTable)
        for (int i = 0; i < 4; ++i) {
            Quad q = layout.answers[i].corners();
            float cx = q.x + (q.ux + q.vx) / 2, cy = q.y + (q.uy + q.vy) / 2, u, v;
            CHECK(q.locate(cx, cy, u, v) && std::abs(u - 0.5f) < 1e-3f && std::abs(v - 0.5f) < 1e-3f);
            CHECK((cx < 960) == (i % 2 == 0) && (cy < 592) == (i < 2));
            WipeTable t;
            CHECK(!t.stroke(q, cx + 3000, cy, cx + 3000, cy) && t.stroke(q, cx, cy, cx, cy) && !t.stroke(q, cx, cy, cx, cy));
            CHECK(t.share() > 0.05f && t.share() < 0.25f);
            t.stroke(q, cx - 450, cy - 110, cx + 450, cy - 110);
            t.stroke(q, cx - 450, cy + 110, cx + 450, cy + 110);
            CHECK(t.share() > rules::kPaintClearShare);
        }
    CHECK(toUpper("zażółć gęślą jaźń é ü я") == "ZAŻÓŁĆ GĘŚLĄ JAŹŃ É Ü Я");
    auto r = redactAnswers({"Kraken", "Megalodon", "Yes", "Mermaid"}, 0, 2);
    CHECK(r[0].size() == 3 && r[1].size() == 4 && r[2].size() == 1 && r[3].size() == 3);
    for (auto& a : r) for (int i : a) CHECK(i != 0);
    CHECK(r == redactAnswers({"Kraken", "Megalodon", "Yes", "Mermaid"}, 0, 2));
    CHECK(redactAnswers({"1912", "1930"}, 0, 0)[0].empty());
    Console c{};
    CHECK(Discovery::parseReply("HTTP/1.1 200 Ok\nhost-id:1\nhost-type:PS4\nhost-name:Salon\nrunning-app-name:KIP: Decades\n", c));
    CHECK(c.awake && c.name == "Salon" && c.app == "KIP: Decades");
}

// iOS lets an app ask single addresses only: every one of the network must get its turn.
static void testSweep() {
    struct Net : IUdp {
        std::map<uint32_t, int> asked;
        uint32_t answer = 0;
        bool open(int) override { return true; }
        void close() override {}
        bool sendTo(uint32_t ip, int, const uint8_t*, int) override { ++asked[ip]; if (ip == 0xC0A80132) answer = ip; return true; }
        int receive(uint8_t* to, int, uint32_t& ip) override {
            if (!answer) return 0;
            static const char reply[] = "HTTP/1.1 200 Ok\nhost-name:Salon\n";
            ip = answer; answer = 0;
            memcpy(to, reply, sizeof reply - 1);
            return sizeof reply - 1;
        }
    } net;
    Discovery d(net);
    d.sweep(0xC0A80107, 0xFFFFFF00);
    d.start();
    double now = 0;
    for (int i = 0; i < 127; ++i) { d.sweep(0xC0A80107, 0xFFFFFF00); d.tick(now += 1 / 60.); }
    CHECK(net.asked.size() == 254 && !net.asked.count(0xC0A80107) && !net.asked.count(0xC0A80100) && !net.asked.count(0xC0A801FF));
    CHECK(net.asked.count(0xC0A80101) && net.asked.count(0xC0A801FE) && net.asked.count(0xFFFFFFFF));
    for (int i = 0; i < 600; ++i) { d.tick(now += 1 / 60.); if (i > 60) CHECK(d.consoles().size() == 1); }
    net.asked.clear();
    d.sweep(0x0A000107, 0xFFFF0000);        // a large network: the 254 addresses around this device
    for (int i = 0; i < 127; ++i) d.tick(now += 1 / 60.);
    CHECK(net.asked.count(0x0A000101) && net.asked.count(0x0A0001FE) && !net.asked.count(0x0A000201));
    net.asked.clear();
    d.sweep(0, 0);                          // no Wi-Fi
    for (int i = 0; i < 30; ++i) d.tick(now += 1 / 60.);
    CHECK(net.asked.size() <= 2);
}

static void testSession(int loss) {
    World w;
    w.net.loss = loss;
    w.net.seed = 77 + loss;
    w.join();
    auto& s = w.client.state();
    CHECK(w.server.uid == "test-uid");
    CHECK(s.screen == Screen::JoinedGame && s.playerId == 3);
    w.run(5);
    CHECK(w.server.heartbeats >= 3);
    w.profile();

    // Trivia: answering sends once and returns to the TV screen.
    auto& cl = w.client;
    auto& sv = w.server;
    sv.send("KnowledgeIsPower.ServerBeginTriviaAnsweringPhase", trivia(1, 20, kDecades ? std::vector<std::pair<int, int>>{{kFreeze, 2}, {kPaint, 2}, {kBomb, 1}} : std::vector<std::pair<int, int>>{{kPaintFreeze, 2}, {kBomb, 1}}));
    w.run(3);
    CHECK(s.screen == Screen::Trivia && s.trivia.iceLayers == 10 && s.trivia.paintLayers == 2 && s.trivia.bombOwner.size() == 6);
    cl.chooseAnswer(2);
    CHECK(s.screen == Screen::Trivia);      // still covered
    cl.tapIce(2);
    CHECK(s.trivia.ice[2] == 10 && s.trivia.bits.size() == 4);      // gloop first, then ice
    for (int i = 0; i < 12 && s.trivia.paint[2]; ++i) cl.wipePaint(60, 700 + i % 4 * 90.f, 900, 700 + i % 4 * 90.f);
    for (int i = 0; i < 10; ++i) cl.tapIce(2);
    CHECK(s.trivia.ice[2] == 0 && s.trivia.paint[2] == 0);
    cl.touchBomb(0);
    CHECK(cl.inputBlocked());
    w.run(1.9);
    CHECK(cl.inputBlocked());
    w.run(0.2);
    CHECK(!cl.inputBlocked());
    cl.chooseAnswer(2);
    CHECK(s.screen == Screen::LookAtTv);
    w.run(3);
    const Json* t = sv.last("KnowledgeIsPower.ClientTriviaAnswer");
    CHECK(t && (*t)["ChosenAnswerDisplayIndex"].asInt() == 2 && (*t)["NumBombsExploded"].asInt() == 1);
    CHECK(t && (*t)["IceLayersClearedAnswer2"].asInt() == 10 && (*t)["PaintLayersClearedAnswer2"].asInt() == 2 && !(*t)["IceCleared"].asBool());

    // Finale: a wrong answer blocks for a second and is not sent.
    sv.send("KnowledgeIsPower.ServerBeginTriviaAnsweringPhase", trivia(5, 20));
    w.run(3);
    cl.chooseAnswer(1);
    CHECK(s.screen == Screen::Trivia && cl.inputBlocked() && s.trivia.wrongAnswers == 1);
    w.run(1.05);
    cl.chooseAnswer(1);
    CHECK(s.trivia.wrongAnswers == 1);
    cl.chooseAnswer(0);
    w.run(3);
    CHECK((*sv.last("KnowledgeIsPower.ClientTriviaAnswer"))["NumWrongAnswers"].asInt() == 1);
    CHECK(sv.count("KnowledgeIsPower.ClientTriviaAnswer") == 2);

    // Timeout with grace for a pressed answer, and pause.
    sv.send("KnowledgeIsPower.ServerBeginTriviaAnsweringPhase", trivia(1, 6));
    while (s.screen != Screen::Trivia) w.run(0.02);
    while (s.clock.elapsed < 5.5f) w.run(0.02);
    cl.beginAnswer(1);
    w.run(1);
    CHECK(s.screen == Screen::Trivia && s.clock.left() == 0);
    w.run(0.6);
    CHECK(s.screen == Screen::LookAtTv);
    w.run(3);
    CHECK((*sv.last("KnowledgeIsPower.ClientTriviaAnswer"))["ChosenAnswerDisplayIndex"].asInt() == -1);

    // Guesstimate, answered on request.
    sv.send("KnowledgeIsPower.ServerBeginGuesstimateAnsweringPhase", Json::object().set("QuestionDuration", 20.f)
        .set("MinimumValue", 0.f).set("MaximumValue", 100.f).set("Interval", 5.f));
    w.run(3);
    CHECK(s.screen == Screen::Guesstimate && s.guess.value == 50);
    cl.moveGuess(0.99f);
    sv.send("KnowledgeIsPower.ServerRequestGuesstimateAnswer", Json::object());
    w.run(3);
    CHECK(sv.last("KnowledgeIsPower.ClientGuesstimateAnswer") && (*sv.last("KnowledgeIsPower.ClientGuesstimateAnswer"))["ClientGuesstimateAnswerValue"].asFloat() == 100);

    // Sorting.
    Json items = Json::array();
    for (int i = 0; i < 3; ++i) items.push(Json::object().set("DisplayText", "x").set("AnswerID", "a" + std::to_string(i)).set("AnswerDirection", i % 2 + 1));
    sv.send("KnowledgeIsPower.ServerBeginSortingAnsweringPhase", Json::object().set("QuestionDuration", 20.f)
        .set("LeftBucketID", "L").set("RightBucketID", "R").set("SortingAnswers", items));
    w.run(3);
    for (int i = 0; i < 3; ++i) { cl.beginSort(); cl.dropSort(true); }
    w.run(3);
    const Json* so = sv.last("KnowledgeIsPower.ClientSortingAnswer");
    CHECK(so && (*so)["ClientSortingCorrectAnswerCount"].asInt() == 2 && (*so)["SortingAnswers"].items().size() == 3);

    // Linking: pairs 0-1, 2-3, 4-5 in the console's order; four tiles are visible.
    Json links = Json::array();
    for (int i = 0; i < 6; ++i)
        links.push(Json::object().set("DisplayText", "l").set("AnswerID", "l" + std::to_string(i)).set("MatchIndex", i ^ 1).set("Direction", i % 2 + 1));
    sv.send("KnowledgeIsPower.ServerBeginLinkingAnsweringPhase", Json::object().set("QuestionDuration", 30.f).set("LinkingAnswers", links));
    w.run(3);
    auto& tiles = s.linking.answers;
    CHECK(tiles[0].slot >= 0 && tiles[0].slot < 3 && tiles[1].slot >= 3 && tiles[3].slot >= 3 && tiles[4].slot == -1);
    cl.beginLink(0); cl.finishLink(3);
    CHECK(cl.inputBlocked());
    w.run(0.8);
    CHECK(!cl.inputBlocked() && tiles[4].slot == -1);
    cl.beginLink(0); cl.finishLink(1); w.run(0.55);
    CHECK(tiles[0].slot == -1 && tiles[4].slot >= 0 && tiles[4].slot < 3 && tiles[4].slot != tiles[2].slot && tiles[5].slot >= 3);
    cl.beginLink(3); cl.finishLink(2); w.run(0.55);
    cl.beginLink(4); cl.finishLink(5);
    w.run(3);
    const Json* li = sv.last("KnowledgeIsPower.ClientLinkingAnswer");
    CHECK(li && (*li)["ClientLinkingCorrectAnswerCount"].asInt() == 3 && (*li)["ClientAnswers"].items().size() == 4);

    // Power plays: "all others" fills targets by itself.
    Json targets = Json::array();
    targets.push(2); targets.push(4);
    Json pp = Json::array();
    pp.push(Json::object().set("DisplayIndex", 0).set("PowerType", 4).set("PowerTarget", 2).set("PowerPlayTargets", targets).set("TargetCount", 1));
    pp.push(Json::object().set("DisplayIndex", 1).set("PowerType", 5).set("PowerTarget", 5).set("PowerPlayTargets", targets).set("TargetCount", 2));
    sv.send("KnowledgeIsPower.ServerBeginPowerPlayPhase", Json::object().set("PowerPlays", pp).set("PowerPlayPlayers", Json::array()));
    w.run(3);
    cl.chooseAbility(0);
    cl.toggleTarget(3);
    CHECK(s.ability.targets.empty());
    cl.chooseAbility(1);
    cl.confirmAbility();
    w.run(3);
    const Json* po = sv.last("KnowledgeIsPower.ClientPowerPlayChoice");
    CHECK(po && (*po)["PowerPlaySlotIndex"].asInt() == 1 && (*po)["TargetSlotIndex"].items().size() == 2);

    // Category and power pick.
    Json cats = Json::array();
    for (int i = 0; i < 4; ++i) cats.push(Json::object().set("DisplayText", "c").set("DoorIndex", i * 3).set("ChoiceType", 1));
    sv.send("KnowledgeIsPower.ServerCategorySelectChoices", Json::object().set("CategoryChoices", cats));
    w.run(3);
    cl.chooseCategory(3);
    w.run(3);
    CHECK((*sv.last("KnowledgeIsPower.ClientCategorySelectChoice"))["ChosenCategoryIndex"].asInt() == 3);
    sv.send("KnowledgeIsPower.ServerBeginCategorySelectOverride", Json::object().set("DurationSeconds", 5.f).set("InitialCategorySelectChoice", "c").set("DoorIndex", 2));
    w.run(2);
    cl.pressOverrule();
    sv.send("KnowledgeIsPower.ServerStopCategorySelectOverride", Json::object());
    w.run(3);
    CHECK(s.category.choices.size() == 4 && s.category.choices[0].door == 1 && s.category.choices[3].door == 10);
    CHECK(s.overrule.category.door == 3);
    CHECK((*sv.last("KnowledgeIsPower.ClientStopCategorySelectOverrideResponse"))["OverrideSent"].asBool());

    // Start button must be held for two seconds.
    w.command(14, 0.5);
    w.run(3);
    cl.holdStart(true);
    w.run(1.5);
    CHECK(s.screen == Screen::Continue);
    w.run(0.6);
    CHECK(s.screen == Screen::Holding);

    // Resources, large image transfer.
    Json req = Json::array();
    req.push(Json::object().set("GUID", "img").set("Rqrmnt", 1));
    sv.send("ResourceRequirementsMessage", Json::object().set("Requirements", req));
    w.run(3);
    CHECK(sv.last("RequestResourceMessage") && !sv.last("AllResourcesReceivedMessage"));
    size_t imageSize = 0;
    cl.onImage = [&](const std::string& g, const wire::Bytes& d) { if (g == "img" && d[70000] == (uint8_t)(70000 * 7)) imageSize = d.size(); };
    sv.send("ImageResourceContentTransferMessage", Json::object().set("TransferID", 12).set("ImageGUID", "img").set("Acknowledge", true));
    wire::Bytes big(150000);
    for (size_t i = 0; i < big.size(); ++i) big[i] = (uint8_t)(i * 7);
    wire::Bytes framed{0xfa, 0x73, 0x6e, 0xdf, 0xb5, 0x3b, 0xcf, 0xe4};
    for (int v : {(int)big.size(), 12}) for (int i = 0; i < 4; ++i) framed.push_back((uint8_t)(v >> 8 * i));
    framed.insert(framed.end(), big.begin(), big.end());
    int id = -1;
    for (size_t o = 0; o < framed.size(); o += wire::kBigSplit, --id)
        sv.sendTransfer({id, wire::Bytes(framed.begin() + o, framed.begin() + std::min(framed.size(), o + wire::kBigSplit))});
    w.run(8);
    CHECK(imageSize == big.size());
    CHECK(sv.last("AcknowledgeContentTransferMessage") && sv.last("AllResourcesReceivedMessage"));

    // The player's own portrait is already here: nothing to request.
    int asked = sv.count("RequestResourceMessage"), before = sv.count("AllResourcesReceivedMessage");
    Json own = Json::array();
    own.push(Json::object().set("GUID", (*sv.last("ClientImageResourceContentTransferMessage"))["ImageGUID"].asString()).set("Rqrmnt", 1));
    sv.send("ResourceRequirementsMessage", Json::object().set("Requirements", own));
    w.run(3);
    CHECK(sv.count("RequestResourceMessage") == asked && sv.count("AllResourcesReceivedMessage") == before + 1);

    // Image data that overtakes its announcement still completes the requirements.
    int reports = sv.count("AllResourcesReceivedMessage");
    Json second = Json::array();
    second.push(Json::object().set("GUID", "img2").set("Rqrmnt", 1));
    sv.send("ResourceRequirementsMessage", Json::object().set("Requirements", second));
    sv.sendTransfer({13, wire::Bytes(500, 1)});
    sv.send("ImageResourceContentTransferMessage", Json::object().set("TransferID", 13).set("ImageGUID", "img2").set("Acknowledge", false));
    w.run(5);
    CHECK(sv.count("AllResourcesReceivedMessage") == reports + 1);

    // A silent console: warning first, then disconnected after 17 seconds.
    w.net.loss = 0;
    w.run(2);
    CHECK(w.link.good());
    sv.silent = true;
    w.run(4.5);     // the last heartbeat may already be a second old
    CHECK(w.link.good());
    w.run(2);
    CHECK(!w.link.good() && s.screen == Screen::Holding);
    w.run(10.5);
    CHECK(w.link.status() == ConnectionStatus::Failed && s.screen == Screen::Initial && s.popup.open);
}

static void testRefusal() {
    World w;
    w.server.answerJoin = false;
    w.client.connect(1);
    w.run(1);
    CHECK(w.client.state().popup.text == "GameFullPopupMessage");
    World v;
    v.server.silent = true;
    v.client.connect(1);
    v.run(9.9);
    CHECK(v.link.status() == ConnectionStatus::Trying);
    v.run(0.3);
    CHECK(v.link.status() == ConnectionStatus::Failed);
    World u;
    u.client.connect(1);
    u.run(1);
    u.server.send("InterfaceVersionMessage", Json::object().set("InterfaceVersion", "other"));
    u.run(2);
    CHECK(u.client.state().popup.text == "VersionDisparityPopupMessage" && u.link.status() == ConnectionStatus::NotTrying);
    CHECK(u.server.last("ClientDisconnectMessage"));
}

// The first player stays on the base ports; everything sent around that moment must arrive once.
static void testFirstSlot(int loss) {
    World w;
    w.net.loss = loss;
    w.client.connect(1);
    w.run(4);
    w.server.send("SessionStateMessage", Json::object().set("SessionID", 5));
    Json need = Json::array();
    need.push(Json::object().set("GUID", "a").set("Rqrmnt", 1));
    w.server.send("ResourceRequirementsMessage", Json::object().set("Requirements", need));
    w.server.send("AssignPlayerIDAndSlotMessage", Json::object().set("PlayerID", 1).set("SlotID", 0).set("UDPPortOffset", 0));
    w.command(31);
    w.run(8);
    CHECK(w.server.count("ClientRequestPlayerIDMessage") == 1 && w.server.count("RequestResourceMessage") == 1);
    CHECK(w.client.state().screen == Screen::NameEntry && w.server.count("DeviceInfoMessage") == 1);
}

// What a real PS4 sent right after AssignPlayerIDAndSlot: several messages in one envelope with id 35.
static void testBatch() {
    World w;
    w.join();
    std::vector<wire::Transfer> ts;
    for (Json m : {Json::object().set("TypeString", "ResourceRequirementsMessage").set("Requirements", Json::array()),
                   Json::object().set("TypeString", "ClientQuizCommandMessage").set("action", 31).set("time", 0.f)}) {
        std::string s = m.dump();
        ts.push_back({wire::kJsonTransferId, wire::Bytes(s.begin(), s.end())});
    }
    w.server.sendRaw(wire::makeBatch(35, {&ts[0], &ts[1]}));
    w.run(3);
    CHECK(w.client.state().screen == Screen::NameEntry);
    CHECK(w.server.count("AllResourcesReceivedMessage") == 1 && w.server.count("DeviceInfoMessage") == 1);
}

int main() {
    testFirstSlot(0);
    testFirstSlot(30);
    testBatch();
    testWire();
    testJson();
    testRules();
    testRefusal();
    testSweep();
    testSession(0);
    testSession(20);
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
