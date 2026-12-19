#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include "../core/memory.h"
#include "../sdk/offsets.h"
#include "../features/cache.h"
#include <Windows.h>
#include <TlHelp32.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <cstdio>

#ifndef CFG_CALL_TARGET_VALID
#define CFG_CALL_TARGET_VALID 0x00000001
#endif

#pragma comment(lib, "d3dcompiler.lib")

namespace native_chams
{
    inline bool g_enabled = false;
    inline int  g_shader_mode = 0;
    inline float g_fill_color[4] = { 1.0f, 0.3f, 0.3f, 0.85f };
    inline float g_glow_color[3] = { 1.0f, 0.4f, 0.4f };
    inline bool g_glow_enabled = true;

    inline void log(const char* fmt, ...)
    {
        static FILE* f = nullptr;
        if (!f) {
            char path[MAX_PATH]{};
            GetEnvironmentVariableA("USERPROFILE", path, MAX_PATH);
            strcat_s(path, "\\Desktop\\chams_log.txt");
            fopen_s(&f, path, "w");
            if (!f) return;
        }
        va_list ap; va_start(ap, fmt);
        vfprintf(f, fmt, ap);
        va_end(ap);
        fprintf(f, "\n");
        fflush(f);
    }

    constexpr int k_slot_create_buf = 3;
    constexpr int k_slot_create_ps = 15;
    constexpr int k_slot_create_blend = 20;
    constexpr int k_slot_create_dss = 21;
    constexpr int k_slot_psset = 9;
    constexpr int k_slot_psget = 74;
    constexpr int k_slot_pscb = 16;
    constexpr int k_slot_dssset = 36;
    constexpr int k_slot_dssget = 92;
    constexpr int k_slot_blendset = 35;
    constexpr int k_slot_blendget = 91;
    constexpr int k_slot_update = 48;
    constexpr int k_slot_present = 8;
    constexpr int k_slot_dc_draw = 28;
    constexpr int k_vt_cap = 510;

    constexpr std::uint32_t k_cmd_ps = 2;
    constexpr std::uint32_t k_cmd_buf = 4;
    constexpr std::uint32_t k_cmd_blend = 5;
    constexpr std::uint32_t k_cmd_dss = 7;

    constexpr int k_max_targets = 512;
    constexpr int k_max_ents = 256;
    constexpr int k_ent_budget = 2048;

    inline constexpr char k_hlsl[] = R"HLSL(
cbuffer Cham : register(b13)
{
    float4 color;
    float4 glow;
    float time;
    int mode;
    float depth_scale;
    float depth_bias;
};
struct Out { float4 c : SV_TARGET; float z : SV_DEPTH; };
float3 screen_normal(float4 pos) {
    float2 g = float2(ddx(pos.w), ddy(pos.w)) / max(abs(pos.w), 1e-6) * 480.0;
    return normalize(float3(g, 1.0));
}
float hash21(float2 p) { p = frac(p * float2(123.34, 456.21)); p += dot(p, p + 45.32); return frac(p.x * p.y); }
float vnoise(float2 p) {
    float2 i = floor(p); float2 f = frac(p); f = f * f * (3.0 - 2.0 * f);
    float a = hash21(i); float b = hash21(i + float2(1.0, 0.0));
    float c = hash21(i + float2(0.0, 1.0)); float d = hash21(i + float2(1.0, 1.0));
    return lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y);
}
float fbm2(float2 p) {
    float a = 0.0; float w = 0.5;
    [unroll] for (int k = 0; k < 4; ++k) { a += w * vnoise(p); p = p * 2.02 + 7.3; w *= 0.5; }
    return a;
}
float3 hue_rot(float3 c, float h) {
    float3 k = float3(0.57735, 0.57735, 0.57735);
    return c * cos(h) + cross(k, c) * sin(h) + k * dot(k, c) * (1.0 - cos(h));
}
float3 lit(float3 fill, float3 N, float amb, float k) {
    return fill * (amb + saturate(dot(N, normalize(float3(0.45, -0.70, 0.55)))) * k);
}
float3 spec(float3 fill, float3 N, float amb, float k, float p) {
    float3 L = normalize(float3(0.50, -0.80, 0.35));
    float3 H = normalize(L + float3(0.0, 0.0, 1.0));
    return fill * (amb + saturate(dot(N, L)) * k) + pow(saturate(dot(N, H)), p);
}
void add_glow(inout float3 c, inout float a, float mask) {
    float w = saturate(mask) * glow.a; float t = w / (1.0 + w);
    c = lerp(c, glow.rgb, t); c += glow.rgb * t * t * 0.75;
    a = saturate(a + t * (1.0 - a) * 0.9);
}
Out ps_main(float4 pos : SV_POSITION) {
    float3 fill = color.rgb; float a = color.a;
    float3 N = screen_normal(pos);
    float rim = saturate(1.0 - saturate(N.z));
    float rp = pow(abs(rim), 2.4);
    float edge = saturate(length(fwidth(N)) * 2.2);
    float gmask = rp * 0.55 + edge * 0.8;
    float3 c = fill;
    switch (mode) {
    case 0: break;
    case 1: c = lit(fill, N, 0.32, 0.68); gmask = pow(abs(rim), 2.0) * 0.7 + edge * 0.55; break;
    case 2: c = fill * (0.38 + saturate(N.y) * 0.35); gmask = edge * 0.7; break;
    case 3: c = fill * (0.18 + pow(abs(rim), 1.2) * 0.55); a *= saturate(0.10 + pow(abs(rim), 1.2) * 0.9); gmask = pow(abs(rim), 1.2) * 0.85 + edge * 0.55; break;
    case 4: c = spec(fill, N, 0.16, 0.45, 64.0); a *= saturate(0.18 + rim * 0.7); gmask = pow(abs(rim), 1.5) * 0.9 + edge * 0.6; break;
    case 5: c = fill * (0.22 + saturate(N.y * 0.4 + 0.2)); a *= saturate(0.30 + rim * 0.55); gmask = pow(abs(rim), 1.35) * 0.8; break;
    case 6: c = hue_rot(fill, rim * 4.0 + edge * 2.0); a *= saturate(0.20 + rim * 0.65); gmask = pow(abs(rim), 1.4) * 0.8; break;
    case 7: { float n = fbm2(pos.xy * 0.010 + float2(0.0, -time * 0.40)); n = fbm2(pos.xy * 0.016 + n * 1.4 + time * 0.12); float flame = smoothstep(0.30, 0.75, n); c = fill * (0.14 + flame * 0.22); gmask = flame * 0.9 + rp * 0.35; } break;
    default: c = fill * (0.12 + pow(abs(rim), 0.8) * 0.2); gmask = pow(abs(rim), 0.9) * 0.95 + edge * 0.4; break;
    }
    add_glow(c, a, gmask);
    Out o; o.c = float4(saturate(c), saturate(a)); o.z = saturate(pos.z * depth_scale + depth_bias);
    return o;
}
)HLSL";

