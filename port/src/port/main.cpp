#include "guest_module.h"
#include "installer.h"
#include "notice.h"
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

static const char s_version[] = "0.7";
static const std::string s_data = "ux0:data/ExtremeRacers";
static const std::string s_base = "app0:ExtremeRacers";

static bool exists(const std::string& path)
{
    struct stat status;
    return stat(path.c_str(), &status) == 0;
}

static std::string gameFile(const std::string& name)
{
    const std::string data = s_data + "/" + name, base = s_base + "/" + name;
    return exists(data) || !exists(base) ? data : base;
}

static void unpackGame()
{
    const uint64_t start = sceKernelGetProcessTimeWide();
    std::string report;
    bool good;
    {
        port::Progress progress("Unpacking the game", "The game's files are taken from extreme_racers.exe in "
                                "ux0:data/ExtremeRacers/. This happens only once.");
        good = port::installer::unpack(s_data, [&](uint64_t done, uint64_t total) { progress.set(done, total); }, report);
    }
    pf::logInfo("unpacking: %s, %llu ms", report.c_str(), (unsigned long long)((sceKernelGetProcessTimeWide() - start) / 1000));
    if (!good)
    {
        port::notice("The game could not be unpacked", report);
        pf::g_showFatal = nullptr;
        pf::fatal("unpacking failed");
    }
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
    if (!installed && port::installer::present(s_data) && !port::installer::complete(s_data))
        unpackGame();
    if (!exists(gameFile(port::installer::HintName)) && exists(gameFile("game/game.pak")))
    {
        std::string report;
        port::installer::makeHint(gameFile("game/game.pak"), s_data, report);
        pf::logInfo("nitro hint: %s", report.c_str());
    }
    pf::logInfo("game files: %s", installed ? "in the installer and the data folder" : "in the data folder");
    if (!exe.load(gameFile("game.exe"), "374cb6347dfd863d01d02951846b1269b30d4ca140090f60a17dd9af268f5646", 0, nullptr)
        || !drawing.load(gameFile("rendererx86.dll"), "0da6a488f9850ee4c9c89d3c5d4dcc3a5fee6e5f47ce6a1cc489f9aa082fe863", 0x560000, "rendererx86.dll")
        || !rules.load(gameFile("game/gamex86.dll"), "253bf2401c8f6fb89ac2c519df3d76cf5653e3a3aec58f7878fc4bff381510d6", 0x630000, "gamex86.dll")
        || !client.load(gameFile("game/cgamex86.dll"), "14b865e4a6e54cc1322faab801795105f5a211dacd276367c846b9b73dee4a36", 0x660000, "cgamex86.dll")
        || !menu.load(gameFile("game/uix86.dll"), "92df9f9fa83e8f5311a91c7b3c1b4063f36a0c2b1359e23453a4c2eaa113a5fe", 0x690000, "uix86.dll"))
    {
        port::notice("Game files needed", "The game's files are missing or of another version. Copy GameTop's installer "
                     "extreme_racers.exe, or the folder of the installed game, to the memory card, so that one of these "
                     "files exists:\n\n    ux0:data/ExtremeRacers/extreme_racers.exe\n    ux0:data/ExtremeRacers/game.exe");
        pf::g_showFatal = nullptr;
        pf::fatal("the game files are missing or another version");
    }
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
