#include "client.hpp"
#include "../../../knowledge-is-power/port/core/text.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace thatsyou {

static const char* const kVersion = "2016_07_12_1645";

enum Action {
    kIdle = 1, kJokerScreen = 2, kAnswerQuestion = 3, kContinueButton = 4, kHoldingScreen = 5, kDrawing = 7, kTextEntry = 8, kScenario = 9, kTakeCanvas = 12,
    kStartPrompt = 14, kEndOfGame = 15, kSendAnswer = 16, kSendJoker = 17, kSendText = 18, kSendDrawing = 19, kUgcSelection = 20, kCollection = 21, kActivity = 22,
    kMimicThis = 23, kSendMimic = 24, kQuickPhoto = 25, kQuickDrawing = 27, kSendQuickDrawing = 28, kPause = 29, kUnpause = 30, kEditProfile = 31,
};

int Client::round(int wire) {
    switch (wire) {
        case 1: return TopDrawer;
        case 2: return TheirPicture;
        case 4: return PictureThis;
        case 8: return CanvasOpinion;
        case 16: return OwnPicture;
        case 32: return BlankYou;
        case 64: return MimicThis;
        case 128: return WouldYouRather;
        case 256: return QuickDraw;
        default: return NoRound;
    }
}

std::string Client::broken(const std::string& text) {
    const std::u16string all = kip::toUtf16(text);
    std::u16string out;
    constexpr size_t kLongest = 17;
    for (size_t i = 0; i < all.size();) {
        if (kip::isWhitespace(all[i])) { out += all[i++]; continue; }
        size_t end = i;
        while (end < all.size() && !kip::isWhitespace(all[end])) ++end;
        const size_t length = end - i;
        if (length <= kLongest) out.append(all, i, length);
        else {
            const size_t parts = (length + kLongest - 1) / kLongest, step = (length + parts - 1) / parts;
            for (size_t p = 0; p < length; p += step) { if (p) out += u' '; out.append(all, i + p, std::min(step, length - p)); }
        }
        i = end;
    }
    return kip::toUtf8(out);
}

std::string Client::guid() {
    char g[37];
    int at = 0;
    for (int i = 0; i < 16; ++i) {
        int b = (rand() >> 4) & 255;
        if (i == 6) b = (b & 0x0f) | 0x40;
        if (i == 8) b = (b & 0x3f) | 0x80;
        at += snprintf(g + at, sizeof g - (size_t)at, i == 4 || i == 6 || i == 8 || i == 10 ? "-%02x" : "%02x", b);
    }
    return g;
}

Client::Client(kip::Transport& link, DeviceInfo device) : link_(link), device_(std::move(device)) {
    // This game has its own marks in its datagrams.
    kip::wire::marks = {{0xc1, 0x7c, 0xdc, 0x01, 0x43, 0xcf, 0x93}, {0x6a, 0xe4, 0x41, 0x2e, 0xb9, 0x41, 0xc1}, {0x98, 0xab, 0x64, 0x59, 0x44, 0x4e, 0x2d},
                        {0x79, 0x22}, {0x8a, 0x33}, {0x31, 0x54}};
    link_.onConnectFailed = [this] { closed(Message::NoGame); };
    link_.onLost = [this] { closed(Message::Lost); };
    link_.onRefused = [this](int reason) {
        closed(reason == 1 ? Message::Started : reason == 2 ? Message::GameFull : reason == 3 ? Message::OnlyOne : Message::Lost);
    };
    link_.onTransfer = [this](kip::wire::Transfer&& t) { onTransfer(std::move(t)); };
}

// --- plumbing ---------------------------------------------------------------

void Client::send(const char* type, Json m) {
    log(std::string("> ") + type);
    m.set("TypeString", type);
    link_.sendJson(m.dump());
}

void Client::sendImage(int type, const std::string& guid, const Bytes& jpeg) {
    if (jpeg.empty()) { log("! no picture to send"); return; }
    if (jpeg.size() >= (size_t)kip::wire::kBigThreshold - 10) { log("! the picture is too large: " + std::to_string(jpeg.size()) + " B"); return; }
    have_.insert(guid);
    const int id = ++transfer_;
    send("ClientImageResourceContentTransferMessage", Json::object().set("TransferID", id).set("ImageGUID", guid).set("ImgType", type));
    log("> data " + std::to_string(id) + ", " + std::to_string(jpeg.size()) + " B");
    link_.send(id, jpeg);
}

