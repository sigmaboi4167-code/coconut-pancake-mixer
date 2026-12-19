#pragma once
#include <cstdio>
#include <cstdarg>
#include <Windows.h>

namespace aim_log
{
    inline FILE* g_file = nullptr;

    inline void open()
    {
        if (g_file) return;
        char path[MAX_PATH]{};
        if (GetEnvironmentVariableA("USERPROFILE", path, MAX_PATH))
            strcat_s(path, "\\Desktop\\violet_aim.log");
        else
            strcpy_s(path, "violet_aim.log");
        fopen_s(&g_file, path, "w");
        if (g_file) {
            fprintf(g_file, "=== violet aim log ===\n");
            fflush(g_file);
        }
    }

    inline void log(const char* fmt, ...)
    {
        if (!g_file) open();
        if (!g_file) return;
        va_list ap;
        va_start(ap, fmt);
        vfprintf(g_file, fmt, ap);
        va_end(ap);
        fflush(g_file);
    }

    inline void close()
    {
        if (g_file) { fclose(g_file); g_file = nullptr; }
    }
}
