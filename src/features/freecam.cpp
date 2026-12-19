#include "freecam.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <thread>

#include "cache.h"
#include "memory.h"
#include "offsets.h"
#include "overlay/overlay.h"
#include "rbx.h"

namespace
{
    std::atomic<bool> g_enabled{ false };
    std::atomic<bool> g_running{ false };
    std::atomic<float> g_speed{ 48.0f };
    std::atomic<float> g_sensitivity{ 0.002f };
    std::atomic<int> g_key{ 0 };
    std::thread worker;

    struct vec3 { float x, y, z; };

    bool s_active = false;
    vec3 s_pos{};
    float s_yaw = 0.0f;
    float s_pitch = 0.0f;

    float s_saved_walkspeed = 16.0f;
    float s_saved_walkspeed_check = 16.0f;
    bool s_speed_locked = false;

    std::uint64_t s_hrp_prim = 0;

    std::uint64_t s_saved_subject = 0;
    std::uint8_t s_saved_cam_type = 0;
    bool s_have_saved_cam = false;

    std::uint64_t s_cam_addr = 0;
    std::uint64_t s_cam_prim = 0;
    bool s_cam_is_part = false;
    bool s_saved_is_part = false;
    std::chrono::steady_clock::time_point s_last_cam_resolve{};
    std::chrono::steady_clock::time_point s_last_tick{};

    constexpr std::uint8_t k_cam_type_scriptable = 6;   

    void zero_velocity(std::uint64_t prim)
    {
        if (!valid_addr(prim))
            return;

        const vec3 zero{};
        mem.write_raw(prim + off::primitive::linear_velocity, &zero, sizeof(zero));
    }

    std::uint64_t resolve_hrp_prim(std::uint64_t character)
    {
        if (!valid_addr(character))
            return 0;

        return mem.read<std::uint64_t>(character + off::basepart::primitive);
    }

    void read_yaw_pitch(float& yaw, float& pitch)
    {
        float rot[9]{};
        const std::uint64_t at = (s_cam_is_part && valid_addr(s_cam_prim))
            ? s_cam_prim + off::primitive::rotation
            : s_cam_addr + off::camera::rotation;

        if (!mem.read_raw(at, rot, sizeof(rot)))
            return;

        vec3 fwd{ -rot[2], -rot[5], -rot[8] };
        const float len = std::sqrt(fwd.x * fwd.x + fwd.y * fwd.y + fwd.z * fwd.z);
        if (len < 0.000001f)
            return;

        fwd.x /= len; fwd.y /= len; fwd.z /= len;
        pitch = std::asinf(std::clamp(fwd.y, -1.0f, 1.0f));
        yaw = std::atan2f(fwd.x, -fwd.z);
    }

    vec3 read_cam_pos()
    {
        vec3 out{};
        const std::uint64_t at = (s_cam_is_part && valid_addr(s_cam_prim))
            ? s_cam_prim + off::primitive::position
            : s_cam_addr + off::camera::position;

        mem.read_raw(at, &out, sizeof(out));
        return out;
    }

    void write_cam_blob(const float blob[12])
    {
        const std::uint64_t at = (s_cam_is_part && valid_addr(s_cam_prim))
            ? s_cam_prim + off::primitive::rotation
            : s_cam_addr + off::camera::rotation;

        mem.write_raw(at, blob, sizeof(float) * 12);
    }

    bool resolve_cam_target(std::uint64_t workspace, std::uint64_t camera, bool force)
    {
        const auto now = std::chrono::steady_clock::now();
        if (!force && s_cam_addr != 0 &&
            std::chrono::duration_cast<std::chrono::milliseconds>(now - s_last_cam_resolve).count() < 2000)
            return true;

        s_last_cam_resolve = now;
        s_cam_addr = 0;
        s_cam_prim = 0;
        s_cam_is_part = false;

        std::uint64_t parent = 0;
        if (valid_addr(workspace))
        {
            const rbx::instance cam = rbx::find_child_of_class(rbx::instance{ workspace }, "Camera");
            if (cam)
                parent = cam.address;
        }
        if (!parent && valid_addr(camera))
            parent = camera;

        if (!parent)
            return false;

        const rbx::instance part = rbx::find_child(rbx::instance{ parent }, "Part");
        if (part)
        {
            const std::uint64_t prim = rbx::get_primitive_owner(part).address;
            if (valid_addr(prim))
            {
                s_cam_addr = part.address;
                s_cam_prim = prim;
                s_cam_is_part = true;
                return true;
            }
        }

        s_cam_addr = parent;
        s_cam_is_part = false;
        return true;
    }

    void write_camera_state()
    {
        if (s_cam_is_part || !valid_addr(s_cam_addr))
            return;

        mem.write<std::uint8_t>(s_cam_addr + off::camera::camera_type, k_cam_type_scriptable);
        mem.write<std::uint64_t>(s_cam_addr + off::camera::camera_subject, 0);
    }

