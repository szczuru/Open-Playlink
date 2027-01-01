// Plays through the game on two screens, as on a New Nintendo 3DS, and saves pictures of both:
// screens_dual <asset root> <output directory> [language]
#include "scripted_console.hpp"
#include "soft_gpu.hpp"
#include "test_camera.hpp"
#include "ui_probe.hpp"
#include "../core/ui.hpp"
#include "../platform/common/gpu_canvas.hpp"
#include "../platform/common/stdio_files.hpp"

#include <chrono>

struct Host : IHost {
    void requestText(const std::string&, const std::string&, int, bool) override { ++asked; }
    void quit() override {}
    void setLanguage(const std::string& code) override { language = code; }
    void takePhoto() override { if (photos) photos->take(); }
    void clearPhoto() override { if (photos) photos->clear(); }
    std::string language;
    int asked = 0;
    PhotoBooth* photos = nullptr;
};

struct Found : IUdp {       // consoles that answer the search
    Port& game;
    std::vector<std::string> names;
    size_t next = 0;
    explicit Found(Port& p) : game(p) {}
    bool open(int) override { return true; }
    void close() override {}
    bool sendTo(uint32_t, int, const uint8_t*, int) override { next = 0; return true; }
    int receive(uint8_t* b, int, uint32_t& ip) override {
        if (next >= names.size()) return 0;
        const std::string r = "HTTP/1.1 200 Ok\nhost-id:1\nhost-type:PS4\nhost-name:" + names[next] + "\nrunning-app-name:Wiedza to Potęga\n";
        memcpy(b, r.data(), r.size());
        ip = 0x0A000001 + (uint32_t)next++;
        return (int)r.size();
    }
};

static constexpr int kHigh = 240, kWide[2] = {400, 320};

