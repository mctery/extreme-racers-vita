// The engine's console text also goes into the log (console_log=on in er.cfg).
#include <lib/guest.h>
#include <lib/winapp.h>
#include <native.h>
#include <platform/config.h>
#include <platform/log.h>
#include <cstring>
#include <string>

namespace rc { bool g_translated = false; }

namespace game
{
void sub_4048b7_guest(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{
void sub_4048b7(win32::WinApplication* app, x86::CPU& cpu)      // the function every console message goes through
{
    static const bool s_on = pf::Config::getBool("console_log", false);
    static std::string s_line;
    if (s_on)
    {
        x86::reg32 address;
        memcpy(&address, win32::g_guestBase + cpu.esp + 4, 4);
        for (uint16_t c; memcpy(&c, win32::g_guestBase + address, 2), c; address += 2)
        {
            if (c != '\n')
                s_line += c < 128 ? char(c) : '?';
            else if (!s_line.empty())
            {
                pf::logInfo("| %s", s_line.c_str());
                s_line.clear();
            }
        }
    }
    sub_4048b7_guest(app, cpu);
}
}
}
