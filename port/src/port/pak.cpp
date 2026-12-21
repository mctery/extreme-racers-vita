#include "pak.h"

#include <platform/config.h>
#include <platform/cores.h>
#include <platform/log.h>
#include <platform/perf.h>
#include <platform/sync.h>
#include <platform/time.h>
#include <psp2/io/fcntl.h>
#include <psp2/kernel/sysmem.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstring>
#include <unordered_map>
#include <vector>

extern "C" {
#include "../third_party/libdeflate/libdeflate.h"
}

namespace port { namespace pak
{

namespace
{

const uint32_t Piece = 128 * 1024;
const uint32_t LeftForOthers = 16 * 1024 * 1024;
enum State : uint8_t { Missing, Loading, There };

std::string s_path;                             // where it is read from
std::string s_name;                             // the host path that the game's files are opened by
SceUID s_file = -1;
uint32_t s_size;
uint8_t* s_memory;                              // null: no room, entries are read from the card each time
std::vector<std::atomic<uint8_t>> s_pieces;
std::vector<Entry> s_entries;                   // by their place in the archive
std::unordered_map<std::string, uint32_t> s_byName;
std::atomic<uint32_t> s_wanting;                // threads that wait for the card
pf::Mutex& lock() { static pf::Mutex s_lock("pak", false); return s_lock; }

bool readCard(uint32_t offset, void* to, uint32_t bytes)
{
    pf::LockGuard guard(lock());
    uint8_t* out = static_cast<uint8_t*>(to);
    for (int attempt = 0; bytes && attempt < 3; ++attempt)
    {
        if (sceIoLseek(s_file, offset, SCE_SEEK_SET) == SceOff(offset))
            while (bytes)
            {
                const int n = sceIoRead(s_file, out, bytes);
                if (n <= 0)
                    break;
                out += n, offset += uint32_t(n), bytes -= uint32_t(n);
            }
        if (!bytes)
            break;
        // The console was suspended, or the card was busy: once more with the file opened anew.
        pf::logError("pak: reading at %u failed", unsigned(offset));
        const SceUID again = sceIoOpen(s_path.c_str(), SCE_O_RDONLY, 0);
        if (again >= 0)
            sceIoClose(s_file), s_file = again;
    }
    return !bytes;
}

// False when another thread is at it.
bool load(uint32_t piece)
{
    uint8_t expected = Missing;
    if (!s_pieces[piece].compare_exchange_strong(expected, Loading))
        return expected == There;
    const uint32_t from = piece * Piece;
    const bool good = readCard(from, s_memory + from, std::min(Piece, s_size - from));
    s_pieces[piece].store(good ? There : Missing, std::memory_order_release);
    return good;
}

void ensure(uint32_t offset, uint32_t bytes)
{
    if (!bytes || offset >= s_size)
        return;
    for (uint32_t p = offset / Piece, last = std::min(offset + bytes - 1, s_size - 1) / Piece; p <= last; ++p)
    {
        if (s_pieces[p].load(std::memory_order_acquire) == There)
            continue;
        ++s_wanting;
        for (int tries = 0; !load(p) && tries < 20000; ++tries)
            pf::sleepUs(250);
        --s_wanting;
    }
}

int readAhead(void*)
{
    const uint32_t started = pf::perf::now();
    for (uint32_t p = 0; p < s_pieces.size(); ++p)
    {
        while (s_wanting)
            pf::sleepMs(2);
        load(p);
    }
    pf::logInfo("pak: all of it in memory after %u ms", unsigned((pf::perf::now() - started) / 1000));
    return 0;
}

uint32_t value(const uint8_t* p, int bytes)
{
    uint32_t v = 0;
    for (int i = bytes; i--; )
        v = v << 8 | p[i];
    return v;
}

std::string plain(const char* name, size_t length)
{
    std::string s(name, length);
    for (char& c : s)
        c = c == '\\' ? '/' : char(tolower(c));
    return s;
}

}

void start(const std::string& path, const std::string& name)
{
    s_path = path;
    s_name = name.empty() ? path : name;
    s_file = sceIoOpen(path.c_str(), SCE_O_RDONLY, 0);
    if (s_file < 0)
        return;
    s_size = uint32_t(sceIoLseek(s_file, 0, SCE_SEEK_END));
    // The directory at the end.
    std::vector<uint8_t> tail(std::min<uint32_t>(s_size, 22 + 1024));
    if (tail.size() < 22 || !readCard(s_size - uint32_t(tail.size()), tail.data(), uint32_t(tail.size())))
        return;
    size_t end = tail.size() - 22;
    while (end && value(&tail[end], 4) != 0x06054b50)
        --end;
    if (value(&tail[end], 4) != 0x06054b50)
        return;
    const uint32_t count = value(&tail[end + 10], 2), bytes = value(&tail[end + 12], 4), from = value(&tail[end + 16], 4);
    std::vector<uint8_t> directory(bytes);
    if (from > s_size || bytes > s_size - from || !readCard(from, directory.data(), bytes))
        return;
    std::vector<std::pair<Entry, std::string>> all;
    for (size_t at = 0, i = 0; i < count && at + 46 <= bytes && value(&directory[at], 4) == 0x02014b50; ++i)
    {
        const uint8_t* p = &directory[at];
        const uint32_t method = value(p + 10, 2), name = value(p + 28, 2), next = 46 + name + value(p + 30, 2) + value(p + 32, 2);
        if (at + next > bytes)
            break;
        if (method == 0 || method == 8)
            all.emplace_back(Entry{ value(p + 42, 4), value(p + 20, 4), value(p + 24, 4), method == 0 }, plain(reinterpret_cast<const char*>(p + 46), name));
        at += next;
    }
    std::sort(all.begin(), all.end(), [](const std::pair<Entry, std::string>& a, const std::pair<Entry, std::string>& b) { return a.first.header < b.first.header; });
    for (const auto& e : all)
    {
        s_byName[e.second] = uint32_t(s_entries.size());
        s_entries.push_back(e.first);
    }
    SceKernelFreeMemorySizeInfo info = {};
    info.size = sizeof(info);
    sceKernelGetFreeMemorySize(&info);
    const uint32_t room = (s_size + 0xfff) & ~0xfffu;
    if (pf::Config::getBool("preload", true) && uint32_t(info.size_user) >= room + LeftForOthers)
    {
        const SceUID block = sceKernelAllocMemBlock("pak", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, room, nullptr);
        void* base = nullptr;
        if (block >= 0 && sceKernelGetMemBlockBase(block, &base) >= 0)
        {
            s_pieces = std::vector<std::atomic<uint8_t>>((s_size + Piece - 1) / Piece);
            s_memory = static_cast<uint8_t*>(base);
            (new pf::Thread("pak", &readAhead, nullptr, 100, 64 * 1024, pf::cores::mask(pf::cores::Io)))->start();
        }
    }
    pf::logInfo("pak: %u files, %s; %u KB of memory were free", unsigned(s_entries.size()), s_memory ? "kept in memory" : "read from the card", unsigned(info.size_user) / 1024);
}

const Entry* find(const std::string& name)
{
    const auto it = s_byName.find(name);
    return it == s_byName.end() ? nullptr : &s_entries[it->second];
}

const Entry* holding(uint32_t offset)
{
    const auto after = std::upper_bound(s_entries.begin(), s_entries.end(), offset, [](uint32_t o, const Entry& e) { return o < e.header; });
    return after == s_entries.begin() || offset - (after - 1)->header > 30 + 1024 ? nullptr : &*(after - 1);
}

bool read(const Entry& e, Bytes& out)
{
    uint8_t header[30];
    if (s_memory)
        ensure(e.header, sizeof(header)), memcpy(header, s_memory + e.header, sizeof(header));
    else if (!readCard(e.header, header, sizeof(header)))
        return false;
    const uint32_t from = e.header + 30 + value(header + 26, 2) + value(header + 28, 2);
    if (value(header, 4) != 0x04034b50 || from > s_size || e.packed > s_size - from)
        return false;
    Bytes own;
    const uint8_t* packed = s_memory + from;
    if (s_memory)
        ensure(from, e.packed);
    else
    {
        own.allocate(e.packed);
        if (!readCard(from, own.data.get(), e.packed))
            return false;
        packed = own.data.get();
    }
    out.allocate(e.size);
    if (e.stored)
    {
        memcpy(out.data.get(), packed, std::min(e.size, e.packed));
        return true;
    }
    libdeflate_decompressor* d = libdeflate_alloc_decompressor();
    const bool good = d && libdeflate_deflate_decompress(d, packed, e.packed, out.data.get(), e.size, nullptr) == LIBDEFLATE_SUCCESS;
    libdeflate_free_decompressor(d);
    if (!good)
        pf::logError("pak: the entry at %u is damaged", unsigned(e.header));
    return good;
}

const uint8_t* memory(const std::string& path, uint32_t* size)
{
    if (!s_memory || path.size() != s_name.size() || strcasecmp(path.c_str(), s_name.c_str()))
        return nullptr;
    *size = s_size;
    return s_memory;
}

void need(const uint8_t* from, uint32_t bytes) { ensure(uint32_t(from - s_memory), bytes); }

}}
