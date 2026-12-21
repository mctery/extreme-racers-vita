// The Vita's controls as the engine's own keys, mouse and joystick. The renderer normally reads them with DirectInput and hands
// them to three functions of the engine; they are called from here instead. (Its way without DirectInput, window messages,
// looks up arrow keys and released keys outside its table.) The actions are the ones the game's settings file binds.
//
//   Left stick    steering (analog)           D-pad         arrow keys: steer, accelerate, brake
//   Cross, R      accelerate                  Square, L     brake, reverse
//   Circle        nitro                       Triangle      camera
//   Start         pause                       Select        escape
//   In menus      D-pad, left stick: from button to button. Cross: press. Circle: back. Or touch the screen
//
// input_script=<file> in er.cfg plays a file of the data folder, one command per line:
//   wait <ms> | press <button> [ms] | hold <button> | release <button> | stick <x> | mouse <dx> <dy> | shot <name> | log <text>
//   menu                        waits until a page of the menus has been drawn
//   race                        waits until a race has been loaded and drawn
//   console <command>           gives the engine a command of its console, for example r_shadows 0
//   autopilot                   the game's own driver takes the player's car until the race is over
//   finish                      counts all laps as driven
//   draws                       writes the draws of the next frame to the log
//   poke <address> <value>      changes a word of the game's memory
//   peek <address> [words]      writes words of the game's memory to the log
//   buttons                     writes the buttons of the menu page to the log
//   snap <name>                 writes the memory to <name>.snap after the next command, for scripts/replay.py
#include "opengl.h"
#include "snapshot.h"
#include <lib/heap.h>
#include <lib/winapp.h>
#include <platform/config.h>
#include <platform/log.h>
#include <platform/perf.h>
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>

