#pragma once

#include <atomic>
#include <cmath>
#include <thread>
#include <chrono>
#include <Windows.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")

#include "../core/memory.h"
#include "../sdk/offsets.h"
#include "../sdk/w2s.h"
#include "cache.h"

namespace misc
{
    // ---- noclip ----
    inline std::atomic<bool> noclip_on{ false };

    inline void noclip_tick()
    {
        auto snap = cache::get();
        if (!snap || !snap->ready || !snap->local.has_character) return;
        auto children = rbx::get_children(rbx::instance{ snap->local.character });
        for (auto& child : children) {
            auto prim = rbx::get_primitive_owner(child);
            if (!prim) continue;
            std::uint8_t flags = mem.read<std::uint8_t>(prim.address + off::primitive::primitive_flags);
            if (noclip_on.load(std::memory_order_relaxed))
                flags &= ~off::primitive_flags::cancollide;
            else
                flags |= off::primitive_flags::cancollide;
            mem.write<std::uint8_t>(prim.address + off::primitive::primitive_flags, flags);
        }
    }

    // ---- walkspeed ----
    inline std::atomic<bool> walkspeed_on{ false };
    inline std::atomic<float> walkspeed_val{ 16.f };
    inline float walkspeed_saved = 16.f;

    inline void walkspeed_tick()
    {
        auto snap = cache::get();
        if (!snap || !snap->ready || !snap->local.humanoid) return;
        auto hum = snap->local.humanoid;
        if (walkspeed_on.load(std::memory_order_relaxed)) {
            float v = walkspeed_val.load(std::memory_order_relaxed);
            mem.write<float>(hum + off::humanoid_walkspeed::value, v);
            mem.write<float>(hum + off::humanoid_walkspeed::check, v);
        }
    }

    // ---- jump power ----
    inline std::atomic<bool> jumppower_on{ false };
    inline std::atomic<float> jumppower_val{ 50.f };

    inline void jumppower_tick()
    {
        auto snap = cache::get();
        if (!snap || !snap->ready || !snap->local.humanoid) return;
        auto hum = snap->local.humanoid;
        if (jumppower_on.load(std::memory_order_relaxed)) {
            float v = jumppower_val.load(std::memory_order_relaxed);
            mem.write<std::uint8_t>(hum + off::humanoid_jump::use_jump_power, 1);
            mem.write<float>(hum + off::humanoid_jump::jump_power, v);
            mem.write<float>(hum + off::humanoid_jump::jump_height, v * 0.144f);
        }
    }

    // ---- infinite jump ----
    inline std::atomic<bool> infjump_on{ false };
    inline std::atomic<int> infjump_key{ VK_SPACE };

    inline void infjump_tick()
    {
        if (!infjump_on.load(std::memory_order_relaxed)) return;
        if (!(GetAsyncKeyState(infjump_key.load(std::memory_order_relaxed)) & 0x8000)) return;
        auto snap = cache::get();
        if (!snap || !snap->ready || !snap->local.root_prim) return;
        float jp = mem.read<float>(snap->local.humanoid + off::humanoid_jump::jump_power);
        if (jp < 1.f) jp = 50.f;
        rbx::vector3 vel = mem.read<rbx::vector3>(snap->local.root_prim + off::primitive::linear_velocity);
        vel.y = jp;
        mem.write<rbx::vector3>(snap->local.root_prim + off::primitive::linear_velocity, vel);
    }

    // ---- no fall ----
    inline std::atomic<bool> nofall_on{ false };
    inline std::atomic<float> nofall_cap{ -10.f };

    inline void nofall_tick()
    {
        if (!nofall_on.load(std::memory_order_relaxed)) return;
        auto snap = cache::get();
        if (!snap || !snap->ready || !snap->local.root_prim) return;
        rbx::vector3 vel = mem.read<rbx::vector3>(snap->local.root_prim + off::primitive::linear_velocity);
        float cap = nofall_cap.load(std::memory_order_relaxed);
        if (vel.y < cap) {
            vel.y = cap;
            mem.write<rbx::vector3>(snap->local.root_prim + off::primitive::linear_velocity, vel);
        }
    }

    // ---- gravity ----
    inline std::atomic<bool> gravity_on{ false };
    inline std::atomic<float> gravity_val{ 196.2f };
    inline float gravity_saved = 196.2f;

    inline void gravity_tick()
    {
        if (!gravity_on.load(std::memory_order_relaxed)) return;
        auto snap = cache::get();
        if (!snap || !snap->ready || !snap->workspace) return;
        std::uint64_t w = mem.read<std::uint64_t>(snap->workspace + off::world::workspace_world);
        if (!valid_addr(w)) return;
        mem.write<float>(w + off::world::gravity, gravity_val.load(std::memory_order_relaxed));
    }

