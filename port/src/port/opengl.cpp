// opengl32.dll for the Vita: the part of OpenGL 1.2 that rendererx86.dll uses, drawn with pf::gxm.
//
// The renderer is offered cube maps and no other extension (glGetString): one texture unit, no buffer objects, no texture
// combiners. It then draws each pass of a material on its own. All its geometry comes through glDrawRangeElements and
// glDrawElements with client arrays.
//
// The embedded fixed-function programs transform the positions, apply the texture matrix and multiply the texture with the
// vertex colour. Lighting and texture coordinate generation are done here, per vertex. The reflections of the cars, the only
// use of cube maps, go to the car program of NFS Underground, which works them out on the GPU (reflect).
// The vertices of models do not change (modelSurface): they are kept in memory of the GPU from their first draw on. Those that
// are lit, and the shadows, are worked out by other threads (Job).
// Fog is left out: the game only has it on the cars, from 0 to 800 metres, where it does not show.
// The stencil serves the shadows: volumes count up and down, then a rectangle darkens what is marked.
#include "opengl.h"
#include "blockcompress.h"
#include "pictures.h"
#include "neon.h"

#include <lib/heap.h>
#include <lib/library.h>
#include <lib/winapp.h>
#include <platform/config.h>
#include <platform/cores.h>
#include <platform/gxm.h>
#include <platform/log.h>
#include <platform/perf.h>
#include <platform/render.h>
#include <platform/sync.h>
#include <platform/time.h>
#include <winapi/wrapper.h>

#include <algorithm>
#include <arm_neon.h>
#include <atomic>
#include <malloc.h>
#include <cmath>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#define GL_ARGS win32::WinApplication* app, x86::CPU& cpu
#define GL_UNUSED RC_USE(app); RC_USE(cpu)

namespace gl
{

namespace render = pf::render;
using x86::reg32;
typedef win32::WinApplication App;

namespace
{

enum : uint32_t
{
    GL_TRIANGLES = 4, GL_TRIANGLE_STRIP = 5, GL_TRIANGLE_FAN = 6,
    GL_FRONT = 0x404, GL_CULL_FACE = 0xb44, GL_LIGHTING = 0xb50, GL_DEPTH_TEST = 0xb71, GL_NORMALIZE = 0xba1,
    GL_ALPHA_TEST = 0xbc0, GL_BLEND = 0xbe2, GL_TEXTURE_GEN_S = 0xc60, GL_TEXTURE_2D = 0xde1, GL_LIGHT0 = 0x4000,
    GL_UNSIGNED_SHORT = 0x1403, GL_RGB = 0x1907, GL_RGBA = 0x1908, GL_MODELVIEW = 0x1700, GL_PROJECTION = 0x1701, GL_TEXTURE = 0x1702,
    GL_VERTEX_ARRAY = 0x8074, GL_NORMAL_ARRAY = 0x8075, GL_COLOR_ARRAY = 0x8076, GL_TEXTURE_COORD_ARRAY = 0x8078
};
enum { CmpLessEqual = 4, CmpGreater = 5, CmpAlways = 8, MaxTextureSize = 1024, Lights = 8 };

struct Matrix { float m[16]; };             // column by column, as OpenGL has them
const Matrix Identity = { { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 } };

Matrix multiply(const Matrix& a, const Matrix& b)       // a * b
{
    Matrix r;
    product(a.m, b.m, r.m);
    return r;
}

struct Stack
{
    Matrix  top = Identity;
    std::vector<Matrix> below;
    bool    identity = true;
};

struct Texture
{
    render::TextureStorage* storage = nullptr;
    uint32_t    width = 0, height = 0, levels = 0;
    uint32_t    minFilter = 0x2702, magFilter = 0x2601;
    uint32_t    wrap[2] = { 0x2901, 0x2901 };
    bool        cube = false, alpha = false;
    float       strength = 0;                   // of a cube map: the mean of its alpha channel
    port::pictures::Job* job = nullptr;         // its picture is still being made
};

struct Array { bool on = false; int size = 4; uint32_t stride = 0; reg32 pointer = 0; };

struct Light { bool on = false; float ambient[4] = { 0, 0, 0, 1 }, diffuse[4] = { 0, 0, 0, 0 }, position[4] = { 0, 0, 1, 0 }, attenuation[3] = { 1, 0, 0 }; };

struct Vertex { float x, y, z; uint32_t colour; float u, v; };      // colour: 0xAARRGGBB

// ---- State ----

Stack           s_modelview, s_projection, s_texture;
Stack*          s_matrix = &s_modelview;
std::unordered_map<uint32_t, Texture> s_textures;
Texture*        s_bound = nullptr;
Texture*        s_cube = nullptr;
bool            s_cubing, s_fogging, s_stencilTest, s_stencilUsed;
uint32_t        s_stencilFunc = 0x207, s_stencilPass = 0x1e00;
bool            s_dump, s_dumping;              // the next frame, this frame
render::TextureStorage* s_white;
uint8_t         s_reflectLayout, s_shadowLayout;
float           s_fog[8];
bool            s_texturing, s_blend, s_alphaTest, s_cull, s_lighting, s_depthTest = false, s_normalize;
bool            s_generate[3];
uint32_t        s_generateMode[3] = { 0x2400, 0x2400, 0x2400 };
float           s_plane[3][4] = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 } };
uint32_t        s_blendSource = 1, s_blendTarget = 0, s_alphaFunc = 0x207, s_depthFunc = 0x201, s_cullFace = 0x405;
float           s_alphaReference;
bool            s_depthWrite = true;
uint8_t         s_colourMask = 0xf;
float           s_depthRange[2] = { 0, 1 }, s_clearColour[4], s_colour[4] = { 1, 1, 1, 1 };
int             s_viewport[4] = { 0, 0, 960, 544 }, s_scissor[4] = { 0, 0, 960, 544 };
bool            s_fenced;                       // a view in a part of the display, with the depth around it at 0 (clear)
int             s_rearView[4] = { -1, -1, -1, -1 };
float           s_materialAmbient[4] = { 0.2f, 0.2f, 0.2f, 1 }, s_materialDiffuse[4] = { 0.8f, 0.8f, 0.8f, 1 };
Light           s_lights[Lights];
Array           s_position, s_normal, s_colours, s_coordinates;
uint32_t        s_swapInterval;

const uint32_t  s_width = pf::gxm::DisplayWidth, s_height = pf::gxm::DisplayHeight;
render::DepthStorage* s_depth;
render::Frame*  s_frame;
uint8_t         s_layout, s_clearLayout;
Counters        s_counters;
uint32_t        s_counted;                      // frames, all of them
uint32_t        s_textureBytes, s_busyUs, s_mostBusyUs, s_late;     // late: frames that took longer than one of the display
uint32_t        s_partUs[PartCount], s_partCount[PartCount], s_partBytes[PartCount];   // of the frame being made
int             s_mainThread = -1;
bool            s_timed;                        // timing_log=on
uint32_t        s_mostBytes, s_mostDraws;       // of vertices, in one frame
uint32_t        s_resolveUs;                    // of the render thread
// Where the colours of the array come from when it is a model's (mixColours): the array or a fixed colour, for rgb and alpha.
struct Mix { bool on, rgb, alpha; float fixed[4]; } s_mix;
// The lights of the surface being drawn are chosen when a lit draw wants them (lightsOf).
struct LightsWanted { bool pending; float centre[3], radius; Matrix view; } s_wanted;
reg32           s_strings[4];


pf::gxm::Device& gpu() { return pf::gxm::Device::get(); }
template<class T> T* guest(reg32 address) { return reinterpret_cast<T*>(win32::g_guestBase + address); }

void settle(Texture& t);

// ---- Frames ----

void beginWork();

void openFrame(App* app, x86::CPU& cpu)
{
    if (s_frame)
        return;
    if (!s_depth && !(s_depth = gpu().createDepth(s_width, s_height, 1)))
        pf::fatal("opengl: no GPU memory for the depth surface");
    app->unlockContext(cpu);
    s_frame = gpu().beginFrame(s_width, s_height);
    app->lockContext(cpu);
    render::Frame& f = *s_frame;
    render::Scene& s = f.scenes[f.sceneCount++];
    memset(&s, 0, sizeof(s));
    s.target.depth = s_depth;
    s.width = uint16_t(s_width);
    s.height = uint16_t(s_height);
    s.clearDepth = 1.0f;
    s.depthCleared = true;
    s_depth->lastUse = f.index;
    s_stencilUsed = false;
    s_fenced = false;
    beginWork();
}

render::DrawCall* newCall()
{
    render::Frame& f = *s_frame;
    if (f.drawCount == f.drawCapacity)
    {
        LOG_ONCE("opengl: draw limit of a frame reached");
        return nullptr;
    }
    render::DrawCall& d = f.draws[f.drawCount++];
    f.scenes[0].drawCount = f.drawCount;
    memset(&d, 0, sizeof(d));
    d.state.colorMask = s_colourMask;
    d.state.cullMode = 1;
    return &d;
}

uint16_t viewport(const int* box, float minZ, float maxZ)
{
    const render::Viewport v = { float(box[0]), float(int(s_height) - box[1] - box[3]), float(box[2]), float(box[3]), minZ, maxZ };
    render::Frame& f = *s_frame;
    if (f.viewportCount && equal(&f.viewports[f.viewportCount - 1], &v, sizeof(v) / 4))
        return uint16_t(f.viewportCount - 1);
    if (f.viewportCount == f.viewportCapacity)
        return uint16_t(f.viewportCount - 1);
    f.viewports[f.viewportCount] = v;
    return uint16_t(f.viewportCount++);
}

// One draw that clears a box of the display (OpenGL window coordinates, from the bottom): the colour, the depth to depthTo and
// the stencil to 0.
void clearBox(const int* box, bool colour, bool depth, bool stencil, float depthTo)
{
    render::DrawCall* d = newCall();
    if (!d)
        return;
    d->state.layout = s_clearLayout;
    d->state.vertexProgram = render::VpClear;
    d->state.fragmentProgram = render::FpClear;
    d->state.primitive = render::PrimitiveFan;
    d->state.colorMask = colour ? s_colourMask : 0;
    d->state.depthEnable = d->state.depthWrite = depth ? 1 : 0;
    d->state.depthFunc = CmpAlways;
    d->state.stencil = stencil ? render::StencilClear : render::StencilOff;
    d->viewport = viewport(box, 0, depthTo);   // the quad lies at the far end of the depth range
    float* v = static_cast<float*>(render::allocateVertices(*s_frame, 48));
    float* c = render::allocateConstants(*s_frame, sizeof(render::ClearFragmentConstants) / 4, &d->fragmentConstants);
    if (!v || !c)
    {
        d->count = 0;
        return;
    }
    const float ex = 1.0f / box[2], ey = 1.0f / box[3];
    const float l = -1.0f - ex, r = 1.0f - ex, t = 1.0f + ey, b = -1.0f + ey;
    const float quad[12] = { l, t, 1, r, t, 1, r, b, 1, l, b, 1 };
    memcpy(v, quad, sizeof(quad));
    memset(c, 0, sizeof(render::ClearFragmentConstants));
    memcpy(reinterpret_cast<render::ClearFragmentConstants*>(c)->color, s_clearColour, 16);
    d->vertices = v;
    d->count = d->vertexCount = 4;
    d->vertexConstants = render::NoConstants;
}

void clear(bool colour, bool depth, bool stencil)
{
    const bool whole = s_scissor[0] <= 0 && s_scissor[1] <= 0 && s_scissor[2] >= int(s_width) && s_scissor[3] >= int(s_height);
    if (depth && !s_frame->drawCount && whole)
        depth = false;                          // the frame starts with a cleared depth surface
    stencil = stencil && s_stencilUsed;         // it is 0 until something counts
    if (!colour && !depth && !stencil)
        return;
    if (stencil)
        s_stencilUsed = false;
    clearBox(s_scissor, colour, depth, stencil, 1);
    // The Vita's GPU does not end a view at the edges of its viewport: a triangle that reaches beyond them is drawn beyond
    // them, and the window backwards of a race showed more than its frame (the emulator cuts at the edges). So when that view
    // begins, the depth around its box becomes 0, the nearest: nothing of the view that tests the
    // depth can be drawn there, and what does not test it tests it in its place (fence). What was around is finished; after
    // such a view only flat pictures follow. The shadows' volumes, which test the depth the other way, may mark the stencil
    // around the view, but what reads the stencil is fenced as well.
    // Tests: view_edges=off leaves this out; view_spill=<pixels> makes such views larger than their scissor box, so that the
    // emulator draws beyond the box as the Vita does.
    static const bool s_edges = pf::Config::getBool("view_edges", true);
    if (depth && !whole && s_edges && !memcmp(s_scissor, s_rearView, sizeof(s_rearView)))
    {
        const int x = s_scissor[0], y = s_scissor[1], w = s_scissor[2], h = s_scissor[3], across = int(s_width), high = int(s_height);
        const int around[4][4] = { { 0, 0, across, y }, { 0, y + h, across, high - y - h }, { 0, y, x, h }, { x + w, y, across - x - w, h } };
        for (const int* box : around)
            if (box[2] > 0 && box[3] > 0)
                clearBox(box, false, true, false, 0);
        s_fenced = true;
    }
}

