#pragma once
// Violet list-style menu (replaces the old Menu::RenderMenu panel). Feature state still lives in menu.h.
#include "menu.h"
#include "violet/assets.h"
#include "../features/mesh/mesh_dx_shader.h"
#include <mmsystem.h>
#include <shellapi.h>
#include <functional>
#include <map>
#include <cmath>

namespace Violet {

    struct Texture { ID3D11ShaderResourceView* view = nullptr; };
    struct Row {
        std::string name;
        int icon = -1;
        bool link = false, keycap = false;
        ImVec4* swatch = nullptr;
        ImU32* swatchU = nullptr;
        std::function<std::string()> value;
        std::function<void(int)> act; // 0 = enter/click, -1/+1 = left/right
    };

    inline std::map<int, Texture> textures;
    inline std::map<int, Glyph> glyphs;
    inline std::vector<Row> rows;
    inline std::vector<float> fades;
    inline std::string page = "Home", status = "Select a category";
    inline int selected = 0, scroll = 0;
    inline float transition = 1;
    inline ImVec2 origin(38, 60);
    inline bool draggable = true, loaded = false;
    inline float volume = .5f;
    inline int* captureTarget = nullptr;
    inline std::function<void(int)> captureApply;
    inline int captureVk = 0;
    inline ImVec4* editColor = nullptr;
    inline ImU32* editColorU = nullptr;
    inline std::string editName;
    inline bool popupColor = false;

    // misc / config state (same .ini format + Desktop\configs folder as the old menu, so old configs still load)
    inline bool watermark = false, keybindList = true, notifications = true, autosave = true;
    inline std::vector<std::string> cfgList;
    inline std::string cfgSel, confirmDelete;
    inline char cfgName[48] = "";
    inline bool popupCfgName = false;
    inline float toastT = 0;
    inline std::string toastText;
    inline float fpsCapUi = 144, camSpeedUi = 50;
    inline int g_flyKeyVk = VK_F3;
    inline float flySpeedUi = 50, walkspeedUi = 16, jumppowerUi = 50, hipheightUi = 2;
    inline float hitboxScaleUi = 5, spectateIdxUi = 0, gravityUi = 196.2f, fovUi = 90;
    inline int g_triggerbotKeyVk = VK_XBUTTON2, g_triggerbotMode = 1;
    inline float triggerbotFovUi = 10, triggerbotDelayUi = 50, autoshootDelayUi = 100;
    inline float predictBulletSpeedUi = 300, predictBulletGravityUi = 196.2f;
    inline ImVec2 kbPos(10, 48); inline bool kbDragging = false, wasOpenHud = false;

