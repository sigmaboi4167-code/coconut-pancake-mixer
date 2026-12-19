#pragma once

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <cstddef>
#include <cstdio>
#include <vector>
#include <Windows.h>
#include <TlHelp32.h>

#include "../core/memory.h"
#include "../sdk/offsets.h"
#include "../sdk/w2s.h"
#include "cache.h"
#include "aim_log.h"

#ifndef CFG_CALL_TARGET_VALID
#define CFG_CALL_TARGET_VALID 0x00000001
#endif

namespace raycast_aim
{
    inline std::atomic<bool> g_enabled{ false };

    namespace detail
    {
        constexpr std::size_t k_stub_bytes = 0x200;

#pragma pack(push, 4)
        struct RaycastState
        {
            std::uint32_t active = 0;
            std::uint32_t reserved = 0;
            float target_x = 0.f;
            float target_y = 0.f;
            float target_z = 0.f;
            float scale = 1.15f;
            std::uint64_t calls = 0;
            float cam_x = 0.f;
            float cam_y = 0.f;
            float cam_z = 0.f;
        };
#pragma pack(pop)
        static_assert(offsetof(RaycastState, active) == 0x00);
        static_assert(offsetof(RaycastState, target_x) == 0x08);
        static_assert(offsetof(RaycastState, calls) == 0x18);
        static_assert(offsetof(RaycastState, cam_x) == 0x20);

        struct Hook
        {
            std::uintptr_t thunk = 0;
            std::uintptr_t state = 0;
            std::uintptr_t original = 0;
            std::uintptr_t module_base = 0;
            bool installed = false;
            bool active = false;
        };

        inline Hook g_hook{};
        inline auto g_last_fail = std::chrono::steady_clock::time_point{};
        inline std::uintptr_t g_last_base = 0;
        inline auto g_last_slot_check = std::chrono::steady_clock::time_point{};

        inline bool addr_ok(std::uintptr_t a) { return a >= 0x10000ull && a < 0x00007FFFFFFFFFFFull; }

        inline bool w_mem(std::uintptr_t a, const void* d, std::size_t s)
        {
            if (!addr_ok(a) || !d || !s || !mem.attached()) return false;
            return mem.write_raw(a, d, s);
        }

        inline bool read_val(std::uintptr_t a, void* d, std::size_t s)
        {
            if (!mem.attached()) return false;
            return mem.read_raw(a, d, s);
        }

        inline std::size_t page_sz()
        {
            static std::size_t p = 0;
            if (!p) { SYSTEM_INFO i{}; GetSystemInfo(&i); p = i.dwPageSize ? (std::size_t)i.dwPageSize : 0x1000u; }
            return p;
        }

        inline bool is_exec_prot(DWORD p)
        {
            const DWORD x = p & 0xFF;
            return x == PAGE_EXECUTE || x == PAGE_EXECUTE_READ ||
                   x == PAGE_EXECUTE_READWRITE || x == PAGE_EXECUTE_WRITECOPY;
        }

        inline bool region_exec(std::uintptr_t a)
        {
            if (!mem.attached()) return false;
            MEMORY_BASIC_INFORMATION mbi{};
            if (!VirtualQueryEx(mem.handle(), reinterpret_cast<void*>(a), &mbi, sizeof(mbi)))
                return false;
            return mbi.State == MEM_COMMIT && is_exec_prot(mbi.Protect);
        }

        inline bool protect_remote(std::uintptr_t address, std::size_t size, DWORD protection, DWORD* old_protect = nullptr)
        {
            if (!addr_ok(address) || !size || !mem.attached()) return false;
            const std::uintptr_t mask = ~(static_cast<std::uintptr_t>(page_sz()) - 1);
            const std::uintptr_t base = address & mask;
            const std::uintptr_t end = (address + size + page_sz() - 1) & mask;
            DWORD old = 0;
            if (!VirtualProtectEx(mem.handle(), reinterpret_cast<void*>(base),
                static_cast<SIZE_T>(end - base), protection, &old))
                return false;
            if (old_protect) *old_protect = old;
            return true;
        }

