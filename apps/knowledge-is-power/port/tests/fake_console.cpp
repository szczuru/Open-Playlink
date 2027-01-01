// A game on a pretended PS4, over the real network: one question of every kind, again and again, for a phone that is being tested.
// Knows one player only. Prints what the player did and how the connection held: fake_console [seconds]
#include "scripted_console.hpp"

#include <chrono>
#include <thread>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
using Length = int;
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>
using SOCKET = int;
using Length = socklen_t;
#endif

static SOCKET listenOn(int port) {
    SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons((uint16_t)port);
    if (bind(s, (sockaddr*)&a, sizeof a) < 0) { printf("port %d is taken\n", port); exit(1); }
#ifdef _WIN32
    u_long on = 1;
    ioctlsocket(s, FIONBIO, &on);
#else
    fcntl(s, F_SETFL, O_NONBLOCK);
#endif
    return s;
}

int main(int argc, char** argv) {
    const double most = argc > 1 ? atof(argv[1]) : 1e9;
#ifdef _WIN32
    WSADATA d;
    WSAStartup(MAKEWORD(2, 2), &d);
#endif
    setvbuf(stdout, nullptr, _IONBF, 0);
    Net net;
    Server server{net};
    const int search = 987, ports[3] = {9066, 9070, search};
    SOCKET sockets[3];
    for (int i = 0; i < 3; ++i) sockets[i] = listenOn(ports[i]);
    sockaddr_in player{};
    const auto t0 = std::chrono::steady_clock::now();
    auto clock = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
    double lastHeard = 0, gap = 0;
    auto pump = [&] {
        for (int i = 0; i < 3; ++i) for (;;) {
            char b[2048];
            sockaddr_in from{};
            Length n = sizeof from;
            const int got = (int)recvfrom(sockets[i], b, sizeof b, 0, (sockaddr*)&from, &n);
            if (got <= 0) break;
            if (ports[i] == search) {
                const char reply[] = "HTTP/1.1 200 Ok\nhost-id:1\nhost-type:PS4\nhost-name:PS4 testowe\nrunning-app-name:KIP\n";
                sendto(sockets[i], reply, sizeof reply - 1, 0, (sockaddr*)&from, n);
                continue;
            }
            if (lastHeard > 0) gap = std::max(gap, clock() - lastHeard);
            lastHeard = clock();
            player = from;
            net.toServer.push_back({ports[i], wire::Bytes(b, b + got)});
        }
        server.tick(clock());
        for (; !net.toClient.empty(); net.toClient.pop_front()) {
            auto& p = net.toClient.front();
            player.sin_port = htons((uint16_t)p.port);
            sendto(sockets[server.offset ? 1 : 0], (const char*)p.data.data(), (int)p.data.size(), 0, (sockaddr*)&player, sizeof player);
        }
    };
    auto waitFor = [&](const char* name, double seconds, auto done) {
        for (const double end = clock() + seconds; clock() < end;) {
            if (clock() > most) { printf("longest silence of the player: %.2f s\n%d problems\n", gap, failures); exit(failures != 0); }
            pump();
            if (done()) { printf("%7.1f %s: done\n", clock(), name); return true; }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        printf("%7.1f %s: time is up\n", clock(), name);
        return false;
    };
    auto rest = [&](double s) { const double end = clock() + s; while (clock() < end) { pump(); std::this_thread::sleep_for(std::chrono::milliseconds(2)); } };
    auto message = [&](const char* type, double seconds) {
        const int before = server.count(type);
        const bool ok = waitFor(type, seconds, [&] { return server.count(type) > before; });
        rest(1.5);
        return ok;
    };
    auto command = [&](int action) { server.send("ClientQuizCommandMessage", Json::object().set("action", action).set("time", 0.f)); };

    printf("waiting for a player\n");
    CHECK(waitFor("join", 1e9, [&] { return !server.uid.empty(); }));
    server.send("InterfaceVersionMessage", Json::object().set("InterfaceVersion", kInterfaceVersion));
    server.send("SessionStateMessage", Json::object().set("SessionID", 5));
    CHECK(message("ClientRequestPlayerIDMessage", 10));
    server.send("AssignPlayerIDAndSlotMessage", Json::object().set("PlayerID", 3).set("SlotID", 1).set("UDPPortOffset", 4));
    rest(1);
    server.offset = 4;
    rest(4);
    command(31);
    if (message("KnowledgeIsPower.ClientRequestAvatarMessage", 60)) {
        const Json r = *server.last("KnowledgeIsPower.ClientRequestAvatarMessage");
        server.send("KnowledgeIsPower.ServerAvatarRequestResponseMessage", Json::object().set("RequestID", r["RequestID"].asString()).set("AvatarID", r["AvatarID"].asString()).set("Available", true));
    }
    CHECK(message("ClientPlayerProfileMessage", 60));
    CHECK(waitFor("portrait", 30, [&] { return !server.images.empty(); }));
    for (auto& i : server.images) if (FILE* f = fopen("portrait.jpg", "wb")) { fwrite(i.second.data(), 1, i.second.size(), f); fclose(f); }
    command(1);
    rest(4);

    Json players = Json::array(), cats = Json::array();
    const char* names[] = {"Ala", "Żółwik", "Olek", "Ewa", "Jan", "Ula"};
    for (int i = 0; i < 6; ++i)
        players.push(Json::object().set("SlotIndex", i).set("Name", names[i]).set("Self", i == 1).set("Away", i == 3)
            .set("Colour", Json::object().set("r", 60 + 30 * i).set("g", 200 - 30 * i).set("b", 90 + 25 * i).set("a", 255)));
    const char* c[] = {"Potwory morskie", "Kosmos", "Kuchnia świata", "Rekordy"};
    for (int i = 0; i < 4; ++i) cats.push(Json::object().set("DisplayText", c[i]).set("DoorIndex", i * 3).set("ChoiceType", 1));
    auto tint = [](float r, float g, float b) { return Json::object().set("r", r).set("g", g).set("b", b).set("a", 1.f); };
    for (;;) {
        server.send("KnowledgeIsPower.ServerCategorySelectChoices", Json::object().set("CategoryChoices", cats).set("BackgroundTint", tint(0.2f, 0.43f, 0.78f))
            .set("PrimaryTint", tint(0.32f, 0.58f, 0.9f)).set("SecondaryTint", tint(0.34f, 0.68f, 0.94f)));
        CHECK(message("KnowledgeIsPower.ClientCategorySelectChoice", 15));
        Json targets = Json::array(), powers = Json::array();
        for (int i = 0; i < 6; ++i) if (i != 1) targets.push(i);
        const int types[] = {kFreeze, kPaintConceal, kFreezeBomb};
        for (int i = 0; i < 3; ++i)
            powers.push(Json::object().set("DisplayIndex", i).set("PowerType", types[i]).set("PowerTarget", 2).set("PowerPlayTargets", targets).set("TargetCount", 1).set("New", i == 1));
        server.send("KnowledgeIsPower.ServerBeginPowerPlayPhase", Json::object().set("PowerPlays", powers).set("PowerPlayPlayers", players));
        CHECK(message("KnowledgeIsPower.ClientPowerPlayChoice", 20));
        command(1);
        rest(2);
        for (const auto& effect : std::vector<std::vector<std::pair<int, int>>>{{}, {{kFreeze, 1}, {kBomb, 1}}, {{kPaintConceal, 2}}}) {
            server.send("KnowledgeIsPower.ServerBeginTriviaAnsweringPhase", trivia(1, 25, effect));
            CHECK(message("KnowledgeIsPower.ClientTriviaAnswer", 32));
        }
        server.send("KnowledgeIsPower.ServerBeginGuesstimateAnsweringPhase", Json::object().set("QuestionText", "Ile kilometrów ma Wisła?")
            .set("QuestionDuration", 20.f).set("MinimumValue", 500.f).set("MaximumValue", 1500.f).set("Interval", 10.f).set("Unit", "km"));
        CHECK(message("KnowledgeIsPower.ClientGuesstimateAnswer", 25));
        Json items = Json::array(), links = Json::array();
        const char* so[] = {"Delfin", "Rekin wielorybi", "Orka", "Tuńczyk"};
        for (int i = 0; i < 4; ++i) items.push(Json::object().set("DisplayText", so[i]).set("AnswerID", so[i]).set("AnswerDirection", i % 2 + 1));
        server.send("KnowledgeIsPower.ServerBeginSortingAnsweringPhase", Json::object().set("QuestionText", "Ssak czy ryba?").set("QuestionDuration", 20.f)
            .set("LeftBucketLabel", "Ssak").set("LeftBucketID", "L").set("RightBucketLabel", "Ryba").set("RightBucketID", "R").set("SortingAnswers", items));
        CHECK(message("KnowledgeIsPower.ClientSortingAnswer", 25));
        const char* li[] = {"Francja", "Paryż", "Polska", "Warszawa", "Czechy", "Praga"};
        for (int i = 0; i < 6; ++i) links.push(Json::object().set("DisplayText", li[i]).set("AnswerID", li[i]).set("MatchIndex", i ^ 1).set("Direction", i % 2 + 1));
        server.send("KnowledgeIsPower.ServerBeginLinkingAnsweringPhase", Json::object().set("QuestionText", "Połącz kraj ze stolicą").set("QuestionDuration", 20.f).set("LinkingAnswers", links));
        CHECK(message("KnowledgeIsPower.ClientLinkingAnswer", 25));
        server.send("ClientEndOfGameFactCommandMessage", Json::object().set("action", 32).set("time", 0.f).set("FactNumber", 3));
        rest(6);
        command(14);
        rest(6);
    }
}
