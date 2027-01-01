#include "ui_parts.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace kip {

static const Colour kWhite{1, 1, 1, 1}, kDark{0.13f, 0.1f, 0.2f, 1}, kShade{0, 0, 0, 0.72f}, kYellow{1, 0.8f, 0.2f, 1};
static const Rect kScreen{0, 0, 1920, 1080};
using rules::kUnit;
static const Rect kAnswerArea{0, rules::kTopBar, 1920, 1080 - rules::kTopBar};

// Buttons of the original: 906 x 408 units, 76 apart, 80 from the edges.
Rect Ui::answerRect(int i) {
    return {(80 + (i % 2) * 982) * kUnit, (190 + (i / 2) * 484) * kUnit, 906 * kUnit, 408 * kUnit};
}
static Rect linkRect(int slot) { return {90 + (slot % 3) * 600.f, slot < 3 ? 330.f : 760.f, 540, 250}; }
static const Rect kSortCard{610, 480, 700, 330}, kSlider{260, 640, 1400, 60};
static constexpr float kSortSwipe = 350 * kUnit;     // where the bucket of the original begins

static Colour fade(Colour c, float a) { c.a *= a; return c; }

Ui::Ui(Client& client, Assets& assets, Discovery& discovery, IHost& host)
    : client_(client), assets_(assets), discovery_(discovery), host_(host) {}

// --- input ------------------------------------------------------------------

const Ui::Region* Ui::hit(float x, float y) const {
    const Region* found = nullptr;
    auto far = [&](const Region& r) { return std::hypot(x - r.r.x - r.r.w / 2, y - r.r.y - r.r.h / 2); };
    for (size_t i = regions_.size(); i-- > 0;) {
        const Region& r = regions_[i];
        if (!r.r.has(x, y) || (found && r.kind != ZipHead)) continue;
        if (!found || far(r) < far(*found)) found = &r;     // the areas of neighbouring sliders overlap
        if (found->kind != ZipHead) break;
    }
    return found;
}

bool Ui::pressed(Kind k, int i) const {
    for (auto& f : fingers_) if (f.second.kind == k && f.second.index == i) return true;
    return false;
}

void Ui::down(int finger, float x, float y) {
    const Region* r = hit(x, y);
    const auto& s = client_.state();
    if (s.screen == Screen::Trivia && (r ? r->kind == AnswerButton || r->kind == ZipHead : !menu_ && !s.paused && !s.popup.open && !s.factOpen)) {
        // Gloop catches every finger that lands on it. Next to a clean answer only the small splats do.
        bool clean = r && r->index < (int)s.trivia.paint.size() && s.trivia.paint[r->index] == 0;
        float px = x, py = y;
        playArea(px, py);
        if (client_.onPaint(px, py, clean)) {
            fingers_[finger] = {Wipe, 0, {}, x, y, x, y, x};
            client_.wipePaint(px, py, px, py);
            return;
        }
    }
    if (!r) return;
    Finger f{r->kind, r->index, r->r, x, y, x, y, x};
    progress_ = now_;
    switch (f.kind) {
    case AnswerButton:
        if (f.index < (int)s.trivia.ice.size() && s.trivia.ice[f.index] > 0) { client_.tapIce(f.index); f.kind = Shield; }
        else client_.beginAnswer(f.index);
        break;
    case BombTouch: client_.touchBomb(f.index); break;
    case SortCard: client_.beginSort(); break;
    case LinkCard: client_.beginLink(f.index); break;
    case Start: client_.holdStart(true); break;
    case LockTouch: client_.tapLock(f.index); break;
    case BugTouch: client_.tapBug(); break;
    case ZipHead: client_.holdZip(f.index, true); f.frameX = s.trivia.zips[f.index].share; break;
    case OrderWord: client_.beginOrder(f.index); break;
    case LetterKey: client_.holdLetter(f.index); break;
    case Prism: prismSpeed_ = 0; prismSnap_ = -1; prismFrom_ = prism_; break;
    default: break;
    }
    fingers_[finger] = f;
    if (f.kind == Slider) move(finger, x, y);
}

void Ui::move(int finger, float x, float y) {
    auto it = fingers_.find(finger);
    if (it == fingers_.end()) return;
    Finger& f = it->second;
    const float px = f.x, py = f.y;
    float gx = x, gy = y;
    playArea(gx, gy);
    f.x = x;
    f.y = y;
    if (f.kind == Slider) {
        const Rect& r = slider_.w > 0 ? slider_ : kSlider;
        client_.moveGuess((x - r.x) / r.w);
    }
    if (f.kind == ZipHead && f.index < (int)client_.state().trivia.zips.size()) {
        float ax, ay;
        rules::zipAcross(client_.state().trivia.zips[f.index].direction, ax, ay);
        client_.pullZip(f.index, f.frameX + ((x - f.x0) * ax - (y - f.y0) * ay) / kUnit / (2 * (ax * ax + ay * ay)));
    }
    if (f.kind == OrderWord) {
        const Region* r = hit(x, y);
        if (r && r->kind == OrderWord) client_.extendOrder(r->index);
    }
    if (f.kind == Prism) prism_ = prismFrom_ + (x - f.x0) / kUnit / kPrismDepth * 57.29578f;      // the side in front follows the finger
    if (f.kind == Character && std::hypot(x - f.x0, y - f.y0) > 30) f.kind = Wheel;
    if (f.kind == Wheel) wheel_ = std::clamp(wheel_ + (py - y) / kUnit / 1610 * 57.29578f, -15.6f, 15.6f);
    if (f.kind == AnswerButton && !f.r.has(x, y) && client_.onPaint(gx, gy, false)) {
        client_.cancelAnswer();     // it left the answer to wipe, so it does not answer any more
        f.kind = Wipe;
    }
    if (f.kind == Wipe) {
        float fx = px, fy = py;
        playArea(fx, fy);
        client_.wipePaint(fx, fy, gx, gy);
    }
}

