#pragma once
// What the native versions of translated functions share (fast*.cpp, surfaces.cpp). Their arguments lie on the guest's stack
// behind the return address; the caller removes them. translated=1 in er.cfg runs the translated functions, to compare.
#include <game.h>
#include <lib/winapp.h>
#include <platform/config.h>
#include <algorithm>
#include <cstring>
#include <initializer_list>

namespace port { namespace native
{

using x86::reg32;
typedef win32::WinApplication App;

template<class T> inline T* at(reg32 address) { return reinterpret_cast<T*>(win32::g_guestBase + address); }
inline reg32& word(reg32 address) { return *at<reg32>(address); }
inline reg32 argument(const x86::CPU& cpu, int n) { return word(cpu.esp + 4 + 4 * n); }
template<class T> inline T* pointer(const x86::CPU& cpu, int n) { return at<T>(argument(cpu, n)); }
inline void leave(x86::CPU& cpu) { cpu.esp += 4; }

inline bool translated()
{
    static const bool s_translated = pf::Config::getBool("translated", false);
    return s_translated;
}
#define UNLESS_NATIVE(name) if (__builtin_expect(port::native::translated(), 0)) { name##_guest(app, cpu); return; }

// Calls of translated functions: by name, and by address where the game has a pointer. The translation leaves out putting back
// ebx, esi, edi and ebp where every caller it knows keeps them itself. They return eax.
typedef void (*Function)(App*, x86::CPU&);

template<class Run> inline reg32 callWith(x86::CPU& cpu, std::initializer_list<reg32> arguments, const Run& run)
{
    const reg32 esp = cpu.esp, ebx = cpu.ebx, esi = cpu.esi, edi = cpu.edi, ebp = cpu.ebp;
    reg32 slot = cpu.esp = esp - 4 - 4 * reg32(arguments.size());
    word(slot) = 0;
    for (reg32 a : arguments)
        word(slot += 4) = a;
    run();
    cpu.esp = esp, cpu.ebx = ebx, cpu.esi = esi, cpu.edi = edi, cpu.ebp = ebp;
    return cpu.eax;
}

inline reg32 call(App* app, x86::CPU& cpu, Function function, std::initializer_list<reg32> arguments)
{
    return callWith(cpu, arguments, [&] { function(app, cpu); });
}

inline reg32 callAt(App* app, x86::CPU& cpu, reg32 function, std::initializer_list<reg32> arguments)
{
    return callWith(cpu, arguments, [&] { cpu.ip = function; app->dynamic_call(function, cpu); });
}

// A setting of the engine by its number, as game.exe keeps them. More than a half means yes.
inline float setting(reg32 number)
{
    enum : reg32 { Count = 0x504104, List = 0x504108, Value = 0x8c };
    return int(number) > 0 && int(number) < int(word(Count)) ? *at<float>(word(word(List) + 4 * number) + Value) : 0.0f;
}

}}
