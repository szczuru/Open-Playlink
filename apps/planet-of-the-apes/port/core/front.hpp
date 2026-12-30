// The screens of the app and what it does when the PS4 or the player asks for something: ScreenManager, MessageSource and the scripts
// of the screens of the original.
#pragma once
#include "link.hpp"
#include "../../../../shared/core/ugui.hpp"
#include "../../../knowledge-is-power/port/core/discovery.hpp"

namespace apes {

using playlink::Button;
using playlink::ugui::Node;
using Texts = std::map<std::string, std::string>;
using Names = std::vector<std::string>;

struct Device {
    virtual ~Device() = default;
    virtual void vibrate(int ms) = 0;
    virtual bool wifi() const = 0;
    virtual void askAddress() = 0;
    virtual void quit() = 0;                                // the title screen has been left with "back"
    virtual void joined(uint32_t) {}                        // connected to this PS4: worth remembering
};

class Front {
public:
    Front(playlink::ugui::Stage& stage, Link& link, kip::Discovery& finder, Device& device, const kip::Json& screens, Texts texts, bool polish);

    void tick(double now, float dt, float width, float height);
    void network(double now) { link_.tick(now); }           // while the picture stands
    void draw();
    void touch(int finger, bool down, float x, float y);    // pixels
    void button(Button b, bool down);
    void address(uint32_t ip) { if (ip) join(ip); }
    void wake();                                            // the connection may be gone

    bool padUsed = false;                                   // the last thing used was a button: shows what is chosen
    bool showing(const std::string& screen) const;          // or about to be
    bool visible(const std::string& screen) const { auto i = screens_.find(screen); return i != screens_.end() && i->second->active; }
    bool moving() const { return !changes_.empty(); }
    Node& screen(const std::string& name) {                 // empty when the data has no such screen
        auto& s = screens_[name];
        if (!s) { s = std::make_unique<Node>(); s->active = false; }
        return *s;
    }
    const Names& wanted() const { return wanted_; }

private:
    struct Change { Names screens; float time; std::function<void()> then; int phase = 0; float alpha = 0; std::vector<Node*> out, in; };
    enum Effect { Idle, Hold, Activated, Shrink };
    struct Side {                                           // one of the two answers
        Node *button = nullptr, *circle = nullptr, *light = nullptr;
        Effect effect = Idle;
        float t = 0;
        bool again = false, dummy = false, hold = false;    // hold: it has to be held
        double pressed = -1;
    };
    struct Finger { Node* node = nullptr; bool down = false, dragging = false; playlink::Vec start, at; float scroll = 0; bool swipe = false; };

    // ScreenManager
    void set(Names screens, float time = 0.5f, std::function<void()> then = nullptr);
    void push(const std::string& screen);
    void changing(float dt);
    void enabled(Node& canvas), disabled(Node& canvas);

    // MessageSource
    void receive(const kip::Json& message);
    void join(uint32_t ip);
    void joining();
    void player();
    void lost(const char* title, const char* body, const char* right, std::function<void()> close);
    void wait(const std::string& text, bool menu = false);
    void waiting(const std::string& text, bool menu);
    bool bio() const { return showing("BioFactionSelect") || showing("BioCharacterSelect") || showing("BioCharacter"); }
    void tiebreaker();

    // Screens
    void consoles();
    void rows();
    void select(const std::string& faction, int count);
    void character(int index);
    void turn(int by);
    void effect(Side& s, Effect e, bool again);
    void sides(float dt);

    // Fingers
    void press(Node* n);
    void release(Node* n, bool click);
    void click(Node& n);
    void call(const std::string& canvas, const std::string& method, const std::string& with);
    Node* under(float x, float y);
    std::vector<Node*> handlers();
    void focus(int dx, int dy);
    Node* first();
    std::string canvasOf(const Node* n) const;

    const std::string& say(const std::string& key) const { auto i = texts_.find(key); return i == texts_.end() ? key : i->second; }

    playlink::ugui::Stage& stage_;
    Link& link_;
    kip::Discovery& finder_;
    Device& device_;
    Texts texts_;
    bool polish_;
    std::map<std::string, std::unique_ptr<Node>> screens_;
    std::map<std::string, int> order_;
    float width_ = 1, height_ = 1, scale_ = 1;
    double now_ = 0, began_ = -1, clock_ = 0;

    Names wanted_, behind_;
    std::deque<Change> changes_;
    int boot_ = 0;

    // MessageSource
    int direction_ = 0;                                     // of the last choice: 1 left, 2 right
    bool breakerMode_ = false, breakerState_ = false, process_ = true, waitingForBreaker_ = false, wasConnected_ = false, buzzing_ = false;
    double nextBuzz_ = 0;
    int player_ = -1;
    std::string node_;
    uint32_t lastIp_ = 0;
    enum { Nothing, Connecting, Joining, Signing } flow_ = Nothing;
    std::function<void()> closeLost_;

    // Screens
    std::vector<std::pair<std::string, uint32_t>> found_;
    double nextPoll_ = 0;
    std::unique_ptr<Node> row_;
    float scroll_ = 0;
    Names back_{"JoinScreen"};
    std::string faction_ = "human";
    int index_ = 0, count_ = 0;
    bool noSwipe_ = false;
    Side left_, right_;

    std::map<int, Finger> fingers_;
    Node* focus_ = nullptr;
    std::map<Button, Node*> keys_;                          // what a button of the device holds down
};

} // namespace apes