void Ui::up(int finger, float x, float y) {
    auto it = fingers_.find(finger);
    if (it == fingers_.end()) return;
    Finger f = it->second;
    fingers_.erase(it);
    bool inside = f.r.has(x, y);
    switch (f.kind) {
    case AnswerButton:
        if (inside) client_.chooseAnswer(f.index); else client_.cancelAnswer();
        return;
    case SortCard:
        {
        // Beyond the edge of a bucket, or thrown towards it.
        const float dx = x - f.x0;
        const bool thrown = std::fabs(f.speed) > 1500 && std::fabs(dx) > 60 && (f.speed > 0) == (dx > 0);
        sortX_ = sortFrom_ = dx / kUnit;
        if (std::fabs(dx) >= kSortSwipe * (dual_ ? kDualX : 1) || thrown) {
            const int before = client_.state().sorting.current;
            client_.dropSort(dx < 0);
            if (client_.state().sorting.current != before) { sortDone_ = now_; sortX_ = 0; }
        } else client_.cancelSort();
        return;
    }
    case LinkCard: {
        const auto& l = client_.state().linking;
        const Region* r = hit(x, y);
        if (r && r->kind == LinkCard && r->index != f.index && r->index < (int)l.answers.size()) { client_.finishLink(r->index); return; }
        client_.cancelLink();
        return;
    }
    case Start: client_.holdStart(false); return;
    case ZipHead: client_.holdZip(f.index, false); return;
    case OrderWord: client_.endOrder(); return;
    case LetterKey: if (inside) client_.chooseLetter(f.index); else client_.holdLetter(-1); return;
    case Prism:
        if (std::hypot(x - f.x0, y - f.y0) < 20) {
            const Rect front{960 - 262 * kUnit, 540 - 115 * kUnit, 525 * kUnit, 330 * kUnit};
            if (front.has(x, y)) client_.chooseFace(frontFace(false));
        } else prismSpeed_ = prismThrown_ = f.speed / kUnit / kPrismDepth * 57.29578f;
        return;
    case OddAnswer: if (inside) client_.chooseOdd(f.index); return;
    default: if (inside) click(f.kind, f.index);
    }
}

void Ui::click(Kind k, int i) {
    const auto& s = client_.state();
    switch (k) {
    case Join:
        if (i < (int)discovery_.consoles().size()) { client_.sound("JOIN_PS4_BUTTON_CLICKED"); join(discovery_.consoles()[i].ip); }
        break;
    case EnterIp:
        client_.sound("GENERIC_BUTTON_CLICKED");
        editingAddress_ = true;
        host_.requestText(t("EnterIpInstruction"), lastAddress, 15, true);
        break;
    case CancelJoin: client_.leave(); break;
    case PopupClose: client_.sound("GENERIC_BUTTON_CLICKED"); client_.dismissPopup(); break;
    case EditName:
        client_.sound("PROFILE_NAME_SELECTED");
        editingAddress_ = false;
        host_.requestText(t("EnterNameTitle"), s.name, 12, false);
        break;
    case NameNext: client_.submitName(s.name); break;
    case Character: client_.selectAvatar(kCharacters[i].id); break;
    case CharacterNext: client_.lockAvatar(); break;
    case Back: client_.profileBack(); break;
    case Confirm: client_.confirmProfile(); break;
    case Continue: client_.pressContinue(); break;
    case Fact: client_.toggleFact(); break;
    case GuessConfirm: client_.confirmGuess(); break;
    case CategoryDoor: client_.chooseCategory(i); break;
    case AbilityCard: client_.chooseAbility(i); break;
    case AbilityBack: client_.clearAbility(); break;
    case Target: client_.toggleTarget(i); break;
    case AbilityConfirm: client_.confirmAbility(); break;
    case PowerPick: client_.pressOverrule(); break;
    case MenuLeave: menu_ = false; client_.leave(); break;
    case MenuExit: client_.leave(); host_.quit(); break;
    case MenuCancel: menu_ = false; break;
    case OpenMenu: client_.sound("GENERIC_BUTTON_CLICKED"); menu_ = true; break;
    case OpenHelp: client_.sound("GENERIC_BUTTON_CLICKED"); menu_ = false; if (s.popup.open) client_.dismissPopup(); page_ = Page::Help; break;
    case OpenAddress: client_.sound("GENERIC_BUTTON_CLICKED"); page_ = Page::Address; break;
    case OpenConsoles: client_.sound("JOIN_PS4_BUTTON_CLICKED"); page_ = Page::Consoles; break;
    case AddressConnect: {
        uint32_t ip;
        client_.sound("GENERIC_BUTTON_CLICKED");
        if (parseAddress(lastAddress, ip)) join(ip); else noticeUntil_ = now_ + 3;
        break;
    }
    case PageBack:
        client_.sound("GENERIC_BUTTON_CLICKED");
        if (languageMenu_) languageMenu_ = false;
        else page_ = page_ == Page::Address ? Page::Help : Page::Main;
        break;
    case Reconnect: client_.sound("GENERIC_BUTTON_CLICKED"); client_.dismissPopup(); join(lastIp_); break;
    case Unroll: client_.sound("KNOWLEDGE_SCROLL_CLICK"); factUnrolled_ = true; break;
    case Shoot: client_.sound("TAKE_PHOTO"); flash_ = now_; host_.takePhoto(); break;
    case Retake: client_.sound("MISC_CAMERA_BUTTONS"); host_.clearPhoto(); break;
    case PhotoNext: client_.sound("CONFIRM_BUTTON_CLICKED"); client_.photoDone(); break;
    case NoPhoto: host_.clearPhoto(); client_.photoDone(); break;
    case Mute: muted = !muted; client_.sound("GENERIC_BUTTON_CLICKED"); break;
    case LanguageMenu: client_.sound("GENERIC_BUTTON_CLICKED"); menu_ = false; languageMenu_ = true; break;
    case Language: client_.sound("GENERIC_BUTTON_CLICKED"); languageMenu_ = false; host_.setLanguage(kLanguages[i].code); break;
    default: break;
    }
}

void Ui::back() {
    const auto& s = client_.state();
    if (menu_) menu_ = false;
    else if (languageMenu_) languageMenu_ = false;
    else if (s.popup.open) client_.dismissPopup();
    else if (s.screen == Screen::Initial && page_ != Page::Main) click(PageBack, 0);
    else if (s.screen == Screen::PowerPlay && s.ability.chosen >= 0) client_.clearAbility();
    else if (s.screen == Screen::Avatar || s.screen == Screen::Portrait || s.screen == Screen::ConfirmProfile) client_.profileBack();
}

void Ui::menu() { menu_ = !menu_; }

void Ui::entered(const std::string& text) {
    if (text.empty()) return;
    if (editingAddress_) {
        uint32_t ip;
        if (parseAddress(text, ip)) { lastAddress = text; join(ip); }
        else { notice_ = t("Port_InvalidIp"); noticeUntil_ = now_ + 3; }
    } else {
        size_t from = text.find_first_not_of(' '), to = text.find_last_not_of(' ');
        if (from != std::string::npos) client_.submitName(text.substr(from, to - from + 1));
    }
}

// --- time -------------------------------------------------------------------

