#include "native.h"
#include "opengl.h"
#include <lib/heap.h>
#include <cmath>

namespace port { namespace native
{

inline float real(reg32 bits) { float f; memcpy(&f, &bits, 4); return f; }
inline reg32 bits(float f) { reg32 b; memcpy(&b, &f, 4); return b; }
inline float& number(reg32 address) { return *at<float>(address); }
inline float realArgument(const x86::CPU& cpu, int n) { return real(argument(cpu, n)); }

reg32 guestText(const char* text)
{
    const size_t length = strlen(text);
    const reg32 to = win32::heap::allocate(reg32(2 * length + 2), true);
    for (size_t i = 0; i <= length; ++i)
        at<uint16_t>(to)[i] = uint16_t(uint8_t(text[i]));
    return to;
}

bool isPicture(const x86::CPU& cpu, reg32 pictures)
{
    const reg32 picture = argument(cpu, 4);
    return picture && (picture == word(pictures) || picture == word(pictures + 4));
}

inline float radians(float degrees) { return degrees * 0.017453292f; }
inline float degrees(float radians) { return radians * 57.29578f; }

struct Colour
{
    bool set = false;
    float rgba[4] = { 1, 1, 1, 1 };
    void remember(reg32 colour)
    {
        static const float s_white[4] = { 1, 1, 1, 1 };
        set = colour != 0;
        memcpy(rgba, set ? at<float>(colour) : s_white, 16);
    }
};

const float Frame = 1.5f / 1024, Outside = 2.0f / 1024;

struct Painter { Function picture, colour; Colour& now; reg32 white; };

void beside(App* app, x86::CPU& cpu, const Painter& p, const float ends[2], float width, float top, float high, const float s[2],
            reg32 t1, reg32 t2, reg32 picture)
{
    const bool plain = picture == word(p.white);
    const int Steps = plain ? 1 : 12;
    static const reg32 s_shade = win32::heap::allocate(16, true);
    float* shade = at<float>(s_shade);
    for (int side = 0; side < 2; ++side)
    {
        const float from = ends[side], to = side ? width : 0;
        for (int i = 0; i < Steps && fabsf(to - from) >= 1; ++i)
        {
            const float light = plain ? 1.0f : 1.0f - 0.7f * (float(i) + 0.5f) / Steps, a = from + (to - from) * float(i) / Steps;
            const float b = from + (to - from) * float(i + 1) / Steps;
            for (int c = 0; c < 3; ++c)
                shade[c] = p.now.rgba[c] * light;
            shade[3] = p.now.rgba[3];
            if (!plain)
                call(app, cpu, p.colour, { s_shade });
            call(app, cpu, p.picture, { bits(std::min(a, b)), bits(top), bits(fabsf(b - a)), bits(high), bits(s[side]), t1, bits(s[side]), t2,
                                        picture });
        }
    }
    memcpy(shade, p.now.rgba, 16);
    if (!plain)
        call(app, cpu, p.colour, { p.now.set ? s_shade : 0 });
}

}}

using namespace port::native;

namespace game
{
void sub_40765b_guest(App* app, x86::CPU& cpu);
void sub_404106(App* app, x86::CPU& cpu);
void sub_404128(App* app, x86::CPU& cpu);

namespace native
{
void sub_40765b(App* app, x86::CPU& cpu)
{
    sub_40765b_guest(app, cpu);
    static const reg32 s_settings = guestText("set r_colourbits 32\nset r_stencilbits 8\nset r_shadows 1\nset r_texturebits 32\n"
                                              "set r_picmip 0\nset r_ext_texture_filter_anisotropic 1\nset r_max_anisotrophy 4\n"
                                              "set r_arb_texture_env_dot3 1\n");
    call(app, cpu, sub_404106, { 0, s_settings });
    call(app, cpu, sub_404128, {});
}
}
}

