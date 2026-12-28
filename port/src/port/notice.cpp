#include <platform/cores.h>
#include <platform/log.h>
#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <string>

#include "notice.h"
#include "notice_font.h"

namespace port
{

namespace
{

const int Width = 960, Height = 544, Margin = 70;
const uint32_t Back = 0xff4a2010, Bar = 0xff2822ce, Title = 0xff28b0fa, Text = 0xfff5fafa, Hint = 0xffb0a8a0;

int letterWidth(char c) { return FontWidths[(c < 32 || c > 126 ? '?' : c) - 32]; }

int width(const std::string& s)
{
    int sum = 0;
    for (char c : s)
        sum += letterWidth(c);
    return sum;
}

uint32_t blend(uint32_t under, uint32_t over, int amount)
{
    uint32_t out = 0xff000000;
    for (int shift = 0; shift < 24; shift += 8)
    {
        const int a = (under >> shift) & 255, b = (over >> shift) & 255;
        out |= uint32_t(a + (b - a) * amount / 15) << shift;
    }
    return out;
}

void line(uint32_t* pixels, int x, int y, const std::string& s, uint32_t colour)
{
    for (char c : s)
    {
        const int i = (c < 32 || c > 126 ? '?' : c) - 32, w = FontWidths[i], stride = (w + 1) / 2;
        for (int row = 0; row < FontHeight && y + row < Height; ++row)
            for (int column = 0; column < w && x + column < Width; ++column)
            {
                const unsigned char pair = FontPixels[FontOffsets[i] + row * stride + column / 2];
                uint32_t& pixel = pixels[(y + row) * Width + x + column];
                pixel = blend(pixel, colour, column & 1 ? pair >> 4 : pair & 15);
            }
        x += w;
    }
}

int paragraph(uint32_t* pixels, int y, const std::string& text, uint32_t colour)
{
    const int room = Width - 2 * Margin;
    std::string current;
    const auto flush = [&] { line(pixels, Margin, y, current, colour); y += FontHeight + 4; current.clear(); };
    for (size_t at = 0; at < text.size(); )
    {
        if (text[at] == '\n' || text[at] == '\r')
        {
            if (text[at] == '\n')
                flush();
            ++at;
            continue;
        }
        size_t end = at;
        while (end < text.size() && text[end] == ' ')
            ++end;
        while (end < text.size() && !strchr(" \r\n", text[end]))
            ++end;
        std::string word = text.substr(at, end - at);
        at = end;
        if (!current.empty() && width(current + word) > room)
            flush();
        if (current.empty())
            word.erase(0, std::min(word.find_first_not_of(' '), word.size()));
        while (width(current + word) > room)
        {
            size_t fit = 0;
            for (int used = width(current); fit < word.size() && used + letterWidth(word[fit]) <= room; ++fit)
                used += letterWidth(word[fit]);
            current += word.substr(0, std::max<size_t>(fit, 1));
            word.erase(0, std::max<size_t>(fit, 1));
            flush();
        }
        current += word;
    }
    if (!current.empty())
        flush();
    return y;
}

uint32_t* canvas(SceUID& block, const std::string& title, const std::string& text)
{
    const SceSize size = (Width * Height * 4 + 0x3ffff) & ~0x3ffff;
    block = sceKernelAllocMemBlock("notice", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, size, nullptr);
    if (block < 0)
        block = sceKernelAllocMemBlock("notice", SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW, (size + 0xfffff) & ~0xfffff, nullptr);
    void* base = nullptr;
    if (block < 0 || sceKernelGetMemBlockBase(block, &base) < 0)
    {
        pf::logError("notice: no memory for the picture: 0x%08x", block);
        return nullptr;
    }
    uint32_t* pixels = static_cast<uint32_t*>(base);
    for (int i = 0; i < Width * Height; ++i)
        pixels[i] = Back;
    for (int i = 100 * Width; i < 106 * Width; ++i)
        pixels[i] = Bar;
    line(pixels, Margin, 54, title, Title);
    paragraph(pixels, 136, text, Text);
    return pixels;
}

void display(void* base)
{
    SceDisplayFrameBuf picture;
    memset(&picture, 0, sizeof(picture));
    picture.size = sizeof(picture);
    picture.base = base;
    picture.pitch = Width;
    picture.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
    picture.width = Width;
    picture.height = Height;
    sceDisplaySetFrameBuf(&picture, SCE_DISPLAY_SETBUF_NEXTFRAME);
}

bool current(SceDisplayFrameBuf& before)
{
    memset(&before, 0, sizeof(before));
    before.size = sizeof(before);
    return sceDisplayGetFrameBuf(&before, SCE_DISPLAY_SETBUF_NEXTFRAME) >= 0 && before.base;
}

std::atomic<void*> s_left{nullptr};

struct Left
{
    SceUID block;
    void*  base;
};

int freeWhenReplaced(SceSize, void* argument)
{
    const Left left = *static_cast<const Left*>(argument);
    SceDisplayFrameBuf now;
    while (current(now) && now.base == left.base)
        sceKernelDelayThread(50 * 1000);
    sceDisplayWaitVblankStart();
    sceDisplayWaitVblankStart();
    const int result = sceKernelFreeMemBlock(left.block);
    pf::logInfo("notice: the picture was replaced and freed: 0x%08x", result);
    void* shown = left.base;
    s_left.compare_exchange_strong(shown, nullptr);
    return sceKernelExitDeleteThread(0);
}

bool before(SceDisplayFrameBuf& picture)
{
    return current(picture) && picture.base != s_left;
}

void restore(bool had, SceDisplayFrameBuf& previous, SceUID block, void* base)
{
    if (had)
    {
        sceDisplaySetFrameBuf(&previous, SCE_DISPLAY_SETBUF_NEXTFRAME);
        sceDisplayWaitVblankStart();
        sceDisplayWaitVblankStart();
        sceKernelFreeMemBlock(block);
        return;
    }
    s_left = base;
    Left left = { block, base };
    const SceUID thread = sceKernelCreateThread("notice", &freeWhenReplaced, 191, 16 * 1024, 0,
                                                pf::cores::mask(pf::cores::Helper), nullptr);
    if (thread < 0 || sceKernelStartThread(thread, sizeof(left), &left) < 0)
        pf::logError("notice: the picture is not freed: 0x%08x", thread);
}

bool pressed()
{
    SceCtrlData pad;
    memset(&pad, 0, sizeof(pad));
    return sceCtrlPeekBufferPositive(0, &pad, 1) > 0
        && (pad.buttons & (SCE_CTRL_CROSS | SCE_CTRL_CIRCLE | SCE_CTRL_SQUARE | SCE_CTRL_TRIANGLE | SCE_CTRL_START));
}

}

void notice(const std::string& title, const std::string& text)
{
    pf::logInfo("notice: %s: %s", title.c_str(), text.c_str());
    SceUID block = -1;
    uint32_t* pixels = canvas(block, title, text);
    if (!pixels)
        return;
    line(pixels, Margin, Height - 70, "Press X to go on", Hint);
    SceDisplayFrameBuf previous;
    const bool had = before(previous);
    for (int step = 0; step < 3; ++step)
        do
        {
            display(pixels);
            sceKernelDelayThread(30 * 1000);
        }
        while (pressed() != (step == 1));
    restore(had, previous, block, pixels);
}

Progress::Progress(const std::string& title, const std::string& text)
{
    pf::logInfo("progress: %s", title.c_str());
    m_pixels = canvas(m_block, title, text);
    m_restore = before(m_before);
    if (m_pixels)
        display(m_pixels);
}

Progress::~Progress()
{
    if (m_pixels)
        restore(m_restore, m_before, m_block, m_pixels);
}

void Progress::set(uint64_t done, uint64_t total)
{
    sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);
    const int percent = total ? int(done * 100 / total) : 0;
    if (!m_pixels || percent == m_shown)
        return;
    m_shown = percent;
    const int left = Margin, right = Width - Margin, top = 330, bottom = 350, filled = left + (right - left) * percent / 100;
    for (int y = top; y < bottom; ++y)
        for (int x = left; x < right; ++x)
            m_pixels[y * Width + x] = x < filled ? Title : Hint;
    for (int y = bottom + 16; y < bottom + 16 + FontHeight && y < Height; ++y)
        for (int x = left; x < right; ++x)
            m_pixels[y * Width + x] = Back;
    line(m_pixels, left, bottom + 16, std::to_string(percent) + "%", Text);
    display(m_pixels);
}

void showFatal(const char* message)
{
    notice("Extreme Racers stopped", std::string(message) + "\n\nMore about it is in ux0:data/ExtremeRacers/er.log.");
}

}
