#include "client.hpp"
#include "redaction.hpp"
#include "text.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace kip {
using namespace rules;

enum Action {
    kIdle = 1, kContinueButton = 4, kHoldingScreen = 5, kStartPrompt = 14, kEndOfGame = 15,
    kPause = 29, kUnpause = 30, kEditProfile = 31, kFact = 32,
};
enum Disconnect { kGameFull = 2, kFailed = 3, kRejected = 4, kVersion = 5, kOnlyOne = 6, kStarted = 7, kHotSpot = 8 };

const std::vector<std::string>& Client::avatars() {
    static const std::vector<std::string> ids = {
#ifdef KIP_DECADES
        "HIP_HOP", "COUNTRY", "ROCKER", "ELECTRO", "FASHION", "GAMER", "FUTURE", "POPCORN"};
#else
        "MOUNTAINEER", "HOTDOGMAN", "SPACEMAN", "MAGICIAN", "COWGIRL", "GOFF", "SCIENTIST", "LOVER"};
#endif
    return ids;
}

Client::Client(Transport& link, DeviceInfo device) : link_(link), device_(std::move(device)) {
    link_.onConnectFailed = [this] { popup(kFailed); };
    link_.onLost = [this] { popup(kFailed); };
    link_.onRefused = [this](int reason) {
        popup(reason == 1 ? kStarted : reason == 2 ? kGameFull : reason == 3 ? kOnlyOne : reason == 4 ? kHotSpot : kRejected);
    };
    link_.onTransfer = [this](wire::Transfer&& t) { onTransfer(std::move(t)); };
}

// --- plumbing ---------------------------------------------------------------

void Client::send(const char* type, Json m, bool gameNamespace) {
    log(std::string("> ") + type);
    m.set("TypeString", (gameNamespace ? "KnowledgeIsPower." : "") + std::string(type));
    link_.sendJson(m.dump());
}

void Client::go(Screen s) {
    s_.screen = s;
    s_.screenSince = now_;
}

void Client::idle() {
    s_.stage = PlayingStage::Holding;
    s_.holdingText = "LookAtTvInstruction";
    go(Screen::LookAtTv);
}

void Client::resetGame() {
    std::string name = s_.name;
    int playerId = s_.playerId, slot = s_.slot;
    s_ = GameState();
    s_.name = name;
    s_.playerId = playerId;
    s_.slot = slot;
    commands_.clear();
    timed_.clear();
    submitAt_ = 0;
    trackedRequest_ = -1;
}

void Client::popup(int message) {
    resetGame();
    s_.playerId = s_.slot = -1;
    lastSync_ = -100;
    syncArrived_ = syncTick_ = 0;
    requirements_.clear();
    received_.clear();
    images_.clear();
    early_.clear();
    resourcesReported_ = true;
    log("closed, reason " + std::to_string(message));
    go(Screen::Initial);
    s_.popup.open = true;
    switch (message) {
    case kFailed: s_.popup.text = "DisconnectedPopup_Explanation"; s_.popup.button = "DisconnectedPopup_Close"; break;
    case kGameFull: s_.popup.text = "GameFullPopupMessage"; s_.popup.button = "GameFullPopupDismissButtonLabel"; break;
    case kVersion: s_.popup.text = "VersionDisparityPopupMessage"; s_.popup.button = "VersionDisparityPopupDismissButtonLabel"; break;
    case kOnlyOne: s_.popup.text = "OnlyOnePlayerOnlineMessage"; s_.popup.button = "OnlyOnePlayerOnlineButtonLabel"; break;
    case kStarted: s_.popup.text = "GameStartedPopupMessage"; s_.popup.button = "GameStartedPopupDismissButtonLabel"; break;
    case kHotSpot:
        s_.popup.text = "HotspotEstablishedConnectionFailMessage";
        s_.popup.button = "HotspotEstablishedConnectionFailButtonLabel";
        break;
    default: s_.popup.text = "ConnectionFailedPopupMessage"; s_.popup.button = "ConnectionFailedPopupDismissButtonLabel";
    }
}

void Client::drop(int message) {
    send("ClientDisconnectMessage", Json::object(), false);
    link_.disconnect(0.5f);
    popup(message);
}

void Client::connect(uint32_t ip) {
    resetGame();
    s_.playerId = s_.slot = -1;
    link_.connect(ip, device_.uid, (uint8_t)(rand() % 126));
}

void Client::leave() {
    send("ClientDisconnectMessage", Json::object(), false);
    link_.disconnect(0.5f);
    resetGame();
    s_.playerId = s_.slot = -1;
    go(Screen::Initial);
}

void Client::dismissPopup() { s_.popup = Popup(); }

// --- time -------------------------------------------------------------------