        inline bool write_protected(std::uintptr_t address, const void* data, std::size_t size)
        {
            if (!addr_ok(address) || !data || !size) return false;
            DWORD old = 0;
            const bool changed = protect_remote(address, size, PAGE_EXECUTE_READWRITE, &old);
            const bool wrote = w_mem(address, data, size);
            if (changed) protect_remote(address, size, old, nullptr);
            return wrote;
        }

        inline bool mark_cfg(std::uintptr_t t)
        {
            static FARPROC proc = nullptr;
            if (!proc) {
                const char* mods[] = { "kernelbase.dll", "kernel32.dll", "api-ms-win-core-memory-l1-1-3.dll" };
                for (auto* m : mods) {
                    HMODULE h = GetModuleHandleA(m);
                    if (!h) h = LoadLibraryA(m);
                    if (!h) continue;
                    proc = GetProcAddress(h, "SetProcessValidCallTargets");
                    if (proc) break;
                }
            }
            if (!proc || !mem.attached()) return false;
            struct Info { ULONG_PTR Offset; ULONG Flags; } info{};
            info.Offset = t & (page_sz() - 1);
            info.Flags = CFG_CALL_TARGET_VALID;
            using Fn = BOOL(WINAPI*)(HANDLE, PVOID, SIZE_T, ULONG, void*);
            return reinterpret_cast<Fn>(proc)(
                mem.handle(),
                reinterpret_cast<void*>((t & ~(static_cast<std::uintptr_t>(page_sz()) - 1))),
                page_sz(), 1, &info) != 0;
        }

        inline void append_u64(std::vector<std::uint8_t>& c, std::uint64_t v)
        {
            const auto* b = reinterpret_cast<const std::uint8_t*>(&v);
            c.insert(c.end(), b, b + 8);
        }

        inline void patch_rel32(std::vector<std::uint8_t>& c, std::size_t o, std::size_t t)
        {
            const std::int32_t v = static_cast<std::int32_t>(static_cast<std::ptrdiff_t>(t) - static_cast<std::ptrdiff_t>(o + 4));
            std::memcpy(c.data() + o, &v, 4);
        }

