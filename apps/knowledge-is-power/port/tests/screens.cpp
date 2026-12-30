// Renders every screen to PPM files: screens <asset root> <output directory> [fallback font] [language] [vita | gpu | vita-gpu]
#include "scripted_console.hpp"
#include "soft_gpu.hpp"
#include "../core/ui.hpp"
#include "../platform/common/mixer.hpp"
#include "../platform/common/gpu_canvas.hpp"
#include "../platform/common/photo.hpp"
#include "../platform/common/props.hpp"
#include "../platform/common/stdio_files.hpp"

#include <chrono>
#include <thread>

struct Host : IHost {
    void requestText(const std::string&, const std::string&, int, bool) override {}
    void quit() override {}
    void setLanguage(const std::string& code) override { language = code; }
    void takePhoto() override { if (photos) photos->take(); }
    void clearPhoto() override { if (photos) photos->clear(); }
    std::string language;
    PhotoBooth* photos = nullptr;
};

struct TestCamera : Camera {        // a face that looks to its left, on a background that changes from left to right
    bool on = false, broken = false;
    int starts = 0;
    void start() override { on = true; ++starts; }
    void stop() override { on = false; }
    bool failed() override { return broken; }
    bool frame(std::vector<uint32_t>& px) override {
        if (!on || broken) return false;
        px.resize((size_t)kSize * kSize);
        for (int y = 0; y < kSize; ++y)
            for (int x = 0; x < kSize; ++x) {
                auto dot = [&](int cx, int cy, int rx, int ry) { float a = (x - cx) / (float)rx, b = (y - cy) / (float)ry; return a * a + b * b < 1; };
                uint32_t c = 0x604020u + (uint32_t)(x / 4) * 0x000101u;
                if (dot(240, 250, 130, 170)) c = 0x90B8E8u;
                if (dot(210, 210, 16, 20) || dot(310, 210, 16, 20) || dot(260, 330, 60, 14)) c = 0x202040u;
                px[(size_t)y * kSize + x] = c;      // cameras may leave the alpha at zero
            }
        if (filter) filter(px);
        return true;
    }
};