// A draw that does not test the depth, in a view whose surroundings have depth 0 (clear): it tests it after all, at depth 0
// and without writing it, so that it passes where the depth is not 0, in the view, and nowhere around it.
void fence(render::DrawCall* d)
{
    if (!s_fenced || d->state.depthEnable)
        return;
    d->state.depthEnable = 1;
    d->state.depthWrite = 0;
    d->state.depthFunc = 6;                     // not equal
    d->viewport = viewport(s_viewport, 0, 0);
}

// ---- Vertices ----

inline uint32_t pack(float r, float g, float b, float a)
{
    const auto byte = [](float v) { return uint32_t(std::min(std::max(v, 0.0f), 1.0f) * 255.0f + 0.5f); };
    return byte(a) << 24 | byte(r) << 16 | byte(g) << 8 | byte(b);
}

// ---- Lighting ----

// The lights of OpenGL per vertex, four vertices at a time, in the space of the vertices: the modelview matrix turns, moves
// and perhaps scales evenly, so the lights can be brought to the vertices instead of the other way round. There is no specular
// term, which the renderer leaves at its default, none.
struct LightSet
{
    struct One { float at[3], constant, linear, quadratic, ambient[3], diffuse[3]; bool far, fades; } lights[Lights];
    float       fixed[3];
    uint32_t    alpha;
    int         count;
    bool        normalize;
};

// What 0x56ec8b of the renderer does for each surface, lit or not: of the lights of the scene the six that count most there.
void chooseLights()
{
    enum : reg32 { Count = 0x5d431c, First = 0x5d4320, Size = 0x30 };
    struct SceneLight { float position[4], inView[3], radius, colour[4]; };
    static_assert(sizeof(SceneLight) == Size, "light");
    if (!s_wanted.pending)
        return;
    s_wanted.pending = false;
    const float steepness = *guest<float>(0x59015c), offset = *guest<float>(0x590138), nearest = *guest<float>(0x590158);
    const SceneLight* all = guest<SceneLight>(First);
    float weights[6] = {};
    int chosen[6] = { -1, -1, -1, -1, -1, -1 };
    for (int i = 0, n = *guest<int>(Count); i < n; ++i)
    {
        const SceneLight& l = all[i];
        const float d[3] = { s_wanted.centre[0] - l.inView[0], s_wanted.centre[1] - l.inView[1], s_wanted.centre[2] - l.inView[2] };
        float distance = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (distance > s_wanted.radius + l.radius)
            continue;
        distance = std::max(distance - s_wanted.radius, nearest);
        const float weight = (1 / (distance * steepness / l.radius + offset) + 1 / ((2 * s_wanted.radius + distance) * steepness / l.radius + offset)) * offset;
        int slot = -1;
        float least = 1.0f;
        for (int k = 0; k < 6; ++k)
            if (weights[k] < weight && weights[k] < least)
                least = weights[k], slot = k;
        if (slot >= 0)
            weights[slot] = weight, chosen[slot] = i;
    }
    for (int k = 0; k < 6; ++k)
    {
        Light& to = s_lights[k];
        to.on = chosen[k] >= 0;
        if (!to.on)
            continue;
        const SceneLight& l = all[chosen[k]];
        const float* m = s_wanted.view.m;
        for (int i = 0; i < 4; ++i)
            to.position[i] = m[i] * l.position[0] + m[4 + i] * l.position[1] + m[8 + i] * l.position[2] + m[12 + i] * l.position[3];
        memcpy(to.ambient, l.colour, 16);
        memcpy(to.diffuse, l.colour, 16);
        to.attenuation[0] = 0.5f, to.attenuation[1] = steepness / l.radius, to.attenuation[2] = 0;
    }
}

void prepareLights(LightSet& set, const float* m)           // m: modelview
{
    chooseLights();
    const float square = m[0] * m[0] + m[1] * m[1] + m[2] * m[2], scale = sqrtf(square);
    set.count = 0;
    set.normalize = s_normalize;
    set.alpha = uint32_t(std::max(0.0f, std::min(1.0f, s_materialDiffuse[3])) * 255.0f + 0.5f) << 24;
    for (int i = 0; i < 3; ++i)
        set.fixed[i] = 0.2f * s_materialAmbient[i];         // the ambient light of the scene
    for (const Light& l : s_lights)
    {
        if (!l.on)
            continue;
        const bool far = l.position[3] == 0.0f, fades = !far && (l.attenuation[1] != 0 || l.attenuation[2] != 0);
        const float reach = far || fades ? 1.0f : 1.0f / l.attenuation[0];
        float strongest = 0;
        for (int i = 0; i < 3; ++i)
        {
            set.fixed[i] += fades ? 0 : reach * l.ambient[i] * s_materialAmbient[i];
            strongest = std::max(strongest, std::max(l.diffuse[i] * s_materialDiffuse[i], fades ? l.ambient[i] * s_materialAmbient[i] : 0.0f));
        }
        if (strongest <= 0)
            continue;
        LightSet::One& h = set.lights[set.count++];
        for (int i = 0; i < 3; ++i)
        {
            const float* axis = m + 4 * i;
            h.at[i] = (axis[0] * (l.position[0] - (far ? 0 : m[12])) + axis[1] * (l.position[1] - (far ? 0 : m[13])) + axis[2] * (l.position[2] - (far ? 0 : m[14]))) / square;
            h.ambient[i] = l.ambient[i] * s_materialAmbient[i];
            h.diffuse[i] = l.diffuse[i] * s_materialDiffuse[i] * reach;
        }
        if (far)
        {
            const float length = sqrtf(h.at[0] * h.at[0] + h.at[1] * h.at[1] + h.at[2] * h.at[2]);
            for (float& x : h.at)
                x = length > 0 ? x / length : 0;
        }
        h.constant = l.attenuation[0], h.linear = l.attenuation[1] * scale, h.quadratic = l.attenuation[2] * square;
        h.far = far, h.fades = fades;
    }
}

struct Source { const uint8_t* data; uint32_t stride; };

inline float32x4x3_t gather(const Source& from, uint32_t v, uint32_t count)     // x, y, z of up to four vertices
{
    if (from.stride == 12 && count == 4)
        return vld3q_f32(reinterpret_cast<const float*>(from.data + 12 * v));
    float lanes[3][4] = {};
    for (uint32_t j = 0; j < count; ++j)
        for (int k = 0; k < 3; ++k)
            lanes[k][j] = reinterpret_cast<const float*>(from.data + (v + j) * from.stride)[k];
    return float32x4x3_t{ { vld1q_f32(lanes[0]), vld1q_f32(lanes[1]), vld1q_f32(lanes[2]) } };
}

inline uint32x4_t byteOf(float32x4_t v)
{
    return vcvtq_u32_f32(vmlaq_f32(vdupq_n_f32(0.5f), vminq_f32(vmaxq_f32(v, vdupq_n_f32(0)), vdupq_n_f32(1)), vdupq_n_f32(255.0f)));
}

// Any thread: positions, lit colours and texture coordinates (0 without any), in the order they go to uncached memory.
void lightVertices(const LightSet& set, const Source& positions, const Source& normals, const Source& uv, uint32_t count, Vertex* out)
{
    const float32x4_t zero = vdupq_n_f32(0), small = vdupq_n_f32(1e-12f);
    const float32x4_t base[3] = { vdupq_n_f32(set.fixed[0]), vdupq_n_f32(set.fixed[1]), vdupq_n_f32(set.fixed[2]) };
    const uint32x4_t alpha = vdupq_n_u32(set.alpha);
    for (uint32_t v = 0; v < count; v += 4, out += 4)
    {
        const uint32_t here = std::min<uint32_t>(4, count - v);
        __builtin_prefetch(positions.data + (v + 12) * positions.stride);
        __builtin_prefetch(normals.data + (v + 12) * normals.stride);
        const float32x4x3_t p = gather(positions, v, here);
        float32x4x3_t n = gather(normals, v, here);
        if (set.normalize)
        {
            const float32x4_t length = vmlaq_f32(vmlaq_f32(vmulq_f32(n.val[0], n.val[0]), n.val[1], n.val[1]), n.val[2], n.val[2]);
            float32x4_t r = vrsqrteq_f32(vmaxq_f32(length, small));
            r = vmulq_f32(r, vrsqrtsq_f32(vmulq_f32(length, r), r));
            for (float32x4_t& x : n.val)
                x = vmulq_f32(x, r);
        }
        float32x4_t c[3] = { base[0], base[1], base[2] };
        for (const LightSet::One* h = set.lights, * end = h + set.count; h != end; ++h)
        {
            if (h->far)
            {
                const float32x4_t facing = vmaxq_f32(zero, vmlaq_n_f32(vmlaq_n_f32(vmulq_n_f32(n.val[0], h->at[0]), n.val[1], h->at[1]), n.val[2], h->at[2]));
                for (int k = 0; k < 3; ++k)
                    c[k] = vmlaq_n_f32(c[k], facing, h->diffuse[k]);
                continue;
            }
            const float32x4_t lx = vsubq_f32(vdupq_n_f32(h->at[0]), p.val[0]), ly = vsubq_f32(vdupq_n_f32(h->at[1]), p.val[1]), lz = vsubq_f32(vdupq_n_f32(h->at[2]), p.val[2]);
            const float32x4_t distance2 = vmaxq_f32(vmlaq_f32(vmlaq_f32(vmulq_f32(lx, lx), ly, ly), lz, lz), small);
            float32x4_t inverse = vrsqrteq_f32(distance2);
            inverse = vmulq_f32(inverse, vrsqrtsq_f32(vmulq_f32(distance2, inverse), inverse));
            float32x4_t facing = vmulq_f32(vmaxq_f32(zero, vmlaq_f32(vmlaq_f32(vmulq_f32(n.val[0], lx), n.val[1], ly), n.val[2], lz)), inverse);
            if (h->fades)
            {
                float32x4_t fade = vmlaq_n_f32(vdupq_n_f32(h->constant), vmulq_f32(distance2, inverse), h->linear);
                if (h->quadratic != 0)
                    fade = vmlaq_n_f32(fade, distance2, h->quadratic);
                float32x4_t reach = vrecpeq_f32(fade);
                reach = vmulq_f32(reach, vrecpsq_f32(fade, reach));
                facing = vmulq_f32(facing, reach);
                for (int k = 0; k < 3; ++k)
                    c[k] = vmlaq_n_f32(c[k], reach, h->ambient[k]);
            }
            for (int k = 0; k < 3; ++k)
                c[k] = vmlaq_n_f32(c[k], facing, h->diffuse[k]);
        }
        const uint32x4_t colour = vorrq_u32(vorrq_u32(alpha, vshlq_n_u32(byteOf(c[0]), 16)), vorrq_u32(vshlq_n_u32(byteOf(c[1]), 8), byteOf(c[2])));
        // x y z colour of each vertex.
        const float32x4x2_t xy = vtrnq_f32(p.val[0], p.val[1]), zc = vtrnq_f32(p.val[2], vreinterpretq_f32_u32(colour));
        const float32x4_t rows[4] = { vcombine_f32(vget_low_f32(xy.val[0]), vget_low_f32(zc.val[0])), vcombine_f32(vget_low_f32(xy.val[1]), vget_low_f32(zc.val[1])),
                                      vcombine_f32(vget_high_f32(xy.val[0]), vget_high_f32(zc.val[0])), vcombine_f32(vget_high_f32(xy.val[1]), vget_high_f32(zc.val[1])) };
        for (uint32_t j = 0; j < here; ++j)
        {
            vst1q_f32(&out[j].x, rows[j]);
            vst1_f32(&out[j].u, uv.data ? vld1_f32(reinterpret_cast<const float*>(uv.data + (v + j) * uv.stride)) : vdup_n_f32(0));
        }
    }
}