namespace win32
{

namespace
{

const x86::reg32 KeyEvent = 0x407b16, MouseMoved = 0x407b29, AxisMoved = 0x407b3c;      // (key, down), (x, y), (axis, -1000 to 1000)
const x86::reg32 AddCommand = 0x404106;     // (0, text): runs it with the next ones
const x86::reg32 SaveSettings = 0x407515;   // writes autoexec.cfg, which also holds the progress of the championship
enum { KeyEscape = 0, KeyP = 24, KeyUp = 67, KeyDown, KeyLeft, KeyRight, Mouse1 = 100, Joystick = 106 };   // Joystick + 1: joy1_btn1

struct Button { const char* name; unsigned mask; int keys[2]; };
const Button s_buttons[] =
{
    { "up", SCE_CTRL_UP, { KeyUp, -1 } },                       { "down", SCE_CTRL_DOWN, { KeyDown, -1 } },
    { "left", SCE_CTRL_LEFT, { KeyLeft, -1 } },                 { "right", SCE_CTRL_RIGHT, { KeyRight, -1 } },
    { "cross", SCE_CTRL_CROSS, { Joystick + 8, Mouse1 } },      { "r", SCE_CTRL_RTRIGGER, { Joystick + 8, -1 } },
    { "square", SCE_CTRL_SQUARE, { Joystick + 4, -1 } },        { "l", SCE_CTRL_LTRIGGER, { Joystick + 4, -1 } },
    { "circle", SCE_CTRL_CIRCLE, { Joystick + 1, -1 } },        { "triangle", SCE_CTRL_TRIANGLE, { Joystick + 6, -1 } },
    { "start", SCE_CTRL_START, { KeyP, -1 } },                  { "select", SCE_CTRL_SELECT, { KeyEscape, -1 } },
};

struct Pad { unsigned buttons = 0; int mouseX = 0, mouseY = 0, steering = 0, upright = 0; bool touched = false; float touchX = 0, touchY = 0; };

// ---- Menus ----

// Who gets the keys: bit 0 the console, bit 1 the menus (uix86.dll), otherwise the game. The menus are laid out on 640x480,
// shown in the middle of the screen; the pointer's tip is 20 to the right of and below its position. The button below it is the
// chosen one. The pointer itself is not shown (screen.cpp).
// The question of the pause (cgamex86.dll) is laid out the same way and has a pointer and buttons of its own.
const x86::reg32 KeyCatcher = 0x507228, InRace = 0x67178c, Paused = 0x671790, PauseButtons = 0x6715c0, PauseButtonSize = 0xcc;

const x86::reg32 QuitVisible = 0x6f3e24;    // the button of the main menu: applications of the Vita are closed from outside

// The publisher's logo stays for 5 seconds before the main menu, and for 3 whatever key is pressed. Its time begins 3 seconds
// earlier here: a button takes it away at once, and without one it stays for 2 seconds.
const x86::reg32 Page = 0x6f3fa4, LogoPage = 0x6951d3, LogoSince = 0x6f4040, OptionsPage = 0x696321;

struct Surface { x86::reg32 pointer; float left, scaleX, scaleY; };     // pointer: x and y, one after the other
const Surface Menus = { 0x6f3fac, (960 - 640 * 544.0f / 480) / 2, 544.0f / 480, 544.0f / 480 }, Pause = { 0x671768, Menus.left, Menus.scaleX, Menus.scaleY };

struct Rectangle { float x, y, width, height; x86::reg32 button; };
std::vector<Rectangle> s_drawn;             // the buttons of the frame being drawn
std::vector<Rectangle> s_shown;             // of the one before

void setWord(x86::reg32 address, int32_t value) { memcpy(g_guestBase + address, &value, 4); }
int32_t& word(x86::reg32 address) { return *reinterpret_cast<int32_t*>(g_guestBase + address); }

void point(const Surface& on, float x, float y)
{
    word(on.pointer) = std::max(0, std::min(640, int(x) - 20));
    word(on.pointer + 4) = std::max(0, std::min(480, int(y) - 20));
}

bool onButton(const Surface& on, const Rectangle& b)
{
    const float x = float(word(on.pointer) + 20), y = float(word(on.pointer + 4) + 20);
    return x >= b.x && x <= b.x + b.width && y >= b.y && y <= b.y + b.height;
}

bool onButton(const Surface& on)
{
    return std::any_of(s_shown.begin(), s_shown.end(), [&](const Rectangle& b) { return onButton(on, b); });
}

void choose(const Surface& on, const Rectangle& button) { point(on, button.x + button.width / 2, button.y + button.height / 2); }

// A page with other buttons has been opened: "Start" of the two pages before a race, "No" in the question of the pause ("Exit to
// the main menu?"), in the main menu the button used last, otherwise the first one.
x86::reg32 s_mainMenu = 0x6f3ba0;

void chooseFirst(const Surface& on)
{
    for (x86::reg32 wanted : { x86::reg32(0x6efd90), x86::reg32(0x6f04cc), x86::reg32(PauseButtons), s_mainMenu })
        for (const Rectangle& b : s_shown)
            if (b.button == wanted)
                return choose(on, b);
    choose(on, s_shown[0]);
}

// To the nearest button in a direction. From a place without a button, when there is none, to the nearest at all.
void step(const Surface& on, int dx, int dy)
{
    const float x = float(word(on.pointer) + 20), y = float(word(on.pointer + 4) + 20);
    const Rectangle* best = nullptr;
    float least = 0;
    const bool outside = !onButton(on);
    for (const Rectangle& b : s_shown)
    {
        const float tx = b.x + b.width / 2 - x, ty = b.y + b.height / 2 - y;
        const float ahead = tx * float(dx) + ty * float(dy), aside = fabsf(tx * float(dy)) + fabsf(ty * float(dx));
        if ((ahead < 4 && !outside) || onButton(on, b))
            continue;
        const float cost = ahead < 4 ? 10000 - ahead + aside : ahead + 2 * aside;
        if (!best || cost < least)
            best = &b, least = cost;
    }
    if (best)
        choose(on, *best);
}

// ---- Script ----

std::vector<std::string> s_lines;
size_t s_line;
bool s_script, s_loaded;
uint32_t s_until;
unsigned s_held, s_pressed;
int s_steering;
std::string s_command;                      // for the engine's console
bool s_autopilot, s_finish;
std::string s_snap;                         // the name of a snapshot to write

unsigned maskOf(const char* name)
{
    for (const Button& b : s_buttons)
        if (!strcmp(b.name, name))
            return b.mask;
    return 0;
}

void loadScript()
{
    s_loaded = true;
    const char* name = pf::Config::getString("input_script", "");
    FILE* file = *name ? fopen((std::string("ux0:data/ExtremeRacers/") + name).c_str(), "rb") : nullptr;
    if (!file)
        return;
    char line[256];
    while (fgets(line, sizeof(line), file))
    {
        line[strcspn(line, "\r\n#")] = 0;
        if (*line)
            s_lines.push_back(line);
    }
    fclose(file);
    s_script = true;
    pf::logInfo("script: %s, %u lines", name, unsigned(s_lines.size()));
}

Pad stepScript(uint32_t now)
{
    Pad pad;
    while (s_script && int32_t(now - s_until) >= 0)
    {
        if (s_pressed)
        {
            s_pressed = 0;
            s_until = now + 150;
            continue;
        }
        if (s_line >= s_lines.size())
        {
            s_script = false;
            pf::logInfo("script: end");
            break;
        }
        char command[32] = "", word[160] = "";
        int a = 0, b = 0;
        const char* line = s_lines[s_line++].c_str();
        sscanf(line, "%31s %159[^\n]", command, word);
        if (!strcmp(command, "wait")) s_until = now + uint32_t(atoi(word));
        else if (!strcmp(command, "press"))
        {
            char button[32] = "";
            a = 120;
            sscanf(word, "%31s %d", button, &a);
            s_pressed = maskOf(button);
            s_until = now + uint32_t(a);
        }
        else if (!strcmp(command, "hold")) s_held |= maskOf(word);
        else if (!strcmp(command, "release")) s_held &= ~maskOf(word);
        else if (!strcmp(command, "stick")) s_steering = atoi(word);
        else if (!strcmp(command, "mouse") && sscanf(word, "%d %d", &a, &b) == 2)
        {
            pad.mouseX = a, pad.mouseY = b;
            s_until = now + 60;
        }
        else if (!strcmp(command, "race") || !strcmp(command, "menu"))
        {
            const bool menu = (win32::word(KeyCatcher) & 2) != 0;
            if (command[0] == 'm' ? !menu || s_shown.empty() : menu || !win32::word(InRace))
                --s_line;
            s_until = now + 20;
        }
        else if (!strcmp(command, "shot")) { pf::logInfo("script: shot %s", word); s_until = now + 500; }
        else if (!strcmp(command, "console")) s_command = word;
        else if (!strcmp(command, "autopilot")) s_autopilot = true;
        else if (!strcmp(command, "finish")) s_finish = true;
        else if (!strcmp(command, "snap")) s_snap = word;
        else if (!strcmp(command, "draws")) { gl::dump(); s_until = now + 200; }
        else if (!strcmp(command, "poke") && sscanf(word, "%x %d", reinterpret_cast<unsigned*>(&a), &b) == 2) setWord(x86::reg32(a), b);
        else if (!strcmp(command, "peek"))
        {
            unsigned address = 0, words = 1;
            sscanf(word, "%x %u", &address, &words);
            char text[400] = "";
            for (size_t i = 0, n = 0; i < words && n < sizeof(text) - 32; ++i)
            {
                uint32_t v;
                float f;
                memcpy(&v, g_guestBase + address + 4 * i, 4);
                memcpy(&f, &v, 4);
                n += size_t(snprintf(text + n, sizeof(text) - n, " %x(%.3g)", unsigned(v), double(f)));
            }
            pf::logInfo("script: %x =%s", address, text);
        }
        else if (!strcmp(command, "buttons"))
            for (const Rectangle& r : s_shown)
                pf::logInfo("script: button %x at %.0f %.0f, %.0f x %.0f", unsigned(r.button), double(r.x), double(r.y), double(r.width), double(r.height));
        else if (!strcmp(command, "log")) pf::logInfo("script: %s", word);
    }
    pad.buttons = s_held | s_pressed;
    pad.steering = s_steering;
    return pad;
}

Pad readPad()
{
    SceCtrlData data;
    Pad pad;
    SceTouchData touch;
    static bool s_started;
    if (!s_started)
        s_started = sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START) >= 0;
    if (sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1) > 0 && touch.reportNum)
        pad.touched = true, pad.touchX = touch.report[0].x * 0.5f, pad.touchY = touch.report[0].y * 0.5f;
    if (sceCtrlPeekBufferPositive(0, &data, 1) < 1)
        return pad;
    pad.buttons = data.buttons;
    const auto axis = [](int v) { v -= 128; return abs(v) < 16 ? 0 : std::max(-1000, std::min(1000, (v < 0 ? v + 16 : v - 15) * 1000 / 105)); };
    pad.steering = axis(data.lx);
    pad.upright = axis(data.ly);
    return pad;
}

