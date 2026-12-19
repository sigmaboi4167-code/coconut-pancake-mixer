#include "mesh_cache.h"
#include "../../core/memory.h"
#include "../../sdk/offsets.h"
#include "../../sdk/rbx.h"
#include <windows.h>
#include <cmath>

extern process_memory mem;

namespace mesh_chams {
namespace {

bool valid_addr(std::uint64_t a) { return a > 0x10000 && a < 0x7FFFFFFFFFFF; }

std::uint64_t find_mesh_content_provider()
{
    std::uint64_t fake = mem.read<std::uint64_t>(mem.base() + off::fake_datamodel::pointer);
    if (!valid_addr(fake)) return 0;
    std::uint64_t dm = mem.read<std::uint64_t>(fake + off::fake_datamodel::real_datamodel);
    if (!valid_addr(dm)) return 0;
    auto children = rbx::get_children(rbx::instance{dm});
    for (auto& c : children) {
        if (rbx::get_class_name(c) == "MeshContentProvider")
            return c.address;
    }
    return 0;
}

bool looks_like_mesh_data(std::uint64_t md, int& vtx_count, int& fac_count,
                          std::uint64_t& vtx_start, std::uint64_t& fac_start)
{
    if (!valid_addr(md)) return false;
    vtx_start = mem.read<std::uint64_t>(md + off::mesh_data::vertex_start);
    auto vtx_end = mem.read<std::uint64_t>(md + off::mesh_data::vertex_end);
    fac_start = mem.read<std::uint64_t>(md + off::mesh_data::face_start);
    auto fac_end = mem.read<std::uint64_t>(md + off::mesh_data::face_end);

    vtx_count = (vtx_end > vtx_start) ? (int)((vtx_end - vtx_start) / sizeof(MeshVertex)) : 0;
    fac_count = (fac_end > fac_start) ? (int)((fac_end - fac_start) / sizeof(MeshFace)) : 0;

    return vtx_count > 0 && vtx_count < 50000 &&
           fac_count > 0 && fac_count < 100000 &&
           valid_addr(vtx_start) && valid_addr(fac_start);
}

void collect_keys(const std::string& raw, const std::string& cleaned, std::vector<std::string>& keys)
{
    auto add = [&](const std::string& k) {
        if (k.empty()) return;
        for (const auto& e : keys)
            if (e == k) return;
        keys.push_back(k);
    };
    add(cleaned);
    add(raw);
    if (raw.rfind("rbxasset://", 0) == 0)   add(raw.substr(11));
    if (raw.rfind("rbxassetid://", 0) == 0)  add(raw.substr(13));
}

} // anon

std::string clean_asset_id(const std::string& raw)
{
    if (raw.empty() || raw == "Unknown") return {};
    if (raw.rfind("rbxassetid://", 0) == 0) return raw.substr(13);
    auto q = raw.find("?id=");
    if (q != std::string::npos && q + 4 < raw.size()) {
        std::string id = raw.substr(q + 4);
        auto end = id.find_first_of("& \n\r\t");
        if (end != std::string::npos) id.resize(end);
        return id;
    }
    auto pos = raw.find_last_of("=/");
    if (pos != std::string::npos && pos + 1 < raw.size()) return raw.substr(pos + 1);
    return raw;
}

MeshCache& MeshCache::get()
{
    static MeshCache inst;
    return inst;
}

void MeshCache::refresh(bool force)
{
    const ULONGLONG now = GetTickCount64();
    if (last_refresh_) {
        const ULONGLONG gap = force ? 1000ull : 15000ull;
        if ((now - last_refresh_) < gap) return;
    }

    std::uint64_t mcp = find_mesh_content_provider();
    if (!valid_addr(mcp)) return;

    std::uint64_t cache_obj = mem.read<std::uint64_t>(mcp + off::mesh_content_provider::lru_holder);
    if (!valid_addr(cache_obj)) return;
    std::uint64_t lru = mem.read<std::uint64_t>(cache_obj + off::lru_holder::mem_enforced_lru_cache);
    if (!valid_addr(lru)) return;
    std::uint64_t sentinel = mem.read<std::uint64_t>(lru + off::mem_enforced_lru_cache::head);
    if (!valid_addr(sentinel)) return;
    std::uint64_t node = mem.read<std::uint64_t>(sentinel);
    if (!valid_addr(node) || node == sentinel) return;

    last_refresh_ = now;

    std::unordered_map<std::string, std::shared_ptr<CachedMesh>> temp;
    int max_nodes = 400;
    int consecutive_cached = 0;

    while (valid_addr(node) && node != sentinel && max_nodes-- > 0)
    {
        std::string raw_id = mem.read_string(node + off::lru_node::asset_id);
        std::string id = clean_asset_id(raw_id);

        if (!id.empty() && temp.find(id) == temp.end())
        {
            bool already_cached = false;
            std::shared_ptr<CachedMesh> existing;
            {
                std::lock_guard<std::mutex> lk(mtx_);
                auto it = cache_.find(id);
                if (it != cache_.end()) {
                    already_cached = true;
                    existing = it->second;
                }
            }

            if (already_cached) {
                std::vector<std::string> keys;
                collect_keys(raw_id, id, keys);
                for (const auto& k : keys) temp.emplace(k, existing);
                if (++consecutive_cached > 15) break;
                node = mem.read<std::uint64_t>(node);
                continue;
            }
            consecutive_cached = 0;

            std::uint64_t pointer = mem.read<std::uint64_t>(node + off::lru_node::cached_item);

            std::uint64_t mesh_data_addr = 0;
            int vtx_count = 0, fac_count = 0;
            std::uint64_t vtx_start = 0, fac_start = 0;

            if (valid_addr(pointer)) {
                mesh_data_addr = mem.read<std::uint64_t>(pointer + off::cached_item::file_mesh_data);
                if (!looks_like_mesh_data(mesh_data_addr, vtx_count, fac_count, vtx_start, fac_start)) {
                    if (looks_like_mesh_data(pointer, vtx_count, fac_count, vtx_start, fac_start))
                        mesh_data_addr = pointer;
                    else
                        mesh_data_addr = 0;
                }
            }

            if (mesh_data_addr && vtx_count > 0) {
                auto m = std::make_shared<CachedMesh>();
                m->asset_id = id;
                m->vertices.resize((std::size_t)vtx_count);
                m->faces.resize((std::size_t)fac_count);

                mem.read_raw(vtx_start, m->vertices.data(), (std::size_t)(vtx_count * sizeof(MeshVertex)));
                mem.read_raw(fac_start, m->faces.data(), (std::size_t)(fac_count * sizeof(MeshFace)));
                if (!std::isnan(m->vertices[0].pos[0])) {
                    std::vector<std::string> keys;
                    collect_keys(raw_id, id, keys);
                    for (const auto& k : keys) temp.emplace(k, m);
                }
            }
        }
        node = mem.read<std::uint64_t>(node);
    }

    std::lock_guard<std::mutex> lk(mtx_);
    for (auto& kv : temp)
        cache_[kv.first] = std::move(kv.second);
}

std::shared_ptr<const CachedMesh> MeshCache::find(const std::string& asset_id) const
{
    if (asset_id.empty() || asset_id == "Unknown") return nullptr;
    std::vector<std::string> keys;
    std::string cleaned = clean_asset_id(asset_id);
    collect_keys(asset_id, cleaned, keys);

    std::lock_guard<std::mutex> lk(mtx_);
    for (const auto& k : keys) {
        auto it = cache_.find(k);
        if (it != cache_.end() && it->second) return it->second;
    }
    return nullptr;
}

std::size_t MeshCache::count() const
{
    std::lock_guard<std::mutex> lk(mtx_);
    return cache_.size();
}

} // namespace mesh_chams
