#include "aim.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <thread>

#include "../menu/imgui/imgui.h"
#include "cache.h"
#include "memory.h"
#include "offsets.h"
#include "aim_log.h"
#include "viewport_aim.h"
#include "wraith_aim.h"
#include "raycast_aim.h"

namespace
{
    std::atomic<bool> g_enabled{ false };
    std::atomic<bool> g_running{ false };
    std::atomic<int> g_key{ VK_RBUTTON };
    std::atomic<int> g_method{ 0 };
    std::atomic<int> g_hitbox{ 0 };
    std::atomic<int> g_mode{ 1 };   
    std::atomic<float> g_smooth{ 4.0f };
    std::atomic<float> g_fov{ 180.0f };
    std::thread worker;

    float s_yaw = 0.0f;
    float s_pitch = 0.0f;
    bool s_have_angles = false;

    bool world_to_screen(const float* m, const rbx::vector3& p, float w, float h, ImVec2& out)
    {
        const float cx = p.x * m[0] + p.y * m[1] + p.z * m[2] + m[3];
        const float cy = p.x * m[4] + p.y * m[5] + p.z * m[6] + m[7];
        const float cw = p.x * m[12] + p.y * m[13] + p.z * m[14] + m[15];

        if (cw < 0.1f)
            return false;

        const float inv = 1.0f / cw;
        out.x = w * 0.5f * (cx * inv) + w * 0.5f;
        out.y = -(h * 0.5f) * (cy * inv) + h * 0.5f;
        return true;
    }

    rbx::vector3 hitbox_point(const cache::entity& e, int hitbox)
    {
        switch (hitbox)
        {
        case 0: return e.head;
        case 1: return e.torso;
        case 2: return e.leg_left;
        case 3: return e.leg_right;
        default: return e.torso;
        }
    }

    void build_matrix(float yaw, float pitch, float out[9])
    {
        const float cy = std::cosf(yaw), sy = std::sinf(yaw);
        const float cp = std::cosf(pitch), sp = std::sinf(pitch);

        const float look_x = sy * cp, look_y = sp, look_z = -cy * cp;
        const float right_x = cy, right_z = sy;

        const float up_x = 0.0f * look_z - right_z * look_y;
        const float up_y = right_z * look_x - right_x * look_z;
        const float up_z = right_x * look_y - 0.0f * look_x;

        out[0] = right_x; out[1] = up_x; out[2] = -look_x;
        out[3] = 0.0f;    out[4] = up_y; out[5] = -look_y;
        out[6] = right_z; out[7] = up_z; out[8] = -look_z;
    }

    void apply_memory(std::uint64_t camera, const rbx::vector3& target, float alpha)
    {
        if (!valid_addr(camera))
            return;

        const rbx::vector3 cam = mem.read<rbx::vector3>(camera + off::camera::position);
        if (!std::isfinite(cam.x) || !std::isfinite(cam.y) || !std::isfinite(cam.z))
            return;

        const float dx = target.x - cam.x;
        const float dy = target.y - cam.y;
        const float dz = target.z - cam.z;
        const float len = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (len < 0.001f)
            return;

        const float want_yaw = std::atan2f(dx / len, -dz / len);
        const float want_pitch = std::asinf(std::clamp(dy / len, -1.0f, 1.0f));

        if (!s_have_angles)
        {

            float rot[9]{};
            if (mem.read_raw(camera + off::camera::rotation, rot, sizeof(rot)))
            {
                const float fx = -rot[2], fy = -rot[5], fz = -rot[8];
                const float len = std::sqrt(fx * fx + fy * fy + fz * fz);
                if (len > 0.0001f)
                {
                    s_pitch = std::asinf(std::clamp(fy / len, -1.0f, 1.0f));
                    s_yaw = std::atan2f(fx / len, -fz / len);
                    s_have_angles = true;
                }
            }

            if (!s_have_angles)
            {
                s_yaw = want_yaw;
                s_pitch = want_pitch;
                s_have_angles = true;
            }
        }

        const float step = alpha;

        float dyaw = want_yaw - s_yaw;
        while (dyaw > 3.14159265f) dyaw -= 6.28318531f;
        while (dyaw < -3.14159265f) dyaw += 6.28318531f;

        s_yaw += dyaw * step;
        s_pitch += (want_pitch - s_pitch) * step;
        s_pitch = std::clamp(s_pitch, -1.5533f, 1.5533f);

        if (std::fabs(dyaw) < 0.0015f && std::fabs(want_pitch - s_pitch) < 0.0015f)
            return;

        float rot[9]{};
        build_matrix(s_yaw, s_pitch, rot);

        mem.write_raw(camera + off::camera::rotation, rot, sizeof(rot));
    }

