// The runtime taken from UG1VITA reads the guest layout through this name. Extreme Racers: the engine, then the renderer
// and the three game modules at the bases generate_er.py gives them; the guest heap starts above them.
#ifndef NFSU_LAYOUT_H_
#define NFSU_LAYOUT_H_
#include <x86.h>
namespace nfsu { namespace layout {
constexpr x86::reg32 imageBase = 0x400000;
constexpr x86::reg32 imageEnd = 0x700000;
}}
#endif