// Texture coordinates the renderer asks OpenGL to make: a sphere map (reflections) or the distance from two planes.
void generate(Vertex* out, uint32_t count)
{
    const float* m = s_modelview.top.m;
    const uint32_t positionStride = s_position.stride ? s_position.stride : 12, normalStride = s_normal.stride ? s_normal.stride : 12;
    for (int axis = 0; axis < 2; ++axis)
    {
        if (!s_generate[axis])
            continue;
        const uint8_t* position = guest<uint8_t>(s_position.pointer);
        if (s_generateMode[axis] == 0x2401)                  // GL_OBJECT_LINEAR
        {
            const float* e = s_plane[axis];
            for (uint32_t v = 0; v < count; ++v, position += positionStride)
            {
                const float* p = reinterpret_cast<const float*>(position);
                (axis ? out[v].v : out[v].u) = p[0] * e[0] + p[1] * e[1] + p[2] * e[2] + e[3];
            }
        }
        else if (s_generateMode[axis] == 0x2402)             // GL_SPHERE_MAP
        {
            const uint8_t* normals = guest<uint8_t>(s_normal.pointer);
            for (uint32_t v = 0; v < count; ++v, position += positionStride, normals += normalStride)
            {
                const float* p = reinterpret_cast<const float*>(position);
                const float* n = reinterpret_cast<const float*>(normals);
                float u[3] = { m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12], m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13],
                               m[2] * p[0] + m[6] * p[1] + m[10] * p[2] + m[14] };
                const float length = sqrtf(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]), scale = length > 0 ? 1 / length : 0;
                for (float& x : u)
                    x *= scale;
                const float e[3] = { m[0] * n[0] + m[4] * n[1] + m[8] * n[2], m[1] * n[0] + m[5] * n[1] + m[9] * n[2],
                                     m[2] * n[0] + m[6] * n[1] + m[10] * n[2] };
                const float twice = 2 * (e[0] * u[0] + e[1] * u[1] + e[2] * u[2]);
                const float r[3] = { u[0] - e[0] * twice, u[1] - e[1] * twice, u[2] - e[2] * twice };
                const float size = 2 * sqrtf(r[0] * r[0] + r[1] * r[1] + (r[2] + 1) * (r[2] + 1));
                (axis ? out[v].v : out[v].u) = size > 0 ? r[axis] / size + 0.5f : 0.5f;
            }
        }
        else
            LOG_ONCE("opengl: texture coordinates of mode 0x%x are not made", unsigned(s_generateMode[axis]));
    }
}

// ---- Models ----

// The arrays of a model stay as they are from loading to the next loading (forgetModels), so what is made of them is kept in
// memory of the GPU: vertices, and lists of indices. The renderer's struct of the surface it draws is at 0x5d49fc; modelSurface
// (fastrender.cpp) has marked those of models. Scratch arrays are in the renderer's own data, below the memory for blocks.
const reg32 Drawn = 0x5d49fc, FirstBlock = 0x700000;

bool ofModel(reg32 surface) { return (*guest<uint32_t>(surface) & (ModelSurface | 6)) == ModelSurface; }     // 2, 4: moves by itself

struct Kept { reg32 a, b, c; uint32_t count; void* data; };
const uint32_t KeptSlots = 8192, KeptChunk = 1024 * 1024, KeptMost = 32;
std::vector<Kept> s_kept;
std::vector<render::BufferStorage*> s_keptChunks;
uint32_t s_keptUsed, s_keptCount;

// The place for data under this key, with data null when it has to be made; null when there is no room.
Kept* kept(reg32 a, reg32 b, reg32 c, uint32_t count, uint32_t bytes, bool* fresh)
{
    if (s_kept.empty())
        s_kept.resize(KeptSlots);
    uint32_t i = (a * 2654435761u ^ b * 2246822519u ^ c * 3266489917u ^ count * 668265263u) >> 19;
    while (s_kept[i].data && (s_kept[i].a != a || s_kept[i].b != b || s_kept[i].c != c || s_kept[i].count != count))
        i = (i + 1) % KeptSlots;
    Kept& k = s_kept[i];
    *fresh = !k.data;
    if (k.data)
        return &k;
    bytes = (bytes + 15) & ~15u;
    if (s_keptCount > KeptSlots / 4 * 3 || bytes > KeptChunk)
        return nullptr;
    if (s_keptChunks.empty() || s_keptUsed + bytes > KeptChunk)
    {
        render::BufferStorage* chunk = s_keptChunks.size() < KeptMost ? gpu().createBuffer(KeptChunk) : nullptr;
        if (!chunk)
        {
            LOG_ONCE("opengl: no more room to keep models");
            return nullptr;
        }
        s_keptChunks.push_back(chunk);
        s_keptUsed = 0;
    }
    k = Kept{ a, b, c, count, static_cast<uint8_t*>(s_keptChunks.back()->data) + s_keptUsed };
    s_keptUsed += bytes;
    ++s_keptCount;
    return &k;
}

// Vertices of lit surfaces and of shadows, which other threads work out from the models: one on each of the cores 2 and 3 begins
// as soon as there is something, the render thread helps with what is left when it gets the frame, and waits for the last ones.
struct Job
{
    Source      positions, normals, uv;
    uint32_t    count;
    void*       out;
    int         lights;                         // -1: a shadow
    float       light[3];
};

const uint32_t MostJobs = 1024;
struct Work
{
    Job         jobs[MostJobs];
    LightSet    sets[MostJobs];
    std::atomic<uint32_t> given{0}, taken{0}, done{0};
    uint32_t    setCount = 0;
} s_works[4], * s_work = s_works;               // by the frame's index
std::atomic<Work*> s_current;
std::atomic<uint32_t> s_idle;
pf::Semaphore& jobsGiven() { static pf::Semaphore s_given("vertices", 0); return s_given; }

void extrude(const Job& job);

bool doJob(Work& work)                          // false: none left
{
    uint32_t i = work.taken.load(std::memory_order_relaxed);
    do
        if (i >= work.given.load(std::memory_order_acquire))
            return false;
    while (!work.taken.compare_exchange_weak(i, i + 1, std::memory_order_acquire));
    const Job& j = work.jobs[i];
    if (j.lights < 0)
        extrude(j);
    else
        lightVertices(work.sets[j.lights], j.positions, j.normals, j.uv, j.count, static_cast<Vertex*>(j.out));
    __sync_synchronize();
    work.done.fetch_add(1, std::memory_order_release);
    return true;
}

int vertexThread(void*)
{
    for (;;)
    {
        ++s_idle;
        jobsGiven().wait();
        --s_idle;
        while (Work* work = s_current.load(std::memory_order_acquire))
            if (!doJob(*work))
                break;
    }
    return 0;
}

void beginWork()
{
    static bool s_started;
    static const bool s_threaded = pf::Config::getBool("vertex_threads", true);
    if (!s_started && s_threaded)
        for (int mask : { int(pf::Thread::Cpu2), int(pf::Thread::Cpu3) })
            if (mask != pf::Thread::Cpu3 || pf::cores::hasCore3())
                (new pf::Thread("vertices", &vertexThread, nullptr, 110, 64 * 1024, mask))->start();
    s_started = true;
    s_current = nullptr;
    s_work = &s_works[s_frame->index % 4];      // long finished: there are three frames at most
    s_work->given = s_work->taken = s_work->done = 0;
    s_work->setCount = 0;
    if (s_threaded)
        s_current = s_work;
}

void give(const Job& job)                       // the caller has looked for room
{
    const uint32_t i = s_work->given.load(std::memory_order_relaxed);
    s_work->jobs[i] = job;
    s_work->given.store(i + 1, std::memory_order_release);
    if (!s_current.load(std::memory_order_relaxed))
        doJob(*s_work);                         // vertex_threads=off: here, to see what it costs
    if (s_idle.load(std::memory_order_relaxed))
        jobsGiven().post();
}

void resolve(render::Frame& frame)
{
    const uint32_t started = pf::perf::now();
    Work& work = *reinterpret_cast<Work*>(const_cast<uint32_t*>(frame.commands));
    while (doJob(work)) {}
    while (work.done.load(std::memory_order_acquire) < work.given.load(std::memory_order_relaxed))
        pf::sleepUs(50);
    s_resolveUs += pf::perf::now() - started;
}

Source source(const Array& a, uint32_t packed) { return Source{ guest<uint8_t>(a.pointer), a.stride ? a.stride : packed }; }

// The colours of the vertices that the program multiplies with the texture: the array's where the masks are 1, else the fixed ones.
struct Tint { float rgb, alpha, fixed[4]; };

// Colours come from the array where the bits of from are set, else from fixed (0xAARRGGBB).
void copyVertices(Vertex* out, uint32_t count, const Source& positions, const Source& uv, const Source& colours, uint32_t from, uint32_t fixed)
{
    const uint8_t* p = positions.data, * c = colours.data, * t = uv.data;
    const uint32_t colourStride = c ? colours.stride : 0, uvStride = t ? uv.stride : 0;
    for (uint32_t v = 0; v < count; ++v, ++out, p += positions.stride, c += colourStride, t += uvStride)
    {
        vst1_f32(&out->x, vld1_f32(reinterpret_cast<const float*>(p)));
        out->z = reinterpret_cast<const float*>(p)[2];
        uint32_t own = fixed;
        if (c)
        {
            memcpy(&own, c, 4);                                 // bytes r, g, b, a
            own = (((own & 0xff00ff00u) | (own & 0xff) << 16 | (own >> 16 & 0xff)) & from) | fixed;
        }
        out->colour = own;
        vst1_f32(&out->u, t ? vld1_f32(reinterpret_cast<const float*>(t)) : vdup_n_f32(0));
    }
}

const Vertex* buildVertices(uint32_t count, bool model, Tint& tint)
{
    const bool lit = s_lighting && s_normal.on, coloured = s_colours.on && !lit, mapped = s_coordinates.on && s_texturing,
               generated = s_texturing && (s_generate[0] || s_generate[1]);
    const Source positions = source(s_position, 12), uv = mapped ? source(s_coordinates, 4 * s_coordinates.size) : Source{ nullptr, 0 };
    tint = Tint{ 1, 1, { 1, 1, 1, 1 } };
    model = model && !generated && (!mapped || s_coordinates.pointer >= FirstBlock);
    bool fresh = true;
    Kept* k = nullptr;
    if (model && !lit && (!coloured || s_colours.pointer >= FirstBlock))
        k = kept(s_position.pointer, mapped ? s_coordinates.pointer : 0, coloured ? s_colours.pointer : 0, count, count * sizeof(Vertex), &fresh);
    if (k)
    {
        if (!coloured)
            tint.rgb = tint.alpha = 0, memcpy(tint.fixed, s_colour, 16);
        else if (s_mix.on)
            tint.rgb = s_mix.rgb, tint.alpha = s_mix.alpha, memcpy(tint.fixed, s_mix.fixed, 16);
        if (!fresh)
            return static_cast<const Vertex*>(k->data);
    }
    Vertex* out = static_cast<Vertex*>(k ? k->data : render::allocateVertices(*s_frame, count * sizeof(Vertex)));
    if (!out)
    {
        LOG_ONCE("opengl: vertex memory of a frame is full");
        return nullptr;
    }
    if (lit)
    {
        const Source normals = source(s_normal, 12);
        if (model && s_normal.pointer >= FirstBlock && s_work->given < MostJobs)
        {
            const uint32_t set = s_work->setCount++;
            prepareLights(s_work->sets[set], s_modelview.top.m);
            give(Job{ positions, normals, uv, count, out, int(set), {} });
        }
        else
        {
            LightSet set;
            prepareLights(set, s_modelview.top.m);
            lightVertices(set, positions, normals, uv, count, out);
        }
    }
    else
    {
        const Source colours = coloured ? source(s_colours, 4) : Source{ nullptr, 0 };
        uint32_t from = 0xffffffffu, fixed = 0;             // what of the array counts, and what comes instead
        if (!coloured)
            fixed = k ? 0xffffffffu : pack(s_colour[0], s_colour[1], s_colour[2], s_colour[3]);
        else if (!k && s_mix.on)
        {
            from = (s_mix.rgb ? 0xffffffu : 0) | (s_mix.alpha ? 0xff000000u : 0);
            fixed = pack(s_mix.fixed[0], s_mix.fixed[1], s_mix.fixed[2], s_mix.fixed[3]) & ~from;
        }
        copyVertices(out, count, positions, uv, colours, from, fixed);
    }
    if (generated)
        generate(out, count);
    return out;
}

// ---- Drawing ----

uint8_t blendFactor(uint32_t f) { return f < 2 ? uint8_t(f + 1) : uint8_t(f - 0x300 + 3); }
uint8_t address(uint32_t wrap) { return wrap == 0x2901 ? render::AddressWrap : render::AddressClamp; }

// A matrix of OpenGL for the device. Depth goes from -1..1 to 0..1, and the device takes pixel centres at integers, where
// OpenGL has them at halves. Row vectors times rows is the same memory as columns times column vectors.
Matrix deviceClip(const float* clip)
{
    const float w[4] = { -1.0f / std::max(1, s_viewport[2]), 1.0f / std::max(1, s_viewport[3]), 0.5f, 0 }, own[4] = { 1, 1, 0.5f, 1 };
    const float32x4_t byW = vld1q_f32(w), byOwn = vld1q_f32(own);
    const float32x4_t a = vld1q_f32(clip), b = vld1q_f32(clip + 4), c = vld1q_f32(clip + 8), d = vld1q_f32(clip + 12);
    const float32x4_t a1 = vmulq_f32(a, byOwn), b1 = vmulq_f32(b, byOwn), c1 = vmulq_f32(c, byOwn), d1 = vmulq_f32(d, byOwn);
    Matrix r;
    vst1q_f32(r.m, vmlaq_lane_f32(a1, byW, vget_high_f32(a), 1));
    vst1q_f32(r.m + 4, vmlaq_lane_f32(b1, byW, vget_high_f32(b), 1));
    vst1q_f32(r.m + 8, vmlaq_lane_f32(c1, byW, vget_high_f32(c), 1));
    vst1q_f32(r.m + 12, vmlaq_lane_f32(d1, byW, vget_high_f32(d), 1));
    return r;
}