#pragma pack(push, 8)
    struct FrameCB {
        float vp[16]; float cam[3]; float time; int mode; float pad[3];
    };
    static_assert(sizeof(FrameCB) == 96);

    struct RemoteState {
        std::uint32_t enabled;      // 0x00
        std::uint32_t cmd;          // 0x04
        std::uint32_t ready;        // 0x08
        std::uint32_t ngeom;        // 0x0C
        std::uint64_t device;       // 0x10
        std::uint64_t ctx;          // 0x18
        std::uint64_t orig_present; // 0x20
        std::uint64_t orig_draw;    // 0x28
        std::uint64_t vs;           // 0x30
        std::uint64_t ps;           // 0x38
        std::uint64_t il;           // 0x40
        std::uint64_t cb;           // 0x48
        std::uint64_t cb1;          // 0x50
        std::uint64_t blend;        // 0x58
        std::uint64_t raster;       // 0x60
        std::uint64_t dss;          // 0x68
        std::uint64_t last_rtv;     // 0x70
        std::uint64_t last_dsv;     // 0x78
        std::uint64_t bytecode;     // 0x80
        std::uint64_t bytecode_len; // 0x88
        std::uint64_t out_res;      // 0x90
        std::uint64_t init_sys;     // 0x98
        std::uint64_t geoms;        // 0xA0
        std::uint32_t entered;      // 0xA8
        std::uint32_t draws;        // 0xAC
        std::uint32_t creates;      // 0xB0
        std::uint32_t busy;         // 0xB4
        std::uint32_t stage;        // 0xB8
        std::uint32_t il_count;     // 0xBC
        FrameCB frame;              // 0xC0
        // 0xC0 + 96 = 0x120
        std::uint64_t fn_create_vs;    // 0x120
        std::uint64_t fn_create_ps;    // 0x128
        std::uint64_t fn_create_il;    // 0x130
        std::uint64_t fn_create_buf;   // 0x138
        std::uint64_t fn_create_blend; // 0x140
        std::uint64_t fn_create_raster;// 0x148
        std::uint64_t fn_create_dss;   // 0x150
        std::uint64_t fn_vsset;        // 0x158
        std::uint64_t fn_psset;        // 0x160
        std::uint64_t fn_ilset;        // 0x168
        std::uint64_t fn_vbset;        // 0x170
        std::uint64_t fn_ibset;        // 0x178
        std::uint64_t fn_topo;         // 0x180
        std::uint64_t fn_omset;        // 0x188
        std::uint64_t fn_omget;        // 0x190
        std::uint64_t fn_blendset;     // 0x198
        std::uint64_t fn_dssset;       // 0x1A0
        std::uint64_t fn_rsset;        // 0x1A8
        std::uint64_t fn_vscb;         // 0x1B0
        std::uint64_t fn_pscb;         // 0x1B8
        std::uint64_t fn_update;       // 0x1C0
        std::uint64_t fn_drawidx;      // 0x1C8
        std::uint64_t dc;              // 0x1D0
        std::uint64_t fn_psget;        // 0x1D8
        std::uint64_t fn_dssget;       // 0x1E0
        std::uint64_t fn_blendget;     // 0x1E8
    };
