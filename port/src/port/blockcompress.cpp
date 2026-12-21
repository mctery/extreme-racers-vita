#include "blockcompress.h"
#include <algorithm>
#include <arm_neon.h>
#include <cstring>

namespace port
{

namespace
{

inline uint32_t to565(int r, int g, int b) { return uint32_t(r * 31 + 127) / 255 << 11 | uint32_t(g * 63 + 127) / 255 << 5 | uint32_t(b * 31 + 127) / 255; }

inline int least(uint8x8_t v) { v = vpmin_u8(v, v); v = vpmin_u8(v, v); return vget_lane_u8(vpmin_u8(v, v), 0); }
inline int most(uint8x8_t v) { v = vpmax_u8(v, v); v = vpmax_u8(v, v); return vget_lane_u8(vpmax_u8(v, v), 0); }
inline int sum(int32x4_t v) { const int32x2_t s = vadd_s32(vget_low_s32(v), vget_high_s32(v)); return vget_lane_s32(vpadd_s32(s, s), 0); }

// The colours of a block between two ends: the corners of the box around them, taken in a little, along the diagonal the
// colours lie on. Good enough for pictures of rock, road and paint, and quick.
void colours(const uint8x8x4_t& upper, const uint8x8x4_t& lower, uint8_t* out)          // eight pixels each, channels b g r a
{
    int lo[3], hi[3];                                                                   // of b, g, r
    for (int c = 0; c < 3; ++c)
    {
        lo[c] = least(vmin_u8(upper.val[c], lower.val[c]));
        hi[c] = most(vmax_u8(upper.val[c], lower.val[c]));
    }
    // Red or blue may fall where green rises.
    const uint8x8_t middle[3] = { vdup_n_u8(uint8_t((lo[0] + hi[0]) / 2)), vdup_n_u8(uint8_t((lo[1] + hi[1]) / 2)), vdup_n_u8(uint8_t((lo[2] + hi[2]) / 2)) };
    int32x4_t withBlue = vdupq_n_s32(0), withRed = withBlue;
    for (const uint8x8x4_t* p : { &upper, &lower })
    {
        const int16x8_t b = vreinterpretq_s16_u16(vsubl_u8(p->val[0], middle[0])), g = vreinterpretq_s16_u16(vsubl_u8(p->val[1], middle[1])),
                        r = vreinterpretq_s16_u16(vsubl_u8(p->val[2], middle[2]));
        withBlue = vmlal_s16(vmlal_s16(withBlue, vget_low_s16(g), vget_low_s16(b)), vget_high_s16(g), vget_high_s16(b));
        withRed = vmlal_s16(vmlal_s16(withRed, vget_low_s16(g), vget_low_s16(r)), vget_high_s16(g), vget_high_s16(r));
    }
    if (sum(withRed) < 0) std::swap(lo[2], hi[2]);
    if (sum(withBlue) < 0) std::swap(lo[0], hi[0]);
    for (int c = 0; c < 3; ++c)
    {
        const int inset = (hi[c] - lo[c]) / 16;
        hi[c] -= inset;
        lo[c] += inset;
    }
    uint32_t first = to565(hi[2], hi[1], hi[0]), second = to565(lo[2], lo[1], lo[0]);
    if (first < second)
    {
        std::swap(first, second);
        std::swap(hi, lo);
    }
    uint32_t indices = 0;
    if (first != second)
    {
        // Where between the ends a pixel lies, in sixths of the way: code 1 is the second colour, then 3, 2 and 0, the first.
        const int d[3] = { hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2] };
        const int length = std::max(1, d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        const int32x4_t offset = vdupq_n_s32(lo[0] * d[0] + lo[1] * d[1] + lo[2] * d[2]);
        const int32x4_t limit1 = vdupq_n_s32(length), limit2 = vdupq_n_s32(3 * length), limit3 = vdupq_n_s32(5 * length);
        uint8x8_t codes[2];
        const uint8_t weights0[8] = { 1, 4, 16, 64, 1, 4, 16, 64 }, weights1[8] = { 2, 8, 32, 128, 2, 8, 32, 128 };
        const uint8x8_t bit0 = vld1_u8(weights0), bit1 = vld1_u8(weights1);
        int half = 0;
        for (const uint8x8x4_t* p : { &upper, &lower })
        {
            const int16x8_t b = vreinterpretq_s16_u16(vmovl_u8(p->val[0])), g = vreinterpretq_s16_u16(vmovl_u8(p->val[1])), r = vreinterpretq_s16_u16(vmovl_u8(p->val[2]));
            int32x4_t at[2] = { vmlal_n_s16(vmlal_n_s16(vmull_n_s16(vget_low_s16(b), int16_t(d[0])), vget_low_s16(g), int16_t(d[1])), vget_low_s16(r), int16_t(d[2])),
                                vmlal_n_s16(vmlal_n_s16(vmull_n_s16(vget_high_s16(b), int16_t(d[0])), vget_high_s16(g), int16_t(d[1])), vget_high_s16(r), int16_t(d[2])) };
            uint16x4_t zero[2], one[2];
            for (int i = 0; i < 2; ++i)
            {
                at[i] = vmulq_n_s32(vsubq_s32(at[i], offset), 6);
                const uint32x4_t beyond1 = vcgtq_s32(at[i], limit1), beyond2 = vcgtq_s32(at[i], limit2), beyond3 = vcgtq_s32(at[i], limit3);
                zero[i] = vmovn_u32(vmvnq_u32(beyond2));                                // bit 0 of codes 1 and 3
                one[i] = vmovn_u32(vbicq_u32(beyond1, beyond3));                        // bit 1 of codes 3 and 2
            }
            codes[half++] = vorr_u8(vand_u8(vmovn_u16(vcombine_u16(zero[0], zero[1])), bit0), vand_u8(vmovn_u16(vcombine_u16(one[0], one[1])), bit1));
        }
        uint8x8_t rows = vpadd_u8(codes[0], codes[1]);
        rows = vpadd_u8(rows, rows);
        indices = vget_lane_u32(vreinterpret_u32_u8(rows), 0);
    }
    const uint16_t ends[2] = { uint16_t(first), uint16_t(second) };
    memcpy(out, ends, 4);
    memcpy(out + 4, &indices, 4);
}

}

void compress(const uint32_t* pixels, uint32_t width, uint32_t height, bool alpha, uint8_t* to)
{
    const uint32_t columns = (width + 3) / 4, rows = (height + 3) / 4, bytes = alpha ? 16 : 8;
    uint32_t block[16];
    for (uint32_t y = 0; y < rows; ++y)
        for (uint32_t x = 0; x < columns; ++x, to += bytes)
        {
            for (uint32_t j = 0; j < 4; ++j)
            {
                const uint32_t* row = pixels + std::min(4 * y + j, height - 1) * width;
                if (4 * x + 4 <= width)
                    vst1q_u32(block + 4 * j, vld1q_u32(row + 4 * x));
                else
                    for (uint32_t i = 0; i < 4; ++i)
                        block[4 * j + i] = row[std::min(4 * x + i, width - 1)];
            }
            const uint8x8x4_t upper = vld4_u8(reinterpret_cast<const uint8_t*>(block)), lower = vld4_u8(reinterpret_cast<const uint8_t*>(block + 8));
            if (alpha)
            {
                // Four bits each, the first pixel lowest: (a * 15 + 127) / 255.
                const auto four = [](uint8x8_t a) { const uint16x8_t v = vaddq_u16(vmull_u8(a, vdup_n_u8(15)), vdupq_n_u16(128)); return vshrn_n_u16(vsraq_n_u16(v, v, 8), 8); };
                const uint8x8x2_t pairs = vuzp_u8(four(upper.val[3]), four(lower.val[3]));
                vst1_u8(to, vorr_u8(pairs.val[0], vshl_n_u8(pairs.val[1], 4)));
            }
            colours(upper, lower, to + (alpha ? 8 : 0));
        }
}

}
