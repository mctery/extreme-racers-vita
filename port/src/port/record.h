#pragma once
// SuperChix '76 replaces the clock through this for its frame comparisons. Here it is always the real one.
#include <psp2/kernel/processmgr.h>
#include <cstdint>
namespace port { inline uint64_t clockUs() { return sceKernelGetProcessTimeWide(); } }
