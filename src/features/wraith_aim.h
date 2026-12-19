#pragma once

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>
#include <algorithm>
#include <Windows.h>

#include "../core/memory.h"
#include "../sdk/offsets.h"
#include "../sdk/w2s.h"
#include "cache.h"
#include "aim_log.h"

namespace wraith_aim
{
    inline std::atomic<bool> g_enabled{ false };

    namespace detail
    {
        inline std::atomic<bool> s_run{ false };
        inline std::atomic<bool> s_active{ false };
        inline std::atomic<std::uint64_t> s_waddr{ 0 };
        inline float s_blob[12]{};
        inline std::mutex s_blobMtx;
        inline std::thread s_thread;
        inline bool s_started = false;

        inline void apply_blob(std::uint64_t addr, const float blob[12])
        {
            if (!addr || !mem.attached()) return;
            // write to camera rotation (9 floats rot + 3 floats pos = 12 floats)
            mem.write_raw(addr + off::camera::rotation, blob, sizeof(float) * 12);
        }

        inline void writer_loop()
        {
            while (s_run.load(std::memory_order_acquire))
            {
                if (s_active.load(std::memory_order_acquire))
                {
                    float blob[12];
                    std::uint64_t addr = 0;
                    {
                        std::lock_guard<std::mutex> lk(s_blobMtx);
                        memcpy(blob, s_blob, sizeof(blob));
                        addr = s_waddr.load(std::memory_order_relaxed);
                    }
                    apply_blob(addr, blob);
                    if (GetAsyncKeyState(VK_LBUTTON) & 0x8000)
                        apply_blob(addr, blob);
                }
                bool held = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
                std::this_thread::sleep_for(std::chrono::milliseconds(
                    (s_active.load(std::memory_order_acquire) && held) ? 1 : 10));
            }
        }

        inline void ensure_writer()
        {
            if (s_started) return;
            s_started = true;
            s_run.store(true, std::memory_order_release);
            try { s_thread = std::thread(writer_loop); }
            catch (...) { s_started = false; s_run.store(false, std::memory_order_release); }
        }

        inline void set_active(bool on, const rbx::vector3& target, std::uint64_t cam_addr)
        {
            if (!on) {
                s_active.store(false, std::memory_order_release);
                return;
            }
            if (target.x == 0.0f && target.y == 0.0f && target.z == 0.0f) return;
            if (!cam_addr || !mem.attached()) { s_active.store(false, std::memory_order_release); return; }

            rbx::vector3 pos;
            pos.x = mem.read<float>(cam_addr + off::camera::position);
            pos.y = mem.read<float>(cam_addr + off::camera::position + 4);
            pos.z = mem.read<float>(cam_addr + off::camera::position + 8);
            if (!std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z)) return;

            rbx::vector3 wantFwd;
            wantFwd.x = target.x - pos.x;
            wantFwd.y = target.y - pos.y;
            wantFwd.z = target.z - pos.z;
            float len = std::sqrt(wantFwd.x * wantFwd.x + wantFwd.y * wantFwd.y + wantFwd.z * wantFwd.z);
            if (len < 0.000001f) return;
            wantFwd.x /= len; wantFwd.y /= len; wantFwd.z /= len;

            // read current camera forward for smoothing
            float curRot[9]{};
            float curYaw = 0.f, curPitch = 0.f;
            if (mem.read_raw(cam_addr + off::camera::rotation, curRot, sizeof(curRot))) {
                float fx = -curRot[2], fy = -curRot[5], fz = -curRot[8];
                float fl = std::sqrt(fx * fx + fy * fy + fz * fz);
                if (fl > 0.0001f) {
                    curPitch = std::asinf(std::clamp(fy / fl, -1.0f, 1.0f));
                    curYaw = std::atan2f(fx / fl, -fz / fl);
                }
            }

            float wantPitch = std::asinf(std::clamp(wantFwd.y, -1.0f, 1.0f));
            float wantYaw = std::atan2f(wantFwd.x, -wantFwd.z);

