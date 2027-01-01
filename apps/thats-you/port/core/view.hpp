// The screens of the original, brought to life: what they show of the party, how they come and go, and what a finger or a button does to them.
#pragma once
#include "canvas.hpp"
#include "client.hpp"
#include "flick.hpp"
#include "gui.hpp"
#include "photos.hpp"
#include "../../../knowledge-is-power/port/core/discovery.hpp"
#include "../../../../shared/core/thread.hpp"

#include <algorithm>
#include <deque>
#include <set>

namespace thatsyou {

struct Settings {
    std::string uid, address, name, card;
    int taught = 0;                                         // one bit for each explanation that was seen
    bool muted = false;
};

struct Device {
    virtual ~Device() = default;
    virtual void ask(const TextRequest& r, std::function<void(const std::string&)> then) = 0;
    virtual void vibrate(int ms) = 0;
    virtual bool wifi() const = 0;
    virtual void quit() = 0;
    virtual void remember() = 0;                            // the settings
    virtual bool phone() const = 0;
    virtual void note(const std::string& s) = 0;
};

// Work that would hold up the picture: packing and unpacking of photos.
class Worker {
public:
    Worker();
    ~Worker();
    void run(std::function<void()> work, std::function<void()> then);
    void tick();                                            // calls what comes after finished work
private:
    struct Job { std::function<void()> work, then; };
    void loop();
    playlink::Lock lock_;
    playlink::Counter waiting_{0};
    std::deque<Job> jobs_, done_;
    bool ending_ = false, started_ = false;
    playlink::Background thread_;
};

class View {
public:
    using Words = std::map<std::string, std::string>;
    View(Gui& gui, Painter& painter, Gpu& gpu, Sound& sound, Client& client, Photos& photos, kip::Discovery& finder, Device& device, Settings& settings,
         Words words, const Json& sounds);

    void tick(float dt);
    void draw(float width, float height, float top, float bottom);
    void touch(int finger, bool down, float x, float y);
    // The pad: -1, 0 or 1 each; the pointer moves with the stick.
    void step(int dx, int dy);
    void push(bool down);
    void pointer(float x, float y, float dt);
    void zoom(float by, float dt);                          // of the sheet that is drawn on
    void toss();                                            // the card, to the television
    void nextTool();
    void undo();
    void swapPhoto(int by) { photos_.next(by); }
    bool back();
    void menu();
    void address();
    void wake() { letGo(); }

    Screen screen() const { return screen_; }
    bool drawing() const { return screen_ == Drawing && !flicking_ && free(); }
    bool throwable() const;
    bool shooting() const { return photos_.ready() && live_; }
    bool top() const { return screen_ == Initial && free() && !searching_; }
    bool asksAddress() const { return !client_.connected() && !overs_[Binary].open && (screen_ == Initial || screen_ == ManualIp || screen_ == Help || screen_ == ChoosePs4); }
    bool searching() const { return searching_; }
    bool pad = false;                                       // buttons were used last, not fingers
    float right = 0;                                        // where the picture ends, in pixels

private:
    enum Over { Bar, Effects, Small, Crumbs, Unary, Binary, Warning, Lost, Teach, Talk, Paused, Options, Bad, kOvers };
    struct Overlay { Node* node = nullptr; bool open = false; Node* run = nullptr; };
    struct Running { Timeline* line; bool in; };
    struct AnswerCard { Node *node = nullptr, *photo = nullptr, *name = nullptr, *words = nullptr; Answer answer; float x = 0, y = 0, scale = 1; Flick flick; float in = 0, shiftX = 0, shiftY = 0; };