void Client::tick(double now) {
    float dt = haveNow_ ? (float)std::max(0.0, now - now_) : 0;
    now_ = now;
    haveNow_ = true;
    link_.tick(now);

    if constexpr (kDecades) tickDecades(dt);
    while (!commands_.empty()) {
        auto it = std::find_if(commands_.begin(), commands_.end(), [&](const Command& c) { return c.due <= now; });
        if (it == commands_.end()) break;
        Json m = std::move(it->msg);
        commands_.erase(it);
        if (s_.playerId <= 0) { drop(kFailed); break; }
        runCommand(m);
    }

    if (s_.setup == SetupStage::WaitToSubmit && now >= submitAt_) {
        send("ClientPlayerProfileMessage", Json::object()
            .set("playerName", s_.name).set("uppercasePlayerName", toUpper(s_.name))
            .set("deviceCultureName", device_.culture).set("playerCardId", s_.lockedAvatar), false);
        sendPortrait();
        s_.setup = SetupStage::Submitted;
    }

    if (s_.screen == Screen::Continue && s_.startMode) {
        float before = s_.startProgress;
        if (s_.startHeld && before < 1) {
            // Progress runs for two seconds; the first step jumps to 0.2 s like in the original.
            float t = before * kStartHold;
            t = t <= 0 ? 0.2f : t + dt;
            s_.startProgress = std::min(1.f, t / kStartHold);
            if (s_.startProgress >= 1) {
                sound("START_BUTTON_FULL");
                send("StartGameButtonPressedResponseMessage", Json::object().set("Response", 9), false);
                s_.stage = PlayingStage::Holding;
                s_.holdingText = "WaitForGameStartInstruction";
                go(Screen::Holding);
            }
        } else if (!s_.startHeld) s_.startProgress = std::max(0.f, before - dt / kStartHold);
    }

    if (s_.stage != PlayingStage::InActivity || s_.paused || s_.sent) return;
    s_.clock.elapsed += dt;
    if (s_.activity == ActivityType::Link && s_.linking.blockedUntil > 0 && s_.clock.elapsed >= s_.linking.blockedUntil) {
        s_.linking.blockedUntil = 0;
        s_.linking.lastA = s_.linking.lastB = -1;
        showLinkAnswers();
    }
    if (kDecades && s_.activity >= ActivityType::Order && s_.activity <= ActivityType::Match) nextRound();
    if (s_.sent || s_.clock.left() > 0 || s_.clock.interacting()) return;
    if (s_.activity == ActivityType::Trivia) sendTrivia();
    else if (s_.activity == ActivityType::Sort) sendSorting();
    else if (s_.activity == ActivityType::Link) sendLinking();
    else if (kDecades) sendChallenge();
}

// --- server messages --------------------------------------------------------

void Client::onTransfer(wire::Transfer&& t) {
    if (t.id == wire::kJsonTransferId) {
        Json m = Json::parse((const char*)t.data.data(), t.data.size());
        std::string type = m["TypeString"].asString();
        size_t dot = type.find_last_of(".+");
        if (dot != std::string::npos) type.erase(0, dot + 1);
        std::string detail;
        for (const char* k : {"action", "time", "HoldingScreenType", "PlayerID", "SlotID", "UDPPortOffset", "InterfaceVersion", "TransferID", "Msg"})
            if (m[k].type() != Json::Null) detail += std::string(" ") + k + "=" + m[k].dump();
        if (m["Requirements"].type() == Json::Array)
            for (auto& r : m["Requirements"].items()) detail += " need=" + r["Rqrmnt"].dump();
        log("< " + (type.empty() ? "unreadable, " + std::to_string(t.data.size()) + " B" : type) + detail);
        if (!type.empty()) onMessage(type, m);
        return;
    }
    log("< data " + std::to_string(t.id) + ", " + std::to_string(t.data.size()) + " B");
    if (images_.count(t.id)) { finishImage(t.id, t.data); return; }
    if (early_.size() >= 8) early_.erase(early_.begin());
    early_[t.id] = std::move(t.data);
}

void Client::finishImage(int id, const wire::Bytes& data) {
    auto it = images_.find(id);
    Json info = it->second;
    images_.erase(it);
    const std::string& guid = info["ImageGUID"].asString();
    received_.insert(guid);
    if (onImage) onImage(guid, data);
    if (info["Acknowledge"].asBool())
        send("AcknowledgeContentTransferMessage", Json::object().set("TransferType", 4).set("TransferID", id)
            .set("Successful", true), false);
    reportResources();
}

static Colour colour(const Json& j, float scale) {
    return {j["r"].asFloat() * scale, j["g"].asFloat() * scale, j["b"].asFloat() * scale, 1};
}

static std::vector<int> ints(const Json& j) {
    std::vector<int> v;
    for (auto& i : j.items()) v.push_back(i.asInt());
    return v;
}

static std::vector<PlayerSlot> players(const Json& j) {
    std::vector<PlayerSlot> v;
    for (auto& p : j.items())
        v.push_back({p["SlotIndex"].asInt(), p["Name"].asString(), p["ImageGUID"].asString(), colour(p["Colour"], 1 / 255.f),
                     p["Self"].asBool(), p["Away"].asBool()});
    return v;
}

void Client::onMessage(const std::string& type, const Json& m) {
    // The sequel starts everything on all devices at the same moment.
    if (kDecades && m["serverTick"].type() == Json::Number) { timed_.push_back({m["serverTick"].asDouble(), now_, type, m}); return; }
    handle(type, m);
}

