// The screens of the original as trees of widgets (ui.json, prepared from the user's APK). Ui fills them with the state of the game.
#pragma once
#include "assets.hpp"
#include "widget.hpp"

#include <array>
#include <memory>

namespace kip {

struct Node {
    std::string name;
    bool active = true;
    float x = 0, y = 0, turn = 0, sx = 1, sy = 1;       // units of a 2048 x 1152 screen, degrees counterclockwise
    bool panel = false, clips = false;
    int panelDepth = 0, depth = 0;
    float alpha = 1;                                    // of a panel
    float clipX = 0, clipY = 0, clipW = 0, clipH = 0;
    Colour colour;
    Widget look;
    std::string textId;
    int mark = 0;                                       // number under which the timelines move it
    int palette = 0;                                    // which colour of the current room it takes, 0 = keeps its own
    bool keepAlpha = false;
    Node* parent = nullptr;
    std::vector<std::unique_ptr<Node>> children;

    // Descendant by names, e.g. "SharedVisuals/Label": every name may lie at any depth below the previous one.
    // A missing node gives an unused one, so that another release of the app cannot crash the port.
    Node& at(const char* path);
    bool exists() const { return parent || !children.empty() || !name.empty(); }
    Node& show(bool on = true) { active = on; return *this; }
    Node& say(const std::string& text) { look.text = text; textId.clear(); return *this; }
    Node& tint(Colour c) { colour = c; return *this; }
    Node& fade(float a) { colour.a = a; return *this; }
    Node& scale(float k) { sx = sy = k; return *this; }
    Node& place(float px, float py) { x = px; y = py; return *this; }
    Node& grow(float dw, float dh);                     // every picture below; labels keep their size
    Node& deeper(int by);
    Node& copyTo(Node& parent);                         // a clone, switched on
    Node& tag(const char* what, Colour c);              // colours every descendant with this name
    void only(const char* keep);                        // switches off every other child
    Affine world() const;                               // to the 1920 x 1080 canvas
    Rect rect() const;                                  // bounds on the canvas
};

struct Timeline;
using Palette = std::array<Colour, 7>;      // plain, first and second of the background, the same darker, highlight, slot of a power

class Stage {
public:
    bool load(Assets& assets);
    bool ready() const { return !screens_.empty(); }
    Node& operator[](const std::string& name);          // the pristine tree; copy() it before changing it
    std::unique_ptr<Node> copy(const std::string& name);
    // By the end of its path, e.g. "Bust/Timeline". Null when the assets have none.
    const Timeline* timeline(const std::string& screen, const std::string& path) const;
    const Palette* palette(int type) const { auto it = palettes_.find(type); return it == palettes_.end() ? nullptr : &it->second; }
    static void recycle(std::vector<std::unique_ptr<Node>>& trees);     // empties the list; the next copies use the nodes again
    static void draw(ICanvas& c, const std::vector<Node*>& roots, const Assets& assets);
    static float centre;            // where the middle of the trees lies on the canvas, 960 unless the picture is narrower

private:
    std::map<std::string, std::unique_ptr<Node>> screens_;
    std::map<std::string, std::map<std::string, std::shared_ptr<Timeline>>> timelines_;
    std::map<int, Palette> palettes_;
};

} // namespace kip
