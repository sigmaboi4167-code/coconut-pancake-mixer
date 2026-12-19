#include <windows.h>
#include <dbghelp.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

#pragma comment(lib, "dbghelp.lib")

#include "overlay/overlay.h"
#include "menu/violet.h"
#include "features/cache.h"
#include "features/native_chams.h"
#include "features/freecam.h"
#include "features/aim.h"
#include "features/misc.h"
#include "features/mesh/mesh_chams.h"

bool g_menuOpen = false;

static void safe_render_overlays(ImDrawList* dl, int w, int h)
{
    __try { Menu::RenderOverlays(dl, w, h); } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
static void safe_render_hud(ImDrawList* dl, int w, int h, float fps)
{
    __try { Violet::RenderHud(dl, w, h, fps); } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
static void safe_render_menu(bool open)
{
    __try { Violet::RenderMenu(open); } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

namespace
{
    std::atomic<bool> g_consoleRunning{ true };

    void enable_vt()
    {
        HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD mode = 0;
        if (GetConsoleMode(out, &mode))
            SetConsoleMode(out, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }

    void draw_table(const cache::snapshot& snap)
    {
        std::printf("\x1b[H\x1b[K");

        if (!snap.ready)
        {
            std::printf("\x1b[90m[%s]\x1b[0m\n\x1b[J", snap.status.c_str());
            return;
        }

        std::printf("\x1b[97mviolet.lol\x1b[0m  \x1b[90mplayers\x1b[0m %zu"
                    "   \x1b[90mlocal\x1b[0m %s   \x1b[90mdel\x1b[0m = menu\x1b[K\n",
                    snap.players.size(), snap.local.name.c_str());
        std::printf("\x1b[90m###  %-24s %9s %9s %9s  %11s %8s\x1b[0m\x1b[K\n",
                    "name", "x", "y", "z", "hp", "dist");

        std::size_t index = 0;
        for (const cache::entity& e : snap.players)
        {
            ++index;

            if (!e.has_character)
            {
                std::printf("\x1b[90m%c%3zu %-24s %9s %9s %9s  %11s %8s\x1b[0m\x1b[K\n",
                            e.is_local ? '*' : ' ', index, e.name.c_str(), "-", "-", "-", "no char", "-");
                continue;
            }

            std::printf("%c%3zu %-24s %9.2f %9.2f %9.2f  %5.1f/%-5.1f %8.1f\x1b[K\n",
                        e.is_local ? '*' : ' ', index, e.name.c_str(),
                        e.position.x, e.position.y, e.position.z,
                        e.health, e.max_health, e.distance);
        }

        std::printf("\x1b[J");
        std::fflush(stdout);
    }

    void console_loop()
    {
        enable_vt();
        std::printf("\x1b[2J\x1b[H");

        std::uint64_t seen = 0;

        while (g_consoleRunning.load(std::memory_order_relaxed))
        {
            const auto snap = cache::get();

            if (snap && snap->sequence != seen)
            {
                seen = snap->sequence;
                draw_table(*snap);
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
}

static LONG WINAPI crash_handler(EXCEPTION_POINTERS* ep)
{
    wchar_t path[MAX_PATH]{};
    GetEnvironmentVariableW(L"USERPROFILE", path, MAX_PATH);
    wcscat_s(path, L"\\Desktop\\violet_crash.dmp");
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (f != INVALID_HANDLE_VALUE)
    {
        MINIDUMP_EXCEPTION_INFORMATION mei{ GetCurrentThreadId(), ep, FALSE };
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), f, MiniDumpNormal, &mei, nullptr, nullptr);
        CloseHandle(f);
    }
    FILE* log = nullptr;
    wchar_t lp[MAX_PATH]{};
    GetEnvironmentVariableW(L"USERPROFILE", lp, MAX_PATH);
    wcscat_s(lp, L"\\Desktop\\violet_crash.log");
    _wfopen_s(&log, lp, L"a");
    if (log)
    {
        fprintf(log, "CRASH code=0x%08lX addr=%p\n",
            ep->ExceptionRecord->ExceptionCode,
            ep->ExceptionRecord->ExceptionAddress);
        fclose(log);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

int main()
{
    SetUnhandledExceptionFilter(crash_handler);
    OverlayConfig cfg;
    cfg.windowTitle = L" ";

    Overlay overlay(cfg);
    if (!overlay.Initialize())
    {
        std::printf("Overlay Initialize failed.\n");
        system("pause");
        return 1;
    }

    Overlay::SetMenuOpen(false);

    cache::start();
    freecam::start();
    aim::start();
    misc::start();
    mesh_chams::init();

    overlay.SetRenderCallback([](ImDrawList* dl, int w, int h, float fps, bool menuOpen) {
        safe_render_overlays(dl, w, h);
        safe_render_hud(dl, w, h, fps);
        safe_render_menu(menuOpen);
    });

    std::thread console(console_loop);

    overlay.Run();

    g_consoleRunning = false;
    mesh_chams::shutdown();
    native_chams::stop();
    misc::stop();
    freecam::stop();
    aim::stop();

    if (console.joinable())
        console.join();

    cache::stop();
    return 0;
}