    void apply_mouse(const ImVec2& screen, float alpha)
    {
        POINT cursor{};
        if (!GetCursorPos(&cursor))
            return;

        static float rem_x = 0.0f;
        static float rem_y = 0.0f;

        rem_x += (screen.x - (float)cursor.x) * alpha;
        rem_y += (screen.y - (float)cursor.y) * alpha;

        const int ix = static_cast<int>(rem_x);
        const int iy = static_cast<int>(rem_y);

        rem_x -= (float)ix;
        rem_y -= (float)iy;

        if (ix == 0 && iy == 0)
            return;

        INPUT in{};
        in.type = INPUT_MOUSE;
        in.mi.dwFlags = MOUSEEVENTF_MOVE;
        in.mi.dx = ix;
        in.mi.dy = iy;

        SendInput(1, &in, sizeof(in));
    }

    void tick(const cache::snapshot& snap)
    {
        float view[16]{};
        float vw = 0.0f, vh = 0.0f;
        if (!cache::read_view(view, vw, vh))
            return;

        const float fov_px = g_fov.load(std::memory_order_relaxed);
        const float cx = vw * 0.5f;
        const float cy = vh * 0.5f;

        const cache::entity* best = nullptr;
        ImVec2 best_screen{};
        float best_dist = fov_px;

        for (const cache::entity& e : snap.players)
        {
            if (e.is_local || !e.has_character || !e.has_parts)
                continue;

            const rbx::vector3 point = hitbox_point(e, g_hitbox.load(std::memory_order_relaxed));
            if (point.x == 0.0f && point.y == 0.0f && point.z == 0.0f)
                continue;

            ImVec2 screen;
            if (!world_to_screen(view, point, vw, vh, screen))
                continue;

            const float dx = screen.x - cx;
            const float dy = screen.y - cy;
            const float dist = std::sqrt(dx * dx + dy * dy);
            if (dist > fov_px || dist >= best_dist)
                continue;

            best = &e;
            best_screen = screen;
            best_dist = dist;
        }

        if (!best)
            return;

        const float smooth = g_smooth.load(std::memory_order_relaxed);
        const rbx::vector3 point = hitbox_point(*best, g_hitbox.load(std::memory_order_relaxed));

        static auto last = std::chrono::steady_clock::now();
        const auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - last).count();
        last = now;
        if (dt <= 0.0f) dt = 0.001f;
        if (dt > 0.05f) dt = 0.05f;

        const float tau = std::max(0.01f, smooth * 0.02f);
        const float alpha = 1.0f - std::expf(-dt / tau);

