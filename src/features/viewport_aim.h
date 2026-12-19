#pragma once

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <Windows.h>

#include "../core/memory.h"
#include "../sdk/offsets.h"
#include "../sdk/w2s.h"
#include "cache.h"
#include "aim_log.h"

namespace viewport_aim
{
    inline std::atomic<bool> g_enabled{ false };

    namespace detail
    {
        struct Vec2i16 { std::int16_t x = 0, y = 0; };
        static_assert(sizeof(Vec2i16) == 4);

        inline std::atomic<bool> g_active{ false };
        inline std::atomic<bool> g_stop{ false };
        inline std::atomic<bool> g_spoofed{ false };
        inline std::atomic<float> g_tx{ 0.f }, g_ty{ 0.f }, g_tz{ 0.f };
        inline HANDLE g_thread = nullptr;
        inline std::uint64_t g_cam = 0;
        inline float g_dims_x = 0.f, g_dims_y = 0.f;
        inline Vec2i16 g_last{};
        inline int g_fails = 0;

        inline bool get_scene(float view[16], float& dw, float& dh)
        {
            auto base = mem.base();
            if (!base) return false;
            auto ve = mem.read<std::uint64_t>(base + off::visual_engine::pointer);
            if (!ve) return false;
            if (!mem.read_raw(ve + off::visual_engine::view_matrix, view, sizeof(float) * 16))
                return false;
            if (off::visual_engine::dimensions) {
                dw = mem.read<float>(ve + off::visual_engine::dimensions);
                dh = mem.read<float>(ve + off::visual_engine::dimensions + sizeof(float));
            } else {
                dw = (float)GetSystemMetrics(SM_CXSCREEN);
                dh = (float)GetSystemMetrics(SM_CYSCREEN);
            }
            return (dw >= 1.f && dh >= 1.f);
        }

        inline bool w2s_viewport(const rbx::vector3& pos, float view[16], float dw, float dh, float& sx, float& sy)
        {
            float x = pos.x * view[0] + pos.y * view[1] + pos.z * view[2] + view[3];
            float y = pos.x * view[4] + pos.y * view[5] + pos.z * view[6] + view[7];
            float w = pos.x * view[12] + pos.y * view[13] + pos.z * view[14] + view[15];
            if (w < 0.001f) return false;
            float inv = 1.0f / w;
            sx = (dw * 0.5f) * (1.0f + x * inv);
            sy = (dh * 0.5f) * (1.0f - y * inv);
            return (sx > 0.f && sy > 0.f && sx < dw && sy < dh);
        }

        inline Vec2i16 calc_viewport(float tx, float ty, float dw, float dh, float mx, float my)
        {
            constexpr double kMaxShift = 0.65;
            double tyd = (double)ty;
            if (tyd > (double)dh - 1.0) tyd = (double)dh - 1.0;
            if (tyd < 1.0) tyd = 1.0;
            double ratio = (double)my / tyd;
            double vy = (double)dh * ratio;
            double maxDy = (double)dh * kMaxShift;
            double rawDy = vy - (double)dh;
            if (rawDy > maxDy) vy = (double)dh + maxDy;
            else if (rawDy < -maxDy) vy = (double)dh - maxDy;
            if (vy > 32767.0) vy = 32767.0;
            if (vy < 1.0) vy = 1.0;
            ratio = vy / (double)dh;
            double vx = 2.0 * (double)mx - ratio * (2.0 * (double)tx - (double)dw);
            double maxDx = (double)dw * kMaxShift;
            double rawDx = vx - (double)dw;
            if (rawDx > maxDx) vx = (double)dw + maxDx;
            else if (rawDx < -maxDx) vx = (double)dw - maxDx;
            if (vx > 32767.0) vx = 32767.0;
            if (vx < 1.0) vx = 1.0;
            return { (std::int16_t)std::lround(vx), (std::int16_t)std::lround(vy) };
        }

        inline HWND s_hwnd = nullptr;
        inline float s_cw = 0.f, s_ch = 0.f;
        inline std::chrono::steady_clock::time_point s_lastWnd{};

        inline bool get_mouse_in_viewport(float dw, float dh, float& mx, float& my)
        {
            auto now = std::chrono::steady_clock::now();
            if (!s_hwnd || !IsWindow(s_hwnd) ||
                std::chrono::duration_cast<std::chrono::milliseconds>(now - s_lastWnd).count() >= 2000)
            {
                s_lastWnd = now;
                s_hwnd = FindWindowW(nullptr, L"Roblox");
                if (!s_hwnd || !IsWindow(s_hwnd)) return false;
                RECT cr{};
                if (!GetClientRect(s_hwnd, &cr)) { s_hwnd = nullptr; return false; }
                s_cw = (float)(cr.right - cr.left);
                s_ch = (float)(cr.bottom - cr.top);
                if (s_cw < 1.f || s_ch < 1.f) { s_hwnd = nullptr; return false; }
            }
            POINT pt{};
            if (!GetCursorPos(&pt) || !ScreenToClient(s_hwnd, &pt)) return false;
            if (pt.x < 0 || pt.y < 0 || pt.x >= (LONG)s_cw || pt.y >= (LONG)s_ch) return false;
            mx = (float)pt.x * (dw / s_cw);
            my = (float)pt.y * (dh / s_ch);
            if (mx > dw - 1.f) mx = dw - 1.f;
            if (mx < 1.f) mx = 1.f;
            if (my > dh - 1.f) my = dh - 1.f;
            if (my < 1.f) my = 1.f;
            return true;
        }

