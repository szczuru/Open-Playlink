// A keyboard on the screen, for fingers, sticks and buttons. A real keyboard, or the one of Steam (STEAM + X), types into it as well.
// It has its own free font, since the games keep theirs to themselves.
#pragma once
#include "../../core/program.hpp"

#include <map>

extern "C" const unsigned char deck_font[], deck_font_end[];       // Liberation Sans, a part of the program

class Letters {
public:
    Letters(playlink::Gpu& gpu, float scale);
    float width(const std::string& utf8, float size);
    void draw(const std::string& utf8, float x, float baseline, float size, uint32_t colour);       // units of a picture 720 high
    void box(float x, float y, float w, float h, uint32_t colour);
private:
    struct Glyph { int texture = 0, w = 0, h = 0, x = 0, y = 0; float advance = 0; };
    const Glyph& glyph(char32_t c, float size);
    void quad(int texture, float x, float y, float w, float h, uint32_t colour);
    playlink::Gpu& gpu_;
    float scale_;
    int white_ = 0;
    std::map<std::pair<char32_t, int>, Glyph> glyphs_;
};

class Keyboard {
public:
    Keyboard(Letters& letters, float width, bool polish) : letters_(letters), width_(width), polish_(polish) {}
    bool open() const { return open_; }
    void start(const playlink::TextRequest& r);
    void draw();
    void touch(float x, float y);                   // a finger has come down
    void button(playlink::Button b);
    void type(const std::string& utf8);             // of a real keyboard
    void erase();
    void close(bool ok);
    bool take(std::string& text, bool& ok);         // true once when it has been closed
private:
    enum { Shift = 1, Accents, Space, Erase, Cancel, Accept };          // in place of a letter
    struct Key { float x, y, w; char32_t c; };
    std::vector<Key> keys() const;
    std::string label(char32_t c) const;
    void press(char32_t c);
    Letters& letters_;
    float width_;
    bool polish_, open_ = false, done_ = false, ok_ = false, shift_ = false, accents_ = false, address_ = false;
    std::string title_;
    std::u32string text_;
    size_t most_ = 0, at_ = 0;                      // at_: the key that the buttons have chosen
};
