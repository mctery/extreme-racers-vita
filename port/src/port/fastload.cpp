// Functions of game.exe and rendererx86.dll that took most of the time of loading, written natively: unpacking game.pak,
// reading pictures and making their smaller copies. Pictures are read by other threads (pictures.h). translated=1 in er.cfg
// runs the translated functions instead.
#include "native.h"
#include "opengl.h"
#include "pak.h"
#include "pictures.h"

#include <lib/file.h>
#include <lib/heap.h>
#include <renderer.h>
#include <algorithm>
#include <cstring>
#include <deque>
#include <string>

using namespace port::native;

namespace game
{
void sub_40eecb_guest(App* app, x86::CPU& cpu);
void sub_406b75_guest(App* app, x86::CPU& cpu);
void sub_4055ea_guest(App* app, x86::CPU& cpu);
}
namespace renderer
{
void sub_5750e6_guest(App* app, x86::CPU& cpu);
void sub_577d10_guest(App* app, x86::CPU& cpu);
void sub_576a60_guest(App* app, x86::CPU& cpu);
void sub_5748a1_guest(App* app, x86::CPU& cpu);
void sub_574c66(App* app, x86::CPU& cpu);
}

namespace
{

std::string narrow(reg32 text)          // a path, in lower case and with '/'
{
    std::string s;
    for (const uint16_t* p = at<uint16_t>(text); *p && s.size() < 200; ++p)
        s += *p == '\\' ? '/' : *p >= 'A' && *p <= 'Z' ? char(*p + 32) : char(*p);
    return s;
}

// Files outside the archive come first.
bool loose(const std::string& name)
{
    std::string path = "C:\\game\\" + name;
    std::replace(path.begin(), path.end(), '/', '\\');
    win32::WIN32_FIND_DATAA data;
    return win32::File::find(path.c_str(), &data);
}

}

namespace game { namespace native
{

void sub_40eecb(App* app, x86::CPU& cpu)        // reads all memory for blocks four times, against paging in Windows
{
    if (translated())
        sub_40eecb_guest(app, cpu);
    else
        leave(cpu);
}

// Unpacks the next bytes of a file of the archive. Here all of it is unpacked at the first call, and the files read last are
// kept: the shadows of the cars are read again for each car, the track twice.
void sub_406b75(App* app, x86::CPU& cpu)
{
    enum : reg32 { Files = 0x504114, FileSize = 0x558, KeptBytes = 2 * 1024 * 1024 };
    struct File { uint32_t kind, start, read, packed; reg32 stream; uint32_t inArchive, size, isPacked; reg32 in; uint32_t inLeft, inTotal; reg32 out; uint32_t outLeft, outTotal; };
    struct Open { uint32_t start = 0; port::pak::Bytes data; };
    static Open s_open[8];
    static std::deque<Open> s_kept;             // the last one first
    static uint32_t s_keptBytes;
    File& f = *at<File>(argument(cpu, 0));
    const reg32 slot = (argument(cpu, 0) - Files) / FileSize;
    if (translated() || slot >= 8)
    {
        sub_406b75_guest(app, cpu);
        return;
    }
    Open& o = s_open[slot];
    if (!f.outTotal || o.start != f.start || !o.data.data)
    {
        const auto kept = std::find_if(s_kept.begin(), s_kept.end(), [&](const Open& k) { return k.start == f.start; });
        if (f.inArchive && !f.outTotal && kept != s_kept.end() && kept->data.size == f.size)
        {
            o = std::move(*kept);
            s_keptBytes -= o.data.size;
            s_kept.erase(kept);
        }
        else
        {
            const port::pak::Entry* e = f.inArchive ? port::pak::holding(f.start) : nullptr;
            if (f.outTotal || !e || e->size != f.size || e->packed != f.packed || !port::pak::read(*e, o.data))
            {
                o.data = port::pak::Bytes();
                sub_406b75_guest(app, cpu);
                return;
            }
            o.start = f.start;
        }
    }
    const uint32_t n = std::min(f.outLeft, o.data.size - std::min(o.data.size, f.outTotal));
    memcpy(at<uint8_t>(f.out), o.data.data.get() + f.outTotal, n);
    f.out += n, f.outLeft -= n, f.outTotal += n;
    if (f.outTotal >= o.data.size)
    {
        s_keptBytes += o.data.size;
        s_kept.push_front(std::move(o));
        for (; s_keptBytes > KeptBytes; s_kept.pop_back())
            s_keptBytes -= s_kept.back().data.size;
    }
    leave(cpu);
}

// The number of a setting by its name. The engine compares the name with those of all settings, hundreds of times per frame.
void sub_4055ea(App* app, x86::CPU& cpu)
{
    enum : reg32 { Count = 0x504104, List = 0x504108 };
    if (translated())
    {
        sub_4055ea_guest(app, cpu);
        return;
    }
    const auto small = [](uint16_t c) { return uint16_t(c >= 'A' && c <= 'Z' ? c + 32 : c); };
    const auto same = [&](const uint16_t* a, const uint16_t* b) { while (small(*a) == small(*b)) { if (!*a) return true; ++a, ++b; } return false; };
    static uint16_t s_known[1024];
    const uint16_t* name = at<uint16_t>(argument(cpu, 0));
    uint32_t hash = 0;
    for (const uint16_t* p = name; *p; ++p)
        hash = hash * 31 + small(*p);
    uint16_t& known = s_known[(hash ^ hash >> 10) & 1023];
    const reg32 count = word(Count), list = word(List);
    cpu.eax = 0;
    if (known && known < count && word(list + 4 * known) && same(name, at<uint16_t>(word(list + 4 * known))))
        cpu.eax = known;
    else
        for (reg32 i = 1; i < count && !cpu.eax; ++i)
            if (word(list + 4 * i) && same(name, at<uint16_t>(word(list + 4 * i))))
                cpu.eax = i, known = uint16_t(i);
    leave(cpu);
}

}}

