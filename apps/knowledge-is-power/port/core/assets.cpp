#include "assets.hpp"
#include "json.hpp"

namespace kip {

// Own wording, used for port-specific texts and when the user has not prepared assets yet.
struct Fallback { const char *id, *en, *pl; };
static const Fallback kFallback[] = {
    {"Port_NoAssets", "No game assets found. Prepare them from your own APK with the byo-apk tool and copy them to the console.",
     "Brak zasobów gry. Przygotuj je z własnego APK narzędziem byo-apk i skopiuj na konsolę."},
    {"Port_WrongAssets", "The prepared assets have an unknown format. Run the byo-apk tool again.",
     "Zasoby mają nieznany format. Uruchom ponownie narzędzie byo-apk."},
    {"Port_Connecting", "Connecting…", "Łączenie…"},
    {"Port_Cancel", "Cancel", "Anuluj"},
    {"Port_Language", "Choose a language", "Wybierz język"},
    {"Port_NoPhoto", "Use the character instead", "Użyj postaci zamiast zdjęcia"},
    {"AvatarSelectTakeASelfieInstruction", "Take a selfie", "Zrób selfie"},
    {"Port_Exit", "Close the app", "Zamknij aplikację"},
    {"Port_BadLink", "Weak connection", "Słabe połączenie"},
    {"Port_Rest", "Rest mode", "Tryb spoczynku"},
    {"Port_InvalidIp", "This is not a valid IP address.", "To nie jest poprawny adres IP."},
    {"GameSearchMessage", "Looking for a game on your network", "Szukam gry w sieci"},
    {"ChoosePS4GameListHeader", "Choose your PS4", "Wybierz PS4"},
    {"EnterIpButtonLabel", "Enter IP address", "Wpisz adres IP"},
    {"EnterIpInstruction", "IP address of your PS4", "Adres IP Twojej PS4"},
    {"JoinedGameMessage", "You are in the game", "Jesteś w grze"},
    {"EnterNameTitle", "Your name", "Twoje imię"},
    {"AvatarSelectChooseCharacterInstruction", "Choose a character", "Wybierz postać"},
    {"AvatarSelectReservedLabel", "Taken", "Zajęta"},
    {"AvatarSelectCharacterAlreadyTakenInstruction", "Someone else has this character", "Ktoś już ma tę postać"},
    {"ConfirmProfileTitle", "Is this right?", "Wszystko się zgadza?"},
    {"PopupConfirmButtonLabel", "Confirm", "Potwierdź"},
    {"PopupLeaveButtonLabel", "Leave", "Wyjdź"},
    {"CogMenuLeaveGameButtonLabel", "Leave the game", "Opuść grę"},
    {"LeavePartyGamePopupMessage", "Leave the game?", "Opuścić grę?"},
    {"LookAtTvInstruction", "Look at the TV", "Spójrz na telewizor"},
    {"GetReadyInstruction", "Get ready", "Przygotuj się"},
    {"WaitForOtherPlayersInstruction", "Waiting for the other players", "Czekamy na pozostałych graczy"},
    {"WaitForGameStartInstruction", "The game is about to start", "Gra zaraz się zacznie"},
    {"WaitForNextQuestionInstruction", "Wait for the next question", "Poczekaj na następne pytanie"},
    {"CategorySelectInstructionLabel", "Choose a category", "Wybierz kategorię"},
    {"PowerPlaySelectAbilityInstructionLabel", "Choose a power", "Wybierz moc"},
    {"PowerPlaySelectTargetInstructionLabel", "Choose a target", "Wybierz cel"},
    {"PowerPlaySelectNewLabel", "New", "Nowa"},
    {"PowerPlaySelectAwayLabel", "Away", "Nieobecny"},
    {"PartyReadyToStartMessage", "Is everyone ready?", "Wszyscy gotowi?"},
    {"PartyContinueStartButtonLabel", "Hold to start", "Przytrzymaj, aby zacząć"},
    {"PartyContinueButtonLabel", "Continue", "Dalej"},
    {"OverruleButtonLabel", "Change it", "Zmień"},
    {"OverruleAttemptingLabel", "Trying…", "Próba…"},
    {"OverruleAcceptedLabel", "Changed", "Zmieniono"},
    {"OverruleRejectedLabel", "Too late", "Za późno"},
    {"PausedTitle", "Paused", "Pauza"},
    {"PausedMessage", "The game is paused", "Gra jest wstrzymana"},
    {"PartyGameFactOpenInstruction", "Tap to close", "Dotknij, aby zamknąć"},
    {"FinaleWrongAnswerHint", "Wrong. Try again", "Źle. Próbuj dalej"},
    {"BombHintMessage", "Avoid the bombs", "Unikaj bomb"},
    {"PowerPlayName_Bet", "Bet", "Zakład"}, {"PowerPlayName_Bomb", "Bombs", "Bomby"}, {"PowerPlayName_Freeze", "Ice", "Lód"},
    {"PowerPlayName_Conceal", "Letter eaters", "Zjadacze liter"}, {"PowerPlayName_Paint", "Slime", "Szlam"},
    {"PowerPlayName_Flashpoints", "Double points", "Podwójne punkty"}, {"PowerPlayName_PaintFreeze", "Slime and ice", "Szlam i lód"},
    {"PowerPlayName_FreezeBomb", "Ice and bombs", "Lód i bomby"}, {"PowerPlayName_PaintConceal", "Slime and letter eaters", "Szlam i zjadacze liter"},
    {"OverruleInstructionLabel", "Chosen category", "Wybrana kategoria"},
    {"OverruleOnceInstructionLabel", "Works once per game", "Działa raz na grę"},
    {"LinkingAndSortingCounterLabel", "Left: {0}", "Zostało: {0}"},
    {"DisconnectedPopup_Heading", "Disconnected", "Rozłączono"},
    {"DisconnectedPopup_Explanation", "The connection to the game was lost.", "Utracono połączenie z grą."},
    {"DisconnectedPopup_Close", "Close", "Zamknij"},
    {"ConnectionFailedPopupMessage", "Could not connect.", "Nie udało się połączyć."},
    {"GameFullPopupMessage", "The game is full.", "Gra jest pełna."},
    {"VersionDisparityPopupMessage", "The game on the PS4 has a different version.", "Gra na PS4 ma inną wersję."},
    {"GameStartedPopupMessage", "The game has already started.", "Gra już się rozpoczęła."},
    {"OnlyOnePlayerOnlineMessage", "Only one player can join this game.", "Do tej gry może dołączyć tylko jeden gracz."},
    {"HotspotEstablishedConnectionFailMessage", "Join the network created by the PS4 and try again.", "Połącz się z siecią utworzoną przez PS4 i spróbuj ponownie."},
};

static bool safeInt(const Json& j, int& out, int max) { out = j.asInt(-1); return out >= 0 && out <= max; }

void Assets::load(const std::string& language) {
    texts_.clear();
    sprites_.clear();
    atlases_.clear();
    facts_.clear();
    wire::Bytes data;
    present_ = wrongFormat_ = false;
    std::string base = language.substr(0, language.find('-'));
    language_ = base == "ar" ? "en" : base;     // right-to-left shaping is not implemented
    languages_ = {"en", "pl"};      // the port's own wording
    if (!files_.read("manifest.json", data)) return;
    Json manifest = Json::parse((const char*)data.data(), data.size());
    if (manifest["format"].asInt() != 1) { wrongFormat_ = true; return; }
    languages_.clear();
    for (auto& f : manifest["files"].items()) {
        std::string p = f["path"].asString();
        if (p.size() > 8 && p.compare(0, 4, "str/") == 0 && p.compare(p.size() - 4, 4, ".tsv") == 0 && p != "str/ar.tsv")
            languages_.push_back(p.substr(4, p.size() - 8));
    }
    present_ = true;
    loadTexts("en");
    if (language_ != "en") loadTexts(language_);
    if (language != base && base != "ar" && loadTexts(language)) language_ = language;

    if (files_.read("atlas.json", data)) {
        Json j = Json::parse((const char*)data.data(), data.size());
        for (auto& atlas : j.members()) {
            for (auto& s : atlas.second.members()) {
                const Json& v = s.second;
                Sprite p{};
                p.atlas = (int)atlases_.size();
                bool ok = safeInt(v["x"], p.x, 8192) && safeInt(v["y"], p.y, 8192) && safeInt(v["w"], p.w, 8192) && safeInt(v["h"], p.h, 8192)
                    && safeInt(v["bl"], p.bl, p.w) && safeInt(v["br"], p.br, p.w) && safeInt(v["bt"], p.bt, p.h) && safeInt(v["bb"], p.bb, p.h)
                    && safeInt(v["pl"], p.pl, 8192) && safeInt(v["pr"], p.pr, 8192) && safeInt(v["pt"], p.pt, 8192) && safeInt(v["pb"], p.pb, 8192);
                if (!ok || p.w <= 0 || p.h <= 0) continue;
                p.tw = p.w; p.th = p.h; p.tl = p.bl; p.tr = p.br; p.tt = p.bt; p.tb = p.bb;
                if (const auto& t = v["t"].items(); t.size() == 8)
                    if (!safeInt(t[0], p.x, 8192) || !safeInt(t[1], p.y, 8192) || !safeInt(t[2], p.tw, 8192) || !safeInt(t[3], p.th, 8192) || p.tw <= 0 || p.th <= 0
                        || !safeInt(t[4], p.tl, p.tw) || !safeInt(t[5], p.tr, p.tw) || !safeInt(t[6], p.tt, p.th) || !safeInt(t[7], p.tb, p.th)) continue;
                p.kx = (float)p.tw / p.w; p.ky = (float)p.th / p.h;
                sprites_[s.first] = p;
            }
            atlases_.push_back("atlas/" + atlas.first + ".png");
        }
    }
    if (files_.read("facts.txt", data)) {
        std::string line;
        for (uint8_t c : data) {
            if (c == '\n') { facts_.push_back(line); line.clear(); }
            else if (c != '\r') line += (char)c;
        }
        if (!line.empty()) facts_.push_back(line);
    }
}

bool Assets::loadTexts(const std::string& language) {
    if (language.find_first_not_of("abcdefghijklmnopqrstuvwxyz-") != std::string::npos) return false;
    wire::Bytes data;
    if (!files_.read("str/" + language + ".tsv", data)) return false;
    std::string s(data.begin(), data.end());
    for (size_t p = 0; p < s.size();) {
        size_t e = s.find('\n', p), tab = s.find('\t', p);
        if (e == std::string::npos) e = s.size();
        if (tab < e) {
            std::string value = s.substr(tab + 1, e - tab - 1);
            if (!value.empty() && value.back() == '\r') value.pop_back();
            for (size_t n; (n = value.find("{n}")) != std::string::npos;) value.replace(n, 3, "\n");
            texts_[s.substr(p, tab - p)] = value;
        }
        p = e + 1;
    }
    return true;
}

std::string Assets::text(const std::string& id) const {
    auto it = texts_.find(id);
    if (it != texts_.end()) return it->second;
    for (auto& f : kFallback) if (id == f.id) return language_ == "pl" ? f.pl : f.en;
    if (id.compare(0, 21, "PowerPlayDescription_") == 0) return "";
    return id.size() > 5 && id.find("Label") != std::string::npos ? "OK" : id;
}

std::string Assets::text(const std::string& id, const std::string& arg) const {
    std::string s = text(id);
    size_t p = s.find("{0}");
    if (p != std::string::npos) s.replace(p, 3, arg);
    return s;
}

std::vector<std::string> Assets::frames(const std::string& prefix) const {
    std::vector<std::string> out;
    for (auto it = sprites_.lower_bound(prefix); it != sprites_.end() && it->first.compare(0, prefix.size(), prefix) == 0; ++it) out.push_back(it->first);
    return out;
}

const Sprite* Assets::sprite(const std::string& name) const {
    auto it = sprites_.find(name);
    return it == sprites_.end() ? nullptr : &it->second;
}

} // namespace kip
