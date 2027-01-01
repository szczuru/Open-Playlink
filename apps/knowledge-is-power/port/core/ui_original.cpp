// The screens of the original: trees from the user's APK (stage.hpp) filled with the state of the game.
#include "ui_parts.hpp"

namespace kip {

using rules::kUnit;
static const Rect kScreen{0, 0, 1920, 1080};
static const Colour kWhite{1, 1, 1, 1};

// --- helpers ----------------------------------------------------------------

Node& Ui::scene(const char* name) {
    scene_.push_back(stage_.copy(name));
    if (kDecades) enter(*scene_.back(), name);
    return *scene_.back();
}

void Ui::flush(ICanvas& c) {
    std::vector<Node*> roots;
    for (auto& n : scene_) roots.push_back(n.get());
    Stage::draw(c, roots, assets_);
    Stage::recycle(scene_);
}

// Makes a node react to touch and shows that it is held.
void Ui::touch(Node& n, Kind k, int i) {
    region(n.rect(), k, i);
    if (!pressed(k, i)) return;
    for (const char* name : {"OverlaySprite", "overlay", "Overlay"}) {
        Node& o = n.at(name);
        if (o.exists()) { o.tint({0, 0, 0, 0.2f}); break; }
    }
}

// The rays turn by 0.03 of a circle per second and take the colours of the current question.
void Ui::rays(Node& n, bool coloured) {
    Material& m = n.look.material;
    if (n.look.kind == Widget::Texture && m.kind == Material::Rays) {
        const auto& s = client_.state();
        n.look.phase = (float)std::fmod(now_ * 0.03 * m.segments, 1.0);
        const bool sent = s.primary.r + s.primary.g + s.primary.b < 2.99f;      // white until the console sends them
        if (kDecades) coloured = false;
        if (coloured && s.rainbow) {
            float h = (float)std::fmod(now_ * 0.1, 1.0) * 6.2831853f;
            Colour q{0.6f + 0.3f * std::sin(h), 0.6f + 0.3f * std::sin(h + 2.1f), 0.6f + 0.3f * std::sin(h + 4.2f), 1};
            m.a = q;
            m.b = mix(q, kWhite, 0.15f);
        } else if (coloured && sent) { m.a = s.primary; m.b = s.secondary; }
    }
    for (auto& c : n.children) rays(*c, coloured);
}

Node& Ui::topBar(const std::string& text) {
    Node& n = scene("topbar");
    n.panel = true;
    n.panelDepth = 14;
    n.at("InstructionsLabel").say(text);
    if (dual_) { n.at("InstructionsLabel").look.w = 1760; n.show(top_); }
    return n;
}

void Ui::backArrow(Kind k) {
    Node& n = scene("back");
    Node& b = n.at("BackButtonOwner");
    if (kDecades) { n.at("QuitButton").show(false); b.place(-966, 14); }     // laid out for a wider screen
    if (dual_) b.place(client_.state().screen == Screen::Avatar && k == Back ? 640 : -684, client_.state().screen == Screen::Avatar && k == Back ? -300 : -12).scale(1.35f);
    touch(b, k);
}

void Ui::cog() {
    Node& n = scene(kDecades ? "cog" : "options");
    if (kDecades) n.at("CogButton").place(961, 515); else n.at("FullView").show(false);
    if (dual_) n.at("CogButton").place(684, 492).scale(1.35f);
    n.at("CogButton/CrossIconSprite").show(false);
    n.at("CogButton/CogIconSprite").show();
    n.at("CogButton/SortingBackSprite").show();
    n.at("CogButton/OverlaySprite").fade(pressed(OpenMenu, 0) ? 0.3f : 0);
    region(n.at("CogButton").rect(), OpenMenu);
}

// The round button with a tick from the name screen.
void Ui::tick(Kind k, bool enabled) {
    if (!enabled) return;
    Node& n = scene("name");
    n.panelDepth = 13;
    n.at("SpiralBackground").show(false);
    n.at("InputContainer").show(false);
    if (dual_) n.at("ConfirmButton").place(600, 10).scale(1.25f);
    touch(n.at("ConfirmButton"), k);
}

const char* pictureOf(const std::string& avatar) {
    for (auto& k : kCharacters) if (avatar == k.id) return k.picture;
    return nullptr;
}

static std::string door(int number, const char* kind = "door") {
    if (kDecades) number = 1;       // all of them look the same there
    char b[32];
    snprintf(b, sizeof b, "%s_%02d", kind, std::clamp(number, 1, 10));
    return b;
}

static std::string frame(const char* name, float seconds, int count, float length) {
    char b[48];
    snprintf(b, sizeof b, "AnimagicAtlas:%s_%02d", name, std::clamp((int)(seconds / length * count) + 1, 1, count));
    return b;
}

// --- before the game --------------------------------------------------------

void Ui::originalInitial() {
    const auto status = client_.link().status();
    const auto& list = discovery_.consoles();
    if (page_ == Page::Help) {
        Node& n = scene("help");
        rays(n, false);
        n.at("WifiDirect").show(false);
        touch(n.at("EnterIPAddress"), OpenAddress);
        topBar(t("ConnectionHelp_Heading"));
        backArrow(PageBack);
        return;
    }
    if (page_ == Page::Address) {
        Node& n = scene("ip");
        rays(n, false);
        Node& label = n.at("IPInputLabel");
        label.say(lastAddress.empty() ? "192.168." : lastAddress);
        if (!lastAddress.empty()) label.fade(1);
        n.at("invalid").show(now_ < noticeUntil_);
        if (dual_) {
            n.at("InstructionText").show(false);
            n.at("InstructionText2").show(false);
            n.at("IPInputField").grow(-110, 30);
            Widget& caption = n.at("EnterIPLabel").place(-340, 250).look;
            caption.w = 700; caption.h = 70; caption.size = 60; caption.align = 1;
            Widget& bad = n.at("invalid").place(690, 250).look;
            bad.w = 620; bad.h = 70; bad.size = 60;
            label.look.w = 1300; label.look.h = 130; label.look.size = 110;
            n.at("ConnectButton").place(600, 41).scale(1.25f);
        }
        touch(n.at("IPInputField"), EnterIp);
        touch(n.at("ConnectButton"), AddressConnect);
        backArrow(PageBack);
        return;
    }
    if (page_ == Page::Consoles && !list.empty()) {
        Node& n = scene("ps4");
        rays(n, false);
        n.at("num ps4s").say("(" + std::to_string(list.size()) + ")");
        Node& model = n.at("ConsoleConnectButtonTemplate");
        Node& owner = n.at("mobile Button container panel");
        if (dual_) {
            for (const char* part : {"MessageText", "ChooseAPS4Display"}) n.at(part).show(false);
            owner.place(0, -782);
            model.grow(-570, 0);
            Widget& name = model.at("ButtonNameLabel").place(-650, 30).look;
            name.w = 1300; name.h = 90; name.size = 84;
            Widget& app = model.at("runningapplabel").place(650, -50).look;
            app.w = 1300; app.h = 62; app.size = 56;
        }
        for (int i = 0; i < (int)list.size() && i < 4; ++i) {
            Node& b = model.copyTo(owner);
            b.place(0, 549 - i * 220.f);
            b.at("ButtonNameLabel").say(list[i].name.empty() ? "PS4" : list[i].name);
            b.at("runningapplabel").say(list[i].awake ? list[i].app : t("Port_Rest"));
            if (list[i].awake) touch(b.at("Visuals"), Join, i);
        }
        model.show(false);
        topBar(t("ChoosePS4GameInstruction"));
        backArrow(PageBack);
        return;
    }
    Node& n = scene("initial");
    rays(n, false);
    if (kDecades) {
        n.at("BlackFadeInTexture").show(false);
        n.at("singlePlayerQuizBUTTON").show(false);
        n.at("consoleBUTTON").scale(0.9f);
        n.at("SearchingVisuals").scale(1);
    }
    static const char* const logos[] = {"de", "el", "en", "en-us", "fr", "es", "es-mx", "it", "pl", "pt", "pt-br", "ru"};
    for (const char* l : logos) if (assets_.language() == l) n.at("LogoTexture").look.picture = std::string("logo_") + l;
    if (dual_) {
        n.at("GUITransitioningContainer/Shared").show(false);
        n.at("ConsoleButtonContainer").place(0, -30).scale(1.25f);
    }
    int awake = 0, first = -1;
    for (int i = 0; i < (int)list.size(); ++i) if (list[i].awake) { ++awake; if (first < 0) first = i; }
    const bool busy = status == ConnectionStatus::Trying || status == ConnectionStatus::Connected, found = awake && !busy;
    n.at("consoleBUTTON").show(found);
    Node& search = n.at("SearchingVisuals").show(!found);
    if (found) {
        Node& b = n.at("consoleBUTTON");
        const Kind k = awake > 1 ? OpenConsoles : Join;
        const int i = awake > 1 ? 0 : first;
        if (kDecades) { region(b.rect(), k, i); b.at("GlowOnContainer/GlowOn").fade(pressed(k, i) ? 0.7f : 0); b.at("OverlaySpriteActual").fade(0); }
        else {
            region(b.at("HoleSprite").rect(), k, i);
            if (pressed(k, i)) b.at("Glow ALPHA 0").fade(1);
        }
    } else {
        if (busy) { search.at("Label").say(t("Port_Connecting")); region(search.at("BgSpriteOuter").rect(), CancelJoin); }
        int i = 0;
        for (auto& dot : search.at("dottedCircle").children) {
            float a = (float)(i++ / 20.0 * 6.2831853 - std::fmod(now_ * 0.12, 1.0) * 6.2831853);
            dot->turn = 0;
            dot->place(424 * std::sin(a), 424 * std::cos(a));
        }
    }
    cog();
}

void Ui::originalLanguages() {
    Node& n = scene("joined");
    rays(n, false);
    n.at("TransitioningContainer").show(false);
    topBar(t("Port_Language"));
    Node& model = stage_["options"].at("ConnectionHelpButton");
    int shown = 0;
    for (int i = 0; i < (int)(sizeof kLanguages / sizeof *kLanguages); ++i) {
        const auto& known = assets_.languages();
        if (std::find(known.begin(), known.end(), kLanguages[i].code) == known.end()) continue;
        Node& b = model.copyTo(n);
        const bool current = assets_.language() == kLanguages[i].code;
        if (dual_) {
            b.place(-500 + (shown % 3) * 500.f, 320 - (shown / 3) * 134.f).grow(-262, 4);
            Widget& w = b.at("Label").look;
            w.w = 460; w.h = 100; w.size = 62;
        } else b.place(-650 + (shown % 3) * 650.f, 380 - (shown / 3) * 138.f).scale(0.82f);
        b.at("Label").say(kLanguages[i].name).tint(current ? kWhite : Colour{0.25f, 0.25f, 0.25f, 1});
        b.at("bg").tint(current ? Colour{0.937f, 0.329f, 0.447f, 1} : kWhite);
        b.at("Chevron").show(false);
        touch(b, Language, i);
        ++shown;
    }
    backArrow(PageBack);
}

void Ui::originalProfile() {
    const auto& s = client_.state();
    if (s.screen == Screen::NameEntry) {
        Node& n = scene("name");
        rays(n);
        Node& label = n.at("NameInputLabel");
        label.say(s.name.empty() ? t("EnterNameTitle") : s.name);
        if (!s.name.empty()) label.fade(1);
        if (dual_) {
            n.at("NameInputField").place(0, 60).scale(1.3f);
            n.at("ConfirmButton").place(600, 10).scale(1.25f);
        }
        touch(n.at("NameInputField"), EditName);
        if (s.name.empty()) n.at("ConfirmationArea").show(false); else touch(n.at("ConfirmButton"), NameNext);
        topBar(t("EnterNameTitle"));
        return;
    }
    if (s.screen == Screen::ConfirmProfile) {
        Node& n = scene("confirm");
        rays(n);
        fillProfile(n);
        touch(n.at("ConfirmButton"), Confirm);
        topBar(t("ConfirmProfileTitle"));
        backArrow(Back);
        return;
    }
    Node& n = scene("avatar");
    rays(n);
    // First stage of the original: the characters turn around a point far to the left, dark edges on both sides.
    n.at("CharacterAnimationContainer").place(-1610, 0);
    n.at("Characters").place(1610, 0);
    n.at("CharacterRotationContainer").turn = wheel_;
    n.at("EdgeTexture").place(878, 0);
    n.at("NamePanel").show(false);
    n.at("Arrows").show(false);
    n.at("BottomPanel").show(false);
    n.at("CancelOwner").show(false);
    Node& feed = n.at("MainFeedArea").place(0, 0);
    feed.at("FeedContainer").show(false);
    feed.at("CricleBlock").show(false);
    region(kScreen, Wheel);
    for (int i = 0; i < 8; ++i) {
        Node& k = n.at(kCharacters[i].node);
        auto it = s.avatarAvailable.find(kCharacters[i].id);
        const bool free = it == s.avatarAvailable.end() || it->second, chosen = s.selectedAvatar == kCharacters[i].id;
        k.at("Icon").look.picture = std::string("avatar_") + kCharacters[i].picture;
        k.at("GlitterSilhouette").look.picture = std::string("glitter_") + kCharacters[i].picture;
        k.at("Reserved").show(!free);
        k.at("OverlaySprite").show(false);
        if (!free || (!chosen && !s.selectedAvatar.empty())) {
            k.at("Icon").tint(free ? Colour{0.62f, 0.7f, 0.76f, 1} : Colour{0.333f, 0.447f, 0.514f, 1});
            k.at("GlitterSilhouette").tint({0.294f, 0.718f, 0.925f, 1});
        }
        if (kDecades && chosen) k.at("Icon").tint(kWhite);
        if (chosen) k.scale(kDecades ? 1.65f : 1.5f);
        if (free) region(k.rect().inset(60), Character, i);
    }
    auto it = s.avatarAvailable.find(s.selectedAvatar);
    const bool ok = it == s.avatarAvailable.end() || it->second;
    n.at("CharacterTaken").show(!s.selectedAvatar.empty() && !ok).place(kDecades ? -3 : 0, kDecades ? -500 : -543);
    topBar(t("AvatarSelectChooseCharacterInstruction"));
    backArrow(Back);
    tick(CharacterNext, !s.selectedAvatar.empty() && ok);
}

// The player with the character and the name. Without a photo the frame holds the portrait that the port sends to the console.
void Ui::fillProfile(Node& n) {
    const auto& s = client_.state();
    Node& frame = n.at("PhotoTexture");
    if (!photo.empty()) showPhoto(frame);
    else {
        frame.look.kind = Widget::Sprite;
        frame.look.type = Widget::Simple;
        frame.look.picture = "GUISharedNewAtlas:circle_550";
        frame.tint({0.98f, 0.76f, 0.2f, 1});
    }
    if (const char* p = pictureOf(s.lockedAvatar)) {
        const std::string name = p;
        n.at("Avatar").look.picture = "plain_" + name;
        n.at("AvatarBg").look.picture = "avatar_" + name;
        if (photo.empty()) {
            Node& face = frame.copyTo(*frame.parent);
            face.look.kind = Widget::Texture;
            face.look.picture = "plain_" + name;
            face.look.w = 500; face.look.h = 746;
            face.tint(kWhite);
        }
    }
    n.at("NameLabel").say(s.name);
}

// The photo in a circle, mirrored like the picture the player posed for.
void Ui::showPhoto(Node& n) {
    n.look.kind = Widget::Texture;
    n.look.type = Widget::Rounded;
    n.look.radius = n.look.w / 2;
    n.look.flip = 1;
    n.look.mask.clear();
    n.look.material = Material();
    n.look.picture = photo;
    n.tint(kWhite);
}

// Second stage of the original: the wheel makes room for a large round mirror, the round button takes the photo.
void Ui::originalPortrait() {
    const auto& s = client_.state();
    Node& n = scene("avatar");
    rays(n);
    for (const char* part : {"EdgeTexture", "NamePanel", "Arrows", "PhotoTakenCharacterBlocker", "CharacterAnimationContainer"}) n.at(part).show(false);
    n.at("PlainBackground").show(false);
    if (kDecades) { n.at("CharacterTaken").show(false); n.at("CamCover").show(false); n.at("MainFeedArea").place(1180, 0); }
    const bool taken = !photo.empty();

    Node& owner = n.at("CapturedPhotoOwner").show();
    Node& mirror = owner.at("PhotoTexture");
    if (taken) showPhoto(mirror);
    else if (feed) { mirror.look = Widget(); mirror.look.kind = Widget::Texture; mirror.look.w = mirror.look.h = 1290; mirror.look.picture = kLivePicture; mirror.tint(kWhite); }
    else {
        mirror.look = Widget();
        mirror.look.kind = Widget::Sprite;
        mirror.look.w = mirror.look.h = 1290;
        mirror.look.picture = "GUISharedNewAtlas:circle_550";
        mirror.tint({0.1f, 0.31f, 0.49f, 1});
    }
    n.at("Flash").tint(kWhite).fade(std::clamp(1 - (float)(now_ - flash_) / 0.5f, 0.f, 1.f));

    auto shape = [](Node& b, float size) {      // the original sizes these while it runs
        for (const char* part : {"ButtonSprite", "Buttonsprite", "OverlaySprite"}) if (Node& p = b.at(part); p.exists()) p.look.w = p.look.h = size;
    };
    Node& shoot = n.at("CaptureConfirmButton").show(taken || feed).scale(1);
    shape(shoot, 196);
    if (Node& glitter = shoot.at("Glitter"); glitter.exists()) glitter.look.w = glitter.look.h = 236;
    if (taken) {
        shoot.at("IconSprite").look.picture = "GUISharedNewAtlas:icon_confirm_tick";
        Node& again = n.at("CancelButton").show().scale(1);
        shape(again, 186);
        touch(again, Retake);
    }
    if (shoot.active) touch(shoot, taken ? PhotoNext : Shoot);

    // The chosen character; a tap on it goes on without a photo.
    if (const char* p = pictureOf(s.lockedAvatar)) {
        const std::string model = std::string("Characters/") + kCharacters[0].node;
        Node& k = n.at(model.c_str()).copyTo(n.at("CharacterArea"));
        k.place(640, 90).scale(1.15f);
        k.at("Reserved").show(false);
        k.at("Icon").look.picture = std::string("avatar_") + p;
        k.at("GlitterSilhouette").look.picture = std::string("glitter_") + p;
        k.at("OverlaySprite").show(false);
        region(k.rect(), NoPhoto);
        Node& note = stage_["avatar"].at((model + "/Reserved").c_str()).copyTo(n.at("CharacterArea"));
        note.place(505, -330).show();
        Node& bg = note.at("bg");
        bg.look.w = 460; bg.look.h = 104;
        bg.tint(kWhite);
        Node& label = note.at("label");
        label.look.w = 420; label.look.h = 90;
        label.look.size = 38;
        label.say(t("Port_NoPhoto")).tint({0.25f, 0.25f, 0.25f, 1});
        region(note.at("bg").rect(), NoPhoto);
    }
    topBar(t("AvatarSelectTakeASelfieInstruction"));
    backArrow(Back);
}

// --- questions --------------------------------------------------------------

Rect Ui::answerPlace(int i) const {
    const Rect r = answerRect(i);
    return dual_ ? Rect{r.x * kDualX, (r.y - rules::kTopBar) * kDualY, r.w * kDualX, r.h * kDualY} : r;
}

void Ui::originalTrivia(ICanvas& c) {
    const auto& s = client_.state();
    const auto& q = s.trivia;
    Node& n = scene("trivia");
    Node& back = n.at("PlainBackground");
    if (s.rainbow) {
        float h = (float)std::fmod(now_ * 0.1, 1.0) * 6.2831853f;
        back.tint({0.6f + 0.3f * std::sin(h), 0.6f + 0.3f * std::sin(h + 2.1f), 0.6f + 0.3f * std::sin(h + 4.2f), 1});
    } else if (kDecades) {
        back.show(false);
        if (q.disco) { Node& dark = scene("disco"); dark.panel = true; dark.at("topleft").show(false); dark.at("botright").show(false); dark.at("stars").show(false); }
    } else if (s.secondary.r + s.secondary.g + s.secondary.b < 2.99f) back.tint(s.secondary);
    n.at("GUIPanel p20").show(false);
    n.at("OverallBlockContainer p11").show(false);
    n.at("EliminationBulbContainer").show(false);
    Node& model = n.at("PowerPlayButton 10");
    Node& owner = n.at("ButtonContainer");
    owner.parent->place(0, 0);
    owner.parent->parent->place(0, 0);
    const Node& words = model.at(kDecades ? "LabelRenderer/Label" : "PressButtonVisuals/Label");
    const Colour ink = words.colour;
    Widget label = words.look;
    if (dual_) { label.w = 530; label.h = 330; label.size = 116; }
    const bool loose = q.scatter || q.disco;        // the text comes later, letter by letter
    std::vector<std::string> texts;
    for (int i = 0; i < (int)q.answers.size() && i < 4; ++i) {
        const Rect r = answerPlace(i);
        texts.push_back(withHoles(q.answers[i].text, q.redacted[i]));
        Node& b = model.copyTo(owner);
        b.place((r.x + r.w / 2 - Stage::centre) / kUnit, (540 - r.y - r.h / 2) / kUnit).grow(dual_ ? r.w / kUnit - 906 : 0, r.h / kUnit - 650);
        if (dual_) for (const char* part : {"PressButtonVisuals/Label", "OnLabel"}) { Widget& w = b.at(part).look; w.w = label.w; w.h = label.h; w.size = label.size; }
        // Areas of the glow keep their distance to the button, the text keeps its own box.
        if (kDecades) {
            b.at("LabelRenderer").show(false);
            Node& text = b.at("LabelTexture");
            text.look = label;
            text.say(texts.back()).tint(ink).show(!loose);
            for (const char* part : {"PressButtonVisuals/OverlaySprite", "ToggleOnBurst ALPHA 0"}) b.at(part).fade(0);
            for (const char* part : {"OnCorrectLightUp", "OnCorrectGlow"}) b.at(part).show(false);
            for (const char* part : {"OnNormalLightUp", "OnNormalGlow"}) b.at(part).show();
            if (q.hidden[i]) { b.show(false); continue; }
        } else {
            b.at("PressButtonVisuals/Label").say(texts.back());
            b.at("OnLabel").say(texts.back());
        }
        const bool held = pressed(AnswerButton, i) && !q.consumed[i];
        for (const char* part : {"ToggledOnButton ALPHA 0", "ToggleOnGlow ALPHA 0"}) if (kDecades) b.at(part).show(held).fade(1); else b.at(part).fade(held ? 1 : 0);
        if (q.consumed[i]) {
            b.at("PressButtonVisuals/ButtonSprite").tint({0.55f, 0.55f, 0.6f, 1});
            b.at("ButtonBorderSprite").tint({0.55f, 0.6f, 0.68f, 1});
        }
        region(r, AnswerButton, i);
    }
    flush(c);
    if (kDecades) drawFloor(c);
    for (int i = 0; i < (int)texts.size(); ++i) {
        const Rect r = answerPlace(i);
        if (q.hidden[i]) continue;
        if (loose && q.ice[i] == 0) {
            label.text = texts[i];
            drawLetters(c, i, label, {kUnit, 0, 0, -kUnit, r.x + r.w / 2, r.y + r.h / 2}, ink, true);
        }
        drawIce(c, i, r, [&](Colour ink, float down) {
            label.text = texts[i];
            const Affine m{kUnit, 0, 0, -kUnit, r.x + r.w / 2, r.y + r.h / 2 + down};
            if (loose) drawLetters(c, i, label, m, ink, false); else c.widget(label, m, ink);
        });
    }
    if (kDecades) drawZips(c);
    drawPaint(c);
    if (kDecades) { drawLocks(c); drawBombs(c); drawBug(c); drawLights(c); }

    Node& top = scene("trivia");
    top.at("PlainBackground").show(false);
    char left[16];
    snprintf(left, sizeof left, "%.1f", s.clock.left());
    top.at("RemainingTimeLabel_Mobile").say(left);
    if (kDecades) top.at("BackSprite").tint(room(4));
    else if (s.primary.r + s.primary.g + s.primary.b < 2.99f) top.at("BackSprite").tint({s.background.r, s.background.g, s.background.b, 1});
    if (kDecades) top.at("RemainingTimeLabel_Mobile").place(-999, 517);      // laid out for a taller screen
    top.at("AnswerArea").place(0, 0);
    top.at("AnsweringArea").place(0, dual_ ? 0 : -55);
    if (dual_) top.at("TimeDisplay").show(false);
    const bool wrong = client_.inputBlocked() && !s.paused && q.wrongAnswers > 0 && q.bombsTouched == 0;
    Node& bulbs = top.at("EliminationBulbContainer").show(q.finale);
    if (wrong) {
        bulbs.at("BulbOff").show(false);
        bulbs.at("BulbRed").show();
        Node& block = top.at("TemplateContainer OFF").show();
        for (const char* part : {"Base", "InnerShadow"}) {
            Node& b = block.at(part).place(0, 0);
            b.look.w = 2068;
            b.look.h = dual_ ? 1172 : 1062;
        }
        Node& hint = block.at("Label").place(0, -190).tint(kWhite);
        hint.look.w = 1400;
    }
    flush(c);
}

void Ui::originalGuess() {
    const auto& g = client_.state().guess;
    Node& n = scene("guess");       // on the plain blue
    n.at("VisualCanvas").show(false);
    n.at("minimumValue").say(number(g.min));
    n.at("maximumValue").say(number(g.max));
    const float length = dual_ ? 980.f : 1370.f;
    if (dual_) {
        rays(stage_["holding"].at("SunBurst").copyTo(blank(0)));
        n.at("Slider_Mobile").place(0, -40).scale(1.4f);
        n.at("Slider_Mobile/Line").look.w = length;
        n.at("minimumValue").place(-560, -230);
        n.at("maximumValue").place(560, -230);
        for (const char* part : {"minimumValue", "maximumValue"}) { Widget& w = n.at(part).look; w.w = 380; w.h = 110; w.size = 96; }
        n.at("ConfirmButton_Mobile").show(false);
    }
    slider_ = n.at("Slider_Mobile/Line").rect();
    n.at("Slider_Mobile/Thumb").place((g.share - 0.5f) * length, 0);
    // The number lies on the bubble; the unit follows it.
    const std::string value = number(g.value);
    Node& digits = n.at("MajorDigits").say(value).place(0, 0);
    digits.look.align = 2;
    digits.look.pivot = 4;
    n.at("ValueContainer/Value").place(0, 0);
    n.at("Units_Mobile").place(69 + std::max(0.f, value.size() * 32.f - 60), 145);
    n.at("Decimals").show(false);
    n.at("Units_Mobile").show(!g.unit.empty());
    n.at("unitsLabel").say(g.unit);
    region({slider_.x - 60, slider_.y - 90, slider_.w + 120, slider_.h + 180}, Slider);
    if (dual_) tick(GuessConfirm, true); else touch(n.at("ConfirmButton_Mobile"), GuessConfirm);
}

void Ui::originalSorting() {
    const auto& q = client_.state().sorting;
    Node& n = scene("sorting");
    rays(n.at("Background"), false);
    n.at("LeftBucket/LabelBg/Label").say(q.leftLabel);
    n.at("RightBucket/LabelBg/Label").say(q.rightLabel);
    n.at("LeftBucket/SpatToken").show(false);
    n.at("RightBucket/SpatToken").show(false);
    const int left = (int)q.answers.size() - q.current;
    n.at("RemainingLabel").say(assets_.text("LinkingAndSortingCounterLabel", std::to_string(left)));
    if (dual_) {
        n.at("CounterContainer").show(false);
        n.at("ArrowsAndCircle").show(false);
        n.at("LeftContainer").place(-768, 0).at("ScalingContainer").scale(0.72f);
        n.at("RightContainer").place(768, 0).at("ScalingContainer").scale(0.72f);
    }
    const float bucket = dual_ ? 850.f : 1110.f;
    Node& model = n.at("SortAnswer");
    Node& owner = n.at("AnswerContainer/TransitioningContainer");
    float x = sortX_;
    for (auto& f : fingers_) if (f.second.kind == SortCard) x = (f.second.x - f.second.x0) / kUnit;
    if (left > 0) {
        Node& token = model.copyTo(owner);
        token.place(x, 0);
        token.at("Label").say(q.answers[q.current].text);
        const float r = 304 * kUnit;
        region({Stage::centre - r, 540 - r, 2 * r, 2 * r}, SortCard);
    }
    const float since = (float)(now_ - sortDone_);
    if (q.current > 0 && since < 0.7f) {
        // The token flies into its bucket, which answers with a burst.
        const auto& last = q.answers[q.current - 1];
        const bool good = last.chosen == last.direction, toLeft = last.chosen == 1;
        if (since < 0.2f) {
            Node& token = model.copyTo(owner);
            float k = since / 0.2f;
            token.place(sortFrom_ + ((toLeft ? -bucket : bucket) - sortFrom_) * k, 0);
            token.deeper(1);
            token.at("Label").say(last.text);
        } else {
            Node& a = n.at(toLeft ? "LeftBucket" : "RightBucket").at(good ? "AnimationGood" : "AnimationBad").show();
            a.look.picture = frame(good ? "spriteAnim_sortingGood" : "spriteAnim_sortingBad", since - 0.2f, good ? 6 : 7, 0.5f);
        }
    }
}

void Ui::originalLinking() {
    const auto& s = client_.state();
    const auto& q = s.linking;
    Node& n = scene("linking");
    rays(n.at("SunBurstBg"), false);
    n.at("SunBurstBg").look.phase *= 0.025f / 0.03f;
    if (dual_) {
        n.at("CounterContainer").show(false);
        n.at("SpiralContainer").scale(0.8f);
        for (int i = 1; i <= 6; ++i) { Node& slot = n.at(("Slot" + std::to_string(i)).c_str()); slot.place(slot.x * 0.76f, slot.y).scale(0.79f); }
    }
    int open = 0;
    const bool result = q.lastA >= 0 && q.lastB >= 0;
    for (int i = 0; i < (int)q.answers.size(); ++i) {
        auto& a = q.answers[i];
        open += !a.linked;
        if (a.slot < 0) continue;
        const bool top = a.slot < 3;
        char name[16];
        snprintf(name, sizeof name, "Slot%d", a.slot + 1);
        Node& b = n.at(top ? "LinkAnswerTop" : "LinkAnswerBottom").copyTo(n.at(name).at(top ? "TransitioningTopObject" : "TransitioningBottomObject"));
        // Each one hangs a little askew, by 5 to 10 degrees.
        const unsigned h = (unsigned)(i * 7 + a.slot * 13 + (int)a.text.size() * 5);
        b.turn = (5 + h % 6) * (h & 1 ? 1.f : -1.f);
        b.at("Label").say(a.text);
        const bool last = result && (i == q.lastA || i == q.lastB);
        if (last || i == q.first) {
            Node& glow = b.at("GlowSprite");
            glow.tint(last ? (q.lastCorrect ? Colour{0.1f, 0.9f, 0.3f, 0.6f} : Colour{1, 0.15f, 0.1f, 0.6f}) : Colour{1, 0.847f, 0, 0.5f});
        }
        region(b.at("Visuals").rect().inset(20), LinkCard, i);
    }
    n.at("RemainingLabel").say(assets_.text("LinkingAndSortingCounterLabel", std::to_string(open / 2)));
    Node& line = n.at("LineView").show(false);
    for (auto& f : fingers_) {
        if (f.second.kind != LinkCard || q.first < 0) continue;
        const float x0 = (f.second.x0 - Stage::centre) / kUnit, y0 = (540 - f.second.y0) / kUnit, x1 = (f.second.x - Stage::centre) / kUnit, y1 = (540 - f.second.y) / kUnit;
        line.show().place(x0, y0);
        // Whole degrees and steps of eight units keep the number of prepared pictures low.
        line.turn = std::round(std::atan2(y1 - y0, x1 - x0) * 57.29578f);
        line.at("Sprite").look.w = std::max(108.f, std::round((std::hypot(x1 - x0, y1 - y0) + 25) / 8) * 8);
    }
    if (result) {
        const float length = q.lastCorrect ? rules::kLinkCorrectBlock : rules::kLinkWrongBlock;
        const float since = std::max(0.f, length - (q.blockedUntil - s.clock.elapsed));
        Node& a = n.at(q.lastCorrect ? "CorrectAnimagic" : "WrongAnimagic").show();
        a.look.w = a.look.h = q.lastCorrect ? 900.f : 1250.f;
        a.look.picture = frame(q.lastCorrect ? "spriteAnim_sortingGood" : "spriteAnim_sortingBad", since, q.lastCorrect ? 6 : 7, length);
    }
}

// --- choices ----------------------------------------------------------------

void Ui::originalCategory() {
    const auto& q = client_.state().category;
    Node& n = scene("category");
    rays(n);
    Node& list = n.at("CategoryListContainer");
    Node& model = list.at("Template");
    const int count = std::max(1, (int)q.choices.size());
    const float total = count * 424.f + (count - 1) * 45.f, k = std::min(1.f, (dual_ ? 1480 : 1800) / total);
    for (int i = 0; i < (int)q.choices.size(); ++i) {
        Node& b = model.copyTo(list);
        b.scale(k).place((-total / 2 + 212 + i * 469.f) * k, -90);
        b.at("Label").say(q.choices[i].text);
        if (dual_) { Widget& w = b.at("Label").place(0, 430).look; w.w = 456; w.h = 220; w.size = 84; }
        b.at("DoorBase").look.picture = door(q.choices[i].door);
        b.at("GlitterDoorBorder").look.picture = door(q.choices[i].door, "door_glitter");
        const bool held = pressed(CategoryDoor, i) || q.chosen == i;
        b.at("OverlaySpriteContainer").show(false);
        b.at("OnGlow").fade(held ? 0.55f : 0);
        region(b.at("CategoryButton").rect(), CategoryDoor, i);
    }
    topBar(t("CategorySelectInstructionLabel"));
}

void Ui::originalPower() {
    const auto& q = client_.state().ability;
    Node& n = scene("power");
    n.at("SpecialTargetSegments").show(false);
    const bool targeting = q.chosen >= 0 && q.chosen < (int)q.abilities.size();
    Node& slots = n.at("Slots");
    Node& circle = n.at("SlotCircleVisual");
    float circleY = circle.y;
    if (targeting) {        // where the original's animation ends
        circleY = 540;
        circle.place(0, circleY);
        circle.sx = 0.25f; circle.sy = 0.27f;
        slots.place(0, 270).scale(0.39f);
        for (const char* side : {"TopLeft", "TopRight"}) {
            Node& star = n.at(side).at("ScalingContainer").scale(0.6f);
            star.place(side[3] == 'L' ? 425.f : -425.f, 40);
        }
        for (const char* side : {"BottomLeft", "BottomRight"}) {
            Node& star = n.at(side).at("ScalingContainer").scale(1.3f);
            star.place(side[6] == 'L' ? 65.f : -65.f, 41);
        }
    }
    if (dual_) slots.place(0, -30).scale(0.97f);
    for (int i = 0; i < 3; ++i) {
        char name[16];
        snprintf(name, sizeof name, "Slot%d", i + 1);
        Node& slot = n.at(name);
        // With a single power the middle place is used.
        const int a = q.abilities.size() == 1 ? (i == 1 ? 0 : -1) : i < (int)q.abilities.size() ? i : -1;
        slot.at("Visuals").show(a >= 0);
        slot.at("EmptySlotVisual").show(a < 0);
        if (a < 0) continue;
        const std::string suffix = powerSuffix(q.abilities[a].type);
        if (kDecades) powerPicture(slot, q.abilities[a]); else slot.at("Icon").look.picture = "GUIKipARGB:PowerPlayIcon_" + suffix;
        slot.at("NameLabel").say(kDecades ? powerName(q.abilities[a]) : t(("PowerPlayName_" + suffix).c_str()));
        slot.at("DescLabel").say(kDecades ? powerText(q.abilities[a]) : t(("PowerPlayDescription_" + suffix).c_str())).show(!targeting && !dual_);
        const bool chosen = targeting && a == q.chosen;
        if (chosen || pressed(AbilityCard, a)) slot.at("Glow").fade(targeting ? 0.4f : 0.8f);
        if (targeting && !chosen) slot.at("Icon").tint({0.6f, 0.68f, 0.75f, 1});
        if (q.abilities[a].isNew && !targeting) {
            Node& tag = slot.at("Name").copyTo(*slot.at("Name").parent);
            tag.place(150, 170).turn = -12;
            tag.scale(0.6f);
            tag.at("NameLabel").say(t("PowerPlaySelectNewLabel"));
            tag.at("NameBaseSprite").tint({0.937f, 0.329f, 0.447f, 1});
        }
        region(slot.at("Button").rect().inset(targeting ? 0 : 40), AbilityCard, a);
    }
    if (!targeting) { topBar(t("PowerPlaySelectAbilityInstructionLabel")); return; }

    const auto& p = q.abilities[q.chosen];
    std::vector<const PlayerSlot*> targets;
    if (p.targetCount > 0)
        for (auto& pl : q.players)
            if (std::find(p.valid.begin(), p.valid.end(), pl.slot) != p.valid.end()) targets.push_back(&pl);
    const int count = std::min((int)targets.size(), 6);
    if (count) {
        // Angle between the targets, their scale and distance from the circle, by their number.
        static const struct { float angle, scale, tall, wide; } kLayout[6] = {
            {55, 1.45f, 270, 270}, {52, 1.5f, 300, 300}, {44, 1.45f, 270, 270}, {40, 1.4f, 280, 280}, {32, 1.2f, 270, 270}, {27.5f, 1.1f, 280, 280}};
        const auto& l = kLayout[count - 1];
        const float rx = 4801 * 0.25f / 2 + l.wide, ry = 3269 * 0.27f / 2 + l.tall;
        Node& area = n.at("Targeting");
        Node& model = area.at("TemplateTargetButton");
        Node& wedge = area.at("SegmentSprite");
        const Colour shades[2] = {{0.229f, 0.51f, 0.779f, 1}, {0.165f, 0.42f, 0.68f, 1}};
        Node& base = wedge.copyTo(area);
        base.look.pivot = 4;
        base.tint(shades[0]);
        base.depth = -8;
        for (int i = 0; i < count; ++i) {
            const float degrees = 90 + i * l.angle - l.angle * (count - 1) / 2;
            const float a = degrees * 3.14159265f / 180, x = -rx * std::cos(a), y = circleY - ry * std::sin(a);
            if (i > 0) {        // a square whose corner is the middle of the circle covers all that lies further on
                const float edge = (degrees - l.angle / 2) * 3.14159265f / 180;
                const float direction = std::atan2(-ry * std::sin(edge), -rx * std::cos(edge)) * 57.29578f;
                Node& w = wedge.copyTo(area);
                w.place(0, circleY);
                w.look.pivot = 6;       // counterclockwise from its lower edge
                w.turn = direction;
                w.tint(shades[i % 2]);
                w.depth = -8 + i;
            }
            const PlayerSlot& pl = *targets[i];
            Node& b = model.copyTo(area);
            b.place(x, y).scale(l.scale * 0.8f);
            targetButton(b, pl);
        }
    }
    const std::string suffix = powerSuffix(p.type);
    n.at("SummaryText").say(kDecades ? powerText(p) : t(("PowerPlayDescription_" + suffix).c_str())).fade(1);
    topBar(count ? t("PowerPlaySelectTargetInstructionLabel") : kDecades ? powerName(p) : t(("PowerPlayName_" + suffix).c_str()));
    tick(AbilityConfirm, p.targetsAll() || (int)q.targets.size() == p.targetCount);
}

// A player who can be chosen for a power.
void Ui::targetButton(Node& b, const PlayerSlot& pl) {
    const auto& q = client_.state().ability;
    const auto& p = q.abilities[q.chosen];
    Node& visuals = b.at("buttonVisuals");
    Node& photo = b.at("PhotoDisplay");
    Node& disc = photo.copyTo(visuals);
    disc.look.kind = Widget::Sprite;
    disc.look.picture = "GUISharedNewAtlas:circle_550";
    disc.look.material = Material();
    disc.depth = 7;
    disc.tint({pl.colour.r, pl.colour.g, pl.colour.b, 1});
    Node& letter = b.at("NameLabel").copyTo(visuals);
    letter.depth = 7;
    letter.place(0, 20).look.h = 170;
    letter.look.size = 160;
    letter.say(toUtf8(toUtf16(pl.name).substr(0, 1)));
    if (pl.image.empty()) photo.show(false);
    photo.look.picture = "player:" + pl.image;
    photo.look.mask = "mask_target";
    photo.look.material = Material();
    b.at("NameLabel").say(pl.name);
    b.at("NameLabel").look.effect = 2;
    b.at("NameLabel").look.effectColour = {0, 0, 0, 0.5f};
    b.at("NameLabel").look.effectX = b.at("NameLabel").look.effectY = 2;
    b.at("AWAY bg").show(pl.away);
    const bool on = p.targetsAll() || std::find(q.targets.begin(), q.targets.end(), pl.slot) != q.targets.end();
    if (on) b.at("ToggledOverlayGlowContainer").fade(1);
    else if ((int)q.targets.size() >= p.targetCount) {
        b.at("OnlyIfUnlocked").show(false);
        b.at("DisabledVisuals").show();
    }
    region(b.rect(), Target, pl.slot);
}

void Ui::originalOverrule() {
    const auto& q = client_.state().overrule;
    Node& n = scene("overrule");
    rays(n);
    n.at("CategoryLabel").say(q.category.text);
    n.at("DoorTexture").look.picture = door(q.category.door);
    const bool active = q.status == OverruleStatus::Active;
    if (dual_) {
        n.at("CategoryLabel").show(false);
        n.at("Description").show(false);
        n.at("OverruleButtonOwner").place(0, 0).scale(1.6f);
    }
    n.at("TextContainer").show(active);
    n.at("OverlaySprite").fade(0);
    if (active) {
        region(n.at("OverruleButton").rect(), PowerPick);
        if (pressed(PowerPick, 0)) n.at("Glow ALPHA 0").fade(1);
    }
    if (q.status == OverruleStatus::Attempting) {
        n.at("AttemptingView").show();
        n.at("RequestingVisual").show();
        n.at("Spinner").show(false);
    }
    if (q.status == OverruleStatus::Accepted || q.status == OverruleStatus::Rejected) {
        n.at("ButtonView").show(false);
        n.at("ResultView").show();
        n.at("ResultLabel").say(q.status == OverruleStatus::Accepted ? t("OverruleAcceptedLabel") : assets_.text("OverruleRejectedLabel", q.winner)).fade(1);
    }
    topBar(t("OverruleInstructionLabel"));
}

void Ui::originalPrompt() {
    const auto& s = client_.state();
    Node& n = scene("continue");
    rays(n);
    n.at("StartButtonOwner").show(s.startMode);
    n.at("ContinueButtonOwner").show(!s.startMode);
    if (dual_) { n.at("StartButtonOwner").scale(1.28f); n.at("ContinueButtonOwner").scale(1.45f); }
    if (!s.startMode) {
        Node& b = n.at("ContinueButton");
        const bool on = s.continuePressed || pressed(Continue, 0);
        if (kDecades) { b.at("GlowOnContainer").show(on).scale(1); b.at("OverlaySprite").fade(0); }
        else if (on) b.at("Glow ALPHA 0").fade(1);
        if (!s.continuePressed) region(b.at("HoleSprite").rect(), Continue);
        return;
    }
    Node& bulbs = n.at("Bulbs");
    Node& model = bulbs.at("BulbTemplate");
    for (int i = 0; i < 24; ++i) {
        const float a = i / 24.f * 6.2831853f;
        Node& b = model.copyTo(bulbs);
        b.place(375 * std::sin(a), 375 * std::cos(a));
        b.at("on").show(i < (int)(s.startProgress * 24 + 0.5f));
    }
    model.show(false);
    if (s.startHeld) n.at("StartGameButton/Glow ALPHA 0").fade(1);
    region(n.at("StartGameButton/HoleSprite").rect(), Start);
    topBar(t("PartyReadyToStartMessage"));
}

void Ui::originalHolding() {
    const auto& s = client_.state();
    if (kDecades && s.screen == Screen::Holding && !s.before.empty()) { originalBefore(); return; }
    if (s.screen == Screen::JoinedGame) { rays(scene("joined")); return; }
    if (s.screen == Screen::LookAtTv) {
        Node& n = scene("tv");
        rays(n);
        n.at("TitleLabel").say(t(s.holdingText.empty() ? "LookAtTvInstruction" : s.holdingText.c_str()));
        n.at("IconBackSprite").tint(kDecades ? room(1) : s.primary.r + s.primary.g + s.primary.b < 2.99f ? s.primary : Colour{0.176f, 0.714f, 0.953f, 1});
        return;
    }
    Node& n = scene("holding");
    rays(n);
    n.at("LocalisedLabel").show(false);
    n.at("Label").say(s.holdingText.empty() ? "" : t(s.holdingText.c_str()));
}

// --- over everything --------------------------------------------------------

void Ui::optionsMenu(bool playing) {
    const bool good = client_.link().good();
    Node& n = scene("options");
    if (dual_) {
        n.at("Right").place(421, 0);
        n.at("CogButton").place(684, 492).scale(1.35f);
        for (const char* b : {"ConnectionHelpButton", "IntroSlidesButton", "LegalInfoButton"}) { Widget& w = n.at(b).at("Label").look; w.w = 690; w.h = 90; w.size = 66; n.at(b).at("Chevron").show(false); }
        for (const char* b : {"DisconnectButtonCont", "MuteButtonCont"}) { Widget& w = n.at(b).at("Label").look; w.w = 340; w.h = 60; w.size = 44; }
    } else region(n.at("ClickAwayButton").rect(), MenuCancel);
    Node& cross = kDecades ? scene("cog") : n;
    if (kDecades) {
        cross.panel = n.panel;
        cross.deeper(200);
        cross.at("CogButton").place(961, 515);
        cross.at("CogIconSprite").show(false);
        cross.at("CrossIconSprite").show();
        n.at("RightSide").place(1024, 0);
        n.at("SlideableContainer").place(-1000, 0);
        n.at("PrivacyButton").show(false);
    }
    region(cross.at("CogButton").rect(), MenuCancel);
    cross.at("CogButton/OverlaySprite").fade(0);
    Node& help = n.at("ConnectionHelpButton");
    if (playing) { help.at("bg").tint({0.6f, 0.75f, 0.82f, 1}); } else touch(help, OpenHelp);
    n.at("IntroSlidesButton/Label").say(t("Port_Language"));
    touch(n.at("IntroSlidesButton"), LanguageMenu);
    n.at("LegalInfoButton/Label").say(t("Port_Exit"));
    touch(n.at("LegalInfoButton"), MenuExit);
    n.at("AppPrivacyButton").show(false);
    n.at("DisconnectButtonCont").show(playing);
    n.at("DisconnectButtonCont/Label").say(t("CogMenuLeaveGameButtonLabel"));
    if (playing) touch(n.at("DisconnectButton"), MenuLeave); else n.at("MuteButtonCont").place(0, 0);
    n.at("IconSpriteOff").show(muted);
    n.at("IconSpriteOn").fade(muted ? 0 : 1);
    n.at("ToggledOverlay").fade(muted ? 0.459f : 1);
    touch(n.at("MuteButton"), Mute);
    n.at("connectionDisplay/Bad").show(playing && !good);
    n.at("connectionDisplay/Good").show(playing && good);
}

void Ui::originalOverlays(ICanvas& c) {
    const auto& s = client_.state();
    const auto& link = client_.link();
    const bool playing = link.status() == ConnectionStatus::Connected && s.screen != Screen::Initial;
    if (!kDecades && playing && s.playerColour.a > 0) {
        Node& f = scene("frame");
        f.at("Container").fade(1);
        for (const char* side : {"Top", "Left", "Right", "Bottom"}) f.at("Container").at(side).tint(s.playerColour);
    }
    if (playing && !link.good()) scene("status");
    if (kDecades && playing && !languageMenu_ && !menu_ && !s.factOpen) originalHint();
    if (playing && !languageMenu_ && !menu_) cog();
    if (s.factOpen) {
        flush(c);
        Node& n = scene("fact");
        rays(n);
        n.at("Closed").show(!factUnrolled_);
        n.at("Open").show(factUnrolled_);
        n.at("ConfirmArea").show(factUnrolled_);
        n.at("AnimagicSprite").show(false);
        region(kScreen, factUnrolled_ ? Shield : Unroll);
        if (factUnrolled_) {
            const auto& facts = assets_.facts();
            const bool known = s.factNumber >= 0 && s.factNumber < (int)facts.size();
            n.at("ScrollTexture4").fade(1);
            Node& label = n.at("LabelContainer").fade(1).scale(1);
            label.at("FactText").say(known ? t(facts[s.factNumber].c_str()) : "…");
            touch(n.at("ConfirmButton"), Fact);
        } else topBar(t("PartyGameFactOpenInstruction")).panelDepth = 60;
        flush(c);
    } else factUnrolled_ = false;
    if (s.paused) {
        flush(c);
        scene("pause");
        region(kScreen, Shield);
        cog();
    }
    if (languageMenu_) {
        flush(c);
        regions_.clear();
        originalLanguages();
    }
    if (menu_) {
        flush(c);
        region(kScreen, Shield);
        optionsMenu(playing);
    }
    if (s.popup.open) {
        flush(c);
        region(kScreen, Shield);
        if (s.popup.text == "DisconnectedPopup_Explanation") {
            Node& n = scene("lost");
            touch(n.at("CloseButtonOwner"), PopupClose);
            touch(n.at("ConnectionHelpButtonOwner"), OpenHelp);
            if (lastIp_) touch(n.at("ReConnectButtonOwner"), Reconnect); else n.at("ReConnectButtonOwner").show(false);
        } else {
            Node& n = scene("popup");
            n.at("messageLabel").say(t(s.popup.text.c_str()));
            n.at("DismissButtonOwner/Label").say(t(s.popup.button.c_str()));
            touch(n.at("DismissButtonOwner"), PopupClose);
        }
    }
    flush(c);
}

void Ui::drawOriginal(ICanvas& c) {
    const auto& s = client_.state();
    c.clear({0.176f, 0.714f, 0.953f, 1});       // the plain blue behind every screen
    slider_ = {};
    if (kDecades) drawRings(c);
    if (languageMenu_) { originalOverlays(c); return; }
    switch (s.screen) {
    case Screen::Initial: originalInitial(); break;
    case Screen::NameEntry: case Screen::Avatar: case Screen::ConfirmProfile: originalProfile(); break;
    case Screen::Portrait: originalPortrait(); break;
    case Screen::Trivia: originalTrivia(c); if (!kDecades) drawBombs(c); break;
    case Screen::Guesstimate: originalGuess(); break;
    case Screen::Ordering: originalOrdering(c); break;
    case Screen::MissingLetter: originalLetters(); break;
    case Screen::OddOneOut: originalOdd(); break;
    case Screen::Matching: originalMatching(c); break;
    case Screen::Sorting: originalSorting(); break;
    case Screen::Linking: originalLinking(); break;
    case Screen::CategorySelect: originalCategory(); break;
    case Screen::PowerPlay: originalPower(); break;
    case Screen::Overrule: originalOverrule(); break;
    case Screen::Continue: originalPrompt(); break;
    default: originalHolding();
    }
    flush(c);
    originalOverlays(c);
}

} // namespace kip
