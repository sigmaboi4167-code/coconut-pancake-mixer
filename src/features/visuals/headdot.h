#pragma once

#include "imgui/imgui.h"
#include "../../sdk/rbx.h"
#include "../cache.h"
#include "../../sdk/w2s.h"

namespace HeadDot
{
    inline bool g_enabled = false;
    inline bool g_filled  = true;
    inline float g_radius = 4.f;
    inline ImU32 g_color  = IM_COL32(255, 50, 50, 220);

    inline void Draw(ImDrawList* dl, int sw, int sh)
    {
        if (!g_enabled) return;
        if (!cache::game_focused()) return;

        auto snap = cache::get();
        if (!snap || !snap->ready) return;

        float view[16], vw, vh;
        if (!cache::read_view(view, vw, vh)) return;

        for (auto& e : snap->players) {
            if (e.is_local || !e.has_parts) continue;
            ImVec2 screen;
            if (!w2s::world_to_screen(view, e.head, vw, vh, screen)) continue;
            float r = g_radius * (1.f / (1.f + e.distance * 0.01f));
            r = std::max(2.f, r);
            if (g_filled)
                dl->AddCircleFilled(screen, r, g_color, 16);
            else
                dl->AddCircle(screen, r, g_color, 16, 1.5f);
        }
    }
}