void Ui::playArea(float& x, float& y) const {
    if (!dual_) return;
    x /= kDualX;
    y = y / kDualY + rules::kTopBar;
}

void Ui::setupBombs() {
    static const float start[13][2] = {{-1, 1}, {0, .75f}, {1, 1}, {.75f, 0}, {1, -1}, {0, -.75f}, {-1, -1}, {-.75f, 0},
                                       {-.5f, .5f}, {.5f, .25f}, {.5f, -.5f}, {-.25f, -.5f}, {0, 0}};
    static const float direction[8] = {345, 195, 165, 330, 210, 150, 315, 135};
    std::vector<int> free(13);
    for (int i = 0; i < 13; ++i) free[i] = i;
    bombs_.clear();
    for (size_t i = 0; i < client_.state().trivia.bombOwner.size() && !free.empty(); ++i) {
        int k = rand() % (int)free.size(), p = free[k];
        free.erase(free.begin() + k);
        float a = direction[rand() % 8] * 3.14159265f / 180;
        bombs_.push_back({start[p][0] * kAnswerArea.w / 2 / kUnit, start[p][1] * kAnswerArea.h / 2 / kUnit, std::cos(a), std::sin(a)});
    }
}

void Ui::update(double now) {
    float dt = (float)std::clamp(now - now_, 0.0, 0.1);
    now_ = now;
    if (!stageTried_) { stageTried_ = true; stage_.load(assets_); }
    for (auto& f : fingers_) {
        if (f.second.kind == ZipHead) continue;     // keeps its starting point there
        if (dt > 0) f.second.speed = 0.5f * f.second.speed + 0.5f * (f.second.x - f.second.frameX) / dt;
        f.second.frameX = f.second.x;
    }
    sortX_ *= std::pow(0.7f, dt * 60);      // the original goes 0.3 of the way back in every frame
    const auto& s = client_.state();
    bool searching = s.screen == Screen::Initial && client_.link().status() != ConnectionStatus::Trying
        && client_.link().status() != ConnectionStatus::Connected;
    if (searching) discovery_.start(); else discovery_.stop();
    discovery_.tick(now);

    if (s.screenSince != screenSeen_) {
        // A new screen must not react to a finger that pressed the previous one.
        screenSeen_ = s.screenSince;
        fingers_.clear();
        sortX_ = 0;
        sortDone_ = -10;
        progress_ = now;
        if (s.screen == Screen::Trivia) setupBombs();
    }
    if (kDecades) updateDecades(dt);
    if (s.screen == Screen::Trivia && !s.paused && !s.sent)
        for (size_t i = 0; i < bombs_.size(); ++i) {
            if (i < s.trivia.bombBlockUntil.size() && s.trivia.bombBlockUntil[i] > 0) continue;
            Bomb& b = bombs_[i];
            b.x += b.dx * rules::kBombSpeed * dt;
            b.y += b.dy * rules::kBombSpeed * dt;
            // They bounce with their edge, not with their centre.
            float hx = kAnswerArea.w / 2 / kUnit - rules::kBombRadius, hy = kAnswerArea.h / 2 / kUnit - rules::kBombRadius;
            if (std::fabs(b.x) > hx) { b.dx = -b.dx; b.x = std::clamp(b.x, -hx, hx); }
            if (std::fabs(b.y) > hy) { b.dy = -b.dy; b.y = std::clamp(b.y, -hy, hy); }
        }
}

// --- building blocks --------------------------------------------------------

void Ui::panel(ICanvas& c, Rect r, Colour tint, bool lit) {
    if (!c.sprite(lit ? "answer_button_off" : "answer_button_on", r, tint)) {
        c.round(r, 40, {tint.r * 0.75f, tint.g * 0.72f, tint.b * 0.65f, tint.a});
        c.round({r.x, r.y, r.w, r.h - 10}, 40, {tint.r * 0.96f, tint.g * 0.93f, tint.b * 0.86f, tint.a});
    }
}

void Ui::button(ICanvas& c, Rect r, const std::string& label, Kind k, int i, bool enabled) {
    Colour fill = enabled ? kYellow : Colour{0.5f, 0.5f, 0.55f, 1};
    bool held = pressed(k, i);
    c.round(r.moved(0, 8), r.h / 2, {0, 0, 0, 0.35f});
    Rect b = held ? r.moved(0, 6) : r;
    c.round(b, r.h / 2, held ? mix(fill, kDark, 0.15f) : fill);
    c.text(Font::Title, label, {b.x + r.h * 0.35f, b.y, b.w - r.h * 0.7f, b.h}, r.h * 0.45f, kDark);
    if (enabled) region(r, k, i);
}

void Ui::timer(ICanvas& c) {
    const auto& k = client_.state().clock;
    if (k.limit <= 0) return;
    float share = std::clamp(k.left() / k.limit, 0.f, 1.f);
    c.round({60, 24, 1800, 22}, 11, {0, 0, 0, 0.4f});
    if (share > 0.01f) c.round({60, 24, 1800 * share, 22}, 11, share < 0.25f ? Colour{0.95f, 0.3f, 0.25f, 1} : kYellow);
}

void Ui::portrait(ICanvas& c, Rect r, const PlayerSlot& p) {
    c.round(r, r.w / 2, p.colour);
    if (p.image.empty() || !c.image("player:" + p.image, r.inset(r.w * 0.12f), kWhite)) {
        std::u16string n = toUtf16(p.name);
        c.text(Font::Title, toUtf8(n.substr(0, 1)), r, r.h * 0.6f, kWhite);
    }
}

void Ui::drawOwnPortrait(ICanvas& c, float size) {
    const auto& s = client_.state();
    c.clear({0.98f, 0.76f, 0.2f, 1});
    if (!photo.empty() && c.image(photo, {0, 0, size, size}, kWhite)) return;
    c.round({size * 0.06f, size * 0.06f, size * 0.88f, size * 0.88f}, size * 0.44f, {1, 0.9f, 0.55f, 1});
    for (auto& k : kCharacters)
        if (s.lockedAvatar == k.id && c.image(std::string("tex/avatar_") + k.picture + ".png", {size * 0.1f, size * 0.06f, size * 0.8f, size * 0.88f}, kWhite))
            return;
    c.text(Font::Title, toUtf8(toUtf16(s.name).substr(0, 1)), {0, 0, size, size}, size * 0.6f, kDark);
}

// --- screens ----------------------------------------------------------------

