#pragma once

#include "imgui/imgui.h"
#include "../../sdk/rbx.h"
#include "../cache.h"
#include "../../sdk/w2s.h"
#include <cmath>
#include <algorithm>

namespace Skeleton
{
    inline bool g_enabled = false;
    inline ImU32 g_color  = IM_COL32(255, 255, 255, 200);
    inline float g_thickness = 2.0f;
    inline bool g_gradient = false;
    inline ImU32 g_color2 = IM_COL32(170, 120, 255, 200);
    inline bool g_joints = false;
    inline float g_jointRadius = 2.5f;
    inline bool g_glow = false;

    inline ImU32 lerp_color(ImU32 a, ImU32 b, float t)
    {
        t = std::clamp(t, 0.0f, 1.0f);
        const int r = (int)((float)((a >> 0) & 0xFF) * (1.0f - t) + (float)((b >> 0) & 0xFF) * t);
        const int g = (int)((float)((a >> 8) & 0xFF) * (1.0f - t) + (float)((b >> 8) & 0xFF) * t);
        const int bl = (int)((float)((a >> 16) & 0xFF) * (1.0f - t) + (float)((b >> 16) & 0xFF) * t);
        const int al = (int)((float)((a >> 24) & 0xFF) * (1.0f - t) + (float)((b >> 24) & 0xFF) * t);
        return IM_COL32(r, g, bl, al);
    }

    inline void draw_bone(ImDrawList* dl, const float view[16], float vw, float vh,
        const rbx::vector3& a, const rbx::vector3& b, ImU32 col, ImU32 col2, float t, float thick)
    {
        if (a.x == 0.f && a.y == 0.f && a.z == 0.f) return;
        if (b.x == 0.f && b.y == 0.f && b.z == 0.f) return;
        ImVec2 sa, sb;
        if (!w2s::world_to_screen(view, a, vw, vh, sa) ||
            !w2s::world_to_screen(view, b, vw, vh, sb))
            return;

        const ImU32 c = g_gradient ? lerp_color(col, col2, t) : col;

        if (g_glow)
        {
            const ImU32 rgb = c & 0x00FFFFFFu;
            for (int i = 3; i >= 1; --i)
            {
                const ImU32 gc = rgb | (((ImU32)(20 * (4 - i))) << 24);
                dl->AddLine(sa, sb, gc, thick + (float)i * 2.0f);
            }
        }

        dl->AddLine(sa, sb, IM_COL32(0, 0, 0, 180), thick + 1.0f);
        dl->AddLine(sa, sb, c, thick);

        if (g_joints)
        {
            dl->AddCircleFilled(sa, g_jointRadius, c, 8);
            dl->AddCircleFilled(sb, g_jointRadius, c, 8);
        }
    }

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
            const float thick = std::clamp(g_thickness * (1.0f / (1.0f + e.distance * 0.005f)), 1.0f, g_thickness);

            if (e.is_r15) {
                draw_bone(dl, view, vw, vh, e.head, e.upper_torso, g_color, g_color2, 0.0f, thick);
                draw_bone(dl, view, vw, vh, e.upper_torso, e.left_upper_arm, g_color, g_color2, 0.1f, thick);
                draw_bone(dl, view, vw, vh, e.left_upper_arm, e.left_lower_arm, g_color, g_color2, 0.2f, thick);
                draw_bone(dl, view, vw, vh, e.left_lower_arm, e.left_hand, g_color, g_color2, 0.3f, thick);
                draw_bone(dl, view, vw, vh, e.upper_torso, e.right_upper_arm, g_color, g_color2, 0.1f, thick);
                draw_bone(dl, view, vw, vh, e.right_upper_arm, e.right_lower_arm, g_color, g_color2, 0.2f, thick);
                draw_bone(dl, view, vw, vh, e.right_lower_arm, e.right_hand, g_color, g_color2, 0.3f, thick);
                draw_bone(dl, view, vw, vh, e.upper_torso, e.lower_torso, g_color, g_color2, 0.4f, thick);
                draw_bone(dl, view, vw, vh, e.lower_torso, e.left_upper_leg, g_color, g_color2, 0.5f, thick);
                draw_bone(dl, view, vw, vh, e.left_upper_leg, e.left_lower_leg, g_color, g_color2, 0.6f, thick);
                draw_bone(dl, view, vw, vh, e.left_lower_leg, e.left_foot, g_color, g_color2, 0.7f, thick);
                draw_bone(dl, view, vw, vh, e.lower_torso, e.right_upper_leg, g_color, g_color2, 0.5f, thick);
                draw_bone(dl, view, vw, vh, e.right_upper_leg, e.right_lower_leg, g_color, g_color2, 0.6f, thick);
                draw_bone(dl, view, vw, vh, e.right_lower_leg, e.right_foot, g_color, g_color2, 0.7f, thick);
            } else {
                draw_bone(dl, view, vw, vh, e.head, e.torso, g_color, g_color2, 0.0f, thick);
                draw_bone(dl, view, vw, vh, e.torso, e.leg_left, g_color, g_color2, 0.5f, thick);
                draw_bone(dl, view, vw, vh, e.torso, e.leg_right, g_color, g_color2, 0.5f, thick);
            }
        }
    }
}
