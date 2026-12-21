#pragma once
#include <psp2/kernel/processmgr.h>
#include <cstdint>
namespace port { inline uint64_t clockUs() { return sceKernelGetProcessTimeWide(); } }