void Ui::drawInitial(ICanvas& c) {
    std::string logo = "tex/logo_" + assets_.language() + ".png";
    if (!c.image(logo, {560, 50, 800, 430}) && !c.image("tex/logo_en.png", {560, 50, 800, 430}))
        c.text(Font::Title, kDecades ? "KIP 2" : "KIP", {560, 90, 800, 300}, 220, kWhite);
    if (!assets_.present())
        c.text(Font::Body, t(assets_.wrongFormat() ? "Port_WrongAssets" : "Port_NoAssets"), {260, 390, 1400, 130}, 36, kYellow);
    auto status = client_.link().status();
    if (status == ConnectionStatus::Trying || status == ConnectionStatus::Connected) {
        c.text(Font::Title, t("Port_Connecting"), {360, 560, 1200, 120}, 64, kWhite);
        button(c, {710, 760, 500, 120}, t("Port_Cancel"), CancelJoin);
        return;
    }
    const auto& list = discovery_.consoles();
    c.text(Font::Title, t(list.empty() ? "GameSearchMessage" : "ChoosePS4GameListHeader"), {260, 520, 1400, 80}, 46, kWhite);
    for (int i = 0; i < (int)list.size() && i < 3; ++i) {
        std::string label = list[i].name.empty() ? std::to_string(list[i].ip >> 24) + "…" : list[i].name;
        if (!list[i].awake) label += " – " + t("Port_Rest");
        else if (!list[i].app.empty()) label += " – " + list[i].app;
        button(c, {460, 610 + i * 105.f, 1000, 90}, label, Join, i, list[i].awake);
    }
    button(c, {660, 950, 600, 90}, t("EnterIpButtonLabel"), EnterIp);
    for (auto& l : kLanguages) if (assets_.language() == l.code) button(c, {1420, 950, 440, 90}, l.name, LanguageMenu);
}

void Ui::drawLanguages(ICanvas& c) {
    c.text(Font::Title, t("Port_Language"), {260, 30, 1400, 110}, 70, kWhite);
    int shown = 0;
    for (int i = 0; i < (int)(sizeof kLanguages / sizeof *kLanguages); ++i) {
        const auto& known = assets_.languages();
        if (std::find(known.begin(), known.end(), kLanguages[i].code) == known.end()) continue;
        Rect r{90 + (shown % 3) * 590.f, 165 + (shown / 3) * 126.f, 560, 104};
        if (assets_.language() == kLanguages[i].code) c.round({r.x - 8, r.y - 8, r.w + 16, r.h + 24}, 60, kWhite);
        button(c, r, kLanguages[i].name, Language, i);
        ++shown;
    }
}

void Ui::drawProfile(ICanvas& c) {
    const auto& s = client_.state();
    if (s.screen == Screen::NameEntry) {
        c.text(Font::Title, t("EnterNameTitle"), {260, 200, 1400, 120}, 76, kWhite);
        Rect r{460, 400, 1000, 170};
        panel(c, r, kWhite);
        c.text(Font::Title, s.name.empty() ? "…" : s.name, r.inset(30), 80, kDark);
        region(r, EditName);
        button(c, {710, 720, 500, 130}, t("PopupConfirmButtonLabel"), NameNext, 0, !s.name.empty());
        return;
    }
    if (s.screen == Screen::ConfirmProfile) {
        c.text(Font::Title, t("ConfirmProfileTitle"), {260, 60, 1400, 110}, 72, kWhite);
        for (auto& k : kCharacters)
            if (s.lockedAvatar == k.id && (photo.empty() || !c.image(photo, {680, 180, 560, 560}, kWhite))) c.image(std::string("tex/avatar_") + k.picture + ".png", {760, 180, 400, 560});
        c.text(Font::Title, s.name, {360, 750, 1200, 100}, 76, kWhite);
        button(c, {300, 890, 500, 130}, t("Port_Cancel"), Back);
        button(c, {1120, 890, 500, 130}, t("PopupConfirmButtonLabel"), Confirm);
        return;
    }
    c.text(Font::Title, t("AvatarSelectChooseCharacterInstruction"), {260, 30, 1400, 90}, 60, kWhite);
    for (int i = 0; i < 8; ++i) {
        Rect r{110 + (i % 4) * 435.f, 130 + (i / 4) * 375.f, 395, 355};
        auto it = s.avatarAvailable.find(kCharacters[i].id);
        bool free = it == s.avatarAvailable.end() || it->second, chosen = s.selectedAvatar == kCharacters[i].id;
        c.round(r, 36, chosen ? kYellow : Colour{1, 1, 1, 0.16f});
        if (!c.image(std::string("tex/avatar_") + kCharacters[i].picture + ".png", r.inset(14), free ? kWhite : Colour{0.35f, 0.35f, 0.35f, 1}))
            if (free) c.text(Font::Title, kCharacters[i].id, r.inset(20), 44, chosen ? kDark : kWhite);
        if (!free) c.text(Font::Title, t("AvatarSelectReservedLabel"), {r.x, r.y + 140, r.w, 80}, 48, kYellow);
        else region(r, Character, i);
    }
    button(c, {110, 910, 420, 120}, t("Port_Cancel"), Back);
    auto it = s.avatarAvailable.find(s.selectedAvatar);
    bool ok = !s.selectedAvatar.empty() && (it == s.avatarAvailable.end() || it->second);
    if (!s.selectedAvatar.empty() && !ok)
        c.text(Font::Body, t("AvatarSelectCharacterAlreadyTakenInstruction"), {550, 910, 820, 120}, 40, kYellow);
    button(c, {1390, 910, 420, 120}, t("PopupConfirmButtonLabel"), CharacterNext, 0, ok);
}

