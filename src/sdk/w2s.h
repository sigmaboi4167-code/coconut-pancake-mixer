#pragma once
#include "rbx.h"
#include "imgui/imgui.h"

namespace w2s
{
    inline bool world_to_screen(const float* m, const rbx::vector3& p, float w, float h, ImVec2& out)
    {
        const float cx = p.x * m[0] + p.y * m[1] + p.z * m[2] + m[3];
        const float cy = p.x * m[4] + p.y * m[5] + p.z * m[6] + m[7];
        const float cw = p.x * m[12] + p.y * m[13] + p.z * m[14] + m[15];
        if (cw < 0.1f) return false;
        const float inv = 1.0f / cw;
        out.x = w * 0.5f * (cx * inv) + w * 0.5f;
        out.y = -(h * 0.5f) * (cy * inv) + h * 0.5f;
        return true;
    }
}