    void lock_speed(std::uint64_t humanoid)
    {
        if (!valid_addr(humanoid))
            return;

        mem.write<float>(humanoid + off::humanoid_walkspeed::value, 0.0f);
        mem.write<float>(humanoid + off::humanoid_walkspeed::check, 0.0f);
        s_speed_locked = true;
    }

    void release_all(const cache::snapshot& snap)
    {
        if (s_speed_locked && valid_addr(snap.local.humanoid))
        {
            mem.write<float>(snap.local.humanoid + off::humanoid_walkspeed::value, s_saved_walkspeed);
            mem.write<float>(snap.local.humanoid + off::humanoid_walkspeed::check, s_saved_walkspeed_check);
            s_speed_locked = false;
        }

        if (valid_addr(s_hrp_prim))
        {
            zero_velocity(s_hrp_prim);
            s_hrp_prim = 0;
        }

        if (s_have_saved_cam && !s_saved_is_part && valid_addr(s_cam_addr))
        {
            mem.write<std::uint8_t>(s_cam_addr + off::camera::camera_type, s_saved_cam_type);
            mem.write<std::uint64_t>(s_cam_addr + off::camera::camera_subject, s_saved_subject);
            s_have_saved_cam = false;
        }

        s_active = false;
        s_cam_addr = 0;
        s_cam_prim = 0;
        s_cam_is_part = false;
    }

    void tick(const cache::snapshot& snap, bool want)
    {
        if (!want && !s_active)
            return;

        const auto now = std::chrono::steady_clock::now();

        if (!want)
        {
            release_all(snap);
            return;
        }

        if (!valid_addr(snap.camera) && !s_active)
            return;

        if (!s_active)
        {
            if (!resolve_cam_target(snap.workspace, snap.camera, true))
                return;

            s_pos = read_cam_pos();
            if (s_pos.x == 0.0f && s_pos.y == 0.0f && s_pos.z == 0.0f)
                return;

            read_yaw_pitch(s_yaw, s_pitch);

            if (valid_addr(snap.local.humanoid))
            {
                const float ws = mem.read<float>(snap.local.humanoid + off::humanoid_walkspeed::value);
                s_saved_walkspeed = (ws > 0.0f && ws <= 500.0f) ? ws : 16.0f;

                const float wsc = mem.read<float>(snap.local.humanoid + off::humanoid_walkspeed::check);
                s_saved_walkspeed_check = (wsc > 0.0f && wsc <= 500.0f) ? wsc : s_saved_walkspeed;
            }

            s_have_saved_cam = false;
            s_saved_is_part = s_cam_is_part;

            if (!s_cam_is_part && valid_addr(s_cam_addr))
            {
                s_saved_subject = mem.read<std::uint64_t>(s_cam_addr + off::camera::camera_subject);
                s_saved_cam_type = mem.read<std::uint8_t>(s_cam_addr + off::camera::camera_type);
                s_have_saved_cam = true;
            }

            s_hrp_prim = resolve_hrp_prim(snap.local.character);
            zero_velocity(s_hrp_prim);

            s_last_tick = now;
            s_active = true;
        }

        float dt = std::chrono::duration<float>(now - s_last_tick).count();
        s_last_tick = now;
        if (dt > 0.05f) dt = 0.05f;
        if (dt <= 0.0f) dt = 0.000001f;

        resolve_cam_target(snap.workspace, snap.camera, false);
        write_camera_state();

        if (!s_speed_locked || valid_addr(snap.local.humanoid))
            lock_speed(snap.local.humanoid);

        if (!valid_addr(s_hrp_prim))
            s_hrp_prim = resolve_hrp_prim(snap.local.character);

        zero_velocity(s_hrp_prim);

        const bool can_input = cache::game_focused();

        if (can_input)
        {
            long dx = 0, dy = 0;
            Overlay::ConsumeMouseDelta(dx, dy);

            if (dx != 0 || dy != 0)
            {
                const float sens = std::clamp(g_sensitivity.load(std::memory_order_relaxed), 0.0005f, 0.01f) * 0.25f;
                s_yaw += static_cast<float>(dx) * sens;
                s_pitch -= static_cast<float>(dy) * sens;
                s_pitch = std::clamp(s_pitch, -1.5f, 1.5f);
            }

            float fwd_in = 0.0f, side_in = 0.0f, up_in = 0.0f;
            if (GetAsyncKeyState('W') & 0x8000) fwd_in += 1.0f;
            if (GetAsyncKeyState('S') & 0x8000) fwd_in -= 1.0f;
            if (GetAsyncKeyState('D') & 0x8000) side_in += 1.0f;
            if (GetAsyncKeyState('A') & 0x8000) side_in -= 1.0f;
            if (GetAsyncKeyState(VK_SPACE) & 0x8000) up_in += 1.0f;
            if ((GetAsyncKeyState(VK_LCONTROL) & 0x8000) || (GetAsyncKeyState(VK_RCONTROL) & 0x8000)) up_in -= 1.0f;

            if (fwd_in != 0.0f || side_in != 0.0f || up_in != 0.0f)
            {
                const float cp = std::cosf(s_pitch);
                vec3 forward{ std::sinf(s_yaw) * cp, std::sinf(s_pitch), -std::cosf(s_yaw) * cp };
                vec3 right{ std::cosf(s_yaw), 0.0f, std::sinf(s_yaw) };
                vec3 up{ 0.0f, 1.0f, 0.0f };

                vec3 move{
                    forward.x * fwd_in + right.x * side_in + up.x * up_in,
                    forward.y * fwd_in + right.y * side_in + up.y * up_in,
                    forward.z * fwd_in + right.z * side_in + up.z * up_in };

                const float len = std::sqrt(move.x * move.x + move.y * move.y + move.z * move.z);
                if (len > 0.000001f)
                {
                    const float spd = std::clamp(g_speed.load(std::memory_order_relaxed), 5.0f, 500.0f);
                    const float scale = (spd * dt) / len;
                    s_pos.x += move.x * scale;
                    s_pos.y += move.y * scale;
                    s_pos.z += move.z * scale;
                }
            }
        }

        {
            const float cp = std::cosf(s_pitch);
            vec3 look{ std::sinf(s_yaw) * cp, std::sinf(s_pitch), -std::cosf(s_yaw) * cp };

            const float len = std::sqrt(look.x * look.x + look.y * look.y + look.z * look.z);
            if (len > 0.000001f)
            {
                look.x /= len; look.y /= len; look.z /= len;

                const vec3 world_up{ 0.0f, 1.0f, 0.0f };
                vec3 right{
                    look.y * world_up.z - look.z * world_up.y,
                    look.z * world_up.x - look.x * world_up.z,
                    look.x * world_up.y - look.y * world_up.x };

                const float right_len = std::sqrt(right.x * right.x + right.y * right.y + right.z * right.z);
                if (right_len > 0.000001f)
                {
                    right.x /= right_len; right.y /= right_len; right.z /= right_len;

                    vec3 up{
                        right.y * look.z - right.z * look.y,
                        right.z * look.x - right.x * look.z,
                        right.x * look.y - right.y * look.x };

                    const float up_len = std::sqrt(up.x * up.x + up.y * up.y + up.z * up.z);
                    if (up_len > 0.000001f)
                    {
                        up.x /= up_len; up.y /= up_len; up.z /= up_len;

                        const vec3 back{ -look.x, -look.y, -look.z };

                        const float blob[12] = {
                            right.x, up.x, back.x,
                            right.y, up.y, back.y,
                            right.z, up.z, back.z,
                            s_pos.x, s_pos.y, s_pos.z };

                        write_cam_blob(blob);
                    }
                }
            }
        }
    }

