#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#include "mesh_dx_shader.h"
#include "mesh_cache.h"

#include <d3dcompiler.h>
#pragma comment(lib, "d3dcompiler.lib")

#include <cstring>
#include <cfloat>
#include <cmath>
#include <algorithm>
#include <unordered_map>
#include <vector>

using namespace mesh;

namespace mesh_chams {
namespace dx_shader {
namespace {

constexpr char k_hlsl[] = R"HLSL(
cbuffer Constants : register(b0)
{
    row_major float4x4 view;
    row_major float4x4 world;
    float3 camera;
    float  time;
    float4 base_color;
    int    mode;
    float  fresnel_power;
    float2 _pad;
};

struct VSIn
{
    float3 pos    : POSITION;
    float3 normal : NORMAL;
    float2 uv     : TEXCOORD0;
};

struct PSIn
{
    float4 pos    : SV_POSITION;
    float3 wpos   : TEXCOORD0;
    float3 normal : NORMAL;
    float2 uv     : TEXCOORD1;
};

PSIn vs_main(VSIn i)
{
    PSIn o;
    float4 wp = mul(world, float4(i.pos, 1.0));
    o.pos     = mul(view, wp);
    float dist = length(wp.xyz - camera);
    o.pos.z   = saturate(dist / 5000.0) * o.pos.w;
    o.wpos = wp.xyz;
    o.normal = mul((float3x3)world, i.normal);
    o.uv = i.uv;
    return o;
}

float4 ps_main(PSIn i) : SV_TARGET
{
    float3 V = normalize(camera - i.wpos);
    float3 dn = cross(ddy(i.wpos), ddx(i.wpos));
    float3 face_n = normalize(dn);
    if (dot(face_n, V) < 0.0)
        face_n = -face_n;
    float facing = saturate(dot(face_n, V));

    float3 N    = face_n;
    float  ndv  = facing;
    float  fres = pow(saturate(1.0 - ndv), max(0.1, fresnel_power));
    float3 L    = normalize(float3(0.45, 0.85, 0.30));
    float  ndl  = saturate(dot(N, L));
    float  lambert = ndl * 0.65 + 0.35;
    float3 H    = normalize(L + V);
    float  ndh  = saturate(dot(N, H));

    float4 bc = base_color;
    float4 result = bc;
    int m = mode;

    if (m == 0) // flat
    {
        result.rgb = bc.rgb;
        result.a   = 1.0;
    }
    else if (m == 1) // chrome
    {
        float3 env = pow(saturate(N * 0.5 + 0.5), 1.4);
        float  spec = pow(ndv, 14.0);
        result.rgb = env * bc.rgb + spec.xxx * 0.6 + bc.rgb * fres;
        result.a   = 1.0;
    }
    else if (m == 2) // rainbow
    {
        float3 rainbow = 0.5 + 0.5 * cos(time * 2.0 + i.wpos * 0.35 + float3(0.0, 2.0, 4.0));
        result.rgb = rainbow * lambert;
        result.a   = 1.0;
    }
    else if (m == 3) // pearl
    {
        float3 iri = 0.5 + 0.5 * cos(ndv * 6.2831 + float3(0.0, 2.1, 4.2));
        float spec = pow(ndh, 48.0) * 0.7;
        result.rgb = bc.rgb * lambert + iri * fres * 0.85 + bc.rgb * fres * 0.35 + spec.xxx;
        result.a   = 1.0;
    }
    else if (m == 4) // glossy
    {
        float wrap = saturate(ndl * 0.55 + 0.45);
        float spec = pow(ndh, 128.0) * 1.1;
        float rim  = pow(saturate(1.0 - ndv), 2.5) * 0.4;
        result.rgb = bc.rgb * wrap + spec.xxx + bc.rgb * rim + pow(saturate(N * 0.5 + 0.5), 1.4) * bc.rgb * 0.12;
        result.a   = 1.0;
    }
    else if (m == 5) // holographic
    {
        float3 holo = 0.5 + 0.5 * cos(time * 3.0 + i.wpos.y * 2.0 + ndv * 8.0 + float3(0.0, 2.0, 4.0));
        float spec = pow(ndh, 80.0) * 0.9;
        result.rgb = bc.rgb * lambert * 0.55 + holo * (fres * 0.9 + 0.15) + bc.rgb * fres * 0.25 + spec.xxx;
        result.a   = 1.0;
    }
    else if (m == 6) // fade (animated swirl)
    {
        float t = time * 0.45;
        float3 p = i.wpos * 0.07;
        float n1 = sin(p.x * 1.3 + p.y * 0.9 + t);
        float n2 = sin(p.y * 1.1 - p.z * 1.0 + t * 0.85 + 2.1);
        float n3 = sin(p.z * 1.2 + p.x * 0.8 - t * 0.7 + 4.2);
        float w = sin(n1 * 1.4 + n2) * 0.55;
        float u = saturate(0.5 + 0.5 * (n1 + w));
        float v = saturate(0.5 + 0.5 * (n2 - w * 0.6));
        float s = saturate(0.5 + 0.5 * (n3 + n1 * 0.35));
        float3 cA = float3(0.95, 0.35, 0.70);
        float3 cB = float3(0.45, 0.55, 1.00);
        float3 cC = float3(0.40, 0.95, 0.85);
        float3 cD = float3(1.00, 0.70, 0.35);
        float3 cE = float3(0.70, 0.40, 0.95);
        float3 col = lerp(cA, cB, u);
        col = lerp(col, cC, v * 0.85);
        col = lerp(col, cD, s * 0.70);
        col = lerp(col, cE, (1.0 - u) * v * 0.55);
        col += fres * 0.08;
        result.rgb = saturate(col);
        result.a   = 1.0;
    }
    else if (m == 7) // wireframe
    {
        result.rgb = bc.rgb;
        result.a   = 1.0;
    }
    else if (m == 8) // glass
    {
        float f = saturate(fres * 1.45 + 0.08);
        float3 tint = lerp(bc.rgb * 0.42, float3(0.85, 0.92, 1.0), 0.35);
        result.rgb = lerp(tint, saturate(bc.rgb + 0.35), f) + pow(ndh, 72.0) * 0.45;
        result.a   = saturate(0.22 + f * 0.62) * max(bc.a, 0.35);
    }
    else if (m == 9) // liquid metal
    {
        float3 p = i.wpos * 0.9;
        float t = time;
        float wA = sin(p.x * 3.4 + p.y * 2.1 - t * 2.4);
        float wB = cos(p.y * 3.8 + p.z * 2.6 + t * 1.9);
        float wC = sin(dot(p, float3(2.2, 1.6, 2.8)) + t * 2.8);
        float flow = wA + wB * 0.85 + wC * 0.55;
        float ripple = 0.5 + 0.5 * sin(flow * 3.0 + ndv * 8.0 + t * 1.5);
        float streak = pow(saturate(0.5 + 0.5 * sin(p.y * 14.0 - t * 6.0 + flow * 2.0)), 6.0);
        float3 dark = float3(0.16, 0.18, 0.20);
        float3 mid  = float3(0.48, 0.50, 0.53);
        float3 hi   = float3(0.92, 0.94, 0.97);
        float3 metal = lerp(dark, mid, saturate(0.45 + lambert * 0.4 + flow * 0.08));
        metal = lerp(metal, hi, pow(ndh, 36.0) * 0.95 + pow(saturate(ndv), 8.0) * 0.4);
        metal += streak * hi * 0.55;
        float3 iri = 0.5 + 0.5 * cos(flow * 2.4 + t * 1.2 + ndv * 10.0 + float3(0.0, 2.1, 4.2));
        metal += iri * fres * (0.18 + ripple * 0.28);
        result.rgb = saturate(metal);
        result.a   = 1.0;
    }
    else if (m == 10) // plasma
    {
        float3 p = i.wpos * 0.6;
        float t = time * 1.4;
        float w = sin(p.x * 2.0 + t) + sin(p.y * 2.3 - t * 1.1)
                + sin(p.z * 1.7 + t * 0.9) + sin((p.x + p.y + p.z) * 1.3 + t * 1.3);
        float s = 0.5 + 0.5 * sin(w * 1.5);
        float3 c1 = float3(0.20, 0.05, 0.55);
        float3 c2 = float3(0.95, 0.20, 0.75);
        float3 c3 = float3(0.20, 0.85, 0.95);
        float3 col = lerp(c1, c2, s);
        col = lerp(col, c3, pow(saturate(s * s), 2.0) * 0.7);
        col *= 0.75 + 0.45 * lambert;
        col += bc.rgb * fres * 0.30;
        result.rgb = saturate(col);
        result.a   = 1.0;
    }
    else if (m == 11) // gold
    {
        float spec = pow(ndh, 90.0) * 1.2;
        float flake = pow(saturate(dot(N, normalize(float3(0.3, 0.8, 0.5)))), 24.0);
        float3 gold = lerp(float3(0.45, 0.28, 0.05), float3(1.00, 0.85, 0.35), 0.35 + 0.65 * lambert);
        gold += flake * 0.35;
        result.rgb = saturate(gold + spec.xxx * float3(1.0, 0.9, 0.6) + bc.rgb * fres * 0.25);
        result.a   = 1.0;
    }
    else if (m == 12) // galaxy
    {
        float3 p = i.wpos * 1.5;
        float t = time * 0.35;
        float neb = 0.5 + 0.5 * sin(p.x * 1.8 + t) * cos(p.y * 2.2 - t * 1.3) * sin(p.z * 1.6 + t * 0.7);
        float3 deep = float3(0.03, 0.02, 0.10);
        float3 neb1 = float3(0.35, 0.10, 0.60);
        float3 neb2 = float3(0.10, 0.30, 0.75);
        float3 col = lerp(deep, neb1, neb);
        col = lerp(col, neb2, pow(saturate(1.0 - neb), 2.0) * 0.6);
        float3 g = floor(i.wpos * 24.0);
        float star = step(0.985, frac(sin(dot(g, float3(12.9898, 78.233, 37.719))) * 43758.5453));
        float tw = 0.5 + 0.5 * sin(time * 6.0 + g.x * 3.7 + g.y * 5.1 + g.z * 2.3);
        col += star * tw * float3(0.9, 0.95, 1.0);
        col += bc.rgb * fres * 0.35;
        result.rgb = saturate(col);
        result.a   = 1.0;
    }
    else if (m == 13) // matrix
    {
        float2 mc = float2(i.wpos.x + i.wpos.z, i.wpos.y) * 3.0;
        mc.y += time * 3.5;
        float2 cellid = floor(mc);
        float rnd = frac(sin(dot(cellid, float2(12.9898, 78.233))) * 43758.5453);
        float trail = frac(mc.y + rnd * 7.0);
        float bright = pow(1.0 - trail, 3.0);
        float flicker = 0.8 + 0.2 * sin(time * 20.0 + cellid.x * 9.0);
        float3 col = lerp(float3(0.0, 0.18, 0.04), float3(0.35, 1.0, 0.45), bright) * flicker;
        result.rgb = saturate(col * (0.7 + 0.5 * lambert) + bc.rgb * fres * 0.2);
        result.a   = 1.0;
    }

    return result;
}
)HLSL";

struct CBData {
    float view[16];
    float world[16];
    float camera[3];
    float time;
    float base_color[4];
    int   mode;
    float fresnel_power;
    float _pad[2];
};
static_assert(sizeof(CBData) % 16 == 0, "CBData alignment");

struct GpuMesh {
    ID3D11Buffer* vb = nullptr;
    ID3D11Buffer* ib = nullptr;
    UINT          index_count = 0;
};

struct DrawItem {
    const GpuMesh* mesh = nullptr;
    mat4           world{};
};

ID3D11Device*            g_device = nullptr;
ID3D11DeviceContext*     g_context = nullptr;
ID3D11VertexShader*      g_vs = nullptr;
ID3D11PixelShader*       g_ps = nullptr;
ID3D11InputLayout*       g_layout = nullptr;
ID3D11Buffer*            g_cb = nullptr;
ID3D11BlendState*        g_blend = nullptr;
ID3D11DepthStencilState* g_ds = nullptr;
ID3D11RasterizerState*   g_raster = nullptr;
ID3D11RasterizerState*   g_raster_wire = nullptr;

GpuMesh g_unit_cube{};
std::unordered_map<std::string, GpuMesh> g_uploaded;
std::vector<DrawItem> g_queue;

CBData   g_cbdata{};
unsigned g_width = 0;
unsigned g_height = 0;
bool     g_frame_valid = false;

const char* k_mode_names[] = {
    "flat", "chrome", "rainbow", "pearl", "glossy", "holographic",
    "fade", "wireframe", "glass", "liquid metal",
    "plasma", "gold", "galaxy", "matrix"
};

void release_mesh(GpuMesh& m) {
    if (m.vb) { m.vb->Release(); m.vb = nullptr; }
    if (m.ib) { m.ib->Release(); m.ib = nullptr; }
    m.index_count = 0;
}

GpuMesh upload(const MeshVertex* verts, std::size_t vcount,
               const std::uint32_t* indices, std::size_t icount)
{
    GpuMesh out{};
    if (!g_device || !verts || !indices || vcount == 0 || icount == 0) return out;

    D3D11_BUFFER_DESC vbd{};
    vbd.Usage = D3D11_USAGE_IMMUTABLE;
    vbd.ByteWidth = (UINT)(vcount * sizeof(MeshVertex));
    vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA vinit{ verts, 0, 0 };
    if (FAILED(g_device->CreateBuffer(&vbd, &vinit, &out.vb))) return out;

    D3D11_BUFFER_DESC ibd{};
    ibd.Usage = D3D11_USAGE_IMMUTABLE;
    ibd.ByteWidth = (UINT)(icount * sizeof(std::uint32_t));
    ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA iinit{ indices, 0, 0 };
    if (FAILED(g_device->CreateBuffer(&ibd, &iinit, &out.ib))) {
        out.vb->Release(); out.vb = nullptr;
        return out;
    }
    out.index_count = (UINT)icount;
    return out;
}

bool create_unit_cube()
{
    const MeshVertex verts[24] = {
        { { 0.5f,-0.5f,-0.5f},{1,0,0},{0,0},0,0 }, { { 0.5f, 0.5f,-0.5f},{1,0,0},{0,0},0,0 },
        { { 0.5f, 0.5f, 0.5f},{1,0,0},{0,0},0,0 }, { { 0.5f,-0.5f, 0.5f},{1,0,0},{0,0},0,0 },
        { {-0.5f,-0.5f,-0.5f},{-1,0,0},{0,0},0,0 }, { {-0.5f,-0.5f, 0.5f},{-1,0,0},{0,0},0,0 },
        { {-0.5f, 0.5f, 0.5f},{-1,0,0},{0,0},0,0 }, { {-0.5f, 0.5f,-0.5f},{-1,0,0},{0,0},0,0 },
        { {-0.5f, 0.5f,-0.5f},{0,1,0},{0,0},0,0 }, { { 0.5f, 0.5f,-0.5f},{0,1,0},{0,0},0,0 },
        { { 0.5f, 0.5f, 0.5f},{0,1,0},{0,0},0,0 }, { {-0.5f, 0.5f, 0.5f},{0,1,0},{0,0},0,0 },
        { {-0.5f,-0.5f, 0.5f},{0,-1,0},{0,0},0,0 }, { { 0.5f,-0.5f, 0.5f},{0,-1,0},{0,0},0,0 },
        { { 0.5f,-0.5f,-0.5f},{0,-1,0},{0,0},0,0 }, { {-0.5f,-0.5f,-0.5f},{0,-1,0},{0,0},0,0 },
        { { 0.5f,-0.5f, 0.5f},{0,0,1},{0,0},0,0 }, { {-0.5f,-0.5f, 0.5f},{0,0,1},{0,0},0,0 },
        { {-0.5f, 0.5f, 0.5f},{0,0,1},{0,0},0,0 }, { { 0.5f, 0.5f, 0.5f},{0,0,1},{0,0},0,0 },
        { {-0.5f,-0.5f,-0.5f},{0,0,-1},{0,0},0,0 }, { {-0.5f, 0.5f,-0.5f},{0,0,-1},{0,0},0,0 },
        { { 0.5f, 0.5f,-0.5f},{0,0,-1},{0,0},0,0 }, { { 0.5f,-0.5f,-0.5f},{0,0,-1},{0,0},0,0 },
    };
    const std::uint32_t idx[36] = {
        0,1,2, 0,2,3, 4,5,6, 4,6,7, 8,9,10, 8,10,11, 12,13,14, 12,14,15,
        16,17,18, 16,18,19, 20,21,22, 20,22,23,
    };
    g_unit_cube = upload(verts, 24, idx, 36);
    return g_unit_cube.vb != nullptr;
}

const GpuMesh* fetch(const std::string& mesh_id)
{
    if (mesh_id.empty()) return nullptr;
    if (auto it = g_uploaded.find(mesh_id); it != g_uploaded.end())
        return it->second.vb ? &it->second : nullptr;

    auto m = MeshCache::get().find(mesh_id);
    if (!m || m->vertices.empty() || m->faces.empty()) return nullptr;

    auto vcount = m->vertices.size();
    if (vcount > 50000) return nullptr;

    auto fac_count = (std::min)(m->faces.size(), (std::size_t)20000);
    std::vector<std::uint32_t> indices;
    indices.reserve(fac_count * 3);
    for (std::size_t i = 0; i < fac_count; ++i) {
        const auto& f = m->faces[i];
        if (f.indices[0] >= vcount || f.indices[1] >= vcount || f.indices[2] >= vcount)
            continue;
        indices.push_back(f.indices[0]);
        indices.push_back(f.indices[1]);
        indices.push_back(f.indices[2]);
    }
    if (indices.empty()) return nullptr;

    if (g_uploaded.size() > 256) {
        for (auto& [_, gm] : g_uploaded) release_mesh(gm);
        g_uploaded.clear();
    }

    GpuMesh gpu = upload(m->vertices.data(), vcount, indices.data(), indices.size());
    auto [it, _] = g_uploaded.emplace(mesh_id, gpu);
    return it->second.vb ? &it->second : nullptr;
}

void issue(const GpuMesh& m, const mat4& world)
{
    std::memcpy(g_cbdata.world, &world, sizeof(world));
    D3D11_MAPPED_SUBRESOURCE ms{};
    if (FAILED(g_context->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &ms))) return;
    std::memcpy(ms.pData, &g_cbdata, sizeof(g_cbdata));
    g_context->Unmap(g_cb, 0);
    const UINT stride = sizeof(MeshVertex);
    const UINT offset = 0;
    g_context->IASetVertexBuffers(0, 1, &m.vb, &stride, &offset);
    g_context->IASetIndexBuffer(m.ib, DXGI_FORMAT_R32_UINT, 0);
    g_context->DrawIndexed(m.index_count, 0, 0);
}

} // anon

