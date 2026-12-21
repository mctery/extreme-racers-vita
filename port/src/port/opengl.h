#pragma once
#include <cstdint>

namespace win32 { class WinApplication; }
namespace x86 { struct CPU; }
namespace port { namespace pictures { struct Request; } }

namespace gl
{
void install(win32::WinApplication* app);
void swap();
void dump();
void shutdown();

const uint32_t ModelSurface = 0x80000000u;
void forgetModels();
void mixColours(bool rgb, bool alpha, uint32_t fixed);
bool normalsOn();
void wantLights(const float* centre, float radius);

struct Surface
{
    const float* clip;
    const float* modelview;
    uint32_t    place;
    uint32_t    positions, normals, indices, vertices, count;
    bool        strip, model, last;
    uint8_t     cull;
};
struct Pass
{
    uint32_t    texture, coordinates, colours;
    bool        rgb, alpha;
    bool        lit, reflection, moved, blend, alphaTest, depthWrite;
    uint32_t    source, target, alphaFunc, depthFunc;
    float       reference, fixed[4];
    float       matrix[6];
    const float* turn;
};
void drawSurface(win32::WinApplication* app, x86::CPU& cpu, const Surface& surface, const Pass* passes, int count);
uint32_t frameNumber();
void currentColour(float* colour);
void pushModelview(const float* matrix);
void popModelview();

void expectPicture(const port::pictures::Request* request);
uint32_t picturesPending();

enum Part { PartPictures, PartUploads, PartSound, PartCount };
void addPart(Part part, uint32_t us, uint32_t bytes = 0);
bool onMainThread();
void rearView(const int* box);

struct Counters { uint32_t frames, draws, triangles, vertices; };
Counters counters();
}
