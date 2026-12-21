// Extreme Racers for the PS Vita: starts the translated game.exe with the user's own game files, from the installer
// (app0:ExtremeRacers/, when it was built with them) or from ux0:data/ExtremeRacers/, which comes first and also holds the
// settings, the progress and the log.
#include "guest_module.h"
#include "opengl.h"
#include "pak.h"
#include "snapshot.h"

#include <fpu.h>
#include <game.h>
#include <lib/file.h>
#include <lib/guest.h>
#include <lib/registry.h>
#include <native.h>
#include <platform/config.h>
#include <platform/cores.h>
#include <platform/gxm.h>
#include <platform/log.h>
#include <platform/perf.h>
#include <winapi/kernel32.h>
#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/power.h>
#include <sys/stat.h>
#include <cstring>
#include <string>

extern "C" {
int          _newlib_heap_size_user      = 64 * 1024 * 1024;
unsigned int sceUserMainThreadStackSize  = 4 * 1024 * 1024;
}

namespace renderer { void registerModule(win32::WinApplication& app); }
namespace gamex86 { void registerModule(win32::WinApplication& app); }
namespace cgame { void registerModule(win32::WinApplication& app); }
namespace ui { void registerModule(win32::WinApplication& app); }
namespace pf { extern void (*g_showFatal)(const char* message); }
namespace port { void notice(const std::string& title, const std::string& text); void showFatal(const char* message); }

static const char s_version[] = "0.6";             // build.py reads it as well
static const std::string s_data = "ux0:data/ExtremeRacers";
static const std::string s_base = "app0:ExtremeRacers";

static bool exists(const std::string& path)
{
    struct stat status;
    return stat(path.c_str(), &status) == 0;
}

// A file of the game: the one in the data folder, else the one in the installer.
static std::string gameFile(const std::string& name)
{
    const std::string data = s_data + "/" + name, base = s_base + "/" + name;
    return exists(data) || !exists(base) ? data : base;
}

int main(int, char**)
{
    scePowerSetArmClockFrequency(444);
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    scePowerSetGpuXbarClockFrequency(166);
    mkdir("ux0:data", 0777);
    mkdir(s_data.c_str(), 0777);
    pf::logInit((s_data + "/er.log").c_str());
    pf::logInfo("Extreme Racers port %s starting", s_version);
    x86::fpuSelfTest();
    pf::Config::load(gameFile("er.cfg").c_str());
    pf::cores::init();
    pf::perf::init(pf::Config::getBool("timing_log", false), false);
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    pf::g_showFatal = &port::showFatal;

    GuestModule exe, drawing, rules, client, menu;
    const bool installed = exists(s_base);
    pf::logInfo("game files: %s", installed ? "in the installer and the data folder" : "in the data folder");
    if (!exe.load(gameFile("game.exe"), "374cb6347dfd863d01d02951846b1269b30d4ca140090f60a17dd9af268f5646", 0, nullptr)
        || !drawing.load(gameFile("rendererx86.dll"), "0da6a488f9850ee4c9c89d3c5d4dcc3a5fee6e5f47ce6a1cc489f9aa082fe863", 0x560000, "rendererx86.dll")
        || !rules.load(gameFile("game/gamex86.dll"), "253bf2401c8f6fb89ac2c519df3d76cf5653e3a3aec58f7878fc4bff381510d6", 0x630000, "gamex86.dll")
        || !client.load(gameFile("game/cgamex86.dll"), "14b865e4a6e54cc1322faab801795105f5a211dacd276367c846b9b73dee4a36", 0x660000, "cgamex86.dll")
        || !menu.load(gameFile("game/uix86.dll"), "92df9f9fa83e8f5311a91c7b3c1b4063f36a0c2b1359e23453a4c2eaa113a5fe", 0x690000, "uix86.dll"))
    {
        port::notice("Game files needed", "The game's files are missing or of another version. Build the installer with the files of "
                     "your installed Extreme Racers, or copy that folder to the memory card, so that this file exists:\n\n"
                     "    ux0:data/ExtremeRacers/game.exe");
        pf::g_showFatal = nullptr;
        pf::fatal("the game files are missing or another version");
    }
    // The renderer chooses its window from a table of 14 sizes (r_mode). All of them become the Vita's.
    const uint32_t screen[2] = { 960, 544 };
    for (uint32_t mode = 0; mode < 14; ++mode)
        drawing.patch(0x592030 + mode * 16, screen, sizeof(screen));

    std::vector<win32::Section> sections = exe.sections;
    for (const GuestModule* m : { &drawing, &rules, &client, &menu })
        sections.insert(sections.end(), m->sections.begin(), m->sections.end());
    if (!pf::gxm::Device::get().init())
        pf::fatal("graphics initialisation failed");
    win32::File::setDataDirectory((s_data + "/").c_str());
    if (installed)
        win32::File::setBaseDirectory((s_base + "/").c_str());
    win32::registry::load((s_data + "/registry.txt").c_str());
    port::pak::start(gameFile("game/game.pak"), s_data + "/game/game.pak");
    win32::kernel32::setModulePath("C:\\game.exe");
    win32::kernel32::setResourceSection(0x400000, exe.resources);
    {
        game::Application app("\"C:\\game.exe\"", sections);
        gl::install(&app);
        renderer::registerModule(app);
        gamex86::registerModule(app);
        cgame::registerModule(app);
        ui::registerModule(app);
        if (!win32::File::setCurrentDirectory("C:\\"))
            pf::fatal("the game folder is missing");
        pf::logInfo("entering the game");
        if (*pf::Config::getString("snapshot", ""))
            port::snapshot(pf::Config::getString("snapshot", ""));
        app.execute();
    }
    pf::logInfo("exiting");
    gl::shutdown();
    pf::gxm::Device::get().shutdown();
    pf::logShutdown();
    sceKernelExitProcess(0);
    return 0;
}