namespace ui
{
void sub_69292f_guest(App* app, x86::CPU& cpu);
void sub_69285b_guest(App* app, x86::CPU& cpu);
void sub_6928da_guest(App* app, x86::CPU& cpu);
void sub_696321_guest(App* app, x86::CPU& cpu);
void sub_696f68(App* app, x86::CPU& cpu);
void sub_6929ca(App* app, x86::CPU& cpu);
void sub_696f3b_guest(App* app, x86::CPU& cpu);

namespace native
{
enum : reg32 { DisplayWidth = 0x6f3f80, ScaleX = 0x6f3f88, ScaleY = 0x6f3f8c, LeftEnd = 0x6f3f90, TopEnd = 0x6f3f94, Pointers = 0x6f0dc8, White = 0x6f0dac };

Colour s_colour;

void sub_696f3b(App* app, x86::CPU& cpu)
{
    s_colour.remember(argument(cpu, 0));
    sub_696f3b_guest(app, cpu);
}

void sub_69292f(App* app, x86::CPU& cpu)
{
    const float x = realArgument(cpu, 0), y = realArgument(cpu, 1), w = realArgument(cpu, 2), h = realArgument(cpu, 3);
    const float left = number(LeftEnd);
    if (isPicture(cpu, Pointers))
        leave(cpu);
    else if (x > 0.5f || x + w < 639.5f || w <= 0 || left < 1)
        sub_69292f_guest(app, cpu);
    else
    {
        const reg32 picture = argument(cpu, 4);
        const float sx = number(ScaleX), sy = number(ScaleY), top = y * sy + number(TopEnd), high = h * sy;
        const float ends[2] = { left, left + 640 * sx }, s[2] = { -x / w + Outside, (640 - x) / w - Outside };
        call(app, cpu, sub_696f68, { bits(x * sx + left), bits(top), bits(w * sx), bits(high), bits(Frame), 0, bits(1 - Frame), bits(1), picture });
        beside(app, cpu, Painter{ sub_696f68, sub_696f3b_guest, s_colour, White }, ends, float(word(DisplayWidth)), top, high, s, 0, bits(1), picture);
        leave(cpu);
    }
}

const reg32 GraphicsArrows = 0x6eebf8, ButtonSize = 0xcc, Visible = 0x20;
const float Column = 158, Language = 300;
bool s_options;

void sub_696321(App* app, x86::CPU& cpu)
{
    for (reg32 b = GraphicsArrows; b < GraphicsArrows + 8 * ButtonSize; b += ButtonSize)
        word(b + Visible) = 0;
    s_options = true;
    sub_696321_guest(app, cpu);
    s_options = false;
    struct Line { const char* name; const char* buttons; float top; };
    static const Line s_lines[] = { { "Accelerate:", "Cross or R", 69 }, { "Brake and Reverse:", "Square or L", 130 },
                                    { "Nitro:", "Circle", 190 }, { "Camera:", "Triangle", 255 } };
    static reg32 s_texts[8];
    if (!s_texts[0])
        for (int i = 0; i < 4; ++i)
            s_texts[2 * i] = guestText(s_lines[i].name), s_texts[2 * i + 1] = guestText(s_lines[i].buttons);
    const reg32 one = bits(1), size = bits(20);
    for (int i = 0; i < 4; ++i)
    {
        call(app, cpu, sub_6929ca, { one, one, 0, one });
        call(app, cpu, sub_6928da_guest, { s_texts[2 * i], bits(Column), bits(s_lines[i].top), size });
        call(app, cpu, sub_6929ca, { one, one, one, one });
        call(app, cpu, sub_6928da_guest, { s_texts[2 * i + 1], bits(Column), bits(s_lines[i].top + 25), size });
    }
}

inline bool graphicsText(const x86::CPU& cpu) { return s_options && realArgument(cpu, 1) == Column && realArgument(cpu, 2) < Language; }

void sub_69285b(App* app, x86::CPU& cpu)
{
    if (graphicsText(cpu))
        leave(cpu);
    else
        sub_69285b_guest(app, cpu);
}

void sub_6928da(App* app, x86::CPU& cpu)
{
    if (graphicsText(cpu))
        leave(cpu);
    else
        sub_6928da_guest(app, cpu);
}
}
}