        inline std::vector<std::uint8_t> make_hook_thunk(std::uintptr_t state, std::uintptr_t orig)
        {
            std::vector<std::uint8_t> c;
            c.reserve(384);
            std::vector<std::size_t> inactive;
            auto je_inactive = [&] { c.insert(c.end(), { 0x0F, 0x84 }); inactive.push_back(c.size()); c.insert(c.end(), { 0, 0, 0, 0 }); };
            auto jbe_inactive = [&] { c.insert(c.end(), { 0x0F, 0x86 }); inactive.push_back(c.size()); c.insert(c.end(), { 0, 0, 0, 0 }); };

            c.insert(c.end(), { 0x48, 0x83, 0xEC, 0x68 });
            c.insert(c.end(), { 0x49, 0xBA }); append_u64(c, state);
            c.insert(c.end(), { 0x41, 0x83, 0x3A, 0x00 }); je_inactive();
            c.insert(c.end(), { 0x4D, 0x85, 0xC0 }); je_inactive();
            c.insert(c.end(), { 0x4D, 0x85, 0xC9 }); je_inactive();

            c.insert(c.end(), { 0xF3, 0x41, 0x0F, 0x10, 0x42, 0x08 });
            c.insert(c.end(), { 0xF3, 0x41, 0x0F, 0x5C, 0x00 });
            c.insert(c.end(), { 0xF3, 0x0F, 0x11, 0x44, 0x24, 0x40 });
            c.insert(c.end(), { 0xF3, 0x41, 0x0F, 0x10, 0x4A, 0x0C });
            c.insert(c.end(), { 0xF3, 0x41, 0x0F, 0x5C, 0x48, 0x04 });
            c.insert(c.end(), { 0xF3, 0x0F, 0x11, 0x4C, 0x24, 0x44 });
            c.insert(c.end(), { 0xF3, 0x41, 0x0F, 0x10, 0x52, 0x10 });
            c.insert(c.end(), { 0xF3, 0x41, 0x0F, 0x5C, 0x50, 0x08 });
            c.insert(c.end(), { 0xF3, 0x0F, 0x11, 0x54, 0x24, 0x48 });

            c.insert(c.end(), { 0x0F, 0x28, 0xD8 });
            c.insert(c.end(), { 0xF3, 0x0F, 0x59, 0xDB });
            c.insert(c.end(), { 0x0F, 0x28, 0xE1 });
            c.insert(c.end(), { 0xF3, 0x0F, 0x59, 0xE4 });
            c.insert(c.end(), { 0xF3, 0x0F, 0x58, 0xDC });
            c.insert(c.end(), { 0x0F, 0x28, 0xE2 });
            c.insert(c.end(), { 0xF3, 0x0F, 0x59, 0xE4 });
            c.insert(c.end(), { 0xF3, 0x0F, 0x58, 0xDC });
            c.insert(c.end(), { 0xF3, 0x0F, 0x51, 0xDB });
            c.insert(c.end(), { 0x0F, 0x57, 0xED });
            c.insert(c.end(), { 0x0F, 0x2E, 0xDD }); jbe_inactive();

            c.insert(c.end(), { 0xF3, 0x41, 0x0F, 0x10, 0x21 });
            c.insert(c.end(), { 0xF3, 0x0F, 0x59, 0xE4 });
            c.insert(c.end(), { 0xF3, 0x41, 0x0F, 0x10, 0x69, 0x04 });
            c.insert(c.end(), { 0xF3, 0x0F, 0x59, 0xED });
            c.insert(c.end(), { 0xF3, 0x0F, 0x58, 0xE5 });
            c.insert(c.end(), { 0xF3, 0x41, 0x0F, 0x10, 0x69, 0x08 });
            c.insert(c.end(), { 0xF3, 0x0F, 0x59, 0xED });
            c.insert(c.end(), { 0xF3, 0x0F, 0x58, 0xE5 });
            c.insert(c.end(), { 0xF3, 0x0F, 0x51, 0xE4 });
            c.insert(c.end(), { 0x0F, 0x57, 0xED });
            c.insert(c.end(), { 0x0F, 0x2E, 0xE5 }); jbe_inactive();

            c.insert(c.end(), { 0x41, 0x8B, 0x42, 0x04 });
            c.insert(c.end(), { 0xA8, 0x01 });
            c.insert(c.end(), { 0x0F, 0x85 });
            const std::size_t wallbang_jmp = c.size();
            c.insert(c.end(), { 0, 0, 0, 0 });

            const std::size_t dir_only_off = c.size();
            c.insert(c.end(), { 0x0F, 0x28, 0xEC });
            c.insert(c.end(), { 0xF3, 0x0F, 0x5E, 0xEB });
            c.insert(c.end(), { 0xF3, 0x0F, 0x59, 0xC5 });
            c.insert(c.end(), { 0xF3, 0x0F, 0x59, 0xCD });
            c.insert(c.end(), { 0xF3, 0x0F, 0x59, 0xD5 });
            c.insert(c.end(), { 0xF3, 0x41, 0x0F, 0x11, 0x01 });
            c.insert(c.end(), { 0xF3, 0x41, 0x0F, 0x11, 0x49, 0x04 });
            c.insert(c.end(), { 0xF3, 0x41, 0x0F, 0x11, 0x51, 0x08 });
            c.insert(c.end(), { 0x49, 0xFF, 0x42, 0x18 });
            c.push_back(0xE9);
            const std::size_t to_call = c.size();
            c.insert(c.end(), { 0, 0, 0, 0 });

            const std::size_t wallbang_off = c.size();
            patch_rel32(c, wallbang_jmp, wallbang_off);

            c.insert(c.end(), { 0xF3, 0x41, 0x0F, 0x10, 0x20 });
            c.insert(c.end(), { 0xF3, 0x41, 0x0F, 0x5C, 0x62, 0x20 });
            c.insert(c.end(), { 0xF3, 0x0F, 0x59, 0xE4 });
            c.insert(c.end(), { 0xF3, 0x41, 0x0F, 0x10, 0x68, 0x04 });
            c.insert(c.end(), { 0xF3, 0x41, 0x0F, 0x5C, 0x6A, 0x24 });
            c.insert(c.end(), { 0xF3, 0x0F, 0x59, 0xED });
            c.insert(c.end(), { 0xF3, 0x0F, 0x58, 0xE5 });
            c.insert(c.end(), { 0xF3, 0x41, 0x0F, 0x10, 0x68, 0x08 });
            c.insert(c.end(), { 0xF3, 0x41, 0x0F, 0x5C, 0x6A, 0x28 });
            c.insert(c.end(), { 0xF3, 0x0F, 0x59, 0xED });
            c.insert(c.end(), { 0xF3, 0x0F, 0x58, 0xE5 });
            c.insert(c.end(), { 0xB8, 0x00, 0x00, 0x10, 0x41 });
            c.insert(c.end(), { 0x66, 0x0F, 0x6E, 0xE8 });
            c.insert(c.end(), { 0x0F, 0x2F, 0xE5 });
            c.insert(c.end(), { 0x0F, 0x82 });
            const std::size_t cam_jb = c.size();
            c.insert(c.end(), { 0, 0, 0, 0 });
            patch_rel32(c, cam_jb, dir_only_off);

            c.insert(c.end(), { 0xF3, 0x0F, 0x5E, 0xC3 });
            c.insert(c.end(), { 0xF3, 0x0F, 0x5E, 0xCB });
            c.insert(c.end(), { 0xF3, 0x0F, 0x5E, 0xD3 });

            c.insert(c.end(), { 0x0F, 0x28, 0xE0 });
            c.insert(c.end(), { 0xF3, 0x41, 0x0F, 0x59, 0x62, 0x14 });
            c.insert(c.end(), { 0xF3, 0x41, 0x0F, 0x10, 0x6A, 0x08 });
            c.insert(c.end(), { 0xF3, 0x0F, 0x5C, 0xEC });
            c.insert(c.end(), { 0xF3, 0x0F, 0x11, 0x6C, 0x24, 0x50 });
            c.insert(c.end(), { 0xF3, 0x0F, 0x58, 0xE4 });
            c.insert(c.end(), { 0xF3, 0x0F, 0x11, 0x64, 0x24, 0x40 });

            c.insert(c.end(), { 0x0F, 0x28, 0xE1 });
            c.insert(c.end(), { 0xF3, 0x41, 0x0F, 0x59, 0x62, 0x14 });
            c.insert(c.end(), { 0xF3, 0x41, 0x0F, 0x10, 0x6A, 0x0C });
            c.insert(c.end(), { 0xF3, 0x0F, 0x5C, 0xEC });
            c.insert(c.end(), { 0xF3, 0x0F, 0x11, 0x6C, 0x24, 0x54 });
            c.insert(c.end(), { 0xF3, 0x0F, 0x58, 0xE4 });
            c.insert(c.end(), { 0xF3, 0x0F, 0x11, 0x64, 0x24, 0x44 });

            c.insert(c.end(), { 0x0F, 0x28, 0xE2 });
            c.insert(c.end(), { 0xF3, 0x41, 0x0F, 0x59, 0x62, 0x14 });
            c.insert(c.end(), { 0xF3, 0x41, 0x0F, 0x10, 0x6A, 0x10 });
            c.insert(c.end(), { 0xF3, 0x0F, 0x5C, 0xEC });
            c.insert(c.end(), { 0xF3, 0x0F, 0x11, 0x6C, 0x24, 0x58 });
            c.insert(c.end(), { 0xF3, 0x0F, 0x58, 0xE4 });
            c.insert(c.end(), { 0xF3, 0x0F, 0x11, 0x64, 0x24, 0x48 });

            c.insert(c.end(), { 0x4C, 0x8D, 0x44, 0x24, 0x50 });
            c.insert(c.end(), { 0x4C, 0x8D, 0x4C, 0x24, 0x40 });
            c.insert(c.end(), { 0x49, 0xFF, 0x42, 0x18 });

            const std::size_t call_off = c.size();
            patch_rel32(c, to_call, call_off);
            const std::size_t inactive_off = c.size();
            for (auto o : inactive) patch_rel32(c, o, inactive_off);

            c.insert(c.end(), { 0x48, 0x8B, 0x84, 0x24, 0x90, 0x00, 0x00, 0x00 });
            c.insert(c.end(), { 0x48, 0x89, 0x44, 0x24, 0x20 });
            c.insert(c.end(), { 0x48, 0xB8 }); append_u64(c, orig);
            c.insert(c.end(), { 0xFF, 0xD0 });
            c.insert(c.end(), { 0x48, 0x83, 0xC4, 0x68 });
            c.push_back(0xC3);
            return c;
        }