bool init(ID3D11Device* device, ID3D11DeviceContext* context)
{
    if (!device || !context) return false;
    g_device = device;
    g_context = context;

    ID3DBlob* vs_blob = nullptr;
    ID3DBlob* ps_blob = nullptr;
    ID3DBlob* err = nullptr;

    if (FAILED(D3DCompile(k_hlsl, sizeof(k_hlsl)-1, "mesh_dx", nullptr, nullptr,
                          "vs_main", "vs_4_0", 0, 0, &vs_blob, &err))) {
        if (err) err->Release();
        return false;
    }
    if (FAILED(D3DCompile(k_hlsl, sizeof(k_hlsl)-1, "mesh_dx", nullptr, nullptr,
                          "ps_main", "ps_4_0", 0, 0, &ps_blob, &err))) {
        if (err) err->Release();
        vs_blob->Release();
        return false;
    }

    if (FAILED(g_device->CreateVertexShader(vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(),
                                            nullptr, &g_vs)) ||
        FAILED(g_device->CreatePixelShader(ps_blob->GetBufferPointer(), ps_blob->GetBufferSize(),
                                           nullptr, &g_ps))) {
        vs_blob->Release(); ps_blob->Release();
        return false;
    }

    const D3D11_INPUT_ELEMENT_DESC layout[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };
    if (FAILED(g_device->CreateInputLayout(layout, _countof(layout),
                                           vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(),
                                           &g_layout))) {
        vs_blob->Release(); ps_blob->Release();
        return false;
    }
    vs_blob->Release(); ps_blob->Release();

    D3D11_BUFFER_DESC cbd{};
    cbd.Usage = D3D11_USAGE_DYNAMIC;
    cbd.ByteWidth = sizeof(CBData);
    cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(g_device->CreateBuffer(&cbd, nullptr, &g_cb))) return false;

    D3D11_BLEND_DESC bd{};
    bd.RenderTarget[0].BlendEnable = TRUE;
    bd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(g_device->CreateBlendState(&bd, &g_blend))) return false;

    D3D11_DEPTH_STENCIL_DESC dsd{};
    dsd.DepthEnable = FALSE;
    dsd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    if (FAILED(g_device->CreateDepthStencilState(&dsd, &g_ds))) return false;

    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.DepthClipEnable = FALSE;
    if (FAILED(g_device->CreateRasterizerState(&rd, &g_raster))) return false;

    D3D11_RASTERIZER_DESC rdw = rd;
    rdw.FillMode = D3D11_FILL_WIREFRAME;
    rdw.AntialiasedLineEnable = TRUE;
    if (FAILED(g_device->CreateRasterizerState(&rdw, &g_raster_wire))) return false;

    return create_unit_cube();
}

