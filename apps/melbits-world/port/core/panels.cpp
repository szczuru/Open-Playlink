#include "panels.hpp"

namespace melbits {

Panels::Panels(World& w) : world_(w) {
    Kit& k = w.kit;
    const auto tell = [this](const char* name, int message) { world_.kit.handle(name, [this, message](const Json&, Node&, Node&) { world_.link.send(message); }); };
    tell("ClientPauseScreen.TogglePause", TogglePause);
    tell("ClientPauseScreen.ShowVolume", ShowVolume);
    tell("ClientPauseScreen.Back", Back);
    tell("ClientContinuePlaying.ContinueDown", ContinuePlaying);
    tell("ClientAcceptMaster.OkClicked", MasterAccepted);
    k.handle("ClientPauseScreen.RestartClicked", [this](const Json&, Node&, Node&) { confirm(0); });
    k.handle("ClientPauseScreen.ExitClicked", [this](const Json&, Node&, Node&) { confirm(1); });
    k.handle("ConfirmationButtons.OkClicked", [this](const Json&, Node&, Node&) { world_.link.send(confirm_ ? ExitLevel : RestartLevel); });
    k.handle("ConfirmationButtons.CancelClicked", [this](const Json&, Node&, Node&) { world_.kit.show(329, false); world_.kit.show(320, true); });
    const auto volume = [this](const char* name, int kind) { world_.kit.handle(name, [this, kind](const Json& a, Node&, Node&) { world_.link.send(ChangeVolume, Writer().i32(kind).packed((uint32_t)a.asInt()).data); }); };
    volume("ClientSoundScreen.ChangeMusic", 0);
    volume("ClientSoundScreen.ChangeSFX", 1);
    k.handle("ClientFaceScreenController.OnPlayAgainClick", [this](const Json&, Node&, Node&) {
        world_.link.send(PlayerReady);
        world_.kit.only({869, 878, 883}, 869);
    });
}

void Panels::pause(const Json& s) {
    Kit& k = world_.kit;
    k.show(329, false);
    k.show(320, s["pause"].isObject() || s["pause"].asInt() || !s["pause"].asString().empty() || !s["pause"].items().empty());
    const Json& sound = s["sound"];
    k.show(339, sound.isObject());
    const auto say = [](const Json& v) { return v.asString().empty() ? std::to_string(v.asInt()) : v.asString(); };
    if (sound.isObject()) { k[344].say(say(sound["music"])); k[351].say(say(sound["sfx"])); }
}

void Panels::confirm(int which) {
    Kit& k = world_.kit;
    confirm_ = which;
    k.show(320, false);
    k.show(329, true);
    k.show(335, which == 0);
    k.show(337, which == 1);
}

void Panels::waiting(bool tv, const std::string& id, const std::string& info) {
    Kit& k = world_.kit;
    k.show(909, tv);
    k.show(900, !tv);
    k.show(901, false);
    std::string text = k.say(id.empty() ? "IDS_APP_WAITING_TEXT" : id);
    if (id == "IDS_APP_WAITING_TEXT_MASTER") text = k.say(id, "app_master", info.empty() ? k.say("IDS_MASTER") : info);
    k[908].say(text);
    wait_ = id.empty() && !tv ? 10 : 0;
}

void Panels::waitingForPause() { waiting(false, "", ""); world_.kit.show(901, true); }

void Panels::left(int players, bool ready) {
    Kit& k = world_.kit;
    k.show(930, !ready && players > 1);
    k.show(936, !ready && players < 2);
    k.show(934, ready);
}

void Panels::status(int status, bool finished, bool melbit) {
    Kit& k = world_.kit;
    status_ = status;
    k.only({869, 878, 883}, status == 2 ? 878 : status == 1 && !melbit ? 883 : 869);
    k[894].say(k.say(finished ? "IDS_APP_GOTOMENU" : "IDS_APP_NEXTLEVEL"));
    k.vibrate(100);
}

void Panels::tick(float dt) {
    Kit& k = world_.kit;
    if (k.on(Waiting) && wait_ > 0 && (wait_ -= dt) <= 0) k[908].say(k.say("IDS_APP_GAME_WAITING_INPUT"));
    // The Melbits of the winners dance under a finger.
    if (k.on(Face) && status_ == 1 && (!k.fingers.empty() || hold) && (send_ -= dt) <= 0) {
        send_ = 0.033f;
        Writer w;
        w.packed((uint32_t)world_.index).packed(++count_).real((float)k.now);
        const Turn a = attitude(world_.motion);
        for (float v : {a.x, a.y, a.z, a.w}) w.real(v);
        for (float v : world_.motion.acceleration) w.real(v);
        w.real(0).u8(world_.kit.device.moves()).u8(1);
        world_.link.input(AccelGyroChanged, w.data);
    }
}

} // namespace melbits
