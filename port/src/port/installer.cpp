#include "installer.h"
#include "nitro_ring.h"

#include <platform/sha256.h>
#include <sys/stat.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "../third_party/libdeflate/libdeflate.h"
#include "../third_party/lzma/LzmaDec.h"

namespace port { namespace installer
{

const char HintName[] = "game/textures/lang_independent_gui/nitrohelp_txt.tga";

namespace
{

struct Packed
{
    const char* name;
    uint32_t    chunk;
    uint32_t    packed;
    uint32_t    size;
    bool        filtered;
    const char* sha256;
};

const uint64_t InstallerSize = 41751216;
const uint32_t SetupData = 0x277ba74, FileData = 0xde00;
const char Version[] = "Inno Setup Setup Data (5.5.7)";
const Packed Files[] =
{
    { "game.exe", 0x2344c, 81363, 205312, true, "374cb6347dfd863d01d02951846b1269b30d4ca140090f60a17dd9af268f5646" },
    { "rendererx86.dll", 0x3be7b, 109752, 242688, true, "0da6a488f9850ee4c9c89d3c5d4dcc3a5fee6e5f47ce6a1cc489f9aa082fe863" },
    { "game/autoexec.cfg", 0x56c37, 1152, 3198, false, "ce3f7d6049cc5a93507442e8a697df2e92a949f7428ec55c61e7f6dd3e768f9d" },
    { "game/cgamex86.dll", 0x570ca, 31991, 77824, true, "14b865e4a6e54cc1322faab801795105f5a211dacd276367c846b9b73dee4a36" },
    { "game/gamex86.dll", 0x26fb67d, 24392, 61440, true, "253bf2401c8f6fb89ac2c519df3d76cf5653e3a3aec58f7878fc4bff381510d6" },
    { "game/uix86.dll", 0x2701b49, 31720, 86016, true, "92df9f9fa83e8f5311a91c7b3c1b4063f36a0c2b1359e23453a4c2eaa113a5fe" },
    { "game/engine_sounds/engine.wav", 0x2709744, 410909, 573426, false, "282c8e7b708b0ec9a42f50cc8831024101b28f53e853191e4fa1d83a6b23cddf" },
    { "game/game.pak", 0x5edd4, 40487062, 42745044, false, "c2f09431bb846542fd1ed5e00b07095c5800797e5d0bb150320d8e5f2a44580a" },
};
const char* const Folders[] = { "game", "game/engine_sounds", "game/textures", "game/textures/lang_independent_gui" };

const char HintMember[] = "textures/lang_independent_gui/nitrohelp_txt.tga";
const char HintSha256[] = "ea7a0e0679183f107db53fc54a14017f8d7d3897bf2a855d4843499b6851c917";
const uint32_t HintSize = 65580, HintWidth = 512, HintHeight = 32;
const uint32_t ClearFrom = 122, ClearTo = 189, RingAt = 139;

void* allocate(ISzAllocPtr, size_t size) { return malloc(size); }
void release(ISzAllocPtr, void* address) { free(address); }
const ISzAlloc Allocator = { allocate, release };

class File
{
public:
    File(const std::string& path, const char* mode) : m_file(fopen(path.c_str(), mode)) {}
    ~File() { close(); }
    FILE* get() const { return m_file; }
    bool close()
    {
        const bool good = !m_file || fclose(m_file) == 0;
        m_file = nullptr;
        return good;
    }

private:
    FILE* m_file;
};

bool exists(const std::string& path)
{
    struct stat status;
    return stat(path.c_str(), &status) == 0;
}

uint32_t little(const uint8_t* p, int bytes)
{
    uint32_t value = 0;
    for (int i = bytes - 1; i >= 0; --i)
        value = value << 8 | p[i];
    return value;
}

std::string hashOf(const std::string& path)
{
    File in(path, "rb");
    if (!in.get())
        return std::string();
    pf::Sha256 sha;
    std::vector<uint8_t> buffer(1 << 18);
    size_t n;
    while ((n = fread(buffer.data(), 1, buffer.size(), in.get())) > 0)
        sha.add(buffer.data(), n);
    return sha.hex();
}

bool replace(const std::string& part, const std::string& to)
{
    remove(to.c_str());
    return rename(part.c_str(), to.c_str()) == 0;
}

void unfilter(uint8_t* b, size_t n)
{
    size_t i = 0;
    while (i < n)
    {
        const uint8_t c = b[i++];
        if (c != 0xe8 && c != 0xe9)
            continue;
        if (0x10000 - (i - 1) % 0x10000 < 5)
            continue;
        if (i + 4 > n)
            break;
        if (b[i + 3] == 0x00 || b[i + 3] == 0xff)
        {
            const uint32_t at = uint32_t(i + 4) & 0xffffff;
            const uint32_t rel = (uint32_t(b[i]) | uint32_t(b[i + 1]) << 8 | uint32_t(b[i + 2]) << 16) - at;
            b[i] = uint8_t(rel);
            b[i + 1] = uint8_t(rel >> 8);
            b[i + 2] = uint8_t(rel >> 16);
            if (rel & 0x800000)
                b[i + 3] = uint8_t(~b[i + 3]);
        }
        i += 4;
    }
}

bool extract(FILE* installer, const Packed& p, const std::string& to, const Progress& progress, uint64_t& done, uint64_t total,
             std::string& report)
{
    uint8_t head[4 + LZMA_PROPS_SIZE];
    if (fseek(installer, long(FileData + p.chunk), SEEK_SET) || fread(head, 1, sizeof(head), installer) != sizeof(head)
        || memcmp(head, "zlb\x1a", 4))
    {
        report = std::string(p.name) + " is not where it should be in extreme_racers.exe.";
        return false;
    }
    CLzmaDec decoder;
    LzmaDec_Construct(&decoder);
    if (LzmaDec_Allocate(&decoder, head + 4, LZMA_PROPS_SIZE, &Allocator) != SZ_OK)
    {
        report = "There is not enough memory to unpack the game.";
        return false;
    }
    LzmaDec_Init(&decoder);
    const std::string part = to + ".part";
    File out(part, "wb");
    std::vector<uint8_t> input(1 << 18), output(p.filtered ? p.size : 1 << 18);
    pf::Sha256 sha;
    size_t inPos = 0, inLen = 0, left = p.packed;
    uint32_t made = 0;
    bool good = out.get() != nullptr;
    if (!good)
        report = "Could not write " + part + ".";
    while (good && made < p.size)
    {
        if (inPos == inLen)
        {
            inLen = left ? fread(input.data(), 1, left < input.size() ? left : input.size(), installer) : 0;
            inPos = 0;
            left -= inLen;
            if (!inLen)
            {
                report = std::string(p.name) + " ends early in extreme_racers.exe.";
                good = false;
                break;
            }
        }
        uint8_t* target = p.filtered ? output.data() + made : output.data();
        const uint32_t room = p.filtered ? p.size - made : uint32_t(output.size());
        SizeT outLen = room < p.size - made ? room : p.size - made;
        SizeT inAvail = inLen - inPos;
        ELzmaStatus status;
        if (LzmaDec_DecodeToBuf(&decoder, target, &outLen, input.data() + inPos, &inAvail, LZMA_FINISH_ANY, &status) != SZ_OK
            || (!outLen && !inAvail))
        {
            report = std::string(p.name) + " is damaged in extreme_racers.exe.";
            good = false;
            break;
        }
        inPos += inAvail;
        if (!p.filtered)
        {
            sha.add(target, outLen);
            if (fwrite(target, 1, outLen, out.get()) != outLen)
            {
                report = "Could not write " + to + ". Is the memory card full?";
                good = false;
            }
        }
        made += uint32_t(outLen);
        done += outLen;
        progress(done, total);
    }
    LzmaDec_Free(&decoder, &Allocator);
    if (good && p.filtered)
    {
        unfilter(output.data(), output.size());
        sha.add(output.data(), output.size());
        if (fwrite(output.data(), 1, output.size(), out.get()) != output.size())
        {
            report = "Could not write " + to + ". Is the memory card full?";
            good = false;
        }
    }
    if (!out.close() && good)
    {
        report = "Could not write " + to + ". Is the memory card full?";
        good = false;
    }
    if (good && sha.hex() != p.sha256)
    {
        report = std::string(p.name) + " was not unpacked as expected.";
        good = false;
    }
    if (good && !replace(part, to))
    {
        report = "Could not rename " + part + ".";
        good = false;
    }
    if (!good)
        remove(part.c_str());
    return good;
}

bool member(FILE* pak, const char* name, std::vector<uint8_t>& out)
{
    if (fseek(pak, 0, SEEK_END))
        return false;
    const long size = ftell(pak);
    const long tailSize = size < 65557 ? size : 65557;
    std::vector<uint8_t> tail(size_t(tailSize > 0 ? tailSize : 0));
    if (tail.size() < 22 || fseek(pak, size - tailSize, SEEK_SET) || fread(tail.data(), 1, tail.size(), pak) != tail.size())
        return false;
    long end = long(tail.size()) - 22;
    while (end >= 0 && little(&tail[size_t(end)], 4) != 0x06054b50)
        --end;
    if (end < 0)
        return false;
    const uint8_t* e = &tail[size_t(end)];
    const uint32_t count = little(e + 10, 2), directorySize = little(e + 12, 4), directoryAt = little(e + 16, 4);
    std::vector<uint8_t> directory(directorySize);
    if (fseek(pak, long(directoryAt), SEEK_SET) || fread(directory.data(), 1, directory.size(), pak) != directory.size())
        return false;
    const size_t length = strlen(name);
    for (size_t at = 0, i = 0; i < count && at + 46 <= directory.size(); ++i)
    {
        const uint8_t* c = &directory[at];
        if (little(c, 4) != 0x02014b50)
            return false;
        const uint32_t method = little(c + 10, 2), packed = little(c + 20, 4), plain = little(c + 24, 4);
        const uint32_t nameLength = little(c + 28, 2), extra = little(c + 30, 2), comment = little(c + 32, 2), local = little(c + 42, 4);
        if (nameLength == length && at + 46 + length <= directory.size() && !memcmp(c + 46, name, length))
        {
            uint8_t header[30];
            if (fseek(pak, long(local), SEEK_SET) || fread(header, 1, sizeof(header), pak) != sizeof(header)
                || little(header, 4) != 0x04034b50)
                return false;
            std::vector<uint8_t> data(packed);
            if (fseek(pak, long(local + 30 + little(header + 26, 2) + little(header + 28, 2)), SEEK_SET)
                || fread(data.data(), 1, data.size(), pak) != data.size())
                return false;
            out.assign(plain, 0);
            if (method == 0)
            {
                if (packed != plain)
                    return false;
                out = data;
            }
            else
            {
                libdeflate_decompressor* d = libdeflate_alloc_decompressor();
                const bool good = d && libdeflate_deflate_decompress(d, data.data(), data.size(), out.data(), out.size(), nullptr)
                                           == LIBDEFLATE_SUCCESS;
                if (d)
                    libdeflate_free_decompressor(d);
                if (!good)
                    return false;
            }
            return true;
        }
        at += 46 + nameLength + extra + comment;
    }
    return false;
}

}

bool present(const std::string& folder)
{
    return exists(folder + "/extreme_racers.exe");
}

bool complete(const std::string& folder)
{
    for (const Packed& p : Files)
        if (!exists(folder + "/" + p.name))
            return false;
    return true;
}

bool unpack(const std::string& folder, const Progress& progress, std::string& report)
{
    File installer(folder + "/extreme_racers.exe", "rb");
    if (!installer.get())
    {
        report = "extreme_racers.exe could not be opened.";
        return false;
    }
    char version[sizeof(Version)] = {};
    const bool known = !fseek(installer.get(), 0, SEEK_END) && uint64_t(ftell(installer.get())) == InstallerSize
                       && !fseek(installer.get(), long(SetupData), SEEK_SET)
                       && fread(version, 1, sizeof(version) - 1, installer.get()) == sizeof(version) - 1
                       && !memcmp(version, Version, sizeof(Version) - 1);
    if (!known)
    {
        report = "extreme_racers.exe is not the installer this port knows. It should be the installer of Extreme Racers "
                 "that GameTop gave away, 41,751,216 bytes in size.";
        return false;
    }
    for (const char* f : Folders)
        mkdir((folder + "/" + f).c_str(), 0777);
    uint64_t total = 0, done = 0;
    for (const Packed& p : Files)
        total += p.size;
    unsigned made = 0;
    for (const Packed& p : Files)
    {
        const std::string to = folder + "/" + p.name;
        if (exists(to) && (!strcmp(p.name, "game/autoexec.cfg") || hashOf(to) == p.sha256))
        {
            done += p.size;
            progress(done, total);
            continue;
        }
        if (!extract(installer.get(), p, to, progress, done, total, report))
            return false;
        ++made;
    }
    report = std::to_string(made) + " of " + std::to_string(sizeof(Files) / sizeof(Files[0])) + " files unpacked";
    return true;
}

bool makeHint(const std::string& pak, const std::string& folder, std::string& report)
{
    File in(pak, "rb");
    std::vector<uint8_t> tga;
    if (!in.get() || !member(in.get(), HintMember, tga))
    {
        report = std::string(HintMember) + " could not be read from " + pak;
        return false;
    }
    in.close();
    if (tga.size() != HintSize || tga[0] || tga[2] != 2 || little(&tga[12], 2) != HintWidth || little(&tga[14], 2) != HintHeight
        || tga[16] != 32 || tga[17] != 8)
    {
        report = std::string(HintMember) + " is not the picture this port knows";
        return false;
    }
    for (uint32_t y = 0; y < HintHeight; ++y)
    {
        uint8_t* row = &tga[18 + (HintHeight - 1 - y) * HintWidth * 4];
        memset(row + ClearFrom * 4, 0, (ClearTo - ClearFrom) * 4);
        memcpy(row + RingAt * 4, NitroRing + y * 32 * 4, 32 * 4);
    }
    if (pf::sha256Hex(tga.data(), tga.size()) != HintSha256)
    {
        report = "the new hint for the nitro is not as expected";
        return false;
    }
    for (const char* f : Folders)
        mkdir((folder + "/" + f).c_str(), 0777);
    const std::string to = folder + "/" + HintName, part = to + ".part";
    File out(part, "wb");
    const bool written = out.get() && fwrite(tga.data(), 1, tga.size(), out.get()) == tga.size();
    if (!out.close() || !written || !replace(part, to))
    {
        remove(part.c_str());
        report = "could not write " + to;
        return false;
    }
    report = "made";
    return true;
}

}}
