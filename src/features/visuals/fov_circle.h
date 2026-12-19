#pragma once

#include <cmath>
#include "../../menu/imgui/imgui.h"

namespace visuals::fov_circle
{
    inline bool g_enabled = false;
    inline float g_radius = 180.0f;
    inline ImU32 g_color = IM_COL32(170, 120, 255, 100);
    inline bool g_filled = false;
    inline bool g_gradient = true;
    inline bool g_crosshair = true;
    inline float g_thickness = 1.5f;
    inline int g_segments = 64;

    inline void draw(ImDrawList* dl, int sw, int sh)
    {
        if (!g_enabled || !dl) return;
        const ImVec2 center((float)sw * 0.5f, (float)sh * 0.5f);

        if (g_filled)
        {
            const ImU32 rgb = g_color & 0x00FFFFFFu;
            const ImU32 inner = rgb | (((ImU32)40) << 24);
            const ImU32 outer = rgb | (((ImU32)0) << 24);
            const int segs = g_segments;
            for (int i = 0; i < segs; ++i)
            {
                const float a0 = (float)i / (float)segs * 6.28318f;
                const float a1 = (float)(i + 1) / (float)segs * 6.28318f;
                const ImVec2 p0(center.x + cosf(a0) * g_radius, center.y + sinf(a0) * g_radius);
                const ImVec2 p1(center.x + cosf(a1) * g_radius, center.y + sinf(a1) * g_radius);
                dl->AddTriangleFilled(center, p0, p1, inner);
            }
        }

        if (g_gradient)
        {
            const ImU32 rgb = g_color & 0x00FFFFFFu;
            for (int i = 3; i >= 0; --i)
            {
                const float r = g_radius + (float)i * 1.5f;
                const ImU32 c = rgb | (((ImU32)(30 * (4 - i))) << 24);
                dl->AddCircle(center, r, c, g_segments, g_thickness);
            }
        }
        else
        {
            dl->AddCircle(center, g_radius, g_color, g_segments, g_thickness);
        }

        if (g_crosshair)
        {
            const ImU32 ch = IM_COL32(255, 255, 255, 120);
            const float len = 6.0f;
            const float gap = 3.0f;
            dl->AddLine(ImVec2(center.x - len - gap, center.y), ImVec2(center.x - gap, center.y), ch, 1.0f);
            dl->AddLine(ImVec2(center.x + gap, center.y), ImVec2(center.x + len + gap, center.y), ch, 1.0f);
            dl->AddLine(ImVec2(center.x, center.y - len - gap), ImVec2(center.x, center.y - gap), ch, 1.0f);
            dl->AddLine(ImVec2(center.x, center.y + gap), ImVec2(center.x, center.y + len + gap), ch, 1.0f);
        }
    }
}
