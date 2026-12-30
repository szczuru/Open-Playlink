// Pictures that are no files: photos of the players, as they go over the network.
#pragma once
#include <cstdint>
#include <vector>

namespace playlink {

std::vector<uint8_t> toJpeg(const std::vector<uint32_t>& px, int w, int h, int quality = 75);
bool fromJpeg(const std::vector<uint8_t>& file, std::vector<uint32_t>& px, int& w, int& h);       // a PNG too
// A square of the size `to` out of the middle of a square of the size `from`, mirrored when wanted.
std::vector<uint32_t> resized(const std::vector<uint32_t>& px, int from, int to, bool mirror = false);
// Multiplies the picture (a square of the size n) with the alpha of another one of any size.
void cut(std::vector<uint32_t>& px, int n, const std::vector<uint32_t>& shape, int w, int h);

} // namespace playlink