void Client::effect(const std::string& guid, bool used) { send("TrophyPhotoFXInfoMessage", Json::object().set("ImageGUID", guid).set("usesFX", used)); }

void Client::go(Screen to, int out, int in, bool smallCamera) {
    screen_ = to;
    if (show) show(to, out, in, smallCamera);
}

void Client::look(bool smallCamera, int out) {
    if (camera) camera(false);
    if (screen_ == LookAtTv && !out) return;
    go(LookAtTv, out, 0, smallCamera);
}

void Client::start(Activity a) { p_.activity = a; p_.sent = false; }

void Client::reset() {
    Party old = std::move(p_);
    p_ = Party();
    p_.name = old.name;
    p_.card = old.card;
    p_.portrait = old.portrait;
    commands_.clear();
    skipProfile_ = profile_ = false;
    rather_.clear();
}

void Client::closed(Message m) {
    reset();
    needs_.clear();
    images_.clear();
    early_.clear();
    have_.clear();
    reported_ = true;
    log("closed, " + std::to_string((int)m));
    if (camera) camera(false);
    go(Initial);
    if (popup && m != Message::None) popup(m);
}

void Client::connect(uint32_t ip) {
    reset();
    p_.player = p_.slot = -1;
    link_.connect(ip, device_.uid, (uint8_t)(rand() % 126));
}

void Client::leave() {
    if (connected()) send("ClientDisconnectMessage");
    link_.disconnect(0.5f);
    closed(Message::None);
}

void Client::tick(double now) {
    now_ = now;
    link_.tick(now);
    for (;;) {
        auto it = std::find_if(commands_.begin(), commands_.end(), [&](const Command& c) { return c.due <= now; });
        if (it == commands_.end()) return;
        const Json m = std::move(it->msg);
        commands_.erase(it);
        if (p_.player < 1) { if (connected()) send("ClientDisconnectMessage"); link_.disconnect(0.5f); closed(Message::Lost); return; }
        run(m);
    }
}

// --- what the PS4 tells -----------------------------------------------------

void Client::onTransfer(kip::wire::Transfer&& t) {
    if (t.id == kip::wire::kJsonTransferId) {
        const Json m = Json::parse((const char*)t.data.data(), t.data.size());
        std::string type = m["TypeString"].asString();
        const size_t dot = type.find_last_of(".+");
        if (dot != std::string::npos) type.erase(0, dot + 1);
        std::string detail;
        for (const char* k : {"action", "time", "HoldingScreenType", "HoldingScreenText", "roundID", "RoundType", "jokersEnabled", "PlayerID", "CurrentPlayerID", "SlotID",
                              "UDPPortOffset", "InterfaceVersion", "TransferID", "Msg", "Scenario", "NumJokers", "CurNumJokers"})
            if (m[k].type() != Json::Null) detail += std::string(" ") + k + "=" + m[k].dump();
        log("< " + (type.empty() ? "unreadable, " + std::to_string(t.data.size()) + " B" : type) + detail);
        if (!type.empty()) onMessage(type, m);
        return;
    }
    log("< data " + std::to_string(t.id) + ", " + std::to_string(t.data.size()) + " B");
    if (images_.count(t.id)) { finishImage(t.id, t.data); return; }
    if (early_.size() >= 8) early_.erase(early_.begin());
    early_[t.id] = std::move(t.data);
}

void Client::finishImage(int id, const Bytes& data) {
    auto it = images_.find(id);
    const Json info = std::move(it->second);
    images_.erase(it);
    const bool thumb = info["ImageGUID"].asString().empty();
    const std::string guid = thumb ? info["ClientUID"].asString() : info["ImageGUID"].asString();
    if (!thumb) have_.insert(guid);
    if (image) image(guid, data);
    if (info["Acknowledge"].asBool())
        send("AcknowledgeContentTransferMessage", Json::object().set("TransferType", 4).set("TransferID", id).set("Successful", true));
    report();
}

void Client::requirements(const Json& m) {
    needs_.clear();
    needed_ = Json::array();
    for (auto& r : m["Requirements"].items()) {
        const std::string& g = r["GUID"].asString();
        const int need = r["Rqrmnt"].asInt();
        if (need == 2) {                                    // may be forgotten
            if (g == p_.portrait) continue;
            have_.erase(g);
            if (unload) unload(g);
            continue;
        }
        needs_[g] = need;
        needed_.push(Json::object().set("GUID", g).set("Rqrmnt", need));
        if (!have_.count(g)) send("RequestResourceMessage", Json::object().set("ResourceGUID", g));
    }
    reported_ = false;
    report();
}