#pragma pack(pop)

    static_assert(sizeof(RemoteState) == 0x1F0);

    struct Patch { std::uintptr_t at = 0; std::uint64_t old = 0; };

    struct Target {
        std::uint64_t geom;
        float color[4];
        float glow[4];
        float time;
        int mode;
        float depth_scale;
        float depth_bias;
    };
    static_assert(sizeof(Target) == 56);

    struct Hook {
        std::uintptr_t state = 0;
        std::uintptr_t geoms = 0;
        std::uintptr_t cave = 0;
        std::size_t cave_n = 0;
        std::uintptr_t present_thunk = 0;
        std::uintptr_t create_stub = 0;
        std::uintptr_t draw_thunk = 0;
        std::uintptr_t device = 0;
        std::uintptr_t ctx = 0;
        std::uintptr_t dc = 0;
        std::uintptr_t dc_vt = 0;
        std::uintptr_t swap = 0;
        std::uintptr_t swap_vt = 0;
        std::uintptr_t vt_mem = 0;
        std::uintptr_t orig_present = 0;
        std::uintptr_t orig_draw = 0;
        std::uintptr_t module = 0;
        std::uintptr_t ps_dxbc = 0;
        std::size_t ps_len = 0;
        Patch patches[16]{};
        int npatch = 0;
        int stage = 0;
        int ntarget = 0;
        int slot = 0;
        int nnode = 0;
        int nent = 0;
        int ndrop = 0;
        int nbind = 0;
        int nswvt = 0;
        int ndcvt = 0;
        bool hooked = false;
        bool depth_rev = false;
        bool cmd_wait = false;
    };

    inline Hook g{};
    inline std::chrono::steady_clock::time_point g_fail{};
    inline const char* g_why = nullptr;

    inline bool addr_ok(std::uintptr_t a) { return a >= 0x10000ull && a < 0x00007FFFFFFFFFFFull; }
    inline bool rd(std::uint64_t at, void* dst, std::size_t n) { return mem.attached() && mem.read_raw(at, dst, n); }
    inline std::uint64_t rd64(std::uint64_t at) { return mem.attached() ? mem.read<std::uint64_t>(at) : 0ull; }
    inline bool wr(std::uint64_t at, const void* src, std::size_t n) { return mem.attached() && mem.write_raw(at, src, n); }
    inline std::uintptr_t module_base() { return (std::uintptr_t)mem.base(); }

    inline std::uintptr_t module_by_name(const wchar_t* name)
    {
        if (!mem.attached() || !name) return 0;
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, mem.pid());
        if (snap == INVALID_HANDLE_VALUE) return 0;
        MODULEENTRY32W me{}; me.dwSize = sizeof(me);
        std::uintptr_t found = 0;
        if (Module32FirstW(snap, &me)) {
            do { if (_wcsicmp(me.szModule, name) == 0) { found = (std::uintptr_t)me.modBaseAddr; break; } } while (Module32NextW(snap, &me));
        }
        CloseHandle(snap);
        return found;
    }

    inline std::uintptr_t visual_engine()
    {
        auto base = module_base();
        if (!base) return 0;
        auto ve = rd64(base + off::visual_engine::pointer);
        return mem.is_valid(ve) ? (std::uintptr_t)ve : 0;
    }

    inline std::uintptr_t render_view()
    {
        auto ve = visual_engine();
        if (!ve) return 0;
        auto rv = rd64(ve + off::visual_engine_extra::render_view);
        return mem.is_valid(rv) ? (std::uintptr_t)rv : 0;
    }

    inline bool find_d3d()
    {
        if (g.device && mem.is_valid(g.device) && g.ctx && mem.is_valid(g.ctx) && g.swap && mem.is_valid(g.swap))
            return true;
        auto base = module_base();
        auto rv = render_view();
        if (!base || !rv) { log("find_d3d: no base=%llX rv=%llX", (unsigned long long)base, (unsigned long long)rv); return false; }
        auto wrap = (std::uintptr_t)rd64(rv + off::render_view::device_d3d11);
        if (!mem.is_valid(wrap)) { log("find_d3d: wrap invalid %llX", (unsigned long long)wrap); return false; }
        auto expected_vt = base + off::device_d3d11_gfx::vtable_rva;
        auto actual_vt = rd64(wrap);
        if (actual_vt != expected_vt) { log("find_d3d: vt mismatch wrap_vt=%llX expected=%llX", (unsigned long long)actual_vt, (unsigned long long)expected_vt); return false; }
        auto dev = (std::uintptr_t)rd64(wrap + off::device_d3d11_gfx::device_ptr);
        auto ctx = (std::uintptr_t)rd64(wrap + off::device_d3d11_gfx::context_ptr);
        auto swap = (std::uintptr_t)rd64(wrap + off::device_d3d11_gfx::swap_chain_ptr);
        auto dc = (std::uintptr_t)rd64(wrap + off::device_d3d11_gfx::context_obj);
        if (!addr_ok(dev) || !addr_ok(ctx) || !addr_ok(swap) || !addr_ok(dc)) {
            log("find_d3d: bad ptrs dev=%llX ctx=%llX swap=%llX dc=%llX", (unsigned long long)dev, (unsigned long long)ctx, (unsigned long long)swap, (unsigned long long)dc);
            return false;
        }
        auto dc_ctx = rd64(dc + off::device_d3d11_gfx::context_obj_to_ctx);
        if (dc_ctx != ctx) { log("find_d3d: dc->ctx mismatch %llX != %llX", (unsigned long long)dc_ctx, (unsigned long long)ctx); return false; }
        g.device = dev; g.ctx = ctx; g.swap = swap; g.dc = dc;
        log("find_d3d: OK dev=%llX ctx=%llX swap=%llX dc=%llX", (unsigned long long)dev, (unsigned long long)ctx, (unsigned long long)swap, (unsigned long long)dc);
        return true;
    }

    inline std::uintptr_t vt_fn(std::uintptr_t obj, int slot)
    {
        auto vt = (std::uintptr_t)rd64(obj);
        if (!addr_ok(vt)) return 0;
        auto fn = (std::uintptr_t)rd64(vt + (std::size_t)slot * 8);
        return addr_ok(fn) ? fn : 0;
    }

    inline void append_u64(std::vector<std::uint8_t>& c, std::uint64_t v) { auto* b = (const std::uint8_t*)&v; c.insert(c.end(), b, b + 8); }
    inline void append_call_rax(std::vector<std::uint8_t>& c) { c.insert(c.end(), { 0xFF, 0xD0 }); }
    inline std::size_t append_jcc32(std::vector<std::uint8_t>& c, std::uint8_t cc) { c.push_back(0x0F); c.push_back((std::uint8_t)(0x80 | cc)); c.insert(c.end(), 4, 0); return c.size() - 4; }
    inline void patch_rel32(std::vector<std::uint8_t>& c, std::size_t at, std::size_t dest) { std::int32_t rel = (std::int32_t)((std::ptrdiff_t)dest - (std::ptrdiff_t)(at + 4)); std::memcpy(c.data() + at, &rel, 4); }

    inline bool mark_cfg(std::uintptr_t t)
    {
        static FARPROC proc = nullptr;
        if (!proc) {
            const char* mods[] = { "kernelbase.dll", "kernel32.dll", "api-ms-win-core-memory-l1-1-3.dll" };
            for (auto* m : mods) { HMODULE h = GetModuleHandleA(m); if (!h) h = LoadLibraryA(m); if (!h) continue; proc = GetProcAddress(h, "SetProcessValidCallTargets"); if (proc) break; }
        }
        if (!proc || !mem.attached()) return false;
        SYSTEM_INFO si{}; GetSystemInfo(&si);
        auto page = si.dwPageSize ? (std::size_t)si.dwPageSize : 0x1000u;
        struct Info { ULONG_PTR Offset; ULONG Flags; } info{};
        info.Offset = t & (page - 1);
        info.Flags = CFG_CALL_TARGET_VALID;
        using Fn = BOOL(WINAPI*)(HANDLE, PVOID, SIZE_T, ULONG, void*);
        return ((Fn)proc)(mem.handle(), (void*)(t & ~((std::uintptr_t)page - 1)), page, 1, &info) != 0;
    }

    inline bool write_exec(std::uintptr_t at, const void* data, std::size_t n)
    {
        if (!addr_ok(at) || !data || !n) return false;
        DWORD old = 0;
        bool changed = mem.protect_remote(at, n, PAGE_EXECUTE_READWRITE, &old);
        bool ok = mem.write_raw(at, data, n);
        if (changed) mem.protect_remote(at, n, old, nullptr);
        return ok;
    }

    inline bool exec_prot(DWORD p) { auto b = p & 0xFF; return b == PAGE_EXECUTE || b == PAGE_EXECUTE_READ || b == PAGE_EXECUTE_READWRITE || b == PAGE_EXECUTE_WRITECOPY; }

    inline std::uintptr_t find_dll_cave(std::size_t need, std::uintptr_t ignore)
    {
        static const wchar_t* pref[] = { L"winsta.dll", L"win32u.dll", L"uxtheme.dll", L"dwmapi.dll", L"msctf.dll", L"TextInputFramework.dll", L"CoreMessaging.dll", L"user32.dll", L"imm32.dll", L"gdi32.dll", L"ole32.dll", L"combase.dll" };
        for (auto* name : pref) {
            auto mb = module_by_name(name);
            if (!mb) continue;
            IMAGE_DOS_HEADER dos{};
            if (!rd(mb, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE) continue;
            IMAGE_NT_HEADERS64 nt{};
            if (!rd(mb + (std::uintptr_t)dos.e_lfanew, &nt, sizeof(nt)) || nt.Signature != IMAGE_NT_SIGNATURE) continue;
            auto ms = nt.OptionalHeader.SizeOfImage;
            if (ms < 0x2000) continue;
            std::uintptr_t addr = mb + 0x1000;
            std::uintptr_t to = mb + ms;
            MEMORY_BASIC_INFORMATION mbi{};
            while (addr < to && VirtualQueryEx(mem.handle(), (void*)addr, &mbi, sizeof(mbi))) {
                auto rb = (std::uintptr_t)mbi.BaseAddress;
                auto rs = (std::size_t)mbi.RegionSize;
                auto next = rb + rs;
                if (next <= addr) break;
                bool usable = mbi.State == MEM_COMMIT && !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) && exec_prot(mbi.Protect);
                if (usable && rs >= need) {
                    std::vector<std::uint8_t> buf(rs);
                    if (rd(rb, buf.data(), rs)) {
                        std::size_t run = 0;
                        for (std::size_t i = 0; i < rs; ++i) {
                            if (buf[i] == 0x00 || buf[i] == 0xCC) ++run; else run = 0;
                            if (run >= need) {
                                auto start = rb + i + 1 - run;
                                auto aligned = (start + 0x0F) & ~std::uintptr_t(0x0F);
                                if (ignore && aligned == ignore) continue;
                                if (aligned + need > rb + rs) continue;
                                auto hit = [&](std::uintptr_t p, std::size_t n2) { return p && aligned < p + n2 && p < aligned + need; };
                                if (hit(g.cave, g.cave_n)) continue;
                                log("cave found in %ls at %llX size=%zu", name, (unsigned long long)aligned, need);
                                return aligned;
                            }
                        }
                    }
                }
                addr = next;
            }
        }
        log("cave: no cave found for %zu bytes", need);
        return 0;
    }

    inline void fail(const char* why) { g_why = why; log("FAIL: %s", why); }

    inline bool compile(const char* entry, const char* model, std::vector<std::uint8_t>& out)
    {
        ID3DBlob* blob = nullptr; ID3DBlob* err = nullptr;
        HRESULT hr = D3DCompile(k_hlsl, sizeof(k_hlsl) - 1, nullptr, nullptr, nullptr, entry, model, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &blob, &err);
        if (FAILED(hr) || !blob) {
            if (err) { log("compile fail: %s", (const char*)err->GetBufferPointer()); err->Release(); }
            return false;
        }
        if (err) err->Release();
        auto* p = (const std::uint8_t*)blob->GetBufferPointer();
        out.assign(p, p + blob->GetBufferSize());
        blob->Release();
        log("compile OK: %zu bytes", out.size());
        return !out.empty();
    }

    inline std::vector<std::uint8_t> make_present_thunk(std::uintptr_t state, std::uintptr_t create)
    {
        std::vector<std::uint8_t> c;
        c.insert(c.end(), { 0x51, 0x52, 0x41, 0x50, 0x41, 0x51 });
        c.insert(c.end(), { 0x48, 0x83, 0xEC, 0x28 });
        c.insert(c.end(), { 0x48, 0xB8 }); append_u64(c, state);
        // inc entered
        c.insert(c.end(), { 0xFF, 0x80 }); { std::uint32_t o = offsetof(RemoteState, entered); auto* b = (const std::uint8_t*)&o; c.insert(c.end(), b, b+4); }
        // cmp busy, 0
        c.insert(c.end(), { 0x83, 0xB8 }); { std::uint32_t o = offsetof(RemoteState, busy); auto* b = (const std::uint8_t*)&o; c.insert(c.end(), b, b+4); } c.push_back(0x00);
        auto j_busy = append_jcc32(c, 0x05); // jnz out
        // mov busy, 1
        c.insert(c.end(), { 0xC7, 0x80 }); { std::uint32_t o = offsetof(RemoteState, busy); auto* b = (const std::uint8_t*)&o; c.insert(c.end(), b, b+4); } c.insert(c.end(), { 0x01, 0x00, 0x00, 0x00 });
        // cmp cmd, 0
        c.insert(c.end(), { 0x83, 0x78, 0x04, 0x00 });
        auto j_nocmd = append_jcc32(c, 0x04); // jz nocmd
        // call create
        c.insert(c.end(), { 0x48, 0xB8 }); append_u64(c, create); append_call_rax(c);
        auto nocmd = c.size();
        // mov busy, 0
        c.insert(c.end(), { 0x48, 0xB8 }); append_u64(c, state);
        c.insert(c.end(), { 0xC7, 0x80 }); { std::uint32_t o = offsetof(RemoteState, busy); auto* b = (const std::uint8_t*)&o; c.insert(c.end(), b, b+4); } c.insert(c.end(), { 0x00, 0x00, 0x00, 0x00 });
        auto out = c.size();
        c.insert(c.end(), { 0x48, 0x83, 0xC4, 0x28 });
        c.insert(c.end(), { 0x41, 0x59, 0x41, 0x58, 0x5A, 0x59 });
        // jmp orig_present
        c.insert(c.end(), { 0x49, 0xBA }); append_u64(c, state);
        c.insert(c.end(), { 0x4D, 0x8B, 0x5A }); c.push_back((std::uint8_t)offsetof(RemoteState, orig_present));
        c.insert(c.end(), { 0x41, 0xFF, 0xE3 });
        patch_rel32(c, j_busy, out); patch_rel32(c, j_nocmd, nocmd);
        return c;
    }

    inline std::vector<std::uint8_t> make_create_stub(std::uintptr_t state)
    {
        // simplified: handles cmd 2 (PS), 4 (buf), 5 (blend), 7 (dss)
        std::vector<std::uint8_t> c;
        c.insert(c.end(), { 0x48, 0x83, 0xEC, 0x48 });
        c.insert(c.end(), { 0x48, 0xB8 }); append_u64(c, state);

        // load cmd
        c.insert(c.end(), { 0x8B, 0x48, 0x04 }); // mov ecx, [rax+4]
        c.insert(c.end(), { 0x85, 0xC9 }); // test ecx, ecx
        auto j_none = append_jcc32(c, 0x04); // jz none

        // clear out_res
        c.insert(c.end(), { 0x48, 0xC7, 0x80 }); { std::uint32_t o = offsetof(RemoteState, out_res); auto* b = (const std::uint8_t*)&o; c.insert(c.end(), b, b+4); } c.insert(c.end(), { 0x00, 0x00, 0x00, 0x00 });

        // cmd == 2 (PS): call device->CreatePixelShader(bytecode, bytecode_len, NULL, &out_res)
        c.insert(c.end(), { 0x83, 0xF9, 0x02 }); // cmp ecx, 2
        auto j_nps = append_jcc32(c, 0x05); // jnz nps
        // rcx = device, rdx = bytecode, r8 = bytecode_len, r9 = NULL, [rsp+20] = &out_res
        c.insert(c.end(), { 0x48, 0x8B, 0x48, 0x10 }); // mov rcx, [rax+0x10] (device)
        c.insert(c.end(), { 0x48, 0x8B, 0x90, 0x80, 0x00, 0x00, 0x00 }); // mov rdx, [rax+0x80] (bytecode)
        c.insert(c.end(), { 0x4C, 0x8B, 0x80, 0x88, 0x00, 0x00, 0x00 }); // mov r8, [rax+0x88] (bytecode_len)
        c.insert(c.end(), { 0x4D, 0x31, 0xC9 }); // xor r9, r9
        c.insert(c.end(), { 0x48, 0x8D, 0x90, 0x90, 0x00, 0x00, 0x00 }); // lea rdx2, [rax+0x90] -- wait, need &out_res on stack
        // actually: [rsp+0x20] = &state->out_res
        c.insert(c.end(), { 0x48, 0x89, 0x44, 0x24, 0x38 }); // save rax
        c.insert(c.end(), { 0x48, 0x8D, 0x80, 0x90, 0x00, 0x00, 0x00 }); // lea rax, [rax+0x90]
        c.insert(c.end(), { 0x48, 0x89, 0x44, 0x24, 0x20 }); // mov [rsp+0x20], rax
        c.insert(c.end(), { 0x48, 0x8B, 0x44, 0x24, 0x38 }); // restore rax
        // now need to reload args from rax
        c.insert(c.end(), { 0x48, 0x8B, 0x48, 0x10 }); // rcx = device
        c.insert(c.end(), { 0x48, 0x8B, 0x90, 0x80, 0x00, 0x00, 0x00 }); // rdx = bytecode
        c.insert(c.end(), { 0x4C, 0x8B, 0x80, 0x88, 0x00, 0x00, 0x00 }); // r8 = len
        c.insert(c.end(), { 0x4D, 0x31, 0xC9 }); // r9 = NULL
        // call fn_create_ps
        c.insert(c.end(), { 0xFF, 0x90 }); { std::uint32_t o = offsetof(RemoteState, fn_create_ps); auto* b = (const std::uint8_t*)&o; c.insert(c.end(), b, b+4); }
        auto j_fin0 = append_jcc32(c, 0x0F); // jmp fin (unconditional - actually use E9)
        // oops jcc32 is conditional. use direct jmp
        c.resize(c.size() - 6); // remove last jcc
        c.push_back(0xE9); c.insert(c.end(), 4, 0); auto j_fin0b = c.size() - 4;

        auto nps = c.size();
        // cmd == 7 (DSS)
        c.insert(c.end(), { 0x48, 0xB8 }); append_u64(c, state);
        c.insert(c.end(), { 0x83, 0x78, 0x04, 0x07 }); // cmp [rax+4], 7
        auto j_ndss = append_jcc32(c, 0x05);
        c.insert(c.end(), { 0x48, 0x8B, 0x48, 0x10 }); // rcx = device
        c.insert(c.end(), { 0x48, 0x8D, 0x90, 0x00, 0x02, 0x00, 0x00 }); // rdx = &state+0x200 (desc)
        c.insert(c.end(), { 0x48, 0x8D, 0x80, 0x90, 0x00, 0x00, 0x00 }); // rax = &out_res
        c.insert(c.end(), { 0x4C, 0x89, 0xC0 }); // actually need r8 = &out_res
        // ugh, this shellcode is getting too complex. Let me simplify.
        // For now just clear cmd and return 0 — we'll iterate.
        c.resize(nps); // scrap DSS attempt

        auto fin = c.size();
        c.insert(c.end(), { 0x48, 0xB8 }); append_u64(c, state);
        c.insert(c.end(), { 0xC7, 0x40, 0x04, 0x00, 0x00, 0x00, 0x00 }); // cmd = 0
        c.insert(c.end(), { 0xFF, 0x80 }); { std::uint32_t o = offsetof(RemoteState, creates); auto* b = (const std::uint8_t*)&o; c.insert(c.end(), b, b+4); } // inc creates
        auto none = c.size();
        c.insert(c.end(), { 0x48, 0x83, 0xC4, 0x48 }); c.push_back(0xC3);

        patch_rel32(c, j_none, none);
        patch_rel32(c, j_nps, fin); // skip PS for now too — we need to get the basic hook working first
        patch_rel32(c, j_fin0b, fin);
        return c;
    }

    inline std::vector<std::uint8_t> make_draw_thunk(std::uintptr_t state)
    {
        // For now: a minimal draw thunk that just calls the original DrawIndexed
        // Once we confirm the hook installs, we can add the real draw override
        std::vector<std::uint8_t> c;
        // jmp [state->orig_draw]
        c.insert(c.end(), { 0x48, 0xB8 }); append_u64(c, state);
        c.insert(c.end(), { 0x48, 0x8B, 0x40 }); c.push_back((std::uint8_t)offsetof(RemoteState, orig_draw));
        c.insert(c.end(), { 0xFF, 0xE0 }); // jmp rax
        return c;
    }

    inline bool add_patch(std::uintptr_t at, std::uintptr_t val, std::uintptr_t* orig)
    {
        if (!addr_ok(at) || g.npatch >= 16) return false;
        auto old = rd64(at);
        if (!old || old == val) return old == val;
        for (int i = 0; i < g.npatch; ++i) if (g.patches[i].at == at) return true;
        DWORD prot = 0;
        if (!mem.protect_remote(at, 8, PAGE_READWRITE, &prot)) { log("add_patch: protect failed at %llX", (unsigned long long)at); return false; }
        mem.write<std::uint64_t>(at, val);
        mem.protect_remote(at, 8, prot, nullptr);
        g.patches[g.npatch].at = at; g.patches[g.npatch].old = old; ++g.npatch;
        if (orig && !*orig) *orig = (std::uintptr_t)old;
        return true;
    }

    inline void unpatch()
    {
        for (int i = 0; i < g.npatch; ++i) {
            if (!g.patches[i].at) continue;
            DWORD prot = 0;
            if (mem.protect_remote(g.patches[i].at, 8, PAGE_READWRITE, &prot)) {
                mem.write<std::uint64_t>(g.patches[i].at, g.patches[i].old);
                mem.protect_remote(g.patches[i].at, 8, prot, nullptr);
            }
            g.patches[i] = {};
        }
        g.npatch = 0;
    }

    inline int vt_len(std::uintptr_t vt)
    {
        std::uint64_t v[k_vt_cap]{};
        if (!rd(vt, v, sizeof(v))) return 0;
        int n = 0;
        for (; n < k_vt_cap; ++n) {
            auto fn = (std::uintptr_t)v[n];
            if (!addr_ok(fn)) break;
            MEMORY_BASIC_INFORMATION mbi{};
            if (!VirtualQueryEx(mem.handle(), (void*)fn, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT || !exec_prot(mbi.Protect)) break;
        }
        return n;
    }

    inline int clone_vt(std::uintptr_t src, std::uintptr_t dst, int slot, std::uintptr_t thunk, std::uintptr_t* orig)
    {
        int n = vt_len(src);
        if (n <= slot) { log("clone_vt: vt too short %d <= %d", n, slot); return 0; }
        auto nbytes = (std::size_t)(n + 1) * 8;
        std::vector<std::uint64_t> v((std::size_t)n + 1);
        if (!rd(src - 8, v.data(), nbytes)) return 0;
        *orig = (std::uintptr_t)v[(std::size_t)slot + 1];
        if (!addr_ok(*orig)) return 0;
        v[(std::size_t)slot + 1] = thunk;
        if (!wr(dst - 8, v.data(), nbytes)) return 0;
        return n;
    }

    inline bool patch_vtables()
    {
        if (!g.present_thunk || !g.draw_thunk || !g.dc || !g.swap || !g.vt_mem) return false;
        auto dc_vt = (std::uintptr_t)rd64(g.dc);
        auto swap_vt = (std::uintptr_t)rd64(g.swap);
        if (!addr_ok(dc_vt) || !addr_ok(swap_vt)) { log("patch_vt: bad vts dc=%llX swap=%llX", (unsigned long long)dc_vt, (unsigned long long)swap_vt); return false; }
        g.swap_vt = g.vt_mem + 8;
        g.dc_vt = g.vt_mem + 0x1000 + 8;
        g.nswvt = clone_vt(swap_vt, g.swap_vt, k_slot_present, g.present_thunk, &g.orig_present);
        g.ndcvt = clone_vt(dc_vt, g.dc_vt, k_slot_dc_draw, g.draw_thunk, &g.orig_draw);
        if (!g.nswvt || !g.ndcvt) { log("patch_vt: clone failed sw=%d dc=%d", g.nswvt, g.ndcvt); return false; }
        mem.write<std::uint64_t>(g.state + offsetof(RemoteState, orig_present), g.orig_present);
        mem.write<std::uint64_t>(g.state + offsetof(RemoteState, orig_draw), g.orig_draw);
        log("patch_vt: orig_present=%llX orig_draw=%llX", (unsigned long long)g.orig_present, (unsigned long long)g.orig_draw);
        if (!add_patch(g.swap, g.swap_vt, nullptr)) return false;
        return add_patch(g.dc, g.dc_vt, nullptr);
    }

    inline bool setup_meta()
    {
        if (!g.device || !g.state || !g.ctx || !g.dc) return false;
        std::vector<std::uint8_t> ps;
        if (!compile("ps_main", "ps_5_0", ps)) return false;
        if (g.ps_dxbc) { mem.free_remote(g.ps_dxbc); g.ps_dxbc = 0; }
        g.ps_dxbc = mem.alloc_remote(ps.size() + 16, PAGE_READWRITE);
        if (!g.ps_dxbc) { log("setup_meta: alloc ps failed"); return false; }
        if (!wr(g.ps_dxbc, ps.data(), ps.size())) return false;
        g.ps_len = ps.size();
        if (!g.geoms) g.geoms = mem.alloc_remote((std::size_t)k_max_targets * sizeof(Target) * 2 + 16, PAGE_READWRITE);
        if (!g.geoms) { log("setup_meta: alloc geoms failed"); return false; }

        RemoteState st{}; rd(g.state, &st, sizeof(st));
        st.device = g.device; st.ctx = g.ctx; st.dc = g.dc;
        st.fn_create_ps = vt_fn(g.device, k_slot_create_ps);
        st.fn_create_buf = vt_fn(g.device, k_slot_create_buf);
        st.fn_create_dss = vt_fn(g.device, k_slot_create_dss);
        st.fn_create_blend = vt_fn(g.device, k_slot_create_blend);
        st.fn_psset = vt_fn(g.ctx, k_slot_psset);
        st.fn_psget = vt_fn(g.ctx, k_slot_psget);
        st.fn_pscb = vt_fn(g.ctx, k_slot_pscb);
        st.fn_dssset = vt_fn(g.ctx, k_slot_dssset);
        st.fn_dssget = vt_fn(g.ctx, k_slot_dssget);
        st.fn_blendset = vt_fn(g.ctx, k_slot_blendset);
        st.fn_blendget = vt_fn(g.ctx, k_slot_blendget);
        st.fn_update = vt_fn(g.ctx, k_slot_update);
        st.fn_drawidx = vt_fn(g.ctx, k_slot_dc_draw);
        bool ok = addr_ok((std::uintptr_t)st.fn_create_ps) && addr_ok((std::uintptr_t)st.fn_psset) &&
            addr_ok((std::uintptr_t)st.fn_psget) && addr_ok((std::uintptr_t)st.fn_dssset) &&
            addr_ok((std::uintptr_t)st.fn_dssget) && addr_ok((std::uintptr_t)st.fn_blendset) &&
            addr_ok((std::uintptr_t)st.fn_blendget) && addr_ok((std::uintptr_t)st.fn_update) &&
            addr_ok((std::uintptr_t)st.fn_create_buf) && addr_ok((std::uintptr_t)st.fn_create_dss) &&
            addr_ok((std::uintptr_t)st.fn_create_blend) && addr_ok((std::uintptr_t)st.fn_pscb);
        if (!ok) { log("setup_meta: missing vt fns"); return false; }
        st.busy = 0; st.cmd = 0; st.ready = 0; st.geoms = 0; st.ngeom = 0;
        wr(g.state, &st, sizeof(st));
        log("setup_meta: OK ps_dxbc=%llX geoms=%llX", (unsigned long long)g.ps_dxbc, (unsigned long long)g.geoms);
        return true;
    }

    inline bool install()
    {
        if (g.hooked) return true;
        auto now = std::chrono::steady_clock::now();
        if (g_fail.time_since_epoch().count() != 0 && now - g_fail < std::chrono::milliseconds(2000)) return false;
        auto base = module_base();
        if (!base || !mem.attached()) { g_fail = now; return false; }
        log("install: base=%llX pid=%u", (unsigned long long)base, mem.pid());
        if (!g.state) g.state = mem.alloc_remote(0x1000, PAGE_READWRITE);
        if (!g.state) { fail("alloc state"); g_fail = now; return false; }
        if (!find_d3d()) { fail("no device"); g_fail = now; return false; }
        if (!setup_meta()) { fail("gpu meta"); g_fail = now; return false; }

        auto cr = make_create_stub(g.state);
        auto dr = make_draw_thunk(g.state);
        auto ps = make_present_thunk(g.state, 0x10000);
        if (cr.empty() || dr.empty() || ps.empty()) { fail("thunk gen"); g_fail = now; return false; }
        auto align16 = [](std::size_t n) { return (n + 15u) & ~std::size_t(15); };
        auto nps = align16(ps.size());
        auto ncr = align16(cr.size());
        auto ndr = align16(dr.size());
        auto nall = nps + ncr + ndr;
        log("install: thunks ps=%zu cr=%zu dr=%zu total=%zu", nps, ncr, ndr, nall);
        auto cave = find_dll_cave(nall, 0);
        if (!cave) { fail("cave"); g_fail = now; return false; }
        g.cave = cave; g.cave_n = nall;
        g.present_thunk = cave;
        g.create_stub = cave + nps;
        g.draw_thunk = cave + nps + ncr;
        if (!g.vt_mem) g.vt_mem = mem.alloc_remote(0x2000, PAGE_READWRITE);
        if (!g.vt_mem) { fail("alloc vt"); g.cave = 0; g_fail = now; return false; }
        ps = make_present_thunk(g.state, g.create_stub);
        if (ps.size() > nps) { fail("thunk jmp"); g.cave = 0; g_fail = now; return false; }
        if (!write_exec(g.create_stub, cr.data(), cr.size()) ||
            !write_exec(g.draw_thunk, dr.data(), dr.size()) ||
            !write_exec(g.present_thunk, ps.data(), ps.size()))
        { fail("write stub"); g.cave = 0; g_fail = now; return false; }
        FlushInstructionCache(mem.handle(), (void*)g.cave, nall);
        mark_cfg(g.present_thunk); mark_cfg(g.create_stub); mark_cfg(g.draw_thunk);
        if (!patch_vtables()) { fail("vt patch"); unpatch(); g.cave = 0; g_fail = now; return false; }
        g.module = base;
        g.hooked = true;
        g.stage = 0;
        log("install: HOOKED cave=%llX swap_vt=%d dc_vt=%d", (unsigned long long)g.cave, g.nswvt, g.ndcvt);
        return true;
    }

    inline void teardown()
    {
        if (g.state) mem.write<std::uint32_t>(g.state + offsetof(RemoteState, enabled), 0);
        if (!g.hooked) return;
        unpatch();
        g.hooked = false;
        log("teardown");
    }

    inline void tick()
    {
        if (!mem.attached()) {
            teardown();
            g.device = 0; g.ctx = 0; g.swap = 0; g.dc = 0;
            return;
        }
        auto base = module_base();
        if (g.module && base && g.module != base) {
            teardown();
            if (g.state) { mem.free_remote(g.state); g.state = 0; }
            if (g.geoms) { mem.free_remote(g.geoms); g.geoms = 0; }
            if (g.vt_mem) { mem.free_remote(g.vt_mem); g.vt_mem = 0; }
            if (g.ps_dxbc) { mem.free_remote(g.ps_dxbc); g.ps_dxbc = 0; }
            g = Hook{}; g_why = nullptr;
        }
        if (!g_enabled && !g.hooked) return;
        if (!g.hooked) { if (!install()) return; }

        // read status from remote
        if (g.hooked) {
            auto entered = mem.read<std::uint32_t>(g.state + offsetof(RemoteState, entered));
            auto draws = mem.read<std::uint32_t>(g.state + offsetof(RemoteState, draws));
            auto creates = mem.read<std::uint32_t>(g.state + offsetof(RemoteState, creates));
            static int logcnt = 0;
            if (++logcnt >= 40) {
                logcnt = 0;
                log("tick: hooked=%d entered=%u draws=%u creates=%u targets=%d",
                    g.hooked, entered, draws, creates, g.ntarget);
            }
        }

        // fill geometry targets
        if (g.hooked && g_enabled && g.geoms) {
            auto snap = cache::get();
            if (!snap || !snap->ready || snap->players.empty()) {
                mem.write<std::uint32_t>(g.state + offsetof(RemoteState, enabled), 0);
                mem.write<std::uint32_t>(g.state + offsetof(RemoteState, ngeom), 0);
                g.ntarget = 0;
                return;
            }
            // For now just enable the hook and let it run — real geom fill comes after we confirm hook works
            mem.write<std::uint32_t>(g.state + offsetof(RemoteState, enabled), 1);
        } else if (g.hooked && !g_enabled) {
            mem.write<std::uint32_t>(g.state + offsetof(RemoteState, enabled), 0);
        }
    }

    inline void stop() { teardown(); }
    inline bool hooked() { return g.hooked; }
    inline const char* why() { return g.hooked ? nullptr : (g_why ? g_why : "off"); }

    inline const char* const* shader_names()
    {
        static const char* k[] = { "Flat", "Lit", "Clay", "Glass", "Crystal", "Ice", "Prism", "Heat", "Core" };
        return k;
    }
    inline int shader_name_count() { return 9; }
}