        inline std::uintptr_t module_base_of(const wchar_t* name)
        {
            if (!mem.attached() || !name) return 0;
            HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, mem.pid());
            if (snap == INVALID_HANDLE_VALUE) return 0;
            MODULEENTRY32W me{}; me.dwSize = sizeof(me);
            std::uintptr_t out = 0;
            if (Module32FirstW(snap, &me)) {
                do { if (_wcsicmp(me.szModule, name) == 0) { out = reinterpret_cast<std::uintptr_t>(me.modBaseAddr); break; } } while (Module32NextW(snap, &me));
            }
            CloseHandle(snap);
            return out;
        }

        inline std::uintptr_t module_base() { return module_base_of(L"RobloxPlayerBeta.exe"); }

        inline std::uintptr_t alloc_page(std::size_t size, DWORD prot)
        {
            if (!mem.attached()) return 0;
            void* p = VirtualAllocEx(mem.handle(), nullptr, size, MEM_COMMIT | MEM_RESERVE, prot);
            return reinterpret_cast<std::uintptr_t>(p);
        }

        inline void free_remote(std::uintptr_t p)
        {
            if (!p || !mem.attached()) return;
            VirtualFreeEx(mem.handle(), reinterpret_cast<void*>(p), 0, MEM_RELEASE);
        }