void Client::report() {
    if (reported_) return;
    for (auto& n : needs_) if (!have_.count(n.first)) return;
    reported_ = true;
    send("AllResourcesReceivedMessage", Json::object().set("Requirements", needed_));
}

static bool given(const std::string& s) { return !s.empty() && s.compare(0, 3, "***") && s.compare(0, 3, "---"); }

void Client::onMessage(const std::string& type, const Json& m) {
    if (m["action"].type() == Json::Number && m["time"].type() == Json::Number) { commands_.push_back({now_ + std::max(0.f, m["time"].asFloat()), m}); return; }
    if (type == "InterfaceVersionMessage") {
        if (m["InterfaceVersion"].asString() == kVersion) return;
        send("ClientDisconnectMessage");
        link_.disconnect(0.5f);
        closed(Message::Version);
    } else if (type == "SessionStateMessage") send("ClientRequestPlayerIDMessage", Json::object().set("UID", device_.uid));
    else if (type == "AssignPlayerIDAndSlotMessage") {
        p_.player = m["PlayerID"].asInt(-1);
        p_.slot = m["SlotID"].asInt(-1);
        link_.setPortOffset(m["UDPPortOffset"].asInt());
        Player& me = p_.players[p_.player];
        me.id = p_.player;
        me.slot = p_.slot;
        me.name = p_.name;
        if (!p_.playing) { p_.playing = true; go(Joined); }
    } else if (type == "PlayerJoinedMessage") {
        const int id = m["CurrentPlayerID"].asInt(-1), old = m["OldPlayerID"].asInt(-1);
        Player p;
        if (old != id && p_.players.count(old)) { p = p_.players[old]; p_.players.erase(old); }
        if (p_.players.count(id)) p = p_.players[id];
        p.id = id;
        p.slot = m["SlotID"].asInt(-1);
        p_.players[id] = p;
    } else if (type == "PlayerLeftMessage") p_.players.erase(m["PlayerID"].asInt(-1));
    else if (type == "PlayerNameQuizStateMessage") {
        if (given(m["PlayerName"].asString())) { p_.players[m["PlayerID"].asInt(-1)].name = m["PlayerName"].asString(); names(); }
    } else if (type == "SyncJokersQuizStateMessage") p_.jokers = m["NumJokers"].asInt();
    else if (type == "AnswerTextQuizStateMessage") {
        const std::string& text = m["AnswerText"].asString();
        p_.players[m["PlayerID"].asInt(-1)].text = given(text) ? text : "";
        names();
    } else if (type == "WouldYouRatherAnswerTextQuizMessage") {
        const int id = m["AnswerId"].asInt();
        auto it = std::find_if(rather_.begin(), rather_.end(), [&](const Answer& a) { return a.id == id; });
        if (it == rather_.end()) it = rather_.insert(rather_.end(), Answer());
        it->id = id;
        it->written = true;
        it->text = m["AnswerText"].asString();
        names();
    } else if (type == "QuestionDataMessage") p_.round = round(m["RoundType"].asInt());
    else if (type == "DisconnectCommandMessage") {
        link_.disconnect();
        switch (m["Msg"].asInt()) {
            case 2: closed(Message::GameFull); break;
            case 5: closed(Message::Version); break;
            case 6: closed(Message::OnlyOne); break;
            case 7: closed(Message::Started); break;
            default: closed(Message::Lost);
        }
    } else if (type == "JoinLeaveMessage") { link_.disconnect(); closed(Message::JoinOrLeave); }
    else if (type == "PauseMessage") p_.paused = m["type"].asInt() == 0;
    else if (type == "ClientOnlineStateMessage") p_.online = m["IsOnline"].asBool();
    else if (type == "RejoiningClientOwnProfileMessage") {
        if (given(m["Name"].asString())) p_.name = p_.players[p_.player].name = m["Name"].asString();
        if (given(m["PortraitGUID"].asString())) {
            p_.portrait = m["PortraitGUID"].asString();
            if (!have_.count(p_.portrait)) send("RequestResourceMessage", Json::object().set("ResourceGUID", p_.portrait));
        }
        if (given(m["CardID"].asString())) p_.card = m["CardID"].asString();
        skipProfile_ = true;
        p_.created = true;
    } else if (type == "ClientReceiveChatLogMessage") {
        Chat c;
        c.player = m["PlayerId"].asInt();
        c.slot = m["SlotID"].asInt();
        c.text = m["Message"].asString();
        c.name = p_.players.count(c.player) ? p_.players[c.player].name : "";
        if (c.name.empty()) c.name = m["DisplayName"].asString();
        if (c.name.empty()) c.name = m["PSNID"].asString();
        c.picture = m["ClientUID"].asString();
        c.own = c.player == p_.player;
        if (p_.chat.size() >= 60) p_.chat.erase(p_.chat.begin());
        p_.chat.push_back(c);
        if (!c.own) ++p_.unread;
    } else if (type == "ImageResourceContentTransferMessage" || type == "PortraitThumbnailContentTransferMessage") {
        const int id = m["TransferID"].asInt();
        images_[id] = m;
        auto it = early_.find(id);
        if (it != early_.end()) { const Bytes data = std::move(it->second); early_.erase(it); finishImage(id, data); }
    } else if (type == "ResourceRequirementsMessage") requirements(m);
}

