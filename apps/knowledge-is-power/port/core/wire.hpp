// Datagram formats of the PS4 <-> companion link. All integers are little-endian int32.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace kip::wire {

using Bytes = std::vector<uint8_t>;

constexpr int kServerPort = 9066;       // we send to kServerPort + offset
constexpr int kClientPort = 9060;       // we listen on kClientPort + offset
constexpr int kDiscoveryPort = 987;
constexpr int kMaxDatagram = 1024;
constexpr int kPartHeader = 22;
constexpr int kMaxPayload = kMaxDatagram - kPartHeader;
constexpr int kMaxParts = 256;          // the acknowledgement mask has 4 x 64 bits
constexpr int kBigThreshold = 0x1fff6;  // transfers at least this large are split
constexpr int kBigSplit = 0xfff6;
constexpr int kMaxTransfer = 0x40000;
constexpr int kJsonTransferId = -7503;
constexpr int kHeartbeatId = -1;

// The marks that begin the datagrams. Each game of this family has its own; those of Knowledge is Power are the default.
struct Marks { uint8_t join[7], joinOk[7], joinRefused[7], part[2], ack[2], envelope[2]; };
extern Marks marks;                     // to be changed only before the first connection

enum class Refusal { NotAllowed = 1, NoFreeSlots = 2, OnlyOneAllowed = 3, HotSpotEstablished = 4 };

struct Part { int transferId, numParts, index, size, offset; const uint8_t* data; };
struct Ack {
    int transferId = 0;
    uint64_t missing[4] = {};   // set bit = part not received yet
    bool complete() const { return !(missing[0] | missing[1] | missing[2] | missing[3]); }
    bool isMissing(int part) const { return missing[part >> 6] >> (part & 63) & 1; }
};
struct Transfer { int id; Bytes data; };

Bytes makeJoin(uint8_t userData, const std::string& deviceUid);
bool parseJoinResponse(const uint8_t* p, int n, uint8_t& userData);
bool parseJoinRefusal(const uint8_t* p, int n, int& reason);

Bytes makePart(int transferId, int numParts, int index, int offset, const uint8_t* data, int size);
bool parsePart(const uint8_t* p, int n, Part& out);

Bytes makeAck(const Ack& ack);
bool parseAck(const uint8_t* p, int n, Ack& out);

Bytes makeEnvelope(const Transfer& t);
Bytes makeBatch(int id, const std::vector<const Transfer*>& ts);     // an envelope with several transfers inside
// Opens an envelope, single or with a batch inside. False when malformed.
bool parseTransfers(const Bytes& b, std::vector<Transfer>& out);

struct BigHeader { int size, transferId; };
bool parseBigHeader(const Bytes& b, BigHeader& out, Bytes& rest);

} // namespace kip::wire