// The answer stays readable: the original writes it once more on top of the ice, holes included.
void Ui::drawIce(ICanvas& c, int i, Rect r, const std::function<void(Colour ink, float down)>& write) {
    const auto& q = client_.state().trivia;
    const int perPlay = rules::kFreezeBarriersPerPlay, taps = q.iceLayers - q.ice[i];
    const float since = q.iceHit[i] < 0 ? 1e3f : client_.state().clock.elapsed - q.iceHit[i];
    if (q.ice[i] > 0) {
        const int block = q.iceLayers / perPlay - taps / perPlay, cracks = taps % perPlay;      // one block of ice per play
        const std::string face = taps / perPlay < (int)q.iceFaces.size() ? q.iceFaces[taps / perPlay] : "";
        const Quad ice = Quad::box(r.x - 13 * kUnit, r.y - 23 * kUnit, r.w + 26 * kUnit, r.h + 46 * kUnit);
        if (!c.place("tex/freeze_" + std::to_string(std::clamp(block, 1, 5)) + ".png", ice, kWhite, nullptr, face.empty() ? "" : "player:" + face))
            c.round(r, 40, {0.2f, 0.48f, 0.6f, 1});
        write({0.03f, 0.2f, 0.28f, 0.8f}, 4);
        write({0.92f, 0.97f, 0.98f, 1}, 0);
        if (cracks > 0 && !c.place("tex/crack_" + std::to_string(cracks) + ".png", ice, {1, 1, 1, 0.85f}))
            for (int k = 0; k < cracks * 3; ++k) {
                float a = (k * 5 + i) * 0.9f, x = r.x + r.w / 2, y = r.y + r.h / 2;
                c.line(x, y, x + std::cos(a) * r.w * 0.45f, y + std::sin(a) * r.h * 0.45f, 5, {1, 1, 1, 0.8f});
            }
    }
    if (since < 0.15f) c.round(r, 40, {0.68f, 1, 1, 0.235f * (1 - since / 0.15f)});
    if (taps > 0 && q.ice[i] % perPlay == 0 && since < 0.5f)      // the block bursts
        for (int k = 0; k < 16; ++k) {
            float a = k * 2.39996f, far = (0.12f + 0.055f * (k % 7) + since * 1.1f) * r.w, size = (70 + 12 * (k % 5)) * (1 - since * 1.6f);
            float x = r.x + r.w / 2 + std::cos(a) * far, y = r.y + r.h / 2 + std::sin(a) * far * 0.6f + since * since * 500;
            const Rect piece{x - size / 2, y - size / 2, size, size * 1.2f};
            if (!c.sprite("ice_particle", piece, {1, 1, 1, 1 - since * 1.6f})) c.round(piece, size * 0.2f, {0.73f, 0.99f, 0.99f, 0.9f - since * 1.6f});
        }
}

void Ui::drawPaint(ICanvas& c) {
    const auto& q = client_.state().trivia;
    auto corners = [&](const PaintPiece& p) {
        Quad a = p.corners();
        if (dual_) a = {a.x * kDualX, (a.y - rules::kTopBar) * kDualY, a.ux * kDualX, a.uy * kDualY, a.vx * kDualX, a.vy * kDualY};
        return a;
    };
    for (int l = 0; l < q.paintLayers && l < 16; ++l) {
        const PaintLayout& a = kPaintLayoutTable[q.paintLayout[l % rules::kPaintLayouts]];
        for (int i = 0; i < (int)q.paint.size() && i < 4; ++i)
            if (l < q.paint[i] && l >= q.paint[i] - 3)      // deeper layers are hidden anyway
                c.place(std::string("tex/") + a.answers[i].picture + ".png", corners(a.answers[i]), a.colour, l == q.paint[i] - 1 ? &q.wipe[i] : nullptr);
        for (auto& b : q.bits) {
            if (b.layer != l || !b.visible) continue;
            const PaintPiece& p = a.bits[b.index];
            const std::string face = p.face && l < (int)q.paintFaces.size() ? q.paintFaces[l] : "";
            c.place(std::string("tex/") + p.picture + ".png", corners(p), a.colour, &b.wipe, face.empty() ? "" : "player:" + face);
        }
    }
}

void Ui::drawPortrait(ICanvas& c) {
    c.text(Font::Title, t("AvatarSelectTakeASelfieInstruction"), {260, 30, 1400, 90}, 60, kWhite);
    const Rect r{610, 150, 700, 700};
    c.round(r.inset(-12), 400, kWhite);
    if (!photo.empty()) c.image(photo, r, kWhite); else if (feed) c.image(kLivePicture, r, kWhite); else c.round(r, 400, kDark);
    button(c, {160, 890, 700, 130}, t("Port_NoPhoto"), NoPhoto);
    if (photo.empty()) button(c, {1060, 890, 700, 130}, t("AvatarSelectTakeASelfieInstruction"), Shoot, 0, feed);
    else button(c, {1060, 890, 700, 130}, t("PopupConfirmButtonLabel"), PhotoNext);
}

void Ui::drawTrivia(ICanvas& c) {
    const auto& s = client_.state();
    const auto& q = s.trivia;
    for (int i = 0; i < (int)q.answers.size() && i < 4; ++i) {
        if (kDecades && q.hidden[i]) continue;
        Rect r = answerRect(i);
        bool held = pressed(AnswerButton, i) && !q.consumed[i];
        std::string text = withHoles(q.answers[i].text, q.redacted[i]);
        panel(c, r, q.consumed[i] ? Colour{0.55f, 0.35f, 0.35f, 1} : held ? mix(kWhite, kYellow, 0.5f) : kWhite);
        c.text(Font::Body, text, r.inset(45), 64, kDark);
        if (q.consumed[i]) c.sprite("icon_no", {r.x + r.w / 2 - 70, r.y + r.h / 2 - 70, 140, 140}, {0.85f, 0.1f, 0.1f, 1});
        drawIce(c, i, r, [&](Colour ink, float down) { c.text(Font::Body, text, r.inset(45).moved(0, down), 64, ink); });
        region(r, AnswerButton, i);
    }
    drawPaint(c);
    if (kDecades) drawEffects(c);
    // The bar with the question lies above the gloop.
    c.round({0, 0, 1920, rules::kTopBar}, 0, mix(client_.state().background, {0.05f, 0.04f, 0.1f, 1}, 0.6f));
    c.text(Font::Title, q.text, {50, 4, 1820, 78}, 46, kWhite);
    const float left = s.clock.limit > 0 ? std::clamp(s.clock.left() / s.clock.limit, 0.f, 1.f) : 0;
    if (left > 0) c.round({0, 88, 1920 * left, 12}, 6, left < 0.25f ? Colour{0.95f, 0.3f, 0.25f, 1} : kYellow);
    drawBombs(c);
    if (client_.inputBlocked() && !s.paused && q.wrongAnswers > 0 && q.bombsTouched == 0)
        c.text(Font::Title, t("FinaleWrongAnswerHint"), {460, 600, 1000, 160}, 100, {0.95f, 0.25f, 0.2f, 1});
}

