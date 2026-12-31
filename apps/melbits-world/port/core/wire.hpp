// The messages of Melbits World and the search for its PS4 (docs/PROTOCOL.md).
#pragma once
#include "../../../../shared/net/hlapi.hpp"
#include "../../../../shared/net/unet.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace melbits {

using playlink::Bytes;
using playlink::Reader;
using playlink::Unet;
using playlink::Unframer;
using playlink::Writer;

enum Message {
    MasterAccepted = 48, DeviceInfo, ShowMelbitsMenu, ShowWaitingScreen, StartGame, WheelSpun, SpringManipulated, AccelGyroChanged, TapChanged, LevelStatus, PlayerReady,
    MiscEvt, ShowPlayerIndicators, PlayerIndex, ShowAcceptMaster, PlayerDisconnected, ServerLocation, DeadFeedback, NotAllowed, AllAtOnce, VirusAccelStart, VirusTapStart1,
    VirusTapStart2, FinishVirus, PassVirus, VirusSoundAll, VirusCleanStart, VirusVoxelStart, OptionSelected, PlayerProfile, MelbitSelected, ShowMelbitSelector, MelbitSelectNext,
    MelbitSkin, VirusAccelAdd, VirusTapAdd1, VirusTapAdd2, VirusCleanAdd, VirusVoxelAdd, ShowContinuePlaying, TogglePause, ShowPauseScreen, ContinuePlaying, RestartLevel,
    ExitLevel, ChangeVolume, ShowVolume, Back, IntroInput, IntroState, GyroTurned, GyroSpeed, ShowWaitingScreenInfo, LevelSelected, Welcome = 32000
};

constexpr int kPort = 1984, kSearchPort = 2154;
constexpr size_t kMost = 924;                               // of one message; longer ones go in pieces
inline Unet::Settings network() {
    Unet::Settings s{0x2537100b, 0.5, kPort, 2, 3.2, 10, 1024, 0.02, false};
    s.sequenced = true;
    s.fragment = 512;
    return s;
}

// What a Melbit is made of; the numbers are those of the files (models.json).
struct Dna {
    std::vector<uint32_t> prefabs, movements;
    uint32_t body = 0, arms = 0, face = 0, palette = 0, sheet = 0, ears = 0, sounds = 0;
    std::vector<uint32_t> props;
    bool operator==(const Dna& o) const {
        return prefabs == o.prefabs && movements == o.movements && body == o.body && arms == o.arms && face == o.face && palette == o.palette && sheet == o.sheet && ears == o.ears && sounds == o.sounds && props == o.props;
    }
};
bool readDna(Reader& r, Dna& d);
void writeDna(Writer& w, const Dna& d);
bool readList(Reader& r, std::vector<uint32_t>& v);
void writeList(Writer& w, const std::vector<uint32_t>& v);

// What the PS4 says about itself: in its answer to a search, as its first message and in its QR code.
struct Place {
    enum State { Good, Damaged, Newer } state = Damaged;
    int version = 0, protocol = 0, flags = 1;               // 1 an address, 2 its own network
    std::string network, password;
    uint32_t ip = 0;                                        // host order
    int bits = 0;
};
Place readPlace(const uint8_t* p, size_t n);
Bytes writePlace(const Place& p);                           // for tests
Bytes question();                                           // to all devices of the network
bool answer(const uint8_t* p, size_t n, Place& out);

} // namespace melbits
