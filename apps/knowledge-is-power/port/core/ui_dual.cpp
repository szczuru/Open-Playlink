// The screens of the original spread over two: the lower one holds all that the player touches, the upper one the
// titles, the questions and what the player has chosen. Made for the 240 rows of a New Nintendo 3DS, so letters and
// buttons are larger than on a phone. Positions are units of the original, from the middle of each screen: the upper
// one reaches 960 units to the sides, the lower one 768, and both 576 up and down.
#include "ui_parts.hpp"

namespace kip {

using rules::kUnit;
static const Colour kWhite{1, 1, 1, 1}, kInk{0.25f, 0.25f, 0.25f, 1}, kBlue{0.176f, 0.714f, 0.953f, 1}, kGold{1, 0.792f, 0.212f, 1}, kPink{0.937f, 0.329f, 0.447f, 1};
static const Rect kAll{0, 0, 1920, 1080};

// --- pieces -----------------------------------------------------------------

static Node& piece(Node& to, int depth) {
    to.children.push_back(std::make_unique<Node>());
    Node& n = *to.children.back();
    n.parent = &to;
    n.depth = depth;
    return n;
}

static Node& words(Node& to, const std::string& text, float x, float y, float w, float h, int size, int depth = 20, Colour c = kWhite) {
    Node& n = piece(to, depth);
    n.look.kind = Widget::Label;
    n.look.w = w; n.look.h = h;
    n.look.size = size;
    n.place(x, y).tint(c).say(text);
    return n;
}

static Node& picture(Node& to, const std::string& name, float x, float y, float w, float h, int depth, Colour c = kWhite, int type = Widget::Simple) {
    Node& n = piece(to, depth);
    n.look.kind = name.find(':') == std::string::npos || name.compare(0, 7, "player:") == 0 ? Widget::Texture : Widget::Sprite;
    n.look.type = type;
    n.look.picture = name;
    n.look.w = w; n.look.h = h;
    n.place(x, y).tint(c);
    return n;
}

static Node& plate(Node& to, float x, float y, float w, float h, int depth, Colour c) {
    return picture(to, "GUISharedNewAtlas:square", x, y, w, h, depth, c, Widget::Sliced);
}

// A flat button of the options with other measures.
static Node& wide(Node& model, Node& to, const std::string& text, float x, float y, float w, float h, int size, Colour c) {
    Node& b = model.copyTo(to);
    b.place(x, y).grow(w - 750, h - 118);
    b.at("Chevron").show(false);
    b.at("bg").tint(c);
    Node& label = b.at("Label").say(text).tint(c.r + c.g + c.b > 2.9f ? kInk : kWhite);
    label.look.w = w - 40; label.look.h = h - 20;
    label.look.size = size;
    return b;
}

Node& Ui::blank(int panel) {
    scene_.push_back(std::make_unique<Node>());
    Node& n = *scene_.back();
    n.panel = true;
    n.panelDepth = panel;
    return n;
}

Node& Ui::backdrop(bool coloured) {
    Node& n = blank(0);
    Node& r = stage_["holding"].at("SunBurst").copyTo(n);
    rays(r, coloured);
    return n;
}

void Ui::logo(float x, float y, float size) {
    Node& l = stage_["initial"].at("LogoContainer").copyTo(blank(3));
    l.place(x, y).scale(size);
    static const char* const logos[] = {"de", "el", "en", "en-us", "fr", "es", "es-mx", "it", "pl", "pt", "pt-br", "ru"};
    for (const char* k : logos) if (assets_.language() == k) l.at("LogoTexture").look.picture = std::string("logo_") + k;
}

Node& Ui::character(Node& to, const std::string& avatar, float x, float y, float size) {
    Node& k = stage_["avatar"].at((std::string("Characters/") + kCharacters[0].node).c_str()).copyTo(to);
    const char* p = pictureOf(avatar);
    k.show(p).place(x, y).scale(size).turn = 0;
    k.at("Icon").look.picture = std::string("avatar_") + (p ? p : "");
    k.at("GlitterSilhouette").look.picture = std::string("glitter_") + (p ? p : "");
    k.at("OverlaySprite").show(false);
    k.at("Reserved").show(false);
    return k;
}

void Ui::clock() {
    const auto& s = client_.state();
    char left[16];
    snprintf(left, sizeof left, "%.1f", s.clock.left());
    Node& n = blank(20);
    const bool sent = s.primary.r + s.primary.g + s.primary.b < 2.99f;
    picture(n, "GUISharedNewAtlas:buttonOutlineFilled_square25", -810, 500, 380, 220, 1, sent ? Colour{s.background.r, s.background.g, s.background.b, 1} : Colour{0.278f, 0.494f, 0.713f, 1}, Widget::Sliced);
    words(n, left, -795, 488, 290, 130, 130);
}

void Ui::question(const std::string& text, float height, float y) {
    words(blank(5), text, 0, y, 1680, height, 124);
}

// --- both screens -----------------------------------------------------------

void Ui::drawTop(ICanvas& c) {
    Stage::centre = kTopWidth / 2;
    dual_ = top_ = true;
    c.clear({0.176f, 0.714f, 0.953f, 1});
    dualTopScreen();
    dualTopOverlays(c);
    top_ = false;
    Stage::centre = 960;
}

void Ui::drawBottom(ICanvas& c) {
    const auto& s = client_.state();
    Stage::centre = kBottomWidth / 2;
    dual_ = true;
    regions_.clear();
    slider_ = {};
    c.clear({0.176f, 0.714f, 0.953f, 1});
    if (!languageMenu_) switch (s.screen) {
        case Screen::Initial: dualInitial(); break;
        case Screen::NameEntry: originalProfile(); break;
        case Screen::Avatar: dualAvatar(); break;
        case Screen::Portrait: dualPortrait(); break;
        case Screen::ConfirmProfile: {
            Node& n = backdrop();
            Node& b = stage_["name"].at("ConfirmButton").copyTo(n);
            b.place(0, -20).scale(2.8f);
            touch(b, Confirm);
            backArrow(Back);
            break;
        }
        case Screen::Trivia: originalTrivia(c); drawBombs(c); break;
        case Screen::Guesstimate: originalGuess(); break;
        case Screen::Sorting: originalSorting(); break;
        case Screen::Linking: originalLinking(); break;
        case Screen::CategorySelect: originalCategory(); break;
        case Screen::PowerPlay:
            if (s.ability.chosen >= 0 && s.ability.chosen < (int)s.ability.abilities.size()) dualPower(); else originalPower();
            break;
        case Screen::Overrule: originalOverrule(); break;
        case Screen::Continue: originalPrompt(); break;
        default: {      // nothing to do: the player, as the others see them
            backdrop();
            if (pictureOf(s.lockedAvatar)) {
                Node& n = scene("confirm");
                fillProfile(n);
                n.only("SharedVisuals");
                n.at("SpiralBackground").show(false);
                n.at("Background").show(false);
                n.at("ProfileVisuals").scale(0.94f);
            } else logo(0, -110, 1.45f);
        }
    }
    flush(c);
    dualOverlays(c);
    Stage::centre = 960;
}

void Ui::nudge(int steps) {
    const auto& s = client_.state();
    if (s.screen != Screen::Guesstimate || menu_ || s.paused || s.popup.open) return;
    const int count = std::max(1, rules::guessSteps(s.guess.min, s.guess.max, s.guess.interval));
    client_.moveGuess(std::clamp(std::round(s.guess.share * count) + steps, 0.f, (float)count) / count);
}

void Ui::shoot() {
    if (client_.state().screen == Screen::Portrait && photo.empty() && feed && !menu_ && !client_.state().popup.open) click(Shoot, 0);
}

// --- the upper screen -------------------------------------------------------

void Ui::dualTopScreen() {
    const auto& s = client_.state();
    if (languageMenu_) {
        backdrop(false);
        logo(0, -130, 1.45f);
        topBar(t("Port_Language"));
        return;
    }
    switch (s.screen) {
    case Screen::Initial: {
        if (page_ == Page::Help) {
            Node& n = scene("help");
            rays(n, false);
            n.at("WifiDirect").show(false);
            n.at("EnterIPAddress").show(false);
            n.at("Body/Picture").place(0, 285).scale(0.9f);
            n.at("Instructions1").place(0, 285);
            n.at("Instructions2").place(0, -110);
            n.at("Line").place(0, -75);
            for (const char* part : {"Instructions1", "Instructions2"}) {
                Widget& w = n.at(part).look;
                w.w = 1760; w.h = part[12] == '1' ? 340 : 190;
                w.size = 62;
            }
            topBar(t("ConnectionHelp_Heading"));
            return;
        }
        if (page_ == Page::Address) {
            Node& n = backdrop(false);
            words(n, t("EnterIpInstruction"), 0, 210, 1700, 460, 110);
            words(n, t("Tutorial_ManualIP_Instructions"), 0, -270, 1700, 440, 84, 20, {1, 1, 1, 0.85f});
            return;
        }
        if (page_ == Page::Consoles && !discovery_.consoles().empty()) {
            Node& n = backdrop(false);
            words(n, t("MultipleGamesFoundMessage"), 0, -40, 1700, 700, 96);
            topBar(t("ChoosePS4GameInstruction"));
            return;
        }
        Node& n = scene("initial");
        rays(n, false);
        n.at("ConsoleButtonContainer").show(false);
        n.at("LogoContainerCOntainer").show(false);
        logo(0, 60, 1.5f);
        return;
    }
    case Screen::NameEntry:
    case Screen::Avatar: {
        Node& n = backdrop();
        const bool choosing = s.screen == Screen::Avatar, chosen = choosing && pictureOf(s.selectedAvatar);
        if (chosen) character(n, s.selectedAvatar, 0, 60, 1.62f);
        if (!s.name.empty()) {
            Node& box = stage_["confirm"].at("NameContainer").copyTo(blank(4));
            box.at("NameLabel").say(s.name);
            box.place(0, chosen ? -430 : -50).scale(chosen ? 1.f : 1.75f);
        } else logo(0, -140, 1.4f);
        topBar(t(choosing ? "AvatarSelectChooseCharacterInstruction" : "EnterNameTitle"));
        return;
    }
    case Screen::Portrait: {
        Node& n = backdrop();
        const float size = 1000, y = -66;
        picture(n, "GUIKipGlitter:glitter_circle_550", 0, y, size + 50, size + 50, 15, kGold);
        picture(n, "GUISharedNewAtlas:circle_550", 0, y, size, size, 16, {0.1f, 0.31f, 0.49f, 1});
        if (!photo.empty() || feed) {
            Node& mirror = picture(n, kLivePicture, 0, y, size, size, 17);
            if (!photo.empty()) showPhoto(mirror);
        }
        const float flash = std::clamp(1 - (float)(now_ - flash_) / 0.5f, 0.f, 1.f);
        if (flash > 0) picture(n, "GUISharedNewAtlas:circle_550", 0, y, size, size, 18, {1, 1, 1, flash});
        topBar(t("AvatarSelectTakeASelfieInstruction"));
        return;
    }
    case Screen::ConfirmProfile: {
        Node& n = scene("confirm");
        rays(n);
        fillProfile(n);
        n.at("ConfirmButton").show(false);
        n.at("ProfileVisuals").place(0, -58).scale(0.91f);
        topBar(t("ConfirmProfileTitle"));
        return;
    }
    case Screen::Trivia: {
        Node& n = backdrop();
        if (s.rainbow) n.children.clear();
        question(s.trivia.text);
        clock();
        return;
    }
    case Screen::Guesstimate: {
        backdrop();
        question(s.guess.text, 520, 130);
        Node& n = blank(6);
        plate(n, 0, -360, 1100, 290, 1, {0, 0.1f, 0.3f, 0.3f});
        words(n, number(s.guess.value) + (s.guess.unit.empty() ? "" : " " + s.guess.unit), 0, -365, 1040, 260, 220, 2, kGold);
        clock();
        return;
    }
    case Screen::Sorting:
    case Screen::Linking: {
        const bool sorting = s.screen == Screen::Sorting;
        int left = (int)s.sorting.answers.size() - s.sorting.current;
        if (!sorting) {
            left = 0;
            for (auto& a : s.linking.answers) left += !a.linked;
            left /= 2;
        }
        rays(stage_[sorting ? "sorting" : "linking"].at(sorting ? "SunBurst" : "SunBurstBg").copyTo(blank(0)), false);
        question(sorting ? s.sorting.text : s.linking.text, 640, 40);
        Node& n = blank(6);
        plate(n, 0, -440, 760, 170, 1, {0, 0.1f, 0.3f, 0.35f});
        words(n, assets_.text("LinkingAndSortingCounterLabel", std::to_string(left)), 0, -444, 700, 140, 110, 2);
        clock();
        return;
    }
    case Screen::CategorySelect: {
        const auto& q = s.category;
        Node& n = backdrop();
        if (q.chosen >= 0 && q.chosen < (int)q.choices.size()) {
            words(n, q.choices[q.chosen].text, 0, -60, 1700, 700, 170);
            topBar(t("CategorySelectInstructionLabel"));
        } else words(n, t("CategorySelectInstructionLabel"), 0, 0, 1700, 800, 170);
        return;
    }
    case Screen::PowerPlay: {
        const auto& q = s.ability;
        backdrop(false);
        Node& n = blank(5);
        const bool targeting = q.chosen >= 0 && q.chosen < (int)q.abilities.size();
        const int first = targeting ? q.chosen : 0, count = targeting ? 1 : std::min(3, (int)q.abilities.size());
        for (int i = 0; i < count; ++i) {
            const std::string suffix = powerSuffix(q.abilities[first + i].type);
            const float k = targeting ? 2 : 1, y = targeting ? -70 : 265 - i * 330.f + (3 - count) * -165.f, left = targeting ? -560 : -760;
            plate(n, 0, y, 1830, targeting ? 860 : 312, 1, {0, 0.1f, 0.3f, 0.28f});
            picture(n, "GUISharedNewAtlas:star_center", left, y, 300 * k, 286 * k, 2, {0.89f, 0.878f, 0.843f, 1});
            picture(n, "GUIKipARGB:PowerPlayIcon_" + suffix, left, y, 298 * k, 284 * k, 3);
            picture(n, "GUIKipGlitter:star_stroke", left, y, 304 * k, 290 * k, 4, kGold);
            if (targeting) {
                words(n, t(("PowerPlayName_" + suffix).c_str()), 320, y + 260, 1080, 190, 150, 5, kGold);
                words(n, t(("PowerPlayDescription_" + suffix).c_str()), 320, y - 110, 1080, 520, 100, 5);
            } else {
                words(n, t(("PowerPlayName_" + suffix).c_str()), 150, y + 88, 1440, 104, 100, 5, kGold);
                words(n, t(("PowerPlayDescription_" + suffix).c_str()), 150, y - 56, 1440, 172, 72, 5);
            }
        }
        const bool aims = targeting && q.abilities[q.chosen].targetCount > 0;
        topBar(t(targeting ? aims ? "PowerPlaySelectTargetInstructionLabel" : ("PowerPlayName_" + std::string(powerSuffix(q.abilities[q.chosen].type))).c_str()
                           : "PowerPlaySelectAbilityInstructionLabel"));
        return;
    }
    case Screen::Overrule: {
        const auto& q = s.overrule;
        Node& n = backdrop();
        char door[16];
        snprintf(door, sizeof door, "door_%02d", std::clamp(q.category.door, 1, 10));
        picture(n, door, -600, -66, 560, 866, 5);
        words(n, q.category.text, 300, q.status == OverruleStatus::Active ? 170 : -60, 1140, 420, 150, 5);
        if (q.status == OverruleStatus::Active) words(n, t("OverruleOnceInstructionLabel"), 300, -280, 1140, 330, 84, 5);
        topBar(t("OverruleInstructionLabel"));
        return;
    }
    case Screen::Continue: {
        Node& n = backdrop();
        if (s.startMode) words(n, t("PartyReadyToStartMessage"), 0, 0, 1700, 800, 150);
        else if (pictureOf(s.lockedAvatar)) {
            Node& p = scene("confirm");
            fillProfile(p);
            p.at("ConfirmButton").show(false);
            p.at("SpiralBackground").show(false);
            p.at("Background").show(false);
        } else logo(0, -110, 1.5f);
        return;
    }
    case Screen::LookAtTv: {
        Node& n = scene("tv");
        rays(n);
        n.at("TitleLabel").say(t(s.holdingText.empty() ? "LookAtTvInstruction" : s.holdingText.c_str()));
        n.at("LookAtTv").place(0, -40).scale(1.65f);
        n.at("IconBackSprite").tint(s.primary.r + s.primary.g + s.primary.b < 2.99f ? s.primary : kBlue);
        return;
    }
    case Screen::JoinedGame: backdrop(); logo(0, -110, 1.5f); return;
    default:
        if (s.holdingText.empty()) { backdrop(); logo(0, -110, 1.5f); }
        else words(backdrop(), t(s.holdingText.c_str()), 0, 0, 1660, 800, 130);
    }
}

static void playerFrame(Node& f, Colour c, float half) {
    f.at("Container").fade(1);
    for (const char* side : {"Top", "Left", "Right", "Bottom"}) f.at("Container").at(side).tint(c);
    f.at("Left").place(-half + 5, 0).look.w = 24;
    f.at("Right").place(half - 5, 0).look.w = 24;
    f.at("Top").place(0, 571).look.h = 24;
    f.at("Bottom").place(0, -571).look.h = 24;
}

void Ui::dualTopOverlays(ICanvas& c) {
    const auto& s = client_.state();
    const auto& link = client_.link();
    const bool playing = link.status() == ConnectionStatus::Connected && s.screen != Screen::Initial;
    if (playing && s.playerColour.a > 0) playerFrame(scene("frame"), s.playerColour, 960);
    if (playing && !link.good()) scene("status").at("connectionDisplay").place(820, 320).scale(1.7f);
    if (playing && s.screen == Screen::Trivia) {        // the cog of the lower screen makes room for the answers
        Node& n = blank(22);
        picture(n, "GUISharedNewAtlas:icon_cog", 870, 500, 90, 90, 1, {1, 1, 1, 0.8f});
        words(n, "START", 715, 498, 210, 80, 70, 1, {1, 1, 1, 0.8f});
    }
    flush(c);
    if (s.factOpen) {
        Node& n = scene("fact");
        rays(n);
        n.at("Closed").show(!factUnrolled_).place(0, -60).scale(1.35f);
        n.at("Open").show(factUnrolled_);
        n.at("ConfirmArea").show(false);
        n.at("AnimagicSprite").show(false);
        if (factUnrolled_) {
            const auto& facts = assets_.facts();
            const bool known = s.factNumber >= 0 && s.factNumber < (int)facts.size();
            n.at("FactVisuals").place(0, 0);
            Node& scroll = n.at("ScrollTexture4").fade(1);
            scroll.place(0, 0);
            scroll.look.w = 1560; scroll.look.h = 1130;     // wider than it was, for larger letters
            Node& label = n.at("LabelContainer").fade(1).scale(1).at("FactText");
            label.say(known ? t(facts[s.factNumber].c_str()) : "…");
            label.look.w = 1120; label.look.h = 560;
            label.look.size = 88;
        } else topBar(t("PartyGameFactOpenInstruction")).panelDepth = 60;
        flush(c);
    }
    if (s.paused) {
        Node& n = scene("pause");
        n.at("bg").fade(0.94f);
        n.at("TitleLabel").place(0, 90).look.size = 150;
        n.at("TitleLabel").look.w = 1600;
        n.at("DviderSprite").place(0, 50).look.w = 1400;
        Widget& w = n.at("DescriptionLabel").place(0, 10).look;
        w.w = 1600; w.h = 480; w.size = 92;
        flush(c);
    }
    if (s.popup.open) {
        const bool lost = s.popup.text == "DisconnectedPopup_Explanation";
        Node& n = blank(85);
        plate(n, 0, 0, 2068, 1172, 1, {0.149f, 0.2f, 0.514f, 0.8f});
        plate(n, 0, 0, 1780, 1000, 2, kWhite);
        if (lost) {
            picture(n, "GUISharedNewAtlas:icon_warning", -720, 350, 200, 178, 3, {1, 0.667f, 0.137f, 1});
            words(n, t("DisconnectedPopup_Heading"), 110, 350, 1360, 200, 110, 3, {1, 0.667f, 0.137f, 1});
        }
        words(n, t(s.popup.text.c_str()), 0, lost ? -110 : 0, 1640, lost ? 660 : 860, lost ? 84 : 104, 3, kInk);
        flush(c);
    }
}

// --- the lower screen -------------------------------------------------------

void Ui::dualInitial() {
    if (page_ == Page::Help) {
        Node& b = wide(stage_["options"].at("ConnectionHelpButton"), backdrop(false), t("EnterIpButtonLabel"), 0, -20, 1240, 280, 100, kWhite);
        touch(b, OpenAddress);
        backArrow(PageBack);
        return;
    }
    originalInitial();
}

void Ui::dualAvatar() {
    const auto& s = client_.state();
    Node& n = backdrop();
    for (int i = 0; i < 8; ++i) {
        auto it = s.avatarAvailable.find(kCharacters[i].id);
        const bool free = it == s.avatarAvailable.end() || it->second, chosen = s.selectedAvatar == kCharacters[i].id;
        const float x = -600 + (i % 4) * 310.f, y = 286 - (i / 4) * 568.f;
        Node& k = character(n, kCharacters[i].id, x, y, chosen ? 1.05f : 0.96f);
        if (chosen) k.deeper(20);
        if (!free || (!chosen && !s.selectedAvatar.empty())) {
            k.at("Icon").tint(free ? Colour{0.72f, 0.78f, 0.83f, 1} : Colour{0.333f, 0.447f, 0.514f, 1});
            k.at("GlitterSilhouette").tint({0.294f, 0.718f, 0.925f, 1});
        }
        if (!free) {
            Node& note = k.at("Reserved").show();
            note.at("bg").look.w = 320; note.at("bg").look.h = 84;
            note.at("label").look.w = 300; note.at("label").look.h = 72;
            note.at("label").look.size = 62;
        } else region({Stage::centre + (x - 150) * kUnit, 540 - (y + 280) * kUnit, 300 * kUnit, 560 * kUnit}, Character, i);
    }
    auto it = s.avatarAvailable.find(s.selectedAvatar);
    backArrow(Back);
    tick(CharacterNext, !s.selectedAvatar.empty() && (it == s.avatarAvailable.end() || it->second));
}

void Ui::dualPortrait() {
    const auto& s = client_.state();
    Node& n = backdrop();
    const bool taken = !photo.empty();
    auto round = [&](const char* name, float x, float y, float size, const char* icon) -> Node& {
        Node& b = stage_["avatar"].at(name).copyTo(n);
        b.place(x, y).scale(size / 196);
        for (const char* part : {"ButtonSprite", "Buttonsprite", "OverlaySprite"}) if (Node& p = b.at(part); p.exists()) p.look.w = p.look.h = 196;
        if (Node& glitter = b.at("Glitter"); glitter.exists()) glitter.look.w = glitter.look.h = 236;
        if (icon) b.at("IconSprite").look.picture = icon;
        b.look.w = b.look.h = 210;
        return b;
    };
    if (taken || feed) touch(round("CaptureConfirmButton", 0, -20, 500, taken ? "GUISharedNewAtlas:icon_confirm_tick" : nullptr), taken ? PhotoNext : Shoot);
    if (taken) touch(round("CancelButton", 520, -20, 300, nullptr), Retake);
    // The chosen character; a tap on it goes on without a photo.
    if (pictureOf(s.lockedAvatar)) {
        const float x = taken || feed ? -530 : 0;
        Node& k = character(n, s.lockedAvatar, x, -40, 1.05f);
        region(k.rect(), NoPhoto);
        plate(n, x, -400, 440, 150, 30, kWhite);
        words(n, t("Port_NoPhoto"), x, -404, 410, 130, 60, 31, kInk);
        region({Stage::centre + (x - 220) * kUnit, 540 + 325 * kUnit, 440 * kUnit, 150 * kUnit}, NoPhoto);
    }
    backArrow(Back);
}

void Ui::dualPower() {
    const auto& q = client_.state().ability;
    const auto& p = q.abilities[q.chosen];
    Node& n = backdrop(false);
    std::vector<const PlayerSlot*> targets;
    if (p.targetCount > 0)
        for (auto& pl : q.players)
            if (std::find(p.valid.begin(), p.valid.end(), pl.slot) != p.valid.end()) targets.push_back(&pl);
    const int count = std::min((int)targets.size(), 6);
    const bool ready = p.targetsAll() || (int)q.targets.size() == p.targetCount;
    // Up to three players share a row; the tick below needs a place of its own.
    const int across = count <= 3 ? count : (count + 1) / 2, rows = count > 3 ? 2 : 1;
    const float size = rows == 2 ? 1.12f : count < 3 ? 1.6f : 1.35f;
    for (int i = 0; i < count; ++i) {
        const int row = i / across, inRow = row ? count - across : across;
        Node& b = stage_["power"].at("TemplateTargetButton").copyTo(n);
        b.place((i % across - (inRow - 1) / 2.f) * (rows == 2 ? 420 : 1450.f / across), rows == 2 ? 200 - row * 400.f : 60).scale(size);
        Widget& name = b.at("NameLabel").look;
        name.w = 240; name.h = 62; name.size = 62;
        targetButton(b, *targets[i]);
    }
    if (!count) {
        Node& b = stage_["name"].at("ConfirmButton").copyTo(n);
        b.place(0, -20).scale(2.8f);
        touch(b, AbilityConfirm);
    } else tick(AbilityConfirm, ready);
    backArrow(AbilityBack);
}

void Ui::dualOverlays(ICanvas& c) {
    const auto& s = client_.state();
    const bool playing = client_.link().status() == ConnectionStatus::Connected && s.screen != Screen::Initial;
    if (playing && s.playerColour.a > 0) playerFrame(scene("frame"), s.playerColour, 768);
    if (playing && !languageMenu_ && !menu_ && s.screen != Screen::Trivia) cog();
    flush(c);
    if (s.factOpen) {
        Node& n = scene("fact");
        rays(n);
        n.at("Closed").show(!factUnrolled_).place(0, 30).scale(1.3f);
        n.at("Open").show(false);
        n.at("ConfirmArea").show(factUnrolled_);
        n.at("AnimagicSprite").show(false);
        region(kAll, factUnrolled_ ? Shield : Unroll);
        if (factUnrolled_) touch(n.at("ConfirmArea").place(0, -20).scale(2.6f).at("ConfirmButton"), Fact);
        flush(c);
    } else factUnrolled_ = false;
    if (s.paused) {
        plate(blank(60), 0, 0, 2068, 1172, 1, {0.149f, 0.2f, 0.514f, 0.8f});
        region(kAll, Shield);
        flush(c);
        if (!menu_) cog();
        flush(c);
    }
    if (languageMenu_) {
        regions_.clear();
        originalLanguages();
        flush(c);
    }
    if (menu_) { region(kAll, MenuCancel); optionsMenu(playing); flush(c); }
    if (s.popup.open) {
        Node& n = blank(85);
        plate(n, 0, 0, 2068, 1172, 1, {0.149f, 0.2f, 0.514f, 0.9f});
        region(kAll, Shield);
        Node& model = stage_["options"].at("ConnectionHelpButton");
        auto option = [&](const std::string& text, float y, Kind k, Colour colour) { touch(wide(model, n, text, 0, y, 1240, 250, 96, colour), k); };
        if (s.popup.text == "DisconnectedPopup_Explanation") {
            if (lastIp_) option(t("DisconnectedPopup_Reconnect"), 330, Reconnect, kBlue);
            option(t("DisconnectedPopup_ConnectionHelp"), lastIp_ ? 0 : 180, OpenHelp, kBlue);
            option(t("DisconnectedPopup_Close"), lastIp_ ? -330 : -180, PopupClose, kPink);
        } else option(t(s.popup.button.c_str()), 0, PopupClose, kBlue);
        flush(c);
    }
}

} // namespace kip