void Ui::drawBombs(ICanvas& c) {
    const auto& s = client_.state();
    const auto& q = s.trivia;
    static const Colour bombColours[5] = {{.957f, 1, .298f, 1}, {1, .608f, .141f, 1}, {1, .957f, .588f, 1}, {1, .82f, .263f, 1}, {.863f, 1, .443f, 1}};
    float throb = 0.5f + 0.5f * std::sin((float)std::fmod(now_ * rules::kBombThrobFrequency, 1.0) * 6.2831853f);
    float size = 2 * rules::kBombRadius * kUnit * (rules::kBombThrobMin + (rules::kBombThrobMax - rules::kBombThrobMin) * throb);
    for (int i = 0; i < (int)bombs_.size() && i < (int)q.bombOwner.size(); ++i) {
        float x = kAnswerArea.x + kAnswerArea.w / 2 + bombs_[i].x * kUnit, y = kAnswerArea.y + kAnswerArea.h / 2 - bombs_[i].y * kUnit;
        if (dual_) { x *= kDualX; y = (y - rules::kTopBar) * kDualY; }
        Colour tint = bombColours[q.bombOwner[i] % 5];
        bool blown = q.bombBlockUntil[i] > 0;
        if (blown && s.clock.elapsed >= q.bombBlockUntil[i]) continue;
        if (blown) {
            if (c.image("tex/explosion.png", {x - 260, y - 260, 520, 520})) continue;
            c.round({x - 170, y - 170, 340, 340}, 170, {1, 0.55f, 0.1f, 0.75f});
            c.round({x - 90, y - 90, 180, 180}, 90, {1, 0.95f, 0.6f, 0.95f});
            continue;
        }
        Rect r{x - size / 2, y - size / 2, size, size};
        static const char* names[] = {"bomb_01", "bomb_02", "bomb_03", "bomb_04", "bomb_05", "bomb_06", "bomb_07"};
        if (!c.sprite(names[i % 7], r, tint)) { c.round(r, size / 2, tint); c.round(r.inset(12), size / 2, kDark); }
        region(r, BombTouch, i);
    }
}

void Ui::drawGuess(ICanvas& c) {
    const auto& g = client_.state().guess;
    timer(c);
    c.text(Font::Title, g.text, {120, 64, 1680, 250}, 62, kWhite);
    float x = kSlider.x + g.share * kSlider.w;
    c.text(Font::Title, number(g.value) + (g.unit.empty() ? "" : " " + g.unit), {std::clamp(x - 350, 40.f, 1180.f), 400, 700, 170}, 120, kYellow);
    c.round(kSlider, 30, {0, 0, 0, 0.45f});
    c.round({kSlider.x, kSlider.y, std::max(60.f, x - kSlider.x), kSlider.h}, 30, client_.state().playerColour);
    c.round({x - 65, kSlider.y - 35, 130, 130}, 65, kWhite);
    c.text(Font::Body, number(g.min), {kSlider.x - 200, 760, 400, 70}, 46, kWhite);
    c.text(Font::Body, number(g.max), {kSlider.x + kSlider.w - 200, 760, 400, 70}, 46, kWhite);
    region({kSlider.x - 90, kSlider.y - 100, kSlider.w + 180, 260}, Slider);
    button(c, {710, 890, 500, 130}, t("PopupConfirmButtonLabel"), GuessConfirm);
}

void Ui::drawSorting(ICanvas& c) {
    const auto& q = client_.state().sorting;
    timer(c);
    c.text(Font::Title, q.text, {120, 64, 1680, 200}, 56, kWhite);
    float shift = 0;
    for (auto& f : fingers_) if (f.second.kind == SortCard) shift = f.second.x - f.second.x0;
    Colour left{0.2f, 0.62f, 0.95f, 1}, right{0.95f, 0.35f, 0.6f, 1};
    c.round({40, 300, 500, 690}, 50, fade(left, shift < -kSortSwipe ? 1.f : 0.6f));
    c.round({1380, 300, 500, 690}, 50, fade(right, shift > kSortSwipe ? 1.f : 0.6f));
    c.text(Font::Title, q.leftLabel, {70, 320, 440, 200}, 56, kWhite);
    c.text(Font::Title, q.rightLabel, {1410, 320, 440, 200}, 56, kWhite);
    int leftOver = (int)q.answers.size() - q.current;
    if (q.current > 0) {
        auto& last = q.answers[q.current - 1];
        bool ok = last.chosen == last.direction;
        c.text(Font::Body, last.text, {last.chosen == 1 ? 70.f : 1410.f, 700, 440, 220}, 44, ok ? Colour{0.7f, 1, 0.6f, 1} : Colour{0.35f, 0.02f, 0.02f, 1});
    }
    if (leftOver > 0) {
        if (leftOver > 1) panel(c, kSortCard.moved(0, 24), {0.8f, 0.8f, 0.8f, 1});
        Rect r = kSortCard.moved(shift, 0);
        panel(c, r, kWhite);
        c.text(Font::Body, q.answers[q.current].text, r.inset(45), 62, kDark);
        region(kSortCard, SortCard);
    }
    c.text(Font::Body, assets_.text("LinkingAndSortingCounterLabel", std::to_string(leftOver)), {660, 880, 600, 60}, 42, kWhite);
}

void Ui::drawLinking(ICanvas& c) {
    const auto& q = client_.state().linking;
    timer(c);
    c.text(Font::Title, q.text, {120, 64, 1680, 220}, 56, kWhite);
    auto centre = [&](int i) { Rect r = linkRect(q.answers[i].slot); return std::pair<float, float>(r.x + r.w / 2, r.y + r.h / 2); };
    for (auto& f : fingers_) {
        if (f.second.kind != LinkCard || q.first < 0 || q.answers[q.first].slot < 0) continue;
        auto a = centre(q.first);
        c.line(a.first, a.second, f.second.x, f.second.y, 34, kYellow);
    }
    if (q.lastA >= 0 && q.answers[q.lastA].slot >= 0 && q.answers[q.lastB].slot >= 0) {
        auto a = centre(q.lastA), b = centre(q.lastB);
        c.line(a.first, a.second, b.first, b.second, 34, q.lastCorrect ? Colour{0.3f, 0.85f, 0.3f, 1} : Colour{0.9f, 0.2f, 0.2f, 1});
    }
    int open = 0;
    for (int i = 0; i < (int)q.answers.size(); ++i) {
        auto& a = q.answers[i];
        open += !a.linked;
        if (a.slot < 0) continue;
        Rect r = linkRect(a.slot);
        bool last = i == q.lastA || i == q.lastB;
        Colour tint = last ? (q.lastCorrect ? Colour{0.6f, 1, 0.6f, 1} : Colour{1, 0.55f, 0.55f, 1}) : i == q.first ? mix(kWhite, kYellow, 0.6f) : kWhite;
        panel(c, r, tint);
        c.text(Font::Body, a.text, r.inset(35), 52, kDark);
        region(r, LinkCard, i);
    }
    c.text(Font::Body, assets_.text("LinkingAndSortingCounterLabel", std::to_string(open / 2)), {660, 640, 600, 60}, 42, kWhite);
}