// What can be chosen: the pictures by their place, and the texts of the players or of the question.
void Client::names() {
    std::vector<Answer> all;
    for (auto& a : p_.answers) if (!a.written) all.push_back(a);
    if (p_.round == TheirPicture || p_.round == OwnPicture) {
        for (auto& a : all) for (auto& p : p_.players) {
            if (p.second.slot + 1 != a.id) continue;
            a.name = p.second.name;
            if (p.first == p_.player && !p_.portrait.empty()) a.guid = p_.portrait;
        }
    }
    if (p_.round == BlankYou) for (auto& p : p_.players) if (!p.second.text.empty()) { Answer a; a.id = p.first; a.written = true; a.text = p.second.text; a.name = p.second.name; all.push_back(a); }
    if (p_.round == WouldYouRather) for (auto& a : rather_) all.push_back(a);
    std::stable_sort(all.begin(), all.end(), [](const Answer& a, const Answer& b) { return a.id < b.id; });
    p_.answers = std::move(all);
}

// --- what the PS4 orders ----------------------------------------------------

void Client::run(const Json& m) {
    const int action = m["action"].asInt();
    switch (action) {
        case kIdle:
            if (camera) camera(false);
            p_.holding.clear();
            go(Holding, leaving(), 0, true);
            break;
        case kJokerScreen:
            if (!p_.jokersEnabled) break;
            p_.jokersBefore = m["PreNumJokers"].asInt(99);
            p_.jokers = m["CurNumJokers"].asInt(100);
            go(JokerEarned, leaving(), 0, true);
            break;
        case kAnswerQuestion: {
            p_.round = round(m["roundID"].asInt());
            p_.answers.clear();
            int id = 0;
            for (auto& g : m["ImageGUIDs"].items()) { Answer a; a.id = ++id; a.guid = g.asString(); p_.answers.push_back(a); }
            p_.question = given(m["questionBarText"].asString()) ? m["questionBarText"].asString() : "";
            p_.jokersEnabled = m["jokersEnabled"].asBool();
            p_.jokerUsed = p_.jokerSent = p_.answerSent = false;
            p_.chosen = -1;
            p_.activity = Activity::None;
            names();
            go(ChooseAnswer);
            break;
        }
        case kContinueButton:
            if (screen_ == Continue && !p_.startPrompt) break;
            p_.startPrompt = false;
            go(Continue, leaving(), 0, true);
            break;
        case kStartPrompt:
            if (screen_ == Continue && p_.startPrompt) break;
            p_.startPrompt = true;
            go(Continue, 0, 0, true);
            break;
        case kHoldingScreen: hold(m); break;
        case kDrawing:
            start(Activity::Drawing);
            p_.canvas = m["CanvasGUID"].asString();
            p_.instruction.clear();
            go(Drawing, 0, p_.round == TopDrawer ? DrawingLater : Usual);
            break;
        case kQuickDrawing:
            start(Activity::Drawing);
            go(Drawing, 0, QuickDrawing);
            break;
        case kTextEntry:
            for (auto& p : p_.players) p.second.text.clear();
            start(Activity::Text);
            p_.instruction = given(m["TitleText"].asString()) ? m["TitleText"].asString() : "";
            go(TextEntry, 0, TextInParty);
            break;
        case kScenario: p_.scenario = m["Scenario"].asInt(); break;
        case kTakeCanvas: case kQuickPhoto:
            start(Activity::Photo);
            p_.taking = action == kTakeCanvas ? CanvasImage : QuickDrawImage;
            p_.instruction = given(m["CommandText"].asString()) ? m["CommandText"].asString() : "";
            if (camera) camera(true);
            go(TakePhoto);
            break;
        case kMimicThis:
            start(Activity::Photo);
            p_.taking = MimicImage;
            p_.target = m["MimicPictureGUID"].asString();
            if (camera) camera(true);
            go(MimicPhoto);
            break;
        case kSendMimic: if (!p_.sent && p_.activity == Activity::Photo && finishMimic) finishMimic(); break;
        case kEndOfGame: {
            Party old = std::move(p_);
            p_ = Party();
            p_.player = old.player; p_.slot = old.slot; p_.name = old.name; p_.card = old.card; p_.portrait = old.portrait;
            p_.playing = true; p_.online = old.online; p_.paused = old.paused; p_.chat = std::move(old.chat); p_.unread = old.unread;
            p_.players = std::move(old.players);
            for (auto& p : p_.players) p.second.text.clear();
            rather_.clear();
            skipProfile_ = profile_ = false;
            if (camera) camera(false);
            if (clearPictures) clearPictures();
            go(Joined);
            break;
        }
        case kSendAnswer: if (!p_.answerSent && p_.chosen > 0) answer(); break;
        case kSendJoker:
            if (!p_.jokersEnabled || p_.jokerSent) break;
            p_.jokerSent = true;
            send("JokerConsumedResponseMessage", Json::object().set("Response", 2).set("jokerConsumed", p_.jokerUsed));
            break;
        case kSendText: if (!p_.sent && p_.activity == Activity::Text && finish) { p_.sent = true; finish(); } break;
        case kSendDrawing: case kSendQuickDrawing: if (!p_.sent && p_.activity == Activity::Drawing && finish) { p_.sent = true; finish(); } break;
        case kUgcSelection: send("UGCDeclinedMessage", Json::object().set("Response", 7)); break;
        case kCollection:
            for (auto& s : m["Messages"].items()) { const Json one = s.type() == Json::String ? Json::parse(s.asString()) : s; if (one["action"].asInt() != kCollection) run(one); }
            break;
        case kActivity: {
            const Json& s = m["ActivityMessage"];
            const Json one = s.type() == Json::String ? Json::parse(s.asString()) : s;
            if (one["action"].asInt() != kActivity) run(one);
            break;
        }
        case kPause: p_.paused = true; break;
        case kUnpause: p_.paused = false; break;
        case kEditProfile:
            if (p_.created && !skipProfile_) break;
            send("DeviceInfoMessage", Json::object().set("Response", 10).set("DeviceSize", device_.size).set("DeviceOS", device_.platform).set("DeviceModel", device_.model)
                .set("DeviceType", device_.type).set("DeviceUID", device_.uid).set("DeviceOperatingSystem", device_.os));
            if (skipProfile_) { skipProfile_ = false; p_.holding.clear(); if (camera) camera(false); go(Holding, 0, 0, true); break; }
            if (profile_ && (screen_ == CardEntry || screen_ == PortraitPhoto || screen_ == NameEntry || screen_ == ConfirmProfile)) break;
            profile_ = true;
            if (camera) camera(true);
            go(CardEntry);
            break;
        default: break;
    }
}

