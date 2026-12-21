// Functions of rendererx86.dll, and one of cgamex86.dll, written natively, with NEON where it helps: the ones that took most of a
// frame on the Vita (scripts/replay.py) and put the surfaces together that are drawn in surfaces.cpp. Each does what the
// translated one does.
#include "native.h"
#include "neon.h"
#include "opengl.h"

#include <lib/heap.h>
#include <renderer.h>
#include <cmath>
#include <vector>

namespace renderer
{

using namespace port::native;

#define ORIGINAL(name) void name##_guest(App* app, x86::CPU& cpu)
ORIGINAL(sub_564981); ORIGINAL(sub_56ebb7); ORIGINAL(sub_564e70); ORIGINAL(sub_564f37); ORIGINAL(sub_564fc5); ORIGINAL(sub_564968);
ORIGINAL(sub_565701); ORIGINAL(sub_56582d); ORIGINAL(sub_57157e); ORIGINAL(sub_56cbec); ORIGINAL(sub_56ec8b); ORIGINAL(sub_58668d);
ORIGINAL(sub_5859c0); ORIGINAL(sub_585680); ORIGINAL(sub_56baec); ORIGINAL(sub_564c64); ORIGINAL(sub_56cd66); ORIGINAL(sub_576652);
ORIGINAL(sub_56df2f); ORIGINAL(sub_56e123); ORIGINAL(sub_56e21d);
#undef ORIGINAL
void sub_56daeb(App* app, x86::CPU& cpu);
void sub_56ddfa(App* app, x86::CPU& cpu);
void sub_56eb51(App* app, x86::CPU& cpu);
void sub_56fcf2(App* app, x86::CPU& cpu);
void sub_561e3c(App* app, x86::CPU& cpu);
void sub_562180(App* app, x86::CPU& cpu);
void sub_56226a(App* app, x86::CPU& cpu);
void sub_56a429(App* app, x86::CPU& cpu);
void sub_56a618(App* app, x86::CPU& cpu);
void sub_57657a(App* app, x86::CPU& cpu);
void sub_56972d(App* app, x86::CPU& cpu);

namespace
{

// ---- Matrices ------------------------------------------------------------------------------------------------------

// The matrices of the surface being set up, and the list of those of this frame.
enum : reg32 { World = 0x5d4180, View = 0x5d41c0, Projection = 0x5d4200, ModelView = 0x5d4240, Clip = 0x5d42c0, MatrixCount = 0x5b7aac, MatrixRoom = 0x5b7aa8, Matrices = 0x5b7ab0, MatrixSize = 0xc0 };
const reg32 Tolerance = 0x590164;

inline bool close(const float* a, const float* b, float tolerance)
{
    // Those of two objects mostly differ in the place.
    if (!(fabsf(a[12] - b[12]) < tolerance) || !(fabsf(a[13] - b[13]) < tolerance) || !(fabsf(a[14] - b[14]) < tolerance))
        return false;
    const float32x4_t d0 = vabdq_f32(vld1q_f32(a), vld1q_f32(b)), d1 = vabdq_f32(vld1q_f32(a + 4), vld1q_f32(b + 4)),
                      d2 = vabdq_f32(vld1q_f32(a + 8), vld1q_f32(b + 8)), d3 = vabdq_f32(vld1q_f32(a + 12), vld1q_f32(b + 12));
    return !any(notMore(vdupq_n_f32(tolerance), vmaxq_f32(vmaxq_f32(d0, d1), vmaxq_f32(d2, d3))));
}

inline void copy16(const float* from, float* to)
{
    const float32x4x2_t a = { { vld1q_f32(from), vld1q_f32(from + 4) } }, b = { { vld1q_f32(from + 8), vld1q_f32(from + 12) } };
    vst1q_f32(to, a.val[0]), vst1q_f32(to + 4, a.val[1]), vst1q_f32(to + 8, b.val[0]), vst1q_f32(to + 12, b.val[1]);
}

// 0x564c64: what undoes a matrix that turns, scales and moves.
void invert(const float* m, float* out)
{
    float r[16];
    r[0] = m[5] * m[10] - m[9] * m[6], r[1] = m[9] * m[2] - m[10] * m[1], r[2] = m[6] * m[1] - m[5] * m[2];
    r[4] = m[8] * m[6] - m[10] * m[4], r[5] = m[0] * m[10] - m[8] * m[2], r[6] = m[4] * m[2] - m[0] * m[6];
    r[8] = m[9] * m[4] - m[5] * m[8], r[9] = m[8] * m[1] - m[9] * m[0], r[10] = m[5] * m[0] - m[4] * m[1];
    const float size = r[4] * m[1] + m[0] * r[0] + r[8] * m[2];
    const bool flat = !(fabsf(size) > *at<float>(Tolerance));
    const float by = flat ? 0 : 1.0f / size;
    for (int i = 0; i < 12; ++i)
        r[i] = flat ? (i % 5 == 0 ? 1.0f : 0.0f) : (i & 3) == 3 ? 0.0f : r[i] * by;
    for (int i = 0; i < 3; ++i)
        r[12 + i] = flat ? 0.0f : -(r[i] * m[12] + r[4 + i] * m[13] + r[8 + i] * m[14]);
    r[15] = 1.0f;
    copy16(r, out);
}

// The number of the current matrix in the list of the frame, where it is added when it is new. The original compares with
// every matrix of the list and allows small differences; here equal ones are found by their bits.
reg32 findMatrix(App* app, x86::CPU& cpu)
{
    struct Found { uint32_t round; reg32 number; };
    const uint32_t Slots = 2048;
    static Found s_found[Slots];
    static uint32_t s_round;
    const float* own = at<float>(ModelView);
    const reg32 count = word(MatrixCount);
    if (!count)
        ++s_round;                                              // the list has been emptied
    uint32_t bits[16];
    memcpy(bits, own, 64);
    uint32_t slot = (bits[12] * 2654435761u ^ bits[13] * 2246822519u ^ bits[14] * 3266489917u ^ bits[0] * 668265263u) >> 21;
    for (; s_found[slot].round == s_round; slot = (slot + 1) % Slots)
        if (s_found[slot].number < count && equal(at<uint8_t>(word(Matrices) + s_found[slot].number * MatrixSize + 0x40), bits, 16))
            return s_found[slot].number;
    if (word(MatrixRoom) == count)
        call(app, cpu, &sub_56eb51, {});
    const reg32 to = word(Matrices) + count * MatrixSize;
    word(MatrixCount) = count + 1;
    copy16(at<float>(World), at<float>(to));
    copy16(own, at<float>(to + 0x40));
    invert(own, at<float>(to + 0x80));
    if (count < Slots / 2)
        s_found[slot] = Found{ s_round, count };
    return count;
}

inline float32x4_t transform(const float* m, float x, float y, float z, float w)     // x, y, z, w times the rows of m
{
    return vmlaq_n_f32(vmlaq_n_f32(vmlaq_n_f32(vmulq_n_f32(vld1q_f32(m), x), vld1q_f32(m + 4), y), vld1q_f32(m + 8), z), vld1q_f32(m + 12), w);
}

// Whether all of eight points are on the outer side of one of the six planes of the picture, for each plane a bit.
struct Corners { float32x4_t x[2], y[2], z[2]; };
uint32_t outside(const float* m, const Corners& c)
{
    float32x4_t least[3], most[3];                                              // of component + w and component - w
    for (int half = 0; half < 2; ++half)
    {
        float32x4_t clip[4];
        for (int k = 0; k < 4; ++k)
            clip[k] = vmlaq_n_f32(vmlaq_n_f32(vmlaq_n_f32(vdupq_n_f32(m[12 + k]), c.x[half], m[k]), c.y[half], m[4 + k]), c.z[half], m[8 + k]);
        for (int k = 0; k < 3; ++k)
        {
            const float32x4_t above = vsubq_f32(clip[k], clip[3]), below = vaddq_f32(clip[k], clip[3]);
            least[k] = half ? vminq_f32(least[k], above) : above;               // all greater than w: the least is positive
            most[k] = half ? vmaxq_f32(most[k], below) : below;                 // all less than -w: the most is negative
        }
    }
    uint32_t planes = 0;
    for (int k = 0; k < 3; ++k)
    {
        const float32x2_t low = vpmin_f32(vget_low_f32(least[k]), vget_high_f32(least[k])), high = vpmax_f32(vget_low_f32(most[k]), vget_high_f32(most[k]));
        planes |= vget_lane_f32(vpmin_f32(low, low), 0) > 0 ? 1u << 2 * k : 0;
        planes |= vget_lane_f32(vpmax_f32(high, high), 0) < 0 ? 2u << 2 * k : 0;
    }
    return planes;
}

// The same without the bits, by the middle and the size of the box.
inline bool boxOutside(const float* m, const float* low, const float* high)
{
    const float32x4_t w = vsetq_lane_f32(0, vdupq_n_f32(1), 3);                 // the differences below have no fourth plane
    const float32x4_t x = vld1q_f32(m), y = vld1q_f32(m + 4), z = vld1q_f32(m + 8), o = vld1q_f32(m + 12);
    const float32x4_t xw = vdupq_n_f32(m[3]), yw = vdupq_n_f32(m[7]), zw = vdupq_n_f32(m[11]), ow = vdupq_n_f32(m[15]);
    const float cx = (low[0] + high[0]) * 0.5f, cy = (low[1] + high[1]) * 0.5f, cz = (low[2] + high[2]) * 0.5f;
    const float sx = (high[0] - low[0]) * 0.5f, sy = (high[1] - low[1]) * 0.5f, sz = (high[2] - low[2]) * 0.5f;
    const float32x4_t ax = vsubq_f32(x, xw), ay = vsubq_f32(y, yw), az = vsubq_f32(z, zw), bx = vaddq_f32(x, xw), by = vaddq_f32(y, yw), bz = vaddq_f32(z, zw);
    const float32x4_t above = vmlaq_n_f32(vmlaq_n_f32(vmlaq_n_f32(vsubq_f32(o, ow), ax, cx), ay, cy), az, cz);
    const float32x4_t below = vmlaq_n_f32(vmlaq_n_f32(vmlaq_n_f32(vaddq_f32(o, ow), bx, cx), by, cy), bz, cz);
    const float32x4_t aboveSize = vmlaq_n_f32(vmlaq_n_f32(vmulq_n_f32(vabsq_f32(ax), sx), vabsq_f32(ay), sy), vabsq_f32(az), sz);
    const float32x4_t belowSize = vmlaq_n_f32(vmlaq_n_f32(vmulq_n_f32(vabsq_f32(bx), sx), vabsq_f32(by), sy), vabsq_f32(bz), sz);
    const float32x4_t zero = vdupq_n_f32(0);
    const uint32x4_t out = vorrq_u32(less(aboveSize, vmulq_f32(above, w)), less(vmulq_f32(vaddq_f32(below, belowSize), w), zero));
    return any(out) != 0;
}

Corners cornersOf(const float* low, const float* high)
{
    const float xs[4] = { low[0], high[0], low[0], high[0] }, ys[4] = { low[1], low[1], high[1], high[1] };
    const float32x4_t x = vld1q_f32(xs), y = vld1q_f32(ys);
    return Corners{ { x, x }, { y, y }, { vdupq_n_f32(low[2]), vdupq_n_f32(high[2]) } };
}

// ---- Surfaces ------------------------------------------------------------------------------------------------------

enum : reg32 { ListCount = 0x5b7ac8, ListRoom = 0x5b7acc, List = 0x5b7ad0, Replaced = 0x5d4ad8, SwapCount = 0x5b7ab8, Swaps = 0x5b7ac0, Materials = 0x622b80 };

reg32 orderOf(reg32 material)       // 0x57252f
{
    const reg32 m = material >= 1 && material < 0x400 ? word(Materials + 4 * material) : 0;
    return m ? word(m + 0x8c) : 8;
}

// 0x56cbec with 0x56fd9b: a surface of a model goes to the list of the frame. All surfaces of an object have one matrix, the
// current one; its number is None before the first of them.
const reg32 None = 0xffffffff;

void addSurface(App* app, x86::CPU& cpu, const reg32* from, const reg32* thing, reg32 kind, reg32& matrix)
{
    reg32 entry = word(ListCount) < word(ListRoom) ? word(word(List) + 4 * word(ListCount)) : 0;
    if (entry)
        ++word(ListCount);
    else
    {
        call(app, cpu, &sub_56fcf2, {});
        if (!(entry = cpu.eax))
            return;
    }
    reg32* to = at<reg32>(entry);
    const int sets = std::min(int(from[0xd]), 8);               // of texture coordinates
    to[0] = (thing[1] & 0xffffff00) | kind | gl::ModelSurface;
    to[1] = from[0xb], to[2] = from[0xc], to[3] = from[0xd], to[4] = from[0x10], to[5] = from[0x11];
    for (int i = 0; i < 8; ++i)
    {
        to[6 + i] = i < sets ? from[0x12 + i] : 0;
        to[21 + i] = i < sets ? from[0x20 + i] : 0;
    }
    to[14] = from[0x1a], to[15] = from[0x1b], to[16] = from[0x2b], to[17] = from[0x2c], to[18] = from[0x2d], to[19] = from[0x1e], to[20] = from[0x1f];
    to[29] = from[0x28], to[30] = from[0x29], to[31] = from[0x2a];
    to[32] = thing[16], to[33] = thing[17], to[34] = thing[18];
    to[35] = from[0x1d], to[36] = from[0x1c];
    memcpy(to + 37, from + 1, 40);                              // the box, the centre and the radius
    memcpy(to + 47, thing + 19, 32);
    reg32 material = word(Replaced) ? word(Replaced) : from[0];
    for (reg32 i = 0, n = word(SwapCount), at = word(Swaps); int(i) < int(n); ++i)
        if (word(at + 8 * i) == material)
        {
            material = word(at + 8 * i + 4);
            break;
        }
    to[0x37] = material;
    to[0x38] = material | orderOf(material) << 16;
    if (matrix == None)
        matrix = findMatrix(app, cpu);
    to[0x39] = matrix;
}

// ---- Objects and the world -----------------------------------------------------------------------------------------

enum : reg32 { Models = 0x5a4680, ModelCount = 0x5a4684, ModelSize = 0x84, ModelData = 0x80, ShadowsOn = 0x623ba8, StencilBits = 0x623d0c, OneLevel = 0x623bcc, LevelOffset = 0x623bd0 };
enum : reg32 { Shadow = 0x100 };

inline reg32 modelOf(reg32 number) { return int(number) > 0 && number < word(ModelCount) ? word(word(Models) + number * ModelSize + ModelData) : 0; }

// 0x56cb14: a model has versions for different distances.
reg32 levelOf(const reg32* model)
{
    const int count = int(model[1]);
    if (count < 2)
        return model[2];
    const float* m = at<float>(ModelView);
    const float distance = sqrtf(m[12] * m[12] + m[13] * m[13] + m[14] * m[14]);
    float level = 0, before = 0;
    const float* limit = at<float>(model[2] + 0x1c);
    if (!(setting(word(OneLevel)) > 0.5f))
        for (int i = 0; i < count; ++i, limit += 9)
        {
            level = (distance - before) / (*limit - before) + float(i);
            if (distance < *limit)
                break;
            before = *limit;
        }
    level += setting(word(LevelOffset));
    const int chosen = level > 0 && level < 1e6f ? int(level) : 0;
    return model[2] + reg32(std::min(chosen, count - 1)) * 0x24;
}

// 0x56cd66: the surfaces of an object with the current matrices go to the list. The object: a guest's address, with its poses.
void addModel(App* app, x86::CPU& cpu, reg32 object, int poses, reg32 firstPose)
{
    reg32* thing = at<reg32>(object);
    const reg32 address = modelOf(thing[2]);
    if (!address)
        return;
    const reg32* model = at<reg32>(address);
    const reg32 version = levelOf(model);
    if (!version)
        return;
    const reg32* v = at<reg32>(version);
    if (!(setting(word(ShadowsOn)) > 0.5f) || int(setting(word(StencilBits))) == 0)
        thing[1] &= ~Shadow;
    const bool seen = !boxOutside(at<float>(Clip), at<float>(version), at<float>(version + 12));
    const reg32 flags = thing[1];
    if (!seen && !(flags & Shadow))
        return;
    reg32 kind = 1;
    if (poses > 0)
        kind = call(app, cpu, &sub_56a618, { address, object, firstPose, reg32(poses) });
    else if (thing[16] || thing[17] || thing[18] || word(model[11] + 8))            // it moves by itself
        kind = call(app, cpu, &sub_56a429, { address, version, object });
    reg32 matrix = None;
    thing[1] = flags & ~Shadow;
    if (seen)
        for (int i = 0; i < int(v[6]); ++i)
            addSurface(app, cpu, at<reg32>(v[8] + reg32(i) * 0xc0), thing, kind, matrix);
    const reg32 caster = flags & Shadow ? modelOf(model[0]) : 0;
    if (!caster)
        return;
    thing[1] = flags;
    const reg32 shape = levelOf(at<reg32>(caster));
    for (int i = 0; shape && i < int(word(shape + 24)); ++i)
        addSurface(app, cpu, at<reg32>(word(shape + 32) + reg32(i) * 0xc0), thing, kind, matrix);
}

}

// For surfaces.cpp
bool mayBeSeen(const float* clip, const float* low, const float* high) { return !boxOutside(clip, low, high); }

void multiply(const float* a, const float* b, float* out) { product(a, b, out); }

namespace native
{

void sub_564981(App* app, x86::CPU& cpu)        // are two matrices the same
{
    UNLESS_NATIVE(sub_564981)
    cpu.eax = close(pointer<float>(cpu, 0), pointer<float>(cpu, 1), *at<float>(Tolerance));
    leave(cpu);
}

void sub_56ebb7(App* app, x86::CPU& cpu)
{
    UNLESS_NATIVE(sub_56ebb7)
    cpu.eax = findMatrix(app, cpu);
    leave(cpu);
}

void sub_564e70(App* app, x86::CPU& cpu)        // a product of matrices
{
    UNLESS_NATIVE(sub_564e70)
    multiply(pointer<float>(cpu, 0), pointer<float>(cpu, 1), pointer<float>(cpu, 2));
    leave(cpu);
}

void sub_564f37(App* app, x86::CPU& cpu)        // a matrix and x, y, z, w
{
    UNLESS_NATIVE(sub_564f37)
    const float* v = pointer<float>(cpu, 1);
    vst1q_f32(pointer<float>(cpu, 2), transform(pointer<float>(cpu, 0), v[0], v[1], v[2], v[3]));
    leave(cpu);
}

void sub_564fc5(App* app, x86::CPU& cpu)        // a matrix and a point
{
    UNLESS_NATIVE(sub_564fc5)
    const float* v = pointer<float>(cpu, 1);
    float* out = pointer<float>(cpu, 2);
    const float32x4_t r = transform(pointer<float>(cpu, 0), v[0], v[1], v[2], 1);
    vst1_f32(out, vget_low_f32(r));
    vst1q_lane_f32(out + 2, r, 2);
    leave(cpu);
}

void sub_564968(App* app, x86::CPU& cpu)        // copies a matrix
{
    UNLESS_NATIVE(sub_564968)
    copy16(pointer<float>(cpu, 0), pointer<float>(cpu, 1));
    leave(cpu);
}

void sub_565701(App* app, x86::CPU& cpu)        // may a box be in the picture: matrix, lower and upper corner
{
    UNLESS_NATIVE(sub_565701)
    cpu.eax = !boxOutside(pointer<float>(cpu, 0), pointer<float>(cpu, 1), pointer<float>(cpu, 2));
    leave(cpu);
}

void sub_56582d(App* app, x86::CPU& cpu)        // may the shadow of a box: light, its reach, matrix, lower and upper corner
{
    UNLESS_NATIVE(sub_56582d)
    const float* light = pointer<float>(cpu, 0), * m = pointer<float>(cpu, 2);
    const float reach = *at<float>(cpu.esp + 8);
    Corners c = cornersOf(pointer<float>(cpu, 3), pointer<float>(cpu, 4));
    uint32_t planes = outside(m, c);
    if (planes)
    {
        for (int half = 0; half < 2; ++half)
        {
            const float32x4_t x = vsubq_f32(c.x[half], vdupq_n_f32(light[0])), y = vsubq_f32(c.y[half], vdupq_n_f32(light[1])), z = vsubq_f32(c.z[half], vdupq_n_f32(light[2]));
            const float32x4_t square = vmaxq_f32(vmlaq_f32(vmlaq_f32(vmulq_f32(x, x), y, y), z, z), vdupq_n_f32(1e-12f));
            float32x4_t by = vrsqrteq_f32(square);
            by = vmulq_f32(by, vrsqrtsq_f32(vmulq_f32(square, by), by));
            by = vmulq_n_f32(vmulq_f32(by, vrsqrtsq_f32(vmulq_f32(square, by), by)), reach);
            c.x[half] = vmlaq_f32(c.x[half], x, by), c.y[half] = vmlaq_f32(c.y[half], y, by), c.z[half] = vmlaq_f32(c.z[half], z, by);
        }
        planes &= outside(m, c);
    }
    cpu.eax = !planes;
    leave(cpu);
}

void sub_56cbec(App* app, x86::CPU& cpu)
{
    UNLESS_NATIVE(sub_56cbec)
    reg32 matrix = None;
    addSurface(app, cpu, pointer<reg32>(cpu, 0), pointer<reg32>(cpu, 1), argument(cpu, 2), matrix);
    leave(cpu);
}

void sub_564c64(App* app, x86::CPU& cpu)
{
    UNLESS_NATIVE(sub_564c64)
    invert(pointer<float>(cpu, 0), pointer<float>(cpu, 1));
    leave(cpu);
}

void sub_56cd66(App* app, x86::CPU& cpu)
{
    UNLESS_NATIVE(sub_56cd66)
    addModel(app, cpu, argument(cpu, 0), int(argument(cpu, 1)), argument(cpu, 2));
    leave(cpu);
}

// The world is cut into segments along the track. Those that can be seen from the segment of the camera, and lie in the picture,
// give their models and lights.
void sub_576652(App* app, x86::CPU& cpu)
{
    enum : reg32 { Count = 0x5d3bf4, First = 0x5d3bfc, Here = 0x623d38 };
    struct Segment { float low[3], high[3]; reg32 models, lights, visible; };
    static_assert(sizeof(Segment) == 0x24, "segment");
    UNLESS_NATIVE(sub_576652)
    const reg32 view = argument(cpu, 0);
    const int count = int(word(Count));
    if (!word(view + 0x4c) || !word(First) || count <= 0)
    {
        leave(cpu);
        return;
    }
    const Segment* segments = at<Segment>(word(First));
    const float* eye = at<float>(view + 0x18);
    // Where segments meet there are several: the one nearest to that of the last frame, along the track.
    const int last = int(word(Here));
    int here = 0, least = 3000;
    for (int i = 0; i < count; ++i)
    {
        const Segment& s = segments[i];
        if (!(eye[0] <= s.high[0] && s.low[0] <= eye[0] && eye[1] <= s.high[1] && s.low[1] <= eye[1]))
            continue;
        if (abs(last - i) < least)
            least = abs(last - i), here = i;
        if (eye[2] <= s.high[2] && s.low[2] <= eye[2])
            break;
    }
    word(Here) = reg32(here);
    const uint8_t* visible = segments[here].visible ? at<uint8_t>(segments[here].visible) : nullptr;
    float clip[16];
    multiply(at<float>(Projection), at<float>(View), clip);
    static const reg32 s_object = win32::heap::allocate(0x80, true);            // 0x6c bytes of it
    for (int i = 0; i < count; ++i)
    {
        const Segment& s = segments[i];
        if ((visible && !visible[i]) || boxOutside(clip, s.low, s.high))
            continue;
        for (reg32 m = s.models; m; m = word(m + 0xac))
        {
            __builtin_prefetch(at<uint8_t>(m + 0xac));
            copy16(at<float>(m + 8), at<float>(World));
            if (word(m + 0x48))
            {
                cpu.ecx = World;
                call(app, cpu, &sub_57657a, { m, World });      // it moves
            }
            multiply(at<float>(View), at<float>(World), at<float>(ModelView));
            multiply(at<float>(Projection), at<float>(ModelView), at<float>(Clip));
            memset(at<uint8_t>(s_object), 0, 0x6c);
            word(s_object + 4) = word(m + 4);
            word(s_object + 8) = word(m);
            addModel(app, cpu, s_object, 0, 0);
        }
        for (reg32 l = s.lights; l; l = word(l + 0x14))
            call(app, cpu, &sub_56972d, { word(l + 4), l + 8, word(l) });
    }
    leave(cpu);
}

void sub_56ec8b(App* app, x86::CPU& cpu)        // the lights of a surface
{
    UNLESS_NATIVE(sub_56ec8b)
    const float* surface = pointer<float>(cpu, 0);
    float centre[4];
    vst1q_f32(centre, transform(at<float>(ModelView), surface[0x2b], surface[0x2c], surface[0x2d], 1));
    gl::wantLights(centre, surface[0x2e]);
    leave(cpu);
}

// Colours of the vertices for a pass of a material. The original writes them to an array, also where they are the model's own
// or one colour; for the reflections of the cars it works out weights that gl::reflect makes by itself.
void sub_57157e(App* app, x86::CPU& cpu)
{
    enum : reg32 { Count = 0x5d4924, Own = 0x5d4958, Normals = 0x5d4a10, Scratch = 0x5e0adc, Used = 0x5d4a34, UsedBuffer = 0x5d4a70, Special = 0x5d4a44 };
    enum : reg32 { Vertex = 1, Identity = 3, Lit = 4, Dot = 6, Special7 = 7, Special8 = 8 };
    UNLESS_NATIVE(sub_57157e)
    const reg32 pass = argument(cpu, 0), normals = word(Normals), own = word(Own), count = word(Count);
    reg32 rgb = word(pass + 0x158), alpha = word(pass + 0x170);
    const bool special = (word(Special) && (rgb == Special7 || rgb == Special8)) || (rgb == Lit && normals);
    if (rgb == Lit || rgb == Special7 || (rgb == Dot && !normals)) rgb = Identity;
    if (alpha == Dot && !normals) alpha = Identity;
    const bool reflection = (rgb == Dot || alpha == Dot) && (word(pass + 0x108) & 0x80) && gl::normalsOn();
    if (special || (rgb != Vertex && alpha != Vertex && !reflection) || ((rgb == Dot || alpha == Dot) && !reflection) || !own || int(count) < 1)
    {
        sub_57157e_guest(app, cpu);
        return;
    }
    if (reflection)
    {
        call(app, cpu, &sub_561e3c, { 0xb50 });
        call(app, cpu, &sub_561e3c, { 0xb60 });
        word(Used) = Scratch;
        word(UsedBuffer) = 0;
        call(app, cpu, &sub_562180, { 0x8076 });
        call(app, cpu, &sub_56226a, { Scratch, 0 });
        leave(cpu);
        return;
    }
    reg32 fixed = 0xffffffff;
    if ((rgb == Vertex || rgb == Identity) && (alpha == Vertex || alpha == Identity))
    {
        call(app, cpu, &sub_561e3c, { 0xb50 });
        call(app, cpu, &sub_561e3c, { 0xb60 });
        word(UsedBuffer) = 0;
        call(app, cpu, &sub_562180, { 0x8076 });
    }
    else                                                        // the original for one vertex gives the colour that changes with the time
    {
        word(Count) = 1;
        call(app, cpu, &sub_57157e_guest, { pass });
        word(Count) = count;
        fixed = word(Scratch);
    }
    word(Used) = own;
    call(app, cpu, &sub_56226a, { own, 0 });
    gl::mixColours(rgb == Vertex, alpha == Vertex, fixed);
    leave(cpu);
}

void sub_58668d(App* app, x86::CPU& cpu)        // qsort
{
    if (translated() || argument(cpu, 3) != 0x56ee7a || argument(cpu, 2) != 4)
    {
        sub_58668d_guest(app, cpu);
        return;
    }
    // The surfaces of a frame by material.
    struct Item { int32_t order; uint32_t place; reg32 surface; };
    static std::vector<Item> s_items;
    reg32* list = pointer<reg32>(cpu, 0);
    const reg32 count = argument(cpu, 1);
    s_items.resize(count);
    for (reg32 i = 0; i < count; ++i)
        s_items[i] = Item{ int32_t(word(list[i] + 0xe0)), i, list[i] };
    std::sort(s_items.begin(), s_items.end(), [](const Item& a, const Item& b) { return a.order != b.order ? a.order < b.order : a.place < b.place; });
    for (reg32 i = 0; i < count; ++i)
        list[i] = s_items[i].surface;
    leave(cpu);
}

void sub_5859c0(App* app, x86::CPU& cpu)        // memset
{
    UNLESS_NATIVE(sub_5859c0)
    cpu.eax = argument(cpu, 0);
    memset(at<uint8_t>(cpu.eax), int(argument(cpu, 1) & 255), argument(cpu, 2));
    leave(cpu);
}

void sub_585680(App* app, x86::CPU& cpu)        // memcpy, for pieces that overlap too
{
    UNLESS_NATIVE(sub_585680)
    cpu.eax = argument(cpu, 0);
    memmove(at<uint8_t>(cpu.eax), at<uint8_t>(argument(cpu, 1)), argument(cpu, 2));
    leave(cpu);
}

void sub_56baec(App* app, x86::CPU& cpu)        // loads the vertices of a model
{
    gl::forgetModels();
    sub_56baec_guest(app, cpu);
}

// ---- Particles: smoke, sparks, water ----

struct Particle { int32_t age; float at[3], speed[3]; };        // ages in ms; 0: not there
struct Kind                                     // what the particles of a cloud have in common, from 0x108
{
    int32_t perSecond, lasts, shape;
    float   extent[4];
    int32_t atWalls, effect;
    uint32_t unused[2];
    float   pull[3], direction[3], spread, speeds[2], drag, turn;
    int32_t life;
    float   size, growth, tail;                 // tail: at most as many seconds long
    uint8_t colour[4];
    int32_t coloursFade, alphaFades, streaks;
};
struct Cloud
{
    uint32_t unused[2];
    float   least[3], most[3];
    int32_t count, alive, given, age, step;
    float   at[3];
    int32_t off;
    float   before[3], moved[3];
    reg32   kind, particles, corners, colours;
};
static_assert(sizeof(Kind) == 0x180 - 0x108 && sizeof(Cloud) == 0x6c && sizeof(Particle) == 0x1c, "the game's structures");

void sub_56df2f(App* app, x86::CPU& cpu)        // moves a cloud: ms that have passed, where it is now and whether it is off
{
    UNLESS_NATIVE(sub_56df2f)
    static const reg32 s_next = win32::heap::allocate(16, true);
    const reg32 cloud = argument(cpu, 0);
    Cloud& c = *at<Cloud>(cloud);
    const Kind& k = *at<Kind>(c.kind + 0x108);
    const int32_t ms = int32_t(argument(cpu, 1));
    memcpy(c.before, c.at, sizeof(c.before));
    if (argument(cpu, 2))
        memcpy(c.at, pointer<float>(cpu, 2), sizeof(c.at) + sizeof(c.off));
    if (!c.age)
        memcpy(c.before, c.at, sizeof(c.before));
    c.age += ms;
    c.step = ms;
    const float seconds = float(ms) * 0.001f, left = k.drag > 0 ? 1 - seconds * k.drag : 1;
    for (int i = 0; i < 3; ++i)
        c.moved[i] = c.at[i] - c.before[i];
    int32_t fresh = int32_t(uint32_t(k.perSecond) * uint32_t(c.age)) / 1000 - c.given, alive = c.alive;
    c.given += fresh;
    if (c.off || (k.lasts && c.age > k.lasts))
        fresh = 0;
    Particle* p = at<Particle>(c.particles);
    for (int32_t i = 0; i < c.count && (fresh || alive); ++i, ++p)
    {
        if (p->age > 0)
        {
            --alive;
            if ((p->age += ms) > k.life)
                p->age = 0, --c.alive;
        }
        if (p->age > 0)
        {
            float* next = at<float>(s_next);
            for (int j = 0; j < 3; ++j)
            {
                p->speed[j] = (p->speed[j] + k.pull[j] * seconds) * left;
                next[j] = p->at[j] + p->speed[j] * seconds;
            }
            if (k.atWalls || k.effect)
                call(app, cpu, &sub_56ddfa, { cloud, c.particles + reg32(i) * reg32(sizeof(Particle)), s_next });
            memcpy(p->at, next, sizeof(p->at));
        }
        if (fresh && !p->age)
            call(app, cpu, &sub_56daeb, { cloud, reg32(i) }), --fresh;
    }
    cpu.eax = c.alive > 0 || !k.lasts || c.age < k.lasts;
    leave(cpu);
}

void sub_56e123(App* app, x86::CPU& cpu)        // the colours of a cloud's corners, which fade with the age
{
    UNLESS_NATIVE(sub_56e123)
    const Cloud& c = *pointer<Cloud>(cpu, 0);
    const Kind& k = *at<Kind>(c.kind + 0x108);
    const Particle* p = at<Particle>(c.particles);
    uint32_t* out = at<uint32_t>(c.colours);
    uint32_t colour;
    memcpy(&colour, k.colour, 4);
    for (int32_t i = 0; i < c.count; ++i, ++p)
    {
        if (!p->age)
            continue;
        if (k.coloursFade || k.alphaFades)
        {
            const double f = 1 - double(p->age) / k.life;
            uint8_t v[4];
            for (int j = 0; j < 4; ++j)
                v[j] = (j < 3 ? k.coloursFade : k.alphaFades) ? uint8_t(int32_t(f * k.colour[j])) : k.colour[j];
            memcpy(&colour, v, 4);
        }
        out[0] = out[1] = out[2] = out[3] = colour;
        out += 4;
    }
    leave(cpu);
}

void sub_56e21d(App* app, x86::CPU& cpu)        // the corners of a cloud's particles, as the camera sees them; returns how many
{
    enum : reg32 { View = 0x5d4240 };
    UNLESS_NATIVE(sub_56e21d)
    Cloud& c = *pointer<Cloud>(cpu, 0);
    const Kind& k = *at<Kind>(c.kind + 0x108);
    const float* view = at<float>(View);
    const Particle* p = at<Particle>(c.particles);
    float* out = at<float>(c.corners);
    float32x4_t least = vdupq_n_f32(0), most = least;
    bool any = false;
    const auto corner = [&](float x, float y, float z) { out[0] = x, out[1] = y, out[2] = z, out += 3; };
    for (int32_t i = 0; i < c.count; ++i, ++p)
    {
        if (!p->age)
            continue;
        const float part = float(p->age) / float(k.life), size = part * k.growth + k.size;
        const float32x4_t at = transform(view, p->at[0], p->at[1], p->at[2], 1);
        least = any ? vminq_f32(least, at) : at;
        most = any ? vmaxq_f32(most, at) : at;
        any = true;
        const float x = vgetq_lane_f32(at, 0), y = vgetq_lane_f32(at, 1), z = vgetq_lane_f32(at, 2);
        if (k.streaks)                          // from where it was a moment ago to where it is
        {
            const float t = -std::min(float(p->age) * 0.001f, k.tail);
            float from[3];
            for (int j = 0; j < 3; ++j)
                from[j] = (t * k.pull[j] * 0.5f + p->speed[j]) * t + p->at[j];
            const float32x4_t end = transform(view, from[0], from[1], from[2], 1);
            const float ex = vgetq_lane_f32(end, 0), ey = vgetq_lane_f32(end, 1), ez = vgetq_lane_f32(end, 2);
            const float scale = size / sqrtf(std::max((x - ex) * (x - ex) + (y - ey) * (y - ey), 0.001f)), dx = (x - ex) * scale, dy = (y - ey) * scale;
            corner(x + dy, y - dx, z);
            corner(x - dy, y + dx, z);
            corner(ex - dy, ey + dx, ez);
            corner(ex + dy, ey - dx, ez);
        }
        else if (k.turn == 0)
        {
            corner(x - size, y - size, z);
            corner(x + size, y - size, z);
            corner(x + size, y + size, z);
            corner(x - size, y + size, z);
        }
        else
        {
            const float angle = i & 1 ? -(part * k.turn) : part * k.turn, s = sinf(angle), o = cosf(angle);
            const float sum = (o + s) * size, difference = (o - s) * size;
            corner(x - difference, y - sum, z);
            corner(x + sum, y - difference, z);
            corner(x + difference, y + sum, z);
            corner(x - sum, y + difference, z);
        }
    }
    float b[4];
    if (any)
        vst1q_f32(b, least), memcpy(c.least, b, sizeof(c.least)), vst1q_f32(b, most), memcpy(c.most, b, sizeof(c.most));
    for (int j = 0; j < 3; ++j)
        c.least[j] -= k.growth + k.size, c.most[j] += k.growth + k.size;
    cpu.eax = reg32(out - at<float>(c.corners)) / 3;
    leave(cpu);
}

}
}

namespace cgame
{
void sub_6621b6_guest(port::native::App* app, x86::CPU& cpu);

namespace native
{
using namespace port::native;

void sub_6621b6(App* app, x86::CPU& cpu)        // turns a vector around an axis by degrees: the wheels of the cars
{
    UNLESS_NATIVE(sub_6621b6)
    float* v = pointer<float>(cpu, 0);
    float a[3];
    memcpy(a, at<float>(cpu.esp + 8), sizeof(a));
    const float angle = *at<float>(cpu.esp + 20) * 0.01745329238474369f, s = sinf(angle), c = cosf(angle);
    const float length = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    leave(cpu);
    if (length == 0)
        return;
    for (float& x : a)
        x /= length;
    const float x = v[0], y = v[1], z = v[2], along = (x * a[0] + y * a[1] + z * a[2]) * (1 - c);
    v[0] = x * c + a[0] * along + (y * a[2] - z * a[1]) * s;
    v[1] = y * c + a[1] * along + (z * a[0] - x * a[2]) * s;
    v[2] = z * c + a[2] * along + (x * a[1] - y * a[0]) * s;
}

}
}