struct TwoScreens : SoftGpu {
    std::vector<uint32_t> shown[2];
    int now = 0;
    size_t cost[2][3] = {};
    TwoScreens(std::vector<uint32_t>& px) : SoftGpu(px, kWide[0], kHigh) {}
    int create(int tw, int th, const uint32_t* px, int stride) override {
        CHECK(tw <= 1024 && th <= 1024);        // the chip takes no larger ones
        return SoftGpu::create(tw, th, px, stride);
    }
    void screen(int i) override { now = i; w = kWide[i]; begin(); }
    void keep() {
        shown[now].assign(SoftGpu::screen.begin(), SoftGpu::screen.begin() + (size_t)w * h);
        cost[now][0] = calls; cost[now][1] = vertices; cost[now][2] = filled * 100 / ((size_t)w * h);
    }
};

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    StdioFiles files(argv[1]);
    Assets assets(files);
    const std::string language = argc > 3 ? argv[3] : "pl";
    assets.load(language);
    wire::Bytes layout;
    if (!assets.files().read("ui.json", layout)) { printf("needs the full assets\n"); return 0; }
    std::vector<uint32_t> px((size_t)kWide[0] * kHigh);
    TwoScreens gpu(px);
    {
    GpuCanvas canvas(assets, kWide[0], kHigh, gpu);
    canvas.imageBudget = 12u << 20;
    canvas.sheetBudget = 2u << 20;
    canvas.textureBudget = 20u << 20;
    canvas.loadFonts();
    canvas.setTarget(px.data(), kWide[0]);
    World w;
    Port searchPort{w.net};
    Found found(searchPort);
    Discovery discovery(found);
    Host host;
    Ui ui(w.client, assets, discovery, host);
    TestCamera camera;
    camera.live = Camera::kSize / 2;
    PhotoBooth photos(&camera, w.client, ui, canvas, files);
    host.photos = &photos;
    w.client.portrait = [&] { return photos.portrait(); };
    bool look = false;
    double most = 0;
    auto frame = [&] {
        gpu.blind = !look;
        canvas.trim();
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < 2; ++i) {
            gpu.screen(i);
            canvas.view(kWide[i]);
            if (i) ui.drawBottom(canvas); else ui.drawTop(canvas);
            canvas.finish();
            gpu.keep();
        }
        most = std::max(most, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    };
    auto run = [&](double seconds) {
        for (double end = w.now + seconds; w.now < end;) { w.run(1 / 30.0); ui.update(w.now); photos.update(w.now); frame(); }
    };
    auto shot = [&](const char* name) {
        frame();
        most = 0;
        frame();
        look = true;
        frame();
        look = false;
        printf("%-12s up %3zu calls %5zu vertices %3zu%%, down %3zu calls %5zu vertices %3zu%%, %zu MB, %.2f ms\n", name, gpu.cost[0][0], gpu.cost[0][1], gpu.cost[0][2],
               gpu.cost[1][0], gpu.cost[1][1], gpu.cost[1][2], gpu.bytes >> 20, most);
        CHECK(!UiProbe::awkward(ui, name));
        for (size_t i = 0; i < 2; ++i) CHECK(gpu.cost[i][1] < 24000);
        FILE* f = fopen((std::string(argv[2]) + "/" + name + ".ppm").c_str(), "wb");
        if (!f) return;
        fprintf(f, "P6 400 484 255\n");
        for (int y = 0; y < 484; ++y) for (int x = 0; x < 400; ++x) {
            uint32_t p = 0x202020;
            if (y < 240) p = gpu.shown[0][(size_t)y * 400 + x];
            else if (y >= 244 && x >= 40 && x < 360) p = gpu.shown[1][(size_t)(y - 244) * 320 + x - 40];
            const uint8_t c[3] = {(uint8_t)p, (uint8_t)(p >> 8), (uint8_t)(p >> 16)};
            fwrite(c, 1, 3, f);
        }
        fclose(f);
    };
    using P = UiProbe;
    auto at = [&](P::What what, int i, float& x, float& y) {
        frame();
        if (P::find(ui, what, i, x, y)) return true;
        printf("nothing to touch: %d/%d\n", (int)what, i);
        CHECK(false);
        return false;
    };
    auto tap = [&](P::What what, int i = -1) { float x, y; if (at(what, i, x, y)) { ui.down(1, x, y); ui.up(1, x, y); } };
    auto swipe = [&](P::What what, int i, float dx, float dy, const char* name = nullptr) {
        float x, y;
        if (!at(what, i, x, y)) return;
        ui.down(1, x, y);
        ui.move(1, x + dx / 2, y + dy / 2);
        ui.move(1, x + dx, y + dy);
        if (name) shot(name);
        ui.up(1, x + dx, y + dy);
    };
    const auto& s = w.client.state();

    run(0.2);
    shot("01_search");
    tap(P::OpenMenu);
    shot("02_menu");
    tap(P::OpenHelp);
    shot("03_help");
    tap(P::OpenAddress);
    shot("04_address");
    tap(P::EnterIp);
    CHECK(host.asked == 1);
    tap(P::PageBack);
    tap(P::PageBack);
    tap(P::OpenMenu);
    tap(P::LanguageMenu);
    shot("05_language");
    for (int i = 0; i < 21; ++i) { float x, y; CHECK(P::find(ui, P::Language, i, x, y)); }
    tap(P::Language, 0);
    CHECK(host.language == "pl");
    found.names = {"PS4 w salonie"};
    run(7);
    shot("06_found");
    found.names = {"PS4 w salonie", "PS4 Ani"};
    run(7);
    tap(P::OpenConsoles);
    shot("07_consoles");
    w.net.ip = 0x0A000002;
    w.server.answerJoin = false;
    tap(P::Join, 0);
    run(1);
    CHECK(s.popup.open);
    shot("08_full");
    tap(P::PopupClose);
    CHECK(!s.popup.open);
    w.server.answerJoin = true;
    run(0.1);
    tap(P::OpenConsoles);
    tap(P::Join, 0);
    run(1);
    w.handshake();
    CHECK(s.screen == Screen::JoinedGame);
    shot("09_joined");
    w.command(31);
    run(2);
    shot("10_noname");
    tap(P::EditName);
    CHECK(host.asked == 2);
    ui.entered("Żółwik");
    run(0.2);
    w.server.send("KnowledgeIsPower.ServerAvatarStatusMessage", Json::object().set("AvatarID", "GOFF").set("Available", false));
    run(0.5);
    ui.back();
    run(0.2);
    shot("11_name");
    tap(P::NameNext);
    run(0.5);
    shot("12_avatars");
    { float x, y; CHECK(!P::find(ui, P::Character, 5, x, y)); }
    auto choose = [&](int i, const char* id) {
        tap(P::Character, i);
        run(0.2);
        if (i == 4) shot("13_avatar");
        tap(P::CharacterNext);
        run(1);
        const Json* r = w.server.last("KnowledgeIsPower.ClientRequestAvatarMessage");
        CHECK(r && (*r)["AvatarID"].asString() == id);
        if (r) w.server.send("KnowledgeIsPower.ServerAvatarRequestResponseMessage", Json::object().set("RequestID", (*r)["RequestID"].asString()).set("AvatarID", id).set("Available", true));
        run(1);
    };
    choose(4, "COWGIRL");
    CHECK(s.screen == Screen::Portrait && camera.on && ui.feed);
    shot("14_camera");
    tap(P::Shoot);
    run(1);
    CHECK(!ui.photo.empty() && !camera.on);
    shot("15_photo");
    tap(P::Retake);
    run(0.5);
    CHECK(ui.photo.empty() && camera.on);
    tap(P::NoPhoto);
    run(0.3);
    CHECK(s.screen == Screen::ConfirmProfile && ui.photo.empty());
    shot("16_nophoto");
    ui.back();
    run(0.5);
    tap(P::Shoot);
    run(0.6);
    tap(P::PhotoNext);
    run(0.5);
    CHECK(s.screen == Screen::ConfirmProfile);
    shot("17_confirm");
    tap(P::Confirm);
    run(3);
    CHECK(w.server.last("ClientPlayerProfileMessage") && w.server.images.size() == 1);
    for (auto& i : w.server.images) CHECK(i.second.size() > 5000 && i.second[0] == 0xff && i.second[1] == 0xd8);
    w.command(1);
    run(1);
    shot("18_waiting");

    Json colour = Json::object().set("r", 240).set("g", 120).set("b", 30).set("a", 255), players = Json::array();
    const char* names[] = {"Ala", "Żółwik", "Olek", "Ewa", "Jan", "Ula"};
    auto crowd = [&](int count) {
        players = Json::array();
        for (int i = 0; i < count; ++i)
            players.push(Json::object().set("SlotIndex", i).set("Name", names[i]).set("Self", i == 1).set("Away", i == 3)
                .set("Colour", Json::object().set("r", 60 + 30 * i).set("g", 200 - 30 * i).set("b", 90 + 25 * i).set("a", 255)));
    };
    Json tint = Json::object().set("r", 0.2f).set("g", 0.43f).set("b", 0.78f).set("a", 1.f);
    Json tintA = Json::object().set("r", 0.32f).set("g", 0.58f).set("b", 0.9f).set("a", 1.f), tintB = Json::object().set("r", 0.34f).set("g", 0.68f).set("b", 0.94f).set("a", 1.f);
    Json cats = Json::array();
    const char* c[] = {"Potwory morskie", "Kosmos", "Kuchnia świata", "Rekordy"};
    for (int i = 0; i < 4; ++i) cats.push(Json::object().set("DisplayText", c[i]).set("DoorIndex", i * 3).set("ChoiceType", 1));
    w.server.send("KnowledgeIsPower.ServerCategorySelectChoices", Json::object().set("CategoryChoices", cats).set("BackgroundTint", tint).set("PrimaryTint", tintA).set("SecondaryTint", tintB));
    run(1);
    shot("20_category");
    tap(P::Door, 2);
    run(0.1);
    shot("21_chosen");
    run(1);
    const Json* door = w.server.last("KnowledgeIsPower.ClientCategorySelectChoice");
    CHECK(door);
    shot("22_tv");
    w.server.send("KnowledgeIsPower.ServerBeginCategorySelectOverride", Json::object().set("DurationSeconds", 8.f).set("InitialCategorySelectChoice", "Kosmos").set("DoorIndex", 2));
    run(1);
    shot("23_overrule");
    tap(P::PowerPick);
    CHECK(s.overrule.status == OverruleStatus::Attempting);
    shot("24_attempt");
    w.command(1);
    run(1);

    for (int count : {3, 4, 6}) {
        crowd(count);
        Json targets = Json::array(), pp = Json::array();
        for (int i = 0; i < count; ++i) if (i != 1) targets.push(i);
        const int types[] = {kFreeze, kPaintConceal, kFreezeBomb};
        for (int i = 0; i < 3; ++i)
            pp.push(Json::object().set("DisplayIndex", i).set("PowerType", types[i]).set("PowerTarget", 2).set("PowerPlayTargets", targets).set("TargetCount", 1).set("New", i == 1));
        w.server.send("KnowledgeIsPower.ServerBeginPowerPlayPhase", Json::object().set("PowerPlays", pp).set("PowerPlayPlayers", players));
        run(1);
        if (count == 3) shot("25_power");
        tap(P::Ability, 1);
        run(0.1);
        CHECK(s.ability.chosen == 1);
        tap(P::AbilityBack);
        CHECK(s.ability.chosen == -1);
        tap(P::Ability, 1);
        if (count == 4) shot("26_targets");
        tap(P::Target, count - 1);
        shot(count == 3 ? "27_target3" : count == 4 ? "27_target4" : "27_target6");
        tap(P::AbilityConfirm);
        run(1);
        const Json* po = w.server.last("KnowledgeIsPower.ClientPowerPlayChoice");
        CHECK(po && (*po)["PowerPlaySlotIndex"].asInt() == 1 && (*po)["TargetSlotIndex"].items().size() == 1);
        w.command(1);
        run(0.5);
    }

    w.server.send("KnowledgeIsPower.ServerBeginTriviaAnsweringPhase", trivia(1, 20));
    run(1);
    shot("30_trivia");
    tap(P::Answer, 3);
    run(1);
    const Json* ta = w.server.last("KnowledgeIsPower.ClientTriviaAnswer");
    CHECK(ta && (*ta)["ChosenAnswerDisplayIndex"].asInt() == 3);
    w.server.send("KnowledgeIsPower.ServerBeginTriviaAnsweringPhase", trivia(1, 20, {{kPaintConceal, 2}}));
    run(1);
    shot("31_gloop");
    ui.down(1, 60, 100);        // zigzag over the lower screen
    for (int y = 40; y < 1080; y += 90) { ui.move(1, 1420, (float)y); ui.move(1, 20, y + 45.f); }
    shot("32_wiped");
    for (int y = 20; y < 1080; y += 90) { ui.move(1, 1420, (float)y); ui.move(1, 20, y + 45.f); }
    ui.up(1, 20, 1070);
    CHECK(s.screen == Screen::Trivia);
    for (int p : s.trivia.paint) CHECK(p == 0);
    tap(P::Answer, 0);
    run(1);
    w.server.send("KnowledgeIsPower.ServerBeginTriviaAnsweringPhase", trivia(1, 20, {{kFreeze, 1}, {kBomb, 1}}));
    run(1.2);
    shot("33_ice_bombs");
    { int before = s.trivia.bombsTouched; tap(P::Bomb); CHECK(s.trivia.bombsTouched == before + 1); }
    shot("34_blown");
    run(3);
    for (int i = 0; i < 5; ++i) w.client.tapIce(0);
    CHECK(s.trivia.ice[0] == 0);
    w.client.chooseAnswer(0);
    run(1);
    Json finale = Json::object().set("QuestionID", "F").set("QuestionText", "Która z tych rzek jest najdłuższa?").set("QuestionDuration", 20.f)
        .set("Answers", trivia(1, 20)["Answers"]).set("RoundType", (int)kRoundFinal);
    w.server.send("KnowledgeIsPower.ServerBeginTriviaAnsweringPhase", finale);
    run(1);
    shot("35_finale");
    int wrong = 0;
    while (wrong < 3 && s.trivia.answers[wrong].correct) ++wrong;
    tap(P::Answer, wrong);
    run(0.2);
    CHECK(s.trivia.wrongAnswers == 1);
    shot("36_wrong");
    ui.menu();
    shot("37_menu");
    tap(P::MenuCancel);
    w.command(1);
    run(1);

    w.server.send("KnowledgeIsPower.ServerBeginGuesstimateAnsweringPhase", Json::object().set("QuestionText", "Ile kilometrów ma Wisła?")
        .set("QuestionDuration", 20.f).set("MinimumValue", 500.f).set("MaximumValue", 1500.f).set("Interval", 10.f).set("Unit", "km"));
    run(1);
    swipe(P::Slider, -1, 140, 0);
    CHECK(s.guess.value > 1060 && s.guess.value < 1200);
    const float value = s.guess.value;
    ui.nudge(1);
    CHECK(s.guess.value == value + 10);
    ui.nudge(-2);
    CHECK(s.guess.value == value - 10);
    shot("40_guess");
    tap(P::GuessConfirm);
    run(1);
    CHECK(w.server.last("KnowledgeIsPower.ClientGuesstimateAnswer"));

    Json items = Json::array();
    const char* so[] = {"Delfin", "Rekin wielorybi", "Orka"};
    for (int i = 0; i < 3; ++i) items.push(Json::object().set("DisplayText", so[i]).set("AnswerID", so[i]).set("AnswerDirection", i == 1 ? 2 : 1));
    w.server.send("KnowledgeIsPower.ServerBeginSortingAnsweringPhase", Json::object().set("QuestionText", "Ssak czy ryba?").set("QuestionDuration", 20.f)
        .set("LeftBucketLabel", "Ssak").set("LeftBucketID", "L").set("RightBucketLabel", "Ryba").set("RightBucketID", "R").set("SortingAnswers", items));
    run(1);
    shot("41_sorting");
    swipe(P::SortCard, -1, -330, 0);
    run(1);
    swipe(P::SortCard, -1, 330, 0, "42_swipe");
    CHECK(s.sorting.current == 2);
    run(0.3);
    shot("43_burst");
    swipe(P::SortCard, -1, -330, 0);
    run(1);
    CHECK(w.server.last("KnowledgeIsPower.ClientSortingAnswer"));

    Json links = Json::array();
    const char* li[] = {"Francja", "Paryż", "Polska", "Warszawa", "Czechy", "Praga"};
    for (int i = 0; i < 6; ++i) links.push(Json::object().set("DisplayText", li[i]).set("AnswerID", li[i]).set("MatchIndex", i ^ 1).set("Direction", i % 2 + 1));
    w.server.send("KnowledgeIsPower.ServerBeginLinkingAnsweringPhase", Json::object().set("QuestionText", "Połącz kraj ze stolicą").set("QuestionDuration", 30.f).set("LinkingAnswers", links));
    run(1);
    shot("44_linking");
    float x0, y0, x1, y1;
    if (at(P::LinkCard, 0, x0, y0) && at(P::LinkCard, 1, x1, y1)) swipe(P::LinkCard, 0, x1 - x0, y1 - y0, "45_link");
    CHECK(s.linking.records.size() == 1 && s.linking.records[0].correct);
    w.command(1);
    run(1);

    w.command(14);
    run(1);
    shot("50_start");
    if (at(P::Start, -1, x0, y0)) ui.down(1, x0, y0);
    run(1.2);
    shot("51_held");
    run(1);
    ui.up(1, x0, y0);
    CHECK(s.screen == Screen::Holding);
    w.server.send("ClientEndOfGameFactCommandMessage", Json::object().set("action", 32).set("time", 0.f).set("FactNumber", 3));
    run(1);
    shot("52_fact");
    tap(P::Unroll);
    shot("53_open");
    tap(P::Fact);
    CHECK(!s.factOpen);
    w.command(29);
    run(1);
    shot("54_paused");
    w.command(30);
    w.server.silent = true;
    run(18);
    shot("55_lost");
    CHECK(s.popup.open);
    tap(P::Reconnect);
    CHECK(!s.popup.open);
    printf("%d pictures made, at most %.1f MB\n", gpu.created, gpu.most / 1048576.);
    CHECK(gpu.most <= canvas.textureBudget);
    }
    CHECK(gpu.textures.empty());
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