void Client::handle(const std::string& type, const Json& m) {
    if constexpr (kDecades) if (onDecades(type, m)) return;
    if (type == "InterfaceVersionMessage") {
        if (m["InterfaceVersion"].asString() != kInterfaceVersion) drop(kVersion);
    } else if (type == "SessionStateMessage") {
        send("ClientRequestPlayerIDMessage", Json::object().set("UID", device_.uid), false);
    } else if (type == "AssignPlayerIDAndSlotMessage") {
        s_.playerId = m["PlayerID"].asInt(-1);
        s_.slot = m["SlotID"].asInt(-1);
        link_.setPortOffset(m["UDPPortOffset"].asInt());
        if (s_.setup == SetupStage::WaitAfterJoining || s_.setup == SetupStage::Submitted) {
            s_.inGame = true;
            go(Screen::JoinedGame);
        }
    } else if (type == "DisconnectCommandMessage") {
        link_.disconnect();
        popup(m["Msg"].asInt());
    } else if (type == "RejoiningClientOwnProfileMessage") {
        s_.name = m["Name"].asString();
        s_.selectedAvatar = s_.lockedAvatar = m["AvatarID"].asString();
        s_.setup = SetupStage::Submitted;
    } else if (type == "ClientQuizCommandMessage" || type == "ClientHoldingScreenCommandMessage"
               || type == "ClientEndOfGameFactCommandMessage") {
        commands_.push_back({now_ + m["time"].asFloat(), m});
    } else if (type == "ResourceRequirementsMessage") requireResources(m);
    else if (type == "ImageResourceContentTransferMessage") {
        int id = m["TransferID"].asInt();
        images_[id] = m;
        auto it = early_.find(id);
        if (it != early_.end()) {
            wire::Bytes data = std::move(it->second);
            early_.erase(it);
            finishImage(id, data);
        }
    } else if (type == "ServerAvatarStatusMessage") s_.avatarAvailable[m["AvatarID"].asString()] = m["Available"].asBool();
    else if (type == "ServerAvatarRequestResponseMessage") {
        if (trackedRequest_ < 0 || m["RequestID"].asString() != std::to_string(trackedRequest_)) return;
        trackedRequest_ = -1;
        const std::string& id = m["AvatarID"].asString();
        if (m["Available"].asBool()) {
            s_.lockedAvatar = id;
            sound(camera ? "PROFILE_PHOTO_AREA_TRANSITION" : "PROFILE_AVATAR_TO_CONFIRM");
            if (s_.screen == Screen::Avatar) go(camera ? Screen::Portrait : Screen::ConfirmProfile);
        } else {
            s_.lockedAvatar.clear();
            s_.avatarAvailable[id] = false;
            sound("PROFILE_CHARACTER_RESERVED");
        }
    } else if (type == "ServerAssignColourMessage") s_.playerColour = colour(m["Colour"], 1 / 255.f);
    else if (type == "ServerColourMessage") {
        s_.background = colour(m["BackgroundTint"], 1);
        s_.primary = colour(m["PrimaryTint"], 1);
        s_.secondary = colour(m["SecondaryTint"], 1);
        s_.rainbow = m["Rainbow"].asBool();
    } else if (type == "ServerRequestEndOfGameFactCount") {
        send("ClientEndOfGameFactCount", Json::object().set("FactCount", factCount));
    } else if (type == "ServerCategorySelectChoices") {
        if (!begin(ActivityType::Category, m, Screen::CategorySelect, 0)) return;
        if (!kDecades) {
            s_.background = colour(m["BackgroundTint"], 1);
            s_.primary = colour(m["PrimaryTint"], 1);
            s_.secondary = colour(m["SecondaryTint"], 1);
        }
        s_.category = CategorySelect();
        for (auto& c : m["CategoryChoices"].items())
            s_.category.choices.push_back({c["DisplayText"].asString(), c["DoorIndex"].asInt() + 1, c["ChoiceType"].asInt()});
        sound("CATEGORY_SELECT_APPEAR");
    } else if (type == "ServerRequestCategorySelectChoice") {
        if (in(ActivityType::Category)) sendCategory();
    } else if (type == "ServerBeginCategorySelectOverride") {
        if (!begin(ActivityType::Overrule, m, Screen::Overrule, m["DurationSeconds"].asFloat())) return;
        s_.overrule = Overrule();
        s_.overrule.status = OverruleStatus::Active;
        s_.overrule.category = {m["InitialCategorySelectChoice"].asString(), m["DoorIndex"].asInt() + 1, 0};
        sound("POWER_PICK_APPEAR");
    } else if (type == "ServerStopCategorySelectOverride") {
        if (!in(ActivityType::Overrule)) return;
        auto& st = s_.overrule.status;
        send("ClientStopCategorySelectOverrideResponse", Json::object().set("OverrideSent", st == OverruleStatus::Attempting));
        if (st == OverruleStatus::Active) st = OverruleStatus::NotActive;
    } else if (type == "ServerCategorySelectOverrideSuccess") {
        if (!in(ActivityType::Overrule)) return;
        s_.overrule.status = m["CategorySelectOverrideSuccess"].asBool() ? OverruleStatus::Accepted : OverruleStatus::Rejected;
        s_.overrule.winner = m["CategorySelectOverridePlayerName"].asString();
    } else if (type == "ServerBeginPowerPlayPhase") beginPowerPlays(m);
    else if (type == "ServerRequestPowerPlayChoice") { if (in(ActivityType::PowerPlay)) { fillTargets(); sendAbility(); } }
    else if (type == "ServerBeginTriviaAnsweringPhase") beginTrivia(m);
    else if (type == "ServerBeginGuesstimateAnsweringPhase") {
        if (!begin(ActivityType::Guess, m, Screen::Guesstimate, m["QuestionDuration"].asFloat())) return;
        s_.guess = {m["QuestionID"].asString(), m["QuestionText"].asString(), m["Unit"].asString(),
                    m["MinimumValue"].asFloat(), m["MaximumValue"].asFloat(), m["Interval"].asFloat(), 0.5f, 0};
        s_.guess.value = guessValue(0.5f, s_.guess.min, s_.guess.max, s_.guess.interval);
    } else if (type == "ServerRequestGuesstimateAnswer") { if (in(ActivityType::Guess)) sendGuess(); }
    else if (type == "ServerBeginSortingAnsweringPhase") {
        if (!begin(ActivityType::Sort, m, Screen::Sorting, m["QuestionDuration"].asFloat())) return;
        auto& q = s_.sorting = Sorting();
        q.id = m["QuestionID"].asString();
        q.text = m["QuestionText"].asString();
        q.leftLabel = m["LeftBucketLabel"].asString();
        q.leftId = m["LeftBucketID"].asString();
        q.rightLabel = m["RightBucketLabel"].asString();
        q.rightId = m["RightBucketID"].asString();
        for (auto& a : m["SortingAnswers"].items())
            q.answers.push_back({a["DisplayText"].asString(), a["AnswerID"].asString(), a["AnswerDirection"].asInt(), 0});
    } else if (type == "ServerRequestSortingAnswer") { if (in(ActivityType::Sort)) sendSorting(); }
    else if (type == "ServerBeginLinkingAnsweringPhase") {
        if (!begin(ActivityType::Link, m, Screen::Linking, m["QuestionDuration"].asFloat())) return;
        auto& q = s_.linking = Linking();
        q.id = m["QuestionID"].asString();
        q.text = m["QuestionText"].asString();
        for (auto& a : m["LinkingAnswers"].items()) {
            LinkAnswer l;
            l.text = a["DisplayText"].asString();
            l.id = a["AnswerID"].asString();
            l.match = a["MatchIndex"].asInt(-1);
            l.top = a["Direction"].asInt() == 1;
            q.answers.push_back(l);
        }
        showLinkAnswers();
    } else if (type == "ServerRequestLinkingAnswer") { if (in(ActivityType::Link)) sendLinking(); }
}