    // --- the stage (stage.cpp)
    Node& on(Screen s) { auto i = screens_.find(s); return i == screens_.end() ? nowhere_ : *i->second; }
    Node& over(Over o) { return overs_[o].node ? *overs_[o].node : nowhere_; }
    void change(Screen to, int out = 0, int in = 0, bool small = false);
    void own(Screen to, int out = 0, int in = 0) { client_.at(to); change(to, out, in); }
    void stage(float dt);
    void enter(Screen s, int in);
    void left(Screen s);
    void set(Over o, bool v, int type = 0);
    Node* arrive(Node& n, int type, int state);
    void play(Node& n) { if (n.line) line(n, true); else if (n.sequence) { gui_.begin(*n.sequence); if (std::find(playing_.begin(), playing_.end(), &n) == playing_.end()) playing_.push_back(&n); } }
    void line(Node& n, bool in);
    void pose(Node& n, bool in) { if (n.line) { stopLine(n.line.get()); gui_.pose(*n.line, in); } }
    void stopLine(Timeline* t) { lines_.erase(std::remove_if(lines_.begin(), lines_.end(), [&](const Running& r) { return r.line == t; }), lines_.end()); }
    bool modal() const { return overs_[Unary].open || overs_[Binary].open || overs_[Warning].open || overs_[Lost].open || overs_[Paused].open; }
    bool free() const { return !modal() && !full_ && !chatOpen_ && !tutorial_; }
    Node& add(Node& to, Node::Kind kind, const std::string& picture, float w, float h, float x, float y, int depth, Colour c = {});
    Node& label(Node& to, int font, int size, float w, float h, float x, float y, int depth, Colour c);
    void tap(Node& n, std::function<void()> f, int sound = 1);
    void hear(int event, float volume = 1);
    void hush(int event);
    std::string word(const std::string& id) const { auto i = words_.find(id); return i == words_.end() ? id : i->second; }
    void ground(float width, float height);
    void letGo();
    std::vector<Node*> targets();
    Vec middle(const Node& n) const { return gui_.view()(n.world()(n.left() + n.w / 2, n.bottom() + n.h / 2).x, n.world()(n.left() + n.w / 2, n.bottom() + n.h / 2).y); }
    bool grab(int finger, float x, float y);                // what is not a button
    void moved(int finger, float x, float y);
    void released(int finger, bool cancelled);

    // --- pictures
    std::string picture(const std::string& guid);           // for the painter; empty: not here
    void got(const std::string& guid, const Bytes& jpeg);
    void keep(const std::string& guid, const std::vector<uint32_t>& px, int w, int h);
    void show(Node& n, const std::string& guid, const char* otherwise = "");
    void pack(std::vector<uint32_t> px, std::function<void(const Bytes& jpeg)> then);

    // --- the screens (view.cpp)
    void wire();
    void popup(Message m);
    void question(const std::string& what, const char* yes, const char* no, std::function<void()> then, std::function<void()> otherwise = nullptr);
    void leaveGame();
    void search();
    void join(uint32_t ip);
    void options(bool open);
    void overlays(float dt);
    void crumbs();
    void teach(int type);
    void teachEnd();
    void chat(bool open);
    void chatRows();
    void initial(float dt);
    void consoles();
    void list(float dt);
    void chooseCard(int i);
    void profile(Node& card);
    Node& profileCard(Node& to);
    void typeName();
    void nameChanged();
    void write();
    void shoot();
    void forward(std::function<void()> f) { if (packing_) sendTaken_ = std::move(f); else f(); }
    void retake();
    void shootSmall();
    void smallPanel(bool open);
    bool loadSheet();
    void shot();                                            // what the photo screens show: the camera or the photo
    void effects(bool open);
    void answers();
    void answersTick(float dt);
    void choose(int i);
    void sheet();
    void sheetPlace();
    bool sheetPoint(float x, float y, float& u, float& v);
    void ink(int finger, float x, float y, bool down);
    void pick(int tool);
    void colour(int c);
    void sizes(bool show);
    void tools();
    void ready(bool flicking);
    void sendDrawing(bool flicked);
    void continues(float dt);
    void joker(float dt);
    void card(Node* n, std::function<void()> then);
    float toolSize() const;

    Gui& gui_;
    Painter& painter_;
    Gpu& gpu_;
    Sound& sound_;
    Client& client_;
    Photos& photos_;
    kip::Discovery& finder_;
    Device& device_;
    Settings& settings_;
    Words words_;
    std::map<int, std::pair<bool, std::vector<std::string>>> sounds_;