    void run()
    {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);

        while (g_running.load(std::memory_order_relaxed))
        {
            const auto snap = cache::get();
            const bool focused = cache::game_focused();

            {
                static bool key_down = false;
                const int vk = g_key.load(std::memory_order_relaxed);
                const bool down = (vk != 0 && focused) ? ((GetAsyncKeyState(vk) & 0x8000) != 0) : false;
                if (down && !key_down)
                    g_enabled.store(!g_enabled.load(std::memory_order_relaxed), std::memory_order_relaxed);
                key_down = down;
            }

            const bool want = g_enabled.load(std::memory_order_relaxed);

            if (snap && snap->ready)
            {
                if (want || s_active)
                    tick(*snap, want);
            }

            if (!want && !s_active)
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            else
                std::this_thread::yield();
        }
    }
}

namespace freecam
{
    void start()
    {
        if (g_running.exchange(true))
            return;

        worker = std::thread(run);
    }

    void stop()
    {
        if (!g_running.exchange(false))
            return;

        if (worker.joinable())
            worker.join();
    }

    void set_enabled(bool on) { g_enabled.store(on, std::memory_order_relaxed); }
    bool enabled() { return g_enabled.load(std::memory_order_relaxed); }

    void set_speed(float units_per_second) { g_speed.store(units_per_second, std::memory_order_relaxed); }
    float speed() { return g_speed.load(std::memory_order_relaxed); }

    void set_sensitivity(float radians_per_pixel) { g_sensitivity.store(radians_per_pixel, std::memory_order_relaxed); }
    float sensitivity() { return g_sensitivity.load(std::memory_order_relaxed); }

    void set_key(int vk) { g_key.store(vk, std::memory_order_relaxed); }
    int key() { return g_key.load(std::memory_order_relaxed); }
}