void Client::runCommand(const Json& m) {
    switch (m["action"].asInt()) {
    case kIdle:
        s_.stage = PlayingStage::Holding;
        s_.holdingText.clear();
        go(Screen::Holding);
        break;
    case kContinueButton:
        s_.stage = PlayingStage::Prompting;
        if (s_.screen == Screen::Continue && !s_.startMode && now_ - continueArrived_ <= kContinueRepeat) break;
        continueArrived_ = now_;
        sound("CONTINUE_BUTTON_ARRIVE");
        if (s_.screen == Screen::Continue && !s_.startMode) break;
        s_.startMode = s_.continuePressed = false;
        go(Screen::Continue);
        break;
    case kStartPrompt:
        s_.setup = SetupStage::PromptingStart;
        s_.startMode = true;
        s_.startHeld = false;
        s_.startProgress = 0;
        go(Screen::Continue);
        break;
    case kHoldingScreen: {
        s_.stage = PlayingStage::Holding;
        std::string text = m["HoldingScreenText"].asString();
        if (text == "***NOTSETHOLDINGSCREENTEXT") text.clear();
        switch (m["HoldingScreenType"].asInt()) {
        case 4: s_.holdingText = "LookAtTvInstruction"; go(Screen::LookAtTv); break;
        case 33: if (!kDecades) { s_.holdingText = text; go(Screen::Holding); break; } [[fallthrough]];
        case 9: s_.holdingText = "GetReadyInstruction"; go(Screen::LookAtTv); break;
        case 8: s_.holdingText = "WaitForNextQuestionInstruction"; go(Screen::Holding); break;
        case 5: s_.holdingText = text.empty() ? "WaitForOtherPlayersInstruction" : text; go(Screen::Holding); break;
        default: s_.holdingText = text; go(Screen::Holding);
        }
        break;
    }
    case kEndOfGame: {
        auto background = s_.background;
        resetGame();
        s_.background = background;
        s_.inGame = true;
        go(Screen::JoinedGame);
        break;
    }
    case kPause: s_.paused = true; break;
    case kUnpause: s_.paused = false; break;
    case kEditProfile:
        if (!s_.inGame) break;
        send("DeviceInfoMessage", Json::object().set("Response", 10).set("DeviceSize", device_.size)
            .set("DeviceOS", device_.platform).set("DeviceModel", device_.model).set("DeviceType", device_.type)
            .set("DeviceUID", device_.uid).set("DeviceOperatingSystem", device_.os), false);
        send("ClientRequestAvatarStatusMessage", Json::object());
        if (s_.setup == SetupStage::Submitted) {
            s_.holdingText = "WaitForOtherPlayersInstruction";
            go(Screen::Holding);
        } else {
            s_.setup = SetupStage::CreatingProfile;
            go(Screen::NameEntry);
        }
        break;
    case kFact:
        s_.factNumber = m["FactNumber"].asInt();
        s_.factOpen = true;
        break;
    }
}

bool Client::begin(ActivityType t, const Json&, Screen screen, float limit) {
    if (!s_.inGame || s_.stage != PlayingStage::Holding) return false;
    s_.activity = t;
    s_.stage = PlayingStage::InActivity;
    s_.clock = Clock();
    s_.clock.limit = limit;
    s_.sent = false;
    go(screen);
    return true;
}

void Client::requireResources(const Json& m) {
    requirements_.clear();
    for (auto& r : m["Requirements"].items()) {
        const std::string& guid = r["GUID"].asString();
        int need = r["Rqrmnt"].asInt();
        requirements_[guid] = need;
        if (need == 2) received_.erase(guid);
        if (need == 1 && !received_.count(guid))
            send("RequestResourceMessage", Json::object().set("ResourceGUID", guid), false);
    }
    resourcesReported_ = false;
    reportResources();
}

// The original sends the player's photo right after the profile. Before the first power plays the console
// asks every device for the portraits of all players, so without this one the whole game stands still.
void Client::sendPortrait() {
    wire::Bytes data = portrait ? portrait() : wire::Bytes();
    if (data.empty() || data.size() >= (size_t)wire::kBigThreshold - 10) { log("! no portrait to send"); return; }
    char guid[37];
    int at = 0;
    for (int i = 0; i < 16; ++i) {
        int b = (rand() >> 4) & 255;
        if (i == 6) b = (b & 0x0f) | 0x40;
        if (i == 8) b = (b & 0x3f) | 0x80;
        at += snprintf(guid + at, sizeof guid - at, i == 4 || i == 6 || i == 8 || i == 10 ? "-%02x" : "%02x", b);
    }
    received_.insert(guid);
    if (onImage) onImage(guid, data);
    int id = ++imageTransfer_;
    send("ClientImageResourceContentTransferMessage", Json::object().set("TransferID", id).set("ImageGUID", guid).set("ImgType", 2), false);
    log("> data " + std::to_string(id) + ", " + std::to_string(data.size()) + " B");
    link_.send(id, std::move(data));
}

void Client::reportResources() {
    if (resourcesReported_) return;
    Json list = Json::array();
    for (auto& r : requirements_) {
        if (r.second != 1) continue;
        if (!received_.count(r.first)) return;
        list.push(Json::object().set("GUID", r.first).set("Rqrmnt", 1));
    }
    resourcesReported_ = true;
    send("AllResourcesReceivedMessage", Json::object().set("Requirements", list), false);
}

// --- profile and prompts ----------------------------------------------------

