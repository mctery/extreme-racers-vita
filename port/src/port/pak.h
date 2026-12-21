#pragma once
#include <cstdint>
#include <memory>
#include <string>

namespace port { namespace pak
{

struct Entry
{
    uint32_t header;
    uint32_t packed, size;
    bool     stored;
};

struct Bytes
{
    std::unique_ptr<uint8_t[]> data;
    uint32_t size = 0;
    void allocate(uint32_t bytes) { data.reset(new uint8_t[bytes]); size = bytes; }
};

void start(const std::string& path, const std::string& name = std::string());
const Entry* find(const std::string& name);
const Entry* holding(uint32_t offset);
bool read(const Entry& entry, Bytes& out);

const uint8_t* memory(const std::string& path, uint32_t* size);
void need(const uint8_t* from, uint32_t bytes);

}}
