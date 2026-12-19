#pragma once
#include "mesh_math.h"
#include <d3d11.h>
#include <cstdint>
#include <string>

#ifndef IMGUI_VERSION
typedef unsigned int ImU32;
#endif

namespace mesh_dx_shader {
    inline int   g_dx_mode   = 1;
    inline ImU32 g_fill_color = 0xFFE61A66; // purple
    const char* const* mode_names();
    int mode_name_count();
}

namespace mesh_chams {
namespace dx_shader {

bool init(ID3D11Device* device, ID3D11DeviceContext* context);
void shutdown();
void resize(unsigned width, unsigned height);

void begin_frame(const mesh::mat4& view, const mesh::vec3& camera, float time);
void queue_mesh(const std::string& mesh_id, const mesh::mat4& world);
void queue_box(const mesh::mat4& world);
void flush(ID3D11RenderTargetView* rtv);
bool is_frame_valid();

const char* const* mode_names();
int mode_name_count();

} // namespace dx_shader
} // namespace mesh_chams