            // no smoothing — snap to target (wraith is a silent method, speed matters)
            float newYaw = wantYaw, newPitch = wantPitch;
            float cp = std::cosf(newPitch);
            rbx::vector3 look;
            look.x = std::sinf(newYaw) * cp;
            look.y = std::sinf(newPitch);
            look.z = -std::cosf(newYaw) * cp;
            float llen = std::sqrt(look.x * look.x + look.y * look.y + look.z * look.z);
            if (llen < 0.000001f) return;
            look.x /= llen; look.y /= llen; look.z /= llen;

            // right = cross(look, worldUp)
            rbx::vector3 right;
            right.x = look.y * 0.0f - look.z * 1.0f;  // look x (0,1,0)
            right.y = look.z * 0.0f - look.x * 0.0f;
            right.z = look.x * 1.0f - look.y * 0.0f;
            // actually: right = cross(worldUp, look) = (1*(-look.z) - 0, 0 - 0*(-look.z)... let me just do it properly
            // worldUp = (0,1,0), look = (lx,ly,lz)
            // right = look x worldUp would be wrong direction, we want worldUp x (-look) or similar
            // from the reference: right = cross( look cross worldUp ) ... let me match the reference exactly
            // reference does: right = { look.y*up.z - look.z*up.y, look.z*up.x - look.x*up.z, look.x*up.y - look.y*up.x }
            // with up = (0,1,0): right = { look.y*0 - look.z*1, look.z*0 - look.x*0, look.x*1 - look.y*0 }
            right.x = -look.z;
            right.y = 0.0f;
            right.z = look.x;
            float rlen = std::sqrt(right.x * right.x + right.y * right.y + right.z * right.z);
            if (rlen < 0.000001f) return;
            right.x /= rlen; right.y /= rlen; right.z /= rlen;

            // up = cross(right, look)
            rbx::vector3 up;
            up.x = right.y * look.z - right.z * look.y;
            up.y = right.z * look.x - right.x * look.z;
            up.z = right.x * look.y - right.y * look.x;
            float ulen = std::sqrt(up.x * up.x + up.y * up.y + up.z * up.z);
            if (ulen < 0.000001f) return;
            up.x /= ulen; up.y /= ulen; up.z /= ulen;

            rbx::vector3 back;
            back.x = -look.x; back.y = -look.y; back.z = -look.z;

            float blob[12] = {
                right.x, up.x, back.x,
                right.y, up.y, back.y,
                right.z, up.z, back.z,
                pos.x, pos.y, pos.z
            };

            apply_blob(cam_addr, blob);
            {
                std::lock_guard<std::mutex> lk(s_blobMtx);
                memcpy(s_blob, blob, sizeof(blob));
                s_waddr.store(cam_addr, std::memory_order_relaxed);
            }
            ensure_writer();
            s_active.store(true, std::memory_order_release);
            static int s_wr_log = 0;
            if (++s_wr_log % 200 == 1)
                aim_log::log("[wraith] set_active: cam=0x%llX target=(%.1f,%.1f,%.1f)\n",
                    (unsigned long long)cam_addr, target.x, target.y, target.z);
        }
    }

    inline bool is_active()
    {
        return detail::s_active.load(std::memory_order_acquire);
    }

    inline void idle()
    {
        detail::s_active.store(false, std::memory_order_release);
    }

    inline void shutdown()
    {
        detail::s_active.store(false, std::memory_order_release);
        detail::s_run.store(false, std::memory_order_release);
        if (detail::s_thread.joinable()) {
            try { detail::s_thread.join(); } catch (...) {}
        }
        detail::s_started = false;
    }

    // called from aim thread
    inline void tick(const cache::snapshot& snap, float fov_px)
    {
        if (!snap.ready || !snap.camera) { idle(); return; }

        float view[16]{};
        float vw = 0.f, vh = 0.f;
        if (!cache::read_view(view, vw, vh)) { idle(); return; }

        const float cx = vw * 0.5f, cy = vh * 0.5f;
        const cache::entity* best = nullptr;
        float best_dist = fov_px;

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

        if (!best) { idle(); return; }
        detail::set_active(true, best->head, snap.camera);
    }
}