Matrix clipMatrix() { return deviceClip(multiply(s_projection.top, s_modelview.top).m); }

const Tint Untinted = { 1, 1, { 1, 1, 1, 1 } };

uint32_t vertexConstants(const Matrix& clip, const Matrix& texture, const Tint& tint)
{
    static Matrix s_lastClip, s_lastTexture;
    static Tint s_lastTint;
    static uint32_t s_lastFrame, s_lastOffset;
    if (s_lastFrame == s_frame->index && equal(&s_lastClip, &clip, sizeof(Matrix) / 4) && equal(&s_lastTint, &tint, sizeof(Tint) / 4) && equal(&s_lastTexture, &texture, sizeof(Matrix) / 4))
        return s_lastOffset;
    uint32_t offset = render::NoConstants;
    float* memory = render::allocateConstants(*s_frame, sizeof(render::FixedVertexConstants) / 4, &offset);
    if (!memory)
        return offset;
    render::FixedVertexConstants& c = *reinterpret_cast<render::FixedVertexConstants*>(memory);
    memcpy(c.wvp, clip.m, sizeof(c.wvp));
    memset(c.screen, 0, sizeof(c.screen));
    memcpy(c.texMatrix, texture.m, sizeof(c.texMatrix));
    memset(c.texPad, 0, sizeof(c.texPad));                  // the input's missing components come as 0 and 1: (u, v, 0, 1)
    for (int i = 0; i < 4; ++i)
    {
        const float mask = i < 3 ? tint.rgb : tint.alpha;
        c.diffuseMask[i] = mask;
        c.factorMask[i] = 1.0f - mask;
        c.factor[i] = tint.fixed[i];
    }
    s_lastClip = clip;
    s_lastTexture = texture;
    s_lastTint = tint;
    s_lastFrame = s_frame->index;
    return s_lastOffset = offset;
}

uint32_t fragmentConstants(uint32_t func, float reference)      // of the alpha test, 0x207: none
{
    struct Known { uint32_t frame, func; float reference; uint32_t offset; };
    static Known s_known[4];
    static uint32_t s_next;
    for (const Known& k : s_known)
        if (k.frame == s_frame->index && k.func == func && (k.reference == reference || func == 0x207))
            return k.offset;
    uint32_t offset = render::NoConstants;
    float* memory = render::allocateConstants(*s_frame, sizeof(render::FixedFragmentConstants) / 4, &offset);
    if (!memory)
        return offset;
    render::FixedFragmentConstants& p = *reinterpret_cast<render::FixedFragmentConstants*>(memory);
    memset(&p, 0, sizeof(p));
    for (int i = 0; i < 4; ++i)
        p.textureMask[i] = p.scale[i] = 1.0f;
    const float step = 0.5f / 255;
    if (func == 0x204) p.alphaTest[0] = 1, p.alphaTest[1] = reference + step;           // greater
    else if (func == 0x206) p.alphaTest[0] = 1, p.alphaTest[1] = reference;             // greater or equal
    else if (func == 0x201) p.alphaTest[0] = -1, p.alphaTest[1] = -reference + step;    // less
    else if (func == 0x203) p.alphaTest[0] = -1, p.alphaTest[1] = -reference;           // less or equal
    else if (func != 0x207) LOG_ONCE("opengl: alpha test 0x%x is not done", unsigned(func));
    s_known[s_next++ % 4] = Known{ s_frame->index, func, reference, offset };
    return offset;
}

uint32_t fragmentConstants() { return fragmentConstants(s_alphaTest ? s_alphaFunc : 0x207, s_alphaReference); }

const uint16_t* copyIndices(reg32 from, uint32_t count, bool model)
{
    const uint16_t* source = guest<uint16_t>(from);
    bool fresh = true;
    Kept* k = model && from >= FirstBlock ? kept(from, 1, 0, count, count * 2, &fresh) : nullptr;
    if (!fresh)
        return static_cast<const uint16_t*>(k->data);
    uint16_t* out = static_cast<uint16_t*>(k ? k->data : render::allocateVertices(*s_frame, (count * 2 + 3) & ~3u));
    if (out)
        memcpy(out, source, count * 2);
    return out;
}

void bind(render::DrawCall* d, int unit, const Texture& t)
{
    d->state.textures[unit] = t.storage;
    t.storage->lastUse = s_frame->index;
    render::Sampler& sampler = d->state.samplers[unit];
    sampler.addressU = t.cube ? uint8_t(render::AddressClamp) : address(t.wrap[0]);
    sampler.addressV = t.cube ? uint8_t(render::AddressClamp) : address(t.wrap[1]);
    sampler.filter = uint8_t((t.minFilter & 1 ? 1 : 0) | (t.magFilter & 1 ? 2 : 0));
    sampler.mip = t.minFilter < 0x2700 || t.levels < 2 ? render::MipNone : t.minFilter & 2 ? render::MipLinear : render::MipPoint;
}

// A pass "tex cubemap, texsrc reflectionmap, alphasrc dot3 1.0 0.2, blendfunc blend", which all 70 materials with a cube map
// have: the colour of the reflection over what is there, the weight 1 at the edges and 0.2 where the surface faces the eye,
// times the alpha of the map. The map's colours have been multiplied with its alpha (image); what is there is dimmed by the
// mean of the alpha, as the program does not look at it.
// The car program makes 2 * d.rgb + 2 * d.a * (specular + 2 * cube * 2 * minimum), with d the first texture (white here) times
// its own light: no light but an alpha of half the weight, and a minimum of a quarter, give weight * cube.
struct Reflected { float position[3], normal[3], uv[2]; };

const void* reflectedVertices(reg32 positions, uint32_t positionStride, reg32 normals, uint32_t normalStride, uint32_t count, bool model)
{
    bool fresh = true;
    Kept* k = model && normals >= FirstBlock ? kept(positions, normals, 1, count, count * sizeof(Reflected), &fresh) : nullptr;
    Reflected* out = static_cast<Reflected*>(k ? k->data : render::allocateVertices(*s_frame, count * sizeof(Reflected)));
    const uint8_t* position = guest<uint8_t>(positions);
    const uint8_t* normal = guest<uint8_t>(normals);
    for (uint32_t v = 0; out && fresh && v < count; ++v, position += positionStride, normal += normalStride)
    {
        memcpy(out[v].position, position, 12);
        memcpy(out[v].normal, normal, 12);
        out[v].uv[0] = out[v].uv[1] = 0;
    }
    return out;
}

struct Offsets { uint32_t vertex, fragment; };

Offsets reflectionConstants(const Matrix& clip, const float* turning, const float* m, const Texture& cube)     // m: modelview
{
    Offsets to = { render::NoConstants, render::NoConstants };
    float* vertexMemory = render::allocateConstants(*s_frame, sizeof(render::CarVertexConstants) / 4, &to.vertex);
    float* fragmentMemory = render::allocateConstants(*s_frame, sizeof(render::CarFragmentConstants) / 4, &to.fragment);
    if (!vertexMemory || !fragmentMemory)
        return Offsets{ render::NoConstants, render::NoConstants };
    render::CarVertexConstants& c = *reinterpret_cast<render::CarVertexConstants*>(vertexMemory);
    memset(&c, 0, sizeof(c));
    Matrix turn, modelview;
    memcpy(turn.m, turning, 64);
    memcpy(modelview.m, m, 64);
    turn = multiply(turn, modelview);
    memcpy(c.wvp, clip.m, sizeof(c.wvp));
    memcpy(c.worldView, turn.m, sizeof(c.worldView));       // turns the reflected ray into the directions of the cube map
    for (int i = 0; i < 3; ++i)                             // the eye in the space of the vertices; the matrix only turns and moves
        c.localEyePos[i] = -(m[4 * i] * m[12] + m[4 * i + 1] * m[13] + m[4 * i + 2] * m[14]);
    const float strength = std::max(0.01f, cube.strength);
    c.diffuseMin[3] = strength;
    c.diffuseRange[3] = -0.8f * strength;
    render::CarFragmentConstants& f = *reinterpret_cast<render::CarFragmentConstants*>(fragmentMemory);
    memset(&f, 0, sizeof(f));
    f.envmapMin[0] = f.envmapMin[1] = f.envmapMin[2] = 0.25f / strength;
    return to;
}

void reflect(render::DrawCall* d, const void* vertices, const Offsets& constants, const Texture& cube)
{
    d->state.vertexProgram = render::VpCar;
    d->state.fragmentProgram = render::FpCar;
    d->state.layout = s_reflectLayout;
    d->state.textures[0] = s_white;
    s_white->lastUse = s_frame->index;
    bind(d, 1, cube);
    d->state.alphaTest = 0;
    d->state.blendEnable = 1;
    d->state.srcBlend = 2;                                  // one: the program has multiplied with the weight already
    d->state.dstBlend = 6;
    d->vertexConstants = constants.vertex;
    d->fragmentConstants = constants.fragment;
    d->vertices = vertices;
}

// Any thread: the vertices of a part, those that face away from the light pushed 20 metres along its rays.
void extrude(const Job& job)
{
    const float Back = 20.0f, Front = 0.1f;                 // r_shadowoffsetback, r_shadowoffsetfront
    const float32x4_t back = vdupq_n_f32(Back), front = vdupq_n_f32(Front);
    const float* position = reinterpret_cast<const float*>(job.positions.data), * normal = reinterpret_cast<const float*>(job.normals.data);
    float* out = static_cast<float*>(job.out);
    for (uint32_t v = 0; v < job.count; v += 4, position += 12, normal += 12, out += 12)
    {
        float32x4x3_t p, n;
        __builtin_prefetch(position + 36);
        __builtin_prefetch(normal + 36);
        if (v + 4 <= job.count)
            p = vld3q_f32(position), n = vld3q_f32(normal);
        else
        {
            float lanes[2][12] = {};
            memcpy(lanes[0], position, (job.count - v) * 12);
            memcpy(lanes[1], normal, (job.count - v) * 12);
            p = vld3q_f32(lanes[0]), n = vld3q_f32(lanes[1]);
        }
        const float32x4_t x = vsubq_f32(p.val[0], vdupq_n_f32(job.light[0])), y = vsubq_f32(p.val[1], vdupq_n_f32(job.light[1])), z = vsubq_f32(p.val[2], vdupq_n_f32(job.light[2]));
        const float32x4_t square = vmlaq_f32(vmlaq_f32(vmulq_f32(x, x), y, y), z, z);
        float32x4_t inverse = vrsqrteq_f32(square);
        inverse = vmulq_f32(inverse, vrsqrtsq_f32(vmulq_f32(square, inverse), inverse));
        const float32x4_t away = vmlaq_f32(vmlaq_f32(vmulq_f32(x, n.val[0]), y, n.val[1]), z, n.val[2]);
        const float32x4_t by = vmulq_f32(inverse, vbslq_f32(less(vdupq_n_f32(0), away), back, front));
        p.val[0] = vmlaq_f32(p.val[0], x, by), p.val[1] = vmlaq_f32(p.val[1], y, by), p.val[2] = vmlaq_f32(p.val[2], z, by);
        vst3q_f32(out, p);
    }
}