void shutdown()
{
    g_queue.clear();
    g_frame_valid = false;
    for (auto& [_, m] : g_uploaded) release_mesh(m);
    g_uploaded.clear();
    release_mesh(g_unit_cube);

    if (g_raster_wire) { g_raster_wire->Release(); g_raster_wire = nullptr; }
    if (g_raster) { g_raster->Release(); g_raster = nullptr; }
    if (g_ds) { g_ds->Release(); g_ds = nullptr; }
    if (g_blend) { g_blend->Release(); g_blend = nullptr; }
    if (g_cb) { g_cb->Release(); g_cb = nullptr; }
    if (g_layout) { g_layout->Release(); g_layout = nullptr; }
    if (g_ps) { g_ps->Release(); g_ps = nullptr; }
    if (g_vs) { g_vs->Release(); g_vs = nullptr; }
    g_device = nullptr;
    g_context = nullptr;
}

void resize(unsigned w, unsigned h)
{
    g_width = w;
    g_height = h;
}

void begin_frame(const mat4& view, const vec3& camera, float time)
{
    g_queue.clear();
    g_frame_valid = (g_vs && g_ps && g_cb);
    g_queue.reserve(96);

    std::memcpy(g_cbdata.view, &view, sizeof(view));
    g_cbdata.camera[0] = camera.x;
    g_cbdata.camera[1] = camera.y;
    g_cbdata.camera[2] = camera.z;
    g_cbdata.time = time;

    g_cbdata.mode = mesh_dx_shader::g_dx_mode;
    if (g_cbdata.mode < 0) g_cbdata.mode = 0;
    if (g_cbdata.mode > 13) g_cbdata.mode = 13;

    // convert ImU32 to float[4]
    ImU32 fc = mesh_dx_shader::g_fill_color;
    g_cbdata.base_color[0] = ((fc >> 0) & 0xFF) / 255.0f;
    g_cbdata.base_color[1] = ((fc >> 8) & 0xFF) / 255.0f;
    g_cbdata.base_color[2] = ((fc >> 16) & 0xFF) / 255.0f;
    g_cbdata.base_color[3] = ((fc >> 24) & 0xFF) / 255.0f;
    g_cbdata.fresnel_power = 2.5f;
}