void Client::hold(const Json& m) {
    const int type = m["HoldingScreenType"].asInt(), out = leaving();
    std::string text = given(m["HoldingScreenText"].asString()) ? m["HoldingScreenText"].asString() : "";
    p_.artist = text;
    switch (type) {
        case 1:                                             // nothing
            if (!p_.sent && p_.activity == Activity::Drawing && finish) { p_.sent = true; finish(); }
            p_.activity = Activity::None;
            p_.holding.clear();
            if (camera) camera(false);
            go(Holding, out);
            break;
        case 2: p_.holding = text; go(OtherUgc, out); break;
        case 3: p_.holding = text; go(OtherPhoto, out); break;
        case 4: {
            const bool small = !(screen_ == Drawing && p_.round == CanvasOpinion);
            look(small, screen_ == TextEntry ? (int)TextSubmitted : out);
            break;
        }
        case 5:
            p_.remaining = m["NumberOfDrawingsRemaining"].asInt();
            if (p_.remaining > 0 && screen_ == QuickHolding) break;
            {
                p_.canvas = m["ImageGUID"].asString();
                p_.heading = m["Heading"].asString();
                p_.instruction = m["Description"].asString();
                const size_t at = p_.instruction.find("{0}");
                if (at != std::string::npos) p_.instruction.replace(at, 3, m["PlayerName"].asString());
            }
            if (screen_ != QuickHolding) go(QuickHolding, out);
            break;
        case 7: if (!p_.sent && p_.activity == Activity::Drawing && finish) { p_.sent = true; finish(); } [[fallthrough]];
        case 6: case 8:
            if (screen_ == TextEntry && type != 8 && !p_.sent) break;
            p_.holding = text;
            go(Holding, out);
            break;
        default: break;
    }
}

