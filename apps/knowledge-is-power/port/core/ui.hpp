// Screens of the companion app. With a full asset set they are those of the original (ui_original.cpp),
// otherwise plain ones (ui.cpp).
#pragma once
#include "assets.hpp"
#include "canvas.hpp"
#include "client.hpp"
#include "discovery.hpp"
#include "stage.hpp"

namespace kip {

struct IHost {      // services of the platform
    virtual ~IHost() = default;
    // Shows the system keyboard; answers through Ui::entered(). An empty answer means cancelled.
    virtual void requestText(const std::string& title, const std::string& initial, int maxLength, bool address) = 0;
    virtual void takePhoto() {}
    virtual void clearPhoto() {}
    virtual void quit() = 0;
    virtual void setLanguage(const std::string& code) = 0;      // reloads the texts and remembers the choice
};

const char* pictureOf(const std::string& avatar);      // its name in the file names, or null

class Ui {
public:
    Ui(Client& client, Assets& assets, Discovery& discovery, IHost& host);

    void update(double now);
    void draw(ICanvas& c);
    void drawOwnPortrait(ICanvas& c, float size);    // the photo, or a character that stands in for it

    // Any number of fingers; positions on the 1920 x 1080 canvas.
    void down(int finger, float x, float y);
    void move(int finger, float x, float y);
    void up(int finger, float x, float y);
    void back();            // B button: previous step
    void menu();            // + button: leave game or close the app
    void entered(const std::string& text);
    void askLanguage() { languageMenu_ = true; }
    bool muted = false;
    std::string photo;              // name of the picture the player took; empty = none
    bool feed = false;              // the camera is sending pictures
    std::string lastAddress;        // offered when typing an address; updated after each entry

private:
    enum Kind {
        None, Join, EnterIp, CancelJoin, PopupClose, EditName, NameNext, Character, CharacterNext, Back, Confirm,
        Continue, Start, Fact, AnswerButton, BombTouch, Slider, GuessConfirm, SortCard, LinkCard, CategoryDoor,
        AbilityCard, AbilityBack, Target, AbilityConfirm, PowerPick, MenuLeave, MenuExit, MenuCancel, Shield, Wipe, Language, LanguageMenu,
        OpenConsoles, OpenHelp, OpenAddress, AddressConnect, PageBack, OpenMenu, Reconnect, Unroll, Wheel, Mute, Shoot, Retake, PhotoNext, NoPhoto,
    };
    struct Region { Rect r; Kind kind; int index; };
    struct Finger { Kind kind; int index; Rect r; float x0, y0, x, y, frameX = 0, speed = 0; };
    struct Bomb { float x, y, dx, dy; };       // from the middle of the answering area, original units

    void click(Kind k, int i);
    const Region* hit(float x, float y) const;
    bool pressed(Kind k, int i) const;
    void region(Rect r, Kind k, int i = 0) { regions_.push_back({r, k, i}); }
    void button(ICanvas& c, Rect r, const std::string& label, Kind k, int i = 0, bool enabled = true);
    void panel(ICanvas& c, Rect r, Colour tint, bool lit = true);
    void timer(ICanvas& c);
    void portrait(ICanvas& c, Rect r, const PlayerSlot& p);
    void setupBombs();

    void drawInitial(ICanvas& c);
    void drawProfile(ICanvas& c);
    void drawPortrait(ICanvas& c);
    void drawLanguages(ICanvas& c);
    void drawTrivia(ICanvas& c);
    void drawIce(ICanvas& c, int answer, Rect r, const std::function<void(Colour ink, float down)>& write);
    void drawBombs(ICanvas& c);
    void drawPaint(ICanvas& c);
    void drawGuess(ICanvas& c);
    void drawSorting(ICanvas& c);
    void drawLinking(ICanvas& c);
    void drawCategory(ICanvas& c);
    void drawPowerPlay(ICanvas& c);
    void drawOverrule(ICanvas& c);
    void drawPrompt(ICanvas& c);
    void drawHolding(ICanvas& c);
    void drawOverlays(ICanvas& c);

    // Screens of the original.
    enum class Page { Main, Help, Address, Consoles };
    void drawOriginal(ICanvas& c);
    Node& scene(const char* name);          // adds a screen or an overlay to the picture
    void flush(ICanvas& c);
    void touch(Node& n, Kind k, int i = 0);
    void rays(Node& n, bool coloured = true);
    Node& topBar(const std::string& text);
    void backArrow(Kind k);
    void cog();
    void tick(Kind k, bool enabled);
    void originalInitial();
    void originalLanguages();
    void originalProfile();
    void originalPortrait();
    void showPhoto(Node& photo);
    void originalTrivia(ICanvas& c);
    void originalGuess();
    void originalSorting();
    void originalLinking();
    void originalCategory();
    void originalPower();
    void originalOverrule();
    void originalPrompt();
    void originalHolding();
    void originalOverlays(ICanvas& c);
    static Rect answerRect(int i);
    void join(uint32_t ip) { lastIp_ = ip; page_ = Page::Main; client_.connect(ip); }

    std::string t(const char* id) const { return assets_.text(id); }

    Client& client_;
    Assets& assets_;
    Discovery& discovery_;
    IHost& host_;
    double now_ = 0;
    std::vector<Region> regions_;
    std::map<int, Finger> fingers_;
    std::vector<Bomb> bombs_;
    double screenSeen_ = -1;
    bool menu_ = false, editingAddress_ = false, languageMenu_ = false;
    Stage stage_;
    bool stageTried_ = false, factUnrolled_ = false;
    std::vector<std::unique_ptr<Node>> scene_;
    Page page_ = Page::Main;
    uint32_t lastIp_ = 0;
    float wheel_ = 0;                       // turn of the characters, degrees
    float sortX_ = 0, sortFrom_ = 0;        // token of the sorting question on its way back; where it was let go
    double sortDone_ = -10;
    double flash_ = -10;                    // when the photo was taken
    Rect slider_;
    std::string notice_;
    double noticeUntil_ = 0;
};

} // namespace kip