namespace cgame
{
void sub_661eda_guest(App* app, x86::CPU& cpu);
void sub_661e7a_guest(App* app, x86::CPU& cpu);
void sub_667166_guest(App* app, x86::CPU& cpu);
void sub_66718a(App* app, x86::CPU& cpu);
void sub_667178_guest(App* app, x86::CPU& cpu);
void sub_662f5e_guest(App* app, x86::CPU& cpu);
void sub_6637ed_guest(App* app, x86::CPU& cpu);
void sub_663ec9_guest(App* app, x86::CPU& cpu);
void sub_663975_guest(App* app, x86::CPU& cpu);
void sub_663a6e_guest(App* app, x86::CPU& cpu);
void sub_66374a_guest(App* app, x86::CPU& cpu);
void sub_662eeb_guest(App* app, x86::CPU& cpu);

namespace native
{
enum : reg32 { DisplayWidth = 0x67177c, DisplayHeight = 0x671780, ScaleX = 0x671784, ScaleY = 0x671788, Pointers = 0x671770, White = 0x68b590 };
enum : reg32 { View = 0x689c7c, Across = 0x10, High = 0x14, Least = 0x66d0c4, Most = 0x66d1ec };

enum Side { AtLeft, InMiddle, AtRight };
Side s_side = InMiddle;
const float RightMargin = 6;

inline float scale()
{
    number(ScaleX) = number(ScaleY);
    return number(ScaleY);
}
inline float shift(float scale)
{
    return (float(word(DisplayWidth)) - 640 * scale) * 0.5f * float(s_side) - (s_side == AtRight ? RightMargin : 0.0f);
}

void sub_661e24(App*, x86::CPU& cpu)
{
    const float s = scale();
    float &x = *pointer<float>(cpu, 0), &y = *pointer<float>(cpu, 1);
    x = x * s + shift(s);
    y *= s;
    leave(cpu);
}

void sub_661e41(App*, x86::CPU& cpu)
{
    const float s = scale();
    float &x = *pointer<float>(cpu, 0), &y = *pointer<float>(cpu, 1), &w = *pointer<float>(cpu, 2), &h = *pointer<float>(cpu, 3);
    x = x * s + shift(s);
    y *= s, w *= s, h *= s;
    leave(cpu);
}

Colour s_colour;

void sub_667178(App* app, x86::CPU& cpu)
{
    s_colour.remember(argument(cpu, 0));
    sub_667178_guest(app, cpu);
}

void sub_661e7a(App* app, x86::CPU& cpu)
{
    const float x = realArgument(cpu, 0), y = realArgument(cpu, 1), w = realArgument(cpu, 2), h = realArgument(cpu, 3);
    const float s = scale(), left = shift(s);
    if (x > 0.5f || x + w < 639.5f || w <= 0 || s_side != InMiddle || left < 1)
    {
        sub_661e7a_guest(app, cpu);
        return;
    }
    const reg32 t1 = argument(cpu, 5), t2 = argument(cpu, 7), picture = argument(cpu, 8);
    const float s1 = realArgument(cpu, 4), s2 = realArgument(cpu, 6), across = s2 - s1;
    const float ends[2] = { left, left + 640 * s }, edge[2] = { s1 + across * (-x / w + Outside), s1 + across * ((640 - x) / w - Outside) };
    call(app, cpu, sub_66718a, { bits(x * s + left), bits(y * s), bits(w * s), bits(h * s), bits(s1 + across * Frame), t1,
                                 bits(s2 - across * Frame), t2, picture });
    beside(app, cpu, Painter{ sub_66718a, sub_667178_guest, s_colour, White }, ends, float(word(DisplayWidth)), y * s, h * s, edge, t1, t2, picture);
    leave(cpu);
}

void sub_661eda(App* app, x86::CPU& cpu)
{
    if (isPicture(cpu, Pointers))
        leave(cpu);
    else
        sub_661eda_guest(app, cpu);
}

inline void atSide(App* app, x86::CPU& cpu, Function draw, Side side)
{
    const Side before = s_side;
    s_side = side;
    draw(app, cpu);
    s_side = before;
}
void sub_6637ed(App* app, x86::CPU& cpu) { atSide(app, cpu, sub_6637ed_guest, AtLeft); }
void sub_663975(App* app, x86::CPU& cpu) { atSide(app, cpu, sub_663975_guest, AtLeft); }
void sub_662eeb(App* app, x86::CPU& cpu) { atSide(app, cpu, sub_662eeb_guest, AtLeft); }
void sub_662f5e(App* app, x86::CPU& cpu) { atSide(app, cpu, sub_662f5e_guest, AtRight); }
void sub_663ec9(App* app, x86::CPU& cpu) { atSide(app, cpu, sub_663ec9_guest, AtRight); }
void sub_663a6e(App* app, x86::CPU& cpu) { atSide(app, cpu, sub_663a6e_guest, AtRight); }
void sub_66374a(App* app, x86::CPU& cpu) { atSide(app, cpu, sub_66374a_guest, AtRight); }

float s_chosen;

void sub_6658da(App*, x86::CPU& cpu)
{
    float &across = number(View + Across), &high = number(View + High);
    if (across < number(Least))
        across = 1.0f;
    if (number(Most) < across)
        across = number(Most);
    s_chosen = across;
    high = across * 0.75f;
    across = degrees(2 * atanf(tanf(radians(high) * 0.5f) * float(word(DisplayWidth)) / float(word(DisplayHeight))));
    leave(cpu);
}

void sub_667166(App* app, x86::CPU& cpu)
{
    const reg32 view = argument(cpu, 0);
    const int32_t w = int32_t(word(view + 8)), h = int32_t(word(view + 12));
    if (s_chosen > 0 && w > 0 && h > 0 && (w != int32_t(word(DisplayWidth)) || h != int32_t(word(DisplayHeight))))
    {
        const int box[4] = { int32_t(word(view)), int32_t(word(view + 4)), w, h };
        gl::rearView(box);
        number(view + Across) = s_chosen;
        number(view + High) = degrees(2 * atanf(tanf(radians(s_chosen) * 0.5f) * float(h) / float(w)));
    }
    sub_667166_guest(app, cpu);
}
}
}