void Client::submitName(const std::string& name) {
    if (s_.screen != Screen::NameEntry || name.empty()) return;
    s_.name = name;
    sound("PROFILE_NAME_TO_CHAR_SELECT");
    go(Screen::Avatar);
}

void Client::selectAvatar(const std::string& id) {
    if (s_.screen != Screen::Avatar || trackedRequest_ >= 0) return;
    s_.selectedAvatar = id;
    sound("AVATAR_SELECT");
}

static bool available(const GameState& s, const std::string& id) {
    auto it = s.avatarAvailable.find(id);
    return it == s.avatarAvailable.end() || it->second || id == s.lockedAvatar;
}

void Client::lockAvatar() {
    if (s_.screen != Screen::Avatar || s_.selectedAvatar.empty() || trackedRequest_ >= 0) return;
    if (!available(s_, s_.selectedAvatar)) return;
    if (s_.lockedAvatar == s_.selectedAvatar) { go(camera ? Screen::Portrait : Screen::ConfirmProfile); return; }
    trackedRequest_ = ++avatarRequest_;
    send("ClientRequestAvatarMessage", Json::object().set("RequestID", std::to_string(trackedRequest_))
        .set("AvatarID", s_.selectedAvatar).set("Request", true));
}

void Client::profileBack() {
    sound("BACK_BUTTON_CLICKED");
    if (s_.screen == Screen::ConfirmProfile && camera) go(Screen::Portrait);
    else if (s_.screen == Screen::ConfirmProfile || s_.screen == Screen::Portrait) {
        // Give the character back so that others can take it.
        send("ClientRequestAvatarMessage", Json::object().set("RequestID", std::to_string(++avatarRequest_))
            .set("AvatarID", s_.lockedAvatar).set("Request", false));
        s_.lockedAvatar.clear();
        go(Screen::Avatar);
    } else if (s_.screen == Screen::Avatar && trackedRequest_ < 0) go(Screen::NameEntry);
}

void Client::photoDone() {
    if (s_.screen != Screen::Portrait) return;
    sound("PROFILE_AVATAR_TO_CONFIRM");
    go(Screen::ConfirmProfile);
}

void Client::confirmProfile() {
    if (s_.screen != Screen::ConfirmProfile) return;
    sound("PROFILE_CONFIRM_OUTRO");
    s_.setup = SetupStage::WaitToSubmit;
    submitAt_ = now_ + kProfileSubmitDelay;
    s_.holdingText = "WaitForOtherPlayersInstruction";
    go(Screen::Holding);
}

void Client::pressContinue() {
    if (s_.screen != Screen::Continue || s_.startMode || s_.continuePressed) return;
    s_.continuePressed = true;
    sound("CONTINUE_BUTTON_SELECT");
    send("ContinuePressedResponseMessage", Json::object().set("Response", 3), false);
}

void Client::holdStart(bool held) {
    if (s_.screen != Screen::Continue || !s_.startMode || held == s_.startHeld) return;
    s_.startHeld = held;
    if (held) sound("START_BUTTON_HELD");
}

void Client::toggleFact() {
    if (s_.factOpen) sound("KNOWLEDGE_SCROLL_CLICK");
    s_.factOpen = false;
}

// --- trivia -----------------------------------------------------------------

void Client::beginTrivia(const Json& m) {
    if (!begin(ActivityType::Trivia, m, Screen::Trivia, m["QuestionDuration"].asFloat())) return;
    s_.before.clear();
    auto& t = s_.trivia = Trivia();
    t.id = m["QuestionID"].asString();
    t.text = m["QuestionText"].asString();
    t.finale = m["RoundType"].asInt() == kRoundFinal;
    t.players = players(m["PowerPlayPlayers"]);
    for (auto& a : m["Answers"].items())
        t.answers.push_back({a["DisplayText"].asString(), a["DisplayIndex"].asInt(), a["IsCorrect"].asBool()});
    std::stable_sort(t.answers.begin(), t.answers.end(), [](const Answer& a, const Answer& b) { return a.displayIndex < b.displayIndex; });
    int n = (int)t.answers.size();
    std::vector<std::string> texts;
    for (int i = 0; i < n; ++i) { texts.push_back(t.answers[i].text); if (t.answers[i].correct) t.correct = i; }

    for (auto& p : m["PowerPlays"].items()) {
        int type = p["PowerType"].asInt(), plays = std::max(0, p["Count"].asInt());
        const bool joined = !kDecades;      // numbers 10 to 12 join two of them
        bool ice = type == kFreeze || (joined && (type == kPaintFreeze || type == kFreezeBomb));
        bool paint = type == kPaint || (joined && (type == kPaintFreeze || type == kPaintConceal));
        bool bomb = type == kBomb || (joined && type == kFreezeBomb);
        bool conceal = type == kConceal || (joined && type == kPaintConceal);
        if (ice) t.iceLayers += plays * kFreezeBarriersPerPlay;
        if (paint) t.paintLayers += plays;
        auto culprits = p["Culprits"].items();
        for (int k = 0; k < std::min(plays, 16); ++k) {
            std::string face;
            if (k < (int)culprits.size())
                for (auto& q : t.players) if (q.slot == culprits[k].asInt(-1)) face = q.image;
            if (ice) t.iceFaces.push_back(face);
            if (paint) t.paintFaces.push_back(face);
        }
        if (conceal) t.concealPlays += plays;
        if (bomb && plays > 0) {
            int total = bombCount(plays);
            for (int b = 0; b < total; ++b) t.bombOwner.push_back(b % plays);
        }
    }
    t.consumed.assign(n, false);
    t.ice.assign(n, t.iceLayers);
    t.paint.assign(n, t.paintLayers);
    t.iceHit.assign(n, -1.f);
    t.wipe.assign(n, WipeTable());
    for (int l = 0; l < kPaintLayouts; ++l) t.paintLayout.push_back(l);
    for (int l = kPaintLayouts - 1; l > 0; --l) std::swap(t.paintLayout[l], t.paintLayout[rand() % (l + 1)]);
    for (int l = 0; l < std::min(t.paintLayers, 16); ++l)
        for (int b = 0; b < 2; ++b) { PaintBit bit; bit.layer = l; bit.index = b; t.bits.push_back(bit); }
    t.bombBlockUntil.assign(t.bombOwner.size(), 0.f);
    t.redacted = redactAnswers(texts, t.correct, t.concealPlays);
    t.hidden.assign(n, false);
    if (kDecades) beginEffects(m["PowerPlays"]);
}