    // ---- hip height ----
    inline std::atomic<bool> hipheight_on{ false };
    inline std::atomic<float> hipheight_val{ 2.f };

    inline void hipheight_tick()
    {
        if (!hipheight_on.load(std::memory_order_relaxed)) return;
        auto snap = cache::get();
        if (!snap || !snap->ready || !snap->local.humanoid) return;
        mem.write<float>(snap->local.humanoid + off::humanoid_jump::hip_height,
                         hipheight_val.load(std::memory_order_relaxed));
    }

    // ---- anti-afk ----
    inline std::atomic<bool> antiafk_on{ false };
    inline std::atomic<float> antiafk_mins{ 5.f };
    inline std::chrono::steady_clock::time_point antiafk_last = std::chrono::steady_clock::now();

    inline void antiafk_tick()
    {
        if (!antiafk_on.load(std::memory_order_relaxed)) return;
        auto now = std::chrono::steady_clock::now();
        float mins = antiafk_mins.load(std::memory_order_relaxed);
        if (std::chrono::duration<float>(now - antiafk_last).count() < mins * 60.f) return;
        antiafk_last = now;

        HWND roblox = FindWindowW(nullptr, L"Roblox");
        if (!roblox) return;
        INPUT inp[2]{};
        inp[0].type = INPUT_KEYBOARD; inp[0].ki.wVk = VK_SPACE;
        inp[1].type = INPUT_KEYBOARD; inp[1].ki.wVk = VK_SPACE; inp[1].ki.dwFlags = KEYEVENTF_KEYUP;
        DWORD tid = GetWindowThreadProcessId(roblox, nullptr);
        AttachThreadInput(GetCurrentThreadId(), tid, TRUE);
        SetForegroundWindow(roblox);
        SendInput(2, inp, sizeof(INPUT));
        AttachThreadInput(GetCurrentThreadId(), tid, FALSE);
    }

    // ---- fly ----
    inline std::atomic<bool> fly_on{ false };
    inline std::atomic<int> fly_key{ VK_F3 };
    inline std::atomic<float> fly_speed{ 50.f };
    inline float fly_saved_ws = 16.f;

    inline void fly_tick()
    {
        auto snap = cache::get();
        if (!snap || !snap->ready || !snap->local.has_character || !snap->local.root_prim || !snap->camera) return;

        if (!fly_on.load(std::memory_order_relaxed)) return;

        auto hum = snap->local.humanoid;
        mem.write<float>(hum + off::humanoid_walkspeed::value, 0.f);
        mem.write<float>(hum + off::humanoid_walkspeed::check, 0.f);

        // disable collision on character parts
        auto children = rbx::get_children(rbx::instance{ snap->local.character });
        for (auto& child : children) {
            auto prim = rbx::get_primitive_owner(child);
            if (!prim) continue;
            std::uint8_t f = mem.read<std::uint8_t>(prim.address + off::primitive::primitive_flags);
            f &= ~off::primitive_flags::cancollide;
            mem.write<std::uint8_t>(prim.address + off::primitive::primitive_flags, f);
        }

        // read camera forward/right
        float rot[9];
        mem.read_raw(snap->camera + off::camera::rotation, rot, sizeof(rot));
        rbx::vector3 fwd{ rot[2], rot[5], rot[8] };
        rbx::vector3 right{ rot[0], rot[3], rot[6] };
        rbx::vector3 up{ 0, 1, 0 };

        rbx::vector3 move{};
        if (GetAsyncKeyState('W') & 0x8000) { move.x += fwd.x; move.y += fwd.y; move.z += fwd.z; }
        if (GetAsyncKeyState('S') & 0x8000) { move.x -= fwd.x; move.y -= fwd.y; move.z -= fwd.z; }
        if (GetAsyncKeyState('D') & 0x8000) { move.x += right.x; move.y += right.y; move.z += right.z; }
        if (GetAsyncKeyState('A') & 0x8000) { move.x -= right.x; move.y -= right.y; move.z -= right.z; }
        if (GetAsyncKeyState(VK_SPACE) & 0x8000) { move.y += 1.f; }
        if (GetAsyncKeyState(VK_LCONTROL) & 0x8000) { move.y -= 1.f; }

        float len = std::sqrt(move.x * move.x + move.y * move.y + move.z * move.z);
        float spd = fly_speed.load(std::memory_order_relaxed);
        float dt = 1.f / 20.f; // misc thread runs at ~20hz

        rbx::vector3 pos = mem.read<rbx::vector3>(snap->local.root_prim + off::primitive::position);
        if (len > 0.001f) {
            float inv = spd * dt / len;
            pos.x += move.x * inv;
            pos.y += move.y * inv;
            pos.z += move.z * inv;
        }
        mem.write<rbx::vector3>(snap->local.root_prim + off::primitive::position, pos);
        mem.write<rbx::vector3>(snap->local.root_prim + off::primitive::linear_velocity, { 0, 0, 0 });
    }