        inline void write_viewport(std::uint64_t cam, const Vec2i16& v)
        {
            if (!cam || !mem.attached()) return;
            mem.write<Vec2i16>(cam + off::camera::viewport_int16, v);
            g_spoofed.store(true, std::memory_order_release);
        }

        inline void restore_viewport()
        {
            if (!g_cam || g_dims_x < 1.f || g_dims_y < 1.f || !mem.attached()) return;
            Vec2i16 v{ (std::int16_t)std::lround(g_dims_x), (std::int16_t)std::lround(g_dims_y) };
            mem.write<Vec2i16>(g_cam + off::camera::viewport_int16, v);
        }

        inline bool compute(Vec2i16& out)
        {
            auto snap = cache::get();
            if (!snap || !snap->ready || !snap->camera) return false;
            rbx::vector3 world{
                g_tx.load(std::memory_order_relaxed),
                g_ty.load(std::memory_order_relaxed),
                g_tz.load(std::memory_order_relaxed)
            };
            float view[16]{};
            float dw = 0.f, dh = 0.f;
            if (!get_scene(view, dw, dh)) return false;
            float sx = 0.f, sy = 0.f;
            if (!w2s_viewport(world, view, dw, dh, sx, sy)) return false;
            float mx = 0.f, my = 0.f;
            if (!get_mouse_in_viewport(dw, dh, mx, my)) return false;
            out = calc_viewport(sx, sy, dw, dh, mx, my);
            g_cam = snap->camera;
            g_dims_x = dw;
            g_dims_y = dh;
            return true;
        }

        inline DWORD WINAPI writer_thread(LPVOID)
        {
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL);
            bool on = false;
            while (!g_stop.load(std::memory_order_acquire))
            {
                if (!g_active.load(std::memory_order_acquire))
                {
                    if (on) {
                        restore_viewport();
                        g_spoofed.store(false, std::memory_order_release);
                        g_fails = 0;
                        on = false;
                    }
                    Sleep(16);
                    continue;
                }
                Vec2i16 v{};
                if (compute(v))
                {
                    Vec2i16 cur = mem.attached() ? mem.read<Vec2i16>(g_cam + off::camera::viewport_int16) : Vec2i16{};
                    if (cur.x != v.x || cur.y != v.y)
                        write_viewport(g_cam, v);
                    else
                        g_spoofed.store(true, std::memory_order_release);
                    g_last = v;
                    g_fails = 0;
                    on = true;
                }
                else if (on && g_fails < 40)
                {
                    ++g_fails;
                    write_viewport(g_cam, g_last);
                }
                else if (on)
                {
                    restore_viewport();
                    g_spoofed.store(false, std::memory_order_release);
                    on = false;
                    g_fails = 0;
                }
                Sleep(4);
            }
            restore_viewport();
            g_spoofed.store(false, std::memory_order_release);
            return 0;
        }

        inline void ensure_thread()
        {
            if (g_thread) return;
            g_stop.store(false, std::memory_order_release);
            g_thread = CreateThread(nullptr, 0, &writer_thread, nullptr, 0, nullptr);
        }

        inline void set_target(const rbx::vector3& world)
        {
            ensure_thread();
            g_tx.store(world.x, std::memory_order_relaxed);
            g_ty.store(world.y, std::memory_order_relaxed);
            g_tz.store(world.z, std::memory_order_relaxed);
            g_active.store(true, std::memory_order_release);
            static int s_vp_log = 0;
            if (++s_vp_log % 200 == 1)
                aim_log::log("[viewport] set_target: (%.1f,%.1f,%.1f) cam=0x%llX\n",
                    world.x, world.y, world.z, (unsigned long long)g_cam);
        }
    }

    inline void clear()
    {
        detail::g_active.store(false, std::memory_order_release);
        if (detail::g_spoofed.load(std::memory_order_acquire)) {
            detail::restore_viewport();
            detail::g_spoofed.store(false, std::memory_order_release);
        }
    }

    inline bool is_active()
    {
        return detail::g_active.load(std::memory_order_acquire) &&
               detail::g_spoofed.load(std::memory_order_acquire);
    }

    inline void shutdown()
    {
        detail::g_active.store(false, std::memory_order_release);
        if (!detail::g_thread) return;
        detail::g_stop.store(true, std::memory_order_release);
        WaitForSingleObject(detail::g_thread, 1000);
        CloseHandle(detail::g_thread);
        detail::g_thread = nullptr;
        detail::g_cam = 0;
        detail::g_dims_x = detail::g_dims_y = 0.f;
    }

    // called from aim thread — finds closest enemy, sets the viewport spoof target
    inline void tick(const cache::snapshot& snap, float fov_px)
    {
        if (!snap.ready || !snap.camera) { clear(); return; }

        float view[16]{};
        float vw = 0.f, vh = 0.f;
        if (!cache::read_view(view, vw, vh)) { clear(); return; }

        const float cx = vw * 0.5f, cy = vh * 0.5f;
        const cache::entity* best = nullptr;
        float best_dist = fov_px;
        int hitbox = 0; // head by default for silent

        for (const cache::entity& e : snap.players)
        {
            if (e.is_local || !e.has_character || !e.has_parts) continue;
            const rbx::vector3 point = e.head;
            if (point.x == 0.0f && point.y == 0.0f && point.z == 0.0f) continue;

            ImVec2 screen;
            if (!w2s::world_to_screen(view, point, vw, vh, screen)) continue;

            float dx = screen.x - cx, dy = screen.y - cy;
            float dist = std::sqrt(dx * dx + dy * dy);
            if (dist < best_dist) {
                best_dist = dist;
                best = &e;
            }
        }

        if (!best) { clear(); return; }
        detail::set_target(best->head);
    }
}
