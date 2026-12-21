#pragma once
// game.pak, the ZIP archive with everything the game loads. All of it is read into memory, what is wanted at once first and the
// rest while nothing is wanted; entries are unpacked with libdeflate, by any thread.
#include <cstdint>
#include <memory>
#include <string>

namespace port { namespace pak
{

struct Entry
{
    uint32_t header;                    // where its header lies in the archive; the data follows
    uint32_t packed, size;
    bool     stored;
};

struct Bytes                            // without the zeros that std::vector begins with
{
    std::unique_ptr<uint8_t[]> data;
    uint32_t size = 0;
    void allocate(uint32_t bytes) { data.reset(new uint8_t[bytes]); size = bytes; }
};

// Once, before the others. name: the host path that win32::File opens it by, when that is not where it lies (the installer's).
void start(const std::string& path, const std::string& name = std::string());
const Entry* find(const std::string& name);         // in lower case, with '/'
const Entry* holding(uint32_t offset);              // the entry whose data begins there
bool read(const Entry& entry, Bytes& out);

// The whole archive in memory, null when there was no room for it; parts of it have to be asked for before they are read.
const uint8_t* memory(const std::string& path, uint32_t* size);
void need(const uint8_t* from, uint32_t bytes);

}}
