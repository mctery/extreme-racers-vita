#ifndef PLATFORM_SHA256_H_
#define PLATFORM_SHA256_H_

#include <cstddef>
#include <cstdint>
#include <string>

namespace pf
{

class Sha256
{
public:
    Sha256();
    void add(const uint8_t* data, size_t size);
    std::string hex();

private:
    uint32_t m_h[8];
    uint8_t  m_buffer[64];
    size_t   m_used = 0;
    uint64_t m_size = 0;
};

std::string sha256Hex(const uint8_t* data, size_t size);

}

#endif