void Ui::drawCategory(ICanvas& c) {
    const auto& q = client_.state().category;
    c.text(Font::Title, t("CategorySelectInstructionLabel"), {260, 40, 1400, 110}, 68, kWhite);
    int n = std::max(1, (int)q.choices.size());
    float w = std::min(430.f, 1800.f / n - 20);
    for (int i = 0; i < (int)q.choices.size(); ++i) {
        Rect r{960 - n * (w + 20) / 2 + 10 + i * (w + 20), 180, w, 830};
        char name[32];
        snprintf(name, sizeof name, "tex/door_%02d.png", std::clamp(q.choices[i].door, 0, 99));
        if (pressed(CategoryDoor, i)) c.round(r.inset(-8), 40, kYellow);
        if (!c.image(name, {r.x, r.y, r.w, 620})) c.round({r.x + 20, r.y, r.w - 40, 620}, 30, mix(client_.state().playerColour, kDark, 0.12f * i));
        panel(c, {r.x, r.y + 640, r.w, 180}, kWhite);
        c.text(Font::Title, q.choices[i].text, {r.x + 24, r.y + 655, r.w - 48, 150}, 46, kDark);
        region(r, CategoryDoor, i);
    }
}

void Ui::drawPowerPlay(ICanvas& c) {
    const auto& q = client_.state().ability;
    if (q.chosen < 0) {
        c.text(Font::Title, t("PowerPlaySelectAbilityInstructionLabel"), {260, 40, 1400, 110}, 68, kWhite);
        int n = std::max(1, (int)q.abilities.size());
        float w = std::min(560.f, 1800.f / n - 30);
        for (int i = 0; i < (int)q.abilities.size(); ++i) {
            Rect r{960 - n * (w + 30) / 2 + 15 + i * (w + 30), 190, w, 820};
            std::string suffix = powerSuffix(q.abilities[i].type);
            c.round(r, 44, pressed(AbilityCard, i) ? kYellow : Colour{1, 1, 1, 0.18f});
            float icon = std::min(w - 40, 420.f);
            c.sprite(("PowerPlayIcon_" + suffix).c_str(), {r.x + (w - icon) / 2, r.y + 20, icon, icon * 0.95f}, kWhite);
            c.text(Font::Title, t(("PowerPlayName_" + suffix).c_str()), {r.x + 20, r.y + 440, w - 40, 130}, 54, kYellow);
            c.text(Font::Body, t(("PowerPlayDescription_" + suffix).c_str()), {r.x + 24, r.y + 580, w - 48, 220}, 38, kWhite);
            if (q.abilities[i].isNew) {
                c.round({r.x + w - 190, r.y - 20, 180, 76}, 38, {0.9f, 0.2f, 0.3f, 1});
                c.text(Font::Title, t("PowerPlaySelectNewLabel"), {r.x + w - 180, r.y - 20, 160, 76}, 40, kWhite);
            }
            region(r, AbilityCard, i);
        }
        return;
    }
    const auto& p = q.abilities[q.chosen];
    std::string suffix = powerSuffix(p.type);
    c.sprite(("PowerPlayIcon_" + suffix).c_str(), {60, 30, 220, 210}, kWhite);
    c.text(Font::Title, t(("PowerPlayName_" + suffix).c_str()), {300, 30, 1320, 90}, 60, kYellow);
    c.text(Font::Title, p.targetCount > 0 ? t("PowerPlaySelectTargetInstructionLabel") : t(("PowerPlayDescription_" + suffix).c_str()),
           {300, 120, 1320, 110}, 52, kWhite);
    int shown = 0;
    if (p.targetCount > 0)
        for (auto& pl : q.players) {
            if (std::find(p.valid.begin(), p.valid.end(), pl.slot) == p.valid.end()) continue;
            Rect r{180 + (shown % 3) * 530.f, 270 + (shown / 3) * 310.f, 500, 285};
            ++shown;
            bool on = p.targetsAll() || std::find(q.targets.begin(), q.targets.end(), pl.slot) != q.targets.end();
            c.round(r, 40, on ? kYellow : Colour{1, 1, 1, 0.18f});
            portrait(c, {r.x + 155, r.y + 12, 190, 190}, pl);
            c.text(Font::Title, pl.name, {r.x + 20, r.y + 205, r.w - 40, 72}, 48, on ? kDark : kWhite);
            if (pl.away) c.text(Font::Body, t("PowerPlaySelectAwayLabel"), {r.x + 340, r.y + 10, 150, 60}, 36, kYellow);
            region(r, Target, pl.slot);
        }
    button(c, {180, 910, 480, 120}, t("Port_Cancel"), AbilityBack);
    button(c, {1260, 910, 480, 120}, t("PopupConfirmButtonLabel"), AbilityConfirm, 0,
           p.targetsAll() || (int)q.targets.size() == p.targetCount);
}

void Ui::drawOverrule(ICanvas& c) {
    const auto& q = client_.state().overrule;
    char name[32];
    snprintf(name, sizeof name, "tex/door_%02d.png", std::clamp(q.category.door, 0, 99));
    c.text(Font::Title, t("OverruleInstructionLabel"), {60, 60, 800, 90}, 54, kWhite);
    if (!c.image(name, {60, 170, 800, 620})) c.round({260, 170, 400, 620}, 30, client_.state().playerColour);
    c.text(Font::Title, q.category.text, {60, 820, 800, 180}, 60, kYellow);
    timer(c);
    Rect r{1080, 200, 620, 620};
    bool active = q.status == OverruleStatus::Active;
    if (!c.sprite("round_button_off", r, active ? Colour{1, 0.45f, 0.45f, 1} : Colour{0.6f, 0.6f, 0.6f, 1}))
        c.round(r, 310, active ? Colour{0.8f, 0.15f, 0.2f, 1} : Colour{0.4f, 0.4f, 0.45f, 1});
    c.sprite("pPick_icon", {r.x + 160, r.y + 90, 300, 295}, kWhite);
    c.text(Font::Title, t("OverruleButtonLabel"), {r.x + 90, r.y + 390, r.w - 180, 110}, 56, kWhite);
    std::string below = active ? t("OverruleOnceInstructionLabel") : q.status == OverruleStatus::Attempting ? t("OverruleAttemptingLabel")
        : q.status == OverruleStatus::Accepted ? t("OverruleAcceptedLabel")
        : q.status == OverruleStatus::Rejected ? assets_.text("OverruleRejectedLabel", q.winner) : "";
    c.text(Font::Body, below, {960, 840, 860, 170}, 44, kWhite);
    if (active) region(r, PowerPick);
}