    Node nowhere_;
    std::map<int, Node*> screens_;
    Overlay overs_[kOvers];
    Screen screen_ = NoScreen;
    struct Ask { bool wanted = false; Screen to = NoScreen; int out = 0, in = 0; bool small = false; } ask_;
    bool leaving_ = false, small_ = false;
    Node *intro_ = nullptr, *outro_ = nullptr;
    std::vector<Node*> playing_;
    std::vector<Running> lines_;
    float clock_ = 0, since_ = 0, dt_ = 0;

    // pictures by GUID
    struct Shown { std::string name; int texture = 0, w = 0, h = 0; long used = 0; };
    std::map<std::string, Shown> shown_;
    std::map<std::string, Bytes> jpegs_;
    std::set<std::string> asked_;
    std::vector<std::string> freeNames_;
    int names_ = 0;
    long uses_ = 0;

    // a card that can be thrown
    Node *card_ = nullptr, *cardOf_ = nullptr;
    Flick flick_;
    float cardX_ = 0, cardY_ = 0, tilt_ = 0;
    std::function<void()> then_;

    // the menu
    bool searching_ = false;
    float searched_ = 0;
    std::vector<Node*> rows_;
    std::string rowsOf_;

    // the profile
    std::vector<Node*> cards_;
    std::vector<std::string> cardIds_;
    Node *bigCard_ = nullptr, *bigFace_ = nullptr, *confirmCard_ = nullptr;
    int chosen_ = -1, grown_ = -1;
    float grow_ = 0, scroll_ = 0, scrollSpeed_ = 0, tableX_ = 0;

    // photos
    Node *mimicCard_ = nullptr, *takeCard_ = nullptr;
    bool live_ = false, captured_ = false, panel_ = true, takenEffect_ = false, packing_ = false;
    std::string takenGuid_;
    Bytes takenJpeg_;
    float flash_ = 0, preview_ = 0, fxScroll_ = 0;
    std::vector<Node*> fx_;

    // answers
    std::vector<AnswerCard> deck_;
    Node *table_ = nullptr;
    bool stays_ = false;                                    // the answer was sent, a joker may still be played

    // drawing
    Canvas canvas_;
    std::string canvasOf_;
    Picture sheet_;
    Node *paper_ = nullptr, *board_ = nullptr;
    int tool_ = Canvas::Brush, inkTool_ = Canvas::Brush, colour_ = 1, size_[4] = {1, 1, 2, 1}, used_ = 0, pen_ = -1;
    float zoom_ = 1, panX_ = 0, panY_ = 0, zoomShown_ = 0, pinch_ = 0;
    bool flicking_ = false, sizesOpen_ = false;
    Vec cursor_{0, 300};

    // text
    Node *textCard_ = nullptr, *textLabel_ = nullptr, *leftLabel_ = nullptr;
    std::string text_;
    float raise_ = 0;

    // continue, jokers
    float held_ = 0;
    bool sent_ = false;
    Node *jokerPicture_ = nullptr, *jokerText_ = nullptr, *jokerCount_ = nullptr;

    // overlays
    bool full_ = false, chatOpen_ = false;
    int tutorial_ = 0, lesson_ = 0;
    std::function<void()> yes_, no_;
    size_t chatSeen_ = 0;
    std::vector<Node*> talk_;
    float talkScroll_ = 0, talkHeight_ = 0;

    // fingers
    enum Does { Nothing, Throws, Deals, Draws, Pans, ScrollsCards, ScrollsEffects, ScrollsTalk };
    struct Finger { float x = 0, y = 0, x0 = 0, y0 = 0; bool moved = false; int does = 0; Node* tap = nullptr; int card = -1; };
    std::map<int, Finger> fingers_;
    Node* focus_ = nullptr;
    std::function<void()> sendTaken_;                       // as soon as the photo is packed

    // the background
    int ground_ = -2, before_ = -2;
    float groundShare_ = 1;

    Worker worker_;                                         // the last: ends first
};

} // namespace thatsyou