    inline void notify(const std::string& s) { status = s; if (notifications) { toastText = s; toastT = 2.2f; } }
    inline const std::string& cfgDir()
    {
        static const std::string d = [] { char p[MAX_PATH] = {}; SHGetFolderPathA(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, 0, p); return std::string(p) + "\\configs"; }();
        return d;
    }
    inline void refreshConfigs()
    {
        cfgList.clear(); std::error_code ec; std::filesystem::create_directories(cfgDir(), ec);
        for (auto& e : std::filesystem::directory_iterator(cfgDir(), ec))
            if (e.is_regular_file(ec) && e.path().extension() == ".ini") cfgList.push_back(e.path().stem().string());
        std::sort(cfgList.begin(), cfgList.end());
        if (std::find(cfgList.begin(), cfgList.end(), cfgSel) == cfgList.end()) cfgSel = cfgList.empty() ? "" : cfgList[0];
    }
    inline std::string cleanName(const char* buf)
    {
        std::string out; for (const char* c = buf; *c && out.size() < 40; ++c) if (!std::strchr("\\/:*?\"<>|", *c)) out.push_back(*c);
        size_t a = out.find_first_not_of(" \t"), b = out.find_last_not_of(" \t");
        return a == std::string::npos ? std::string() : out.substr(a, b - a + 1);
    }
    inline bool saveConfig(const std::string& n)
    {
        using namespace Menu;
        std::error_code ec; std::filesystem::create_directories(cfgDir(), ec);
        std::ofstream f(cfgDir() + "\\" + n + ".ini", std::ios::trunc); if (!f) return false;
        f << "keybind " << keybindList << "\nwatermark " << watermark << "\nvsync " << g_vsync << "\nnotifications " << notifications
          << "\nautosave " << autosave << "\nstreamproof " << g_streamProof << "\nfps " << fpsCapUi
          << "\nesp_box " << g_boxEsp << "\nesp_name " << g_espName << "\nesp_health " << g_espHealth << "\nesp_distance " << g_espDistance
          << "\nbox_style " << g_boxStyle << "\nhealth_style " << g_healthStyle
          << "\nfreecam " << freecam::enabled() << "\nfreecam_key " << g_freecamKeyVk << "\nfreecam_speed " << (int)(freecam::speed() + .5f)
          << "\naim " << aim::enabled() << "\naim_key " << g_aimKeyVk << "\naim_method " << g_aimMethod << "\naim_hitbox " << g_aimHitbox
          << "\naim_smooth " << (int)(g_aimSmooth + .5f) << "\naim_fov " << (int)(g_aimFov + .5f) << "\naim_showfov " << g_aimShowFov << "\naim_mode " << g_aimKeyMode
          << "\nesp_box_col " << (int)(g_espBoxColor & 0xFFFFFFu) << "\nesp_name_col " << (int)(g_espNameColor & 0xFFFFFFu)
          << "\nesp_dist_col " << (int)(g_espDistanceColor & 0xFFFFFFu) << "\nesp_hp_col " << (int)(g_espHealthColor & 0xFFFFFFu)
          << "\ntracer " << Tracer::g_enabled << "\ntracer_origin " << Tracer::g_origin << "\ntracer_gradient " << Tracer::g_gradient
          << "\nskeleton " << Skeleton::g_enabled << "\nskel_thick " << (int)(Skeleton::g_thickness * 10 + .5f)
          << "\nskel_gradient " << Skeleton::g_gradient << "\nskel_glow " << Skeleton::g_glow << "\nskel_joints " << Skeleton::g_joints
          << "\nfov_circle " << visuals::fov_circle::g_enabled << "\nfov_radius " << (int)(visuals::fov_circle::g_radius + .5f)
          << "\nfov_filled " << visuals::fov_circle::g_filled << "\nfov_gradient " << visuals::fov_circle::g_gradient
          << "\nfov_crosshair " << visuals::fov_circle::g_crosshair
          << "\nheaddot " << HeadDot::g_enabled
          << "\nnoclip " << misc::noclip_on.load() << "\nwalkspeed " << misc::walkspeed_on.load() << "\nwalkspeed_val " << (int)(walkspeedUi + .5f)
          << "\njumppower " << misc::jumppower_on.load() << "\njumppower_val " << (int)(jumppowerUi + .5f)
          << "\ninfjump " << misc::infjump_on.load() << "\nnofall " << misc::nofall_on.load()
          << "\nhipheight " << misc::hipheight_on.load() << "\nhipheight_val " << (int)(hipheightUi + .5f)
          << "\ngravity " << misc::gravity_on.load() << "\ngravity_val " << (int)(gravityUi + .5f)
          << "\nfov_changer " << misc::fov_on.load() << "\nfov_val " << (int)(fovUi + .5f)
          << "\nfly " << misc::fly_on.load() << "\nfly_key " << g_flyKeyVk << "\nfly_speed " << (int)(flySpeedUi + .5f)
          << "\nhitbox " << misc::hitbox_on.load() << "\nhitbox_scale " << (int)(hitboxScaleUi + .5f)
          << "\nantiafk " << misc::antiafk_on.load()
          << "\ntriggerbot " << misc::triggerbot_on.load() << "\ntriggerbot_key " << g_triggerbotKeyVk
          << "\ntriggerbot_mode " << g_triggerbotMode << "\ntriggerbot_fov " << (int)(triggerbotFovUi + .5f)
          << "\ntriggerbot_delay " << (int)(triggerbotDelayUi + .5f)
          << "\nautoshoot " << misc::autoshoot_on.load() << "\nautoshoot_delay " << (int)(autoshootDelayUi + .5f)
          << "\nantifling " << misc::antifling_on.load() << "\nhitsound " << misc::hitsound_on.load()
          << "\npredict " << misc::predict_on.load() << "\npredict_speed " << (int)(predictBulletSpeedUi + .5f)
          << "\npredict_gravity " << (int)(predictBulletGravityUi + .5f)
          << "\n";
        return true;
    }
    inline bool loadConfig(const std::string& n)
    {
        using namespace Menu;
        std::ifstream f(cfgDir() + "\\" + n + ".ini"); if (!f) return false;
        auto col = [](int v) { return IM_COL32((v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF, 255); }; // matches old menu's encoding
        std::string k; int v; float fv;
        while (f >> k) {
            if (k == "fps") { f >> fv; fpsCapUi = std::clamp(fv, 30.f, 240.f); g_fpsCap = (int)fpsCapUi; continue; }
            if (!(f >> v)) { f.clear(); std::string skip; std::getline(f, skip); continue; }
            if (k == "keybind") keybindList = v; else if (k == "watermark") watermark = v; else if (k == "vsync") g_vsync = v;
            else if (k == "notifications") notifications = v; else if (k == "autosave") autosave = v; else if (k == "streamproof") g_streamProof = v;
            else if (k == "esp_box") g_boxEsp = v; else if (k == "esp_name") g_espName = v; else if (k == "esp_health") g_espHealth = v; else if (k == "esp_distance") g_espDistance = v;
            else if (k == "box_style") g_boxStyle = std::clamp(v, 0, 3); else if (k == "health_style") g_healthStyle = v == 1;
            else if (k == "freecam") freecam::set_enabled(v); else if (k == "freecam_key") { g_freecamKeyVk = v; g_freecamKey = vk_to_imgui_key(v); freecam::set_key(v); }
            else if (k == "freecam_speed") { camSpeedUi = (float)std::clamp(v, 5, 500); freecam::set_speed(camSpeedUi); }
            else if (k == "aim") aim::set_enabled(v); else if (k == "aim_key") { g_aimKeyVk = v; g_aimKey = vk_to_imgui_key(v); aim::set_key(v); }
            else if (k == "aim_method") g_aimMethod = (v >= 0 && v <= 4) ? v : 0; else if (k == "aim_hitbox") g_aimHitbox = (v >= 0 && v <= 3) ? v : 0;
            else if (k == "aim_smooth") g_aimSmooth = (float)std::clamp(v, 1, 20); else if (k == "aim_fov") g_aimFov = (float)std::clamp(v, 20, 500);
            else if (k == "aim_showfov") g_aimShowFov = v; else if (k == "aim_mode") g_aimKeyMode = (v >= 0 && v <= 3) ? v : 1;
            else if (k == "esp_box_col") g_espBoxColor = col(v); else if (k == "esp_name_col") g_espNameColor = col(v);
            else if (k == "esp_dist_col") g_espDistanceColor = col(v); else if (k == "esp_hp_col") g_espHealthColor = col(v);
            else if (k == "tracer") Tracer::g_enabled = v; else if (k == "tracer_origin") Tracer::g_origin = std::clamp(v, 0, 2);
            else if (k == "tracer_gradient") Tracer::g_gradient = v;
            else if (k == "skeleton") Skeleton::g_enabled = v;
            else if (k == "skel_thick") Skeleton::g_thickness = std::clamp((float)v * 0.1f, 1.0f, 5.0f);
            else if (k == "skel_gradient") Skeleton::g_gradient = v; else if (k == "skel_glow") Skeleton::g_glow = v;
            else if (k == "skel_joints") Skeleton::g_joints = v;
            else if (k == "fov_circle") visuals::fov_circle::g_enabled = v;
            else if (k == "fov_radius") visuals::fov_circle::g_radius = (float)std::clamp(v, 20, 500);
            else if (k == "fov_filled") visuals::fov_circle::g_filled = v;
            else if (k == "fov_gradient") visuals::fov_circle::g_gradient = v;
            else if (k == "fov_crosshair") visuals::fov_circle::g_crosshair = v;
            else if (k == "headdot") HeadDot::g_enabled = v;
            else if (k == "noclip") misc::noclip_on = (bool)v; else if (k == "walkspeed") misc::walkspeed_on = (bool)v;
            else if (k == "walkspeed_val") { walkspeedUi = (float)std::clamp(v, 0, 500); misc::walkspeed_val = walkspeedUi; }
            else if (k == "jumppower") misc::jumppower_on = (bool)v; else if (k == "jumppower_val") { jumppowerUi = (float)std::clamp(v, 0, 500); misc::jumppower_val = jumppowerUi; }
            else if (k == "infjump") misc::infjump_on = (bool)v; else if (k == "nofall") misc::nofall_on = (bool)v;
            else if (k == "hipheight") misc::hipheight_on = (bool)v; else if (k == "hipheight_val") { hipheightUi = (float)std::clamp(v, -50, 200); misc::hipheight_val = hipheightUi; }
            else if (k == "gravity") misc::gravity_on = (bool)v; else if (k == "gravity_val") { gravityUi = (float)std::clamp(v, 0, 1000); misc::gravity_val = gravityUi; }
            else if (k == "fov_changer") misc::fov_on = (bool)v; else if (k == "fov_val") { fovUi = (float)std::clamp(v, 10, 170); misc::fov_val = fovUi; }
            else if (k == "fly") misc::fly_on = (bool)v; else if (k == "fly_key") { g_flyKeyVk = v; misc::fly_key = v; }
            else if (k == "fly_speed") { flySpeedUi = (float)std::clamp(v, 10, 500); misc::fly_speed = flySpeedUi; }
            else if (k == "hitbox") misc::hitbox_on = (bool)v; else if (k == "hitbox_scale") { hitboxScaleUi = (float)std::clamp(v, 1, 20); misc::hitbox_scale = hitboxScaleUi; }
            else if (k == "antiafk") misc::antiafk_on = (bool)v;
            else if (k == "triggerbot") misc::triggerbot_on = (bool)v;
            else if (k == "triggerbot_key") { g_triggerbotKeyVk = v; misc::triggerbot_key = v; }
            else if (k == "triggerbot_mode") { g_triggerbotMode = std::clamp(v, 0, 1); misc::triggerbot_key_mode = g_triggerbotMode; }
            else if (k == "triggerbot_fov") { triggerbotFovUi = (float)std::clamp(v, 1, 100); misc::triggerbot_fov = triggerbotFovUi; }
            else if (k == "triggerbot_delay") { triggerbotDelayUi = (float)std::clamp(v, 0, 500); misc::triggerbot_delay = triggerbotDelayUi; }
            else if (k == "autoshoot") misc::autoshoot_on = (bool)v;
            else if (k == "autoshoot_delay") { autoshootDelayUi = (float)std::clamp(v, 0, 500); misc::autoshoot_delay = autoshootDelayUi; }
            else if (k == "antifling") misc::antifling_on = (bool)v;
            else if (k == "hitsound") misc::hitsound_on = (bool)v;
            else if (k == "predict") misc::predict_on = (bool)v;
            else if (k == "predict_speed") { predictBulletSpeedUi = (float)std::clamp(v, 10, 2000); misc::predict_bullet_speed = predictBulletSpeedUi; }
            else if (k == "predict_gravity") { predictBulletGravityUi = (float)std::clamp(v, 0, 500); misc::predict_bullet_gravity = predictBulletGravityUi; }
        }
        return true;
    }

    inline ImVec4 primary(1, 101.f / 255, 165.f / 255, 1), secondary(104.f / 255, 27.f / 255, 59.f / 255, 1), titleColor(1, 1, 1, 1),
        selectedColor(1, 1, 1, 1), headerColor(19.f / 255, 19.f / 255, 19.f / 255, 1), scrollColor = primary, footerColor(12.f / 255, 12.f / 255, 12.f / 255, 1);
    inline const char* colorNames[] = { "Accent/Primary","Secondary","Title Text","Selected Text","Header Color","Scroller Color","Footer Color" };
    inline ImVec4* colors[] = { &primary,&secondary,&titleColor,&selectedColor,&headerColor,&scrollColor,&footerColor };

    inline ImVec2 add(ImVec2 a, float x, float y) { return ImVec2(a.x + x, a.y + y); }
    inline ImU32 rgba(ImVec4 c, float a = 1) { c.w *= a; return ImGui::ColorConvertFloat4ToU32(c); }

    inline std::string keyName(int vk)
    {
        if (vk == 0) return "None";
        if (vk == VK_INSERT) return "INS"; if (vk == VK_DELETE) return "DEL"; if (vk == VK_RETURN) return "ENTER";
        if (vk == VK_ESCAPE) return "ESC"; if (vk == VK_SPACE) return "SPACE"; if (vk == VK_BACK) return "BKSP";
        if (vk == VK_LBUTTON) return "MOUSE1"; if (vk == VK_RBUTTON) return "MOUSE2"; if (vk == VK_MBUTTON) return "MOUSE3";
        if (vk == VK_XBUTTON1) return "MOUSE4"; if (vk == VK_XBUTTON2) return "MOUSE5";
        char name[64] = {}; GetKeyNameTextA(MapVirtualKeyA(vk, MAPVK_VK_TO_VSC) << 16, name, 64); return *name ? name : "KEY";
    }

    inline void clickSound()
    {
        if (volume <= 0) return;
        static std::vector<unsigned char> wave; PlaySoundW(nullptr, nullptr, 0); int samples = 1102; wave.assign(44 + samples * 2, 0);
        auto put = [&](int at, unsigned v, int n) { for (int i = 0; i < n; i++) wave[at + i] = (v >> (8 * i)) & 255; };
        memcpy(wave.data(), "RIFF", 4); put(4, (unsigned)wave.size() - 8, 4); memcpy(wave.data() + 8, "WAVEfmt ", 8); put(16, 16, 4); put(20, 1, 2); put(22, 1, 2);
        put(24, 44100, 4); put(28, 88200, 4); put(32, 2, 2); put(34, 16, 2); memcpy(wave.data() + 36, "data", 4); put(40, samples * 2, 4);
        for (int i = 0; i < samples; i++) { double t = i / 44100.; short v = (short)(volume * 3800 * exp(-t * 180) * sin(t * 6.283185 * 1450)); put(44 + i * 2, (unsigned short)v, 2); }
        PlaySoundW((LPCWSTR)wave.data(), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
    }

    inline Texture loadTexture(int id)
    {
        Texture t; HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA); if (!res) return t;
        auto data = (const unsigned char*)LockResource(LoadResource(nullptr, res));
        t.view = Menu::LoadIconTexture(data, (int)SizeofResource(nullptr, res)); return t;
    }
    inline bool ensureLoaded()
    {
        if (loaded) return true;
        for (int id = asset_arrow_png; id <= asset_tropical_title_png; id++) { textures[id] = loadTexture(id); if (!textures[id].view) return false; }
        for (auto g : glyphData) glyphs[g.code] = g;
        return loaded = true;
    }

    inline void image(ImDrawList* dl, int id, ImVec2 p, ImVec2 size, ImVec4 color = ImVec4(1, 1, 1, 1), ImVec2 uv0 = ImVec2(0, 0), ImVec2 uv1 = ImVec2(1, 1))
    {
        auto& t = textures[id]; if (t.view) dl->AddImage((ImTextureID)(intptr_t)t.view, p, add(p, size.x, size.y), uv0, uv1, rgba(color));
    }
    inline float textWidth(const std::string& s, float size) { float w = 0; for (unsigned char c : s) { auto it = glyphs.find(c); if (it != glyphs.end()) w += it->second.advance * size / 64.f; } return w; }
    inline void text(ImDrawList* dl, const std::string& s, ImVec2 p, float w, float h, float size, ImVec4 color = ImVec4(1, 1, 1, 1), int align = 0, bool heavy = false)
    {
        float f = size / 64.f; float x = align == 2 ? std::max(0.f, w - textWidth(s, size)) : align == 1 ? std::max(0.f, (w - textWidth(s, size)) / 2) : 0; float top = (h - size) / 2 - 23 * f;
        dl->PushClipRect(p, add(p, w, h), true);
        for (unsigned char c : s) {
            auto it = glyphs.find(c); if (it == glyphs.end()) it = glyphs.find('?'); if (it == glyphs.end()) continue; auto g = it->second;
            ImVec2 pos = add(p, x + g.offset * f, top), dim(g.w * f, g.h * f); int id = g.page == 1 ? asset_font_page_1_png : asset_font_page_2_png;
            auto uv0 = ImVec2(g.x / 1024.f, g.y / 1024.f), uv1 = ImVec2((g.x + g.w) / 1024.f, (g.y + g.h) / 1024.f);
            image(dl, id, pos, dim, color, uv0, uv1); if (heavy) image(dl, id, add(pos, .65f, 0), dim, color, uv0, uv1); x += g.advance * f;
        }
        dl->PopClipRect();
    }
    inline void arrow(ImDrawList* dl, ImVec2 p, int direction = 0)
    {
        ImVec2 a, b, c; if (direction == 0) { a = p; b = add(p, 5, 6); c = add(p, 0, 12); } else if (direction == 1) { a = p; b = add(p, 6, -5); c = add(p, 12, 0); } else { a = p; b = add(p, 6, 5); c = add(p, 12, 0); }
        ImVec2 pts[] = { a,b,c }; dl->AddPolyline(pts, 3, IM_COL32_WHITE, 2.f, ImDrawFlags_None);
    }

    inline void refreshConfigs();
    inline void go(const std::string& dest) { if (dest == "Configs") refreshConfigs(); page = dest; selected = scroll = 0; transition = 0; fades.clear(); }
    inline std::string parentOf(const std::string& p) {
        if (p == "ESP Colors" || p == "Tracer Settings" || p == "Skeleton Settings" || p == "FOV Circle" || p == "Mesh Chams") return "Visuals";
        if (p == "Theme") return "Settings";
        if (p == "Fly" || p == "Movement" || p == "Combat" || p == "World") return "Miscellaneous";
        return "Home";
    }

    // ---- row builders ----
    inline void link(const std::string& n, const std::string& dest, int icon = -1) { Row r; r.name = n; r.icon = icon; r.link = true; r.act = [dest](int d) { if (d == 0) go(dest); }; rows.push_back(r); }
    inline void toggle(const std::string& n, std::function<bool()> get, std::function<void(bool)> set)
    {
        Row r; r.name = n; r.value = [get] { return std::string(get() ? "ON" : "OFF"); }; r.act = [get, set](int) { set(!get()); }; rows.push_back(r);
    }
    inline void toggle(const std::string& n, bool& v) { toggle(n, [&v] { return v; }, [&v](bool b) { v = b; }); }
    inline void choice(const std::string& n, int& v, const char* const* names, int count)
    {
        Row r; r.name = n; r.value = [&v, names] { return std::string("< ") + names[v] + " >"; };
        r.act = [&v, count](int d) { v = (v + (d < 0 ? count - 1 : 1)) % count; }; rows.push_back(r);
    }
    inline void slider(const std::string& n, float& v, float lo, float hi, float step, const char* fmt = "%.0f")
    {
        Row r; r.name = n; r.value = [&v, fmt] { char b[32]; snprintf(b, sizeof b, fmt, v); return std::string("< ") + b + " >"; };
        r.act = [&v, lo, hi, step](int d) { if (d == 0) v = v + step > hi + .001f ? lo : v + step; else v = std::clamp(v + d * step, lo, hi); }; rows.push_back(r);
    }
    inline void keybind(const std::string& n, int& vk, std::function<void(int)> apply)
    {
        Row r; r.name = n; r.keycap = true; r.value = [&vk] { return keyName(vk); };
        r.act = [&vk, apply](int d) { if (d != 0) return; for (int k = 1; k < 255; k++) GetAsyncKeyState(k); captureTarget = &vk; captureApply = apply; captureVk = 0; status = "Press a key; Escape cancels"; };
        rows.push_back(r);
    }
    inline void colorV(const std::string& n, ImVec4* c) { Row r; r.name = n; r.swatch = c; r.act = [n, c](int d) { if (d == 0) { editColor = c; editColorU = nullptr; editName = n; popupColor = true; } }; rows.push_back(r); }
    inline void colorU(const std::string& n, ImU32* c) { Row r; r.name = n; r.swatchU = c; r.act = [n, c](int d) { if (d == 0) { editColorU = c; editColor = nullptr; editName = n; popupColor = true; } }; rows.push_back(r); }

    inline void buildRows()
    {
        using namespace Menu;
        static const char* keyModes[] = { "Toggle","Hold","Always on","Hold off" };
        static const char* methods[] = { "Memory","Mouse","Viewport","Raycast","Wraith" };
        static const char* hitboxes[] = { "Head","Torso","Left Leg","Right Leg" };
        static const char* boxStyles[] = { "Full","Corner","Glow","Filled" };
        static const char* healthStyles[] = { "Gradient","Solid" };
        static const char* tracerOrigins[] = { "Bottom","Top","Center" };
        rows.clear();
        if (page == "Home") { link("Aimbot", "Aimbot", 4); link("Visuals", "Visuals", 3); link("Freecam", "Freecam", 6); link("Miscellaneous", "Miscellaneous", 7); link("Configs", "Configs", 9); link("Settings & Tools", "Settings", 10); }
        else if (page == "Miscellaneous") {
            link("Fly", "Fly"); link("Movement", "Movement"); link("Combat", "Combat"); link("World", "World");
            toggle("Anti-AFK", [] { return misc::antiafk_on.load(); }, [](bool b) { misc::antiafk_on = b; }); toggle("Watermark", watermark); toggle("Keybind List", keybindList); toggle("Notifications", notifications);
        }
        else if (page == "Fly") {
            toggle("Enabled", [] { return misc::fly_on.load(); }, [](bool b) { misc::fly_on = b; });
            keybind("Fly Key", g_flyKeyVk, [](int vk) { misc::fly_key = vk; });
            slider("Speed", flySpeedUi, 10, 500, 10); misc::fly_speed = flySpeedUi;
        }
        else if (page == "Movement") {
            toggle("Noclip", [] { return misc::noclip_on.load(); }, [](bool b) { misc::noclip_on = b; });
            toggle("Walk Speed", [] { return misc::walkspeed_on.load(); }, [](bool b) { misc::walkspeed_on = b; });
            slider("WS Value", walkspeedUi, 0, 500, 5); misc::walkspeed_val = walkspeedUi;
            toggle("Jump Power", [] { return misc::jumppower_on.load(); }, [](bool b) { misc::jumppower_on = b; });
            slider("JP Value", jumppowerUi, 0, 500, 5); misc::jumppower_val = jumppowerUi;
            toggle("Infinite Jump", [] { return misc::infjump_on.load(); }, [](bool b) { misc::infjump_on = b; });
            toggle("No Fall", [] { return misc::nofall_on.load(); }, [](bool b) { misc::nofall_on = b; });
            toggle("Hip Height", [] { return misc::hipheight_on.load(); }, [](bool b) { misc::hipheight_on = b; });
            slider("HH Value", hipheightUi, -50, 200, 1); misc::hipheight_val = hipheightUi;
        }
        else if (page == "Combat") {
            toggle("Triggerbot", [] { return misc::triggerbot_on.load(); }, [](bool b) { misc::triggerbot_on = b; });
            keybind("TB Key", g_triggerbotKeyVk, [](int vk) { misc::triggerbot_key = vk; });
            choice("TB Mode", g_triggerbotMode, keyModes, 2);  misc::triggerbot_key_mode = g_triggerbotMode;
            slider("TB FOV", triggerbotFovUi, 1, 100, 5); misc::triggerbot_fov = triggerbotFovUi;
            slider("TB Delay", triggerbotDelayUi, 0, 500, 10); misc::triggerbot_delay = triggerbotDelayUi;
            toggle("Autoshoot", [] { return misc::autoshoot_on.load(); }, [](bool b) { misc::autoshoot_on = b; });
            slider("AS Delay", autoshootDelayUi, 0, 500, 10); misc::autoshoot_delay = autoshootDelayUi;
            toggle("Hitbox Expander", [] { return misc::hitbox_on.load(); }, [](bool b) { misc::hitbox_on = b; });
            slider("HB Scale", hitboxScaleUi, 1, 20, 1); misc::hitbox_scale = hitboxScaleUi;
            toggle("Anti-Fling", [] { return misc::antifling_on.load(); }, [](bool b) { misc::antifling_on = b; });
            toggle("Hit Sound", [] { return misc::hitsound_on.load(); }, [](bool b) { misc::hitsound_on = b; });
            toggle("Aim Prediction", [] { return misc::predict_on.load(); }, [](bool b) { misc::predict_on = b; });
            slider("Bullet Speed", predictBulletSpeedUi, 10, 2000, 50); misc::predict_bullet_speed = predictBulletSpeedUi;
            slider("Bullet Gravity", predictBulletGravityUi, 0, 500, 10); misc::predict_bullet_gravity = predictBulletGravityUi;
            toggle("Spectate", [] { return misc::spectate_on.load(); }, [](bool b) { if (!b) misc::spectate_stop(); else misc::spectate_on = true; });
            slider("Spectate #", spectateIdxUi, 0, 50, 1); misc::spectate_idx = (int)spectateIdxUi;
        }
        else if (page == "World") {
            toggle("Gravity", [] { return misc::gravity_on.load(); }, [](bool b) { misc::gravity_on = b; });
            slider("Gravity Value", gravityUi, 0, 1000, 10); misc::gravity_val = gravityUi;
            toggle("FOV Changer", [] { return misc::fov_on.load(); }, [](bool b) { misc::fov_on = b; });
            slider("FOV", fovUi, 10, 170, 5); misc::fov_val = fovUi;
        }
        else if (page == "Configs") {
            { Row r; r.name = "Create Config"; r.act = [](int d) { if (d == 0) { cfgName[0] = 0; popupCfgName = true; } }; rows.push_back(r); }
            { Row r; r.name = "Selected"; r.value = [] { return "< " + (cfgSel.empty() ? std::string("None") : cfgSel) + " >"; };
              r.act = [](int d) { if (cfgList.empty()) return; auto it = std::find(cfgList.begin(), cfgList.end(), cfgSel); int i = it == cfgList.end() ? 0 : (int)(it - cfgList.begin());
                  int n = (int)cfgList.size(); cfgSel = cfgList[(i + (d < 0 ? n - 1 : 1)) % n]; confirmDelete.clear(); }; rows.push_back(r); }
            { Row r; r.name = "Load"; r.act = [](int d) { if (d) return; if (cfgSel.empty()) status = "Select a config first"; else notify(loadConfig(cfgSel) ? "Loaded " + cfgSel : "Cannot read " + cfgSel); }; rows.push_back(r); }
            { Row r; r.name = "Save (overwrite)"; r.act = [](int d) { if (d) return; if (cfgSel.empty()) status = "Select a config first"; else notify(saveConfig(cfgSel) ? "Saved " + cfgSel + ".ini" : "Cannot write config"); }; rows.push_back(r); }
            { Row r; r.name = "Delete"; r.act = [](int d) { if (d || cfgSel.empty()) return; if (confirmDelete != cfgSel) { confirmDelete = cfgSel; status = "Click again to delete " + cfgSel; return; }
                  std::error_code ec; std::filesystem::remove(cfgDir() + "\\" + cfgSel + ".ini", ec); notify("Deleted " + cfgSel); confirmDelete.clear(); refreshConfigs(); }; rows.push_back(r); }
            { Row r; r.name = "Refresh"; r.act = [](int d) { if (!d) { refreshConfigs(); status = std::to_string(cfgList.size()) + " configs found"; } }; rows.push_back(r); }
            { Row r; r.name = "Open Folder"; r.act = [](int d) { if (!d) ShellExecuteA(nullptr, "open", cfgDir().c_str(), nullptr, nullptr, SW_SHOWNORMAL); }; rows.push_back(r); }
            toggle("Auto-save on close", autosave);
        }
        else if (page == "Aimbot") {
            toggle("Enabled", [] { return aim::enabled(); }, [](bool b) { aim::set_enabled(b); });
            keybind("Aim Key", g_aimKeyVk, [](int vk) { aim::set_key(vk); });
            choice("Key Mode", g_aimKeyMode, keyModes, 4);
            choice("Method", g_aimMethod, methods, 5);
            choice("Hitbox", g_aimHitbox, hitboxes, 4);
            slider("Smoothness", g_aimSmooth, 1, 20, 1);
            slider("FOV", g_aimFov, 20, 500, 10);
            toggle("Show FOV", g_aimShowFov);
        }
        else if (page == "Visuals") {
            toggle("Box ESP", g_boxEsp); choice("Box Style", g_boxStyle, boxStyles, 4);
            toggle("Name", g_espName); toggle("Health Bar", g_espHealth); choice("Health Style", g_healthStyle, healthStyles, 2);
            toggle("Distance", g_espDistance);
            link("Tracer Settings", "Tracer Settings");
            link("Skeleton Settings", "Skeleton Settings");
            toggle("Head Dot", HeadDot::g_enabled);
            link("FOV Circle", "FOV Circle");
            toggle("Chams", native_chams::g_enabled); choice("Chams Style", native_chams::g_shader_mode, native_chams::shader_names(), native_chams::shader_name_count()); toggle("Chams Glow", native_chams::g_glow_enabled);
            link("Mesh Chams", "Mesh Chams");
            link("ESP Colors", "ESP Colors");
        }
        else if (page == "Tracer Settings") {
            toggle("Enabled", Tracer::g_enabled);
            choice("Origin", Tracer::g_origin, tracerOrigins, 3);
            toggle("Gradient", Tracer::g_gradient);
            slider("Thickness", Tracer::g_thickness, 0.5f, 4.0f, 0.5f, "%.1f");
            colorU("Color", &Tracer::g_color);
            colorU("Color 2", &Tracer::g_color2);
        }
        else if (page == "Skeleton Settings") {
            toggle("Enabled", Skeleton::g_enabled);
            slider("Thickness", Skeleton::g_thickness, 1.0f, 5.0f, 0.5f, "%.1f");
            toggle("Gradient", Skeleton::g_gradient);
            toggle("Glow", Skeleton::g_glow);
            toggle("Joints", Skeleton::g_joints);
            slider("Joint Size", Skeleton::g_jointRadius, 1.0f, 5.0f, 0.5f, "%.1f");
            colorU("Color", &Skeleton::g_color);
            colorU("Color 2", &Skeleton::g_color2);
        }
        else if (page == "FOV Circle") {
            toggle("Enabled", visuals::fov_circle::g_enabled);
            slider("Radius", visuals::fov_circle::g_radius, 20.0f, 500.0f, 10.0f);
            toggle("Filled", visuals::fov_circle::g_filled);
            toggle("Gradient", visuals::fov_circle::g_gradient);
            toggle("Crosshair", visuals::fov_circle::g_crosshair);
            slider("Thickness", visuals::fov_circle::g_thickness, 0.5f, 4.0f, 0.5f, "%.1f");
            colorU("Color", &visuals::fov_circle::g_color);
        }
        else if (page == "Mesh Chams") {
            toggle("Enabled", mesh_chams::g_enabled);
            static const char* rm[] = {"DX Shader", "ImGui"};
            choice("Render Mode", mesh_chams::g_render_mode, rm, 2);
            choice("DX Mode", mesh_dx_shader::g_dx_mode, mesh_dx_shader::mode_names(), mesh_dx_shader::mode_name_count());
            colorU("Fill Color", &mesh_dx_shader::g_fill_color);
        }
        else if (page == "ESP Colors") { colorU("Box", &g_espBoxColor); colorU("Name", &g_espNameColor); colorU("Health", &g_espHealthColor); colorU("Distance", &g_espDistanceColor); }
        else if (page == "Freecam") {
            toggle("Enabled", [] { return freecam::enabled(); }, [](bool b) { freecam::set_enabled(b); });
            keybind("Freecam Key", g_freecamKeyVk, [](int vk) { freecam::set_key(vk); });
            slider("Speed", camSpeedUi, 5, 500, 10); freecam::set_speed(camSpeedUi);
        }
        else if (page == "Settings") {
            keybind("Menu Keybind", g_menuKeyVk, nullptr);
            toggle("VSync", g_vsync); toggle("Stream Proof", g_streamProof); toggle("Notifications", notifications); toggle("Auto-save on close", autosave);
            slider("FPS Cap", fpsCapUi, 30, 240, 10); g_fpsCap = (int)fpsCapUi;
            toggle("Draggable", draggable);
            { Row r; r.name = "Menu Volume"; r.value = [] { return std::to_string((int)round(volume * 100)) + "%"; };
              r.act = [](int d) { volume = d < 0 ? std::max(0.f, volume - .1f) : volume >= .99f ? 0.f : std::min(1.f, volume + .1f); }; rows.push_back(r); }
            link("Theme", "Theme");
        }
        else if (page == "Theme") { for (int i = 0; i < 7; i++) colorV(colorNames[i], colors[i]); }
        // keep aim module in sync with the menu state, like the old menu did every frame
        aim::set_mode(g_aimKeyMode); aim::set_method(g_aimMethod); aim::set_hitbox(g_aimHitbox); aim::set_smooth(g_aimSmooth); aim::set_fov(g_aimFov);
    }

    inline void activate(int i, int dir = 0) { if (i < 0 || i >= (int)rows.size() || !rows[i].act) return; clickSound(); rows[i].act(dir); }

    inline void RenderMenu(bool open)
    {
        static bool wasOpen = false; bool showing = open && cache::game_focused();
        if (wasOpen && !showing && autosave && !cfgSel.empty() && saveConfig(cfgSel)) notify("Auto-saved " + cfgSel);
        wasOpen = showing; wasOpenHud = showing;
        if (!showing) { captureTarget = nullptr; return; }
        if (!ensureLoaded()) { status = "violet.lol artwork failed to load"; return; }

        auto& io = ImGui::GetIO(); auto dl = ImGui::GetForegroundDrawList(); buildRows();
        int count = (int)rows.size(); selected = std::clamp(selected, 0, std::max(0, count - 1));
        int visibleRows = std::max(1, std::min(10, count)); float listHeight = visibleRows * 39.f; float total = 141 + listHeight + 34; float statusY = total + 10;
        bool modal = ImGui::IsPopupOpen("##vcolor") || ImGui::IsPopupOpen("##vcfgname") || captureTarget;

        // invisible window so ImGui knows the mouse is over the menu
        ImGui::SetNextWindowPos(add(origin, -7, -21)); ImGui::SetNextWindowSize(ImVec2(414, statusY + 61));
        ImGui::Begin("##violet", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);

        if (!modal && !kbDragging && draggable && ImGui::IsMouseHoveringRect(origin, add(origin, 400, 108)) && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
            origin.x = std::clamp(origin.x + io.MouseDelta.x, 7.f, std::max(7.f, io.DisplaySize.x - 407)); origin.y = std::clamp(origin.y + io.MouseDelta.y, 24.f, std::max(24.f, io.DisplaySize.y - statusY - 46));
        }
        if (captureTarget) {
            if (!captureVk) { for (int vk = 1; vk < 255; vk++) if (GetAsyncKeyState(vk) & 1) { if (vk == VK_ESCAPE) { captureTarget = nullptr; status = "Cancelled"; } else captureVk = vk; break; } }
            // assign on release so the overlay's menu hotkey doesn't see a fresh press of the new key
            else if (!(GetAsyncKeyState(captureVk) & 0x8000)) { *captureTarget = captureVk; if (captureApply) captureApply(captureVk); status = keyName(captureVk) + " assigned"; captureTarget = nullptr; }
        }
        else if (!modal) {
            if (ImGui::IsKeyPressed(ImGuiKey_Escape) || ImGui::IsKeyPressed(ImGuiKey_Backspace)) { if (page != "Home") go(parentOf(page)); }
            if (ImGui::IsKeyPressed(ImGuiKey_End)) selected = std::max(0, count - 1);
            if (ImGui::IsKeyPressed(ImGuiKey_Home)) selected = 0;
            if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) selected = std::min(selected + 1, count - 1);
            if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) selected = std::max(0, selected - 1);
            if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) activate(selected, -1);
            if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) activate(selected, 1);
            if (ImGui::IsKeyPressed(ImGuiKey_Enter) && count) activate(selected);
        }
        count = (int)rows.size();
        scroll = std::clamp(scroll, 0, std::max(0, count - visibleRows));
        if (selected < scroll) scroll = selected; if (selected >= scroll + visibleRows) scroll = selected - visibleRows + 1;
        if (!modal && io.MouseWheel != 0 && ImGui::IsMouseHoveringRect(add(origin, 0, 141), add(origin, 400, 141 + listHeight), false)) {
            int steps = io.MouseWheel > 0 ? (int)std::ceil(io.MouseWheel) : (int)std::floor(io.MouseWheel);
            scroll = std::clamp(scroll - steps, 0, std::max(0, count - visibleRows)); selected = std::clamp(selected, scroll, std::min(count - 1, scroll + visibleRows - 1));
        }

        dl->AddRectFilled(origin, add(origin, 400, total), IM_COL32(16, 18, 22, 175), 12);
        dl->AddRectFilled(origin, add(origin, 400, 108), rgba(headerColor), 12, ImDrawFlags_RoundCornersTop);
        image(dl, asset_tropical_title_png, origin, ImVec2(400, 108), titleColor);
        dl->AddRectFilled(add(origin, 0, 108), add(origin, 400, 141), IM_COL32(25, 25, 25, 255));
        text(dl, page, add(origin, 13, 108), 275, 33, 18, ImVec4(1, 1, 1, 1), 0, true);
        text(dl, std::to_string(selected + 1) + "/" + std::to_string(count), add(origin, 337, 108), 50, 33, 18, ImVec4(1, 1, 1, 1), 2, true);

        if (fades.size() != rows.size()) fades.assign(rows.size(), 0); transition = std::min(1.f, transition + io.DeltaTime * 5);
        int clicked = -1;
        dl->PushClipRect(add(origin, 0, 141), add(origin, 400, 141 + listHeight), true);
        for (int i = scroll; i < std::min(count, scroll + visibleRows); i++) {
            ImVec2 p = add(origin, (1 - transition) * 14, 141 + (i - scroll) * 39);
            bool hover = !modal && ImGui::IsMouseHoveringRect(p, add(p, 400, 39));
            if (hover && io.MouseDelta.x * io.MouseDelta.x + io.MouseDelta.y * io.MouseDelta.y > .1f && selected != i) { selected = i; status = rows[i].name; }
            fades[i] += (float(selected == i) - fades[i]) * std::min(1.f, io.DeltaTime * 16);
            auto a = primary, b = secondary; a.w = fades[i]; b.w = fades[i]; dl->AddRectFilledMultiColor(p, add(p, 400, 39), rgba(a), rgba(b), rgba(b), rgba(a));
            if (rows[i].icon >= 0) { int n = rows[i].icon; image(dl, asset_icons_png, add(p, 8, 7), ImVec2(24, 24), ImVec4(1, 1, 1, 1), ImVec2(n * 80 / 1024.f, 0), ImVec2((n + 1) * 80 / 1024.f, 80 / 128.f)); }
            int x = page == "Home" ? 39 : 12;
            text(dl, rows[i].name, add(p, (float)x, 0), page == "Home" ? 320.f : 220.f, 39, 30, selected == i ? selectedColor : ImVec4(1, 1, 1, 1));
            if (rows[i].swatch) dl->AddRectFilled(add(p, 366, 9), add(p, 388, 31), rgba(*rows[i].swatch));
            else if (rows[i].swatchU) dl->AddRectFilled(add(p, 366, 9), add(p, 388, 31), *rows[i].swatchU);
            else if (rows[i].link) arrow(dl, add(p, 377, 13));
            else if (rows[i].keycap) {
                std::string v = rows[i].value();
                float w = std::max(24.f, textWidth(v, 22) + 16); dl->AddRectFilled(add(p, 388 - w, 7), add(p, 388, 32), IM_COL32_WHITE); text(dl, v, add(p, 388 - w, 7), w, 25, 22, ImVec4(0, 0, 0, 1), 1);
            }
            else if (rows[i].value) text(dl, rows[i].value(), add(p, 226, 0), 162, 39, 24, ImVec4(1, 1, 1, 1), 2);
            if (hover && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) { selected = i; clicked = i; }
            if (hover && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) { selected = i; activate(i, -1); }
        }
        dl->PopClipRect();
        if (clicked >= 0) activate(clicked);

        if (count > visibleRows) { float h = listHeight * visibleRows / count; float y = (listHeight - h) * scroll / std::max(1, count - visibleRows); dl->AddRectFilled(add(origin, 398, 141 + y), add(origin, 400, 141 + y + h), rgba(scrollColor)); }
        ImVec2 foot = add(origin, 0, 141 + listHeight);
        dl->AddRectFilled(foot, add(foot, 400, 34), rgba(footerColor), 12, ImDrawFlags_RoundCornersBottom); image(dl, asset_tropical_credit_png, foot, ImVec2(400, 34));
        if (selected > 0) arrow(dl, add(foot, 194, 13), 1); if (selected < count - 1) arrow(dl, add(foot, 194, 22), 2);
        dl->AddRectFilled(add(origin, 0, statusY), add(origin, 400, statusY + 40), IM_COL32(16, 18, 22, 185), 10); text(dl, status, add(origin, 12, statusY), 376, 40, 24);

        int frame = (int)(ImGui::GetTime() / .03) % 68, sheet = frame / 20, cell = frame % 20;
        int mascots[] = { asset_mascot_0_png,asset_mascot_1_png,asset_mascot_2_png,asset_mascot_3_png }, shirts[] = { asset_shirt_0_png,asset_shirt_1_png,asset_shirt_2_png,asset_shirt_3_png };
        ImVec2 uv0((cell % 4) * .25f, (cell / 4) * 204 / 1024.f), uv1((cell % 4 + 1) * .25f, (cell / 4 + 1) * 204 / 1024.f);
        image(dl, mascots[sheet], add(origin, -7, -21), ImVec2(128, 102), ImVec4(1, 1, 1, 1), uv0, uv1); image(dl, shirts[sheet], add(origin, -7, -21), ImVec2(128, 102), primary, uv0, uv1);

        if (captureTarget) { auto p = add(origin, 35, 220); dl->AddRectFilled(p, add(p, 330, 112), IM_COL32(16, 18, 22, 245), 9); image(dl, asset_heading_0_png, add(p, 10, 8), ImVec2(310, 39)); text(dl, "Press a key", add(p, 10, 59), 310, 32, 22, ImVec4(1, 1, 1, 1), 1); }
        ImGui::End();

        if (popupColor) { ImGui::OpenPopup("##vcolor"); popupColor = false; }
        if (ImGui::BeginPopup("##vcolor")) {
            ImGui::TextUnformatted(editName.c_str());
            if (editColor) ImGui::ColorPicker3("##p", &editColor->x, ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoAlpha);
            else if (editColorU) { ImVec4 c = ImGui::ColorConvertU32ToFloat4(*editColorU); if (ImGui::ColorPicker4("##p", &c.x, ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar)) *editColorU = ImGui::ColorConvertFloat4ToU32(c); }
            if (ImGui::Button("Close", ImVec2(224, 25))) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        if (popupCfgName) { ImGui::OpenPopup("##vcfgname"); popupCfgName = false; }
        if (ImGui::BeginPopupModal("##vcfgname", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextUnformatted("Config name");
            if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
            bool enter = ImGui::InputText("##n", cfgName, sizeof cfgName, ImGuiInputTextFlags_EnterReturnsTrue);
            if (ImGui::Button("Create") || enter) {
                std::string n = cleanName(cfgName);
                if (n.empty()) status = "Enter a name";
                else if (saveConfig(n)) { refreshConfigs(); cfgSel = n; notify("Created " + n + ".ini"); ImGui::CloseCurrentPopup(); }
                else status = "Cannot write config";
            }
            ImGui::SameLine(); if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }

    // Always-on HUD: watermark, keybind list, notification toast. Draws even when the menu is closed.
        inline void RenderHud(ImDrawList* dl, int sw, int sh, float fps)
    {
        if (!ensureLoaded()) return;
        auto& io = ImGui::GetIO();
        float y = 10;
        if (watermark) {
            char b[64]; snprintf(b, sizeof b, "violet.lol  |  %.0f fps", fps);
            float w = textWidth(b, 20) + 24;
            dl->AddRectFilled(ImVec2(10, y), ImVec2(10 + w, y + 30), IM_COL32(16, 18, 22, 200), 6);
            dl->AddRectFilled(ImVec2(10, y), ImVec2(10 + w, y + 3), rgba(primary), 6, ImDrawFlags_RoundCornersTop);
            text(dl, b, ImVec2(22, y + 2), w - 24, 28, 20);
            y += 38;
        }
        if (keybindList) {
            struct K { const char* n; int vk; bool on; } ks[] = {
                { "Aimbot", Menu::g_aimKeyVk, aim::enabled() }, { "Freecam", Menu::g_freecamKeyVk, freecam::enabled() },
                { "Fly", g_flyKeyVk, misc::fly_on.load() }, { "Noclip", 0, misc::noclip_on.load() },
            };
            float h = 30 + 26.f * 4;
            // drag by the panel while the menu is open (overlay is click-through otherwise)
            if (Overlay::GetOverlayWindow() && wasOpenHud) {
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && ImGui::IsMouseHoveringRect(kbPos, add(kbPos, 200, h), false)) kbDragging = true;
                if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) kbDragging = false;
                if (kbDragging) { kbPos.x = std::clamp(kbPos.x + io.MouseDelta.x, 0.f, sw - 200.f); kbPos.y = std::clamp(kbPos.y + io.MouseDelta.y, 0.f, sh - h); }
            } else kbDragging = false;
            float x = kbPos.x; y = kbPos.y;
            dl->AddRectFilled(ImVec2(x, y), ImVec2(x + 200, y + h), IM_COL32(16, 18, 22, 200), 6);
            dl->AddRectFilled(ImVec2(x, y), ImVec2(x + 200, y + 3), rgba(primary), 6, ImDrawFlags_RoundCornersTop);
            text(dl, "Keybinds", ImVec2(x + 10, y + 2), 180, 28, 20, ImVec4(1, 1, 1, 1), 0, true);
            for (int i = 0; i < 4; i++) {
                float ry = y + 30 + i * 26.f;
                text(dl, ks[i].n, ImVec2(x + 10, ry), 90, 26, 18, ks[i].on ? primary : ImVec4(.7f, .7f, .7f, 1));
                text(dl, "[" + keyName(ks[i].vk) + "]", ImVec2(x + 100, ry), 90, 26, 18, ImVec4(1, 1, 1, 1), 2);
            }
        }
        if (toastT > 0) {
            toastT -= io.DeltaTime; float a = std::min(1.f, toastT * 3);
            float w = textWidth(toastText, 22) + 28; ImVec2 p((sw - w) / 2, sh - 90.f);
            dl->AddRectFilled(p, add(p, w, 36), IM_COL32(16, 18, 22, (int)(220 * a)), 8);
            dl->AddRectFilled(p, add(p, 4, 36), rgba(primary, a), 8, ImDrawFlags_RoundCornersLeft);
            text(dl, toastText, add(p, 14, 0), w - 20, 36, 22, ImVec4(1, 1, 1, a));
        }
    }
}