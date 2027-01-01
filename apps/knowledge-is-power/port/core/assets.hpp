// Texts and picture tables prepared by the byo-apk tool from the user's own APK.
#pragma once
#include "canvas.hpp"
#include "wire.hpp"

#include <map>

namespace kip {

struct IFiles {
    virtual ~IFiles() = default;
    virtual bool read(const std::string& path, wire::Bytes& out) = 0;      // relative to the asset root
};

// Sizes, borders and padding in units of the original. The atlas may hold a smaller picture: its texels have their own
// numbers, t..., and `k` says how many of them a unit has.
struct Sprite {
    int atlas, x, y, w, h, bl, br, bt, bb, pl, pr, pt, pb;
    int tw, th, tl, tr, tt, tb;
    float kx, ky;
};

class Assets {
public:
    explicit Assets(IFiles& files) : files_(files) {}
    void load(const std::string& language);         // e.g. "pl", "en-us"; falls back to English
    bool present() const { return present_; }       // false: placeholders are used
    bool wrongFormat() const { return wrongFormat_; }
    const std::string& language() const { return language_; }
    const std::vector<std::string>& languages() const { return languages_; }     // those that can be chosen

    std::string text(const std::string& id) const;
    std::string text(const std::string& id, const std::string& arg) const;      // replaces {0}
    const std::vector<std::string>& facts() const { return facts_; }

    IFiles& files() const { return files_; }
    const Sprite* sprite(const std::string& name) const;
    std::vector<std::string> frames(const std::string& prefix) const;      // names of the pictures of an animation, in order
    const std::vector<std::string>& atlases() const { return atlases_; }

private:
    bool loadTexts(const std::string& language);
    IFiles& files_;
    bool present_ = false, wrongFormat_ = false;
    std::string language_ = "en";
    std::map<std::string, std::string> texts_;
    std::map<std::string, Sprite> sprites_;
    std::vector<std::string> atlases_, facts_, languages_;
};

} // namespace kip
