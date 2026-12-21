#ifndef WINAPI_BASS_H_
#define WINAPI_BASS_H_
// BASS 2.3 as game.exe uses it (src/port/bass.cpp).
#include <winapi/types.h>
#include <x86.h>
#define ER_ARGS WinApplication* app, x86::CPU& cpu
namespace win32
{
class WinApplication;
namespace bass
{
DWORD BASS_SampleSetInfo(ER_ARGS, DWORD sample, x86::reg32 info);
DWORD BASS_ChannelSetPosition(ER_ARGS, DWORD channel, DWORD low, DWORD high);
DWORD BASS_MusicFree(ER_ARGS, DWORD music);
DWORD BASS_ChannelSet3DPosition(ER_ARGS, DWORD channel, const float* position, const float* orientation, const float* velocity);
DWORD BASS_ChannelSet3DAttributes(ER_ARGS, DWORD channel, int mode, float nearest, float farthest, int inside, int outside, int outerVolume);
DWORD BASS_ErrorGetCode(ER_ARGS);
DWORD BASS_Set3DPosition(ER_ARGS, const float* position, const float* velocity, const float* front, const float* top);
void BASS_Apply3D(ER_ARGS);
DWORD BASS_MusicLoad(ER_ARGS, DWORD memory, x86::reg32 file, DWORD offset, DWORD length, DWORD flags, DWORD frequency);
DWORD BASS_ChannelSetAttributes(ER_ARGS, DWORD channel, int frequency, int volume, int pan);
DWORD BASS_ChannelStop(ER_ARGS, DWORD channel);
DWORD BASS_SampleStop(ER_ARGS, DWORD sample);
DWORD BASS_StreamFree(ER_ARGS, DWORD stream);
DWORD BASS_StreamCreateFile(ER_ARGS, DWORD memory, x86::reg32 file, DWORD offset, DWORD length, DWORD flags);
DWORD BASS_SampleLoad(ER_ARGS, DWORD memory, x86::reg32 file, DWORD offset, DWORD length, DWORD most, DWORD flags);
DWORD BASS_SampleGetChannel(ER_ARGS, DWORD sample, DWORD fresh);
DWORD BASS_SampleGetInfo(ER_ARGS, DWORD sample, x86::reg32 info);
DWORD BASS_Stop(ER_ARGS);
DWORD BASS_Free(ER_ARGS);
DWORD BASS_SetConfig(ER_ARGS, DWORD option, DWORD value);
DWORD BASS_GetVersion(ER_ARGS);
DWORD BASS_Init(ER_ARGS, int device, DWORD frequency, DWORD flags, DWORD window, x86::reg32 guid);
DWORD BASS_Set3DFactors(ER_ARGS, float distance, float rolloff, float doppler);
DWORD BASS_SetEAXParameters(ER_ARGS, int environment, float volume, float decay, float damp);
DWORD BASS_ChannelPlay(ER_ARGS, DWORD channel, DWORD restart);
}
}
#undef ER_ARGS
#endif