    // ---- spectate ----
    inline std::atomic<bool> spectate_on{ false };
    inline std::atomic<int> spectate_idx{ 0 }; // index into player list

    inline void spectate_tick()
    {
        auto snap = cache::get();
        if (!snap || !snap->ready || !snap->camera) return;
        if (!spectate_on.load(std::memory_order_relaxed)) return;
        int idx = spectate_idx.load(std::memory_order_relaxed);
        if (idx < 0 || idx >= (int)snap->players.size()) return;
        auto& target = snap->players[idx];
        if (target.is_local || !target.humanoid) return;
        mem.write<std::uint64_t>(snap->camera + off::camera::camera_subject, target.humanoid);
    }

    inline void spectate_stop()
    {
        auto snap = cache::get();
        if (!snap || !snap->ready || !snap->camera || !snap->local.humanoid) return;
        mem.write<std::uint64_t>(snap->camera + off::camera::camera_subject, snap->local.humanoid);
        spectate_on = false;
    }

    // ---- fov changer ----
    inline std::atomic<bool> fov_on{ false };
    inline std::atomic<float> fov_val{ 90.f };
    inline float fov_saved = 0.f;

    inline void fov_tick()
    {
        auto snap = cache::get();
        if (!snap || !snap->ready || !snap->camera) return;
        if (!fov_on.load(std::memory_order_relaxed)) return;
        float deg = fov_val.load(std::memory_order_relaxed);
        float stored = std::tan(deg * 0.5f * 3.14159265f / 180.f);
        mem.write<float>(snap->camera + off::camera::field_of_view, stored);
    }

    // ---- hitbox expander ----
    inline std::atomic<bool> hitbox_on{ false };
    inline std::atomic<float> hitbox_scale{ 5.f };

    inline void hitbox_tick()
    {
        if (!hitbox_on.load(std::memory_order_relaxed)) return;
        auto snap = cache::get();
        if (!snap || !snap->ready) return;
        float scale = hitbox_scale.load(std::memory_order_relaxed);
        for (auto& e : snap->players) {
            if (e.is_local || !e.has_character) continue;
            if (e.head.x == 0.f && e.head.y == 0.f && e.head.z == 0.f) continue;
            auto children = rbx::get_children(rbx::instance{ e.character });
            for (auto& child : children) {
                std::string cname = rbx::get_name(child);
                if (cname != "Head") continue;
                auto prim = rbx::get_primitive_owner(child);
                if (!prim) break;
                rbx::vector3 sz = mem.read<rbx::vector3>(prim.address + off::primitive::size);
                if (sz.x < 0.1f || sz.x > 50.f) break;
                rbx::vector3 inflated{ scale, scale, scale };
                mem.write<rbx::vector3>(prim.address + off::primitive::size, inflated);
                break;
            }
        }
    }

    // ---- triggerbot ----
    inline std::atomic<bool> triggerbot_on{ false };
    inline std::atomic<int> triggerbot_key{ VK_XBUTTON2 };
    inline std::atomic<int> triggerbot_key_mode{ 1 }; // 0=toggle,1=hold
    inline std::atomic<float> triggerbot_fov{ 10.f };
    inline std::atomic<float> triggerbot_delay{ 50.f }; // ms
    inline bool triggerbot_toggled = false;
    inline std::chrono::steady_clock::time_point triggerbot_last_fire{};

