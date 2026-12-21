// Tests only: the command "snap <name>" of a test script, or snapshot=start in er.cfg before the game starts, writes the
// memory and the registers of the main thread to <name>.snap.
// scripts/replay.py goes on from there on a computer and tells where the time of the Vita's processor goes, which the
// emulator cannot tell.
#include "snapshot.h"

#include <lib/guest.h>
#include <platform/log.h>
#include <psp2/io/fcntl.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string>

extern "C" char __executable_start[];

namespace port
{

namespace
{

// Like setjmp: returns 0; the replay starts behind the call with 1.
__attribute__((naked, noinline)) uint32_t saveRegisters(uint32_t*)
{
    asm("stmia r0!, {r4-r11}\n"
        "str sp, [r0], #4\n"
        "str lr, [r0], #4\n"
        "vstmia r0!, {d8-d15}\n"
        "vmrs r1, fpscr\n"
        "str r1, [r0], #4\n"
        "mrc p15, 0, r1, c13, c0, 3\n"
        "str r1, [r0], #4\n"
        "mov r0, #0\n"
        "bx lr");
}

struct Header { uint32_t registers[28], thread, marker, guest; } s_header;      // r4-r11, sp, lr, d8-d15, fpscr, tls

// Without the C library's files: they take memory from the heap that is being written.
void write(SceUID file, uint32_t address, uint32_t size)
{
    const uint32_t Chunk = 0x4000;
    static uint8_t s_zero[Chunk];
    for (uint32_t end = address + size; address < end; address += Chunk)
    {
        const uint32_t head[2] = { address, std::min(Chunk, end - address) };
        const void* data = reinterpret_cast<const void*>(uintptr_t(address));
        if (!memcmp(data, s_zero, head[1]))
            continue;
        sceIoWrite(file, head, sizeof(head));
        sceIoWrite(file, data, head[1]);
    }
}

}

void snapshot(const char* name)
{
    s_header.thread = sceKernelGetThreadId();
    s_header.marker = uint32_t(uintptr_t(&snapshot));
    s_header.guest = uint32_t(uintptr_t(win32::g_guestBase));
    void* heap = malloc(64);
    const SceUID file = sceIoOpen((std::string("ux0:data/ExtremeRacers/") + name + ".snap").c_str(), SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    // Code, data, the C library's heap, the guest's memory, this thread's stack.
    const void* const inside[5] = { __executable_start, &s_header, heap, win32::g_guestBase + 0x400000, __builtin_frame_address(0) };
    SceKernelMemBlockInfo info[5];
    memset(info, 0, sizeof(info));
    for (int i = 0; i < 5; ++i)
    {
        info[i].size = sizeof(info[i]);
        if (sceKernelGetMemBlockInfoByAddr(const_cast<void*>(inside[i]), &info[i]) < 0)
            info[i].mappedSize = 0;
        pf::logInfo("snapshot: %08x, %u bytes", unsigned(uintptr_t(info[i].mappedBase)), unsigned(info[i].mappedSize));
    }
    free(heap);
    if (file < 0 || saveRegisters(s_header.registers))
        return;
    sceIoWrite(file, &s_header, sizeof(s_header));
    for (const SceKernelMemBlockInfo& block : info)
        write(file, uint32_t(uintptr_t(block.mappedBase)), block.mappedSize);
    sceIoClose(file);
    pf::logInfo("snapshot: written");
}

}
