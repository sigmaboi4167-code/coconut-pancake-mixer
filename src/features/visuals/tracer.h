#pragma once

#include "imgui/imgui.h"
#include "../../sdk/rbx.h"
#include "../../sdk/w2s.h"
#include "../cache.h"
#include <cmath>
#include <algorithm>

namespace Tracer
{
    inline bool g_enabled = false;
    inline int  g_origin  = 0; // 0=bottom, 1=top, 2=center
    inline ImU32 g_color  = IM_COL32(255, 255, 255, 180);
    inline bool g_gradient = false;
    inline ImU32 g_color2 = IM_COL32(170, 120, 255, 60);
    inline float g_thickness = 1.0f;

    inline void Draw(ImDrawList* dl, int sw, int sh)
    {
        if (!g_enabled) return;
        if (!cache::game_focused()) return;

        auto snap = cache::get();
        if (!snap || !snap->ready) return;

        float view[16], vw, vh;
        if (!cache::read_view(view, vw, vh)) return;

        ImVec2 start;
        if (g_origin == 0) start = ImVec2((float)sw * 0.5f, (float)sh);
        else if (g_origin == 1) start = ImVec2((float)sw * 0.5f, 0.f);
        else start = ImVec2((float)sw * 0.5f, (float)sh * 0.5f);

        for (auto& e : snap->players) {
            if (e.is_local || !e.has_character || !e.has_bounds) continue;
            rbx::vector3 feet{ e.position.x, e.bounds_min.y, e.position.z };
            ImVec2 screen;
            if (!w2s::world_to_screen(view, feet, vw, vh, screen)) continue;

            if (g_gradient)
            {
                const int steps = 16;
                for (int i = 0; i < steps; ++i)
                {
                    const float t0 = (float)i / (float)steps;
                    const float t1 = (float)(i + 1) / (float)steps;
                    ImVec2 p0(start.x + (screen.x - start.x) * t0, start.y + (screen.y - start.y) * t0);
                    ImVec2 p1(start.x + (screen.x - start.x) * t1, start.y + (screen.y - start.y) * t1);

                    auto lerp_col = [](ImU32 a, ImU32 b, float t) -> ImU32 {
                        t = std::clamp(t, 0.0f, 1.0f);
                        const int r = (int)((float)((a >> 0) & 0xFF) * (1.0f - t) + (float)((b >> 0) & 0xFF) * t);
                        const int g = (int)((float)((a >> 8) & 0xFF) * (1.0f - t) + (float)((b >> 8) & 0xFF) * t);
                        const int bl = (int)((float)((a >> 16) & 0xFF) * (1.0f - t) + (float)((b >> 16) & 0xFF) * t);
                        const int al = (int)((float)((a >> 24) & 0xFF) * (1.0f - t) + (float)((b >> 24) & 0xFF) * t);
                        return IM_COL32(r, g, bl, al);
                    };
                    dl->AddLine(p0, p1, lerp_col(g_color, g_color2, t0), g_thickness);
                }
            }
            else
            {
                dl->AddLine(start, screen, g_color, g_thickness);
            }
        }
    }
}
