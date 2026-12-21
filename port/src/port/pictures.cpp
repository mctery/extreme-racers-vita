#include "pictures.h"
#include "blockcompress.h"

#include <platform/config.h>
#include <platform/cores.h>
#include <platform/gxm.h>
#include <platform/log.h>
#include <platform/perf.h>
#include <platform/render.h>
#include <platform/sync.h>
#include <platform/texture.h>
#include <psp2/kernel/threadmgr.h>
#include <algorithm>
#include <arm_neon.h>
#include <csetjmp>
#include <cstdio>
#include <cstring>
#include <deque>

extern "C" {
#include "../third_party/jpeg/jpeglib.h"
}

namespace port { namespace pictures
{

namespace
{

struct Errors
{
    jpeg_error_mgr manager;             // first: the library knows only this part
    jmp_buf back;
};

void leave(j_common_ptr c) { longjmp(reinterpret_cast<Errors*>(c->err)->back, 1); }
void quiet(j_common_ptr) {}

bool readJpeg(const pak::Bytes& file, bool rgba, pak::Bytes& pixels, uint32_t* width, uint32_t* height)
{
    jpeg_decompress_struct c;
    Errors errors;
    c.err = jpeg_std_error(&errors.manager);
    errors.manager.error_exit = leave;
    errors.manager.output_message = quiet;
    if (setjmp(errors.back))
    {
        jpeg_destroy_decompress(&c);
        return false;
    }
    jpeg_create_decompress(&c);
    jpeg_mem_src(&c, file.data.get(), file.size);
    jpeg_read_header(&c, TRUE);
    c.out_color_space = rgba ? JCS_EXT_RGBA : JCS_EXT_BGRA;
    jpeg_start_decompress(&c);
    *width = c.output_width;
    *height = c.output_height;
    const uint32_t row = c.output_width * 4;
    pixels.allocate(row * c.output_height);
    while (c.output_scanline < c.output_height)
    {
        JSAMPROW rows[4];
        const uint32_t first = c.output_scanline, count = std::min<uint32_t>(4, c.output_height - first);
        for (uint32_t i = 0; i < count; ++i)
            rows[i] = pixels.data.get() + (c.output_height - 1 - first - i) * row;
        jpeg_read_scanlines(&c, rows, count);
    }
    jpeg_finish_decompress(&c);
    jpeg_destroy_decompress(&c);
    return true;
}

bool readTga(const pak::Bytes& file, bool rgba, pak::Bytes& pixels, uint32_t* width, uint32_t* height, bool* alpha)
{
    const uint8_t* h = file.data.get();
    if (file.size < 18 || h[2] != 2 || (h[16] != 24 && h[16] != 32))
        return false;
    const uint32_t w = h[12] | h[13] << 8, rows = h[14] | h[15] << 8, bytes = h[16] / 8;
    const uint32_t from = 18 + h[0] + (h[1] == 1 ? (h[5] | h[6] << 8) * h[7] / 8 : 0);
    if (!w || !rows || from > file.size || w * rows > (file.size - from) / bytes)
        return false;
    pixels.allocate(w * rows * 4);
    const uint8_t* p = h + from;
    uint8_t* o = pixels.data.get();
    uint32_t n = w * rows;
    uint8x8_t least = vdup_n_u8(255);
    uint8_t lowest = 255;
    for (; n >= 8; n -= 8, p += 8 * bytes, o += 32)
    {
        uint8x8x4_t q;
        if (bytes == 4)
            q = vld4_u8(p);
        else
        {
            const uint8x8x3_t t = vld3_u8(p);
            q = uint8x8x4_t{ { t.val[0], t.val[1], t.val[2], vdup_n_u8(255) } };
        }
        least = vmin_u8(least, q.val[3]);
        if (rgba)
            std::swap(q.val[0], q.val[2]);
        vst4_u8(o, q);
    }
    for (; n; --n, p += bytes, o += 4)
    {
        o[0] = p[rgba ? 2 : 0], o[1] = p[1], o[2] = p[rgba ? 0 : 2], o[3] = bytes == 4 ? p[3] : 255;
        lowest = std::min(lowest, o[3]);
    }
    uint8_t lanes[8];
    vst1_u8(lanes, least);
    for (uint8_t v : lanes)
        lowest = std::min(lowest, v);
    *width = w;
    *height = rows;
    *alpha = lowest < 255;
    return true;
}

}

bool decode(const pak::Entry& entry, bool jpeg, bool rgba, pak::Bytes& pixels, uint32_t* width, uint32_t* height, bool* alpha)
{
    pak::Bytes file;
    *alpha = false;
    return pak::read(entry, file) && (jpeg ? readJpeg(file, rgba, pixels, width, height) : readTga(file, rgba, pixels, width, height, alpha));
}

void halve(const uint32_t* from, uint32_t width, uint32_t height, uint32_t* to)
{
    const uint32_t w = std::max(1u, width / 2), h = std::max(1u, height / 2), right = width > 1 ? 1 : 0, below = height > 1 ? width : 0;
    for (uint32_t y = 0; y < h; ++y)
    {
        const uint32_t* a = from + 2 * y * width, * b = a + below;
        uint32_t x = 0;
        for (; right && x + 4 <= w; x += 4, a += 8, b += 8)
        {
            const uint32x4x2_t p = vld2q_u32(a), q = vld2q_u32(b);
            const uint8x16_t p0 = vreinterpretq_u8_u32(p.val[0]), p1 = vreinterpretq_u8_u32(p.val[1]), q0 = vreinterpretq_u8_u32(q.val[0]), q1 = vreinterpretq_u8_u32(q.val[1]);
            const uint16x8_t low = vaddq_u16(vaddl_u8(vget_low_u8(p0), vget_low_u8(p1)), vaddl_u8(vget_low_u8(q0), vget_low_u8(q1)));
            const uint16x8_t high = vaddq_u16(vaddl_u8(vget_high_u8(p0), vget_high_u8(p1)), vaddl_u8(vget_high_u8(q0), vget_high_u8(q1)));
            vst1q_u8(reinterpret_cast<uint8_t*>(to), vcombine_u8(vrshrn_n_u16(low, 2), vrshrn_n_u16(high, 2)));
            to += 4;
        }
        for (; x < w; ++x, a += 2, b += 2)
        {
            const uint32_t p[4] = { a[0], a[right], b[0], b[right] };
            uint32_t v = 0;
            for (int c = 0; c < 32; c += 8)
                v |= ((p[0] >> c & 255) + (p[1] >> c & 255) + (p[2] >> c & 255) + (p[3] >> c & 255) + 2) / 4 << c;
            *to++ = v;
        }
    }
}

// ---- Jobs ----------------------------------------------------------------------------------------------------------

struct Job
{
    enum State : uint8_t { Waiting, Working, Ready, Failed };
    Request request;
    State   state = Waiting;
    bool    unwanted = false;
    Picture picture;
};

namespace
{

struct Shop
{
    pf::Mutex lock{"pictures", false};
    pf::CondVar done{"pictures_done", lock};
    pf::Semaphore work{"pictures_work", 0};
    std::deque<Job*> waiting;
    std::vector<pf::render::TextureStorage*> dropped;  // GPU memory of pictures nobody wanted any more
    Counts counts = {};
    bool open = false;
};
Shop& shop() { static Shop s_shop; return s_shop; }

// The levels into GPU memory, which the CPU writes slowly: better here than on the main thread. Without room they stay.
void place(Picture& out)
{
    namespace texture = pf::texture;
    const texture::Format format = !out.compressed ? texture::FormatARGB8888 : out.alpha ? texture::FormatBC2 : texture::FormatBC1;
    const pf::render::TextureDesc desc = { format, uint8_t(out.count), false, false, uint16_t(out.width), uint16_t(out.height) };
    pf::gxm::Device& gpu = pf::gxm::Device::get();
    out.storage = gpu.createTexture(desc);
    if (!out.storage)
        return;
    for (uint32_t i = 0; i < out.count; ++i)
        gpu.writeTexture(out.storage, 0, i, out.levels[i].data.get(), texture::levelPitch(format, out.width, i));
    std::vector<pak::Bytes>().swap(out.levels);
    __asm__ volatile("dsb" ::: "memory");          // written through before the GPU is told to read it
}

bool make(const Request& r, Picture& out)
{
    pak::Bytes pixels;
    uint32_t w, h;
    if (!decode(*r.entry, r.jpeg, false, pixels, &w, &h, &out.alpha) || (w & (w - 1)) || (h & (h - 1)))
        return false;
    uint32_t* p = reinterpret_cast<uint32_t*>(pixels.data.get());
    const auto smaller = [&] { halve(p, w, h, p); w = std::max(1u, w / 2), h = std::max(1u, h / 2); };
    for (int i = 0; (i < r.halvings && (w > 16 || h > 16)) || w > r.largest || h > r.largest; ++i)
        smaller();
    out.width = w, out.height = h;
    // Pictures of the menus and the display have no smaller copies; those stay as they are.
    out.compressed = r.copies && (w | h) > 1 && w >= 8 && h >= 8;
    for (;;)
    {
        out.levels.emplace_back();
        pak::Bytes& level = out.levels.back();
        if (out.compressed)
        {
            level.allocate(compressedBytes(w, h, out.alpha));
            compress(p, w, h, out.alpha, level.data.get());
        }
        else if (!r.copies)
            level = std::move(pixels);
        else
        {
            level.allocate(w * h * 4);
            memcpy(level.data.get(), p, w * h * 4);
        }
        if (!r.copies || (w | h) == 1)
            break;
        smaller();
    }
    out.count = uint32_t(out.levels.size());
    place(out);
    return true;
}

void work(Job* job)                     // with the lock held, which is given up meanwhile
{
    Shop& s = shop();
    job->state = Job::Working;
    s.lock.unlock();
    const uint32_t started = pf::perf::now();
    const bool good = make(job->request, job->picture);
    static const int s_delay = pf::Config::getInt("picture_delay", 0);     // for tests: as long as on the Vita
    if (s_delay > 0)
        sceKernelDelayThread(s_delay * 1000);
    const uint32_t took = pf::perf::now() - started;
    s.lock.lock();
    s.counts.workUs += took;
    ++s.counts.done;
    job->state = good ? Job::Ready : Job::Failed;
    if (job->unwanted)
    {
        if (job->picture.storage)
            s.dropped.push_back(job->picture.storage);
        delete job;
    }
    s.done.broadcast();
}

int helper(void*)
{
    Shop& s = shop();
    for (;;)
    {
        s.work.wait();
        pf::LockGuard guard(s.lock);
        if (s.waiting.empty())
            continue;                   // somebody did it himself
        Job* job = s.waiting.front();
        s.waiting.pop_front();
        work(job);
    }
    return 0;
}

}

Job* begin(const Request& request)
{
    Shop& s = shop();
    Job* job = new Job();
    job->request = request;
    pf::LockGuard guard(s.lock);
    static const bool s_threaded = pf::Config::getBool("picture_threads", true);
    if (!s_threaded)
    {
        work(job);
        return job;
    }
    if (!s.open)
    {
        s.open = true;
        for (int mask : { int(pf::Thread::Cpu1), int(pf::Thread::Cpu2), int(pf::Thread::Cpu3) })
            if (mask != pf::Thread::Cpu3 || pf::cores::hasCore3())
                (new pf::Thread("pictures", &helper, nullptr, 120, 128 * 1024, mask))->start();     // below the picture and the sound, above the unpacking of music
    }
    s.waiting.push_back(job);
    s.work.post();
    return job;
}

bool ready(const Job* job)
{
    pf::LockGuard guard(shop().lock);
    return job->state >= Job::Ready;
}

Picture* finish(Job* job)
{
    Shop& s = shop();
    pf::LockGuard guard(s.lock);
    if (job->state < Job::Ready)
    {
        const uint32_t started = pf::perf::now();
        if (job->state == Job::Waiting)
        {
            s.waiting.erase(std::find(s.waiting.begin(), s.waiting.end(), job));
            work(job);
        }
        while (job->state < Job::Ready)
            s.done.wait();
        ++s.counts.waited;
        s.counts.waitedUs += pf::perf::now() - started;
    }
    return job->state == Job::Ready ? &job->picture : nullptr;
}

void drop(Job* job)
{
    Shop& s = shop();
    {
        pf::LockGuard guard(s.lock);
        if (job->state == Job::Working)
        {
            job->unwanted = true;
            return;
        }
        if (job->state == Job::Waiting)
            s.waiting.erase(std::find(s.waiting.begin(), s.waiting.end(), job));
    }
    if (job->picture.storage)                           // made, and not taken
        pf::gxm::Device::get().release(job->picture.storage);
    delete job;
}

void releaseDropped()
{
    Shop& s = shop();
    std::vector<pf::render::TextureStorage*> dropped;
    {
        pf::LockGuard guard(s.lock);
        if (s.dropped.empty())
            return;
        dropped.swap(s.dropped);
    }
    for (pf::render::TextureStorage* storage : dropped)
        pf::gxm::Device::get().release(storage);
}

Counts counts()
{
    Shop& s = shop();
    pf::LockGuard guard(s.lock);
    const Counts c = s.counts;
    s.counts = Counts();
    return c;
}

}}