// --- what the player does ---------------------------------------------------

void Client::profileDone() {
    p_.created = true;
    p_.players[p_.player].name = p_.name;
    send("ClientPlayerProfileMessage", Json::object().set("isGuest", 0).set("playerName", p_.name).set("uppercasePlayerName", kip::toUpper(p_.name))
        .set("deviceCultureName", device_.culture).set("playerCardId", p_.card)
        .set("ugcInfo", Json::object().set("scenarioInt", 0).set("scenario", 0).set("challengeID", Json()).set("creationID", Json()).set("set", false)));
    sendImage(PortraitImage, p_.portrait, portrait_);
    effect(p_.portrait, portraitEffect_);
    if (camera) camera(false);
    p_.holding.clear();
    go(Holding, ProfileSent, 0, true);
}

void Client::portrait(const std::string& guid, const Bytes& jpeg, bool used) {
    p_.portrait = guid;
    portrait_ = jpeg;
    portraitEffect_ = used;
    have_.insert(guid);
    if (!p_.created || !connected()) return;
    sendImage(PortraitImage, guid, jpeg);
    effect(guid, used);
}

void Client::canvasTaken(const std::string& guid, bool used) {
    p_.canvas = guid;
    send("TopDrawerPhotoTakenResponseMessage", Json::object().set("Response", 11));
    effect(guid, used);
}

void Client::photo(int type, const std::string& guid, const Bytes& jpeg, bool used) {
    if (p_.sent) return;
    p_.sent = true;
    p_.activity = Activity::None;
    sendImage(type, guid, jpeg);
    effect(guid, used);
    if (type == CanvasImage) {
        send("UsePicPressedResponseMessage", Json::object().set("Response", 4));
        p_.holding.clear();
        if (camera) camera(false);
        go(Holding);
    } else look(type == MimicImage);
}

void Client::drawing(const std::string& guid, const Bytes& jpeg, int colours, bool flicked) {
    if (flicked) { if (p_.sent) return; p_.sent = true; p_.activity = Activity::None; }
    sendImage(DrawingImage, guid, jpeg);
    send("TrophyDrawingColouringInfoMessage", Json::object().set("ImageGUID", guid).set("ColoursUsed", colours).set("ColoursAvailable", (int)kColours));
    if (flicked) look(p_.round != CanvasOpinion);
}

void Client::words(const std::string& text, bool flicked) {
    if (flicked) { if (p_.sent) return; p_.sent = true; p_.activity = Activity::None; }
    const std::string t = broken(text);
    p_.players[p_.player].text = t;
    send("TextAnswerReponseMessage", Json::object().set("Response", 5).set("Text", t));
    if (flicked) look(true, TextConfirmed);
}

void Client::choose(int id) { if (!p_.answerSent) p_.chosen = id; }

void Client::answer() {
    if (p_.answerSent || p_.chosen < 1) return;
    p_.answerSent = true;
    send("AnswerIndexResponseMessage", Json::object().set("Response", 1).set("AnswerIndex", p_.chosen));
}

void Client::answered() {
    if (p_.jokersEnabled && p_.jokers > 0) return;          // stays, so that a joker can still be played
    p_.holding.clear();
    if (camera) camera(false);
    go(Holding, leaving(), 0, true);
}

void Client::joker(bool on) { if (p_.jokersEnabled && !p_.jokerSent && p_.jokers > 0) p_.jokerUsed = on; }

void Client::proceed() { send("ContinuePressedResponseMessage", Json::object().set("Response", 3)); look(true); }
void Client::startGame() { send("StartGameButtonPressedResponseMessage", Json::object().set("Response", 9)); look(true); }

void Client::chat(const std::string& text) {
    // Tenths of a microsecond; only the order matters.
    send("ClientSendChatLogMessage", Json::object().set("PlayerId", p_.player).set("Message", text).set("TickTimestamp", std::floor(now_ * 1e7)));
}

} // namespace thatsyou
