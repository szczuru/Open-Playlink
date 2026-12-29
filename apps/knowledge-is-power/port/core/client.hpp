// The companion session: turns server messages and player input into state and replies.
#pragma once
#include "game.hpp"
#include "json.hpp"
#include "transport.hpp"

#include <deque>
#include <functional>
#include <set>

namespace kip {

struct DeviceInfo { std::string uid, model, type, os, culture; int size = 2, platform = 1; };

class Client {
public:
    static constexpr const char* kInterfaceVersion = "KIP_2016-11-14-1222";

    Client(Transport& link, DeviceInfo device);

    const GameState& state() const { return s_; }
    Transport& link() { return link_; }
    std::function<void(const char*)> sound = [](const char*) {};
    std::function<void(const std::string& guid, const wire::Bytes& data)> onImage;
    // Draws the player's portrait as a JPEG. The console waits until every player has one.
    std::function<wire::Bytes()> portrait;
    bool camera = false;        // the player takes a photo after choosing a character
    void setCulture(const std::string& language) { device_.culture = language; }     // before connect()
    int factCount = 0;          // number of facts in the user's asset set

    // Call at least once per frame; `now` is a monotonic time in seconds.
    void tick(double now);

    // Connection
    void connect(uint32_t ip);
    void leave();
    void dismissPopup();

    // Profile
    void submitName(const std::string& name);
    void selectAvatar(const std::string& id);
    void lockAvatar();
    void photoDone();           // with a photo or without
    void profileBack();
    void confirmProfile();

    // Prompts
    void pressContinue();
    void holdStart(bool held);
    void toggleFact();

    // Activities
    bool inputBlocked() const;
    void beginAnswer(int i);
    void cancelAnswer();
    void chooseAnswer(int i);
    void tapIce(int i);
    // Wipes every splat under the stroke; canvas coordinates. False when no gloop was in reach.
    bool wipePaint(float x0, float y0, float x1, float y1);
    bool onPaint(float x, float y, bool smallOnly) const;       // is there gloop to wipe at this position?
    void touchBomb(int i);
    void moveGuess(float share);
    void confirmGuess();
    void beginSort();
    void cancelSort();
    void dropSort(bool left);
    void beginLink(int i);
    void cancelLink();
    void finishLink(int i);
    void chooseCategory(int i);
    void chooseAbility(int i);
    void clearAbility();
    void toggleTarget(int slot);
    void confirmAbility();
    void pressOverrule();

    static const std::vector<std::string>& avatars();

private:
    struct Command { double due; Json msg; };

    void onTransfer(wire::Transfer&& t);
    void onMessage(const std::string& type, const Json& m);
    void runCommand(const Json& m);
    void send(const char* type, Json m, bool gameNamespace = true);
    void go(Screen s);
    void idle();                // holding stage and the "look at the TV" screen
    bool begin(ActivityType t, const Json& m, Screen screen, float limit);
    bool in(ActivityType t) const { return s_.stage == PlayingStage::InActivity && s_.activity == t; }
    void popup(int disconnectMessage);
    void drop(int disconnectMessage);
    void resetGame();
    void requireResources(const Json& m);
    void reportResources();
    void sendPortrait();

    void beginTrivia(const Json& m);
    void beginPowerPlays(const Json& m);
    void showLinkAnswers();
    void sendTrivia();
    void sendSorting();
    void sendLinking();
    void sendGuess();
    void sendCategory();
    void sendAbility();
    void fillTargets();

    Transport& link_;
    DeviceInfo device_;
    GameState s_;
    double now_ = 0;
    bool haveNow_ = false;
    std::deque<Command> commands_;
    int avatarRequest_ = 0, trackedRequest_ = -1;
    double submitAt_ = 0, continueArrived_ = -100, wipeSoundAt_ = 0;
    std::map<std::string, int> requirements_;
    std::set<std::string> received_;
    std::map<int, Json> images_;        // announced image transfers by transfer id
    std::map<int, wire::Bytes> early_;  // image data that came before its announcement
    void finishImage(int transferId, const wire::Bytes& data);
    void log(const std::string& s) { if (link_.log) link_.log(s); }
    bool resourcesReported_ = true;
    int imageTransfer_ = 0;
};

} // namespace kip