// What 0x57237d of the renderer does for one part of a car: push the side away from the light along its rays and count where
// the resulting body is behind the picture's surface. The bodies have some 10,000 vertices per car, so the original took most
// of the frame, also for cars behind a hill. Here only those near the camera have a shadow.
// False: not a plain part, the original has to do it.
bool shadow(App* app, x86::CPU& cpu)
{
    enum : reg32 { Part = 0x5d4920, Light = 0x5d4330, ToObject = 0x5d4280 };
    struct Surface { uint32_t flags, vertices, indices, unused; reg32 positions, normals; } part;      // of 0x37 words
    static_assert(sizeof(Surface) == 24, "surface");
    const float Reach = 40.0f;
    memcpy(&part, guest<uint8_t>(Part), sizeof(part));
    const reg32 list = *guest<reg32>(Part + 0x3c), strip = *guest<reg32>(Part + 0x40);
    const uint32_t stripCount = *guest<uint32_t>(Part + 0x44);
    if ((part.flags & 6) || !part.positions || !part.normals || !list)
        return false;
    const float* m = s_modelview.top.m;
    if (!part.vertices || !part.indices || m[12] * m[12] + m[13] * m[13] + m[14] * m[14] > Reach * Reach)
        return true;
    const bool model = ofModel(Part) && part.positions >= FirstBlock && part.normals >= FirstBlock;
    openFrame(app, cpu);
    const uint32_t count = strip ? stripCount : part.indices, vertices = part.vertices;
    const uint16_t* indices = copyIndices(strip ? strip : list, count, model);
    float* out = static_cast<float*>(render::allocateVertices(*s_frame, (vertices + 3) * 12));
    if (!indices || !out)
        return true;
    const float* l = guest<float>(Light), * t = guest<float>(ToObject);
    Job job = { { guest<uint8_t>(part.positions), 12 }, { guest<uint8_t>(part.normals), 12 }, {}, vertices, out, -1, {} };
    for (int i = 0; i < 3; ++i)
        job.light[i] = l[0] * t[i] + l[1] * t[4 + i] + l[2] * t[8 + i] + t[12 + i];
    if (model && s_work->given < MostJobs)
        give(job);
    else
        extrude(job);
    const uint32_t vertexMemory = vertexConstants(clipMatrix(), s_texture.top, Untinted), fragmentMemory = fragmentConstants();
    const uint16_t view = viewport(s_viewport, 0, 1);
    for (int side = 0; side < 2; ++side)
    {
        render::DrawCall* d = newCall();
        if (!d)
            break;
        d->state.vertexProgram = render::VpFixed;
        d->state.fragmentProgram = render::FpFixedColor;
        d->state.layout = s_shadowLayout;
        d->state.primitive = strip ? render::PrimitiveStrip : render::PrimitiveTriangles;
        d->state.colorMask = 0;
        d->state.depthEnable = 1;
        d->state.depthFunc = CmpGreater;
        d->state.cullMode = side ? 2 : 3;                   // first the far sides, then the near ones
        d->state.stencil = side ? render::StencilDown : render::StencilUp;
        d->vertexConstants = vertexMemory;
        d->fragmentConstants = fragmentMemory;
        d->vertices = out;
        d->indices = indices;
        d->count = count;
        d->vertexCount = vertices;
        d->viewport = view;
    }
    s_stencilUsed = true;
    s_counters.draws += 2;
    s_counters.vertices += vertices;
    s_counters.triangles += strip ? 2 * (count - 2) : 2 * count / 3;
    return true;
}

void stencil(render::DrawCall* d)
{
    if (!s_stencilTest)
        return;
    // Increase and decrease, with and without wrapping. The value the count starts from does not matter here.
    d->state.stencil = s_stencilPass == 0x1e02 || s_stencilPass == 0x8507 ? render::StencilUp : s_stencilPass == 0x1e03 || s_stencilPass == 0x8508 ? render::StencilDown
                     : s_stencilFunc == 0x205 ? render::StencilMarked : render::StencilOff;
    s_stencilUsed |= s_stencilPass != 0x1e00;
}

void draw(App* app, x86::CPU& cpu, uint32_t mode, uint32_t vertices, uint32_t count, uint32_t type, reg32 indices)
{
    if (!count || !s_position.on || type != GL_UNSIGNED_SHORT || mode < GL_TRIANGLES || mode > GL_TRIANGLE_FAN)
        return;
    const bool model = vertices && s_position.pointer >= FirstBlock && s_position.pointer == *guest<reg32>(Drawn + 0x10) && ofModel(Drawn);
    if (((s_position.pointer | s_position.stride | (s_normal.on ? s_normal.pointer | s_normal.stride : 0) | (s_coordinates.on ? s_coordinates.pointer | s_coordinates.stride : 0)) & 3) || (indices & 1))
        LOG_ONCE("opengl: vertex data that is not aligned. The Vita may stop here, the emulator does not");
    openFrame(app, cpu);
    if (s_texturing && s_bound)
        settle(*s_bound);
    if (!vertices)
    {
        const uint16_t* source = guest<uint16_t>(indices);
        for (uint32_t i = 0; i < count; ++i)
            vertices = std::max<uint32_t>(vertices, source[i] + 1u);
    }
    const uint16_t* list = copyIndices(indices, count, model);
    const bool reflecting = s_cubing && s_cube && s_cube->storage && s_normal.on;
    Tint tint;
    const void* v;
    Offsets reflection = {};
    if (reflecting)
    {
        v = reflectedVertices(s_position.pointer, s_position.stride ? s_position.stride : 12, s_normal.pointer, s_normal.stride ? s_normal.stride : 12, vertices, model);
        reflection = reflectionConstants(clipMatrix(), s_texture.top.m, s_modelview.top.m, *s_cube);
        if (reflection.vertex == render::NoConstants)
            return;
    }
    else
        v = buildVertices(vertices, model, tint);
    if (s_dumping && s_lighting)
        for (const Light& l : s_lights)
            if (l.on)
                pf::logInfo("  light at %.2f %.2f %.2f %.0f, ambient %.2f, diffuse %.2f %.2f %.2f, fading %.3f %.4f %.5f", l.position[0], l.position[1], l.position[2], l.position[3],
                            l.ambient[0], l.diffuse[0], l.diffuse[1], l.diffuse[2], l.attenuation[0], l.attenuation[1], l.attenuation[2]);
    if (s_dumping)
        pf::logInfo("draw %u: %u indices, %u vertices, texture %s %ux%u, cube %d, blend %d %x %x, lit %d, normals %d colours %d coordinates %d, texgen %d %x, fog %d, alpha test %d %.2f, alpha %d, depth %d write %d, colour %.2f %.2f %.2f %.2f",
                    unsigned(s_frame->drawCount), unsigned(count), unsigned(vertices), !s_texturing ? "off" : s_bound && s_bound->storage ? "on" : "none",
                    unsigned(s_bound ? s_bound->width : 0), unsigned(s_bound ? s_bound->height : 0), s_cubing, s_blend, unsigned(s_blendSource), unsigned(s_blendTarget), s_lighting,
                    s_normal.on, s_colours.on, s_coordinates.on, s_generate[0], unsigned(s_generateMode[0]), s_fogging, s_alphaTest, s_alphaReference, s_bound && s_bound->alpha, s_depthTest, s_depthWrite, s_colour[0], s_colour[1], s_colour[2], s_colour[3]);
    if (!list || !v)
        return;
    const bool textured = s_texturing && s_bound && s_bound->storage;
    render::DrawCall* d = newCall();
    if (!d)
        return;
    d->state.vertexProgram = render::VpFixed;
    d->state.fragmentProgram = textured ? render::FpFixedTexture : render::FpFixedColor;
    d->state.layout = s_layout;
    d->state.primitive = mode == GL_TRIANGLES ? render::PrimitiveTriangles : mode == GL_TRIANGLE_STRIP ? render::PrimitiveStrip
                                                                                                       : render::PrimitiveFan;
    if (textured && !reflecting)
        bind(d, 0, *s_bound);
    if (s_blend)
    {
        d->state.blendEnable = 1;
        d->state.srcBlend = blendFactor(s_blendSource);
        d->state.dstBlend = blendFactor(s_blendTarget);
    }
    d->state.alphaTest = s_alphaTest && s_alphaFunc != 0x207;
    d->state.depthEnable = s_depthTest;
    d->state.depthWrite = s_depthTest && s_depthWrite;
    stencil(d);
    d->state.depthFunc = uint8_t(s_depthFunc - 0x200 + 1);
    d->state.cullMode = !s_cull ? 1 : s_cullFace == GL_FRONT ? 3 : 2;
    if (reflecting)
        reflect(d, v, reflection, *s_cube);
    else
    {
        d->vertexConstants = vertexConstants(clipMatrix(), s_texture.top, tint);
        d->fragmentConstants = fragmentConstants();
        d->vertices = v;
    }
    d->indices = list;
    d->count = count;
    d->vertexCount = vertices;
    d->viewport = viewport(s_viewport, s_depthRange[0], s_depthRange[1]);
    fence(d);
    ++s_counters.draws;
    s_counters.triangles += mode == GL_TRIANGLES ? count / 3 : count - 2;
    s_counters.vertices += vertices;
}

// ---- Surfaces of the renderer (surfaces.cpp) ----

// Constants that the surfaces of one object share in a frame: for colours from the vertices, for white, and for reflections.
struct Placed { uint32_t frame; uint32_t vertex[2]; Offsets reflection; const Texture* cube; };
const uint32_t MostPlaces = 2048;
Placed s_placed[MostPlaces];

std::vector<Texture*> s_numbered;               // some of s_textures, by number

Texture* textureOf(uint32_t number)
{
    if (number < s_numbered.size() && s_numbered[number])
        return s_numbered[number];
    const auto it = s_textures.find(number);
    if (it == s_textures.end())
        return nullptr;
    if (number < 4096)
    {
        if (number >= s_numbered.size())
            s_numbered.resize(number + 1);
        s_numbered[number] = &it->second;
    }
    return &it->second;
}

const Vertex* litVertices(const Surface& s, const Pass& p, const float* modelview)
{
    Vertex* out = static_cast<Vertex*>(render::allocateVertices(*s_frame, s.vertices * sizeof(Vertex)));
    if (!out)
        return nullptr;
    const Source positions = { guest<uint8_t>(s.positions), 12 }, normals = { guest<uint8_t>(s.normals), 12 },
                 uv = { p.coordinates ? guest<uint8_t>(p.coordinates) : nullptr, 8 };
    if (s_work->given < MostJobs)
    {
        const uint32_t set = s_work->setCount++;
        prepareLights(s_work->sets[set], modelview);
        give(Job{ positions, normals, uv, s.vertices, out, int(set), {} });
    }
    else
    {
        LightSet set;
        prepareLights(set, modelview);
        lightVertices(set, positions, normals, uv, s.vertices, out);
    }
    return out;
}

const Vertex* colouredVertices(const Surface& s, const Pass& p, Tint& tint)
{
    const Source positions = { guest<uint8_t>(s.positions), 12 }, uv = { p.coordinates ? guest<uint8_t>(p.coordinates) : nullptr, 8 },
                 colours = { p.colours ? guest<uint8_t>(p.colours) : nullptr, 4 };
    if (s.model && (!p.coordinates || p.coordinates >= FirstBlock) && (!p.colours || p.colours >= FirstBlock))
    {
        bool fresh;
        if (Kept* k = kept(s.positions, p.coordinates, p.colours, s.vertices, s.vertices * sizeof(Vertex), &fresh))
        {
            tint.rgb = p.rgb, tint.alpha = p.alpha;
            memcpy(tint.fixed, p.fixed, 16);
            if (fresh)
                copyVertices(static_cast<Vertex*>(k->data), s.vertices, positions, uv, colours, 0xffffffffu, p.colours ? 0 : 0xffffffffu);
            return static_cast<const Vertex*>(k->data);
        }
    }
    Vertex* out = static_cast<Vertex*>(render::allocateVertices(*s_frame, s.vertices * sizeof(Vertex)));
    if (!out)
        return nullptr;
    const uint32_t from = (p.rgb ? 0xffffffu : 0) | (p.alpha ? 0xff000000u : 0);
    tint = Untinted;
    copyVertices(out, s.vertices, positions, uv, from ? colours : Source{ nullptr, 0 }, from, from == 0xffffffffu ? 0 : pack(p.fixed[0], p.fixed[1], p.fixed[2], p.fixed[3]) & ~from);
    return out;
}

// ---- Textures ----

bool create(Texture& t, pf::texture::Format format, uint32_t width, uint32_t height, uint32_t levels, bool cube)
{
    if (t.storage && t.width == width && t.height == height && t.levels == levels && t.storage->desc.format == format)
        return true;
    if (t.storage)
    {
        s_textureBytes -= pf::texture::totalBytes(t.storage->desc.format, t.width, t.height, t.levels, t.cube);
        gpu().release(t.storage);
    }
    const render::TextureDesc desc = { format, uint8_t(levels), cube, false, uint16_t(width), uint16_t(height) };
    t.storage = gpu().createTexture(desc);
    t.width = width;
    t.height = height;
    t.levels = levels;
    t.cube = cube;
    if (!t.storage)
    {
        pf::logError("opengl: no GPU memory for a %ux%u texture", unsigned(width), unsigned(height));
        return false;
    }
    s_textureBytes += pf::texture::totalBytes(format, width, height, levels, cube);
    return true;
}

// Textures whose pictures other threads make (pictures.h). Who draws with one settles it first; the others are settled
// when they are ready, at the next picture or frame.
std::vector<uint32_t> s_pending;
const port::pictures::Request* s_expected;      // the next glTexImage2D stands for this picture

