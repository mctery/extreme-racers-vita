#pragma once
// NEON operations that the compiler only makes from its own intrinsics when it may change the results of other calculations as well
// (-ffast-math): comparing floats as vectors, and dividing lane by lane without a detour through the core registers.
#include <arm_neon.h>

// a * b, 4x4, column by column. The four columns are made side by side, so that none waits for its own last sum.
inline void product(const float* a, const float* b, float* out)
{
    const float32x4_t a0 = vld1q_f32(a), a1 = vld1q_f32(a + 4), a2 = vld1q_f32(a + 8), a3 = vld1q_f32(a + 12);
    const float32x4_t b0 = vld1q_f32(b), b1 = vld1q_f32(b + 4), b2 = vld1q_f32(b + 8), b3 = vld1q_f32(b + 12);
    float32x4_t r0 = vmulq_lane_f32(a0, vget_low_f32(b0), 0), r1 = vmulq_lane_f32(a0, vget_low_f32(b1), 0);
    float32x4_t r2 = vmulq_lane_f32(a0, vget_low_f32(b2), 0), r3 = vmulq_lane_f32(a0, vget_low_f32(b3), 0);
    r0 = vmlaq_lane_f32(r0, a1, vget_low_f32(b0), 1), r1 = vmlaq_lane_f32(r1, a1, vget_low_f32(b1), 1);
    r2 = vmlaq_lane_f32(r2, a1, vget_low_f32(b2), 1), r3 = vmlaq_lane_f32(r3, a1, vget_low_f32(b3), 1);
    r0 = vmlaq_lane_f32(r0, a2, vget_high_f32(b0), 0), r1 = vmlaq_lane_f32(r1, a2, vget_high_f32(b1), 0);
    r2 = vmlaq_lane_f32(r2, a2, vget_high_f32(b2), 0), r3 = vmlaq_lane_f32(r3, a2, vget_high_f32(b3), 0);
    r0 = vmlaq_lane_f32(r0, a3, vget_high_f32(b0), 1), r1 = vmlaq_lane_f32(r1, a3, vget_high_f32(b1), 1);
    r2 = vmlaq_lane_f32(r2, a3, vget_high_f32(b2), 1), r3 = vmlaq_lane_f32(r3, a3, vget_high_f32(b3), 1);
    vst1q_f32(out, r0), vst1q_f32(out + 4, r1), vst1q_f32(out + 8, r2), vst1q_f32(out + 12, r3);
}

// Like !memcmp, for a few words that differ early or not at all.
inline bool equal(const void* a, const void* b, uint32_t words)
{
    const uint32_t* x = static_cast<const uint32_t*>(a), * y = static_cast<const uint32_t*>(b);
    for (; words; --words)
        if (*x++ != *y++)
            return false;
    return true;
}

inline uint32x4_t less(float32x4_t a, float32x4_t b)            // a < b
{
    uint32x4_t r;
    asm("vcgt.f32 %q0, %q2, %q1" : "=w"(r) : "w"(a), "w"(b));
    return r;
}

inline uint32x4_t notMore(float32x4_t a, float32x4_t b)         // a <= b
{
    uint32x4_t r;
    asm("vcge.f32 %q0, %q2, %q1" : "=w"(r) : "w"(a), "w"(b));
    return r;
}

inline float32x4_t divide(float32x4_t a, float32x4_t b)         // exact, unlike NEON's estimates
{
    register float32x4_t r asm("q0");
    register float32x4_t x asm("q1") = a;
    register float32x4_t y asm("q2") = b;
    asm("vdiv.f32 s0, s4, s8\n\t"
        "vdiv.f32 s1, s5, s9\n\t"
        "vdiv.f32 s2, s6, s10\n\t"
        "vdiv.f32 s3, s7, s11"
        : "=&w"(r) : "w"(x), "w"(y));
    return r;
}

inline uint32_t any(uint32x4_t v)                               // not 0 when a bit is set
{
    const uint32x2_t o = vorr_u32(vget_low_u32(v), vget_high_u32(v));
    uint32_t a, b;
    asm("vmov %0, %1, %P2" : "=r"(a), "=r"(b) : "w"(o));
    return a | b;
}

inline void lanes(uint32x4_t v, uint32_t (&out)[4])             // into core registers
{
    asm("vmov %0, %1, %e2" : "=r"(out[0]), "=r"(out[1]) : "w"(v));
    asm("vmov %0, %1, %f2" : "=r"(out[2]), "=r"(out[3]) : "w"(v));
}