void queue_mesh(const std::string& mesh_id, const mat4& world)
{
    if (!g_frame_valid) return;
    const GpuMesh* m = fetch(mesh_id);
    if (!m) return;
    g_queue.push_back({ m, world });
}

void queue_box(const mat4& world)
{
    if (!g_frame_valid || !g_unit_cube.vb) return;
    g_queue.push_back({ &g_unit_cube, world });
}

void flush(ID3D11RenderTargetView* rtv)
{
    if (!g_frame_valid || !rtv || !g_context || g_queue.empty()) {
        g_queue.clear();
        g_frame_valid = false;
        return;
    }

    D3D11_VIEWPORT vp{ 0.f, 0.f, (float)g_width, (float)g_height, 0.f, 1.f };
    g_context->RSSetViewports(1, &vp);
    g_context->RSSetState((g_cbdata.mode == 7 && g_raster_wire) ? g_raster_wire : g_raster);
    g_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    g_context->IASetInputLayout(g_layout);
    g_context->VSSetShader(g_vs, nullptr, 0);
    g_context->VSSetConstantBuffers(0, 1, &g_cb);
    g_context->PSSetShader(g_ps, nullptr, 0);
    g_context->PSSetConstantBuffers(0, 1, &g_cb);
    g_context->OMSetDepthStencilState(g_ds, 0);

    const FLOAT bf[4]{ 0,0,0,0 };
    g_context->OMSetBlendState(g_blend, bf, 0xFFFFFFFFu);
    g_context->OMSetRenderTargets(1, &rtv, nullptr);

    for (const auto& item : g_queue) {
        if (item.mesh) issue(*item.mesh, item.world);
    }

    g_context->OMSetRenderTargets(1, &rtv, nullptr);
    g_queue.clear();
    g_frame_valid = false;
}

bool is_frame_valid() { return g_frame_valid; }
const char* const* mode_names() { return k_mode_names; }
int mode_name_count() { return (int)(sizeof(k_mode_names) / sizeof(k_mode_names[0])); }

} // namespace dx_shader
} // namespace mesh_chams

// mesh_dx_shader namespace forwarding
const char* const* mesh_dx_shader::mode_names() { return mesh_chams::dx_shader::mode_names(); }
int mesh_dx_shader::mode_name_count() { return mesh_chams::dx_shader::mode_name_count(); }
