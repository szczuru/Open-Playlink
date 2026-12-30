#include "photo.hpp"

#include <algorithm>
#include <cstdlib>

#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_FAILURE_STRINGS
#define STBI_NO_THREAD_LOCALS
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_WRITE_NO_STDIO
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-value"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#include "../../apps/knowledge-is-power/port/third_party/stb_image.h"
#include "../../apps/knowledge-is-power/port/third_party/stb_image_write.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#pragma GCC diagnostic ignored "-Wunused-function"
#endif

namespace playlink {

std::vector<uint8_t> toJpeg(const std::vector<uint32_t>& px, int w, int h, int quality) {
    std::vector<uint8_t> out;
    if (px.size() < (size_t)w * h) return out;
    stbi_write_jpg_to_func([](void* to, void* data, int size) { auto& v = *static_cast<std::vector<uint8_t>*>(to); v.insert(v.end(), (uint8_t*)data, (uint8_t*)data + size); },
                           &out, w, h, 4, px.data(), quality);
    return out;
}

bool fromJpeg(const std::vector<uint8_t>& file, std::vector<uint32_t>& px, int& w, int& h) {
    int kind;
    if (file.empty() || !stbi_info_from_memory(file.data(), (int)file.size(), &w, &h, &kind) || w < 1 || h < 1 || w > 2048 || h > 2048) return false;
    uint8_t* p = stbi_load_from_memory(file.data(), (int)file.size(), &w, &h, &kind, 4);
    if (!p) return false;
    px.assign((const uint32_t*)p, (const uint32_t*)p + (size_t)w * h);
    stbi_image_free(p);
    return true;
}

std::vector<uint32_t> resized(const std::vector<uint32_t>& px, int from, int to, bool mirror) {
    std::vector<uint32_t> out((size_t)to * to);
    if (px.size() < (size_t)from * from) return out;
    if (from % to == 0 && from / to <= 2) {                 // what a live picture needs, without a division for every point
        const int k = from / to;
        for (int y = 0; y < to; ++y) {
            const uint32_t *a = &px[(size_t)(y * k) * from], *b = a + (k - 1) * from;
            uint32_t* o = &out[(size_t)y * to];
            for (int x = 0; x < to; ++x) {
                uint32_t c = a[x * k];
                if (k == 2) {
                    const uint32_t v[4] = {c, a[x * 2 + 1], b[x * 2], b[x * 2 + 1]};
                    uint32_t even = 0, odd = 0;
                    for (uint32_t q : v) { even += q & 0xFF00FF; odd += q >> 8 & 0xFF00FF; }
                    c = (even >> 2 & 0xFF00FF) | (odd >> 2 & 0xFF00FF) << 8;
                }
                o[mirror ? to - 1 - x : x] = c;
            }
        }
        return out;
    }
    for (int y = 0; y < to; ++y)
        for (int x = 0; x < to; ++x) {
            const int x0 = x * from / to, x1 = std::max(x0 + 1, (x + 1) * from / to), y0 = y * from / to, y1 = std::max(y0 + 1, (y + 1) * from / to);
            uint32_t sum[4] = {}, n = 0;
            for (int j = y0; j < y1; ++j)
                for (int i = x0; i < x1; ++i, ++n) { const uint32_t c = px[(size_t)j * from + i]; for (int k = 0; k < 4; ++k) sum[k] += c >> (k * 8) & 255; }
            uint32_t c = 0;
            for (int k = 0; k < 4; ++k) c |= sum[k] / n << (k * 8);
            out[(size_t)y * to + (mirror ? to - 1 - x : x)] = c;
        }
    return out;
}

void cut(std::vector<uint32_t>& px, int n, const std::vector<uint32_t>& shape, int w, int h) {
    if (shape.size() < (size_t)w * h || px.size() < (size_t)n * n) return;
    std::vector<int> at((size_t)n);                         // the processor of the PS Vita cannot divide
    for (int x = 0; x < n; ++x) at[(size_t)x] = x * w / n;
    for (int y = 0; y < n; ++y) {
        const uint32_t* row = &shape[(size_t)(y * h / n) * w];
        uint32_t* to = &px[(size_t)y * n];
        for (int x = 0; x < n; ++x) {
            const uint32_t c = to[x], a = row[at[(size_t)x]] >> 24;
            to[x] = (c & 0xFFFFFF) | (a == 255 ? c >> 24 : (c >> 24) * a / 255) << 24;
        }
    }
}

} // namespace playlink
