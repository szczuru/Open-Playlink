// The way to the PS4: looking for it in the network, the connection and what the phone says through it.
#pragma once
#include "nrbf.hpp"
#include "../../../../shared/core/program.hpp"
#include "../../../../shared/core/tcp.hpp"

#include <deque>
#include <functional>

namespace uno {

constexpr int kPort = 4777;                                 // for both ways

struct Ps4 { std::string name, wifi; uint32_t ip = 0; };

// Asks the network for consoles with the game, for two seconds at a time.
class Finder {
public:
    explicit Finder(playlink::IUdp& udp) : udp_(udp) {}
    void begin(double now);
    void tick(double now);
    void stop();
    bool searching() const { return on_; }
    std::vector<Ps4> found;
    uint32_t ip = 0, mask = 0, known = 0;                   // the own address; that of a PS4 by the player, which is asked too
    bool sweep = false;                                     // a phone may not speak to everyone at once: ask them one by one
private:
    bool ask(uint32_t to);
    playlink::IUdp& udp_;
    bool on_ = false;
    double since_ = 0, again_ = 0;
    uint32_t next_ = 0;
};

enum Message {                                              // what of it the port knows; the numbers are those of the game
    Press = 0, PickCard = 1, ShowPlayerCard = 2, ThemeData = 3, PickThemeCard = 4, SetupData = 5, PickRule = 6, OptionData = 7, PickOption = 8, Alive = 9, LoadingEnd = 10, SavedLanguage = 11,
    BackToMenu = 12, BackToTitle = 13, SelfId = 14, SelfJoinsLobby = 15, OtherJoinsLobby = 16, LeavesLobby = 17, LeavesOnline = 18, InLobby = 19, LobbyOperation = 20, Pausing = 21, Medals = 22,
    Answer = 23, QuitMatch = 24, Tips = 25, ThemeShown = 26, TooMany = 27, ClosePause = 28, Popup = 29, PopupAnswer = 31, PreValidate = 32, HostId = 33, Validated = 34, MyName = 35, MyAvatar = 36,
    ActiveChange = 37, PlayerAbout = 38, HostTexture = 39, PlayerCard = 40, Login = 41, LoggedIn = 42, WaitMask = 43, OnlineForSetup = 44, OnlineForValidate = 45, CreditsEnd = 46, News = 47,
    NewsOpen = 48, Leaderboard = 49, LeaderboardOpen = 50, CreditsOpen = 51, Credits = 52, StorePaid = 53, DlcInfo = 54, DlcPick = 55, QuitTitle = 57, MyReady = 58, Ready = 59, Hotspot = 60,
    Online = 61, RemoteTexture = 62, InMatch = 63, PlayTogether = 64, EnterTitle = 65, LoadedGame = 66, EnterGame = 67, MyWild = 68, MyCard = 69, MyChallenge = 70, MyKeep = 71, MyDraw = 72,
    MyTransition = 73, MySeven = 74, MyOptions = 75, MyOption = 76, DropInLoaded = 77, MyEscape = 78,
    HostTutorial = 79, TutorialEnd = 80, GameEntered = 81, Reorder = 82, CurrentTurn = 83, PlayerTurn = 84, StartMatch = 85, EndMatch = 86, NextOperation = 87, PunishDraw = 88, DealCard = 89,
    DeckCard = 90, Transition = 91, DrawCard = 92, ChooseWild = 93, SwapHands = 94, ChooseSeven = 95, PlayCard = 96, WildResult = 97, Challenge = 98, PlayResult = 99, PartnerCards = 100,
    GameOption = 101, GameOptionDone = 102, KeepResult = 103, StartRound = 104, EndRound = 105, AcceptDropIn = 106, RestoreDropIn = 107, CompleteDropIn = 108, RefreshPlayers = 109,
    JoinOnline = 110, UpdateOnline = 111, AcceptInvitation = 112, InvitationOk = 113, InvitationBad = 114, OnlineCountdown = 115, OnlineCountdownStop = 116, Constraint = 117, CallStatus = 118,
    Session = 119, UnlockOnline = 120, StartOnline = 121, TutorialCards = 122, ThemeCardResult = 123, ThemeCardEffect = 124, Escape = 125, EnableLeave = 126, SevenResult = 127, DeckStatus = 128,
    Kick = 129, LoadingMask = 130
};

// Buttons of a pad, which the game on the PS4 thinks that the phone has.
enum class Pad { A, B, Y, X, RightShoulder, LeftShoulder, RightStick, LeftStick, Back, Start, None };
enum class Axis { LeftStick, RightStick, Dpad, None };

// A message to the console that waits for an answer with its number.
Data press(const char* type, double number, Pad button = Pad::None, Axis axis = Axis::None, float x = 0, float y = 0);

class Link {
public:
    enum State { Off, Connecting, On };
    explicit Link(playlink::ITcp& tcp) : tcp_(tcp) {}

    std::function<void(const std::string&)> log;
    std::function<void(int id, const Data& body)> heard;
    std::function<void()> opened;                           // the first thing to say is said there

    void connect(const Ps4& to);
    void close(const std::string& why);
    void tick(double now);
    void send(int id, const Data& body = {});
    State state() const { return state_; }
    bool failed() const { return failed_; }                 // the last connection was never made
    const Ps4& to() const { return to_; }
    double now() const { return now_; }
    int self = -1;                                          // the number that the console gave

private:
    playlink::ITcp& tcp_;
    State state_ = Off;
    Ps4 to_;
    bool failed_ = false;
    double now_ = 0, since_ = 0, beat_ = 0, heard_ = 0;
    uint32_t number_ = 0;
    std::string out_;
    std::vector<uint8_t> in_;
};

} // namespace uno