void settle(Texture& t)
{
    if (!t.job)
        return;
    const uint32_t started = s_timed ? pf::perf::now() : 0;
    const bool waits = s_timed && !port::pictures::ready(t.job);
    if (port::pictures::Picture* p = port::pictures::finish(t.job))
    {
        const uint32_t made = s_timed ? pf::perf::now() : 0;
        if (waits)
            addPart(PartPictures, made - started);
        const pf::texture::Format format = !p->compressed ? pf::texture::FormatARGB8888 : p->alpha ? pf::texture::FormatBC2 : pf::texture::FormatBC1;
        t.alpha = p->alpha;
        uint32_t bytes = 0;
        if (p->storage)                                 // already in GPU memory
        {
            if (t.storage)
            {
                s_textureBytes -= pf::texture::totalBytes(t.storage->desc.format, t.width, t.height, t.levels, t.cube);
                gpu().release(t.storage);
            }
            t.storage = p->storage, p->storage = nullptr;
            t.width = p->width, t.height = p->height, t.levels = p->count, t.cube = false;
            s_textureBytes += pf::texture::totalBytes(format, t.width, t.height, t.levels, false);
        }
        else if (create(t, format, p->width, p->height, p->count, false))
            for (uint32_t i = 0; i < p->count; ++i)
            {
                gpu().writeTexture(t.storage, 0, i, p->levels[i].data.get(), pf::texture::levelPitch(format, t.width, i));
                bytes += p->levels[i].size;
            }
        if (s_timed)
            addPart(PartUploads, pf::perf::now() - made, bytes);
    }
    else
        pf::logError("opengl: a picture could not be read");
    port::pictures::drop(t.job);
    t.job = nullptr;
}

void settleReady()
{
    port::pictures::releaseDropped();
    for (size_t i = 0; i < s_pending.size(); )
    {
        const auto it = s_textures.find(s_pending[i]);
        const bool there = it != s_textures.end() && it->second.job;
        if (there && !port::pictures::ready(it->second.job))
        {
            ++i;
            continue;
        }
        if (there)
            settle(it->second);
        s_pending[i] = s_pending.back();
        s_pending.pop_back();
    }
}

void image(uint32_t target, uint32_t level, uint32_t width, uint32_t height, uint32_t format, reg32 pixels)
{
    const bool cube = target != GL_TEXTURE_2D;
    Texture* bound = cube ? s_cube : s_bound;
    if (!bound || !pixels)
        return;
    Texture& t = *bound;
    if (t.job)
        port::pictures::drop(t.job), t.job = nullptr;
    if (s_expected && !cube)
    {
        port::pictures::Request r = *s_expected;
        r.copies = t.minFilter >= 0x2700;
        r.largest = MaxTextureSize;
        s_expected = nullptr;
        t.job = port::pictures::begin(r);
        for (const auto& e : s_textures)
            if (&e.second == &t)
                s_pending.push_back(e.first);
        return;
    }
    const uint32_t face = cube ? target - 0x8515 : 0;
    struct Timed
    {
        uint32_t started = s_timed ? pf::perf::now() : 0, bytes;
        ~Timed() { if (s_timed) addPart(PartUploads, pf::perf::now() - started, bytes); }
    } timed;
    timed.bytes = width * height * 4;
    static std::vector<uint32_t> s_pixels;
    s_pixels.resize(width * height);
    const uint8_t* p = guest<uint8_t>(pixels);
    uint32_t* o = s_pixels.data();
    uint32_t n = width * height;
    uint8x8_t least = vdup_n_u8(255);
    uint8_t lowest = 255;
    if (format == GL_RGB)
        for (; n; --n, p += 3)
            *o++ = 0xff000000u | uint32_t(p[0]) << 16 | uint32_t(p[1]) << 8 | p[2];
    else
    {
        for (; n >= 8; n -= 8, p += 32, o += 8)
        {
            uint8x8x4_t q = vld4_u8(p);
            least = vmin_u8(least, q.val[3]);
            std::swap(q.val[0], q.val[2]);
            vst4_u8(reinterpret_cast<uint8_t*>(o), q);
        }
        for (; n; --n, p += 4)
        {
            lowest = std::min(lowest, p[3]);
            *o++ = uint32_t(p[3]) << 24 | uint32_t(p[0]) << 16 | uint32_t(p[1]) << 8 | p[2];
        }
        uint8_t lanes[8];
        vst1_u8(lanes, least);
        for (uint8_t v : lanes)
            lowest = std::min(lowest, v);
    }
    if (level == 0 && face == 0)
    {
        uint32_t levels = 1;
        if (t.minFilter >= 0x2700)
            while ((width | height) >> levels)
                ++levels;
        // Pictures of the menus and the display have no smaller copies; those stay as they are.
        const bool small = cube || levels == 1 || width < 8 || height < 8, alpha = lowest < 255;
        const pf::texture::Format wanted = small ? pf::texture::FormatARGB8888 : alpha ? pf::texture::FormatBC2 : pf::texture::FormatBC1;
        t.alpha = alpha;
        if (!create(t, wanted, width, height, levels, cube))
            return;
    }
    if (!t.storage || level >= t.levels)
        return;
    if (cube)
    {
        uint64_t sum = 0;
        for (uint32_t& c : s_pixels)
        {
            const uint32_t a = c >> 24;
            sum += a;
            c = a << 24 | ((c >> 16 & 255) * a / 255) << 16 | ((c >> 8 & 255) * a / 255) << 8 | (c & 255) * a / 255;
        }
        if (level == 0)
            t.strength = (t.strength * float(face) + float(sum) / float(255 * s_pixels.size())) / float(face + 1);
    }
    if (t.storage->desc.format == pf::texture::FormatARGB8888)
    {
        gpu().writeTexture(t.storage, face, level, s_pixels.data(), width * 4);
        return;
    }
    static std::vector<uint8_t> s_blocks;
    s_blocks.resize(port::compressedBytes(width, height, t.alpha));
    port::compress(s_pixels.data(), width, height, t.alpha, s_blocks.data());
    gpu().writeTexture(t.storage, face, level, s_blocks.data(), pf::texture::levelPitch(t.storage->desc.format, t.width, level));
}

bool* capability(uint32_t cap)
{
    static bool s_other;
    switch (cap)
    {
    case GL_CULL_FACE: return &s_cull;
    case GL_LIGHTING: return &s_lighting;
    case GL_DEPTH_TEST: return &s_depthTest;
    case GL_NORMALIZE: return &s_normalize;
    case GL_ALPHA_TEST: return &s_alphaTest;
    case GL_BLEND: return &s_blend;
    case GL_TEXTURE_2D: return &s_texturing;
    case 0x8513: return &s_cubing;
    case 0xb60: return &s_fogging;
    case 0xb90: return &s_stencilTest;
    case GL_TEXTURE_GEN_S: case GL_TEXTURE_GEN_S + 1: case GL_TEXTURE_GEN_S + 2: return &s_generate[cap - GL_TEXTURE_GEN_S];
    default: break;
    }
    return cap >= GL_LIGHT0 && cap < GL_LIGHT0 + Lights ? &s_lights[cap - GL_LIGHT0].on : &s_other;
}

Array* array(uint32_t which)
{
    static Array s_other;
    return which == GL_VERTEX_ARRAY ? &s_position : which == GL_NORMAL_ARRAY ? &s_normal : which == GL_COLOR_ARRAY ? &s_colours
         : which == GL_TEXTURE_COORD_ARRAY ? &s_coordinates : &s_other;
}

double number(App* app, x86::CPU& cpu, int at)      // the double on the stack at this argument word
{
    RC_USE(app);
    double d;
    memcpy(&d, win32::g_guestBase + cpu.esp + 4 + 4 * at, 8);
    return d;
}

// ---- The functions (stdcall) ----