// Calls a function of the engine. The translation leaves out putting back ebx, esi, edi and ebp in cpu where every caller it
// knows keeps them itself, so this has to do the same.
void call(WinApplication* app, x86::CPU& cpu, x86::reg32 function, std::initializer_list<int> arguments)
{
    const x86::reg32 ebx = cpu.ebx, esi = cpu.esi, edi = cpu.edi, ebp = cpu.ebp, esp = cpu.esp;
    cpu.esp -= 4 + 4 * x86::reg32(arguments.size());
    x86::reg32 slot = cpu.esp;
    app->getMemory<x86::reg32>(slot) = 0;
    for (int argument : arguments)
        app->getMemory<x86::reg32>(slot += 4) = x86::reg32(argument);
    cpu.ip = function;
    app->dynamic_call(function, cpu);
    cpu.ebx = ebx, cpu.esi = esi, cpu.edi = edi, cpu.ebp = ebp, cpu.esp = esp;
}


// gamex86.dll: each thing in the world has a function that moves it. The player's car has PlayerDrives, the others ComputerDrives.
void testDriver()
{
    const x86::reg32 Things = 0x6449c8, Size = 0xd4, Function = 0x78, Car = 0xcc, Lap = 0x54, Laps = 0x65385c;
    const int32_t PlayerDrives = 0x632487, ComputerDrives = 0x631b5d;
    static x86::reg32 s_player;
    for (x86::reg32 thing = Things; thing < Things + 16 * Size; thing += Size)
        if (word(thing + Function) == PlayerDrives && word(thing + Car))
        {
            s_player = thing;
            if (s_finish)
                word(x86::reg32(word(thing + Car)) + Lap) = word(Laps) + 1, s_finish = s_autopilot = false;
            else if (word(x86::reg32(word(thing + Car)) + Lap) <= word(Laps))
                word(thing + Function) = ComputerDrives;
        }
    if (s_autopilot && s_player && word(s_player + Function) == ComputerDrives && word(x86::reg32(word(s_player + Car)) + Lap) > word(Laps))
    {
        word(s_player + Function) = PlayerDrives;           // notices the end of the race
        s_autopilot = false;
        pf::logInfo("script: autopilot has finished");
    }
}

