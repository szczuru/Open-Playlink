// Plays through the sequel and renders its screens to PPM files: screens_decades <asset root> <output directory> [fallback font] [language] [vita | gpu | vita-gpu]
#include "scripted_console.hpp"
#include "soft_gpu.hpp"
#include "test_camera.hpp"
#include "../core/ui.hpp"
#include "../platform/common/mixer.hpp"
#include "../platform/common/gpu_canvas.hpp"
#include "../platform/common/stdio_files.hpp"

#include <chrono>
#include <thread>

namespace kip {
struct UiProbe {
    enum Kind { Lock = Ui::LockTouch, Bug = Ui::BugTouch, Zip = Ui::ZipHead, Word = Ui::OrderWord, Key = Ui::LetterKey, Odd = Ui::OddAnswer,
                Avatar = Ui::Character, Next = Ui::CharacterNext, Ok = Ui::Confirm, Door = Ui::CategoryDoor, Card = Ui::AbilityCard, Goal = Ui::Target,
                Fire = Ui::AbilityConfirm, Go = Ui::Continue, Bomb = Ui::BombTouch };
    static bool find(const Ui& u, int kind, int index, float& x, float& y) {
        for (auto& r : u.regions_) if (r.kind == kind && r.index == index) { x = r.r.x + r.r.w / 2; y = r.r.y + r.r.h / 2; return true; }
        return false;
    }
    static int front(const Ui& u) { return u.frontFace(false); }
    static float prism(const Ui& u) { return u.prism_; }
};
}