void glAlphaFunc(GL_ARGS, uint32_t func, float reference) { GL_UNUSED; s_alphaFunc = func; s_alphaReference = reference; }
void glBindTexture(GL_ARGS, uint32_t target, uint32_t id) { GL_UNUSED; (target == GL_TEXTURE_2D ? s_bound : s_cube) = id ? &s_textures[id] : nullptr; }
void glBlendFunc(GL_ARGS, uint32_t source, uint32_t target) { GL_UNUSED; s_blendSource = source; s_blendTarget = target; }
void glClear(GL_ARGS, uint32_t mask) { openFrame(app, cpu); clear((mask & 0x4000) != 0, (mask & 0x100) != 0, (mask & 0x400) != 0); }
void glStencilFunc(GL_ARGS, uint32_t func, uint32_t, uint32_t) { GL_UNUSED; s_stencilFunc = func; }
void glStencilOp(GL_ARGS, uint32_t, uint32_t, uint32_t pass) { GL_UNUSED; s_stencilPass = pass; }
void glClearColor(GL_ARGS, float r, float g, float b, float a) { GL_UNUSED; s_clearColour[0] = r; s_clearColour[1] = g; s_clearColour[2] = b; s_clearColour[3] = a; }
void glColor4f(GL_ARGS, float r, float g, float b, float a) { GL_UNUSED; s_colour[0] = r; s_colour[1] = g; s_colour[2] = b; s_colour[3] = a; }
void glColor3f(GL_ARGS, float r, float g, float b) { glColor4f(app, cpu, r, g, b, 1); }
void glColorMask(GL_ARGS, uint32_t r, uint32_t g, uint32_t b, uint32_t a) { GL_UNUSED; s_colourMask = uint8_t((r & 0xff ? 1 : 0) | (g & 0xff ? 2 : 0) | (b & 0xff ? 4 : 0) | (a & 0xff ? 8 : 0)); }
void pointer(Array& a, int size, uint32_t stride, reg32 data) { a.size = size; a.stride = stride; a.pointer = data; }
void glVertexPointer(GL_ARGS, int size, uint32_t, uint32_t stride, reg32 data) { GL_UNUSED; pointer(s_position, size, stride, data); }
void glNormalPointer(GL_ARGS, uint32_t, uint32_t stride, reg32 data) { GL_UNUSED; pointer(s_normal, 3, stride, data); }
void glColorPointer(GL_ARGS, int size, uint32_t, uint32_t stride, reg32 data) { GL_UNUSED; pointer(s_colours, size, stride, data); s_mix.on = false; }
void glTexCoordPointer(GL_ARGS, int size, uint32_t, uint32_t stride, reg32 data) { GL_UNUSED; pointer(s_coordinates, size, stride, data); }
void glCullFace(GL_ARGS, uint32_t face) { GL_UNUSED; s_cullFace = face; }
void glDeleteTextures(GL_ARGS, int count, const uint32_t* ids)
{
    GL_UNUSED;
    for (int i = 0; i < count; ++i)
    {
        const auto it = s_textures.find(ids[i]);
        if (it == s_textures.end())
            continue;
        if (it->second.storage)
        {
            const Texture& t = it->second;
            s_textureBytes -= pf::texture::totalBytes(t.storage->desc.format, t.width, t.height, t.levels, t.cube);
            gpu().release(t.storage);
        }
        if (it->second.job)
            port::pictures::drop(it->second.job);
        if (ids[i] < s_numbered.size())
            s_numbered[ids[i]] = nullptr;
        if (s_bound == &it->second)
            s_bound = nullptr;
        if (s_cube == &it->second)
            s_cube = nullptr;
        s_textures.erase(it);
    }
}
void glDepthFunc(GL_ARGS, uint32_t func) { GL_UNUSED; s_depthFunc = func; }
void glDepthMask(GL_ARGS, uint32_t on) { GL_UNUSED; s_depthWrite = (on & 0xff) != 0; }
void glDepthRange(App* app, x86::CPU& cpu)
{
    s_depthRange[0] = float(number(app, cpu, 0));
    s_depthRange[1] = float(number(app, cpu, 2));
    cpu.esp += 4 + 16;
}
void glEnable(GL_ARGS, uint32_t cap) { GL_UNUSED; *capability(cap) = true; }
void glDisable(GL_ARGS, uint32_t cap) { GL_UNUSED; *capability(cap) = false; }
void glEnableClientState(GL_ARGS, uint32_t which) { GL_UNUSED; array(which)->on = true; }
void glDisableClientState(GL_ARGS, uint32_t which) { GL_UNUSED; array(which)->on = false; }
void glDrawElements(GL_ARGS, uint32_t mode, uint32_t count, uint32_t type, reg32 indices) { draw(app, cpu, mode, 0, count, type, indices); }
// The renderer passes the number of vertices as the last one, so one more than there are is never read here.
void glDrawRangeElements(GL_ARGS, uint32_t mode, uint32_t, uint32_t end, uint32_t count, uint32_t type, reg32 indices) { draw(app, cpu, mode, end, count, type, indices); }
void glFogfv(GL_ARGS, uint32_t, const float* v)
{
    GL_UNUSED;
    if (memcmp(s_fog + 2, v, 12))
        pf::logInfo("opengl: fog from %.1f to %.1f, colour %.2f %.2f %.2f", s_fog[0], s_fog[1], v[0], v[1], v[2]);
    memcpy(s_fog + 2, v, 12);
}
void glFogf(GL_ARGS, uint32_t name, float value) { GL_UNUSED; if (name == 0xb63) s_fog[0] = value; else if (name == 0xb64) s_fog[1] = value; }
void glFogi(GL_ARGS, uint32_t, uint32_t) { GL_UNUSED; }
uint32_t glGetError(GL_ARGS) { GL_UNUSED; return 0; }
void glGetFloatv(GL_ARGS, uint32_t, float* out) { GL_UNUSED; *out = 1.0f; }
void glGetIntegerv(GL_ARGS, uint32_t name, uint32_t* out)
{
    GL_UNUSED;
    *out = name == 0xd33 || name == 0x851c ? uint32_t(MaxTextureSize) : name == 0x84e2 ? 1 : 0;
}
reg32 glGetString(GL_ARGS, uint32_t name)
{
    GL_UNUSED;
    const char* const texts[4] = { "Vita", "GXM", "1.2", "GL_ARB_texture_cube_map GL_EXT_stencil_wrap" };     // vendor, renderer, version, extensions
    const uint32_t i = name - 0x1f00;
    if (i > 3)
        return 0;
    if (!s_strings[i])
    {
        s_strings[i] = win32::heap::allocate(64, true);
        strcpy(guest<char>(s_strings[i]), texts[i]);
    }
    return s_strings[i];
}
void glGetTexLevelParameteriv(GL_ARGS, uint32_t, uint32_t level, uint32_t name, uint32_t* out)
{
    GL_UNUSED;
    if (s_bound)
        settle(*s_bound);
    const Texture* t = s_bound;
    const bool there = t && t->storage && level < t->levels;
    *out = !there ? 0 : name == 0x1000 ? std::max(1u, t->width >> level) : name == 0x1001 ? std::max(1u, t->height >> level) : 8;
}
void glLightfv(GL_ARGS, uint32_t which, uint32_t name, const float* v)
{
    GL_UNUSED;
    if (which - GL_LIGHT0 >= uint32_t(Lights))
        return;
    Light& l = s_lights[which - GL_LIGHT0];
    if (name == 0x1200) memcpy(l.ambient, v, 16);
    else if (name == 0x1201) memcpy(l.diffuse, v, 16);
    else if (name == 0x1203)
    {
        const float* m = s_modelview.top.m;
        for (int i = 0; i < 4; ++i)
            l.position[i] = m[i] * v[0] + m[4 + i] * v[1] + m[8 + i] * v[2] + m[12 + i] * v[3];
    }
    else if (name >= 0x1207 && name <= 0x1209) l.attenuation[name - 0x1207] = v[0];
}
void glMaterialfv(GL_ARGS, uint32_t, uint32_t name, const float* v)
{
    GL_UNUSED;
    if (name == 0x1200) memcpy(s_materialAmbient, v, 16);
    else if (name == 0x1201) memcpy(s_materialDiffuse, v, 16);
}
void glMatrixMode(GL_ARGS, uint32_t mode) { GL_UNUSED; s_matrix = mode == GL_PROJECTION ? &s_projection : mode == GL_TEXTURE ? &s_texture : &s_modelview; }
void glLoadIdentity(GL_ARGS) { GL_UNUSED; s_matrix->top = Identity; }
void glLoadMatrixf(GL_ARGS, const float* m)
{
    GL_UNUSED;
    memcpy(s_matrix->top.m, m, 64);
    if (s_dumping && s_matrix == &s_projection)
        pf::logInfo("projection %.4f %.4f %.4f %.4f, %.4f %.4f %.4f %.4f, %.4f %.4f %.4f %.4f, %.4f %.4f %.4f %.4f", m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7],
                    m[8], m[9], m[10], m[11], m[12], m[13], m[14], m[15]);
}
void glMultMatrixf(GL_ARGS, const float* m) { GL_UNUSED; Matrix b; memcpy(b.m, m, 64); s_matrix->top = multiply(s_matrix->top, b); }
void glPushMatrix(GL_ARGS) { GL_UNUSED; s_matrix->below.push_back(s_matrix->top); }
void glPopMatrix(GL_ARGS) { GL_UNUSED; if (!s_matrix->below.empty()) { s_matrix->top = s_matrix->below.back(); s_matrix->below.pop_back(); } }
void glRotatef(GL_ARGS, float angle, float x, float y, float z)
{
    GL_UNUSED;
    const float length = sqrtf(x * x + y * y + z * z);
    if (length == 0)
        return;
    x /= length, y /= length, z /= length;
    const float a = angle * 0.017453292519943295f, c = cosf(a), s = sinf(a), d = 1 - c;
    const Matrix r = { { x * x * d + c, y * x * d + z * s, x * z * d - y * s, 0, x * y * d - z * s, y * y * d + c, y * z * d + x * s, 0,
                         x * z * d + y * s, y * z * d - x * s, z * z * d + c, 0, 0, 0, 0, 1 } };
    s_matrix->top = multiply(s_matrix->top, r);
}
void glScalef(GL_ARGS, float x, float y, float z) { GL_UNUSED; const Matrix r = { { x, 0, 0, 0, 0, y, 0, 0, 0, 0, z, 0, 0, 0, 0, 1 } }; s_matrix->top = multiply(s_matrix->top, r); }
void glTranslatef(GL_ARGS, float x, float y, float z) { GL_UNUSED; const Matrix r = { { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, y, z, 1 } }; s_matrix->top = multiply(s_matrix->top, r); }
void glScissor(GL_ARGS, int x, int y, int w, int h) { GL_UNUSED; const int box[4] = { x, y, w, h }; memcpy(s_scissor, box, 16); }
void glViewport(GL_ARGS, int x, int y, int w, int h)
{
    GL_UNUSED;
    static const int s_spill = pf::Config::getInt("view_spill", 0);
    if (s_spill > 0 && (x > 0 || y > 0 || w < int(s_width) || h < int(s_height)))
        x -= s_spill, y -= s_spill, w += 2 * s_spill, h += 2 * s_spill;
    const int box[4] = { x, y, w, h };
    memcpy(s_viewport, box, 16);
    if (x <= 0 && y <= 0 && w >= int(s_width) && h >= int(s_height))
        s_fenced = false;
    if (s_dumping)
        pf::logInfo("viewport %d %d %d %d", x, y, w, h);
}
void glTexGenfv(GL_ARGS, uint32_t coordinate, uint32_t name, const float* v) { GL_UNUSED; if (coordinate - 0x2000 < 3 && name == 0x2501) memcpy(s_plane[coordinate - 0x2000], v, 16); }
void glTexGeni(GL_ARGS, uint32_t coordinate, uint32_t name, uint32_t mode) { GL_UNUSED; if (coordinate - 0x2000 < 3 && name == 0x2500) s_generateMode[coordinate - 0x2000] = mode; }
void glTexImage2D(GL_ARGS, uint32_t target, uint32_t level, uint32_t, uint32_t w, uint32_t h, uint32_t, uint32_t format, uint32_t, reg32 pixels) { GL_UNUSED; image(target, level, w, h, format, pixels); }
void glTexSubImage2D(GL_ARGS, uint32_t target, uint32_t level, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t format, uint32_t, reg32 pixels)
{
    GL_UNUSED;
    if (s_bound && !x && !y && w == s_bound->width && h == s_bound->height)
        image(target, level, w, h, format, pixels);
}
void parameter(uint32_t target, uint32_t name, uint32_t value)
{
    Texture* t = target == GL_TEXTURE_2D ? s_bound : s_cube;
    if (!t)
        return;
    if (name == 0x2800) t->magFilter = value;
    else if (name == 0x2801) t->minFilter = value;
    else if (name == 0x2802 || name == 0x2803) t->wrap[name - 0x2802] = value;
}
void glTexParameteri(GL_ARGS, uint32_t target, uint32_t name, uint32_t value) { GL_UNUSED; parameter(target, name, value); }
void glTexParameterf(GL_ARGS, uint32_t target, uint32_t name, float value) { GL_UNUSED; parameter(target, name, uint32_t(value)); }
uint32_t wglCreateContext(GL_ARGS, reg32) { GL_UNUSED; return 1; }
uint32_t wglDeleteContext(GL_ARGS, reg32) { GL_UNUSED; return 1; }
uint32_t wglMakeCurrent(GL_ARGS, reg32, reg32) { GL_UNUSED; return 1; }
uint32_t wglSwapIntervalEXT(GL_ARGS, uint32_t interval) { GL_UNUSED; s_swapInterval = interval; return 1; }
uint32_t wglGetSwapIntervalEXT(GL_ARGS) { GL_UNUSED; return s_swapInterval; }

// Calls that change nothing here.
template<int Words> void nothing(App*, x86::CPU& cpu) { cpu.eax = 0; cpu.esp += 4 + 4 * Words; }

win32::Library* s_library;
uint32_t wglGetProcAddress(GL_ARGS, const char* name) { GL_UNUSED; return s_library->find(name); }

}

void install(win32::WinApplication* app)
{
    s_mainThread = pf::Thread::currentId();
    s_timed = pf::Config::getBool("timing_log", false);
    s_library = new win32::Library("opengl32.dll");         // for the life of the process
#define GL_FUNCTION(name) s_library->registerSymbol(#name, &win32::Wrapper<decltype(&name), &name>::stdcall)
    GL_FUNCTION(glAlphaFunc); GL_FUNCTION(glBindTexture); GL_FUNCTION(glBlendFunc); GL_FUNCTION(glClear); GL_FUNCTION(glStencilFunc); GL_FUNCTION(glStencilOp); GL_FUNCTION(glClearColor);
    GL_FUNCTION(glColor3f); GL_FUNCTION(glColor4f); GL_FUNCTION(glColorMask); GL_FUNCTION(glColorPointer); GL_FUNCTION(glCullFace);
    GL_FUNCTION(glDeleteTextures); GL_FUNCTION(glDepthFunc); GL_FUNCTION(glDepthMask); GL_FUNCTION(glDisable);
    GL_FUNCTION(glDisableClientState); GL_FUNCTION(glDrawElements); GL_FUNCTION(glDrawRangeElements); GL_FUNCTION(glEnable);
    GL_FUNCTION(glEnableClientState); GL_FUNCTION(glFogf); GL_FUNCTION(glFogfv); GL_FUNCTION(glFogi); GL_FUNCTION(glGetError);
    GL_FUNCTION(glGetFloatv); GL_FUNCTION(glGetIntegerv); GL_FUNCTION(glGetString); GL_FUNCTION(glGetTexLevelParameteriv);
    GL_FUNCTION(glLightfv); GL_FUNCTION(glLoadIdentity); GL_FUNCTION(glLoadMatrixf); GL_FUNCTION(glMaterialfv); GL_FUNCTION(glMatrixMode);
    GL_FUNCTION(glMultMatrixf); GL_FUNCTION(glNormalPointer); GL_FUNCTION(glPopMatrix); GL_FUNCTION(glPushMatrix); GL_FUNCTION(glRotatef);
    GL_FUNCTION(glScalef); GL_FUNCTION(glScissor); GL_FUNCTION(glTexCoordPointer); GL_FUNCTION(glTexGenfv); GL_FUNCTION(glTexGeni);
    GL_FUNCTION(glTexImage2D); GL_FUNCTION(glTexParameterf); GL_FUNCTION(glTexParameteri); GL_FUNCTION(glTexSubImage2D);
    GL_FUNCTION(glTranslatef); GL_FUNCTION(glVertexPointer); GL_FUNCTION(glViewport); GL_FUNCTION(wglCreateContext);
    GL_FUNCTION(wglDeleteContext); GL_FUNCTION(wglGetProcAddress); GL_FUNCTION(wglGetSwapIntervalEXT); GL_FUNCTION(wglMakeCurrent);
    GL_FUNCTION(wglSwapIntervalEXT);
#undef GL_FUNCTION
    s_library->registerSymbol("glDepthRange", &glDepthRange);
    for (const char* name : { "glFinish", "glFlush", "glEnd", "glEndList", "glPopAttrib", "glPopClientAttrib" }) s_library->registerSymbol(name, &nothing<0>);
    for (const char* name : { "glShadeModel", "glDrawBuffer", "glReadBuffer", "glClearStencil", "glStencilMask", "glBegin", "glFrontFace", "glPointSize", "glLineWidth", "glVertex3fv", "glColor4fv", "glColor3fv", "glTexCoord2fv" }) s_library->registerSymbol(name, &nothing<1>);
    for (const char* name : { "glPolygonMode", "glPolygonOffset", "glTexCoord2f", "glVertex2f", "glClearDepth" }) s_library->registerSymbol(name, &nothing<2>);
    for (const char* name : { "glTexEnvf", "glTexEnvi", "glTexEnvfv", "glTexEnviv", "glVertex3f", "glNormal3f" }) s_library->registerSymbol(name, &nothing<3>);
    s_library->registerSymbol("glReadPixels", &nothing<7>);
    s_library->registerSymbols(app);

    render::VertexLayout layout;
    memset(&layout, 0, sizeof(layout));
    layout.stride = sizeof(Vertex);
    layout.count = 3;
    layout.elements[0] = render::VertexElement{ render::UsagePosition, render::TypeFloat3, 0 };
    layout.elements[1] = render::VertexElement{ render::UsageColor, render::TypeColor, 12 };
    layout.elements[2] = render::VertexElement{ render::UsageTex0, render::TypeFloat2, 16 };
    s_layout = render::registerLayout(layout);
    memset(&layout, 0, sizeof(layout));
    layout.stride = 12;
    layout.count = 1;
    layout.elements[0] = render::VertexElement{ render::UsagePosition, render::TypeFloat3, 0 };
    s_clearLayout = render::registerLayout(layout);
    layout.stride = 32;
    layout.count = 3;
    layout.elements[1] = render::VertexElement{ render::UsageNormal, render::TypeFloat3, 12 };
    layout.elements[2] = render::VertexElement{ render::UsageTex0, render::TypeFloat2, 24 };
    s_reflectLayout = render::registerLayout(layout);
    layout.stride = 12;                                     // the colour and the texture coordinates do not matter there
    layout.elements[1] = render::VertexElement{ render::UsageColor, render::TypeColor, 0 };
    layout.elements[2] = render::VertexElement{ render::UsageTex0, render::TypeFloat2, 0 };
    s_shadowLayout = render::registerLayout(layout);
    const render::TextureDesc desc = { pf::texture::FormatARGB8888, 1, false, false, 8, 8 };
    s_white = gpu().createTexture(desc);
    const std::vector<uint32_t> pixels(64, 0xffffffffu);
    if (!s_white)
        pf::fatal("opengl: no GPU memory");
    gpu().writeTexture(s_white, 0, 0, pixels.data(), 32);
}