// Turns the controls into pointer and click; what is left in pad goes to the engine as usual.
void menuInput(const Surface& on, Pad& pad, uint32_t now)
{
    static unsigned s_before;
    static uint32_t s_repeat;
    static bool s_touched, s_byTouch;                       // a finger chooses: nothing is chosen without it
    static int s_click;
    static bool s_held;                                     // cross, which has only chosen something so far
    const unsigned directions = SCE_CTRL_UP | SCE_CTRL_DOWN | SCE_CTRL_LEFT | SCE_CTRL_RIGHT;
    unsigned held = pad.buttons & directions;
    if (!held && std::max(abs(pad.steering), abs(pad.upright)) > 600)
        held = abs(pad.steering) > abs(pad.upright) ? (pad.steering > 0 ? SCE_CTRL_RIGHT : SCE_CTRL_LEFT) : pad.upright > 0 ? SCE_CTRL_DOWN : SCE_CTRL_UP;
    if (pad.touched)
        s_byTouch = true;
    else if (held || (pad.buttons & SCE_CTRL_CROSS))
        s_byTouch = false;
    static std::vector<x86::reg32> s_page;                  // the buttons of the frame before
    bool known = s_shown.empty();
    for (const Rectangle& b : s_shown)
    {
        known = known || std::find(s_page.begin(), s_page.end(), b.button) != s_page.end();
        if ((pad.buttons & SCE_CTRL_CROSS) && b.button >= 0x6f3ba0 && b.button <= 0x6f3d38 && onButton(on, b))
            s_mainMenu = b.button;
    }
    if (!s_shown.empty())
        s_page.clear();
    for (const Rectangle& b : s_shown)
        s_page.push_back(b.button);
    if (!s_byTouch && !held && (!known || (!s_shown.empty() && !onButton(on))))
    {
        chooseFirst(on);
        s_held = (pad.buttons & SCE_CTRL_CROSS) != 0;
    }
    if (!(pad.buttons & SCE_CTRL_CROSS))
        s_held = false;
    if (held && (held != s_before || int32_t(now - s_repeat) >= 0))
    {
        s_repeat = now + (held != s_before ? 350 : 130);
        step(on, (held & SCE_CTRL_RIGHT ? 1 : 0) - (held & SCE_CTRL_LEFT ? 1 : 0), (held & SCE_CTRL_DOWN ? 1 : 0) - (held & SCE_CTRL_UP ? 1 : 0));
    }
    s_before = held;
    if (pad.touched)
        point(on, (pad.touchX - on.left) / on.scaleX, pad.touchY / on.scaleY);
    if (s_touched && !pad.touched)
        s_click = 3;                                        // the finger has left: the button below it has been drawn as chosen
    s_touched = pad.touched;
    unsigned keys = s_held ? 0 : pad.buttons & SCE_CTRL_CROSS;
    if (s_click && --s_click)
        keys |= SCE_CTRL_CROSS;
    if (pad.buttons & (SCE_CTRL_CIRCLE | SCE_CTRL_SELECT))
        keys |= SCE_CTRL_SELECT;
    pad.buttons = keys;
    pad.steering = 0;
}

}

