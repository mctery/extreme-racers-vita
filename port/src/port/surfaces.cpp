// Drawing the surfaces of a frame (rendererx86.dll): most of the time of a race. The translated functions set every state of
// OpenGL for each pass of a material and reset it afterwards; here a material becomes a list of passes, which gl::drawSurface
// draws at once. Materials with something rare in them, effects that change the vertices for example, are left to the
// translated functions.
#include "native.h"
#include "opengl.h"

#include <renderer.h>
#include <cmath>

namespace renderer
{

using namespace port::native;

#define ORIGINAL(name) void name##_guest(App* app, x86::CPU& cpu)
ORIGINAL(sub_5720bf); ORIGINAL(sub_56fb17); ORIGINAL(sub_57157e);
#undef ORIGINAL
void sub_56ec59(App* app, x86::CPU& cpu);
void sub_56ee93(App* app, x86::CPU& cpu);
void sub_56eff9(App* app, x86::CPU& cpu);
void sub_56f252(App* app, x86::CPU& cpu);
void sub_56f5b8(App* app, x86::CPU& cpu);
void sub_56f714(App* app, x86::CPU& cpu);
void sub_56fcc4(App* app, x86::CPU& cpu);
void sub_58668d(App* app, x86::CPU& cpu);

// fastrender.cpp
bool mayBeSeen(const float* clip, const float* low, const float* high);
void multiply(const float* a, const float* b, float* out);

namespace
{

// A surface: 0x37 words in the variable of the one being drawn, three more in the list of the frame.
enum { Flags, Vertices, Indices, Sets, Positions, Normals, Coordinates, Colours = 14, List, Strip, StripCount, Special,
       Low = 0x25, High = 0x28, Centre = 0x2b, Radius = 0x2e, Material = 0x37, Order, Matrix, CurrentWords = 0x37 };
enum : reg32 { Changes = 6, Shadow = 0x100, FirstBlock = 0x700000 };

enum : reg32
{
    Current = 0x5d4920, Drawn = 0x5d49fc, Scratch = 0x5e0adc, Materials = 0x622b80,
    World = 0x5d4180, View = 0x5d41c0, Projection = 0x5d4200, ModelView = 0x5d4240, Inverse = 0x5d4280, Clip = 0x5d42c0,
    Time = 0x5d4310, Flat = 0x5d4314, MatrixCount = 0x5b7aac, Matrices = 0x5b7ab0, MatrixSize = 0xc0, ListCount = 0x5b7ac8, ListStart = 0x5b7ad0,
    DrawnVertices = 0x622b2c, DrawnTriangles = 0x622b30, DrawnSurfaces = 0x622b34,
    UseStrips = 0x622b40, TurnedRound = 0x622b54, LastBeforeShadows = 0x623b88          // numbers of settings
};

inline float number(reg32 bits) { float f; memcpy(&f, &bits, 4); return f; }

// Colours that change with the time or belong to the object: the original works them out, for one vertex.
void changingColour(App* app, x86::CPU& cpu, const reg32* s, reg32 pass, bool fromArray, float* colour)
{
    for (reg32 to : { reg32(Current), reg32(Drawn) })
        if (at<reg32>(to) != s)
            memcpy(at<reg32>(to), s, 4 * CurrentWords);
    const reg32 vertices = word(Current + 4 * Vertices);
    word(Current + 4 * Vertices) = 1;
    call(app, cpu, &sub_57157e_guest, { pass });
    word(Current + 4 * Vertices) = vertices;
    if (!fromArray)
        gl::currentColour(colour);
    else
        for (int i = 0; i < 4; ++i)
            colour[i] = float(*at<uint8_t>(Scratch + reg32(i))) / 255.0f;
}

// Movements of the texture on the surface, the last one first. False: one that is not done here.
bool moveTexture(const reg32* p, float* m)
{
    enum { Count = 0x18c / 4, First = 0x190 / 4, Words = 5, Scroll = 2, ScrollInSteps = 3, Scale = 5 };
    m[0] = m[4] = 1, m[1] = m[2] = m[3] = m[5] = 0;
    const float time = float(double(int(word(Time))) * double(0.001f));
    for (int i = int(p[Count]) - 1; i >= 0; --i)
    {
        const reg32* c = p + First + Words * i;
        const float a = number(c[1]), b = number(c[2]);
        if (c[0] == Scale)
            m[0] *= a, m[3] *= a, m[1] *= b, m[4] *= b;
        else if (c[0] == Scroll || c[0] == ScrollInSteps)
        {
            const float t = c[0] == Scroll ? time : floorf(time * number(c[3])) / number(c[3]);
            const float u = floorf(t * a) - t * a, v = floorf(t * b) - t * b;
            m[2] += m[0] * u + m[1] * v, m[5] += m[3] * u + m[4] * v;
        }
        else
            return false;
    }
    return true;
}

// What one pass of a material means for this surface. False: something that only the original does.
bool passOf(App* app, x86::CPU& cpu, const reg32* s, const reg32* p, bool model, gl::Pass& out)
{
    enum { Bundled = 1, Textures = 0x88 / 4, Kind = 0x108 / 4, Generator = 0x110 / 4, Set = 0x114 / 4, Rate = 0x13c / 4, Pictures = 0x140 / 4, Source = 0x144 / 4, Target = 0x148 / 4,
           Depth = 0x14c / 4, Test = 0x150 / 4, Reference = 0x154 / 4, Rgb = 0x158 / 4, Alpha = 0x170 / 4, Registers = 0x1f4 / 4 };
    enum : reg32 { Blend = 1, Tested = 2, Moved = 4, Animated = 8, Writes = 0x10, Cube = 0x80 };
    enum : reg32 { Own = 1, White = 3, Lit = 4, Facing = 6, Special7 = 7, Special8 = 8 };
    const reg32 flags = p[0], generator = p[Generator], normals = s[Normals];
    if (p[Bundled] || p[Registers] || p[Registers + 1])
        return false;
    out.reflection = generator == 4 && (p[Kind] & Cube) && normals;
    if (!out.reflection && ((generator >= 2 && generator <= 7) || (p[Kind] & Cube)))
        return false;
    out.texture = p[Textures];
    if (!out.reflection && (flags & Animated))
    {
        if (!p[Pictures])
            return false;
        out.texture = p[Textures + uint32_t(int64_t(double(int(word(Time))) * double(number(p[Rate])) * double(0.001f))) % p[Pictures]];
    }
    out.coordinates = s[Coordinates + std::max(0, std::min(int(p[Set]), int(s[Sets]) - 1))];
    out.moved = false;
    if ((flags & Moved) && int(p[0x18c / 4]) > 0)
    {
        if (out.reflection || !moveTexture(p, out.matrix))
            return false;
        out.moved = true;
    }
    reg32 rgb = p[Rgb], alpha = p[Alpha];
    if (s[Special] && (rgb == Special7 || rgb == Special8))
        return false;
    out.lit = rgb == Lit && normals && !out.reflection;
    out.colours = 0;
    out.rgb = out.alpha = false;
    out.fixed[0] = out.fixed[1] = out.fixed[2] = out.fixed[3] = 1;
    if (out.reflection)
    {
        if (rgb != Facing && alpha != Facing)
            return false;
    }
    else if (out.lit)
    {
        if (!model || normals < FirstBlock)
            return false;
    }
    else
    {
        if (rgb == Lit || rgb == Special7 || (rgb == Facing && !normals)) rgb = White;
        if (alpha == Facing && !normals) alpha = White;
        if (rgb == Facing || alpha == Facing || rgb == Special8)
            return false;
        out.rgb = rgb == Own, out.alpha = alpha == Own;
        if ((out.rgb || out.alpha) && !s[Colours])
            return false;
        out.colours = out.rgb || out.alpha ? s[Colours] : 0;
        if ((rgb != Own && rgb != White) || (alpha != Own && alpha != White))
            changingColour(app, cpu, s, reg32(reinterpret_cast<const uint8_t*>(p) - win32::g_guestBase), out.rgb || out.alpha, out.fixed);
    }
    out.blend = (flags & Blend) != 0, out.source = p[Source], out.target = p[Target];
    out.alphaTest = (flags & Tested) != 0, out.alphaFunc = p[Test], out.reference = number(p[Reference]);
    out.depthFunc = p[Depth], out.depthWrite = (flags & Writes) != 0;
    return true;
}

// What turns the view into the directions of the cube maps: 0x564bc3 without the place.
const float* viewTurn()
{
    static float s_turn[16];
    const float* v = at<float>(View);
    const float turn[16] = { v[0], v[4], v[8], 0, v[1], v[5], v[9], 0, v[2], v[6], v[10], 0, 0, 0, 0, 1 };
    memcpy(s_turn, turn, sizeof(turn));
    return s_turn;
}

// 0x5720bf: a surface with a material. clip: projection * modelview when they are not in the state yet. False: nothing has been drawn, the original has to.
bool draw(App* app, x86::CPU& cpu, const reg32* s, reg32 material, const float* clip, reg32 place)
{
    enum { Front = 1, Last = 2, Cull = 0x88 / 4, Deform = 0x90 / 4, Sprites = 0xb8 / 4, Count = 0xbc / 4, First = 0xc0 / 4, PassWords = 0x1fc / 4, Registers = 0x10a0 / 4, MostPasses = 8 };
    const reg32 address = material - 1 < 0x3ff ? word(Materials + 4 * material) : 0;
    if (!address || !s[Vertices] || !s[Indices] || !s[Coordinates])
        return true;
    const reg32* m = at<reg32>(address);
    if ((s[Flags] & Changes) || m[Deform] - 2 < 5 || m[Sprites] == 2 || int(m[Count]) > MostPasses || m[Registers] || m[Registers + 1] || !s[List])
        return false;
    gl::Surface surface;
    surface.model = (s[Flags] & gl::ModelSurface) && s[Positions] >= FirstBlock;
    gl::Pass passes[MostPasses];
    bool lit = false;
    for (int i = 0; i < int(m[Count]); ++i)
    {
        if (!passOf(app, cpu, s, m + First + PassWords * i, surface.model, passes[i]))
            return false;
        lit = lit || passes[i].lit;
        passes[i].turn = passes[i].reflection ? viewTurn() : nullptr;
    }
    surface.clip = clip;
    surface.modelview = clip ? at<float>(ModelView) : nullptr;
    surface.place = place;
    surface.positions = s[Positions], surface.normals = s[Normals];
    surface.vertices = s[Vertices];
    surface.strip = s[StripCount] && setting(word(UseStrips)) > 0.5f;
    surface.indices = surface.strip ? s[Strip] : s[List];
    surface.count = surface.strip ? s[StripCount] : s[Indices];
    surface.last = (m[0] & Last) != 0;
    bool front = m[Cull] == 0x404;                              // the side that is left out
    if (!word(Flat) && setting(word(TurnedRound)) > 0.5f)
        front = !front;
    surface.cull = !(m[0] & Front) ? 1 : front ? 3 : 2;
    if (lit && clip)
    {
        const float* v = at<float>(ModelView), * c = reinterpret_cast<const float*>(s) + Centre;
        const float centre[3] = { v[0] * c[0] + v[4] * c[1] + v[8] * c[2] + v[12], v[1] * c[0] + v[5] * c[1] + v[9] * c[2] + v[13], v[2] * c[0] + v[6] * c[1] + v[10] * c[2] + v[14] };
        gl::wantLights(centre, number(s[Radius]));
    }
    gl::drawSurface(app, cpu, surface, passes, int(m[Count]));
    return true;
}

}

namespace native
{

void sub_5720bf(App* app, x86::CPU& cpu)        // draws the current surface with a material
{
    if (translated() || !draw(app, cpu, at<reg32>(Current), argument(cpu, 0), nullptr, 0))
        sub_5720bf_guest(app, cpu);
    else
        leave(cpu);
}

// Draws the surfaces that the objects and the world have put into the list of the frame, by material, and the shadows in between.
void sub_56fb17(App* app, x86::CPU& cpu)
{
    UNLESS_NATIVE(sub_56fb17)
    static reg32 s_places, s_frame;                             // one list follows the other in a frame: the places go on
    const int count = int(word(ListCount));
    if (count > 1)
        call(app, cpu, &sub_58668d, { word(ListStart), reg32(count), 4, 0x56ee7a });
    call(app, cpu, &sub_56ec59, {});                            // the lights into the view
    const int before = std::max(0, int(setting(word(LastBeforeShadows))));
    if (s_frame != gl::frameNumber())
        s_frame = gl::frameNumber(), s_places = 0;
    bool shadows = false;
    reg32 placed = 0xffffffff;
    for (int i = 0; i < count; ++i)
    {
        const reg32 surface = word(word(ListStart) + 4 * reg32(i));
        const reg32* s = at<reg32>(surface);
        if (s[Flags] & Shadow)
            continue;
        if (!shadows && before < int(s[Order]) >> 16)
        {
            call(app, cpu, &sub_56f714, { 0 });
            shadows = true;
            placed = 0xffffffff;
        }
        if (s[Matrix] != placed)
        {
            placed = s[Matrix];
            const float* from = at<float>(word(Matrices) + placed * MatrixSize);
            memcpy(at<float>(World), from, 64);
            memcpy(at<float>(ModelView), from + 16, 64);
            memcpy(at<float>(Inverse), from + 32, 64);
            multiply(at<float>(Projection), from + 16, at<float>(Clip));
        }
        if (!mayBeSeen(at<float>(Clip), reinterpret_cast<const float*>(s) + Low, reinterpret_cast<const float*>(s) + High))
            continue;
        if (s[Material] >= 0x400 || !draw(app, cpu, s, s[Material], at<float>(Clip), s_places + placed + 1))    // from 0x400 on: a texture by itself
        {
            const float* v = at<float>(ModelView), * c = reinterpret_cast<const float*>(s) + Centre;
            const float centre[3] = { v[0] * c[0] + v[4] * c[1] + v[8] * c[2] + v[12], v[1] * c[0] + v[5] * c[1] + v[9] * c[2] + v[13], v[2] * c[0] + v[6] * c[1] + v[10] * c[2] + v[14] };
            gl::wantLights(centre, number(s[Radius]));
            gl::pushModelview(v);
            call(app, cpu, &sub_56fcc4, { surface, s[Material] });
            gl::popModelview();
        }
        word(DrawnVertices) += s[Vertices];
        word(DrawnTriangles) += reg32(int(s[Indices]) / 3);
        ++word(DrawnSurfaces);
    }
    if (!shadows)
        call(app, cpu, &sub_56f714, { 0 });
    for (Function aid : { &sub_56ee93, &sub_56eff9, &sub_56f252, &sub_56f5b8 })        // lines, normals and so on, when they are switched on
        call(app, cpu, aid, { 0 });
    s_places += word(MatrixCount);
    word(ListCount) = word(MatrixCount) = 0;
    leave(cpu);
}

}
}