bool Client::inputBlocked() const {
    if (s_.stage != PlayingStage::InActivity || s_.paused || s_.sent) return true;
    if (s_.activity == ActivityType::Trivia) return s_.clock.elapsed < s_.trivia.blockedUntil;
    if (s_.activity == ActivityType::Link) return s_.linking.blockedUntil > 0;
    if (s_.activity == ActivityType::Order) return s_.ordering.blockedUntil > 0;
    if (s_.activity == ActivityType::Letters) return s_.letters.blockedUntil > 0;
    if (s_.activity == ActivityType::OddOneOut) return s_.odd.blockedUntil > 0;
    if (s_.activity == ActivityType::Match) return s_.matching.blockedUntil > 0;
    return false;
}

static bool uncovered(const Trivia& t, int i) {
    return i >= 0 && i < (int)t.answers.size() && t.ice[i] == 0 && t.paint[i] == 0 && !t.consumed[i]
        && !t.locked() && !t.bugged() && !t.hidden[i] && (t.zips.empty() || t.zips[i].open);
}

void Client::beginAnswer(int i) {
    if (in(ActivityType::Trivia) && !inputBlocked() && uncovered(s_.trivia, i))
        s_.clock.interactionLimit = s_.clock.elapsed + kInteractionTime;
}

void Client::cancelAnswer() { s_.clock.interactionLimit = s_.clock.elapsed; }

void Client::chooseAnswer(int i) {
    auto& t = s_.trivia;
    if (!in(ActivityType::Trivia) || inputBlocked() || !uncovered(t, i)) return;
    if (t.finale && i != t.correct) {
        t.consumed[i] = true;
        ++t.wrongAnswers;
        t.blockedUntil = std::max(t.blockedUntil, s_.clock.elapsed + kWrongAnswerBlock);
        cancelAnswer();
        sound("ANSWER_WRONG");
        return;
    }
    t.chosen = i;
    sound("ANSWER_SELECT");
    sendTrivia();
}

void Client::tapIce(int i) {
    auto& t = s_.trivia;
    if (!in(ActivityType::Trivia) || inputBlocked() || i < 0 || i >= (int)t.ice.size() || t.ice[i] == 0 || t.paint[i] > 0) return;
    if (t.locked() || t.bugged() || t.hidden[i] || (!t.zips.empty() && !t.zips[i].open)) return;
    --t.ice[i];
    t.iceHit[i] = s_.clock.elapsed;
    sound("POWER_PLAY_FREEZE_CRACK");
}

static const PaintLayout& layoutOf(const Trivia& t, int layer) { return kPaintLayoutTable[t.paintLayout[layer % kPaintLayouts]]; }

// A small splat can be wiped once its layer is the top one on any of its answers.
static bool wipeable(const Trivia& t, const PaintBit& b) {
    if (!b.visible) return false;
    unsigned answers = layoutOf(t, b.layer).bits[b.index].answers;
    for (int i = 0; i < (int)t.hidden.size() && i < 4; ++i) if (t.hidden[i]) answers &= ~(1u << i);
    for (int i = 0; i < (int)t.paint.size() && i < 4; ++i) if ((answers >> i & 1) && b.layer >= t.paint[i] - 1) return true;
    return false;
}

static bool covers(const Quad& q, float x, float y) {
    float u, v;
    return q.locate(x, y, u, v) && u >= 0 && v >= 0 && u < 1 && v < 1;
}

bool Client::onPaint(float x, float y, bool smallOnly) const {
    const auto& t = s_.trivia;
    if (!in(ActivityType::Trivia)) return false;
    for (int i = 0; !smallOnly && i < (int)t.paint.size() && i < 4; ++i)
        if (t.paint[i] > 0 && !t.hidden[i] && covers(layoutOf(t, t.paint[i] - 1).answers[i].corners(), x, y)) return true;
    for (auto& b : t.bits) if (wipeable(t, b) && covers(layoutOf(t, b.layer).bits[b.index].corners(), x, y)) return true;
    return false;
}

bool Client::wipePaint(float x0, float y0, float x1, float y1) {
    auto& t = s_.trivia;
    if (!in(ActivityType::Trivia) || inputBlocked() || t.locked() || t.bugged()) return false;
    bool any = false;
    // Small splats first: a layer that comes off now unlocks those below it only for the next stroke.
    for (auto& b : t.bits) {
        if (!wipeable(t, b) || !b.wipe.stroke(layoutOf(t, b.layer).bits[b.index].corners(), x0, y0, x1, y1)) continue;
        any = true;
        if (b.wipe.share() >= kPaintBitClearShare) b.visible = false;
    }
    for (int i = 0; i < (int)t.paint.size() && i < 4; ++i) {
        if (t.paint[i] == 0 || t.hidden[i] || !t.wipe[i].stroke(layoutOf(t, t.paint[i] - 1).answers[i].corners(), x0, y0, x1, y1)) continue;
        any = true;
        if (t.wipe[i].share() >= kPaintClearShare) { --t.paint[i]; t.wipe[i] = WipeTable(); }
    }
    if (any && now_ >= wipeSoundAt_) { wipeSoundAt_ = now_ + 0.15; sound("POWER_PLAY_PAINT_WIPE"); }
    return any;
}

