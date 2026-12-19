#pragma once

#include <cmath>
#include <algorithm>
#include "../../menu/imgui/imgui.h"

namespace visuals::glow
{
    inline void draw(ImDrawList* dl, float x0, float y0, float x1, float y1,
        ImU32 col, float intensity = 6.0f, int layers = 8)
    {
        if (!dl) return;
        const float a = (float)((col >> 24) & 0xFF);
        const ImU32 rgb = col & 0x00FFFFFFu;

        // real bloom: multiple expanding soft passes with gaussian-like falloff
        for (int i = layers; i >= 1; --i)
        {
            float t = (float)i / (float)layers;
            float expand = intensity * t;
            // gaussian-ish falloff: strong center, soft edges
            float alpha = a * 0.08f * std::exp(-2.5f * t * t);
            alpha = std::clamp(alpha, 0.0f, 255.0f);
            ImU32 c = rgb | (((ImU32)alpha) << 24);

            // draw rounded rect for softer look
            dl->AddRect(
                ImVec2(x0 - expand, y0 - expand),
                ImVec2(x1 + expand, y1 + expand),
                c, expand * 0.3f, 0, 1.5f + expand * 0.15f);
        }

        // inner bright core
        float core_alpha = std::clamp(a * 0.4f, 0.0f, 255.0f);
        ImU32 core = rgb | (((ImU32)core_alpha) << 24);
        dl->AddRect(ImVec2(x0, y0), ImVec2(x1, y1), core, 1.0f, 0, 1.5f);

        // bright highlight on the inside edge
        float hi_alpha = std::clamp(a * 0.2f, 0.0f, 255.0f);
        ImU32 hi = rgb | (((ImU32)hi_alpha) << 24);
        dl->AddRect(ImVec2(x0 + 1, y0 + 1), ImVec2(x1 - 1, y1 - 1), hi, 0.0f, 0, 0.5f);
    }

    inline void draw_filled(ImDrawList* dl, float x0, float y0, float x1, float y1,
        ImU32 col, float alpha_mult = 0.12f)
    {
        if (!dl) return;
        const float a = (float)((col >> 24) & 0xFF);
        const ImU32 rgb = col & 0x00FFFFFFu;

        // soft filled glow with bloom around edges
        ImU32 fill = rgb | (((ImU32)(a * alpha_mult)) << 24);
        dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x1, y1), fill);

        // bloom around the filled box
        draw(dl, x0, y0, x1, y1, col, 4.0f, 6);
    }
}
