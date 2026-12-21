// Window, display and pixel format functions of the engine and the renderer that the runtime does not have.
#include "opengl.h"
#include <winapi/gdi32.h>
#include <winapi/kernel32.h>
#include <winapi/user32.h>
#include <lib/guest.h>
#include <lib/winapp.h>
#include <cstring>

#define ER_ARGS WinApplication* app, x86::CPU& cpu
#define ER_UNUSED RC_USE(app); RC_USE(cpu)

namespace win32
{
namespace user32
{
// The console window of the engine. It is never shown, but without a handle the engine ends at once.
HWND CreateDialogParamA(ER_ARGS, HINSTANCE, x86::reg32, HWND, x86::reg32, LPARAM) { ER_UNUSED; return 0xc0115; }
BOOL EnableWindow(ER_ARGS, HWND, BOOL) { ER_UNUSED; return 0; }
HWND GetDlgItem(ER_ARGS, HWND, int) { ER_UNUSED; return 0; }
BOOL IsDialogMessageA(ER_ARGS, HWND, LPMSG) { ER_UNUSED; return 0; }
LONG ChangeDisplaySettingsA(ER_ARGS, GuestPtr, DWORD) { ER_UNUSED; return 0; }
BOOL EnumDisplaySettingsA(ER_ARGS, LPCSTR, DWORD, GuestPtr) { ER_UNUSED; return 0; }
}
namespace gdi32
{
// One format: 32 bits of colour, 24 of depth, 8 of stencil (opengl.cpp).
int DescribePixelFormat(ER_ARGS, HDC, int format, UINT size, BYTE* out)
{
    ER_UNUSED;
    if (format != 1)
        return 0;
    BYTE d[40] = { 40, 0, 1, 0 };
    const DWORD flags = 1 | 4 | 0x20;           // double buffer, window, OpenGL
    memcpy(d + 4, &flags, 4);
    d[9] = 32;                                  // colour: 8 bits each, alpha on top
    d[10] = 8; d[11] = 16; d[12] = 8; d[13] = 8; d[14] = 8; d[15] = 0; d[16] = 8; d[17] = 24;
    d[23] = 24;                                 // depth
    d[24] = 8;                                  // stencil
    if (out && size >= sizeof(d))
        memcpy(out, d, sizeof(d));
    return 1;
}
BOOL SetPixelFormat(ER_ARGS, HDC, int, GuestPtr) { ER_UNUSED; return 1; }
BOOL SwapBuffers(ER_ARGS, HDC)
{
    app->unlockContext(cpu);
    gl::swap();
    app->lockContext(cpu);
    return 1;
}
BOOL GetDeviceGammaRamp(ER_ARGS, HDC, GuestPtr) { ER_UNUSED; return 0; }
BOOL SetDeviceGammaRamp(ER_ARGS, HDC, const WORD*) { ER_UNUSED; return 1; }
}
namespace kernel32 { BOOL DisableThreadLibraryCalls(ER_ARGS, HMODULE) { ER_UNUSED; return 1; } }
}