void Client::touchBomb(int i) {
    auto& t = s_.trivia;
    if (!in(ActivityType::Trivia) || inputBlocked() || i < 0 || i >= (int)t.bombBlockUntil.size() || t.bombBlockUntil[i] > 0) return;
    if (s_.clock.elapsed < kBombFuse || t.bugged()) return;
    t.bombBlockUntil[i] = s_.clock.elapsed + kBombBlock;
    t.blockedUntil = std::max(t.blockedUntil, t.bombBlockUntil[i]);
    ++t.bombsTouched;
    cancelAnswer();
    sound("POWER_PLAY_BOMB_TRIGGERED");
}

void Client::sendTrivia() {
    if (s_.sent) return;
    const auto& t = s_.trivia;
    auto cleared = [](const std::vector<int>& left) { return std::all_of(left.begin(), left.end(), [](int l) { return l == 0; }); };
    Json m = Json::object();
    m.set("ChosenAnswerDisplayIndex", t.chosen >= 0 ? t.answers[t.chosen].displayIndex : -1)
        .set("AnswerTime", s_.clock.elapsed)
        .set("NumBombsExploded", t.bombsTouched)
        .set("PaintCleared", t.paintLayers > 0 && cleared(t.paint))
        .set("IceCleared", t.iceLayers > 0 && cleared(t.ice))
        .set("NumWrongAnswers", t.wrongAnswers)
        .set("TotalPaintLayersPerAnswer", t.paintLayers);
    for (int i = 0; i < 4; ++i)
        m.set("PaintLayersClearedAnswer" + std::to_string(i), i < (int)t.paint.size() ? t.paintLayers - t.paint[i] : 0);
    if (kDecades) m.set("IndividualPaintSplatsCleared", !t.bits.empty() && std::none_of(t.bits.begin(), t.bits.end(), [](const PaintBit& b) { return b.visible; }));
    m.set("TotalIceLayersPerAnswer", t.iceLayers);
    for (int i = 0; i < 4; ++i)
        m.set("IceLayersClearedAnswer" + std::to_string(i), i < (int)t.ice.size() ? t.iceLayers - t.ice[i] : 0);
    send("ClientTriviaAnswer", m);
    s_.sent = true;
    idle();
}

// --- guesstimate ------------------------------------------------------------

void Client::moveGuess(float share) {
    if (!in(ActivityType::Guess) || inputBlocked()) return;
    auto& g = s_.guess;
    g.share = std::clamp(share, 0.f, 1.f);
    float v = guessValue(g.share, g.min, g.max, g.interval);
    if (v != g.value) sound("GUESSTIMATE_SLIDER_MOVE");
    g.value = v;
}

void Client::confirmGuess() {
    if (!in(ActivityType::Guess) || inputBlocked()) return;
    sound("GUESSTIMATE_CONFIRM");
    sendGuess();
}

void Client::sendGuess() {
    if (s_.sent) return;
    send("ClientGuesstimateAnswer", Json::object().set("ClientGuesstimateAnswerValue", s_.guess.value));
    s_.sent = true;
    idle();
}

// --- sorting ----------------------------------------------------------------

void Client::beginSort() {
    if (!in(ActivityType::Sort) || inputBlocked() || s_.sorting.dragging) return;
    s_.sorting.dragging = true;
    s_.clock.interactionLimit = s_.clock.elapsed + kInteractionTime;
    sound("CHALLENGE_SELECT_ITEM");
}

void Client::cancelSort() {
    s_.sorting.dragging = false;
    s_.clock.interactionLimit = s_.clock.elapsed;
}

void Client::dropSort(bool left) {
    auto& q = s_.sorting;
    if (!in(ActivityType::Sort) || inputBlocked() || q.current >= (int)q.answers.size()) return;
    auto& a = q.answers[q.current];
    a.chosen = left ? 1 : 2;
    sound(a.chosen == a.direction ? "CHALLENGE_ANSWER_CORRECT" : "CHALLENGE_ANSWER_WRONG");
    ++q.current;
    cancelSort();
    if (q.current >= (int)q.answers.size()) sendSorting();
}

void Client::sendSorting() {
    if (s_.sent) return;
    Json list = Json::array();
    int correct = 0;
    for (auto& a : s_.sorting.answers) {
        if (!a.chosen) continue;
        bool ok = a.chosen == a.direction;
        correct += ok;
        list.push(Json::object().set("AnswerID", a.id)
            .set("AnswerBucketID", a.chosen == 1 ? s_.sorting.leftId : s_.sorting.rightId).set("Correct", ok));
    }
    send("ClientSortingAnswer", Json::object().set("ClientSortingCorrectAnswerCount", correct).set("SortingAnswers", list));
    s_.sent = true;
    idle();
}

// --- linking ----------------------------------------------------------------

void Client::showLinkAnswers() {
    auto& answers = s_.linking.answers;
    bool used[6] = {};
    int shown = 0;
    for (auto& a : answers) {
        if (a.linked) a.slot = -1;
        if (a.slot >= 0) { used[a.slot] = true; ++shown; }
    }
    for (auto& a : answers) {
        if (shown >= 4) break;
        if (a.linked || a.slot >= 0) continue;
        // Answers come in the console's order, each into a random free place of its row.
        std::vector<int> free;
        for (int s = a.top ? 0 : 3, end = s + 3; s < end; ++s) if (!used[s]) free.push_back(s);
        if (free.empty()) continue;
        a.slot = free[rand() % free.size()];
        used[a.slot] = true;
        ++shown;
    }
}

static bool linkable(const Linking& l, int i) {
    return i >= 0 && i < (int)l.answers.size() && l.answers[i].slot >= 0 && !l.answers[i].linked;
}

void Client::beginLink(int i) {
    if (!in(ActivityType::Link) || inputBlocked() || !linkable(s_.linking, i)) return;
    s_.linking.first = i;
    s_.clock.interactionLimit = s_.clock.elapsed + kInteractionTime;
    sound("CHALLENGE_SELECT_ITEM");
}

