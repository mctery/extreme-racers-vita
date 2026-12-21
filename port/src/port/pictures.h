#pragma once
#include "pak.h"
#include <vector>

namespace pf { namespace render { struct TextureStorage; } }

namespace port { namespace pictures
{

struct Request
{
    const pak::Entry* entry;
    bool     jpeg;
    bool     copies;
    uint32_t largest;
    int      halvings;
};

struct Picture
{
    uint32_t width = 0, height = 0;
    bool     compressed = false, alpha = false;
    uint32_t count = 0;
    pf::render::TextureStorage* storage = nullptr;
    std::vector<pak::Bytes> levels;
};

bool decode(const pak::Entry& entry, bool jpeg, bool rgba, pak::Bytes& pixels, uint32_t* width, uint32_t* height, bool* alpha);
void halve(const uint32_t* from, uint32_t width, uint32_t height, uint32_t* to);

struct Job;
Job* begin(const Request& request);
bool ready(const Job* job);
Picture* finish(Job* job);
void drop(Job* job);
void releaseDropped();

struct Counts { uint32_t done, waited, waitedUs, workUs; };
Counts counts();

}}
