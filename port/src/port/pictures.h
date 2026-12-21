#pragma once
// Reads the pictures of game.pak (TGA and JPEG) and makes what the GPU wants of them: smaller copies, compressed, in GPU memory.
// Threads on the other cores do it while the game goes on; who needs a picture that is not ready waits for it or does it.
#include "pak.h"
#include <vector>

namespace pf { namespace render { struct TextureStorage; } }

namespace port { namespace pictures
{

struct Request
{
    const pak::Entry* entry;
    bool     jpeg;
    bool     copies;                    // with all smaller copies
    uint32_t largest;                   // greatest width and height
    int      halvings;                  // r_picmip
};

struct Picture
{
    uint32_t width = 0, height = 0;     // of the first level
    bool     compressed = false, alpha = false;         // BC1, or BC2 with alpha; else 0xAARRGGBB
    uint32_t count = 0;                 // levels
    pf::render::TextureStorage* storage = nullptr;      // the texture in GPU memory; until the main thread takes it, the picture's
    std::vector<pak::Bytes> levels;     // or these, when the GPU memory was full
};

// The pixels, the bottom row first as OpenGL has it, as 0xAARRGGBB or (rgba) as bytes r g b a.
bool decode(const pak::Entry& entry, bool jpeg, bool rgba, pak::Bytes& pixels, uint32_t* width, uint32_t* height, bool* alpha);
void halve(const uint32_t* from, uint32_t width, uint32_t height, uint32_t* to);        // to may be from

struct Job;
Job* begin(const Request& request);
bool ready(const Job* job);
Picture* finish(Job* job);              // null: not a picture
void drop(Job* job);
void releaseDropped();                  // the GPU memory of pictures that were dropped while they were made: on the main thread

struct Counts { uint32_t done, waited, waitedUs, workUs; };     // since the last call: pictures, those waited for
Counts counts();

}}
