#pragma once
#include <cstdint>

// roblox version-43c2aca1168645f1
namespace off
{
    namespace fake_datamodel
    {
        inline constexpr std::uint64_t pointer        = 0x940D470;
        inline constexpr std::uint64_t real_datamodel = 0x1f8;
    }

    namespace instance
    {
        inline constexpr std::uint64_t children_start = 0x70;
        inline constexpr std::uint64_t children_end   = 0x08;
        inline constexpr std::uint64_t name           = 0x68;
        inline constexpr std::uint64_t class_descriptor = 0x18;
        inline constexpr std::uint64_t class_name       = 0x08; // inside the class descriptor
    }

    namespace players
    {
        inline constexpr std::uint64_t local_player = 0x118;
    }

    namespace player
    {
        inline constexpr std::uint64_t model_instance = 0x2d0;
    }

    namespace humanoid
    {
        inline constexpr std::uint64_t health             = 0x184;
        inline constexpr std::uint64_t max_health         = 0x1a0;
        inline constexpr std::uint64_t humanoid_root_part = 0x460;
    }

    namespace basepart
    {
        inline constexpr std::uint64_t primitive = 0x178;
    }

    namespace primitive
    {
        inline constexpr std::uint64_t position = 0xd4;
        inline constexpr std::uint64_t size     = 0x1c4;
        inline constexpr std::uint64_t rotation = 0xb0;
        inline constexpr std::uint64_t flags    = 0x1be;
        inline constexpr std::uint64_t linear_velocity  = 0xe0;
        inline constexpr std::uint64_t angular_velocity = 0xec;
        inline constexpr std::uint64_t primitive_flags  = 0x1989; // byte with CanCollide etc
    }

    namespace visual_engine
    {
        inline constexpr std::uint64_t pointer     = 0x8E87778;
        inline constexpr std::uint64_t view_matrix = 0x1b0;
        inline constexpr std::uint64_t dimensions  = 0xb10;
    }

    namespace workspace
    {
        inline constexpr std::uint64_t current_camera = 0x4d0;
    }

    namespace camera
    {
        inline constexpr std::uint64_t cframe          = 0x18;
        inline constexpr std::uint64_t rotation        = 0xc0;
        inline constexpr std::uint64_t position        = 0xe4;
        inline constexpr std::uint64_t camera_subject  = 0xb0;
        inline constexpr std::uint64_t camera_type     = 0x120;
        inline constexpr std::uint64_t field_of_view   = 0x128;
        inline constexpr std::uint64_t viewport_int16  = 0x284;
        inline constexpr std::uint64_t viewport_size   = 0x2c4;
    }

    namespace world_root
    {
        inline constexpr std::uint64_t raycast_bound_desc = 0x8AD1530; // RVA from module base
        inline constexpr std::uint64_t raycast_bound_fn   = 0xB0;     // offset within desc
    }

    namespace primitive_flags
    {
        inline constexpr std::uint8_t anchored   = 0x2;
        inline constexpr std::uint8_t cancollide = 0x8;
    }

    namespace humanoid_walkspeed
    {
        inline constexpr std::uint64_t value = 0x1c8;
        inline constexpr std::uint64_t check = 0x39c;
    }

    namespace humanoid_jump
    {
        inline constexpr std::uint64_t jump_power    = 0x19c;
        inline constexpr std::uint64_t jump_height   = 0x198;
        inline constexpr std::uint64_t use_jump_power = 0x1d9;
        inline constexpr std::uint64_t hip_height    = 0x188;
        inline constexpr std::uint64_t seat_part     = 0xf0;
    }

    namespace instance_extra
    {
        inline constexpr std::uint64_t parent = 0x60;
    }

    namespace world
    {
        inline constexpr std::uint64_t workspace_world = 0x430;
        inline constexpr std::uint64_t gravity         = 0x298;
    }

    namespace basepart_extra
    {
        inline constexpr std::uint64_t cluster_node = 0x180;
    }

    namespace visual_engine_extra
    {
        inline constexpr std::uint64_t render_view  = 0xC50;
        inline constexpr std::uint64_t device_d3d11 = 0xD8;
    }

    namespace render_view
    {
        inline constexpr std::uint64_t device_d3d11    = 0x10;
        inline constexpr std::uint64_t visual_engine   = 0x20;
    }

    namespace device_d3d11_gfx
    {
        inline constexpr std::uint64_t vtable_rva          = 0x75B2840;
        inline constexpr std::uint64_t device_ptr          = 0x1D8;
        inline constexpr std::uint64_t context_ptr         = 0x198;
        inline constexpr std::uint64_t swap_chain_ptr      = 0x80;
        inline constexpr std::uint64_t context_obj         = 0x1F0;
        inline constexpr std::uint64_t context_obj_to_ctx  = 0x18;
    }

    namespace fast_cluster
    {
        inline constexpr std::uint64_t vtable_rva         = 0x7617588;
        inline constexpr std::uint64_t vtable_rva_sub     = 0x7617448;
        inline constexpr std::uint64_t subobject_offset   = 0x90;
        inline constexpr std::uint64_t entity_begin       = 0x48;
        inline constexpr std::uint64_t entity_end         = 0x50;
    }

    namespace fast_cluster_binding
    {
        inline constexpr std::uint64_t vtable_rva = 0x76183D0;
        inline constexpr std::uint64_t owner      = 0x60;
    }

    namespace fast_cluster_entity
    {
        inline constexpr std::uint64_t vtable_rva        = 0x76184B0;
        inline constexpr std::uint64_t material_ptr      = 0x20;
        inline constexpr std::uint64_t decal_material_ptr = 0x48;
    }

    namespace geometry_d3d11
    {
        inline constexpr std::uint64_t vtable_rva = 0x75B3020;
    }

    namespace fflags
    {
        inline constexpr std::uint64_t fast_cluster_occlusion = 0x86F19B0;
    }

    namespace mesh_part
    {
        inline constexpr std::uint64_t mesh_id = 0x300;
        inline constexpr std::uint64_t texture = 0x330;
    }

    namespace special_mesh
    {
        inline constexpr std::uint64_t mesh_id = 0xE8;
        inline constexpr std::uint64_t offset  = 0xA8;
        inline constexpr std::uint64_t scale   = 0xB4;
    }

    namespace character_mesh
    {
        inline constexpr std::uint64_t mesh_id = 0xE8;
    }

    namespace mesh_data
    {
        inline constexpr std::uint64_t vertex_start = 0x0;
        inline constexpr std::uint64_t vertex_end   = 0x8;
        inline constexpr std::uint64_t face_start   = 0x30;
        inline constexpr std::uint64_t face_end     = 0x38;
    }

    namespace mesh_content_provider
    {
        inline constexpr std::uint64_t lru_holder = 0xC8;
    }

    namespace lru_holder
    {
        inline constexpr std::uint64_t mem_enforced_lru_cache = 0x20;
    }

    namespace mem_enforced_lru_cache
    {
        inline constexpr std::uint64_t head = 0x8;
    }

    namespace lru_node
    {
        inline constexpr std::uint64_t asset_id    = 0x10;
        inline constexpr std::uint64_t cached_item = 0x40;
    }

    namespace cached_item
    {
        inline constexpr std::uint64_t file_mesh_data = 0x40;
    }

    namespace basepart_transparency
    {
        inline constexpr std::uint64_t value = 0x1C0;
    }
}
