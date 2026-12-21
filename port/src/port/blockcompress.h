#pragma once
#include <cstdint>

// Pictures as the blocks of the Vita's GPU: BC1 without alpha (half a byte per pixel) and BC2 with it (one byte).
namespace port
{
inline uint32_t compressedBytes(uint32_t width, uint32_t height, bool alpha) { return ((width + 3) / 4) * ((height + 3) / 4) * (alpha ? 16 : 8); }
void compress(const uint32_t* pixels, uint32_t width, uint32_t height, bool alpha, uint8_t* out);      // pixels 0xAARRGGBB
}
