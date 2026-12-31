// The party game as the phone sees it: what the PS4 orders, what the player answers. Nothing here knows how it looks.
#pragma once
#include "../../../knowledge-is-power/port/core/json.hpp"
#include "../../../knowledge-is-power/port/core/transport.hpp"

#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace thatsyou {

using kip::Json;
using Bytes = kip::wire::Bytes;

enum Screen {
    NoScreen = 0, Initial = 1, Joined = 3, NameEntry = 4, ChooseAnswer = 6, Drawing = 7, TextEntry = 8, MimicPhoto = 10, TakePhoto = 12, CardEntry = 14,
    ConfirmProfile = 15, PortraitPhoto = 17, JokerEarned = 20, Holding = 30, OtherPhoto = 31, OtherUgc = 32, LookAtTv = 33, QuickHolding = 34,
    Continue = 40, Help = 41, ManualIp = 45, ChoosePs4 = 46,
};
// Ways to change the screen that are not the usual one.
enum Change {
    Usual = 0, NameFromPhoto = 20, NameToConfirm = 21, TextSubmitted = 40, TextConfirmed = 41, TextInParty = 42, ConfirmFromName = 80, ProfileSent = 81,
    CardToPortrait = 100, AnswerWithJoker = 120, AnswerWithoutJoker = 121, FirstIntro = 141, DrawingLater = 162, QuickDrawing = 167, FeedFromCard = 200,
    PolaroidFromCard = 201, PortraitToName = 202,
};
enum Round { TheirPicture = 0, TopDrawer = 1, PictureThis = 2, BlankYou = 3, CanvasOpinion = 4, OwnPicture = 6, MimicThis = 7, QuickDraw = 8, NoRound = 10, WouldYouRather = 11 };
enum ImageType { DrawingImage = 1, PortraitImage = 2, CanvasImage = 3, MimicImage = 4, QuickDrawImage = 5 };
enum class Message { None, GameFull, Version, OnlyOne, Started, Lost, NoGame, NoWifi, JoinOrLeave };
enum class Activity { None, Photo, Drawing, Text };

struct DeviceInfo { std::string uid, model, os, culture; int size = 1, platform = 2; std::string type = "Handheld"; };

struct Player { int id = 0, slot = -1; std::string name, text; };
struct Answer { int id = 0; bool written = false; std::string guid, text, name; };
struct Chat { int player = 0, slot = 0; std::string name, text, picture; bool own = false; };

struct Party {
    int player = -1, slot = -1, scenario = 0, round = NoRound, jokers = 0, jokersBefore = 0, remaining = 0;
    std::map<int, Player> players;
    std::string name, card, portrait;       // of this player; the picture by its GUID
    bool playing = false;                   // the PS4 has let this phone in
    bool created = false;                   // the profile was sent
    bool online = false, paused = false;
    // the question
    std::vector<Answer> answers;
    std::string question;
    int chosen = -1;
    bool jokersEnabled = false, jokerUsed = false, jokerSent = false, answerSent = false;
    // the drawing, the photo or the words that are being made
    Activity activity = Activity::None;
    bool sent = false;                      // it was
    int taking = CanvasImage;               // what the photo is for
    std::string canvas, target, heading, instruction, artist;
    // the picture while waiting
    std::string holding;                    // a text of the PS4
    bool startPrompt = false;               // Continue: to be held, starts the game
    std::vector<Chat> chat;
    int unread = 0;
};

class Client {
public:
    Client(kip::Transport& link, DeviceInfo device);

    std::function<void(Screen to, int out, int in, bool smallCamera)> show;
    std::function<void(Message)> popup;
    std::function<void(bool activity)> camera;                          // ready for the player's work: front camera, no effect. Otherwise for fun
    std::function<void()> finish;                                       // the time is over: what there is of the drawing or of the words is to be sent
    std::function<void()> finishMimic;                                  // the same with the photo
    std::function<void()> clearPictures;                                // of the game that has ended
    std::function<void(const std::string& guid, const Bytes& jpeg)> image;
    std::function<void(const std::string& guid)> unload;
    std::function<void(const std::string&)> note;

    void connect(uint32_t ip);
    void leave();
    void tick(double now);
    const Party& party() const { return p_; }
    Party& party() { return p_; }
    bool connecting() const { return link_.status() == kip::ConnectionStatus::Trying || (link_.status() == kip::ConnectionStatus::Connected && !p_.playing); }
    bool connected() const { return link_.status() == kip::ConnectionStatus::Connected; }
    bool good() const { return link_.good(); }
    Screen screen() const { return screen_; }
    void at(Screen s) { screen_ = s; }                                  // changed by the player

    // --- what the player does
    void profileDone();                                                 // name, card and portrait are in party()
    void portrait(const std::string& guid, const Bytes& jpeg, bool effect);     // the small camera's photo becomes the portrait
    void canvasTaken(const std::string& guid, bool effect);             // captured, not sent yet
    void photo(int type, const std::string& guid, const Bytes& jpeg, bool effect);      // flicked to the PS4
    void drawing(const std::string& guid, const Bytes& jpeg, int colours, bool flicked);
    void words(const std::string& text, bool flicked);
    void choose(int id);
    void answer();
    void answered();                                                    // the card has left the screen
    void joker(bool on);
    void proceed();
    void startGame();
    void chat(const std::string& text);

    static int round(int wire);
    static std::string broken(const std::string& text);                 // long words are cut so that they fit on a card
    static std::string guid();
    static constexpr int kColours = 0x7FFE;                             // one bit for each, the first is no colour

private:
    struct Command { double due; Json msg; };
    void send(const char* type, Json m = Json::object());
    void sendImage(int type, const std::string& guid, const Bytes& jpeg);
    void effect(const std::string& guid, bool used);
    void onTransfer(kip::wire::Transfer&& t);
    void onMessage(const std::string& type, const Json& m);
    void finishImage(int id, const Bytes& data);
    void requirements(const Json& m);
    void report();
    void run(const Json& m);
    void hold(const Json& m);
    void go(Screen to, int out = 0, int in = 0, bool smallCamera = false);
    void look(bool smallCamera, int out = 0);
    void start(Activity a);
    void names();
    void closed(Message m);
    void reset();
    void log(const std::string& s) const { if (note) note(s); }
    int leaving() const { return screen_ != ChooseAnswer ? 0 : p_.jokersEnabled ? AnswerWithJoker : AnswerWithoutJoker; }

    kip::Transport& link_;
    DeviceInfo device_;
    Party p_;
    Screen screen_ = Initial;
    double now_ = 0;
    std::vector<Command> commands_;
    std::map<int, Json> images_;
    std::map<int, Bytes> early_;
    std::map<std::string, int> needs_;
    std::set<std::string> have_;
    Json needed_;
    bool reported_ = true, skipProfile_ = false, profile_ = false;
    int transfer_ = 0;
    Bytes portrait_;
    bool portraitEffect_ = false;
    std::vector<Answer> rather_;                                        // of "Would you rather"
};

} // namespace thatsyou
