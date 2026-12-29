#include "wire.hpp"

#include <cstring>

namespace kip::wire {

static const uint8_t kJoin[7] = {0x0c, 0x89, 0xe8, 0x84, 0x61, 0x03, 0xf4};
static const uint8_t kJoinOk[7] = {0x4e, 0xdd, 0x96, 0x66, 0x3b, 0x27, 0x4f};
static const uint8_t kJoinRefused[7] = {0xe5, 0x58, 0xfc, 0x89, 0x5c, 0x8d, 0xf0};
static const uint8_t kPart[2] = {0xae, 0x7f};
static const uint8_t kAck[2] = {0x8a, 0x33};
static const uint8_t kEnvelope[2] = {0x33, 0x29};
static const uint8_t kBatch[4] = {0x84, 0x12, 0x40, 0xee};
static const uint8_t kBatchEnd[2] = {0x32, 0x90};
static const uint8_t kBig[8] = {0xfa, 0x73, 0x6e, 0xdf, 0xb5, 0x3b, 0xcf, 0xe4};

static void put(Bytes& b, const void* p, size_t n) { auto q = (const uint8_t*)p; b.insert(b.end(), q, q + n); }
static void put32(Bytes& b, int32_t v) { for (int i = 0; i < 4; ++i) b.push_back((uint8_t)((uint32_t)v >> 8 * i)); }
static int32_t get32(const uint8_t* p) {
    return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24);
}

Bytes makeJoin(uint8_t userData, const std::string& uid) {
    Bytes b;
    put(b, kJoin, 7);
    b.push_back(userData);
    put32(b, (int32_t)uid.size());
    put(b, uid.data(), uid.size());
    return b;
}

bool parseJoinResponse(const uint8_t* p, int n, uint8_t& userData) {
    if (n < 8 || memcmp(p, kJoinOk, 7)) return false;
    userData = p[7];
    return true;
}

bool parseJoinRefusal(const uint8_t* p, int n, int& reason) {
    if (n < 8 || memcmp(p, kJoinRefused, 7)) return false;
    reason = p[7];
    return true;
}

Bytes makePart(int id, int numParts, int index, int offset, const uint8_t* data, int size) {
    Bytes b;
    b.reserve(kPartHeader + size);
    put(b, kPart, 2);
    for (int v : {id, numParts, index, size, offset}) put32(b, v);
    put(b, data, size);
    return b;
}

bool parsePart(const uint8_t* p, int n, Part& o) {
    if (n <= kPartHeader || memcmp(p, kPart, 2)) return false;
    o = {get32(p + 2), get32(p + 6), get32(p + 10), get32(p + 14), get32(p + 18), p + kPartHeader};
    return o.numParts >= 1 && o.numParts <= kMaxParts && o.index >= 0 && o.index < o.numParts && o.size > 0
        && o.size <= n - kPartHeader && o.offset >= 0 && o.offset <= kMaxTransfer - o.size;
}

Bytes makeAck(const Ack& a) {
    Bytes b;
    put(b, kAck, 2);
    put32(b, a.transferId);
    for (uint64_t m : a.missing) { put32(b, (int32_t)(uint32_t)m); put32(b, (int32_t)(uint32_t)(m >> 32)); }
    return b;
}

bool parseAck(const uint8_t* p, int n, Ack& o) {
    if (n < 38 || memcmp(p, kAck, 2)) return false;
    o.transferId = get32(p + 2);
    for (int i = 0; i < 4; ++i)
        o.missing[i] = (uint64_t)(uint32_t)get32(p + 6 + 8 * i) | (uint64_t)(uint32_t)get32(p + 10 + 8 * i) << 32;
    return true;
}

Bytes makeEnvelope(const Transfer& t) {
    Bytes b;
    b.reserve(t.data.size() + 10);
    put(b, kEnvelope, 2);
    put32(b, t.id);
    put32(b, (int)t.data.size());
    put(b, t.data.data(), t.data.size());
    return b;
}

Bytes makeBatch(int id, const std::vector<const Transfer*>& ts) {
    Bytes b;
    put(b, kBatch, 4);
    for (auto t : ts) { put32(b, (int)t->data.size()); put32(b, t->id); put(b, t->data.data(), t->data.size()); }
    put(b, kBatchEnd, 2);
    return makeEnvelope({id, std::move(b)});
}

static bool parseBatch(const uint8_t* b, size_t n, std::vector<Transfer>& out) {
    size_t p = 4;
    while (true) {
        if (n - p == 2) return !memcmp(b + p, kBatchEnd, 2);
        if (n - p < 8) return false;
        int size = get32(b + p), id = get32(b + p + 4);
        p += 8;
        if (size < 0 || (size_t)size > n - p) return false;
        out.push_back({id, Bytes(b + p, b + p + size)});
        p += size;
        if (n - p < 2) return false;
    }
}

bool parseTransfers(const Bytes& b, std::vector<Transfer>& out) {
    if (b.size() < 10 || memcmp(b.data(), kEnvelope, 2)) return false;
    int size = get32(&b[6]);
    if (size < 0 || (size_t)size > b.size() - 10) return false;
    // A batch travels inside an envelope that has an id of its own.
    const uint8_t* data = b.data() + 10;
    if (size >= 6 && !memcmp(data, kBatch, 4) && !memcmp(data + size - 2, kBatchEnd, 2)) return parseBatch(data, size, out);
    out.push_back({get32(&b[2]), Bytes(data, data + size)});
    return true;
}

bool parseBigHeader(const Bytes& b, BigHeader& o, Bytes& rest) {
    if (b.size() < 16 || memcmp(b.data(), kBig, 8)) return false;
    o = {get32(&b[8]), get32(&b[12])};
    if (o.size <= 0 || o.size > kMaxTransfer) return false;
    rest.assign(b.begin() + 16, b.end());
    return true;
}

} // namespace kip::wire