    inline void triggerbot_tick()
    {
        int mode = triggerbot_key_mode.load(std::memory_order_relaxed);
        int key = triggerbot_key.load(std::memory_order_relaxed);
        bool pressed = key && (GetAsyncKeyState(key) & 0x8000);

        if (mode == 0) { if (pressed) triggerbot_toggled = !triggerbot_toggled; }
        else triggerbot_toggled = pressed;

        if (!triggerbot_on.load(std::memory_order_relaxed) || !triggerbot_toggled) return;

        auto snap = cache::get();
        if (!snap || !snap->ready || !snap->has_view) return;

        float view[16], vw, vh;
        if (!cache::read_view(view, vw, vh)) return;

        ImVec2 center(vw * 0.5f, vh * 0.5f);
        float fov = triggerbot_fov.load(std::memory_order_relaxed);
        float best_dist = fov;
        bool found = false;

        for (auto& e : snap->players) {
            if (e.is_local || !e.has_character || !e.has_parts) continue;
            ImVec2 screen;
            if (!w2s::world_to_screen(view, e.head, vw, vh, screen)) continue;
            float dx = screen.x - center.x, dy = screen.y - center.y;
            float dist = std::sqrt(dx * dx + dy * dy);
            if (dist < best_dist) { best_dist = dist; found = true; }
        }

        if (!found) return;

        auto now = std::chrono::steady_clock::now();
        float delay_ms = triggerbot_delay.load(std::memory_order_relaxed);
        if (std::chrono::duration<float, std::milli>(now - triggerbot_last_fire).count() < delay_ms) return;

        triggerbot_last_fire = now;
        INPUT inp[2]{};
        inp[0].type = INPUT_MOUSE; inp[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
        inp[1].type = INPUT_MOUSE; inp[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
        SendInput(2, inp, sizeof(INPUT));
    }

    // ---- autoshoot ----
    inline std::atomic<bool> autoshoot_on{ false };
    inline std::atomic<float> autoshoot_delay{ 100.f };
    inline std::chrono::steady_clock::time_point autoshoot_last{};

    inline void autoshoot_tick()
    {
        if (!autoshoot_on.load(std::memory_order_relaxed)) return;

        auto snap = cache::get();
        if (!snap || !snap->ready || !snap->has_view) return;

        float view[16], vw, vh;
        if (!cache::read_view(view, vw, vh)) return;

        ImVec2 center(vw * 0.5f, vh * 0.5f);
        bool on_target = false;

        for (auto& e : snap->players) {
            if (e.is_local || !e.has_character || !e.has_parts) continue;
            ImVec2 head_s, root_s;
            if (!w2s::world_to_screen(view, e.head, vw, vh, head_s)) continue;
            if (!w2s::world_to_screen(view, e.position, vw, vh, root_s)) continue;
            float left = std::min(head_s.x, root_s.x) - 20.f;
            float right = std::max(head_s.x, root_s.x) + 20.f;
            float top = std::min(head_s.y, root_s.y) - 10.f;
            float bottom = std::max(head_s.y, root_s.y) + 10.f;
            if (center.x >= left && center.x <= right && center.y >= top && center.y <= bottom) {
                on_target = true; break;
            }
        }

        if (!on_target) return;

        auto now = std::chrono::steady_clock::now();
        if (std::chrono::duration<float, std::milli>(now - autoshoot_last).count() < autoshoot_delay.load(std::memory_order_relaxed)) return;
        autoshoot_last = now;

        INPUT inp[2]{};
        inp[0].type = INPUT_MOUSE; inp[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
        inp[1].type = INPUT_MOUSE; inp[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
        SendInput(2, inp, sizeof(INPUT));
    }

    // ---- antifling ----
    inline std::atomic<bool> antifling_on{ false };
    inline std::atomic<float> antifling_threshold{ 100.f };
    inline rbx::vector3 antifling_safe_pos{};
    inline std::chrono::steady_clock::time_point antifling_safe_time{};

    inline void antifling_tick()
    {
        if (!antifling_on.load(std::memory_order_relaxed)) return;
        auto snap = cache::get();
        if (!snap || !snap->ready || !snap->local.root_prim) return;

        auto prim = snap->local.root_prim;
        rbx::vector3 vel = mem.read<rbx::vector3>(prim + off::primitive::linear_velocity);
        rbx::vector3 avel = mem.read<rbx::vector3>(prim + off::primitive::angular_velocity);
        float speed = std::sqrt(vel.x * vel.x + vel.y * vel.y + vel.z * vel.z);
        float aspeed = std::sqrt(avel.x * avel.x + avel.y * avel.y + avel.z * avel.z);
        float thresh = antifling_threshold.load(std::memory_order_relaxed);

        auto now = std::chrono::steady_clock::now();

        if (speed < thresh && aspeed < thresh * 0.5f) {
            antifling_safe_pos = mem.read<rbx::vector3>(prim + off::primitive::position);
            antifling_safe_time = now;
            return;
        }

        // flung — hammer position + zero velocity for ~14ms
        for (int i = 0; i < 7; i++) {
            mem.write<rbx::vector3>(prim + off::primitive::position, antifling_safe_pos);
            mem.write<rbx::vector3>(prim + off::primitive::linear_velocity, { 0, 0, 0 });
            mem.write<rbx::vector3>(prim + off::primitive::angular_velocity, { 0, 0, 0 });
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }

    // ---- aim prediction (ballistics for Fallen-type games) ----
    inline std::atomic<bool> predict_on{ false };
    inline std::atomic<float> predict_bullet_speed{ 300.f };
    inline std::atomic<float> predict_bullet_gravity{ 196.2f };

    // call from aim thread or overlay to get predicted aim point
    inline rbx::vector3 predict_position(const rbx::vector3& target, const rbx::vector3& target_vel,
                                          const rbx::vector3& shooter, float bullet_speed, float bullet_gravity)
    {
        rbx::vector3 delta{ target.x - shooter.x, target.y - shooter.y, target.z - shooter.z };
        float dist = std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
        if (dist < 0.1f || bullet_speed < 1.f) return target;

        float t = dist / bullet_speed;
        // iterate twice for better convergence
        for (int i = 0; i < 2; i++) {
            rbx::vector3 predicted{
                target.x + target_vel.x * t,
                target.y + target_vel.y * t + 0.5f * bullet_gravity * t * t,
                target.z + target_vel.z * t
            };
            float dx = predicted.x - shooter.x, dy = predicted.y - shooter.y, dz = predicted.z - shooter.z;
            dist = std::sqrt(dx * dx + dy * dy + dz * dz);
            t = dist / bullet_speed;
        }

        return {
            target.x + target_vel.x * t,
            target.y + target_vel.y * t + 0.5f * bullet_gravity * t * t,
            target.z + target_vel.z * t
        };
    }

    // ---- hitsound ----
    inline std::atomic<bool> hitsound_on{ false };
    inline std::atomic<float> hitsound_volume{ 0.5f };
    inline float hitsound_prev_hp[256]{}; // indexed by player cache order, rough tracking
    inline int hitsound_prev_count = 0;

    inline void hitsound_tick()
    {
        if (!hitsound_on.load(std::memory_order_relaxed)) return;
        auto snap = cache::get();
        if (!snap || !snap->ready) return;

        int count = std::min((int)snap->players.size(), 256);
        bool play = false;

        for (int i = 0; i < count; i++) {
            auto& e = snap->players[i];
            if (e.is_local || !e.has_character) continue;
            if (i < hitsound_prev_count && hitsound_prev_hp[i] > e.health && e.health > 0.f)
                play = true;
            hitsound_prev_hp[i] = e.health;
        }
        hitsound_prev_count = count;

        if (play) {
            float vol = hitsound_volume.load(std::memory_order_relaxed);
            // generate a short beep wav in memory
            static std::vector<unsigned char> wav;
            int samples = 2205; // 50ms at 44100
            wav.assign(44 + samples * 2, 0);
            auto put = [&](int at, unsigned v, int n) { for (int j = 0; j < n; j++) wav[at + j] = (v >> (8 * j)) & 0xFF; };
            memcpy(wav.data(), "RIFF", 4); put(4, (unsigned)wav.size() - 8, 4); memcpy(wav.data() + 8, "WAVEfmt ", 8);
            put(16, 16, 4); put(20, 1, 2); put(22, 1, 2); put(24, 44100, 4); put(28, 88200, 4); put(32, 2, 2); put(34, 16, 2);
            memcpy(wav.data() + 36, "data", 4); put(40, samples * 2, 4);
            for (int i = 0; i < samples; i++) {
                double t = i / 44100.0;
                short v = (short)(vol * 8000 * std::exp(-t * 80) * std::sin(t * 6.283185 * 800));
                put(44 + i * 2, (unsigned short)v, 2);
            }
            PlaySoundW((LPCWSTR)wav.data(), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
        }
    }

    // ---- misc thread (runs all the small tickers) ----
    inline std::atomic<bool> running{ false };
    inline std::thread worker;

    inline void run()
    {
        while (running.load(std::memory_order_relaxed)) {
            noclip_tick();
            walkspeed_tick();
            jumppower_tick();
            infjump_tick();
            nofall_tick();
            gravity_tick();
            hipheight_tick();
            antiafk_tick();
            fly_tick();
            spectate_tick();
            fov_tick();
            hitbox_tick();
            triggerbot_tick();
            autoshoot_tick();
            antifling_tick();
            hitsound_tick();
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }

    inline void start() { if (running.exchange(true)) return; worker = std::thread(run); }
    inline void stop() { if (!running.exchange(false)) return; if (worker.joinable()) worker.join(); }
}
