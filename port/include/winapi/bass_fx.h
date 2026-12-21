#ifndef WINAPI_BASS_FX_H_
#define WINAPI_BASS_FX_H_
#include <winapi/types.h>
#include <x86.h>
namespace win32
{
class WinApplication;
namespace bass_fx
{
DWORD BASS_FX_TempoCreate(WinApplication* app, x86::CPU& cpu, DWORD channel, DWORD flags);
DWORD BASS_FX_TempoSet(WinApplication* app, x86::CPU& cpu, DWORD channel, float tempo, float samplerate, float pitch);
}
}
#endif