void Ui::drawPrompt(ICanvas& c) {
    const auto& s = client_.state();
    if (s.startMode) c.text(Font::Title, t("PartyReadyToStartMessage"), {260, 60, 1400, 130}, 72, kWhite);
    Rect r{620, 230, 680, 680};
    bool held = s.startMode ? s.startHeld : pressed(Continue, 0);
    if (s.startMode) {      // progress ring
        c.round(r.inset(-45), 400, {0, 0, 0, 0.35f});
        int n = (int)(s.startProgress * 60 + 0.5f);
        for (int i = 0; i < n; ++i) {
            float a = i * 6.2831853f / 60 - 1.5707963f;
            c.round({960 + std::cos(a) * 362 - 20, 570 + std::sin(a) * 362 - 20, 40, 40}, 20, kYellow);
        }
    }
    Colour tint = s.continuePressed ? Colour{0.5f, 0.8f, 0.5f, 1} : held ? Colour{0.75f, 0.95f, 0.75f, 1} : Colour{0.5f, 1, 0.5f, 1};
    if (!c.sprite("round_button_off", r, tint)) c.round(r, 340, mix(kDark, tint, 0.6f));
    c.text(Font::Title, t(s.startMode ? "PartyContinueStartButtonLabel" : "PartyContinueButtonLabel"), r.inset(110), 84, kWhite);
    if (s.continuePressed) c.sprite("icon_confirm_tick", {890, 700, 140, 110}, kWhite);
    else region(r, s.startMode ? Start : Continue);
}

void Ui::drawHolding(ICanvas& c) {
    const auto& s = client_.state();
    if (s.screen == Screen::LookAtTv) c.sprite("TvRenderOutlined", {660, 170, 600, 506}, kWhite);
    if (s.screen == Screen::JoinedGame) c.sprite("icon_confirm_tickLarge", {780, 260, 360, 280}, kWhite);
    std::string text = s.screen == Screen::JoinedGame ? "JoinedGameMessage" : s.holdingText;
    if (!text.empty()) c.text(Font::Title, t(text.c_str()), {210, 700, 1500, 260}, 84, kWhite);
}

void Ui::drawOverlays(ICanvas& c) {
    const auto& s = client_.state();
    if (s.screen != Screen::Initial && client_.link().status() == ConnectionStatus::Connected && !client_.link().good()) {
        c.round({40, 990, 520, 70}, 35, {0.75f, 0.15f, 0.15f, 0.95f});
        c.text(Font::Body, t("Port_BadLink"), {60, 990, 480, 70}, 38, kWhite);
    }
    if (s.factOpen) {
        c.round(kScreen, 0, kShade);
        region(kScreen, Fact);
        c.round({260, 200, 1400, 620}, 60, {0.97f, 0.92f, 0.78f, 1});
        const auto& facts = assets_.facts();
        bool known = s.factNumber >= 0 && s.factNumber < (int)facts.size();
        c.text(Font::Body, known ? t(facts[s.factNumber].c_str()) : "…", {340, 240, 1240, 540}, 60, kDark);
        c.text(Font::Title, t("PartyGameFactOpenInstruction"), {460, 850, 1000, 90}, 46, kWhite);
    }
    if (s.paused) {
        c.round(kScreen, 0, kShade);
        region(kScreen, Shield);
        c.text(Font::Title, t("PausedTitle"), {260, 360, 1400, 180}, 130, kYellow);
        c.text(Font::Body, t("PausedMessage"), {260, 560, 1400, 120}, 54, kWhite);
    }
    if (s.popup.open) {
        c.round(kScreen, 0, kShade);
        region(kScreen, Shield);
        c.round({360, 230, 1200, 600}, 60, mix(client_.state().playerColour, kDark, 0.6f));
        bool lost = s.popup.text == "DisconnectedPopup_Explanation";
        if (lost) c.text(Font::Title, t("DisconnectedPopup_Heading"), {430, 250, 1060, 90}, 54, kYellow);
        c.text(Font::Body, t(s.popup.text.c_str()), {430, lost ? 350.f : 260.f, 1060, lost ? 300.f : 380.f}, 52, kWhite);
        button(c, {710, 670, 500, 120}, t(s.popup.button.c_str()), PopupClose);
    }
    if (menu_) {
        c.round(kScreen, 0, kShade);
        region(kScreen, Shield);
        bool playing = client_.link().status() == ConnectionStatus::Connected;
        if (playing) button(c, {560, 260, 800, 140}, t("CogMenuLeaveGameButtonLabel"), MenuLeave);
        button(c, {560, 460, 800, 140}, t("Port_Exit"), MenuExit);
        button(c, {560, 660, 800, 140}, t("Port_Cancel"), MenuCancel);
    }
    if (now_ < noticeUntil_) {
        c.round({460, 30, 1000, 100}, 50, {0.75f, 0.15f, 0.15f, 1});
        c.text(Font::Body, notice_, {500, 30, 920, 100}, 42, kWhite);
    }
}

void Ui::draw(ICanvas& c) {
    const auto& s = client_.state();
    regions_.clear();
    if (stage_.ready()) { drawOriginal(c); return; }
    Colour bg = s.background;
    if (s.rainbow) {
        float h = (float)std::fmod(now_ * 0.1, 1.0) * 6.2831853f;
        bg = {0.35f + 0.25f * std::sin(h), 0.35f + 0.25f * std::sin(h + 2.1f), 0.35f + 0.25f * std::sin(h + 4.2f), 1};
    }
    // Keep white text readable on any tint sent by the console.
    float light = 0.3f * bg.r + 0.59f * bg.g + 0.11f * bg.b;
    if (light > 0.35f) bg = mix(bg, {0, 0, 0, 1}, 1 - 0.35f / light);
    bg.a = 1;
    c.clear(bg);
    switch (s.screen) {
    case Screen::Initial: if (languageMenu_) drawLanguages(c); else drawInitial(c); break;
    case Screen::NameEntry: case Screen::Avatar: case Screen::ConfirmProfile: drawProfile(c); break;
    case Screen::Portrait: drawPortrait(c); break;
    case Screen::Trivia: drawTrivia(c); break;
    case Screen::Guesstimate: drawGuess(c); break;
    case Screen::Sorting: drawSorting(c); break;
    case Screen::Linking: drawLinking(c); break;
    case Screen::CategorySelect: drawCategory(c); break;
    case Screen::PowerPlay: drawPowerPlay(c); break;
    case Screen::Overrule: drawOverrule(c); break;
    case Screen::Continue: drawPrompt(c); break;
    case Screen::Ordering: case Screen::MissingLetter: case Screen::OddOneOut: case Screen::Matching: drawChallenge(c); break;
    default: drawHolding(c);
    }
    drawOverlays(c);
}

} // namespace kip
