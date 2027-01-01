// The menu around the games, with a made-up game inside: languages, turning, address. Arguments: a font, a folder for what is written.
#include "../core/shell.hpp"
#include "../platform/common/raster.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

using namespace playlink;

static int checks = 0, bad = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++bad; printf("%s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)

static std::vector<std::string> events;
static std::string spoken, loaded;
static bool connected = false, left = false, address = true;
static int made = 0;
static float stickX, stickY, side, top, turnTop;
static std::vector<std::string> take() { std::vector<std::string> e; e.swap(events); return e; }
using Lines = std::vector<std::string>;

struct Game : Program {
    System s;
    Gpu& gpu;
    int white;
    explicit Game(const Machine& m) : s(m.system), gpu(m.gpu) { spoken = s.language; CHECK(s.chosen); ++made; const uint32_t px = 0xFFFFFFFF; white = gpu.create(1, 1, &px, 1); }
    ~Game() override { gpu.release(white); }
    void update(double) override {}
    void network(double) override {}
    void draw() override {              // red: the corner at the left of the top of the picture
        const float w = (float)s.width, h = (float)s.height;
        auto box = [&](float x, float y, float r, float b, uint32_t c) { const Gpu::Vertex v[6] = {{x, y, 0, 0}, {r, y, 0, 0}, {r, b, 0, 0}, {x, y, 0, 0}, {r, b, 0, 0}, {x, b, 0, 0}}; gpu.triangles(white, v, 6, c, false); };
        box(0, 0, w, h, 0xFF00FF00);
        box(0, h - 60, 60, h, 0xFF0000FF);
    }
    void touch(int f, bool down, float x, float y) override { events.push_back((down ? "down " : "up ") + std::to_string(f) + " " + std::to_string((int)x) + " " + std::to_string((int)y)); }
    void stick(float x, float y, float) override { stickX = x; stickY = y; }
    void motion(const Motion& m) override { side = m.gravity[0]; top = m.gravity[1]; turnTop = m.turn[1]; }
    void button(Button b, bool down) override { events.push_back(std::string(down ? "+" : "-") + std::to_string((int)b)); }
    bool textWanted(TextRequest&) override { return false; }
    void entered(const std::string&, bool) override {}
    void resized(System& n) override { s = n; }
    bool playing() const override { return connected; }
    bool quitting() const override { return false; }
    bool asksAddress() const override { return address && !connected; }
    void leave() override { left = true; }
};

namespace playlink {
const About kAbout{"test", "A Game", true, true, false, true};
std::unique_ptr<Program> createProgram(const Machine& m) { return std::make_unique<Game>(m); }
std::vector<std::pair<std::string, std::string>> soundFiles(const System& s) { return {{"hello", s.language}}; }
std::vector<std::string> languages(const System&) { return {"de-de", "en-gb", "es-mx", "no-no", "pl-pl", "pt-br", "zh-CHT"}; }
}

struct Silence : Sound {
    void play(const std::string&, float, bool) override {}
    void stop(const std::string&) override {}
    void stopAll() override {}
    void load(const std::vector<std::pair<std::string, std::string>>& f) override { loaded = f[0].second; }
};

struct Rig {
    Raster gpu;
    Silence sound;
    System system;
    std::unique_ptr<Program> shell;
    double now = 0;
    std::vector<uint32_t> px;
    void start() { shell = createShell({system, gpu, sound, [] { return std::unique_ptr<kip::IUdp>(); }}); run(0.1f); take(); }
    void run(float seconds) { for (float t = 0; t < seconds; t += 0.05f) { shell->update(now += 0.05); shell->stick(0, 0, 0.05f); shell->draw(); gpu.again(); px.assign((size_t)system.width * system.height, 0); gpu.finish(px.data(), system.width, system.height, system.width); } }
    void press(Button b) { shell->button(b, true); shell->button(b, false); run(0.05f); }
    void hold(Button b) { shell->button(b, true); run(0.8f); shell->button(b, false); run(0.05f); }
    void tap(float x, float y) { shell->touch(0, true, x, y); run(0.05f); shell->touch(0, false, x, y); run(0.05f); }
    uint32_t at(int x, int y) const { return px[(size_t)y * system.width + x] & 0xFFFFFF; }
    void shot(const std::string& name) const {
        FILE* f = fopen((system.saves + name + ".ppm").c_str(), "wb");
        if (!f) return;
        fprintf(f, "P6 %d %d 255\n", system.width, system.height);
        for (uint32_t p : px) { const uint8_t c[3] = {(uint8_t)p, (uint8_t)(p >> 8), (uint8_t)(p >> 16)}; fwrite(c, 1, 3, f); }
        fclose(f);
    }
};

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    std::vector<uint8_t> font;
    CHECK(readFile(argv[1], font));
    const std::string folder = std::string(argv[2]) + "/";
    CHECK(writeFile(folder + "font/more.ttf", std::string(font.begin(), font.end())));
    remove((folder + "open-playlink.json").c_str());

    const std::vector<std::string> all = languages({});
    CHECK(nearestLanguage(all, "pl") == "pl-pl" && nearestLanguage(all, "de_AT.UTF-8") == "de-de" && nearestLanguage(all, "en-us") == "en-gb" && nearestLanguage(all, "nb-NO") == "no-no");
    CHECK(nearestLanguage(all, "es-419") == "es-mx" && nearestLanguage(all, "pt") == "pt-br" && nearestLanguage(all, "ja") == "en-gb" && nearestLanguage(all, "zh-Hant") == "zh-CHT");
    CHECK(languageName("pl-PL") == "Polski" && languageName("en-gb") == "English" && languageName("en-US") == "English (US)" && languageName("pt-br") != languageName("pt-pt"));

    writeFile(folder + "keys.json", "{\"a\": {\"b\": [\"}\", {\"c\": 1}]}, \"d\\\"{\" : \"e\", \"f\":2}");
    CHECK((jsonKeys(folder + "keys.json") == Lines{"a", "d\\\"{", "f"}));

    Rig r;
    r.system.data = r.system.saves = folder;
    r.system.width = 1280; r.system.height = 720;
    r.system.language = "en-us"; r.system.device = "Switch"; r.system.nintendo = true;
    r.start();

    // The first start: nothing of the game before there is a language.
    CHECK(made == 0);
    r.shot("1-first");
    r.press(Button::Menu);
    CHECK(made == 0);
    r.press(Button::Accept);
    CHECK(made == 1 && spoken == "en-gb" && loaded == "en-gb");
    take();

    // Upright from the start: the top of the picture is at the left side of the device, its left at the bottom.
    r.run(0.1f);
    r.shot("2-upright");
    CHECK(r.at(640, 360) == 0x00FF00);
    CHECK(r.at(1250, 700) == 0x0000FF && r.at(1250, 20) == 0x00FF00 && r.at(30, 20) == 0x00FF00);
    r.shell->touch(1, true, 1280 - 30, 720 - 10); r.shell->touch(1, false, 1280 - 30, 720 - 10);
    CHECK((take() == Lines{"down 1 10 1250", "up 1 10 1250"}));
    r.shell->stick(0, -1, 0.01f);           // to the top of the device, which points to the right
    CHECK(stickX == 1 && stickY == 0);
    r.shell->stick(-1, 0, 0.01f);
    CHECK(stickX == 0 && stickY == -1);
    Motion m{};
    m.gravity[0] = 1; m.gravity[1] = 0; m.turn[0] = -3;        // the left side is up: what pulls upwards in the picture is negative
    r.shell->motion(m);
    CHECK(side == 0 && top == -1 && turnTop == 3);
    r.press(Button::Left);
    CHECK((take() == Lines{"+" + std::to_string((int)Button::Up), "-" + std::to_string((int)Button::Up)}));

    // A short press is for the game, a long one for the menu.
    r.press(Button::Menu);
    CHECK((take() == Lines{"+" + std::to_string((int)Button::Menu), "-" + std::to_string((int)Button::Menu)}));
    r.shell->button(Button::Extra, true);
    take();
    r.hold(Button::Menu);
    CHECK((take() == Lines{"-" + std::to_string((int)Button::Extra)}));        // let go, since the menu is over the game now
    r.shell->button(Button::Extra, false);
    r.shot("3-menu");
    CHECK(take().empty());

    // The picture: second row; upright the other way, then wide. On the cross of the device "down" of the picture is right.
    r.press(Button::Right);
    r.press(Button::Accept);
    r.shot("4-menu-other-way");
    r.press(Button::Left);                      // now "down" is left
    r.press(Button::Right);
    r.press(Button::Accept);
    r.shot("5-menu-wide");
    r.press(Button::Back);
    r.run(0.1f);
    CHECK(r.at(30, 700) == 0x0000FF);
    r.shell->touch(1, true, 100, 300); r.shell->touch(1, false, 100, 300);
    CHECK((take() == Lines{"down 1 100 300", "up 1 100 300"}));
    r.shot("6-wide");

    // The sign in the corner opens the menu too, and the rows can be touched; the address is for the game to ask.
    r.tap(160, 30);
    CHECK(take().empty());
    r.tap(640, 205 + 20 + 92 * 2 + 30);
    CHECK((take() == Lines{"+" + std::to_string((int)Button::Address), "-" + std::to_string((int)Button::Address)}));
    address = false;
    r.hold(Button::Menu);
    r.tap(640, 205 + 20 + 92 * 2 + 30);         // "back to the game" stands there now
    CHECK(take().empty());
    address = true;
    // It steps aside after a while, until nobody does anything.
    r.run(10);
    r.press(Button::Extra);
    take();
    r.tap(160, 30);
    CHECK(take().size() == 2);
    r.run(7);
    r.tap(160, 30);
    CHECK(take().empty());
    r.press(Button::Back);

    // Another language while a game is running: the PS4 hears about it first.
    connected = true;
    r.run(0.1f);
    r.tap(160, 30);
    CHECK((take() == Lines{"down 0 160 30", "up 0 160 30"}));
    r.hold(Button::Menu);
    r.press(Button::Accept);
    r.shot("7-languages");
    r.press(Button::Left);                      // the order is ours: English, Polski, Deutsch...
    r.press(Button::Right);
    r.press(Button::Accept);
    CHECK(left && made == 1);
    connected = false;
    r.run(1);
    CHECK(made == 2 && spoken == "pl-pl" && loaded == "pl-pl");
    r.hold(Button::Menu);
    r.shot("8-polish");

    // Everything is kept.
    r.shell.reset();
    spoken.clear();
    r.start();
    CHECK(made == 3 && spoken == "pl-pl");
    CHECK(r.at(30, 700) == 0x0000FF);

    // A phone is turned by its owner.
    r.shell.reset();
    remove((folder + "open-playlink.json").c_str());
    r.system.phone = true; r.system.width = 540; r.system.height = 960; r.system.safeTop = 40; r.system.safeBottom = 20; r.system.device = "iPhone";
    r.start();
    r.shot("9-phone");
    r.tap(150, 40 + 330.f * 540 / 720 + 20);
    CHECK(made == 4 && spoken == "en-gb");
    r.run(0.1f);
    CHECK(r.at(30, 950) == 0x0000FF);
    r.tap(40, 70);
    r.shot("10-phone-menu");
    CHECK(take().empty());

    printf("%d checks, %d failures\n", checks, bad);
    return bad ? 1 : 0;
}