struct Found : IUdp {       // consoles that answer the search
    std::vector<std::string> names;
    size_t next = 0;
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

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    StdioFiles files(argv[1]);
    Assets assets(files);
    assets.load(argc > 4 ? argv[4] : "pl");
    const bool vita = argc > 5 && !strncmp(argv[5], "vita", 4);   // its resolution and memory limits
    const bool chip = argc > 5 && strstr(argv[5], "gpu");           // e.g. vita-gpu: put together by GpuCanvas
    const int W = vita ? 960 : 1280, H = vita ? 540 : 720;
    std::vector<uint32_t> px(W * H);
    SoftGpu gpu(px, W, H);
    std::unique_ptr<SoftCanvas> made;
    if (chip) made = std::make_unique<GpuCanvas>(assets, W, H, gpu);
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
    std::vector<std::string> more;       // like App::preload
    wire::Bytes manifest;
    if (chip && files.read("manifest.json", manifest))
        for (auto& f : Json::parse((const char*)manifest.data(), manifest.size())["files"].items())
            if (f["path"].asString().compare(0, 4, "tex/") == 0 && f["path"].asString().compare(0, 9, "tex/logo_") != 0) more.push_back(f["path"].asString());
    canvas.preload(more);
    wire::Bytes font;
    if (argc > 3 && StdioFiles("").read(argv[3], font)) canvas.addFallbackFont(font.data(), font.size());
    canvas.setTarget(px.data(), W);
    Mixer mixer(assets);
    World w;
    Port discoveryPort{w.net};
    Discovery discovery(discoveryPort);
    Host host;
    Ui ui(w.client, assets, discovery, host);
    int soundsPlayed = 0;
    w.client.portrait = [&] { return canvas.jpeg(512, [&](ICanvas& c) { ui.drawOwnPortrait(c, 512); }); };
    w.client.sound = [&](const char* e) { mixer.play(e); ++soundsPlayed; };
    double slowest = 0;      // the first frame of a new screen prepares its pictures
    auto frame = [&](Ui& u) { gpu.begin(); canvas.trim(); u.draw(canvas); canvas.finish(); };
    auto run = [&](double seconds) {
        for (double end = w.now + seconds; w.now < end;) {
            w.run(1 / 60.0);
            ui.update(w.now);
            auto t0 = std::chrono::steady_clock::now();
            gpu.blind = true;
            frame(ui);
            gpu.blind = false;
            slowest = std::max(slowest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
        }
    };
    auto shot = [&](const char* name) {
        ui.update(w.now);
        auto tf = std::chrono::steady_clock::now();
        gpu.blind = chip;
        frame(ui);
        double first = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tf).count();
        auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < 10; ++i) { gpu.blind = true; frame(ui); }
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 10;
        if (chip) { gpu.blind = false; frame(ui); }
        std::string path = std::string(argv[2]) + "/" + name + ".ppm";
        FILE* f = fopen(path.c_str(), "wb");
        if (!f) return;
        fprintf(f, "P6 %d %d 255\n", W, H);
        std::vector<uint8_t> rgb;
        for (uint32_t p : px) for (int s : {0, 8, 16}) rgb.push_back((uint8_t)(p >> s));
        fwrite(rgb.data(), 1, rgb.size(), f);
        fclose(f);
        if (chip) printf("%-12s %3zu calls, %6zu vertices, %.1f screens of pixels, %zu MB of pictures, processor: slowest %.1f, then %.2f ms\n", name, gpu.calls, gpu.vertices, gpu.filled / double(W * H), gpu.bytes >> 20, std::max(first, slowest), ms);
        else printf("%-12s slowest %.0f, then %.2f ms\n", name, std::max(first, slowest), ms);
        slowest = 0;
    };
    auto tap = [&](float x, float y) { ui.down(1, x, y); ui.up(1, x, y); };
    wire::Bytes layout;
    const bool original = assets.present() && assets.files().read("ui.json", layout);     // the screens of the original have their own places
    auto pick = [&](float x, float y, float ox, float oy) { if (original) tap(ox, oy); else tap(x, y); };

    run(0.1);
    shot("01_initial");
    if (original) {
        tap(1866, 54); frame(ui); shot("01b_options");
        tap(1700, 213); frame(ui); shot("01c_help");
        tap(1480, 888); frame(ui); shot("01d_address");
        ui.back(); ui.back();
    }
    ui.askLanguage();
    shot("00_language");
    tap(300, 215);      // the first one
    CHECK(host.language == "pl");
    w.join();
    ui.update(w.now);
    shot("02_joined");
    w.command(31);
    run(2);
    shot("03_name");
    ui.entered("Żółw");
    run(0.1);
    w.server.send("KnowledgeIsPower.ServerAvatarStatusMessage", Json::object().set("AvatarID", "GOFF").set("Available", false));
    run(1);
    pick(300, 650, 1231, 697);
    shot("04_avatar");
    pick(1600, 970, 1779, 943);
    run(1);
    const Json* r = w.server.last("KnowledgeIsPower.ClientRequestAvatarMessage");
    CHECK(r && (*r)["AvatarID"].asString() == "COWGIRL");
    if (!r) return 1;
    w.server.send("KnowledgeIsPower.ServerAvatarRequestResponseMessage",
        Json::object().set("RequestID", (*r)["RequestID"].asString()).set("AvatarID", "COWGIRL").set("Available", true));
    run(1);
    shot("05_confirm");
    pick(1370, 950, 1772, 944);
    run(3);
    CHECK(w.server.last("ClientPlayerProfileMessage"));
    CHECK(w.server.images.size() == 1);
    for (auto& i : w.server.images) {
        const wire::Bytes& j = i.second;
        CHECK(j.size() > 5000 && j.size() < 100000 && j[0] == 0xff && j[1] == 0xd8);
        if (FILE* f = fopen((std::string(argv[2]) + "/portrait.jpg").c_str(), "wb")) { fwrite(j.data(), 1, j.size(), f); fclose(f); }
    }
    w.command(1);
    run(1);

    Json players = Json::array();
    const char* names[] = {"Ala", "Żółw", "Olek", "Ewa"};
    for (int i = 0; i < 4; ++i)
        players.push(Json::object().set("SlotIndex", i).set("Name", names[i]).set("Self", i == 1).set("Away", i == 3)
            .set("Colour", Json::object().set("r", 60 + 50 * i).set("g", 200 - 40 * i).set("b", 90 + 30 * i).set("a", 255)));
    Json tint = Json::object().set("r", 0.2f).set("g", 0.43f).set("b", 0.78f).set("a", 1.f);
    Json tintA = Json::object().set("r", 0.32f).set("g", 0.58f).set("b", 0.9f).set("a", 1.f), tintB = Json::object().set("r", 0.34f).set("g", 0.68f).set("b", 0.94f).set("a", 1.f);

    Json cats = Json::array();
    const char* c[] = {"Potwory morskie", "Kosmos", "Kuchnia świata", "Rekordy"};
    for (int i = 0; i < 4; ++i) cats.push(Json::object().set("DisplayText", c[i]).set("DoorIndex", i * 3)    // 0..9, the pictures are 1..10
            .set("ChoiceType", 1));
    w.server.send("KnowledgeIsPower.ServerCategorySelectChoices",
        Json::object().set("CategoryChoices", cats).set("BackgroundTint", tint).set("PrimaryTint", tintA).set("SecondaryTint", tintB));
    run(1);
    shot("06_category");
    tap(300, 500);
    run(1);
    CHECK(w.server.last("KnowledgeIsPower.ClientCategorySelectChoice"));
    shot("07_look_at_tv");

    w.server.send("KnowledgeIsPower.ServerBeginCategorySelectOverride",
        Json::object().set("DurationSeconds", 8.f).set("InitialCategorySelectChoice", "Kosmos").set("DoorIndex", 2));
    run(1);
    shot("08_overrule");
    pick(1390, 500, 960, 568);
    CHECK(w.client.state().overrule.status == OverruleStatus::Attempting);
    w.command(1);
    run(1);

    Json targets = Json::array();
    for (int i : {0, 2, 3}) targets.push(i);
    Json pp = Json::array();
    int types[] = {kFreeze, kPaintConceal, kFreezeBomb};
    for (int i = 0; i < 3; ++i)
        pp.push(Json::object().set("DisplayIndex", i).set("PowerType", types[i]).set("PowerTarget", 2).set("PowerPlayTargets", targets)
            .set("TargetCount", 1).set("New", i == 1));
    w.server.send("KnowledgeIsPower.ServerBeginPowerPlayPhase", Json::object().set("PowerPlays", pp).set("PowerPlayPlayers", players));
    run(1);
    shot("09_power");
    tap(960, 500);
    tap(960, 400);      // still the previous regions: must not select anything wrong
    run(0.1);
    pick(400, 400, 393, 513);
    run(0.05);
    shot("10_target");
    pick(1500, 970, 1779, 943);
    run(1);
    const Json* po = w.server.last("KnowledgeIsPower.ClientPowerPlayChoice");
    CHECK(po && (*po)["PowerPlaySlotIndex"].asInt() == 1 && (*po)["TargetSlotIndex"].items().size() == 1);

    w.server.send("KnowledgeIsPower.ServerBeginTriviaAnsweringPhase", trivia(1, 20));
    run(1);
    shot("11_trivia");
    tap(300, 500);
    run(1);
    const Json* ta = w.server.last("KnowledgeIsPower.ClientTriviaAnswer");
    CHECK(ta && (*ta)["ChosenAnswerDisplayIndex"].asInt() == 0);
    w.server.send("KnowledgeIsPower.ServerBeginTriviaAnsweringPhase", trivia(1, 20, {{kPaintConceal, 2}}));
    run(1);
    shot("12_gloop");
    if (assets.present() && !vita) {     // the middle of every answer is hidden; the splats have gaps further out
        int bare = 0, all = 0, text = 0;
        for (int y = 72; y < H; y += 4) for (int x = 0; x < W; x += 4) {
            uint32_t p = px[y * W + x];
            int red = p & 255, green = p >> 8 & 255, blue = p >> 16 & 255;
            bool gloop = green > red + 20 && green > blue + 10;
            bare += !gloop;
            ++all;
            text += !gloop && std::abs(x % 614 - 333) < 95 && (std::abs(y - 246) < 45 || std::abs(y - 549) < 45);
        }
        printf("not covered by gloop: %.1f%%, over the texts: %d\n", bare * 100. / all, text);
        CHECK(bare < all * 0.35 && text < all * 0.002);
    }
    ui.down(1, 1050, 250);
    ui.move(1, 1800, 300);      // two quick samples of the touch screen: the stroke between them counts
    shot("12b_wiped");
    ui.move(1, 1050, 480);
    ui.up(1, 1050, 480);
    CHECK(w.client.state().trivia.paint[1] == 1);
    auto wipeAll = [&] {        // zigzag over the whole area
        ui.down(1, 100, 200);
        for (int y = 200; y < 1080; y += 110) { ui.move(1, 1850, (float)y); ui.move(1, 60, y + 55.f); }
        ui.up(1, 60, 1000);
    };
    wipeAll();
    CHECK(w.client.state().screen == Screen::Trivia);       // wiping never answers
    for (int p : w.client.state().trivia.paint) CHECK(p == 0);
    tap(300, 400);
    run(1);
    canvas.putImage("player:attacker", canvas.jpeg(512, [&](ICanvas& c) { ui.drawOwnPortrait(c, 512); }));
    Json use = Json::array(), who = Json::array(), attackers = Json::array();
    who.push(2);
    use.push(Json::object().set("PowerType", (int)kPaintFreeze).set("Count", 1).set("Culprits", who));
    use.push(Json::object().set("PowerType", (int)kBomb).set("Count", 1).set("Culprits", who));
    attackers.push(Json::object().set("SlotIndex", 2).set("Name", "Olek").set("ImageGUID", "attacker"));
    Json both = Json::object().set("QuestionID", "Q1").set("QuestionText", "Które z tych zwierząt naprawdę istnieje, choć wygląda jak wymyślone?")
        .set("QuestionDuration", 20.f).set("Answers", trivia(1, 20)["Answers"]).set("PowerPlays", use).set("PowerPlayPlayers", attackers).set("RoundType", 1);
    w.server.send("KnowledgeIsPower.ServerBeginTriviaAnsweringPhase", both);
    run(1);
    for (int i = 0; i < 5; ++i) w.client.tapIce(0);
    CHECK(w.client.state().trivia.ice[0] == 5);     // gloop lies above the ice
    CHECK(w.client.state().trivia.paintFaces == std::vector<std::string>{"attacker"} && w.client.state().trivia.iceFaces.size() == 1);
    shot("12c_all");
    w.client.wipePaint(200, 380, 800, 380);
    w.client.wipePaint(200, 250, 800, 250);
    w.client.wipePaint(200, 500, 800, 500);
    CHECK(w.client.state().trivia.paint[0] == 0);
    shot("12d_ice_face");
    for (int i = 0; i < 5; ++i) w.client.tapIce(0);
    CHECK(w.client.state().trivia.ice[0] == 0);
    w.client.chooseAnswer(0);
    run(1);
    w.server.send("KnowledgeIsPower.ServerBeginTriviaAnsweringPhase", trivia(1, 20));
    run(20.5);
    w.server.send("KnowledgeIsPower.ServerBeginTriviaAnsweringPhase", trivia(1, 20, {{kFreeze, 1}, {kConceal, 2}}));
    run(1.5);
    for (int i = 0; i < 5; ++i) tap(300, 500);
    for (int i = 0; i < 3; ++i) tap(1400, 500);
    CHECK(w.client.state().trivia.ice[0] == 0 && w.client.state().trivia.ice[1] == 2);
    shot("13_ice");
    w.client.chooseAnswer(0);
    run(1);

    w.server.send("KnowledgeIsPower.ServerBeginGuesstimateAnsweringPhase", Json::object().set("QuestionText", "Ile kilometrów ma Wisła?")
        .set("QuestionDuration", 20.f).set("MinimumValue", 500.f).set("MaximumValue", 1500.f).set("Interval", 10.f).set("Unit", "km"));
    run(1);
    const float sliderY = original ? 963 : 670;
    ui.down(1, 960, sliderY); ui.move(1, 1100, sliderY); ui.up(1, 1100, sliderY);
    shot("14_guess");
    CHECK(w.client.state().guess.value > 1050 && w.client.state().guess.value < 1150);
    pick(960, 950, 1798, 958);
    run(1);
    CHECK(w.server.last("KnowledgeIsPower.ClientGuesstimateAnswer"));

    Json items = Json::array();
    const char* so[] = {"Delfin", "Rekin wielorybi", "Orka"};
    for (int i = 0; i < 3; ++i) items.push(Json::object().set("DisplayText", so[i]).set("AnswerID", so[i]).set("AnswerDirection", i == 1 ? 2 : 1));
    w.server.send("KnowledgeIsPower.ServerBeginSortingAnsweringPhase", Json::object().set("QuestionText", "Ssak czy ryba?").set("QuestionDuration", 20.f)
        .set("LeftBucketLabel", "Ssak").set("LeftBucketID", "L").set("RightBucketLabel", "Ryba").set("RightBucketID", "R").set("SortingAnswers", items));
    run(1);
    ui.down(1, 960, 600); ui.move(1, 700, 600); ui.up(1, 600, 600);
    ui.down(1, 960, 600); ui.move(1, 1100, 600);
    shot("15_sorting");
    ui.up(1, 1300, 600);
    CHECK(w.client.state().sorting.current == 2);
    ui.down(1, 960, 600); ui.up(1, 600, 600);
    run(1);
    CHECK(w.server.last("KnowledgeIsPower.ClientSortingAnswer"));

    Json links = Json::array();
    const char* li[] = {"Francja", "Paryż", "Polska", "Warszawa", "Czechy", "Praga"};
    for (int i = 0; i < 6; ++i)
        links.push(Json::object().set("DisplayText", li[i]).set("AnswerID", li[i]).set("MatchIndex", i ^ 1).set("Direction", i % 2 + 1));
    w.server.send("KnowledgeIsPower.ServerBeginLinkingAnsweringPhase",
        Json::object().set("QuestionText", "Połącz kraj ze stolicą").set("QuestionDuration", 30.f).set("LinkingAnswers", links));
    run(1);
    auto& tiles = w.client.state().linking.answers;
    static const float plain[6][2] = {{360, 450}, {960, 450}, {1560, 450}, {360, 880}, {960, 880}, {1560, 880}};
    static const float hung[6][2] = {{375, 247}, {1028, 290}, {1595, 225}, {314, 844}, {948, 913}, {1567, 862}};
    const float *from = (original ? hung : plain)[tiles[0].slot], *to = (original ? hung : plain)[tiles[1].slot];
    ui.down(1, from[0], from[1]); ui.move(1, (from[0] + to[0]) / 2, 600);
    shot("16_linking");
    ui.up(1, to[0], to[1]);
    CHECK(w.client.state().linking.records.size() == 1 && w.client.state().linking.records[0].correct);
    w.command(1);
    run(1);

    w.command(14);
    run(1);
    ui.down(1, 960, 500);
    run(1.2);
    shot("17_start");
    run(1);
    CHECK(w.client.state().screen == Screen::Holding);
    w.server.send("ClientEndOfGameFactCommandMessage", Json::object().set("action", 32).set("time", 0.f).set("FactNumber", 3));
    run(1);
    shot("18_fact");
    tap(900, 500);
    if (original) { frame(ui); shot("18b_open"); tap(1777, 933); }
    CHECK(!w.client.state().factOpen);
    w.command(29);
    run(1);
    shot("19_paused");
    w.command(30);
    w.server.silent = true;
    run(18);
    shot("20_lost");
    CHECK(w.client.state().popup.open);

    // The filter of every character changes the picture and leaves it opaque.
    if (original) for (const char* avatar : {"cowgirl", "hotdog", "mountaineer", "princess", "scientist", "skulllady", "spaceman", "wizard"}) {
        PhotoFilter filter(canvas, avatar);
        std::vector<uint32_t> grey((size_t)Camera::kSize * Camera::kSize, 0x808080);
        filter.apply(grey, Camera::kSize);
        size_t changed = 0, clear = 0;
        for (size_t i = 0; i < grey.size(); ++i) { changed += (grey[i] & 0xFFFFFF) != 0x808080; clear += grey[i] >> 24 != 255; }
        CHECK(filter.present() && changed > grey.size() / 2 && !clear);
    }
    CHECK(!PhotoFilter(canvas, "nobody").present());
    // Props change nothing without a face or without their files, and damaged files are refused.
    for (const char* avatar : {"hotdog", "scientist", "nobody"}) {
        FaceProps props(files, avatar);
        const std::vector<uint32_t> plain((size_t)Camera::kSize * Camera::kSize, 0xFF808080);
        std::vector<uint32_t> picture = plain;
        for (int i = 0; i < 20; ++i) { props.follow(picture, Camera::kSize); props.draw(picture, Camera::kSize); }
        CHECK(picture == plain);
    }
    wire::Bytes model;
    if (files.read("ar/face.bin", model)) {
        CHECK(FaceFinder().load(model));
        for (size_t part = 0; part < 40; ++part) CHECK(!FaceFinder().load(wire::Bytes(model.begin(), model.begin() + model.size() * part / 40)));
    }

    // A device with a camera: photo taken twice; the character instead of a photo; a camera that does not work.
    for (int run = 0; run < 3; ++run) {
        World v;
        Port port{v.net};
        Discovery search(port);
        Host services;
        Ui second(v.client, assets, search, services);
        TestCamera camera;
        camera.broken = run == 2;
        PhotoBooth photos(&camera, v.client, second, canvas, files);
        services.photos = &photos;
        v.client.portrait = [&] { return photos.portrait(); };
        auto step = [&](double seconds) {
            for (double e = v.now + seconds; v.now < e;) { v.run(1 / 60.0); second.update(v.now); photos.update(v.now); gpu.blind = v.now < e; frame(second); }
            gpu.blind = false;
        };
        auto save = [&](const char* name) {
            FILE* f = fopen((std::string(argv[2]) + "/" + name + ".ppm").c_str(), "wb");
            if (!f) return;
            fprintf(f, "P6 %d %d 255\n", W, H);
            for (uint32_t p : px) { uint8_t c[3] = {(uint8_t)p, (uint8_t)(p >> 8), (uint8_t)(p >> 16)}; fwrite(c, 1, 3, f); }
            fclose(f);
        };
        auto push = [&](float x, float y) { second.down(1, x, y); second.up(1, x, y); };
        auto choose = [&] {
            v.client.selectAvatar("COWGIRL");
            v.client.lockAvatar();
            step(1);
            const Json* r = v.server.last("KnowledgeIsPower.ClientRequestAvatarMessage");
            if (r) v.server.send("KnowledgeIsPower.ServerAvatarRequestResponseMessage",
                Json::object().set("RequestID", (*r)["RequestID"].asString()).set("AvatarID", "COWGIRL").set("Available", true));
            step(0.5);
        };
        v.join();
        v.command(31);
        step(2);
        v.client.submitName("Ewa");
        step(0.1);
        CHECK(!camera.on);              // never before its own screen
        choose();
        if (run == 2) {
            CHECK(v.client.state().screen == Screen::ConfirmProfile && !v.client.camera && !camera.on);
            second.back();              // without a camera the step before is the choice of the character
            CHECK(v.client.state().screen == Screen::Avatar);
            choose();
        } else {
            CHECK(v.client.state().screen == Screen::Portrait && camera.on && second.feed);
            save("40_selfie");
            const float shootX = original ? 1785.f : 1410.f, shootY = original ? 946.f : 955.f;
            if (run == 0) {
                push(shootX, shootY);
                CHECK(!second.photo.empty() && !camera.on && v.client.state().screen == Screen::Portrait);
                step(0.1);
                save("41_flash");
                step(1);
                save("42_taken");
                if (original) push(117, 963); else services.clearPhoto();       // once more
                step(0.5);
                CHECK(second.photo.empty() && camera.on && second.feed);
                push(shootX, shootY);
                step(0.6);
                push(shootX, shootY);
                step(1);
                CHECK(v.client.state().screen == Screen::ConfirmProfile && !second.photo.empty() && !camera.on);
                save("43_confirm");
                second.back();
                step(0.1);
                CHECK(v.client.state().screen == Screen::Portrait && !second.photo.empty() && !camera.on);     // the photo is still there
                push(shootX, shootY);
                step(0.1);
            } else {
                push(original ? 1560.f : 510.f, original ? 450.f : 955.f);      // the character
                step(0.2);
                CHECK(v.client.state().screen == Screen::ConfirmProfile && second.photo.empty() && !camera.on);
                second.back();
                step(0.2);
                CHECK(camera.on);
                second.back();
                step(0.2);
                CHECK(v.client.state().screen == Screen::Avatar && !camera.on);
                choose();
                v.client.photoDone();
                step(0.1);
            }
        }
        CHECK(v.client.state().screen == Screen::ConfirmProfile && !camera.on);
        v.client.confirmProfile();
        step(3);
        CHECK(v.server.images.size() == 1);
        for (auto& i : v.server.images) {
            const wire::Bytes& j = i.second;
            CHECK(j.size() > 3000 && j.size() < 120000);
            if (run == 0) if (FILE* f = fopen((std::string(argv[2]) + "/photo.jpg").c_str(), "wb")) { fwrite(j.data(), 1, j.size(), f); fclose(f); }
        }
    }

    // The rest of the states, with a console that is found by the search.
    if (original) {
        World v;
        Found found;
        found.names = {"PS4 w salonie"};
        Discovery search(found);
        Ui second(v.client, assets, search, host);
        auto step = [&](double seconds) { for (double e = v.now + seconds; v.now < e;) { v.run(1 / 60.0); second.update(v.now); gpu.blind = v.now < e; frame(second); } gpu.blind = false; };
        auto save = [&](const char* name) {
            step(0.05);
            FILE* f = fopen((std::string(argv[2]) + "/" + name + ".ppm").c_str(), "wb");
            if (!f) return;
            fprintf(f, "P6 %d %d 255\n", W, H);
            for (uint32_t p : px) { uint8_t c[3] = {(uint8_t)p, (uint8_t)(p >> 8), (uint8_t)(p >> 16)}; fwrite(c, 1, 3, f); }
            fclose(f);
        };
        auto push = [&](float x, float y) { second.down(1, x, y); second.up(1, x, y); };
        step(3);
        save("30_found");
        found.names = {"PS4 w salonie", "PS4 Ani"};
        step(6);
        push(960, 780);
        save("31_consoles");
        v.net.ip = 0x0A000002;              // the first of the list, which is sorted by name
        v.server.answerJoin = false;        // it refuses: the game is full
        push(960, 440);
        step(1);
        CHECK(v.client.state().popup.open);
        save("32_full");
        push(388, 675);
        CHECK(!v.client.state().popup.open);
        v.server.answerJoin = true;
        step(0.1);
        push(960, 780);
        step(0.1);
        push(960, 440);
        step(1);
        v.handshake();
        CHECK(v.client.state().screen == Screen::JoinedGame);
        v.command(1);
        step(1);
        Json finale = Json::object().set("QuestionID", "F").set("QuestionText", "?").set("QuestionDuration", 20.f)
            .set("Answers", trivia(1, 20)["Answers"]).set("RoundType", (int)kRoundFinal);
        v.server.send("KnowledgeIsPower.ServerBeginTriviaAnsweringPhase", finale);
        step(1);
        save("33_finale");
        const auto& answers = v.client.state().trivia.answers;
        int wrong = 0;
        while (wrong < (int)answers.size() && answers[wrong].correct) ++wrong;
        push(480 + (wrong % 2) * 920.f, 370 + (wrong / 2) * 454.f);
        step(0.2);
        CHECK(v.client.state().trivia.wrongAnswers == 1);
        save("34_wrong");
        second.menu();
        save("35_menu");
        push(1700, 335);        // language
        save("36_language");
    }
    std::vector<int16_t> audio(48000);
    int loud = 0;
    mixer.play("ANSWER_SELECT");
    mixer.mix(audio.data(), 24000);
    for (int16_t a : audio) loud = std::max(loud, abs((int)a));
    CHECK(!assets.present() || loud > 500);
    if (chip) {
        printf("%d pictures made, at most %zu MB\n", gpu.created, gpu.most >> 20);
        CHECK(gpu.most <= (48u << 20));
        made.reset();
        CHECK(gpu.textures.empty());
    }
    printf("%d sounds, peak %d, %d checks, %d failures\n", soundsPlayed, loud, checks, failures);
    return failures != 0;
}