void dump() { s_dump = true; }

void forgetModels()
{
    for (render::BufferStorage* chunk : s_keptChunks)
    {
        chunk->lastUse = gpu().lastBegunFrame();
        gpu().release(chunk);
    }
    s_keptChunks.clear();
    s_kept.clear();
    s_keptCount = s_keptUsed = 0;
}

void mixColours(bool rgb, bool alpha, uint32_t fixed)
{
    s_mix.on = !rgb || !alpha;
    s_mix.rgb = rgb;
    s_mix.alpha = alpha;
    for (int i = 0; i < 4; ++i)
        s_mix.fixed[i] = float(fixed >> 8 * i & 255) / 255.0f;
}

bool normalsOn() { return s_normal.on; }

uint32_t frameNumber() { return s_counted; }
void currentColour(float* colour) { memcpy(colour, s_colour, 16); }
void pushModelview(const float* matrix) { s_modelview.below.push_back(s_modelview.top); memcpy(s_modelview.top.m, matrix, 64); }
void popModelview() { s_modelview.top = s_modelview.below.back(); s_modelview.below.pop_back(); }

void drawSurface(win32::WinApplication* app, x86::CPU& cpu, const Surface& s, const Pass* passes, int count)
{
    openFrame(app, cpu);
    const uint16_t* list = copyIndices(s.indices, s.count, s.model);
    if (!list)
        return;
    const uint16_t view = viewport(s_viewport, s.last ? 1.0f : 0.0f, 1.0f);
    const float* modelview = s.modelview ? s.modelview : s_modelview.top.m;
    Placed* placed = s.place && s.place < MostPlaces ? &s_placed[s.place] : nullptr;
    if (placed && placed->frame != s_frame->index)
        *placed = Placed{ s_frame->index, { render::NoConstants, render::NoConstants }, { render::NoConstants, render::NoConstants }, nullptr };
    Matrix clip;
    bool ready = false;
    const auto matrix = [&]() -> const Matrix&
    {
        if (!ready)
        {
            clip = s.clip ? deviceClip(s.clip) : clipMatrix();
            ready = true;
        }
        return clip;
    };
    for (const Pass* p = passes; p != passes + count; ++p)
    {
        Texture* t = textureOf(p->texture);
        if (t && t->job)
            settle(*t);
        const bool textured = t && t->storage;
        const void* vertices;
        Offsets constants;
        if (p->reflection)
        {
            if (!textured || !(vertices = reflectedVertices(s.positions, 12, s.normals, 12, s.vertices, s.model)))
                continue;
            if (placed && placed->cube == t)
                constants = placed->reflection;
            else
                constants = reflectionConstants(matrix(), p->turn, modelview, *t);
            if (constants.vertex == render::NoConstants)
                continue;
            if (placed)
                placed->cube = t, placed->reflection = constants;
        }
        else
        {
            Tint tint = Untinted;
            if (!(vertices = p->lit ? litVertices(s, *p, modelview) : colouredVertices(s, *p, tint)))
            {
                LOG_ONCE("opengl: vertex memory of a frame is full");
                continue;
            }
            const bool white = !tint.rgb && !tint.alpha && tint.fixed[0] == 1 && tint.fixed[1] == 1 && tint.fixed[2] == 1 && tint.fixed[3] == 1;
            uint32_t* shared = placed && !p->moved && (white || (tint.rgb && tint.alpha)) ? &placed->vertex[white] : nullptr;
            if (shared && *shared != render::NoConstants)
                constants.vertex = *shared;
            else
            {
                Matrix texture = Identity;
                if (p->moved)
                    texture.m[0] = p->matrix[0], texture.m[4] = p->matrix[1], texture.m[12] = p->matrix[2], texture.m[1] = p->matrix[3], texture.m[5] = p->matrix[4], texture.m[13] = p->matrix[5];
                constants.vertex = vertexConstants(matrix(), texture, tint);
                if (shared)
                    *shared = constants.vertex;
            }
            constants.fragment = fragmentConstants(p->alphaTest ? p->alphaFunc : 0x207, p->reference);
        }
        render::DrawCall* d = newCall();
        if (!d)
            break;
        d->state.primitive = s.strip ? render::PrimitiveStrip : render::PrimitiveTriangles;
        d->state.depthEnable = s_depthTest;
        d->state.depthWrite = s_depthTest && p->depthWrite;
        d->state.depthFunc = uint8_t(p->depthFunc - 0x200 + 1);
        d->state.cullMode = s.cull;
        stencil(d);
        if (p->reflection)
            reflect(d, vertices, constants, *t);
        else
        {
            d->state.vertexProgram = render::VpFixed;
            d->state.fragmentProgram = textured ? render::FpFixedTexture : render::FpFixedColor;
            d->state.layout = s_layout;
            if (textured)
                bind(d, 0, *t);
            if (p->blend)
            {
                d->state.blendEnable = 1;
                d->state.srcBlend = blendFactor(p->source);
                d->state.dstBlend = blendFactor(p->target);
            }
            d->state.alphaTest = p->alphaTest && p->alphaFunc != 0x207;
            d->vertexConstants = constants.vertex;
            d->fragmentConstants = constants.fragment;
            d->vertices = vertices;
        }
        d->indices = list;
        d->count = s.count;
        d->vertexCount = s.vertices;
        d->viewport = view;
        fence(d);
        ++s_counters.draws;
        s_counters.triangles += s.strip ? s.count - 2 : s.count / 3;
        s_counters.vertices += s.vertices;
        if (s_dumping)
            pf::logInfo("surface %u: %u indices, %u vertices at %x, texture %u %s, place %u, model %d, reflection %d, lit %d, colours %d%d, blend %d %x %x, alpha test %d, depth %d %d, fixed %.2f %.2f %.2f %.2f", unsigned(s_frame->drawCount - 1), unsigned(s.count), unsigned(s.vertices),
                        unsigned(s.positions), unsigned(p->texture), textured ? "on" : "none", unsigned(s.place), s.model, p->reflection, p->lit, p->rgb, p->alpha, p->blend, unsigned(p->source), unsigned(p->target), p->alphaTest, s_depthTest, p->depthWrite,
                        double(p->fixed[0]), double(p->fixed[1]), double(p->fixed[2]), double(p->fixed[3]));
        if (s_dumping && s.vertices == 4)               // a picture of the menus or instruments: its corners
        {
            const float* xyz = guest<const float>(s.positions);
            const float* uv = p->coordinates ? guest<const float>(p->coordinates) : nullptr;
            const uint8_t* c = p->colours ? guest<const uint8_t>(p->colours) : nullptr;
            pf::logInfo("  corners %.1f %.1f, %.1f %.1f, %.1f %.1f, %.1f %.1f; texture %.4f %.4f to %.4f %.4f; colour %d %d %d %d", xyz[0], xyz[1], xyz[3], xyz[4],
                        xyz[6], xyz[7], xyz[9], xyz[10], uv ? uv[0] : -1.0f, uv ? uv[1] : -1.0f, uv ? uv[4] : -1.0f, uv ? uv[5] : -1.0f,
                        c ? c[0] : -1, c ? c[1] : -1, c ? c[2] : -1, c ? c[3] : -1);
        }
    }
}

void expectPicture(const port::pictures::Request* request)
{
    settleReady();
    s_expected = request;
}

uint32_t picturesPending() { return uint32_t(s_pending.size()); }

void addPart(Part part, uint32_t us, uint32_t bytes)
{
    s_partUs[part] += us;
    s_partBytes[part] += bytes;
    ++s_partCount[part];
}

void rearView(const int* box) { memcpy(s_rearView, box, sizeof(s_rearView)); }

bool onMainThread() { return pf::Thread::currentId() == s_mainThread; }

void wantLights(const float* centre, float radius)
{
    s_wanted.pending = true;
    memcpy(s_wanted.centre, centre, 12);
    s_wanted.radius = radius;
    s_wanted.view = s_modelview.top;
}

void swap()
{
    static uint32_t s_left;
    if (!s_frame)
        return;
    const uint32_t took = pf::perf::now() - s_left;
    s_busyUs += took, s_mostBusyUs = std::max(s_mostBusyUs, took);
    s_late += took > 16600;
    if (s_timed && took > 50000)
        pf::logInfo("frame %u: %u ms, of it pictures waited for %u times %u ms, %u pictures to the GPU %u ms (%u KB), sound lock %u ms; %u pictures not ready",
                    unsigned(s_counted), unsigned(took / 1000), unsigned(s_partCount[PartPictures]), unsigned(s_partUs[PartPictures] / 1000),
                    unsigned(s_partCount[PartUploads]), unsigned(s_partUs[PartUploads] / 1000), unsigned(s_partBytes[PartUploads] / 1024),
                    unsigned(s_partUs[PartSound] / 1000), unsigned(s_pending.size()));
    memset(s_partUs, 0, sizeof(s_partUs)), memset(s_partCount, 0, sizeof(s_partCount)), memset(s_partBytes, 0, sizeof(s_partBytes));
    if (s_work->given)
    {
        s_frame->commands = reinterpret_cast<const uint32_t*>(s_work);
        s_frame->resolve = &resolve;
    }
    s_mostBytes = std::max(s_mostBytes, s_frame->vertexBytes), s_mostDraws = std::max(s_mostDraws, s_frame->drawCount);
    gpu().submitFrame(s_frame, 1);
    s_frame = nullptr;
    settleReady();
    s_dumping = s_dump;
    s_dump = false;
    ++s_counters.frames;
    ++s_counted;
    gpu().limitFramesAhead(1);
    s_left = pf::perf::now();
    // Every five seconds, with timing_log=on: what the frames were made of.
    static const bool s_log = pf::Config::getBool("timing_log", false);
    static uint32_t s_since = pf::perf::now();
    const uint32_t time = pf::perf::now() - s_since;
    if (s_log && time > 5000000)
    {
        const Counters c = counters();
        const port::pictures::Counts p = port::pictures::counts();
        if (p.done)
            pf::logInfo("pictures: %u made in %u ms of the threads, waited %u times, %u ms; %u left", unsigned(p.done), unsigned(p.workUs / 1000), unsigned(p.waited),
                        unsigned(p.waitedUs / 1000), unsigned(s_pending.size()));
        s_since += time;
        const uint32_t busy = s_busyUs, resolving = s_resolveUs;
        s_busyUs = s_resolveUs = 0;
        if (c.frames)
            pf::logInfo("opengl: %.1f fps, per frame %u draws, %u triangles, %u vertices, %.2f ms between frames (at most %.1f, %u too long), %.2f on the render thread; %u KB of models; at most %u draws and %u KB of vertices; textures %u KB; heap %u KB",
                        c.frames * 1e6 / time, unsigned(c.draws / c.frames), unsigned(c.triangles / c.frames), unsigned(c.vertices / c.frames),
                        busy * 1e-3 / c.frames, s_mostBusyUs * 1e-3, unsigned(s_late), resolving * 1e-3 / c.frames,
                        unsigned(s_keptChunks.empty() ? 0 : (s_keptChunks.size() - 1) * (KeptChunk / 1024) + s_keptUsed / 1024), unsigned(s_mostDraws), unsigned(s_mostBytes / 1024), unsigned(s_textureBytes / 1024), unsigned(mallinfo().uordblks / 1024));
        s_mostBytes = s_mostDraws = s_mostBusyUs = s_late = 0;
    }
}

Counters counters()
{
    const Counters c = s_counters;
    s_counters = Counters();
    return c;
}

void shutdown() { swap(); }

}

namespace renderer
{
void sub_57237d_guest(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{
void sub_57237d(win32::WinApplication* app, x86::CPU& cpu)      // the shadow of one part of a car
{
    static const bool s_translated = pf::Config::getBool("translated", false);     // to compare
    if (!s_translated && gl::shadow(app, cpu))
        cpu.esp += 4;
    else
        sub_57237d_guest(app, cpu);
}
}
}
