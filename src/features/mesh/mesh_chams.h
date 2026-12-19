#pragma once
#include <cstdint>

struct ImDrawList;

namespace mesh_chams {

// config
inline bool g_enabled     = false;
inline int  g_render_mode = 0; // 0=dx shader, 1=imgui flat

void init();
void tick();
void render(ImDrawList* dl, int screen_w, int screen_h);
void shutdown();

} // namespace mesh_chams
