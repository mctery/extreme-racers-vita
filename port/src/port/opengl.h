#pragma once
#include <cstdint>

namespace win32 { class WinApplication; }
namespace x86 { struct CPU; }
namespace port { namespace pictures { struct Request; } }

// opengl32.dll for the translated renderer, drawn with pf::gxm (opengl.cpp).
namespace gl
{
void install(win32::WinApplication* app);
void swap();                // SwapBuffers
void dump();                // logs the draws of the next frame
void shutdown();

// For fastrender.cpp. A surface of a model has this bit in its flags.
const uint32_t ModelSurface = 0x80000000u;
void forgetModels();        // before models are loaded
void mixColours(bool rgb, bool alpha, uint32_t fixed);      // after glColorPointer: what of the array counts; the rest from a colour, red in the lowest byte
bool normalsOn();
void wantLights(const float* centre, float radius);         // for the lit draws that follow

// A surface with the passes of its material (surfaces.cpp). It is drawn without the state that the functions of OpenGL set,
// and leaves that as it is. Addresses are the guest's.
struct Surface
{
    const float* clip;              // projection * modelview, and modelview; null: the matrices of the state
    const float* modelview;
    uint32_t    place;              // surfaces with the same number, unless it is 0, have the same matrices in this frame
    uint32_t    positions, normals, indices, vertices, count;
    bool        strip, model, last; // model: has ModelSurface; last: behind everything, the sky
    uint8_t     cull;               // 1: both sides are drawn, 2: only the front, 3: only the back
};
struct Pass
{
    uint32_t    texture, coordinates, colours;          // colours: 0 without any
    bool        rgb, alpha;         // what of the colours counts; the rest is fixed
    bool        lit, reflection, moved, blend, alphaTest, depthWrite;
    uint32_t    source, target, alphaFunc, depthFunc;
    float       reference, fixed[4];
    float       matrix[6];          // with moved: u' = 0 * u + 1 * v + 2, v' = 3 * u + 4 * v + 5
    const float* turn;              // with reflection: turns the view into the directions of the cube map
};
void drawSurface(win32::WinApplication* app, x86::CPU& cpu, const Surface& surface, const Pass* passes, int count);
uint32_t frameNumber();
void currentColour(float* colour);  // the last one of glColor
void pushModelview(const float* matrix);
void popModelview();

void expectPicture(const port::pictures::Request* request);     // the next glTexImage2D stands for it; null: none
uint32_t picturesPending();         // pictures that other threads are still making

// What the main thread spent its time on in the frame being made. With timing_log=on, each frame over 50 ms gets a line in the
// log that says it.
enum Part { PartPictures, PartUploads, PartSound, PartCount };
void addPart(Part part, uint32_t us, uint32_t bytes = 0);
bool onMainThread();
// The box of the race's window backwards on the display (x, y from the bottom, width, height), from its view (screen.cpp):
// the view in that box ends at its edges (opengl.cpp, clear).
void rearView(const int* box);

// Since the last call.
struct Counters { uint32_t frames, draws, triangles, vertices; };
Counters counters();
}
