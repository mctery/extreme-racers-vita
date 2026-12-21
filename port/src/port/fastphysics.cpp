// game.exe: moving a box through the world, which the cars do many times in each step of the race (20 per second). The
// calculations are those of the translated functions, in the same order and precision, so the cars drive the same.
#include "native.h"

#include <cmath>

using namespace port::native;

namespace game
{

void sub_401aad_guest(App* app, x86::CPU& cpu);
void sub_401932_guest(App* app, x86::CPU& cpu);

namespace
{

struct Plane { float normal[3], distance; };
struct Node { reg32 plane; int32_t front, back; };              // below 0 there is nothing more: Solid or free
struct World { reg32 unused[3], planes, nodes; };
struct Box { float axes[3][3], sizes[3]; };                     // half of its sizes
struct Hit { float place[3], normal[3], distance, fraction; reg32 inside, allInside; };
enum : int32_t { Solid = -2, Free = -1 };

inline double dot(const float* a, const float* b) { return double(a[2]) * b[2] + double(a[1]) * b[1] + double(a[0]) * b[0]; }

// How far the box goes to both sides of a plane through its middle.
inline float reachOf(const Plane& p, const Box& box)
{
    const float c = float(fabs(double(float(dot(p.normal, box.axes[2]) * box.sizes[2]))));
    const float b = float(fabs(double(float(dot(p.normal, box.axes[1]) * box.sizes[1]))) + c);
    return float(fabs(double(float(dot(p.normal, box.axes[0]) * box.sizes[0]))) + b);
}

int32_t touched(const World& world, int32_t node, const Box& box, const float* place)      // 0x401932: Solid or Free
{
    const Plane* planes = at<Plane>(world.planes);
    const Node* nodes = at<Node>(world.nodes);
    int32_t stack[256];
    int count = 1;
    stack[0] = node;
    while (count)
    {
        const int32_t n = stack[--count];
        if (n == Solid)
            return Solid;
        if (n < 0 || count > 250)
            continue;
        const Plane& p = planes[nodes[n].plane];
        const float reach = reachOf(p, box);
        const double d = dot(p.normal, place) - p.distance;
        if (d - reach < 0)
            stack[count++] = nodes[n].back;
        if (d + reach >= 0)
            stack[count++] = nodes[n].front;
    }
    return Free;
}

struct Way { const World& world; const Box& box; Hit& hit; const Plane* planes; const Node* nodes; };

// 0x401aad: from and to are the ends of the part of the way in this node, begin and end how far along the way they are. to
// moves back to the first hit. Not 0: there was one.
reg32 move(const Way& w, int32_t number, const float* from, float* to, float begin, float end)
{
    const double Margin = 0.001f;
    reg32 result = 0;
    float middles[2][3];
    int used = 0;
    for (;;)
    {
        if (number < 0)
        {
            if (number == Solid)
                w.hit.inside = 1;
            else
                w.hit.allInside = 0;
            return result;
        }
        const Node& node = w.nodes[number];
        const Plane& p = w.planes[node.plane];
        const double d0 = float(dot(p.normal, from) - p.distance);
        double d1 = float(dot(p.normal, to) - p.distance);
        const double reach = reachOf(p, w.box);
        const float direction[3] = { float(double(to[0]) - from[0]), float(double(to[1]) - from[1]), float(double(to[2]) - from[2]) };
        const bool forward = dot(direction, p.normal) > 0;
        // First the side it comes from, then the other one.
        const int32_t first = forward ? node.back : node.front, second = forward ? node.front : node.back;
        const double side = forward ? -reach : reach, margin = forward ? Margin : -Margin;
        const auto split = [&](double a, double b, float* middle)
        {
            double f = (a + margin) / (a - b);
            if (f < 0) f = 0;
            if (f > 1) f = 1;
            for (int i = 0; i < 3; ++i)
                middle[i] = float((double(to[i]) - from[i]) * f + from[i]);
            return float((double(end) - begin) * f + begin);
        };
        reg32 here = 0;
        {
            const double a = d0 + side, b = d1 + side;
            const bool inA = forward ? a < 0 : a >= 0, inB = forward ? b < 0 : b >= 0;
            if (inA && inB)
                here = move(w, first, from, to, begin, end);
            else if (inA || inB)
            {
                float middle[3];
                const float until = split(a, b, middle);
                here = move(w, first, from, middle, begin, until);
            }
            if (here)
            {
                end = w.hit.fraction;
                memcpy(to, w.hit.place, 12);
                d1 = float(dot(p.normal, to) - p.distance);
            }
        }
        result |= here;
        const double a = d0 - side, b = d1 - side;
        const bool inA = forward ? a >= 0 : a < 0, inB = forward ? b >= 0 : b < 0;
        if (!inA && !inB)
            return result;
        if (!(inA && inB))
        {
            float* middle = middles[used ^= 1];                 // from may still be the other one
            const float until = split(a, b, middle);
            if (touched(w.world, second, w.box, middle) != Free)
            {
                if (until >= w.hit.fraction)
                    return result;
                w.hit.fraction = until;
                memcpy(w.hit.place, middle, 12);
                w.hit.distance = forward ? -p.distance : p.distance;
                for (int i = 0; i < 3; ++i)
                    w.hit.normal[i] = forward ? -p.normal[i] : p.normal[i];
                return result | 1;
            }
            from = middle;
            begin = until;
        }
        number = second;
    }
}

}

namespace native
{

void sub_401aad(App* app, x86::CPU& cpu)        // world, box, node, from, to, begin, end, what has been hit
{
    UNLESS_NATIVE(sub_401aad)
    const World& world = *pointer<World>(cpu, 0);
    const Way w = { world, *pointer<Box>(cpu, 1), *pointer<Hit>(cpu, 7), at<Plane>(world.planes), at<Node>(world.nodes) };
    cpu.eax = move(w, int32_t(argument(cpu, 2)), pointer<float>(cpu, 3), pointer<float>(cpu, 4), *at<float>(cpu.esp + 24), *at<float>(cpu.esp + 28));
    leave(cpu);
}

void sub_401932(App* app, x86::CPU& cpu)        // world, node, box, place
{
    UNLESS_NATIVE(sub_401932)
    cpu.eax = argument(cpu, 0) ? reg32(touched(*pointer<World>(cpu, 0), int32_t(argument(cpu, 1)), *pointer<Box>(cpu, 2), pointer<float>(cpu, 3))) : reg32(Free);
    leave(cpu);
}

}
}