        const int meth = g_method.load(std::memory_order_relaxed);
        if (meth == 1)
        {
            const float sx = (float)GetSystemMetrics(SM_CXSCREEN) / vw;
            const float sy = (float)GetSystemMetrics(SM_CYSCREEN) / vh;
            apply_mouse(ImVec2(best_screen.x * sx, best_screen.y * sy), alpha);
        }
        else if (meth == 0)
        {
            apply_memory(snap.camera, point, alpha);
        }
        // methods 2/3/4 handled below in run()
    }

    void run()
    {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);

        while (g_running.load(std::memory_order_relaxed))
        {
            static bool key_down = false;
            static bool toggled = false;

            const int vk = g_key.load(std::memory_order_relaxed);
            const int mode = g_mode.load(std::memory_order_relaxed);
            const bool focused = cache::game_focused();
            const bool held = (vk != 0 && focused) ? ((GetAsyncKeyState(vk) & 0x8000) != 0) : false;

            if (held && !key_down)
                toggled = !toggled;
            key_down = held;

            bool want = false;
            switch (mode)
            {
            case 0: want = toggled; break;               
            case 1: want = held; break;                  
            case 2: want = true; break;                  
            case 3: want = vk == 0 ? true : !held; break; 
            default: want = held; break;
            }

            if (vk == 0 && mode != 2 && mode != 3)
                want = false;

            want = want && g_enabled.load(std::memory_order_relaxed) && focused;

            const int meth = g_method.load(std::memory_order_relaxed);

            static int s_dbg_meth = -1;
            static int s_dbg_tick = 0;
            if (meth != s_dbg_meth) {
                aim_log::log("[aim] method changed: %d -> %d  want=%d\n", s_dbg_meth, meth, (int)want);
                s_dbg_meth = meth;
            }

            if (want && meth >= 2)
            {
                const auto snap = cache::get();
                if (snap && snap->ready)
                {
                    const float fov_px = g_fov.load(std::memory_order_relaxed);
                    if (++s_dbg_tick % 500 == 1)
                        aim_log::log("[aim] tick meth=%d fov=%.0f players=%zu cam=0x%llX\n",
                            meth, fov_px, snap->players.size(), (unsigned long long)snap->camera);
                    if (meth == 2)
                        viewport_aim::tick(*snap, fov_px);
                    else if (meth == 3)
                        raycast_aim::tick(*snap, fov_px);
                    else if (meth == 4)
                        wraith_aim::tick(*snap, fov_px);
                }
                if (meth != 2) viewport_aim::clear();
                if (meth != 3) raycast_aim::idle();
                if (meth != 4) wraith_aim::idle();
                s_have_angles = false;
            }
            else if (want)
            {
                viewport_aim::clear();
                raycast_aim::idle();
                wraith_aim::idle();

                const auto snap = cache::get();
                if (snap && snap->ready)
                    tick(*snap);
            }
            else
            {
                s_have_angles = false;
                viewport_aim::clear();
                raycast_aim::idle();
                wraith_aim::idle();
            }

            if (want)
                std::this_thread::yield();
            else
                std::this_thread::sleep_for(std::chrono::milliseconds(4));
        }
    }
}

namespace aim
{
    void start()
    {
        if (g_running.exchange(true))
            return;

        aim_log::open();
        aim_log::log("[aim] started\n");
        worker = std::thread(run);
    }

    void stop()
    {
        if (!g_running.exchange(false))
            return;

        if (worker.joinable())
            worker.join();

        viewport_aim::shutdown();
        wraith_aim::shutdown();
        raycast_aim::shutdown();
    }

    void set_enabled(bool on) { g_enabled.store(on, std::memory_order_relaxed); }
    bool enabled() { return g_enabled.load(std::memory_order_relaxed); }

    void set_key(int vk) { g_key.store(vk, std::memory_order_relaxed); }
    int key() { return g_key.load(std::memory_order_relaxed); }

    void set_method(int m) { g_method.store(std::clamp(m, 0, 4), std::memory_order_relaxed); }
    int method() { return g_method.load(std::memory_order_relaxed); }

    void set_hitbox(int h) { g_hitbox.store(std::clamp(h, 0, 3), std::memory_order_relaxed); }
    int hitbox() { return g_hitbox.load(std::memory_order_relaxed); }

    void set_mode(int m) { g_mode.store(std::clamp(m, 0, 3), std::memory_order_relaxed); }
    int mode() { return g_mode.load(std::memory_order_relaxed); }

    void set_smooth(float v) { g_smooth.store(std::clamp(v, 1.0f, 40.0f), std::memory_order_relaxed); }
    float smooth() { return g_smooth.load(std::memory_order_relaxed); }

    void set_fov(float px) { g_fov.store(std::clamp(px, 20.0f, 800.0f), std::memory_order_relaxed); }
    float fov() { return g_fov.load(std::memory_order_relaxed); }
}