void Client::cancelLink() {
    s_.linking.first = -1;
    s_.clock.interactionLimit = s_.clock.elapsed;
}

void Client::finishLink(int i) {
    auto& l = s_.linking;
    if (!in(ActivityType::Link) || inputBlocked()) return;
    if (!linkable(l, l.first) || !linkable(l, i) || i == l.first) { cancelLink(); return; }
    auto &a = l.answers[l.first], &b = l.answers[i];
    bool ok = a.match == i;
    l.records.push_back({a.id, b.id, ok});
    l.lastA = l.first;
    l.lastB = i;
    l.lastCorrect = ok;
    if (ok) a.linked = b.linked = true;
    l.blockedUntil = s_.clock.elapsed + (ok ? kLinkCorrectBlock : kLinkWrongBlock);
    sound(ok ? "CHALLENGE_ANSWER_CORRECT" : "CHALLENGE_ANSWER_WRONG");
    cancelLink();
    if (std::all_of(l.answers.begin(), l.answers.end(), [](const LinkAnswer& x) { return x.linked; })) sendLinking();
}

void Client::sendLinking() {
    if (s_.sent) return;
    Json list = Json::array();
    int correct = 0;
    for (auto& r : s_.linking.records) {
        correct += r.correct;
        list.push(Json::object().set("FromID", r.from).set("ToID", r.to).set("Correct", r.correct));
    }
    send("ClientLinkingAnswer", Json::object().set("ClientLinkingCorrectAnswerCount", correct).set("ClientAnswers", list));
    s_.sent = true;
    idle();
}

// --- category, power plays, power pick --------------------------------------

void Client::chooseCategory(int i) {
    if (!in(ActivityType::Category) || inputBlocked() || i < 0 || i >= (int)s_.category.choices.size()) return;
    s_.category.chosen = i;
    sound("CHOOSE_CATEGORY_SELECT");
    sendCategory();
}

void Client::sendCategory() {
    if (s_.sent) return;
    send("ClientCategorySelectChoice", Json::object().set("ChosenCategoryIndex", s_.category.chosen));
    s_.sent = true;
    idle();
}

void Client::beginPowerPlays(const Json& m) {
    if (!begin(ActivityType::PowerPlay, m, Screen::PowerPlay, 0)) return;
    s_.ability = AbilitySelect();
    s_.ability.players = players(m["PowerPlayPlayers"]);
    for (auto& p : m["PowerPlays"].items()) {
        const std::vector<int> types = kDecades ? ints(p["PowerTypes"]) : std::vector<int>{p["PowerType"].asInt()};
        s_.ability.abilities.push_back({p["DisplayIndex"].asInt(), types.empty() ? 0 : types[0], p["PowerTarget"].asInt(),
                                        p["TargetCount"].asInt(), ints(p["PowerPlayTargets"]), p["New"].asBool(), types.size() > 1 ? types[1] : 0});
    }
    std::stable_sort(s_.ability.abilities.begin(), s_.ability.abilities.end(),
                     [](const Ability& a, const Ability& b) { return a.index < b.index; });
}

void Client::chooseAbility(int i) {
    auto& a = s_.ability;
    if (!in(ActivityType::PowerPlay) || inputBlocked() || i < 0 || i >= (int)a.abilities.size()) return;
    a.chosen = i;
    a.targets.clear();
    sound("POWER_PLAY_SELECT_SLOT_SELECT");
}

void Client::clearAbility() {
    if (!in(ActivityType::PowerPlay) || inputBlocked()) return;
    s_.ability.chosen = -1;
    s_.ability.targets.clear();
    sound("BACK_BUTTON_CLICKED");
}

void Client::fillTargets() {
    auto& a = s_.ability;
    if (a.chosen < 0) return;
    auto& p = a.abilities[a.chosen];
    if (p.targetsAll() && (int)a.targets.size() < p.targetCount) a.targets = p.valid;
}

void Client::toggleTarget(int slot) {
    auto& a = s_.ability;
    if (!in(ActivityType::PowerPlay) || inputBlocked() || a.chosen < 0) return;
    auto& p = a.abilities[a.chosen];
    if (std::find(p.valid.begin(), p.valid.end(), slot) == p.valid.end()) return;
    sound("POWER_PLAY_SELECT_TARGET");
    if (p.targetsAll()) { fillTargets(); return; }
    auto it = std::find(a.targets.begin(), a.targets.end(), slot);
    if (it != a.targets.end()) { a.targets.erase(it); return; }
    if ((int)a.targets.size() >= std::max(1, p.targetCount)) a.targets.erase(a.targets.begin());
    a.targets.push_back(slot);
}

void Client::confirmAbility() {
    auto& a = s_.ability;
    if (!in(ActivityType::PowerPlay) || inputBlocked() || a.chosen < 0) return;
    fillTargets();
    if ((int)a.targets.size() != a.abilities[a.chosen].targetCount) return;
    sound("POWER_PLAY_CONFIRM_TARGET");
    sendAbility();
}

void Client::sendAbility() {
    if (s_.sent) return;
    const auto& a = s_.ability;
    // An incomplete choice is replaced by an empty one.
    int index = -1;
    Json targets = Json::array();
    if (a.chosen >= 0 && (!a.targets.empty() || a.abilities[a.chosen].targetCount == 0)) {
        index = a.abilities[a.chosen].index;
        for (int t : a.targets) targets.push(t);
    }
    send("ClientPowerPlayChoice", Json::object().set("PowerPlaySlotIndex", index).set("TargetSlotIndex", targets));
    s_.sent = true;
    idle();
}

void Client::pressOverrule() {
    if (!in(ActivityType::Overrule) || s_.overrule.status != OverruleStatus::Active || s_.paused) return;
    s_.overrule.status = OverruleStatus::Attempting;
    sound("VETO_BUTTON_CLICKED");
    send("ClientCategorySelectOverride", Json::object().set("DurationSeconds", s_.clock.elapsed));
}

} // namespace kip
