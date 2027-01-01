// Each screen of the game: what it shows and what can be done there.
#include "view.hpp"
#include "../../../../shared/core/photo.hpp"
#include "../../../knowledge-is-power/port/core/text.hpp"

#include <cmath>
#include <cstdio>

namespace thatsyou {

static const int kOrder[12] = {NoEffect, Mirror, Mirrors, Bulge, Grid, Warp, Hourglass, Kaleidoscope, Shrink, Stretch, Square, Twist};       // in the panel
static const char* const kEffectNames[12] = {"None", "Mirror", "Warp", "Shrink", "Stretch", "Kaleidoscope", "Bulge", "Twist", "V2Mirror", "Square", "Grid", "Hourglass"};
static const char* const kColourNames[15] = {"", "Colour01BlackButton", "Colour02RedButton", "Colour03YellowButton", "Colour04BlueButton", "Colour05PinkButton", "Colour06BrownButton",
    "Colour07GreyButton", "Colour08DarkPinkButton", "Colour09GreenButton", "Colour10PurpleButton", "Colour11OrangeButton", "Colour12WhiteButton", "Colour13KhakiButton", "Colour14TurqoiseButton"};
static const uint32_t kInk[15] = {0, 0x141414, 0xef4137, 0xffdd14, 0x1f3ee6, 0xdea994, 0x734c29, 0x7f7f7f, 0xba64a7, 0x00a552, 0x652d8f, 0xf7931e, 0xffffff, 0xc68f60, 0x13d9ff};
static const char* const kTools[4] = {"PanTool", "BrushTool", "EraserTool", "SprayTool"};
static const Colour kDark = hex("333333ff"), kYellow = hex("ffd321ff"), kShadow = hex("00000090");

static size_t letters(const std::string& s) { size_t n = 0; for (char c : s) n += (c & 0xC0) != 0x80; return n; }

static std::string trimmed(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

View::View(Gui& gui, Painter& painter, Gpu& gpu, Sound& sound, Client& client, Photos& photos, kip::Discovery& finder, Device& device, Settings& settings, Words words, const Json& sounds)
    : gui_(gui), painter_(painter), gpu_(gpu), sound_(sound), client_(client), photos_(photos), finder_(finder), device_(device), settings_(settings), words_(std::move(words)) {
    for (auto& s : sounds.items()) {
        auto& to = sounds_[s.items().size() > 3 ? s.items()[0].asInt() : -1];
        if (s.items().size() < 4) continue;
        to.first = s.items()[2].asInt() != 0;
        for (auto& c : s.items()[3].items()) to.second.push_back(c.asString());
    }
    nowhere_.on = false;
    static const std::pair<Screen, const char*> screens[] = {{Initial, "01 InitialScreen"}, {Joined, "03 JoinedGameScreen"}, {NameEntry, "04 NameEntryScreen"}, {ChooseAnswer, "06 ChoosePlayerAnswerScreen"},
        {Drawing, "07 DrawingScreen"}, {TextEntry, "08 TextEntryScreen"}, {MimicPhoto, "10 MimicPhotoScreen"}, {TakePhoto, "12 QuickDrawPhotoScreen"}, {CardEntry, "14 CardEntryScreen"},
        {ConfirmProfile, "15 ConfirmProfileScreen"}, {PortraitPhoto, "17 ProfilePortraitPhotoScreen"}, {JokerEarned, "20 JokerEarnedScreen"}, {Holding, "30 GeneralHoldingScreen"},
        {OtherPhoto, "31 OtherPhotoHoldingScreen"}, {OtherUgc, "32 OtherUgcHoldingScreen"}, {LookAtTv, "33 LookAtTvHoldingScreen"}, {QuickHolding, "34 QuickDrawHoldingScreen"},
        {Continue, "40 PartyContinueScreen"}, {Help, "41 ConnectionHelpScreen"}, {ManualIp, "45 ManualIpEntryScreen"}, {ChoosePs4, "46 ChoosePS4Screen"}};
    static const std::pair<Over, const char*> overlays[] = {{Bar, "05 NavigationBarOverlay"}, {Effects, "09 CameraEffectsPanel"}, {Small, "10 SmallCameraOverlay"}, {Crumbs, "15 ProfileEntryCrumbsOverlay"},
        {Unary, "19 UnaryPopupOverlay"}, {Binary, "20 BinaryPopupOverlay"}, {Warning, "25 ConnectionWarningPopupOverlay"}, {Teach, "30 TutorialOverlay"}, {Talk, "34 ChatLogOverlay"},
        {Paused, "35 PauseOverlay"}, {Options, "37 OptionsOverlay"}, {Bad, "50 ConnectionStatusOverlay"}, {Lost, "96 DisconnectedPopupOverlay"}};
    for (const char* group : {"Screens", "Overlays"}) for (auto& k : gui_.root.at(group).kids) k->on = false;
    for (auto& s : screens) { Node& n = gui_.root.at("Screens").at(s.second); if (n.real()) screens_[s.first] = &n; }
    for (auto& o : overlays) { Node& n = gui_.root.at("Overlays").at(o.second); if (n.real()) overs_[o.first].node = &n; }

    gui_.sound = [this](int event, int action) { if (action) hush(event); else hear(event); };
    gui_.other = [this](Step& s) {
        if (s.name == "WaitForScreenIntroToFinishSequenceStep") return !intro_;
        if (s.name == "WaitForBinaryPopupToCloseSequenceStep") return !overs_[Binary].open;
        return true;
    };
    client_.show = [this](Screen to, int out, int in, bool small) { searching_ = false; change(to, out, in, small); };
    client_.popup = [this](Message m) { popup(m); };
    client_.camera = [this](bool) { photos_.effect = NoEffect; effects(false); };
    client_.finish = [this] {
        if (screen_ == Drawing) sendDrawing(false);
        else if (screen_ == TextEntry) client_.words(text_, false);
    };
    client_.finishMimic = [this] {
        if (!captured_) shoot();
        if (!captured_) return;
        forward([this] { client_.photo(MimicImage, takenGuid_, takenJpeg_, takenEffect_); });
    };
    client_.clearPictures = [this] {
        for (auto i = jpegs_.begin(); i != jpegs_.end();) {
            bool portrait = i->first == client_.party().portrait;
            for (auto& d : client_.party().chat) portrait = portrait || d.picture == i->first;
            if (portrait) { ++i; continue; }
            auto s = shown_.find(i->first);
            if (s != shown_.end()) { freeNames_.push_back(s->second.name); shown_.erase(s); }
            i = jpegs_.erase(i);
        }
    };
    client_.image = [this](const std::string& guid, const Bytes& jpeg) { got(guid, jpeg); };
    client_.unload = [this](const std::string& guid) {
        auto s = shown_.find(guid);
        if (s != shown_.end()) { freeNames_.push_back(s->second.name); shown_.erase(s); }
        jpegs_.erase(guid);
    };
    wire();
    set(Options, true);
    change(Initial, 0, 0);
}

// Everything that does not change: which button does what, what the port adds to the screens and what it leaves out.
void View::wire() {
    gui_.root.at("Background").show(false);                 // the port fills the whole screen with it
    // --- menu
    Node& menu = on(Initial);
    menu.at("TicketTransitioningContainer").show(false);
    menu.at("arrowButtons").show(false);
    tap(menu.at("consoleBUTTON"), [this] { search(); }, 0);
    tap(on(Help).at("EnterIPAddress"), [this] { own(ManualIp); });
    on(Help).at("WifiDirect").show(false);
    Node& ip = on(ManualIp);
    tap(ip.at("IPInputField"), [this] { address(); });
    tap(ip.at("ConnectButton"), [this] {
        unsigned v[4];
        if (sscanf(settings_.address.c_str(), "%u.%u.%u.%u", v, v + 1, v + 2, v + 3) == 4) { const uint32_t to = v[0] << 24 | v[1] << 16 | v[2] << 8 | v[3]; own(Initial); join(to); }
    }, 3);
    Node& bar = over(Bar);
    bar.at("TitleArea").show(false);
    bar.at("FinishedPassPlayGamesButtonOwner").show(false);
    tap(bar.at("BackButtonOwner"), [this] { back(); }, 55);

    // --- options
    Node& o = over(Options);
    tap(o.at("CogButton"), [this] { options(!full_); });
    tap(o.at("ManualIpButton"), [this] { options(false); own(ManualIp); });
    tap(o.at("ConnectionHelpButton"), [this] { options(false); own(Help); });
    tap(o.at("DisconnectButton"), [this] { leaveGame(); });
    o.at("DisconnectButtonCont/Label").say(word("CogMenuLeaveGameButtonLabel"));
    tap(o.at("MuteButton"), [this] { settings_.muted = !settings_.muted; if (settings_.muted) sound_.stopAll(); device_.remember(); options(true); });
    for (const char* n : {"IntroSlidesButton", "LegalInfoButton", "PrivacySettingsButton"}) o.at(n).show(false);
    o.at("mobile FullView").show(false);
    o.at("CrossIconSprite").show(false);

    // --- popups
    tap(over(Unary).at("DismissButtonOwner"), [this] { set(Unary, false); });
    for (const char* n : {"ConfirmButtonOwnerGreen", "ConfirmButtonOwnerRed", "YesButtonOwner", "RejoinButtonOwner"}) tap(over(Binary).at(n), [this] { set(Binary, false); auto f = std::move(yes_); yes_ = nullptr; if (f) f(); });
    for (const char* n : {"NoButtonOwner", "CancelButtonOwner", "LeaveButtonOwner"}) tap(over(Binary).at(n), [this] { set(Binary, false); auto f = std::move(no_); no_ = nullptr; if (f) f(); });
    Node& w = over(Warning);
    tap(w.at("CloseButtonOwner"), [this] { set(Warning, false); });
    for (const char* n : {"Wifi ConnectionHelpButtonOwner", "nogame ConnectionHelpButtonOwner"}) tap(w.at(n), [this] { set(Warning, false); own(Help); });
    Node& l = over(Lost);
    tap(l.at("CloseButtonOwner"), [this] { set(Lost, false); });
    tap(l.at("reconnectbuttonowner"), [this] { set(Lost, false); search(); });
    tap(l.at("connectionhelpbuttonowner"), [this] { set(Lost, false); own(Help); });

    // --- explanations
    Node& t = over(Teach);
    tap(t.at("InfoButton"), [this] { teach(lesson_); });
    tap(t.at("ContinueButtonOwner"), [this] { teachEnd(); });
    t.at("DisabledInfoButton").show(false);
    t.at("CreateHubTutorial").show(false);
    t.at("ChatBarTutorial").show(false);
    t.at("ChatTutorial/MicrophoneArrow").show(false);

    // --- chat
    Node& c = over(Talk);
    c.at("AudioVeiw").show(false);
    tap(c.at("TextChatButton"), [this] { chat(true); });
    tap(c.at("RecentMessage"), [this] { chat(true); });
    tap(c.at("BackButton"), [this] { chat(false); }, 55);
    tap(c.at("TextInputField"), [this] {
        device_.ask({word("ChatMessageFieldDefaultValue"), "", 140, false}, [this](const std::string& s) { const std::string said = trimmed(s); if (!said.empty() && client_.connected()) client_.chat(said); });
    });
    c.at("TextInputField/InputLabel").say(word("ChatMessageFieldDefaultValue"));
    c.at("ChatLogEntryPrefab").show(false);
    c.at("logContainer/ScrollBar").show(false);
    c.at("FullLog").show(false);
    c.at("MobileVisuals/Panel").show(false);

    // --- profile
    Node& cards = on(CardEntry);
    Node& sample = cards.at("CardEntryButton-PREFAB");
    int i = 0;
    std::vector<std::pair<std::string, std::string>> all;
    for (auto& m : gui_.data["cards"].members()) all.push_back({m.first, m.second.asString()});
    std::sort(all.begin(), all.end(), [](auto& a, auto& b) { return a.first.size() != b.first.size() ? a.first.size() < b.first.size() : a.first < b.first; });
    Node& table = cards.at("CardTable");
    tableX_ = table.x;
    for (auto& a : all) {
        Node& k = gui_.copy(sample, table);
        k.on = true;
        k.x = 240 + (float)(i % 6) * 480;
        k.y = -320 - (float)(i / 6) * 660;
        k.at("PlayerCard").picture = a.second;
        const int me = i++;
        tap(k, [this, me] { chooseCard(me); }, 2);
        cards_.push_back(&k);
        cardIds_.push_back(a.first);
    }
    sample.on = false;
    cards.at("CardMovementWidget").show(false);
    cards.at("Sizer").show(false);
    bigCard_ = &add(cards.at("SharedVisuals"), Node::None, "", 0, 0, 0, -16, 0);
    bigCard_->panel = true;
    bigCard_->panelDepth = 11;
    bigCard_->on = false;
    add(*bigCard_, Node::Sprite, "171_shadow_big", 909 * 1.2f, 1212 * 1.2f, 24, -24, 200, kShadow);
    bigFace_ = &add(*bigCard_, Node::Texture, "", 909, 1212, 0, 0, 201);
    tap(*bigFace_, [this] { chooseCard(-1); }, 4);
    tap(cards.at("ConfirmationButton"), [this] {
        if (chosen_ < 0) return;
        client_.party().card = settings_.card = cardIds_[(size_t)chosen_];
        device_.remember();
        const std::string& p = client_.party().portrait;
        own(PortraitPhoto, CardToPortrait, !p.empty() && jpegs_.count(p) ? PolaroidFromCard : FeedFromCard);
    }, 3);
    Node& portrait = on(PortraitPhoto);
    tap(portrait.at("CaptureButton"), [this] { shoot(); }, -1);
    tap(portrait.at("CancelButton"), [this] { retake(); });
    tap(portrait.at("ConfirmedButton"), [this] {
        if (!captured_) return;
        forward([this] {
            if (!takenGuid_.empty()) client_.portrait(takenGuid_, takenJpeg_, takenEffect_);
            own(NameEntry, PortraitToName, NameFromPhoto);
        });
    }, 3);
    Node& name = on(NameEntry);
    tap(name.at("NameInputField"), [this] { typeName(); });
    tap(name.at("ConfirmationButton"), [this] { if (!client_.party().name.empty()) own(ConfirmProfile, NameToConfirm, ConfirmFromName); }, 3);
    on(ConfirmProfile).at("mobile UgcAttachArea").show(false);
    confirmCard_ = &profileCard(on(ConfirmProfile).at("SharedVisuals"));

    // --- photos
    for (Screen s : {MimicPhoto, TakePhoto}) {
        Node& n = on(s);
        const float pw = s == MimicPhoto ? 866 : 876, k = pw / 707, y = s == MimicPhoto ? 228 : 120;
        Node& card = add(n.at("SharedVisuals"), Node::Area, "", 780 * k, 1074 * k, 0, y - 20 * k, 0);
        (s == MimicPhoto ? mimicCard_ : takeCard_) = &card;
        add(card, Node::Sprite, "171_shadow_big", 798 * k * 1.1f, 1092 * k * 1.1f, 10, -14, -30, kShadow);
        add(card, Node::Texture, "photo_frame_polaroid", 780 * k, 1074 * k, 0, 0, -20);
        Node& photo = add(card, Node::Texture, "", 707 * k, 943 * k, 0, 20 * k, -19);
        photo.name = "Photo";
        Node& flash = add(card, Node::Sprite, "170_square", 707 * k, 943 * k, 0, 20 * k, -18, hex("fff2d800"));
        flash.name = "PhotoFlash";
        tap(n.at("CaptureButton"), [this] { shoot(); }, -1);
    }
    // The order of the PS4, on a label at the top.
    Node& order = add(on(TakePhoto).at("SharedVisuals"), Node::Area, "", 1118, 190, 0, 870, 30);
    order.name = "Order";
    add(order, Node::Sprite, "173_ticket_bottom", 1111, 176, 6, 0, 30);
    add(order, Node::Sprite, "173_ticket_top", 1111, 176, 6, 0, 31, hex("d9cab6ff"));
    label(order, 1, 54, 958, 144, 0, 2, 32, hex("66605aff")).name = "OrderLabel";
    for (Node* n : {&portrait, &on(MimicPhoto), &on(TakePhoto), &over(Small)}) tap(n->at("CameraEffectsButton"), [this] { effects(!overs_[Effects].open); });
    Node& small = over(Small);
    tap(small.at("CaptureButton"), [this] { shootSmall(); }, -1);
    tap(small.at("OpenPanelButton"), [this] { smallPanel(true); });
    tap(small.at("CloseButton"), [this] { smallPanel(false); });
    small.at("CameraEffectsButtonGradient").show(false);
    small.at("SlidingPolaroid").show(false);
    Node& panel = over(Effects);
    Node& template_ = panel.at("EffectButton");
    Node& area = panel.at("ButtonArea");
    area.w = 0;
    for (int e = 0; e < kEffects; ++e) {
        Node& b = gui_.copy(template_, area);
        b.on = true;
        b.x = -kWidth / 2 + 18 + 145 + (float)e * 306;
        b.y = 0;
        const int what = kOrder[e];
        b.at("NameLabel").say(word(std::string("CameraEffectName_") + kEffectNames[what]));
        b.at("FeedTexture").picture = Photos::sample(what);
        tap(b, [this, what] { photos_.effect = what; });
        fx_.push_back(&b);
    }
    panel.at("Templates").show(false);

    // --- answers
    Node& a = on(ChooseAnswer);
    table_ = &add(a.at("SharedVisuals"), Node::Area, "", kWidth, kHeight, 0, 0, 0);
    tap(a.at("UseJokerButton"), [this] { client_.joker(!client_.party().jokerUsed); }, 25);
    tap(a.at("UseJokerButtonDisabled"), [this] { line(on(ChooseAnswer).at("JokerFailEffect/TransitionController"), true); });

    // --- drawing
    Node& d = on(Drawing);
    d.at("UGC_drawing").show(false);
    d.at("PnPBook").show(false);
    d.at("UndoFailButton").show(false);
    tap(d.at("UndoButton"), [this] { undo(); }, 38);
    for (int k = 0; k < 4; ++k) tap(d.at(kTools[k]), [this, k] { pick(k); }, -1);
    for (int k = 1; k < 15; ++k) tap(d.at(kColourNames[k]), [this, k] { colour(k); }, -1);
    static const char* const sizeNames[3] = {"SmallSizeButton", "MediumSizeButton", "LargeSizeButton"};
    for (int k = 0; k < 3; ++k) tap(d.at(sizeNames[k]), [this, k] { size_[tool_] = k; sizes(false); tools(); }, 33);
    tap(d.at("ConfirmButtonOwner"), [this] { ready(true); }, 3);
    d.at("ZoomCounter").show(false);
    d.at("ZoomIndicator").show(false);

    // --- words
    Node& text = on(TextEntry);
    text.at("BottomArea").show(false);
    Node& place = text.at("AnswerCard");
    textCard_ = &add(place, Node::Area, "", 1008, 1344, 0, 0, 0);
    add(*textCard_, Node::Sprite, "171_shadow_big", 1008 * 1.12f, 1344 * 1.12f, 18, -22, -30, kShadow);
    add(*textCard_, Node::Texture, "textentrycard", 1008, 1344, 0, 0, -20);
    textLabel_ = &label(*textCard_, 1, 80, 814, 820, 0, 60, -10, kDark);
    leftLabel_ = &label(*textCard_, 1, 50, 200, 60, 360, 560, -10, hex("333333c7"));

    // --- jokers
    Node& j = on(JokerEarned).at("SharedVisuals");
    add(j, Node::Sprite, "171_circle_550", 500, 500, 0, 480, 0, hex("00000060"));
    jokerPicture_ = &add(j, Node::Sprite, "173_deucesLogoSmall", 400, 400, 0, 480, 1);
    jokerCount_ = &label(j, 0, 260, 700, 280, 0, 90, 1, kYellow);
    jokerText_ = &label(j, 0, 100, 900, 220, 0, -130, 1, Colour());
    tap(on(Continue).at("ContinueButton"), [this] { if (!sent_) { sent_ = true; client_.proceed(); } }, 58);
    on(Continue).at("StartGameButton").tap = [] {};
}

// --- the menu ---------------------------------------------------------------

void View::popup(Message m) {
    searching_ = false;
    if (full_) options(false);
    chat(false);
    auto one = [&](const char* text, const char* button) {
        over(Unary).at("messageLabel").say(word(text));
        over(Unary).at("DismissButtonOwner/Label").say(word(button));
        set(Unary, true);
    };
    switch (m) {
        case Message::GameFull: one("GameFullPopupMessage", "GameFullPopupDismissButtonLabel"); break;
        case Message::Version: one("VersionDisparityPopupMessage", "VersionDisparityPopupDismissButtonLabel"); break;
        case Message::OnlyOne: one("OnlyOnePlayerOnlineMessage", "OnlyOnePlayerOnlineButtonLabel"); break;
        case Message::Started: one("GameStartedPopupMessage", "GameStartedPopupDismissButtonLabel"); break;
        case Message::Lost: set(Lost, true); break;
        case Message::NoGame: case Message::NoWifi:
            over(Warning).at("Wifi").show(m == Message::NoWifi);
            over(Warning).at("NoGameFound").show(m == Message::NoGame);
            set(Warning, true);
            break;
        case Message::JoinOrLeave: question("JoinOrLeavePopupMessage", "RejoinButtonOwner", "LeaveButtonOwner", [this] { search(); }); break;
        case Message::None: break;
    }
}

void View::question(const std::string& what, const char* yes, const char* no, std::function<void()> then, std::function<void()> otherwise) {
    Node& b = over(Binary);
    for (const char* n : {"ConfirmButtonOwnerGreen", "ConfirmButtonOwnerRed", "YesButtonOwner", "RejoinButtonOwner", "NoButtonOwner", "CancelButtonOwner", "LeaveButtonOwner"})
        b.at(n).show(std::string(n) == yes || std::string(n) == no);
    b.at("messageLabel").say(word(what));
    yes_ = std::move(then);
    no_ = std::move(otherwise);
    set(Binary, true);
}

void View::leaveGame() {
    question("LeavePartyGamePopupMessage", "ConfirmButtonOwnerRed", "CancelButtonOwner", [this] { if (full_) options(false); chat(false); client_.leave(); });
}

void View::search() {
    if (screen_ != Initial && !ask_.wanted) own(Initial);
    if (!device_.wifi()) { popup(Message::NoWifi); return; }
    searching_ = true;
    searched_ = 0;
}

void View::join(uint32_t ip) {
    char b[20];
    snprintf(b, sizeof b, "%u.%u.%u.%u", ip >> 24, ip >> 16 & 255, ip >> 8 & 255, ip & 255);
    settings_.address = b;
    device_.remember();
    searching_ = true;
    searched_ = 0;
    client_.connect(ip);
}

static bool ours(const kip::Console& c) {
    for (const char* n : {"Who You Know", "That's You", "That\xE2\x80\x99s You"}) if (c.app.find(n) != std::string::npos) return true;
    return false;
}

void View::initial(float dt) {
    Node& n = on(Initial);
    n.at("consoleBUTTON").show(!searching_);
    n.at("SearchingVisuals").show(searching_);
    int i = 0;
    for (auto& k : n.at("dottedCircle").kids) {
        k->on = searching_;
        k->colour.a = 1 - std::fmod((float)i++ / 20 + 10 - std::fmod(clock_ * 0.8f, 1.f), 1.f);
    }
    if (!searching_) return;
    searched_ += dt;
    if (client_.connecting()) return;                       // it tells how that ends
    std::vector<uint32_t> found, any;
    for (auto& c : finder_.consoles()) if (c.awake) { any.push_back(c.ip); if (ours(c)) found.push_back(c.ip); }
    // A PS4 that reports the game under another name can still be chosen from the list.
    if (searched_ >= 1 && found.size() == 1) join(found[0]);
    else if ((searched_ >= 1 && found.size() > 1) || (searched_ >= 6 && !any.empty())) { searching_ = false; own(ChoosePs4); }
    else if (searched_ >= 10) popup(Message::NoGame);
}

void View::consoles() {
    std::vector<kip::Console> all;
    bool some = false;
    for (auto& c : finder_.consoles()) some = some || (c.awake && ours(c));
    for (auto& c : finder_.consoles()) if (c.awake && (ours(c) || !some)) all.push_back(c);
    std::string now;
    for (auto& c : all) now += c.name + "|" + c.app + "|" + std::to_string(c.ip) + "\n";
    if (now == rowsOf_ && !rows_.empty()) return;
    rowsOf_ = now;
    Node& n = on(ChoosePs4);
    Node& sample = n.at("ConsoleConnectButtonTemplate");
    sample.on = false;
    n.at("num ps4s").say("(" + std::to_string(all.size()) + ")");
    while (rows_.size() < std::max<size_t>(1, all.size())) rows_.push_back(&gui_.copy(sample, *sample.parent));
    for (size_t i = 0; i < rows_.size(); ++i) {
        Node& r = *rows_[i];
        r.on = i < all.size();
        if (!r.on) continue;
        r.y = sample.y - 220 * (float)i;
        r.at("ButtonNameLabel").say(all[i].name);
        r.at("runningapplabel").say(ours(all[i]) ? "" : all[i].app);
        const uint32_t to = all[i].ip;
        tap(r, [this, to] { own(Initial); join(to); }, 3);
    }
}

void View::address() {
    if (!asksAddress()) return;
    for (Over o : {Unary, Warning, Lost}) if (overs_[o].open) set(o, false);
    if (full_) options(false);
    if (searching_) { searching_ = false; if (client_.connecting()) client_.leave(); }
    if (screen_ != ManualIp) own(ManualIp);
    device_.ask({word("EnterIpInstruction"), settings_.address, 15, true}, [this](const std::string& s) { settings_.address = trimmed(s); device_.remember(); });
}

void View::options(bool open) {
    full_ = open;
    Node& o = over(Options);
    o.at("mobile FullView").show(open).wall = open;
    o.at("CogIconSprite").show(!open);
    o.at("CrossIconSprite").show(open);
    if (!open) return;
    const bool in = client_.connected(), help = screen_ == Initial || screen_ == ManualIp || screen_ == ChoosePs4, ip = screen_ == ChoosePs4;
    o.at("ManualIpButton").show(ip);
    o.at("ConnectionHelpButton").show(help);
    o.at("DividerContainer").show(ip || help);
    o.at("DisconnectButtonCont").show(in);
    o.at("MuteButtonCont").x = in ? 200.f : 0.f;
    o.at("connectionDisplay").show(in);
    o.at("connectionDisplay/Bad").show(!client_.good());
    o.at("connectionDisplay/Good").show(client_.good());
    o.at("IconSpriteOff").colour.a = settings_.muted ? 1.f : 0.f;
    o.at("IconSpriteOn").colour.a = settings_.muted ? 0.f : 1.f;
    // What there is stands in the middle.
    std::vector<std::pair<Node*, float>> rows{{&o.at("List/Title"), 230}, {&o.at("ManualIpButton"), 236}, {&o.at("ConnectionHelpButton"), 236}, {&o.at("DividerContainer"), 100}, {&o.at("Bottom Section"), 400}};
    float all = 0;
    for (auto& r : rows) if (r.first->real() && r.first->on) all += r.second;
    float y = all / 2;
    for (auto& r : rows) if (r.first->real() && r.first->on) { r.first->y = y - (r.first->name == "Bottom Section" ? 0 : r.second / 2); y -= r.second; }
}

void View::menu() {
    if (modal()) return;
    if (tutorial_) { teachEnd(); return; }
    hear(1);
    options(!full_);
}

bool View::back() {
    if (overs_[Binary].open) { set(Binary, false); auto f = std::move(no_); no_ = nullptr; if (f) f(); return true; }
    if (overs_[Unary].open) { set(Unary, false); return true; }
    if (overs_[Warning].open) { set(Warning, false); return true; }
    if (overs_[Lost].open) { set(Lost, false); return true; }
    if (tutorial_) { teachEnd(); return true; }
    if (full_) { options(false); return true; }
    if (chatOpen_) { chat(false); return true; }
    if (leaving_) return true;
    if (overs_[Effects].open) { effects(false); return true; }
    if (screen_ == Drawing && sizesOpen_) { sizes(false); return true; }
    if (screen_ == Drawing && flicking_) { ready(false); return true; }
    if (screen_ == CardEntry && chosen_ >= 0) { chooseCard(-1); return true; }
    if (captured_ && (screen_ == PortraitPhoto || screen_ == MimicPhoto || screen_ == TakePhoto)) { retake(); return true; }
    if (screen_ == Help || screen_ == ManualIp || screen_ == ChoosePs4) { own(Initial); return true; }
    if (screen_ == Initial && searching_) { searching_ = false; if (client_.connecting()) client_.leave(); return true; }
    if (screen_ == Initial) { if (device_.phone()) return false; question("ExitAppPopupMessage", "YesButtonOwner", "NoButtonOwner", [this] { device_.quit(); }); return true; }
    leaveGame();
    return true;
}

// --- overlays ---------------------------------------------------------------

void View::overlays(float dt) {
    const Party& p = client_.party();
    const bool profile = screen_ == CardEntry || screen_ == PortraitPhoto || screen_ == NameEntry || screen_ == ConfirmProfile;
    set(Bar, screen_ == Help || screen_ == ManualIp || screen_ == ChoosePs4);
    set(Crumbs, profile);
    if (overs_[Crumbs].open) crumbs();
    set(Small, small_ && !leaving_ && p.playing);
    set(Paused, p.paused && p.playing);
    set(Bad, client_.connected() && !client_.good());
    set(Talk, p.online && p.playing && p.created && !profile && screen_ != Initial);
    if (!overs_[Talk].open && chatOpen_) chat(false);
    if (overs_[Talk].open) {
        over(Talk).at("PendingVisuals").show(p.unread > 0 && !chatOpen_);
        if (chatSeen_ != p.chat.size()) chatRows();
        if (chatOpen_) client_.party().unread = 0;
    }
    if (full_) { over(Options).at("connectionDisplay/Bad").show(!client_.good()); over(Options).at("connectionDisplay/Good").show(client_.good()); }

    // What is explained on this screen.
    int lesson = 0;
    if (chatOpen_) lesson = 6;
    else if (screen_ == ChooseAnswer) lesson = 2;
    else if (screen_ == Drawing) lesson = flicking_ ? 3 : 4;
    else if (screen_ == ManualIp) lesson = 1;
    else if (screen_ == ConfirmProfile || (screen_ == TextEntry && !text_.empty()) || ((screen_ == MimicPhoto || screen_ == TakePhoto) && captured_)) lesson = 3;
    lesson_ = lesson;
    set(Teach, lesson || tutorial_);
    Node& t = over(Teach);
    t.at("ButtonContainer").show(!tutorial_ && !full_);
    t.at("SharedContainer").show(tutorial_ != 0);
    t.at("IndividualContainer").show(tutorial_ != 0);
    if (tutorial_ && !p.playing && tutorial_ != 1) teachEnd();
    if (lesson && !tutorial_ && !(settings_.taught >> lesson & 1) && !intro_ && !leaving_ && since_ > 0.8f && free()) teach(lesson);

    for (int i = 0; i < kOvers; ++i) {
        Overlay& o = overs_[i];
        if (!o.node) continue;
        if (o.run && gui_.advance(*o.run->sequence, dt)) o.run = nullptr;
        if (!o.open && !o.run) o.node->on = false;
        if (i == Unary || i == Binary || i == Warning || i == Lost || i == Paused) o.node->wall = o.open;
    }
}

void View::crumbs() {
    Node& c = over(Crumbs);
    c.at("ProfileFlowButtonArea").show(false);
    const int at = screen_ == CardEntry ? 0 : screen_ == PortraitPhoto ? 1 : screen_ == NameEntry ? 2 : 3;
    static const char* const stages[4] = {"CrumbFlowStageView_Card", "CrumbFlowStageView_photo", "CrumbFlowStageView_name", "CrumbFlowStageView_confirm"};
    for (int i = 0; i < 4; ++i) for (auto& k : c.at(stages[i]).kids) {
        const char kind = k->name[0] == 'W' || k->name[0] == 'w' ? 'w' : k->name == "alpha_solid" ? 's' : 'r';
        k->on = kind == (i == at ? 'w' : i < at ? 's' : 'r');
    }
}

void View::teach(int type) {
    if (!type) return;
    tutorial_ = type;
    letGo();
    settings_.taught |= 1 << type;
    device_.remember();
    Node& t = over(Teach);
    t.wall = true;
    std::string what;
    switch (type) {
        case 1: what = "ManualIP"; break;
        case 2: what = "Answers_Sendable"; break;
        case 4: what = "Drawing"; break;
        case 6: case 7: what = "PartyChat"; break;
        default: what = screen_ == ConfirmProfile ? "ProfileCreation_Sendable" : screen_ == TextEntry ? "TextRound_Sendable" : screen_ == Drawing ? "Drawing_Sendable" : "TakePhoto_Sendable";
    }
    t.at("mobile_TitleLabel").say(word("Tutorial_" + what + "_Title"));
    for (const char* n : {"DrawingTutorial", "ChatTutorial", "StaticTutorial"}) t.at(n).show(false);
    Node& own = t.at(type == 4 ? "DrawingTutorial" : type >= 6 ? "ChatTutorial" : "StaticTutorial");
    own.show();
    t.on = true;
    gui_.anchor(t, true);
    if (type == 4 || type >= 6) play(own.at("FirstInstructionsSequence"));
    else { own.at("mobile_InstructionLabel").say(word("Tutorial_" + what + "_Instructions")); play(own.at("Sequence")); }
    Node& go = t.at("ContinueButtonOwner");
    go.x = 0;
}

void View::teachEnd() {
    tutorial_ = 0;
    over(Teach).wall = false;
    letGo();
}

void View::chat(bool open) {
    if (open == chatOpen_) return;
    chatOpen_ = open;
    Node& c = over(Talk);
    c.at("FullLog").show(open);
    c.at("MobileVisuals/Panel").show(open);
    c.wall = open;
    play(c.at(open ? "BackButtonOnly" : "ChatButtonOnly"));
    talkScroll_ = 0;
    if (open) { chatSeen_ = (size_t)-1; gui_.anchor(c, true); chatRows(); }
    letGo();
}

// The newest message is the first one.
void View::chatRows() {
    const Party& p = client_.party();
    chatSeen_ = p.chat.size();
    Node& c = over(Talk);
    if (!p.chat.empty()) {
        const Chat& last = p.chat.back();
        c.at("RecentMessage/namelabel").say(last.name);
        c.at("RecentMessage/messagelabel").say(last.text);
        if (!chatOpen_ && !last.own) play(c.at("ShowLatestMessage"));
    }
    if (!chatOpen_) return;
    Node& sample = c.at("ChatLogEntryPrefab");
    const size_t n = std::min<size_t>(30, p.chat.size());
    while (talk_.size() < n) talk_.push_back(&gui_.copy(sample, *sample.parent));
    float y = sample.y + talkScroll_;
    for (size_t i = 0; i < talk_.size(); ++i) {
        Node& r = *talk_[i];
        r.on = i < n;
        if (!r.on) continue;
        const Chat& m = p.chat[p.chat.size() - 1 - i];
        r.y = y;
        show(r.at("Texture"), m.picture, "placeholderpersonsq");
        r.at("namelable").say(m.name);
        Node& words = r.at("messagelabel");
        words.say(m.text);
        words.h = 1200;
        float size = 0;
        std::vector<Painter::Line> lines;
        gui_.laidOut(words, size, lines);
        const float h = std::max(180.f, 84 + (float)lines.size() * (size > 0 ? size : 50) * 1.2f + 34);
        for (const char* b : {"BackgroundBubbleWithTrangle", "BackgroundBubble"}) {
            Node& s = r.at(b);
            s.h = h;
            if (s.pivot / 3 == 1) s.y = -h / 2;
            s.tint(hex(m.own ? "4dbc8932" : "5cb2ce32"));
        }
        r.at("BackgroundBubble").show(false);
        y -= h + 40;
    }
    talkHeight_ = sample.y + talkScroll_ - y;
}

// --- the profile ------------------------------------------------------------

void View::chooseCard(int i) {
    if (i == chosen_) i = -1;
    if (i >= 0) { grown_ = i; bigFace_->picture = cards_[(size_t)i]->at("PlayerCard").picture; }
    const bool was = chosen_ >= 0;
    chosen_ = i;
    if (was != (i >= 0)) line(on(CardEntry).at("mobile ConfirmationTransitionArea"), i >= 0);
}

void View::list(float dt) {
    const float most = std::max(0.f, 6 * 480 - (kWidth - 40));
    if (std::none_of(fingers_.begin(), fingers_.end(), [](auto& f) { return f.second.does == ScrollsCards; })) {
        scroll_ += scrollSpeed_ * dt;
        scrollSpeed_ *= std::exp(-dt * 5);
    }
    scroll_ = std::clamp(scroll_, -most, 0.f);
    Node& n = on(CardEntry);
    Node& t = n.at("CardTable");
    t.x += (tableX_ + scroll_ - t.x) * std::min(1.f, dt * 18);
    Node& bar = n.at("ScrollBar/FgSprite");
    const float part = kWidth / (most + kWidth);
    bar.w = 1176 * part;
    bar.pivot = 4;
    bar.x = -1176 / 2 + bar.w / 2 + (1176 - bar.w) * (most > 0 ? -(t.x - tableX_) / most : 0);
    // The chosen card comes to the middle and grows to the size that it has on the next screen.
    grow_ = std::clamp(grow_ + (chosen_ >= 0 ? dt : -dt) / 0.25f, 0.f, 1.f);
    if (grow_ <= 0) grown_ = -1;
    for (size_t i = 0; i < cards_.size(); ++i) cards_[i]->on = (int)i != grown_;
    bigCard_->on = grown_ >= 0;
    if (grown_ < 0) return;
    const float k = grow_ * grow_ * (3 - 2 * grow_), small = 422.f / 909;
    const Matrix w = cards_[(size_t)grown_]->world();
    bigCard_->x = w.tx * (1 - k);
    bigCard_->y = w.ty * (1 - k) - 16 * k;
    bigCard_->sx = bigCard_->sy = small + (1 - small) * k;
}

Node& View::profileCard(Node& to) {
    Node& c = add(to, Node::Area, "", 909, 1212, 0, -20, 0);
    add(c, Node::Sprite, "171_shadow_big", 578 * 1.57f * 1.15f, 772 * 1.57f * 1.15f, 32, -32, -40, kShadow);
    add(c, Node::Texture, "", 909, 1212, 0, 0, -30).name = "Card";
    add(c, Node::Texture, "photo_frame_polaroid", 780, 1074, 0, 0, -20);
    add(c, Node::Texture, "", 707, 943, 0, 20, -19).name = "Portrait";
    add(c, Node::Texture, "171_gradient", 704, 326, 0, -288, -18, hex("000000c0"));
    label(c, 0, 90, 572, 146, 0, -345, -17, kYellow).name = "Name";
    return c;
}

void View::profile(Node& c) {
    const Party& p = client_.party();
    c.at("Card").picture = gui_.data["cards"][p.card.c_str()].asString();
    show(c.at("Portrait"), p.portrait, "placeholderperson");
    c.at("Name").say(kip::toUpper(p.name));
}

void View::typeName() {
    device_.ask({word("EnterNameTitle"), client_.party().name, 10, false}, [this](const std::string& s) {
        if (screen_ != NameEntry) return;
        const std::string n = trimmed(s);
        const bool had = !client_.party().name.empty();
        client_.party().name = settings_.name = n;
        device_.remember();
        if (had != !n.empty()) play(on(NameEntry).at(n.empty() ? "RemoveConfirmationSequence" : "ConfirmationSequence"));
        nameChanged();
    });
}

void View::nameChanged() {
    Node& l = on(NameEntry).at("NameInputLabel");
    const std::string& n = client_.party().name;
    l.align = 2;
    l.say(n.empty() ? word("EnterNameTitle") : kip::toUpper(n)).tint(n.empty() ? hex("ffffff46") : kYellow);
}

// --- words ------------------------------------------------------------------

void View::write() {
    device_.ask({client_.party().instruction.empty() ? word("Tutorial_TextRound_Sendable_Title") : word(client_.party().instruction), text_, 80, false}, [this](const std::string& s) {
        if (screen_ != TextEntry || client_.party().sent) return;
        text_ = trimmed(s);
        if (text_.empty()) card_ = nullptr;
        else card(textCard_, [this] { client_.words(text_, true); });
    });
}

// --- photos -----------------------------------------------------------------

void View::shoot() {
    if (!photos_.ready() || packing_ || client_.party().sent) return;
    std::vector<uint32_t> px = photos_.take();
    if (px.empty()) return;
    const bool first = !captured_;
    captured_ = true;
    takenGuid_ = Client::guid();
    takenEffect_ = photos_.effect != NoEffect;
    takenJpeg_.clear();
    keep(takenGuid_, px, Photos::kW, Photos::kH);
    hear(28);
    flash_ = 1;
    packing_ = true;
    if (screen_ == TakePhoto && client_.party().taking == CanvasImage) client_.canvasTaken(takenGuid_, takenEffect_);
    const std::string guid = takenGuid_;
    pack(std::move(px), [this, guid](const Bytes& jpeg) {
        jpegs_[guid] = jpeg;
        if (guid != takenGuid_) return;
        takenJpeg_ = jpeg;
        packing_ = false;
        auto f = std::move(sendTaken_);
        sendTaken_ = nullptr;
        if (f) f();
    });
    effects(false);
    if (screen_ == PortraitPhoto) {
        play(on(PortraitPhoto).at("FromFeedToCapturedPhoto"));
        play(on(PortraitPhoto).at("SlideInConfirmControls"));
    } else if (first && (screen_ == MimicPhoto || screen_ == TakePhoto)) {
        const int what = screen_ == MimicPhoto ? (int)MimicImage : client_.party().taking;
        card(screen_ == MimicPhoto ? mimicCard_ : takeCard_, [this, what] { forward([this, what] { client_.photo(what, takenGuid_, takenJpeg_, takenEffect_); }); });
    }
}

void View::retake() {
    if (packing_ || (card_ && flick_.state != Flick::Rest)) return;
    captured_ = false;
    card_ = nullptr;
    if (screen_ == PortraitPhoto) {
        play(on(PortraitPhoto).at("FromCapturedPhotoToFeed"));
        play(on(PortraitPhoto).at("SlideInCaptureControls"));
    }
}

void View::shot() {
    Node& n = on(screen_);
    const std::string now = photos_.ready() ? Photos::kLive : "";
    const std::string photo = captured_ ? picture(takenGuid_) : now;
    if (screen_ == PortraitPhoto) {
        n.at("FeedOwner/MainFeed").picture = now;
        n.at("CapturedPhotoOwner/PhotoTexture").picture = photo;
        return;
    }
    Node& c = screen_ == MimicPhoto ? *mimicCard_ : *takeCard_;
    c.at("Photo").picture = photo;
    c.at("PhotoFlash").colour.a = flash_;
    n.at("LeftHandAnchorArea/Feed").show(captured_);
    n.at("LeftHandAnchorArea/FeedTexture").picture = now;
    n.at("GuiViewfinder").show(!captured_);
    if (screen_ == MimicPhoto) show(n.at("MimicImage"), client_.party().target, "placeholderperson");
}

void View::effects(bool open) {
    if (open == overs_[Effects].open) return;
    if (open && !photos_.effects()) return;
    set(Effects, open);
}

void View::shootSmall() {
    if (!photos_.ready() || packing_) return;
    std::vector<uint32_t> px = photos_.take();
    if (px.empty()) return;
    const std::string guid = Client::guid();
    const bool used = photos_.effect != NoEffect;
    keep(guid, px, Photos::kW, Photos::kH);
    hear(28);
    over(Small).at("SlidingPolaroid/Preview").picture = picture(guid);
    over(Small).at("SlidingPolaroid").show();
    pose(over(Small).at("inTransition"), true);
    play(over(Small).at("outTransition"));                  // it develops
    preview_ = 4;
    packing_ = true;
    pack(std::move(px), [this, guid, used](const Bytes& jpeg) { packing_ = false; jpegs_[guid] = jpeg; client_.portrait(guid, jpeg, used); });
}

void View::smallPanel(bool open) {
    if (panel_ == open) return;
    panel_ = open;
    if (!open) effects(false);
    line(over(Small).at("PanelContainer/TransitionController"), open);
}

// --- answers ----------------------------------------------------------------

void View::answers() {
    table_->kids.clear();
    deck_.clear();
    focus_ = nullptr;
    const Party& p = client_.party();
    const size_t n = std::min<size_t>(6, p.answers.size());
    static const std::vector<Vec> places[7] = {{}, {{0, 70}}, {{-276, 98}, {276, 98}}, {{-276, 404}, {276, 404}, {0, -358}}, {{-276, 404}, {276, 404}, {-276, -358}, {276, -358}},
        {{-260, 588}, {260, 588}, {0, 24}, {-260, -541}, {260, -541}}, {{-260, 588}, {260, 588}, {-260, 24}, {260, 24}, {-260, -541}, {260, -541}}};
    const float scale = n > 4 ? std::min(398.f / 510, 530.f / 680) : 1;
    for (size_t i = 0; i < n; ++i) {
        AnswerCard c;
        c.answer = p.answers[i];
        c.x = places[n][i].x; c.y = places[n][i].y; c.scale = scale;
        c.in = -0.08f * (float)i;
        Node& k = add(*table_, Node::Area, "", 497, 680, c.x, c.y + 1600, 0);
        c.node = &k;
        const int d = (int)i * 10;
        add(k, Node::Sprite, "171_shadow_big", 497 * 1.25f, 680 * 1.2f, 10, -14, d, kShadow);
        if (c.answer.written) {
            add(k, Node::Texture, "textentrycard", 497, 680, 0, 0, d + 1);
            c.words = &label(k, 1, 60, 398, 570, 0, 3, d + 2, kDark);
        } else {
            // A cutting of a newspaper, a painting or a photo, as the round wants it.
            const bool cutting = p.round == PictureThis, painting = p.round == CanvasOpinion;
            c.photo = &add(k, Node::Texture, "", 450, 600, 0, 13, d + 2);
            if (cutting || painting) add(k, Node::Texture, "newspaperclipping_canvasopinion_mat_albedo", 562, 796, -2, -27, d + 1).uv[2] = 0.7f;
            else add(k, Node::Texture, "photo_frame_polaroid", 497, 680, 0, 0, d + 1);
            add(k, Node::Texture, "171_gradient", 452, 160, 0, -207, d + 4, hex("000000c0")).name = "Under";
            c.name = &label(k, 0, 62, 416, 74, 0, -250, d + 5, kYellow);
        }
        const int me = (int)i;
        tap(k, [this, me] { choose(me); }, -1);
        c.flick.height = 680;
        deck_.push_back(c);
    }
    stays_ = false;
}

void View::choose(int i) {
    if (i < 0 || (size_t)i >= deck_.size() || client_.party().answerSent) return;
    if (pad && client_.party().chosen == deck_[(size_t)i].answer.id) { toss(); return; }
    client_.choose(deck_[(size_t)i].answer.id);
    hear(18);
}

void View::answersTick(float dt) {
    const Party& p = client_.party();
    if (!stays_ && (p.answers.size() != deck_.size()) && !leaving_) answers();
    const size_t n = deck_.size();
    for (size_t i = 0; i < n; ++i) {
        AnswerCard& c = deck_[i];
        if (i < p.answers.size()) c.answer = p.answers[i];
        if (c.photo) show(*c.photo, c.answer.guid, "placeholderperson");
        if (c.name) { c.name->say(kip::toUpper(c.answer.name)); c.name->on = !c.answer.name.empty(); c.node->at("Under").show(!c.answer.name.empty()); }
        if (c.words) c.words->say(c.answer.text);
        c.in = std::min(1.f, c.in + dt / 0.35f);
        const bool chosen = p.chosen == c.answer.id;
        // The chosen one comes nearer.
        const float wantX = !chosen ? 0 : c.x < -1 ? 58 : c.x > 1 ? -58 : 0, wantY = !chosen ? 0 : n < 3 ? 0 : c.y > 500 ? -45 : c.y > 300 ? -18 : c.y < -300 ? (n > 4 ? 41.f : 18.f) : 0;
        const float k = std::min(1.f, dt * 14);
        c.shiftX += (wantX - c.shiftX) * k;
        c.shiftY += (wantY - c.shiftY) * k;
        const float big = c.scale * (chosen ? 1.2f : 1), was = c.node->sx;
        c.node->sx = c.node->sy = was + (big - was) * k;
        for (auto& part : c.node->kids) part->depth = part->depth % 10 + (chosen ? 90 : (int)i * 10);
        c.node->depth = chosen ? 90 : (int)i * 10;
        c.flick.tick(dt);
        if (c.flick.picked) { c.flick.picked = false; hear(84, 0.6f); }
        if (c.flick.landed) { c.flick.landed = false; hear(83, 0.6f); }
        if (c.flick.thrown) {
            c.flick.thrown = false;
            hear(10);
            hear(94);
            client_.answer();
            for (auto& o : deck_) if (&o != &c && o.flick.state == Flick::Rest) o.in = 5;      // the others fall
        }
        float down = 0;
        if (c.in > 1.001f || (p.answerSent && !chosen)) down = c.node->on ? (c.y - c.node->y) + 6000 * dt : 0;
        const float t = std::clamp(c.in, 0.f, 1.f), arrive = (1 - t) * (1 - t);
        c.node->x = c.x + c.shiftX + c.flick.x;
        c.node->y = c.y + c.shiftY + c.flick.y - arrive * 1900 - down;
        c.node->turn = c.flick.tilt() + (float)((int)i * 37 % 5 - 2) * 0.7f;
        if (down > 0 && c.node->y < -2400) c.node->on = false;
        if (c.flick.state == Flick::Gone && c.node->on) {
            c.node->on = false;
            stays_ = true;
            client_.answered();
            if (p.jokersEnabled && p.jokers > 0 && !ask_.wanted) line(on(ChooseAnswer).at("JokeringMessage/Transition"), true);
        }
    }
    // The PS4 has taken what was chosen when the time was over.
    Node& a = on(ChooseAnswer);
    a.at("ConfirmationArea").show(p.jokersEnabled);
    if (!p.jokersEnabled) return;
    a.at("JokerCounter/NumLabel").say(std::to_string(std::max(0, p.jokers - (p.jokerUsed ? 1 : 0))));
    a.at("UseJokerButton").show(p.jokers > 0);
    a.at("UseJokerButtonDisabled").show(p.jokers <= 0);
    Node& s = a.at("UseJokerButton/JokerSprite");
    s.x += ((p.jokerUsed ? 75.f : -75.f) - s.x) * std::min(1.f, dt * 16);
    a.at("JokerSpriteBW").show(!p.jokerUsed);
    a.at("UseJokerButton/ButtonSprite").tint(hex(p.jokerUsed ? "2eca92a0" : "ffffff14"));
}

// --- drawing ----------------------------------------------------------------

float View::toolSize() const {
    static const float sizes[4][3] = {{0, 0, 0}, {0.08f, 0.25f, 0.55f}, {0.08f, 0.25f, 0.55f}, {0.21f, 0.35f, 0.8f}};
    return sizes[tool_][size_[tool_]] / zoom_;
}

static std::vector<uint32_t> fitted(const std::vector<uint32_t>& px, int w, int h) {
    std::vector<uint32_t> out((size_t)Canvas::kW * Canvas::kH);
    if (w == Canvas::kW && h == Canvas::kH) return px;
    for (int y = 0; y < Canvas::kH; ++y) {
        const float fy = std::clamp(((float)y + 0.5f) * (float)h / Canvas::kH - 0.5f, 0.f, (float)h - 1.001f);
        const int yi = std::max(0, std::min((int)fy, h - 2)), y2 = std::min(h - 1, yi + 1);
        const uint32_t b = (uint32_t)((fy - (float)yi) * 256);
        for (int x = 0; x < Canvas::kW; ++x) {
            const float fx = std::clamp(((float)x + 0.5f) * (float)w / Canvas::kW - 0.5f, 0.f, (float)w - 1.001f);
            const int xi = std::max(0, std::min((int)fx, w - 2)), x2 = std::min(w - 1, xi + 1);
            const uint32_t a = (uint32_t)((fx - (float)xi) * 256);
            const uint32_t c[4] = {px[(size_t)yi * w + xi], px[(size_t)yi * w + x2], px[(size_t)y2 * w + xi], px[(size_t)y2 * w + x2]};
            uint32_t o = 0xFF000000;
            for (int s = 0; s < 24; s += 8) {
                const uint32_t top = (c[0] >> s & 255) * (256 - a) + (c[1] >> s & 255) * a, low = (c[2] >> s & 255) * (256 - a) + (c[3] >> s & 255) * a;
                o |= (top * (256 - b) + low * b) >> 16 << s;
            }
            out[(size_t)y * Canvas::kW + x] = o;
        }
    }
    return out;
}

// The photo under the ink, as soon as it is here.
bool View::loadSheet() {
    const std::string guid = client_.party().canvas;
    auto j = jpegs_.find(guid);
    if (guid.empty() || canvasOf_ == guid || j == jpegs_.end()) return false;
    canvasOf_ = guid;
    struct Work { Bytes file; std::vector<uint32_t> px; int w = 0, h = 0; };
    auto k = std::make_shared<Work>();
    k->file = j->second;
    worker_.run([k] { if (fromJpeg(k->file, k->px, k->w, k->h)) k->px = fitted(k->px, k->w, k->h); else k->px.clear(); }, [this, k, guid] { if (canvasOf_ == guid) canvas_.paper(k->px); });
    return true;
}

void View::sheet() {
    Node& d = on(Drawing);
    const Party& p = client_.party();
    const bool ticket = !p.instruction.empty() && p.round == QuickDraw;
    d.at("Party_FlickableDrawing").show(ticket);
    d.at("Party_FlickableDrawing_NoTicket").show(!ticket);
    Node& mine = d.at(ticket ? "Party_FlickableDrawing" : "Party_FlickableDrawing_NoTicket");
    if (ticket) { mine.at("M_DescriptionLabel").show().say(word(p.instruction)); mine.at("M_LocalisedDescriptionLabel").show(false); }
    else mine.at("ClippingFrame").show(p.round == CanvasOpinion);
    mine.at("Texture").show(false);
    paper_ = &mine.at(ticket ? "DrawingCanvas_partygame" : "DrawingCanvas_partygame_noticket");
    paper_->show().tint(Colour());
    paper_->picture = "*sheet";
    paper_->uv[0] = 0; paper_->uv[2] = 1;                   // the original draws on a square of which this is the middle
    board_ = &mine.at("ObjectContainer");
    canvas_.begin({});
    canvasOf_.clear();
    loadSheet();
    used_ = 0;
    zoom_ = 1; panX_ = panY_ = 0;
    tool_ = inkTool_ = Canvas::Brush;
    colour_ = 1;
    size_[1] = 1; size_[2] = 2; size_[3] = 1;
    flicking_ = sizesOpen_ = false;
    pen_ = -1;
    tools();
    sheetPlace();
}

void View::sheetPlace() {
    zoom_ = std::clamp(zoom_, 1.f, 3.f);
    const float x = kWidth / 2 * (zoom_ - 1), y = kHeight / 2 * (zoom_ - 1);
    panX_ = std::clamp(panX_, -x, x);
    panY_ = std::clamp(panY_, -y, y + (zoom_ > 1.01f ? 300 : 0));
    if (!board_) return;
    board_->sx = board_->sy = zoom_;
    board_->x = panX_;
    board_->y = panY_;
}

bool View::sheetPoint(float x, float y, float& u, float& v) {
    Matrix back;
    if (!paper_ || !(gui_.view() * paper_->world()).invert(back)) return false;
    const Vec p = back(x, y);
    u = (p.x - paper_->left()) / paper_->w;
    v = 1 - (p.y - paper_->bottom()) / paper_->h;
    return u >= -0.02f && u <= 1.02f && v >= -0.02f && v <= 1.02f;
}

void View::ink(int finger, float x, float y, bool down) {
    float u = 0, v = 0;
    const bool in = sheetPoint(x, y, u, v);
    if (down) {
        if (!in || !tool_) return;
        pen_ = finger;
        sizes(false);
        const uint32_t c = kInk[colour_];
        canvas_.colour((c & 255) << 16 | (c & 0xFF00) | c >> 16);
        canvas_.down((Canvas::Tool)tool_, u, v, toolSize(), zoom_);
        if (tool_ != Canvas::Eraser) used_ |= 1 << colour_;
        hear(tool_ == Canvas::Brush ? 41 : tool_ == Canvas::Spray ? 44 : 47, 0.6f);
        tools();
    } else if (finger == pen_) canvas_.move(u, v, 0);
}

void View::pick(int t) {
    if (t == tool_ && t) { sizes(!sizesOpen_); return; }
    static const int sound[4] = {39, 32, 38, 37};
    hear(sound[t]);
    tool_ = t;
    if (t == Canvas::Brush || t == Canvas::Spray) inkTool_ = t;
    if (!t) { zoomShown_ = 2; sizes(false); } else sizes(true);
    tools();
}

void View::nextTool() {
    if (!drawing()) return;
    static const int next[4] = {1, 3, 0, 2}, sound[4] = {39, 32, 38, 37};
    tool_ = next[tool_];
    hear(sound[tool_]);
    if (tool_ == Canvas::Brush || tool_ == Canvas::Spray) inkTool_ = tool_;
    sizes(false);
    tools();
}

void View::colour(int c) {
    colour_ = c;
    if (tool_ != Canvas::Brush && tool_ != Canvas::Spray) tool_ = inkTool_;
    hear(36);
    sizes(false);
    tools();
}

void View::sizes(bool v) {
    if (v == sizesOpen_) return;
    sizesOpen_ = v;
    hear(v ? 34 : 35);
    tools();
}

// How the buttons look.
void View::tools() {
    Node& d = on(Drawing);
    for (int k = 0; k < 4; ++k) {
        Node& b = d.at(kTools[k]);
        if (b.button) b.button->chosen = k == tool_;
        char h[10];
        snprintf(h, sizeof h, "%06xff", (unsigned)kInk[colour_]);
        if (k == Canvas::Brush || k == Canvas::Spray) b.at("ColouredIcon").tint(hex(h));
    }
    for (int k = 1; k < 15; ++k) { Node& b = d.at(kColourNames[k]); if (b.button) b.button->chosen = k == colour_; }
    Node& s = d.at("SizeSelection");
    s.show(sizesOpen_ && tool_ > 0);
    if (tool_ > 0) s.x = d.at(kTools[tool_]).x;
    static const char* const names[3] = {"SmallSizeButton", "MediumSizeButton", "LargeSizeButton"};
    for (int k = 0; k < 3; ++k) d.at(names[k]).at("ButtonSprite").tint(hex(tool_ > 0 && size_[tool_] == k ? "ffffffff" : "ffffff59"));
    const int n = canvas_.steps();
    Node& u = d.at("UndoButton");
    u.at("ButtonVisuals/IconSprite").colour.a = n ? 1 : 0.27f;
    u.at("ButtonVisuals/Label").show(n > 0).say(std::to_string(n));
    if (u.button) u.button->enabled = n > 0;
}

void View::undo() {
    if (drawing() && canvas_.undo()) { pen_ = -1; tools(); }
}

void View::ready(bool flicking) {
    if (flicking == flicking_ || client_.party().sent) return;
    if (!flicking && flick_.state != Flick::Rest) return;
    flicking_ = flicking;
    canvas_.up();
    pen_ = -1;
    sizes(false);
    zoom_ = 1; panX_ = panY_ = 0;
    sheetPlace();
    hear(flicking ? 40 : 31);
    play(on(Drawing).at(flicking ? "ToolAreaOut" : "ToolAreaIn"));
    if (flicking) card(&board_->at("FlickView"), [this] { sendDrawing(true); });
    else card_ = nullptr;
}

void View::sendDrawing(bool flicked) {
    canvas_.up();
    const int colours = used_;
    const std::string guid = Client::guid();
    pack(canvas_.picture(), [this, guid, colours, flicked](const Bytes& jpeg) { client_.drawing(guid, jpeg, colours, flicked); });
}

void View::zoom(float by, float dt) {
    if (!drawing() || std::fabs(by) < 0.15f) return;
    zoom_ = std::clamp(zoom_ * std::exp(-by * dt * 1.6f), 1.f, 3.f);
    if (zoom_ > 1.01f) { panX_ = -cursor_.x * (zoom_ - 1); panY_ = -(cursor_.y - 200) * (zoom_ - 1); }
    zoomShown_ = 1;
    sheetPlace();
}

// --- cards that are thrown --------------------------------------------------

void View::card(Node* n, std::function<void()> then) {
    if (card_ == n) { then_ = std::move(then); return; }
    card_ = n;
    then_ = std::move(then);
    flick_.reset();
    flick_.height = std::max(650.f, n->h);
    cardX_ = n->x;
    cardY_ = n->y;
}

bool View::throwable() const {
    if (!free() || leaving_) return false;
    if (card_) return flick_.state == Flick::Rest;
    if (screen_ == Drawing) return !client_.party().sent;
    return screen_ == ChooseAnswer && client_.party().chosen > 0 && !client_.party().answerSent;
}

void View::toss() {
    if (!throwable()) return;
    if (card_) { flick_.toss(); return; }
    if (screen_ == Drawing) { ready(true); return; }
    for (auto& c : deck_) if (c.answer.id == client_.party().chosen) c.flick.toss();
}

// --- fingers on what is no button -------------------------------------------

bool View::grab(int finger, float x, float y) {
    Finger& f = fingers_[finger];
    const Vec u = gui_.units(x, y);
    if (screen_ == ChooseAnswer && !client_.party().answerSent) {
        for (size_t i = 0; i < deck_.size(); ++i) if (f.tap == deck_[i].node) {
            f.does = Deals;
            f.card = (int)i;
            if (client_.party().chosen == deck_[i].answer.id) deck_[i].flick.take(u.x, u.y);
            return true;
        }
        return false;
    }
    if (overs_[Effects].open && u.y > -500 && u.y < -170) { f.does = ScrollsEffects; return true; }
    if (screen_ == CardEntry && chosen_ < 0 && u.y > -720 && u.y < 680) { f.does = ScrollsCards; scrollSpeed_ = 0; return true; }
    if (f.tap) return false;
    if (card_ && gui_.inside(*card_, x, y) && (flick_.state == Flick::Rest || flick_.state == Flick::Falling)) { f.does = Throws; flick_.take(u.x, u.y); return true; }
    if (drawing() && u.y > -480) {
        int others = 0;
        for (auto& o : fingers_) if (o.first != finger && (o.second.does == Draws || o.second.does == Pans)) ++others;
        if (others || !tool_) {                             // two fingers move and zoom the sheet with any tool
            if (pen_ >= 0) { canvas_.up(); if (canvas_.steps() && !fingers_[pen_].moved) canvas_.undo(); pen_ = -1; tools(); }
            for (auto& o : fingers_) if (o.second.does == Draws) o.second.does = Pans;
            f.does = Pans;
            pinch_ = 0;
            return true;
        }
        f.does = Draws;
        ink(finger, x, y, true);
        return true;
    }
    if (screen_ == TextEntry && gui_.inside(*textCard_, x, y)) { f.does = Throws; return true; }
    return false;
}

void View::moved(int finger, float x, float y) {
    Finger& f = fingers_[finger];
    const Vec u = gui_.units(x, y), was = gui_.units(f.x, f.y);
    switch (f.does) {
        case Throws: if (card_) flick_.drag(u.x, u.y); break;
        case Deals: {
            AnswerCard& c = deck_[(size_t)f.card];
            if (f.moved && client_.party().chosen != c.answer.id && !client_.party().answerSent) { client_.choose(c.answer.id); hear(18); }
            if (f.moved && c.flick.state == Flick::Rest) { const Vec s = gui_.units(f.x0, f.y0); c.flick.take(s.x, s.y); }
            c.flick.drag(u.x, u.y);
            break;
        }
        case Draws: ink(finger, x, y, false); break;
        case Pans: {
            std::vector<Finger*> two;
            for (auto& o : fingers_) if (o.second.does == Pans) two.push_back(&o.second);
            if (two.size() >= 2) {
                Finger* o = two[0] == &f ? two[1] : two[0];
                const Vec other = gui_.units(o->x, o->y);
                const float before = std::hypot(was.x - other.x, was.y - other.y), now = std::hypot(u.x - other.x, u.y - other.y);
                if (before > 30 && now > 30) {
                    const float old = zoom_, mx = (u.x + other.x) / 2, my = (u.y + other.y) / 2;
                    zoom_ = std::clamp(zoom_ * now / before, 1.f, 3.f);
                    // What lies between the fingers stays there.
                    panX_ = mx - (mx - panX_) * zoom_ / old + (u.x - was.x) / 2;
                    panY_ = my - (my - panY_) * zoom_ / old + (u.y - was.y) / 2;
                }
            } else { panX_ += u.x - was.x; panY_ += u.y - was.y; }
            zoomShown_ = 1;
            sheetPlace();
            break;
        }
        case ScrollsCards: scroll_ += u.x - was.x; if (dt_ > 0) scrollSpeed_ += ((u.x - was.x) / dt_ - scrollSpeed_) * 0.4f; break;
        case ScrollsEffects: fxScroll_ += u.x - was.x; break;
        case ScrollsTalk: talkScroll_ = std::clamp(talkScroll_ + u.y - was.y, 0.f, std::max(0.f, talkHeight_ - 1500)); chatRows(); break;
        default: break;
    }
}

void View::released(int finger, bool cancelled) {
    Finger& f = fingers_[finger];
    if (cancelled && f.tap && f.tap->button) f.tap->button->pressed = false;
    const int does = f.does;
    f.does = Nothing;
    if (does == Deals && (size_t)f.card < deck_.size()) deck_[(size_t)f.card].flick.release();
    if (does == Throws) {
        if (card_) flick_.release();
        if (f.moved || cancelled) return;
        if (screen_ == TextEntry) { flick_.reset(); flick_.height = 1344; write(); }
        else if (screen_ == Drawing) { flick_.reset(); if (card_) { card_->x = cardX_; card_->y = cardY_; card_->turn = 0; } ready(false); }
    }
    if (does == Draws && finger == pen_) {
        canvas_.up();
        pen_ = -1;
        hush(tool_ == Canvas::Brush ? 41 : tool_ == Canvas::Spray ? 44 : 47);
    }
    if (does == Pans) hear(51, 0.5f);
}

// --- the end of a step ------------------------------------------------------

void View::continues(float dt) {
    Node& n = on(Continue);
    if (!client_.party().startPrompt) return;
    Node& b = n.at("StartGameButton");
    const bool now = b.button && b.button->pressed && !sent_;
    if (now && held_ <= 0) hear(16);
    if (!now && held_ > 0 && !sent_) hush(16);
    const float before = held_;
    held_ = std::clamp(held_ + (now ? dt / 2 : sent_ ? 0 : -dt), 0.f, 1.f);
    if (before < 1 && held_ >= 1) { hear(17); hear(15); sent_ = true; device_.vibrate(60); client_.startGame(); }
    n.at("indicationBarFgSprite").fill = held_;
    Node& glow = n.at("StartIndicationScreenTexture");
    const float k = std::clamp((held_ - 0.9f) / 0.1f, 0.f, 1.f);
    glow.colour.a = 0.47f * k;
    glow.sx = glow.sy = 0.7f + 0.3f * k;
}

void View::joker(float) {
    const Party& p = client_.party();
    const bool half = since_ > 1;
    const int gained = p.jokers - p.jokersBefore;
    jokerCount_->say(std::to_string(half ? p.jokers : p.jokersBefore));
    jokerText_->say(word(gained > 1 ? "JokerAddedPluralMessage" : "JokerAddedMessage"));
    if (half && !sent_) { sent_ = true; hear(22); }
    const float t = std::clamp(since_ / 0.5f, 0.f, 1.f), k = 1 + 0.25f * std::sin(t * 3.1416f), hop = half ? 1 + 0.2f * std::max(0.f, 1 - (since_ - 1) / 0.3f) : 1;
    jokerPicture_->sx = jokerPicture_->sy = t * k;
    jokerPicture_->turn = (1 - t) * 180;
    jokerCount_->sx = jokerCount_->sy = hop;
}

// --- all of it --------------------------------------------------------------

void View::enter(Screen s, int in) {
    const Party& p = client_.party();
    Node& n = on(s);
    card_ = nullptr;
    captured_ = false;
    sent_ = false;
    held_ = 0;
    for (Node* c : {textCard_, mimicCard_, takeCard_, confirmCard_}) {
        c->x = 0; c->turn = 0;
        c->y = c == textCard_ ? 0 : c == mimicCard_ ? 228 - 20 * 866.f / 707 : c == takeCard_ ? 120 - 20 * 876.f / 707 : -20;
    }
    switch (s) {
        case Holding: {
            const bool some = !p.holding.empty();
            n.at("LocalisedLabel").show(false);
            n.at("CustomMessage/Label").show(some).say(word(p.holding));
            break;
        }
        case OtherPhoto: n.at("TitleLabel").say(word(p.holding)); break;
        case OtherUgc: n.at("WaitingForUgc/Label").say(word(p.holding)); break;
        case ChooseAnswer: answers(); if (p.jokersEnabled) line(n.at("ConfirmationArea/transitioncontroller"), true); pose(n.at("JokeringMessage/Transition"), false); break;
        case Drawing: sheet(); break;
        case TextEntry: {
            text_.clear();
            const std::string title = p.instruction.empty() ? "" : word(p.instruction);
            n.at("Ticket").show(!title.empty());
            n.at("Ticket/HeadingLabel").say("");
            n.at("Ticket/DescriptionLabel").say(title);
            raise_ = 0;
            break;
        }
        case TakePhoto: n.at("Order").show(!p.instruction.empty()); n.at("OrderLabel").say(p.instruction.empty() ? "" : word(p.instruction)); break;
        case CardEntry: {
            chosen_ = grown_ = -1;
            grow_ = 0;
            scrollSpeed_ = scroll_ = 0;
            pose(n.at("mobile ConfirmationTransitionArea"), false);
            if (client_.party().card.empty()) client_.party().card = settings_.card;
            if (client_.party().name.empty()) client_.party().name = settings_.name;
            for (size_t i = 0; i < cardIds_.size(); ++i) if (cardIds_[i] == p.card) scroll_ = -(float)(i % 6) * 480 + 336;
            break;
        }
        case PortraitPhoto:
            n.at("CardBackgroundDisplay/Texture").picture = gui_.data["cards"][p.card.c_str()].asString();
            if (in == PolaroidFromCard) { captured_ = true; takenGuid_ = p.portrait; takenJpeg_ = jpegs_[p.portrait]; }
            n.at("TransitioningConfirmationOwner").y = captured_ ? 0.f : -284.f;
            break;
        case NameEntry: {
            n.at("CardTexture").picture = gui_.data["cards"][p.card.c_str()].asString();
            n.at("NameLabel").say(kip::toUpper(p.name));
            nameChanged();
            break;
        }
        case ConfirmProfile: profile(*confirmCard_); card(confirmCard_, [this] { hear(85); client_.profileDone(); }); break;
        case Continue:
            n.at("StartButtonOwner").show(p.startPrompt);
            n.at("ContinueButtonOwner").show(!p.startPrompt);
            hear(57);
            break;
        case ChoosePs4: rowsOf_ = "-"; consoles(); break;
        case QuickHolding: n.at("completedTexture").tint(Colour()); break;
        default: break;
    }
}

void View::left(Screen s) {
    card_ = nullptr;
    if (s == Drawing) { canvas_.up(); pen_ = -1; flicking_ = false; if (board_) { zoom_ = 1; panX_ = panY_ = 0; sheetPlace(); Node& v = board_->at("FlickView"); v.turn = 0; if (cardOf_ == &v) { v.x = cardX_; v.y = cardY_; } } }
    if (s == PortraitPhoto || s == MimicPhoto || s == TakePhoto) effects(false);
}

void View::tick(float dt) {
    dt_ = dt;
    clock_ += dt;
    worker_.tick();
    const Party& p = client_.party();
    stage(dt);

    // --- the card
    if (card_) {
        cardOf_ = card_;
        const float before = tilt_;
        flick_.tick(dt);
        tilt_ = flick_.tilt();
        if (flick_.picked) { flick_.picked = false; hear(84); }
        if (flick_.landed) { flick_.landed = false; hear(83); }
        if (flick_.thrown) { flick_.thrown = false; hear(10); }
        if (std::fabs(tilt_ - before) > 60 * dt && std::fabs(tilt_ - before) > 1) hear(82, 0.5f);
        card_->x = cardX_ + flick_.x;
        card_->y = cardY_ + flick_.y;
        card_->turn = tilt_;
        if (flick_.state == Flick::Gone) { auto f = std::move(then_); then_ = nullptr; if (f) f(); if (flick_.state == Flick::Gone) card_ = nullptr; }
    }

    // --- photos
    const bool photo = screen_ == PortraitPhoto || screen_ == MimicPhoto || screen_ == TakePhoto;
    live_ = !leaving_ && ((photo && !p.sent) || (overs_[Small].open && panel_)) && !p.paused;
    photos_.run(live_, overs_[Effects].open);
    photos_.tick(dt);
    flash_ = std::max(0.f, flash_ - dt / 0.35f);
    if (photo) shot();
    for (Screen s : {PortraitPhoto, MimicPhoto, TakePhoto}) on(s).at("CameraEffectsButton").show(photos_.effects());
    if (overs_[Small].open) {
        Node& n = over(Small);
        n.at("CameraEffectsButton").show(photos_.effects());
        n.at("SlidingPanel/FeedTexture").picture = photos_.ready() ? Photos::kLive : "";
        if (preview_ > 0 && (preview_ -= dt) <= 0) n.at("SlidingPolaroid").show(false);
        n.at("SlidingPolaroid").x = preview_ > 0 ? 420 * std::pow(std::max(std::max(0.f, preview_ - 3.6f), 0.4f - std::min(0.4f, preview_)) / 0.4f, 2.f) : 0;
    } else if (overs_[Effects].open && !photo) effects(false);
    if (overs_[Effects].open) {
        fxScroll_ = std::clamp(fxScroll_, -(18 * 2 + 12 * 306 - 16 - kWidth), 0.f);
        for (size_t i = 0; i < fx_.size(); ++i) {
            fx_[i]->x = -kWidth / 2 + 18 + 145 + (float)i * 306 + fxScroll_;
            if (fx_[i]->button) fx_[i]->button->chosen = photos_.effect == kOrder[i];
        }
    }

    // --- the screen
    switch (screen_) {
        case Initial: if (!leaving_) initial(dt); break;
        case ChoosePs4: consoles(); break;
        case ManualIp: {
            Node& n = on(ManualIp);
            unsigned v[4];
            char rest;
            const bool good = sscanf(settings_.address.c_str(), "%u.%u.%u.%u%c", v, v + 1, v + 2, v + 3, &rest) == 4 && v[0] < 256 && v[1] < 256 && v[2] < 256 && v[3] < 256;
            n.at("IPInputLabel").say(settings_.address).tint(Colour());
            n.at("invalid").show(!good && !settings_.address.empty());
            n.at("SlidingConfirmationPanel").show(good);
            break;
        }
        case CardEntry: list(dt); break;
        case ConfirmProfile: profile(*confirmCard_); break;
        case NameEntry: show(on(NameEntry).at("PhotoTexture"), p.portrait, "placeholderperson"); break;
        case ChooseAnswer: answersTick(dt); break;
        case Drawing: {
            loadSheet();
            if (canvas_.drawing() && pen_ >= 0 && fingers_.count(pen_)) { if (p.paused) { canvas_.up(); pen_ = -1; } else if (tool_ == Canvas::Spray) { float u, v; const Finger& f = fingers_[pen_]; sheetPoint(f.x, f.y, u, v); canvas_.move(u, v, dt); } }
            int x, y, w, h;
            if (canvas_.changed(x, y, w, h)) {
                if (!sheet_.texture) sheet_ = painter_.keep("*sheet", Canvas::kW, Canvas::kH, canvas_.picture().data());
                else gpu_.update(sheet_.texture, x, y, w, h, canvas_.picture().data() + (size_t)y * Canvas::kW + x, Canvas::kW);
            }
            zoomShown_ = std::max(0.f, zoomShown_ - dt);
            Node& c = on(Drawing).at("ZoomCounter");
            c.show(zoom_ > 1.01f);
            char b[12];
            snprintf(b, sizeof b, "x%.1f", zoom_);
            c.at("Label").say(b);
            break;
        }
        case TextEntry: {
            const bool some = !text_.empty();
            textLabel_->say(some ? Client::broken(text_) : word("ChatMessageFieldDefaultValue")).tint(some ? kDark : hex("33333350"));
            leftLabel_->say(std::to_string(80 - (int)letters(text_)));
            if (raise_ >= 0 && !intro_ && !leaving_ && free() && since_ > 0.5f) { raise_ = -1; if (!p.sent) write(); }
            break;
        }
        case QuickHolding: {
            Node& n = on(QuickHolding);
            const bool some = p.remaining > 0;
            n.at("mobile remainingLabel").show(some).say(some ? word("DrawingsToGoMessage" + std::to_string(std::min(5, p.remaining))) : "");
            show(n.at("completedTexture"), p.canvas);
            break;
        }
        case Continue: continues(dt); break;
        case JokerEarned: joker(dt); break;
        default: break;
    }
    overlays(dt);
    for (size_t i = 0; i < playing_.size();) if (gui_.advance(*playing_[i]->sequence, dt)) playing_.erase(playing_.begin() + (long)i); else ++i;
    for (size_t i = 0; i < lines_.size();) if (gui_.step(*lines_[i].line, lines_[i].in, dt)) lines_.erase(lines_.begin() + (long)i); else ++i;
    gui_.tick(std::min(dt, 0.05f));
}

} // namespace thatsyou