// Called when the engine asks for the next window message (user32.cpp), once per pass of its main loop.
void mainLoop(WinApplication* app, x86::CPU& cpu, uint32_t now)
{
    static uint32_t s_last;
    static unsigned s_down;
    static int s_axis;
    if (now == s_last || !app->getMemory<x86::reg32>(0x5243ec))         // the renderer is not loaded yet
        return;
    s_last = now;
    if (!s_loaded)
        loadScript();
    Pad pad = s_script ? stepScript(now) : readPad();
    if (s_autopilot || s_finish)
        testDriver();
    if (!s_command.empty())
    {
        static const x86::reg32 s_text = heap::allocate(1024, true);        // 16-bit characters
        for (size_t i = 0; i <= s_command.size() && i < 510; ++i)
            app->getMemory<uint16_t>(s_text + 2 * x86::reg32(i)) = i < s_command.size() ? uint16_t(uint8_t(s_command[i])) : uint16_t('\n');
        app->getMemory<uint16_t>(s_text + 2 * x86::reg32(std::min<size_t>(s_command.size(), 509) + 1)) = 0;
        s_command.clear();
        call(app, cpu, AddCommand, { 0, int(s_text) });
    }
    const bool menu = (word(KeyCatcher) & 2) != 0, paused = !menu && word(InRace) && word(Paused);
    if (!s_drawn.empty())                                   // several passes of this loop may follow one frame
        s_shown.swap(s_drawn), s_drawn.clear();
    else if (!menu)
        s_shown.clear();
    // The game saves when it is left with Quit. On the Vita it is closed from outside, so it saves on the way to a race, a
    // moment after coming back, and after the options.
    static bool s_menu;
    static x86::reg32 s_page;
    static uint32_t s_saveAt;
    if (menu != s_menu)
        s_saveAt = menu ? now + 1500 : now;
    else if (s_page == OptionsPage && word(Page) != int32_t(OptionsPage))
        s_saveAt = now + 500;
    s_menu = menu;
    s_page = x86::reg32(word(Page));
    word(QuitVisible) = 0;
    static bool s_logo;
    if (!s_logo && word(Page) == int32_t(LogoPage))
        word(LogoSince) -= 3000, s_logo = true;
    if (s_saveAt && int32_t(now - s_saveAt) >= 0)
    {
        s_saveAt = 0;
        call(app, cpu, SaveSettings, {});
    }
    if (paused)
    {
        s_shown.resize(2);
        for (uint32_t i = 0; i < 2; ++i)
        {
            s_shown[i].button = PauseButtons + i * PauseButtonSize;
            memcpy(&s_shown[i], g_guestBase + s_shown[i].button, 4 * sizeof(float));
        }
    }
    // For the log: how long loading takes, from the last frame of a menu or race to the first of the next. Also when one stands still.
    // The real clock: the game's stands still while it waits for pictures (opengl.cpp).
    const int place = menu && !s_shown.empty() ? 1 : !menu && word(InRace) ? 2 : 0;
    static int s_place;
    static uint32_t s_seen;
    const uint32_t real = pf::perf::now();
    if (place && (place != s_place || real - s_seen > 500000))
        pf::logInfo("loading: %s after %u ms, %u pictures not ready", place == 1 ? "menu" : "race", unsigned((real - s_seen) / 1000), unsigned(gl::picturesPending()));
    if (place)
        s_place = place, s_seen = real;
    if (menu || paused)
        menuInput(paused ? Pause : Menus, pad, now);
    if (pad.mouseX || pad.mouseY)
        call(app, cpu, MouseMoved, { pad.mouseX, pad.mouseY });
    if (pad.steering != s_axis)
        call(app, cpu, AxisMoved, { 0, s_axis = pad.steering });
    // Two buttons may send the same key: it is down while one of them is.
    const auto down = [](unsigned buttons, int key)
    {
        for (const Button& b : s_buttons)
            if ((buttons & b.mask) && (b.keys[0] == key || b.keys[1] == key))
                return true;
        return false;
    };
    for (const Button& b : s_buttons)
    {
        if (!((pad.buttons ^ s_down) & b.mask))
            continue;
        for (int key : b.keys)
            if (key >= 0 && down(pad.buttons, key) != down(s_down, key))
                call(app, cpu, KeyEvent, { key, (pad.buttons & b.mask) != 0 });
    }
    s_down = pad.buttons;
    if (!s_snap.empty())
    {
        const std::string name = s_snap;
        s_snap.clear();
        port::snapshot(name.c_str());
    }
}

}

namespace ui
{
void sub_694fa0_guest(win32::WinApplication* app, x86::CPU& cpu);

namespace native
{
void sub_694fa0(win32::WinApplication* app, x86::CPU& cpu)      // draws one button of a menu and tests the pointer against it
{
    x86::reg32 button;
    struct { float x, y, width, height; int32_t pictures[3], disabled, visible; } v;
    memcpy(&button, win32::g_guestBase + cpu.esp + 4, 4);
    memcpy(&v, win32::g_guestBase + button, sizeof(v));
    if (v.visible && !v.disabled && v.x < 640)                  // the arrows of the language are at 8000: not to be chosen
        win32::s_drawn.push_back(win32::Rectangle{ v.x, v.y, v.width, v.height, button });
    sub_694fa0_guest(app, cpu);
}
}
}