struct Host : IHost {
    void requestText(const std::string&, const std::string&, int, bool) override {}
    void quit() override {}
    void setLanguage(const std::string&) override {}
    void takePhoto() override { if (photos) photos->take(); }
    void clearPhoto() override { if (photos) photos->clear(); }
    PhotoBooth* photos = nullptr;
};

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    StdioFiles files(argv[1]);
    Assets assets(files);
    assets.load(argc > 4 ? argv[4] : "pl");
    const bool vita = argc > 5 && !strncmp(argv[5], "vita", 4), chip = argc > 5 && strstr(argv[5], "gpu");
    const int W = vita ? 960 : 1280, H = vita ? 540 : 720;
    std::vector<uint32_t> px(W * H);
    SoftGpu gpu(px, W, H);
    std::unique_ptr<SoftCanvas> made;
    if (chip) {
        auto c = std::make_unique<GpuCanvas>(assets, W, H, gpu);
        if (strstr(argv[5], "slow")) c->makeBudget = 0.001;         // e.g. vita-gpu-slow: hardly any time for new pictures in a frame
        made = std::move(c);
    }
    else made = std::make_unique<SoftCanvas>(assets, W, H);
    SoftCanvas& canvas = *made;
    if (vita) { canvas.imageBudget = 160u << 20; canvas.sheetBudget = 24u << 20; }
    canvas.parallel = [](int parts, const std::function<void(int)>& work) {
        std::vector<std::thread> t;
        for (int i = 1; i < parts; ++i) t.emplace_back(work, i);
        work(0);
        for (auto& x : t) x.join();
    };
    canvas.loadFonts();
    wire::Bytes font;
    if (argc > 3 && StdioFiles("").read(argv[3], font)) canvas.addFallbackFont(font.data(), font.size());
    canvas.setTarget(px.data(), W);
    Mixer mixer(assets);
    World w;
    Port discoveryPort{w.net};
    Discovery discovery(discoveryPort);
    Host host;
    Ui ui(w.client, assets, discovery, host);
    std::map<std::string, int> sounds;
    w.client.portrait = [&] { return canvas.jpeg(512, [&](ICanvas& c) { ui.drawOwnPortrait(c, 512); }); };
    w.client.sound = [&](const char* e) { mixer.play(e); ++sounds[e]; };
    const auto& s = w.client.state();

    double worst = 0, sum = 0;
    int frames = 0;
    size_t vertices = 0;
    double filled = 0;
    auto frame = [&](bool blind) {
        gpu.blind = blind;
        const auto t = std::chrono::steady_clock::now();
        gpu.begin(); canvas.trim(); ui.draw(canvas); canvas.finish();
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
        gpu.blind = false;
        if (blind || !chip) { worst = std::max(worst, ms); sum += ms; ++frames; }
        vertices = std::max(vertices, gpu.vertices);
        filled = std::max(filled, gpu.filled / double(W * H));
    };
    auto run = [&](double seconds) {
        for (double end = w.now + seconds; w.now < end;) { w.run(1 / 60.0); ui.update(w.now); if (chip) frame(true); }
        if (!chip) frame(false);
    };
    auto shot = [&](const char* name) {
        frame(chip);
        if (chip) frame(false);
        if (FILE* f = fopen((std::string(argv[2]) + "/" + name + ".ppm").c_str(), "wb")) {
            fprintf(f, "P6 %d %d 255\n", W, H);
            std::vector<uint8_t> rgb;
            for (uint32_t p : px) for (int k : {0, 8, 16}) rgb.push_back((uint8_t)(p >> k));
            fwrite(rgb.data(), 1, rgb.size(), f);
            fclose(f);
        }
        printf("%-14s %6zu vertices, %.1f screens of pixels, processor: worst %.1f, mean %.2f ms\n", name, vertices, filled, worst, frames ? sum / frames : 0);
        worst = sum = filled = 0; frames = 0; vertices = 0;
    };
    auto at = [&](int kind, int index, float& x, float& y) {
        frame(chip);
        const bool found = UiProbe::find(ui, kind, index, x, y);
        if (!found) { printf("no region %d %d\n", kind, index); CHECK(found); }
        return found;
    };
    auto tap = [&](int kind, int index) { float x, y; if (at(kind, index, x, y)) { ui.down(1, x, y); ui.up(1, x, y); } };
    auto ask = [&](std::vector<std::pair<int, int>> powers, float seconds = 30) { w.server.send("KnowledgeIsPower.ServerBeginTriviaAnsweringPhase", trivia(1, seconds, powers)); };
    auto rest = [&] { w.command(1); run(1); };

    run(0.5);
    shot("01_initial");
    w.join();
    run(1);
    shot("02_joined");
    w.command(31);
    run(2);
    shot("03_name");
    ui.entered("Żółw");
    run(2);
    
    w.client.selectAvatar(kTestAvatar);
    run(0.5);
    shot("04_avatar");
    tap(UiProbe::Next, 0);
    run(1);
    const Json* r = w.server.last("KnowledgeIsPower.ClientRequestAvatarMessage");
    CHECK(r && (*r)["AvatarID"].asString() == kTestAvatar);
    if (!r) return 1;
    w.server.send("KnowledgeIsPower.ServerAvatarRequestResponseMessage",
        Json::object().set("RequestID", (*r)["RequestID"].asString()).set("AvatarID", kTestAvatar).set("Available", true));
    run(1);
    shot("05_confirm");
    tap(UiProbe::Ok, 0);
    run(3);
    CHECK(w.server.last("ClientPlayerProfileMessage") && w.server.images.size() == 1);
    CHECK(w.server.last("KnowledgeIsPower.ClientToServerTimeSyncMessage"));

    w.server.send("KnowledgeIsPower.ServerRoomMessage", Json::object().set("Room", 34).set("RoundType", 1));
    w.command(4);
    run(1);
    shot("06_continue");
    tap(UiProbe::Go, 0);
    w.command(1);
    run(1);
    shot("07_holding");

    Json cats = Json::array();
    const char* c[] = {"Lata 80.", "Kosmos", "Kuchnia świata", "Rekordy"};
    for (int i = 0; i < 4; ++i) cats.push(Json::object().set("DisplayText", c[i]).set("DoorIndex", i).set("ChoiceType", 1));
    w.server.send("KnowledgeIsPower.ServerCategorySelectChoices", Json::object().set("CategoryChoices", cats).set("HeaderText", "?"));
    run(1.2);
    shot("08_category");
    tap(UiProbe::Door, 1);
    run(1);
    CHECK(w.server.last("KnowledgeIsPower.ClientCategorySelectChoice"));
    shot("09_look_at_tv");

    Json players = Json::array(), targets = Json::array(), plays = Json::array();
    const char* names[] = {"Ala", "Żółw", "Olek", "Ewa"};
    for (int i = 0; i < 4; ++i)
        players.push(Json::object().set("SlotIndex", i).set("Name", names[i]).set("Self", i == 1).set("Away", i == 3)
            .set("Colour", Json::object().set("r", 60 + 50 * i).set("g", 200 - 40 * i).set("b", 90 + 30 * i).set("a", 255)));
    for (int i : {0, 2, 3}) targets.push(i);
    const std::vector<int> types[] = {{kLockdown}, {kZip, kBug}, {kLetterScatter}};
    for (int i = 0; i < 3; ++i) {
        Json t = Json::array();
        for (int k : types[i]) t.push(k);
        plays.push(Json::object().set("DisplayIndex", i).set("PowerTypes", t).set("PowerTarget", 2).set("PowerPlayTargets", targets).set("TargetCount", 1).set("New", i == 2));
    }
    w.server.send("KnowledgeIsPower.ServerBeginPowerPlayPhase", Json::object().set("PowerPlays", plays).set("PowerPlayPlayers", players).set("RoundType", 1));
    run(1.5);
    shot("10_power");
    tap(UiProbe::Card, 1);
    run(0.3);
    CHECK(s.ability.chosen == 1 && s.ability.abilities[1].second == kBug);
    shot("11_target");
    tap(UiProbe::Goal, 2);
    tap(UiProbe::Fire, 0);
    run(1);
    const Json* po = w.server.last("KnowledgeIsPower.ClientPowerPlayChoice");
    CHECK(po && (*po)["PowerPlaySlotIndex"].asInt() == 1 && (*po)["TargetSlotIndex"].items().size() == 1);

    // Power plays against the player, then a question that starts by the console's clock.
    w.command(1);
    run(0.5);
    Json before = Json::array();
    for (int t : {(int)kBomb, (int)kZip}) before.push(Json::object().set("PowerType", t).set("Count", 1));
    w.server.send("KnowledgeIsPower.ServerAwaitTriviaAnsweringPhaseMessage", Json::object().set("PowerPlays", before));
    run(0.8);
    CHECK(s.before.size() == 2);
    shot("12_before");
    w.server.send("KnowledgeIsPower.ServerToClientTimeSyncMessage", Json::object().set("clientSentTick", std::floor(w.now * 1e7)).set("serverSentTick", 5e12));
    run(0.5);
    const double sent = 5e12 + 0.5e7;
    w.server.send("KnowledgeIsPower.ServerBeginTriviaAnsweringPhase", trivia(1, 30).set("serverTick", sent));
    run(0.6);
    CHECK(s.screen != Screen::Trivia);
    run(1);
    CHECK(s.screen == Screen::Trivia && s.before.empty());
    run(1);
    shot("13_trivia");
    w.client.chooseAnswer(0);
    run(1);
    const Json* ta = w.server.last("KnowledgeIsPower.ClientTriviaAnswer");
    CHECK(ta && (*ta)["ChosenAnswerDisplayIndex"].asInt() == 0 && !(*ta)["IndividualPaintSplatsCleared"].asBool());

    // Locks: nothing below them reacts, all of them have to be opened.
    ask({{kLockdown, 5}});
    run(1.5);
    CHECK(s.trivia.locks.size() == 7 && s.trivia.locked());
    shot("14_locks");
    w.client.chooseAnswer(0);
    CHECK(!s.sent && s.trivia.wrongAnswers == 0 && s.screen == Screen::Trivia);
    for (int i = 0; i < 7; ++i) { tap(UiProbe::Lock, i); run(0.2); if (i == 3) shot("15_locks_open"); }
    CHECK(!s.trivia.locked() && sounds["POWER_PLAY_LOCKDOWN_CLICK"] == 7);
    run(1);
    w.client.beginAnswer(0);
    w.client.chooseAnswer(0);
    run(1);
    CHECK(s.screen != Screen::Trivia);

    ask({{kBug, 3}});
    run(1.5);
    CHECK(s.trivia.bug.steps == 4 && s.trivia.bugged());
    shot("16_bug");
    for (int i = 0; i < 4; ++i) {
        for (int k = 1; k < 4; ++k) if (k < (int)s.trivia.bug.path.size()) CHECK(s.trivia.bug.path[k] != s.trivia.bug.path[k - 1]);
        tap(UiProbe::Bug, 0);
        if (i == 0) { run(0.05); shot("17_bug_runs"); }
        run(0.6);
    }
    CHECK(!s.trivia.bugged());
    w.client.chooseAnswer(0);
    run(1);

    for (int level = 1; level <= 5; ++level) {
        ask({{kZip, level}});
        run(1.2);
        CHECK(s.trivia.zips.size() == 4);
        w.client.chooseAnswer(0);
        CHECK(!s.sent);
        for (int i = 0; i < 4; ++i) {
            float x, y, ax, ay;
            if (!at(UiProbe::Zip, i, x, y)) break;
            rules::zipAcross(s.trivia.zips[i].direction, ax, ay);
            const float share = i == 0 ? 0.1f : i == 1 ? 0.5f : i == 2 ? 0.7f : 1.02f;
            ui.down(1, x, y);
            ui.move(1, x + 2 * ax * share * rules::kUnit, y - 2 * ay * share * rules::kUnit);
            CHECK(std::fabs(s.trivia.zips[i].share - std::min(1.f, share)) < 0.02f);
            if (i == 2) shot(("18_zip_" + std::to_string(level)).c_str());
            ui.up(1, x + 2 * ax * share * rules::kUnit, y - 2 * ay * share * rules::kUnit);
        }
        run(1);
        // A short pull falls back, a long one opens by itself.
        CHECK(s.trivia.zips[0].share < 0.02f && !s.trivia.zips[0].open && s.trivia.zips[1].open && s.trivia.zips[2].open && s.trivia.zips[3].open);
        rest();
    }

    ask({{kLetterScatter, 4}, {kDisco, 4}});
    run(2);
    shot("19_disco");
    rest();
    ask({{kLetterScatter, 5}, {kFreeze, 1}});
    run(2);
    for (int i = 0; i < 5; ++i) w.client.tapIce(1);
    run(0.6);
    shot("20_scatter");
    rest();
    ask({{kFiftyFifty, 1}});
    run(1.5);
    CHECK(!s.trivia.hidden[0] && s.trivia.hidden[1] && s.trivia.hidden[2] && !s.trivia.hidden[3]);
    w.client.chooseAnswer(1);
    CHECK(!s.sent);
    shot("21_fifty");
    rest();
    ask({{kPaint, 1}, {kBomb, 1}});
    run(1.5);
    CHECK(s.trivia.bombOwner.size() == 6);
    shot("22_gloop");
    rest();

    // Challenges.
    auto rounds = [&](const char* type, const char* list, Json all, Json m) { w.server.send((std::string("KnowledgeIsPower.") + type).c_str(), m.set("ChallengeId", "C").set("QuestionDuration", 40.f).set(list, all)); };
    w.server.send("KnowledgeIsPower.ServerRoomMessage", Json::object().set("Room", 18).set("RoundType", 7));
    Json all = Json::array();
    for (auto& words : std::vector<std::vector<const char*>>{{"Powrót", "do", "przyszłości"}, {"Gwiezdne", "wojny", "nowa", "nadzieja"}}) {
        Json list = Json::array();
        for (auto* x : words) list.push(std::string(x));
        all.push(Json::object().set("WordsInCorrectOrder", list).set("LayoutId", 0));
    }
    rounds("ServerBeginOrderingAnsweringPhase", "OrderingAnswerData", all, Json::object().set("QuestionText", "Filmy"));
    run(2);
    CHECK(s.screen == Screen::Ordering && s.ordering.rounds == 2);
    float x, y, x2, y2;
    if (at(UiProbe::Word, 0, x, y) && at(UiProbe::Word, 1, x2, y2)) {
        ui.down(1, x, y); ui.move(1, x2, y2);
        for (int i = 0; i <= 40; ++i) { const float k = i / 40.f; ui.move(1, x + (x2 - x) * k, y + (y2 - y) * k + 90 * std::sin(k * 6.28f)); run(0.017); }
        ui.move(1, (x2 * 2 + 960) / 3, (y2 * 2 + 540) / 3);
        CHECK(s.ordering.linked.size() == 2);
        shot("23_ordering");
        ui.up(1, 960, 20);
        CHECK(s.ordering.linked.empty());
    }
    if (at(UiProbe::Word, 2, x, y)) { ui.down(1, x, y); run(0.05); CHECK(s.ordering.blockedUntil > 0 && !s.ordering.lastCorrect); shot("24_ordering_no"); ui.up(1, x, y); }
    run(0.5);
    for (int round = 0; round < 2; ++round) {
        for (int i = 0; i < 3 + round; ++i) if (at(UiProbe::Word, i, x, y)) { if (i) ui.move(1, x, y); else ui.down(1, x, y); }
        run(0.2);
        if (!round) shot("25_ordering_yes");
        ui.up(1, x, y);
        CHECK(s.ordering.score == round + 1);
        run(1);
    }
    const Json* o = w.server.last("KnowledgeIsPower.ClientToServerOrderingAnswer");
    CHECK(o && (*o)["ClientOrderingCorrectAnswerCount"].asInt() == 2 && w.server.count("KnowledgeIsPower.ClientToServerOngoingChallengeMessage") == 2);
    CHECK(s.screen == Screen::LookAtTv);

    rest();
    w.server.send("KnowledgeIsPower.ServerRoomMessage", Json::object().set("Room", 19).set("RoundType", 8));
    all = Json::array();
    all.push(Json::object().set("answerInfo", "BACK STREET BOYS").set("finalDisplay", "BACK STREET BOYS").set("correct", "B").set("letters", "ABKSŻ"));
    all.push(Json::object().set("answerInfo", "MADONNA").set("finalDisplay", "MADONNA").set("correct", "N").set("letters", "NMPRT"));
    rounds("ServerBeginMissingLetterAnsweringPhase", "MissingLetterAnswerData", all, Json::object().set("Question", "Zespoły"));
    run(1.5);
    shot("26_letters");
    if (at(UiProbe::Key, 1, x, y)) { ui.down(1, x, y); run(0.4); shot("27_letters_held"); ui.up(1, 960, 60); CHECK(s.letters.score == 0 && s.letters.held < 0); }
    tap(UiProbe::Key, 0);
    run(0.2);
    CHECK(s.letters.locked[0] && s.letters.blockedUntil > 0);
    shot("28_letters_no");
    run(1.2);
    tap(UiProbe::Key, 1);
    run(0.2);
    shot("29_letters_yes");
    run(1);
    tap(UiProbe::Key, 0);
    run(1.5);
    const Json* l = w.server.last("KnowledgeIsPower.PrototypeClientToServerMissingLetterAnswer");
    CHECK(l && (*l)["ClientMissingLetterCorrectAnswerCount"].asInt() == 2);

    rest();
    w.server.send("KnowledgeIsPower.ServerRoomMessage", Json::object().set("Room", 20).set("RoundType", 9));
    all = Json::array();
    for (int k = 0; k < 2; ++k) {
        Json bad = Json::array();
        for (auto* v : {"Pac-Man", "Tetris", "Donkey Kong"}) bad.push(std::string(v));
        all.push(Json::object().set("CorrectInfo", "").set("IncorrectInfo", "").set("CorrectAnswer", "Titanic").set("IncorrectAnswers", bad));
    }
    rounds("ServerBeginEliminatingAnsweringPhase", "EliminatingAnswerData", all, Json::object().set("QuestionText", "Gry wideo"));
    run(1.5);
    shot("30_odd");
    const int odd = s.odd.all.empty() ? 0 : s.odd.all[0].odd;
    tap(UiProbe::Odd, (odd + 1) % 4);
    run(0.3);
    CHECK(s.odd.blockedUntil > 0 && !s.odd.lastCorrect && s.odd.locked[(odd + 1) % 4]);
    shot("31_odd_no");
    run(1.5);
    tap(UiProbe::Odd, odd);
    run(0.2);
    shot("32_odd_yes");
    run(0.6);
    shot("33_odd_next");
    run(1);
    tap(UiProbe::Odd, s.odd.all.size() > 1 ? s.odd.all[1].odd : 0);
    run(2);
    const Json* e = w.server.last("KnowledgeIsPower.ClientToServerEliminatingAnswer");
    CHECK(e && (*e)["AnswerCount"].asInt() == 2);

    rest();
    w.server.send("KnowledgeIsPower.ServerRoomMessage", Json::object().set("Room", 21).set("RoundType", 10));
    all = Json::array();
    const char* pairs[7][2] = {{"Upadek muru berlińskiego", "1989"}, {"Czarnobyl", "1986"}, {"Lądowanie na Księżycu", "1969"}, {"Euro", "2002"},
                               {"Titanic", "1912"}, {"Woodstock", "1969 r."}, {"Pierwszy iPhone", "2007"}};
    for (auto& p : pairs) all.push(Json::object().set("QuestionText", std::string(p[0])).set("AnswerText", std::string(p[1])));
    Json dummies = Json::array();
    for (auto* v : {"1955", "1977", "1994", "2010", "1901"}) dummies.push(std::string(v));
    rounds("ServerBeginMatchingAnsweringPhase", "MatchingData", all, Json::object().set("DummyAnswerData", dummies));
    run(1.5);
    CHECK(s.matching.rounds == 7 && s.matching.dummies.size() == 4);
    for (int f = 0; f < 5; ++f) CHECK(!s.matching.answer(f).empty());
    shot("34_matching");
    ui.down(1, 960, 560); ui.move(1, 760, 560);
    shot("35_matching_turn");
    ui.up(1, 760, 560);
    run(0.8);
    CHECK(std::fabs(std::remainder(UiProbe::prism(ui), 72.f)) < 0.01f);
    const int wrong = (s.matching.all[0].face + 1) % 5;
    w.client.chooseFace(wrong);
    run(0.3);
    CHECK(s.matching.locked[wrong]);
    shot("36_matching_no");
    run(2);
    for (int k = 0; k < 7; ++k) {
        for (int turns = 0; turns < 6 && UiProbe::front(ui) != s.matching.all[s.matching.current].face; ++turns) {
            ui.down(1, 1100, 560); run(0.02); ui.move(1, 1100 - 0.7f * 458 * rules::kUnit, 560); run(0.3); ui.up(1, 1100 - 0.7f * 458 * rules::kUnit, 560); run(0.4);
        }
        ui.down(1, 960, 530); ui.up(1, 960, 530);
        CHECK(s.matching.score == k + 1);
        run(0.25);
        if (!k) shot("37_matching_yes");
        run(0.8);
    }
    const Json* a = w.server.last("KnowledgeIsPower.ClientToServerMatchingAnswer");
    CHECK(a && (*a)["AnswerCount"].asInt() == 7);

    // Those of the first game, with the pictures of the second.
    rest();
    Json items = Json::array();
    for (int i = 0; i < 3; ++i) items.push(Json::object().set("DisplayText", std::string(names[i])).set("AnswerID", std::string(names[i])).set("AnswerDirection", i == 1 ? 2 : 1));
    w.server.send("KnowledgeIsPower.ServerBeginSortingAnsweringPhase", Json::object().set("QuestionText", "?").set("QuestionDuration", 20.f)
        .set("LeftBucketLabel", "Lewo").set("LeftBucketID", "L").set("RightBucketLabel", "Prawo").set("RightBucketID", "R").set("SortingAnswers", items));
    run(1.5);
    shot("38_sorting");
    rest();
    Json links = Json::array();
    const char* li[] = {"Francja", "Paryż", "Polska", "Warszawa", "Czechy", "Praga"};
    for (int i = 0; i < 6; ++i) links.push(Json::object().set("DisplayText", std::string(li[i])).set("AnswerID", std::string(li[i])).set("MatchIndex", i ^ 1).set("Direction", i % 2 + 1));
    w.server.send("KnowledgeIsPower.ServerBeginLinkingAnsweringPhase", Json::object().set("QuestionText", "?").set("QuestionDuration", 30.f).set("LinkingAnswers", links));
    run(7);
    shot("39_linking");
    rest();
    w.server.send("KnowledgeIsPower.ServerBeginCategorySelectOverride", Json::object().set("DurationSeconds", 8.f).set("InitialCategorySelectChoice", "Kosmos").set("DoorIndex", 0));
    run(1);
    shot("40_overrule");
    rest();
    w.command(14);
    run(1);
    shot("41_start");
    w.command(1);
    run(0.5);
    w.server.send("ClientEndOfGameFactCommandMessage", Json::object().set("action", 32).set("FactNumber", 3));
    run(1);
    shot("42_fact");
    w.command(1);
    run(0.5);
    ui.menu();
    shot("43_menu");
    ui.menu();

    // The photo, and what the search finds.
    {
        World v;
        Port port{v.net};
        Discovery search(port);
        Host services;
        Ui second(v.client, assets, search, services);
        TestCamera camera;
        PhotoBooth photos(&camera, v.client, second, canvas, files);
        services.photos = &photos;
        v.client.portrait = [&] { return photos.portrait(); };
        auto step = [&](double seconds) {
            for (double e = v.now + seconds; v.now < e;) { v.run(1 / 60.0); second.update(v.now); photos.update(v.now); gpu.blind = v.now < e; gpu.begin(); canvas.trim(); second.draw(canvas); canvas.finish(); }
            gpu.blind = false;
        };
        auto save = [&](const char* name) {
            if (FILE* f = fopen((std::string(argv[2]) + "/" + name + ".ppm").c_str(), "wb")) {
                fprintf(f, "P6 %d %d 255\n", W, H);
                for (uint32_t p : px) { uint8_t b[3] = {(uint8_t)p, (uint8_t)(p >> 8), (uint8_t)(p >> 16)}; fwrite(b, 1, 3, f); }
                fclose(f);
            }
        };
        v.join();
        v.command(31);
        step(1.5);
        v.client.submitName("Ewa");
        step(0.1);
        v.client.selectAvatar(kTestAvatar);
        v.client.lockAvatar();
        step(1);
        if (const Json* q = v.server.last("KnowledgeIsPower.ClientRequestAvatarMessage"))
            v.server.send("KnowledgeIsPower.ServerAvatarRequestResponseMessage",
                Json::object().set("RequestID", (*q)["RequestID"].asString()).set("AvatarID", kTestAvatar).set("Available", true));
        step(1);
        CHECK(v.client.state().screen == Screen::Portrait && camera.on && second.feed);
        save("50_selfie");
        services.takePhoto();
        step(1);
        CHECK(!second.photo.empty() && !camera.on);
        save("51_taken");
        v.client.photoDone();
        step(0.5);
        save("52_confirm");
        v.client.confirmProfile();
        step(3);
        CHECK(v.server.images.size() == 1);
    }

    for (auto& k : sounds) if (assets.present()) {
        std::vector<int16_t> audio(48000);
        Mixer one(assets);
        one.play(k.first.c_str());
        one.mix(audio.data(), 24000);
        int loud = 0;
        for (int16_t v : audio) loud = std::max(loud, abs((int)v));
        if (loud < 100) printf("silent: %s\n", k.first.c_str());
    }
    if (chip) {
        printf("%d pictures made, at most %zu MB\n", gpu.created, gpu.most >> 20);
        CHECK(gpu.most <= (48u << 20));
        made.reset();
        CHECK(gpu.textures.empty());
    }
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