        inline std::uintptr_t find_cave_in_module(std::uintptr_t mod, std::size_t need, std::uintptr_t min_off, std::uintptr_t ignore)
        {
            if (!addr_ok(mod) || !need) return 0;
            IMAGE_DOS_HEADER dos{};
            if (!read_val(mod, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE) return 0;
            IMAGE_NT_HEADERS64 nt{};
            const std::uintptr_t nt_addr = mod + static_cast<std::uintptr_t>(dos.e_lfanew);
            if (!read_val(nt_addr, &nt, sizeof(nt)) || nt.Signature != IMAGE_NT_SIGNATURE) return 0;
            const std::uintptr_t sec_base = nt_addr + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + nt.FileHeader.SizeOfOptionalHeader;
            for (WORD i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
                IMAGE_SECTION_HEADER sec{};
                if (!read_val(sec_base + static_cast<std::uintptr_t>(i) * sizeof(sec), &sec, sizeof(sec))) break;
                if ((sec.Characteristics & IMAGE_SCN_MEM_EXECUTE) == 0) continue;
                const std::uintptr_t off = sec.VirtualAddress;
                const std::size_t size = sec.Misc.VirtualSize ? sec.Misc.VirtualSize : sec.SizeOfRawData;
                if (!off || size < need) continue;
                std::uintptr_t scan_off = off < min_off ? min_off : off;
                if (scan_off >= off + size) continue;
                const std::uintptr_t start = mod + scan_off;
                const std::size_t scan = static_cast<std::size_t>(off + size - scan_off);
                std::vector<std::uint8_t> buf(scan);
                if (!read_val(start, buf.data(), buf.size())) continue;
                std::size_t run_start = 0, run_len = 0;
                for (std::size_t j = 0; j < buf.size(); ++j) {
                    const std::uint8_t b = buf[j];
                    if (b != 0x00 && b != 0xCC && b != 0x90) { run_len = 0; run_start = j + 1; continue; }
                    ++run_len;
                    if (run_len < need) continue;
                    const std::uintptr_t cand = start + run_start;
                    const std::uintptr_t aligned = (cand + 0x0F) & ~static_cast<std::uintptr_t>(0x0F);
                    const std::size_t loss = static_cast<std::size_t>(aligned - cand);
                    if (run_len < need + loss) continue;
                    if (ignore && aligned == ignore) continue;
                    if (g_hook.thunk && aligned == g_hook.thunk) continue;
                    return aligned;
                }
            }
            return 0;
        }

        inline std::uintptr_t find_dll_cave(std::size_t need, std::uintptr_t ignore)
        {
            static const wchar_t* pref[] = { L"winsta.dll", L"win32u.dll", L"user32.dll" };
            for (std::size_t i = 0; i < 3; ++i) {
                const std::uintptr_t mod = module_base_of(pref[i]);
                if (!mod) continue;
                const std::uintptr_t cave = find_cave_in_module(mod, need, i == 0 ? 0x2000u : 0x1000u, ignore);
                if (cave) return cave;
            }
            return 0;
        }

        inline std::uintptr_t slot_addr(std::uintptr_t base)
        {
            return base + off::world_root::raycast_bound_desc + off::world_root::raycast_bound_fn;
        }

        inline void deactivate_state()
        {
            if (!g_hook.state || !mem.attached()) return;
            std::uint32_t z = 0;
            w_mem(g_hook.state, &z, sizeof(z));
        }

        inline void free_state()
        {
            if (g_hook.state) { free_remote(g_hook.state); g_hook.state = 0; }
        }

        inline bool restore_slot()
        {
            if (!g_hook.module_base || !addr_ok(g_hook.original) || !g_hook.thunk) return false;
            if (!mem.attached()) return false;
            const std::uintptr_t live = module_base();
            if (!live || live != g_hook.module_base) return false;
            const std::uintptr_t slot = slot_addr(g_hook.module_base);
            if (mem.read<std::uintptr_t>(slot) != g_hook.thunk) return false;
            return write_protected(slot, &g_hook.original, sizeof(g_hook.original));
        }

        inline bool do_install()
        {
            if (g_hook.installed) return true;
            const std::uintptr_t base = module_base();
            if (!base || !mem.attached()) { aim_log::log("[raycast] do_install: no base or not attached\n"); return false; }
            const auto now = std::chrono::steady_clock::now();
            if (g_last_fail.time_since_epoch().count() != 0 && now - g_last_fail < std::chrono::milliseconds(1500))
                return false;
            const std::uintptr_t slot = slot_addr(base);
            aim_log::log("[raycast] do_install: base=0x%llX slot=0x%llX\n", (unsigned long long)base, (unsigned long long)slot);
            const std::uintptr_t fn = mem.read<std::uintptr_t>(slot);
            aim_log::log("[raycast] do_install: fn=0x%llX\n", (unsigned long long)fn);
            if (!addr_ok(fn) || !region_exec(fn)) { aim_log::log("[raycast] do_install: bad fn (offsets stale?)\n"); g_last_fail = now; return false; }

            if (g_hook.thunk && g_hook.state && g_hook.original == fn) {
                mark_cfg(g_hook.thunk);
                if (write_protected(slot, &g_hook.thunk, sizeof(g_hook.thunk)) &&
                    mem.read<std::uintptr_t>(slot) == g_hook.thunk) {
                    g_hook.module_base = base; g_hook.installed = true;
                    deactivate_state(); return true;
                }
            }

            if (!g_hook.state) g_hook.state = alloc_page(page_sz(), PAGE_READWRITE);
            if (!g_hook.state) { g_last_fail = now; return false; }

            auto thunk = make_hook_thunk(g_hook.state, fn);
            if (thunk.size() > k_stub_bytes) { g_last_fail = now; return false; }

            std::uintptr_t stub = 0;
            std::uintptr_t ign = 0;
            for (int attempt = 0; attempt < 3 && !stub; ++attempt) {
                const std::uintptr_t cand = find_dll_cave(k_stub_bytes, ign);
                if (!cand) break;
                if (!write_protected(cand, thunk.data(), thunk.size())) { ign = cand; continue; }
                std::vector<std::uint8_t> back(thunk.size());
                if (!read_val(cand, back.data(), back.size()) || memcmp(back.data(), thunk.data(), thunk.size()) != 0) { ign = cand; continue; }
                stub = cand;
            }
            if (!stub) { g_last_fail = now; return false; }

            RaycastState empty{}; empty.scale = 1.15f;
            if (!w_mem(g_hook.state, &empty, sizeof(empty))) { g_last_fail = now; return false; }

            FlushInstructionCache(mem.handle(), reinterpret_cast<void*>(stub), thunk.size());
            mark_cfg(stub);
            if (!region_exec(stub)) { g_last_fail = now; return false; }
            if (!write_protected(slot, &stub, sizeof(stub)) || mem.read<std::uintptr_t>(slot) != stub) { g_last_fail = now; return false; }

            g_hook.module_base = base;
            g_hook.original = fn;
            g_hook.thunk = stub;
            g_hook.installed = true;
            g_hook.active = false;
            aim_log::log("[raycast] INSTALLED: thunk=0x%llX state=0x%llX orig=0x%llX\n",
                (unsigned long long)stub, (unsigned long long)g_hook.state, (unsigned long long)fn);
            return true;
        }

        inline void remove_hook()
        {
            aim_log::log("[raycast] remove_hook\n");
            deactivate_state();
            restore_slot();
            g_hook.installed = false;
            g_hook.active = false;
            if (!mem.attached()) { free_state(); g_hook = {}; }
        }

        inline void ensure_hook(bool want)
        {
            const std::uintptr_t base = module_base();
            const bool alive = mem.attached();
            if (g_hook.installed && (!alive || !base)) { remove_hook(); g_last_base = 0; return; }
            if (g_hook.installed && base && g_last_base && base != g_last_base) remove_hook();
            if (base) g_last_base = base;
            if (!want) { if (g_hook.installed) remove_hook(); return; }
            if (!base || !alive) return;
            const auto now = std::chrono::steady_clock::now();
            if (g_hook.installed && g_hook.thunk) {
                if (g_last_slot_check.time_since_epoch().count() == 0 || now - g_last_slot_check >= std::chrono::milliseconds(250)) {
                    g_last_slot_check = now;
                    if (mem.read<std::uintptr_t>(slot_addr(base)) != g_hook.thunk) {
                        g_hook.installed = false; g_hook.module_base = 0;
                    }
                }
            }
            if (!g_hook.installed) do_install();
        }

        inline void set_hook_active(bool on, const rbx::vector3& world_target)
        {
            if (!on) { deactivate_state(); g_hook.active = false; return; }
            if (!g_hook.installed || !g_hook.state) return;
#pragma pack(push, 4)
            struct Payload { std::uint32_t reserved; float tx, ty, tz, scale; std::uint64_t calls; float cx, cy, cz; };
#pragma pack(pop)
            Payload p{};
            p.reserved = 1; // wallbang mode
            p.tx = world_target.x; p.ty = world_target.y; p.tz = world_target.z;
            p.scale = 1.15f;
            auto snap = cache::get();
            if (snap && snap->camera && mem.attached()) {
                rbx::vector3 cp;
                cp.x = mem.read<float>(snap->camera + off::camera::position);
                cp.y = mem.read<float>(snap->camera + off::camera::position + 4);
                cp.z = mem.read<float>(snap->camera + off::camera::position + 8);
                if (std::isfinite(cp.x) && std::isfinite(cp.y) && std::isfinite(cp.z)) {
                    p.cx = cp.x; p.cy = cp.y; p.cz = cp.z;
                }
            }
            w_mem(g_hook.state + offsetof(RaycastState, reserved), &p, sizeof(p));
            std::uint32_t one = 1;
            w_mem(g_hook.state + offsetof(RaycastState, active), &one, sizeof(one));
            g_hook.active = true;
            static int s_act_log = 0;
            if (++s_act_log % 200 == 1)
                aim_log::log("[raycast] active: target=(%.1f,%.1f,%.1f) cam=(%.1f,%.1f,%.1f)\n",
                    p.tx, p.ty, p.tz, p.cx, p.cy, p.cz);
        }
    }

    inline bool is_active() { return detail::g_hook.active; }

    inline void idle()
    {
        detail::set_hook_active(false, rbx::vector3{});
    }

    inline void shutdown()
    {
        detail::ensure_hook(false);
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
        detail::ensure_hook(true);
        detail::set_hook_active(true, best->head);
    }
}
