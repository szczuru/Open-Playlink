// The widgets of the original (UMG of Unreal Engine 4.19): layout, animations, drawing and touches. The descriptions of the
// screens are made from the user's APK by byo-apk/widgets.py.
#pragma once
#include "../../../../shared/core/painter.hpp"
#include "../../../knowledge-is-power/port/core/json.hpp"

#include <array>
#include <map>

namespace agenda {

using playlink::Matrix;
using playlink::Painter;
using playlink::Rect;
using playlink::Vec;
using Tint = std::array<float, 4>;              // linear, as everywhere in the engine

enum Visibility { Visible, Collapsed, Hidden, Untouchable, SelfUntouchable };
enum class Kind { Canvas, Overlay, Column, Row, Grid, Scale, Scroll, Border, Button, Image, Text, Spacer, Progress, Screen, Field };
enum Drawn { Nothing, Box, Frame, Whole };

struct Brush {
    std::string image;
    float w = 32, h = 32;
    int draw = Whole;
    float margin[4] = {};
    Tint tint{{1, 1, 1, 1}};
};

struct Slot {
    float offset[4] = {0, 0, 100, 30}, anchor[4] = {}, align[2] = {}, pad[4] = {};
    bool fit = false;               // canvas: as large as its content
    int order = 0, h = 0, v = 0, column = 0, row = 0;       // h, v: 0 fill, 1 start, 2 centre, 3 end
    float fill = -1;                // boxes: share of the free space, or -1
};

class Screen;

struct Widget {
    Kind kind = Kind::Canvas;
    std::string name;
    Screen* owner = nullptr;
    Widget* parent = nullptr;
    int visibility = Visible;
    float shift[2] = {}, angle = 0, zoom[2] = {1, 1}, shear[2] = {}, pivot[2] = {0.5f, 0.5f};
    Slot slot;
    std::vector<std::unique_ptr<Widget>> children;

    Brush brush, pressed;
    Tint colour{{1, 1, 1, 1}}, content{{1, 1, 1, 1}};       // of the brush; of everything inside
    float opacity = 1;
    bool light = false;
    float pad[4] = {}, size[2] = {1, 1};
    std::vector<float> columns, rows;                       // shares of the free space in a grid
    int stretch = 0;                                        // 0 both ways, 1 only smaller, 2 only larger
    std::string text, sound;
    int font = 0, justify = 0;
    float points = 24, wrapAt = 0, least = 0;
    bool wrap = false;
    float percent = 0, scroll = 0, scrollEnd = 0, speed = 0;
    std::unique_ptr<Screen> screen;

    // Results of the layout.
    Vec desired;
    Matrix at;                                              // from this widget to the screen
    float w = 0, h = 0;
    Rect cut;                                               // what can be seen of it at most
    int number = 0;                                         // for the program: which entry of a list

    bool shown() const { return visibility != Collapsed && visibility != Hidden; }
    void show(bool on, int as = SelfUntouchable) { visibility = on ? as : Collapsed; }

    std::string measured;                                   // what the last measurement was for, and its result
    float measuredWrap = -1, lastWidth = 0;
    Vec measure;
};

// Descriptions of all screens and what they need to work.
struct Theme {
    kip::Json widgets;
    int fonts[3] = {};                                      // of titles, of texts, the default of the engine
    std::map<std::string, kip::Json> texts;                 // by language
    std::string language = "en-US";
    bool chosen = false;                                    // by the player: the PS4 does not change it
    std::function<void(const std::string&)> play;           // a sound
    std::string say(const std::string& key) const;
};

// One screen, or a part that several of them use.
class Screen {
public:
    static std::unique_ptr<Screen> make(Theme& theme, const std::string& name, const kip::Json* settings = nullptr);
    virtual ~Screen() = default;

    std::string name;
    std::unique_ptr<Widget> root;
    float pad[4] = {};
    // Settings of a part.
    int number = 0;
    bool isAgenda = false, isGoal = false, isPrediction = false, isRole = false, isTrust = false;
    std::string title, description, picture, largePicture;

    std::function<void(const std::string&)> onEvent, onFinished;        // of the animations

    Widget* find(const std::string& name);                  // never null: what does not exist is a widget that nobody sees
    Screen* part(const std::string& name) { return find(name)->screen.get(); }
    void set(const std::string& widget, const std::string& text) { find(widget)->text = text; }

    void play(const std::string& animation, float from = 0, bool forever = false);
    void stop(const std::string& animation);
    bool playing(const std::string& animation) const;
    void tick(float dt);                                    // with its parts

    Theme* theme = nullptr;

private:
    friend struct Layout;
    struct Track { std::string kind; Widget* target = nullptr; const kip::Json* data = nullptr; };
    struct Animation { float length = 0; std::vector<Track> tracks; };
    struct Player { std::string name; float time = 0; bool forever = false, fresh = true; };
    std::unique_ptr<Widget> build(const kip::Json& j, Widget* parent);
    static Brush brush(const kip::Json& j);
    void apply(const Animation& a, float time);
    void events(const Animation& a, float from, float to, bool first);

    std::map<std::string, Widget*> names_;
    std::map<std::string, Animation> animations_;
    std::vector<Player> players_;
    static Widget nowhere_;
};

// `scale`: pixels of the screen for one unit of the layout.
void arrange(Screen& s, Painter& p, const Matrix& at, float w, float h);
void paint(Screen& s, Painter& p, const Widget* held);
// Topmost widget at a point of the screen that takes touches; null when there is none.
Widget* touched(Screen& s, float x, float y);
Widget* above(Widget* w, Kind kind);                        // the widget itself or the nearest one around it of that kind
void reveal(Widget* scroller, Widget* child);

uint32_t screenColour(const Tint& t);

} // namespace agenda