namespace renderer { namespace native
{

// Loads the picture of a texture, which is bound: its number, flags, size, then its name.
void sub_5750e6(App* app, x86::CPU& cpu)
{
    enum : reg32 { WholeNumber = 0x623c50, Halvings = 0x622b64, Alpha = 0x100, Turned = 0x40, Cube = 0x80, KeepSize = 2 };
    const reg32 texture = argument(cpu, 0), flags = word(texture + 4);
    const std::string name = narrow(texture + 0x10);
    const bool plain = !translated() && !(flags & (Turned | Cube)) && !loose(name + ".tga");
    const port::pak::Entry* tga = plain ? port::pak::find(name + ".tga") : nullptr;
    const port::pak::Entry* entry = tga ? tga : plain && !loose(name + ".jpg") ? port::pak::find(name + ".jpg") : nullptr;
    if (!entry)
    {
        sub_5750e6_guest(app, cpu);
        return;
    }
    const int halvings = flags & KeepSize ? 0 : int(callAt(app, cpu, word(WholeNumber), { word(Halvings) }));
    const port::pictures::Request request = { entry, !tga, false, 0, halvings };
    // The renderer sets the texture's filters and hands over a picture of one pixel, which stands for the one being made.
    static const reg32 s_fake = win32::heap::allocate(64, true);
    const reg32 picture[5] = { 1, 1, 0xde1, flags, s_fake + 32 };
    memcpy(at<reg32>(s_fake), picture, sizeof(picture));
    gl::expectPicture(&request);
    callAt(app, cpu, 0x574c66, { s_fake });
    gl::expectPicture(nullptr);
    word(texture + 4) = word(s_fake + 12);
    leave(cpu);
}

// Reads a TGA or JPEG file at once, for the sides of cube maps: name, then where width, height, pixels and "has alpha" go.
static bool readPicture(App* app, x86::CPU& cpu, bool jpeg)
{
    const std::string name = narrow(argument(cpu, 0));
    const port::pak::Entry* e = translated() || loose(name) ? nullptr : port::pak::find(name);
    if (!e || !argument(cpu, 1) || !argument(cpu, 2) || !argument(cpu, 3))
        return false;
    port::pak::Bytes pixels;
    uint32_t width = 0, height = 0;
    bool alpha = false;
    if (!port::pictures::decode(*e, jpeg, true, pixels, &width, &height, &alpha))
        return false;
    const reg32 to = callAt(app, cpu, word(0x623c24), { pixels.size });       // memory for a while
    memcpy(at<uint8_t>(to), pixels.data.get(), pixels.size);
    word(argument(cpu, 1)) = width;
    word(argument(cpu, 2)) = height;
    word(argument(cpu, 3)) = to;
    if (argument(cpu, 4))
        word(argument(cpu, 4)) = alpha;
    cpu.eax = 1;
    leave(cpu);
    return true;
}

void sub_577d10(App* app, x86::CPU& cpu) { if (!readPicture(app, cpu, false)) sub_577d10_guest(app, cpu); }
void sub_576a60(App* app, x86::CPU& cpu) { if (!readPicture(app, cpu, true)) sub_576a60_guest(app, cpu); }

void sub_5748a1(App* app, x86::CPU& cpu)        // width, height, pixels, where the picture of half the size goes
{
    if (translated())
        sub_5748a1_guest(app, cpu);
    else
    {
        port::pictures::halve(at<uint32_t>(argument(cpu, 2)), argument(cpu, 0), argument(cpu, 1), at<uint32_t>(argument(cpu, 3)));
        leave(cpu);
    }
}

}}
