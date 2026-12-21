#pragma once
#include <cstdint>

namespace port
{
inline uint32_t compressedBytes(uint32_t width, uint32_t height, bool alpha) { return ((width + 3) / 4) * ((height + 3) / 4) * (alpha ? 16 : 8); }
void compress(const uint32_t* pixels, uint32_t width, uint32_t height, bool alpha, uint8_t* out);
}
