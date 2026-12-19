#include "mesh_chams.h"
#include "mesh_math.h"
#include "mesh_cache.h"
#include "mesh_dx_shader.h"
#include "../cache.h"
#include "../../core/memory.h"
#include "../../sdk/rbx.h"
#include "../../sdk/offsets.h"
#include "../../sdk/w2s.h"
#include "../../overlay/overlay.h"
#include "../../menu/imgui/imgui.h"

#include <string>
#include <vector>
#include <unordered_set>
#include <unordered_map>
#include <cctype>
#include <cmath>
#include <windows.h>

extern process_memory mem;

namespace mesh_chams {
namespace {

bool valid(std::uint64_t a) { return a > 0x10000 && a < 0x7FFFFFFFFFFF; }

bool g_dx_inited = false;
float g_start_time = 0.f;

// helpers wrapping rbx:: for uint64_t
std::vector<std::uint64_t> get_children_raw(std::uint64_t addr) {
    auto kids = rbx::get_children(rbx::instance{addr});
    std::vector<std::uint64_t> out;
    out.reserve(kids.size());
    for (auto& k : kids) out.push_back(k.address);
    return out;
}
std::string get_class(std::uint64_t addr) { return rbx::get_class_name(rbx::instance{addr}); }
std::string get_name_str(std::uint64_t addr) { return rbx::get_name(rbx::instance{addr}); }

std::uint64_t datamodel() {
    std::uint64_t fake = mem.read<std::uint64_t>(mem.base() + off::fake_datamodel::pointer);
    if (!valid(fake)) return 0;
    return mem.read<std::uint64_t>(fake + off::fake_datamodel::real_datamodel);
}

struct PartEntry {
    std::uint64_t part;
    std::string   mesh_id;
};

bool name_has(const std::string& s, const char* needle) {
    if (s.empty() || !needle) return false;
    std::string a = s, b = needle;
    for (char& c : a) c = (char)std::tolower((unsigned char)c);
    for (char& c : b) c = (char)std::tolower((unsigned char)c);
    return a.find(b) != std::string::npos;
}

bool is_base_part_class(const std::string& cls) {
    return cls == "Part" || cls == "MeshPart" || cls == "UnionOperation" ||
           cls == "NegateOperation" || cls == "IntersectOperation" ||
           cls == "TrussPart" || cls == "WedgePart" || cls == "CornerWedgePart" ||
           cls == "Seat" || cls == "VehicleSeat" || cls == "SpawnLocation";
}

bool is_skip_name(const std::string& n) {
    return n == "HumanoidRootPart" || n == "CollisionCapsule" ||
           name_has(n, "collision") || name_has(n, "hitbox") || name_has(n, "capsule");
}

std::string read_mesh_part_id(std::uint64_t part) {
    std::string s = mem.read_string(part + off::mesh_part::mesh_id);
    if (!s.empty() && s != "Unknown") return s;
    std::uint64_t ptr = mem.read<std::uint64_t>(part + off::mesh_part::mesh_id);
    if (!valid(ptr)) return {};
    s = mem.read_string(ptr);
    return (s == "Unknown") ? std::string{} : s;
}

std::string read_special_mesh_id(std::uint64_t sm) {
    std::string s = mem.read_string(sm + off::special_mesh::mesh_id);
    if (!s.empty() && s != "Unknown") return s;
    std::uint64_t ptr = mem.read<std::uint64_t>(sm + off::special_mesh::mesh_id);
    if (!valid(ptr)) return {};
    s = mem.read_string(ptr);
    return (s == "Unknown") ? std::string{} : s;
}

struct FrameData {
    float r[9];
    float px, py, pz;
};
static_assert(sizeof(FrameData) == 48, "");

bool get_frame(std::uint64_t part, mesh::vec3& pos, mesh::mat4& rot, mesh::vec3& sz) {
    std::uint64_t prim = mem.read<std::uint64_t>(part + off::basepart::primitive);
    if (!valid(prim)) return false;

    FrameData fd{};
    if (!mem.read_raw(prim + off::primitive::rotation, &fd, sizeof(fd))) return false;

    pos = { fd.px, fd.py, fd.pz };
    rot = mesh::mat4(
        fd.r[0], fd.r[1], fd.r[2], 0.f,
        fd.r[3], fd.r[4], fd.r[5], 0.f,
        fd.r[6], fd.r[7], fd.r[8], 0.f,
        0.f, 0.f, 0.f, 1.f
    );

    struct { float x, y, z; } raw_sz{};
    mem.read_raw(prim + off::primitive::size, &raw_sz, sizeof(raw_sz));
    sz = { raw_sz.x, raw_sz.y, raw_sz.z };
    return true;
}

mesh::mat4 make_world(const mesh::vec3& pos, const mesh::mat4& rot, const mesh::vec3& sz) {
    mesh::mat4 w{};
    w.m[0][0] = rot.m[0][0] * sz.x; w.m[0][1] = rot.m[0][1] * sz.y; w.m[0][2] = rot.m[0][2] * sz.z; w.m[0][3] = pos.x;
    w.m[1][0] = rot.m[1][0] * sz.x; w.m[1][1] = rot.m[1][1] * sz.y; w.m[1][2] = rot.m[1][2] * sz.z; w.m[1][3] = pos.y;
    w.m[2][0] = rot.m[2][0] * sz.x; w.m[2][1] = rot.m[2][1] * sz.y; w.m[2][2] = rot.m[2][2] * sz.z; w.m[2][3] = pos.z;
    w.m[3][0] = 0.f; w.m[3][1] = 0.f; w.m[3][2] = 0.f; w.m[3][3] = 1.f;
    return w;
}

void collect_parts(std::uint64_t node, int depth, std::unordered_set<std::uint64_t>& seen,
                   std::vector<PartEntry>& out) {
    if (depth > 10 || !valid(node) || seen.count(node)) return;
    seen.insert(node);

    std::string cls = get_class(node);
    if (cls.empty()) return;

    // skip non-visual classes
    if (cls == "Humanoid" || cls == "Script" || cls == "LocalScript" || cls == "ModuleScript" ||
        cls == "Sound" || cls == "Animation" || cls == "Animator" || cls == "Motor6D" ||
        cls == "Weld" || cls == "WeldConstraint" || cls == "BodyColors" ||
        cls == "Shirt" || cls == "Pants" || cls == "Highlight" || cls == "BillboardGui" ||
        cls == "Tool" || cls == "BindableEvent" || cls == "RemoteEvent" ||
        cls == "Attachment" || cls == "SurfaceAppearance" || cls == "WrapTarget")
        return;

    if (is_base_part_class(cls)) {
        std::string nm = get_name_str(node);
        if (is_skip_name(nm)) {
            // still recurse children
        } else {
            PartEntry e{};
            e.part = node;
            if (cls == "MeshPart")
                e.mesh_id = read_mesh_part_id(node);

            // check for SpecialMesh child
            if (e.mesh_id.empty()) {
                auto children = get_children_raw(node);
                for (auto c : children) {
                    std::string cc = get_class(c);
                    if (cc == "SpecialMesh" || cc == "FileMesh") {
                        e.mesh_id = read_special_mesh_id(c);
                        break;
                    }
                }
            }
            out.push_back(std::move(e));
        }
    }

    // recurse
    auto children = get_children_raw(node);
    for (auto c : children)
        collect_parts(c, depth + 1, seen, out);
}

void draw_character_dx(std::uint64_t character) {
    std::unordered_set<std::uint64_t> seen;
    std::vector<PartEntry> parts;
    parts.reserve(32);
    collect_parts(character, 0, seen, parts);

    for (const auto& e : parts) {
        mesh::vec3 pos, sz;
        mesh::mat4 rot;
        if (!get_frame(e.part, pos, rot, sz)) continue;
        if (sz.x < 0.01f && sz.y < 0.01f && sz.z < 0.01f) continue;

        mesh::mat4 world = make_world(pos, rot, sz);

        if (!e.mesh_id.empty())
            dx_shader::queue_mesh(e.mesh_id, world);
        else
            dx_shader::queue_box(world);
    }
}

// imgui fallback: project mesh triangles to screen
void draw_character_imgui(ImDrawList* dl, std::uint64_t character, const float* view, float sw, float sh) {
    std::unordered_set<std::uint64_t> seen;
    std::vector<PartEntry> parts;
    parts.reserve(32);
    collect_parts(character, 0, seen, parts);

    ImU32 col = IM_COL32(100, 30, 220, 180);

    for (const auto& e : parts) {
        mesh::vec3 pos, sz;
        mesh::mat4 rot;
        if (!get_frame(e.part, pos, rot, sz)) continue;
        if (sz.x < 0.01f && sz.y < 0.01f && sz.z < 0.01f) continue;

        mesh::mat4 world = make_world(pos, rot, sz);

        auto m = MeshCache::get().find(e.mesh_id);
        if (m && !m->vertices.empty() && !m->faces.empty()) {
            // project and draw triangles
            auto face_count = (std::min)(m->faces.size(), (std::size_t)2000);
            for (std::size_t i = 0; i < face_count; i++) {
                const auto& f = m->faces[i];
                if (f.indices[0] >= m->vertices.size() || f.indices[1] >= m->vertices.size() || f.indices[2] >= m->vertices.size())
                    continue;

                ImVec2 pts[3];
                bool ok = true;
                for (int v = 0; v < 3; v++) {
                    const float* p = m->vertices[f.indices[v]].pos;
                    mesh::vec3 wp = world.transform_point({ p[0], p[1], p[2] });
                    rbx::vector3 rp = { wp.x, wp.y, wp.z };
                    ImVec2 sp;
                    if (!w2s::world_to_screen(view, rp, (float)sw, (float)sh, sp)) { ok = false; break; }
                    pts[v] = sp;
                }
                if (ok)
                    dl->AddTriangleFilled(pts[0], pts[1], pts[2], col);
            }
        } else {
            // fallback: draw box wireframe projected
            rbx::vector3 rp = { pos.x, pos.y, pos.z };
            ImVec2 sp;
            if (w2s::world_to_screen(view, rp, (float)sw, (float)sh, sp)) {
                float half = 10.f;
                dl->AddRectFilled(ImVec2(sp.x - half, sp.y - half), ImVec2(sp.x + half, sp.y + half), col);
            }
        }
    }
}

} // anon

void init()
{
    g_start_time = (float)GetTickCount64() / 1000.f;
}

void tick()
{
    __try {
        MeshCache::get().refresh();
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

// SEH wrappers — these have no C++ objects so __try is allowed
static void safe_draw_dx(std::uint64_t ch)
{
    __try { draw_character_dx(ch); } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

static void safe_draw_imgui(ImDrawList* dl, std::uint64_t ch, const float* view, float sw, float sh)
{
    __try { draw_character_imgui(dl, ch, view, sw, sh); } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

void render(ImDrawList* dl, int screen_w, int screen_h)
{
    if (!g_enabled) return;

    auto snap = cache::get();
    if (!snap || !snap->ready || !snap->has_view) return;

    // init DX on first render if device available
    if (!g_dx_inited) {
        auto* dev = Overlay::GetDeviceStatic();
        auto* ctx = Overlay::GetContextStatic();
        if (dev && ctx) {
            g_dx_inited = dx_shader::init(dev, ctx);
            if (g_dx_inited)
                dx_shader::resize((unsigned)screen_w, (unsigned)screen_h);
        }
    }

    if (g_dx_inited && g_render_mode == 0) {
        dx_shader::resize((unsigned)screen_w, (unsigned)screen_h);

        // build view matrix for DX
        mesh::mat4 view_mat;
        std::memcpy(&view_mat, snap->view, sizeof(float) * 16);

        // camera position from view matrix inverse (approx: use local player as camera)
        mesh::vec3 cam = { snap->local.position.x, snap->local.position.y + 3.f, snap->local.position.z };

        float t = ((float)GetTickCount64() / 1000.f) - g_start_time;
        dx_shader::begin_frame(view_mat, cam, t);

        for (const auto& p : snap->players) {
            if (p.is_local || !p.has_character) continue;
            safe_draw_dx(p.character);
        }

        // grab current RTV from device context (it's bound during render callback)
        ID3D11RenderTargetView* rtv = nullptr;
        auto* ctx = Overlay::GetContextStatic();
        if (ctx) {
            ctx->OMGetRenderTargets(1, &rtv, nullptr);
            dx_shader::flush(rtv);
            if (rtv) rtv->Release();
        }
    } else {
        // ImGui fallback
        for (const auto& p : snap->players) {
            if (p.is_local || !p.has_character) continue;
            safe_draw_imgui(dl, p.character, snap->view, (float)screen_w, (float)screen_h);
        }
    }
}

void shutdown()
{
    if (g_dx_inited) {
        dx_shader::shutdown();
        g_dx_inited = false;
    }
}

} // namespace mesh_chams
