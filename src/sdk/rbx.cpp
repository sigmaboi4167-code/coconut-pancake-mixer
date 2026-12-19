#include "rbx.h"
#include "offsets.h"

namespace rbx
{
    std::vector<instance> get_children(instance node)
    {
        std::vector<instance> out;

        if (!node)
            return out;

        const std::uint64_t container = mem.read<std::uint64_t>(node.address + off::instance::children_start);
        if (!valid_addr(container))
            return out;

        const std::uint64_t begin = mem.read<std::uint64_t>(container);
        const std::uint64_t end = mem.read<std::uint64_t>(container + off::instance::children_end);

        if (!valid_addr(begin) || end <= begin)
            return out;

        constexpr std::uint64_t stride = 16;
        constexpr std::uint64_t max_children = 4096;

        const std::uint64_t bytes = end - begin;
        if (bytes % stride != 0 || bytes / stride > max_children)
            return out;

        out.reserve(static_cast<std::size_t>(bytes / stride));

        for (std::uint64_t slot = begin; slot < end; slot += stride)
        {
            const std::uint64_t child = mem.read<std::uint64_t>(slot);
            if (valid_addr(child))
                out.push_back(instance{ child });
        }

        return out;
    }

    std::string get_name(instance node)
    {
        if (!node)
            return {};

        const std::uint64_t container = mem.read<std::uint64_t>(node.address + off::instance::name);
        if (!valid_addr(container))
            return {};

        // Roblox NameContainer: std::string lives at +0x8 inside the structure
        return mem.read_string(container + 0x8);
    }

    instance find_child(instance parent, std::string_view name)
    {
        for (const instance& child : get_children(parent))
        {
            if (get_name(child) == name)
                return child;
        }

        return {};
    }

    std::string get_class_name(instance node)
    {
        if (!node)
            return {};

        const std::uint64_t descriptor = mem.read<std::uint64_t>(node.address + off::instance::class_descriptor);
        if (!valid_addr(descriptor))
            return {};

        const std::uint64_t container = mem.read<std::uint64_t>(descriptor + off::instance::class_name);
        if (!valid_addr(container))
            return {};

        return mem.read_string(container);
    }

    // games can rename services/instances; ClassName can't be changed by scripts
    instance find_child_of_class(instance parent, std::string_view class_name)
    {
        for (const instance& child : get_children(parent))
        {
            if (get_class_name(child) == class_name)
                return child;
        }

        return {};
    }

    instance get_primitive_owner(instance part)
    {
        if (!part)
            return {};

        return instance{ mem.read<std::uint64_t>(part.address + off::basepart::primitive) };
    }

    vector3 get_part_position(instance part)
    {
        const instance prim = get_primitive_owner(part);
        if (!prim)
            return {};

        return mem.read<vector3>(prim.address + off::primitive::position);
    }

    vector3 get_part_size(instance part)
    {
        const instance prim = get_primitive_owner(part);
        if (!prim)
            return {};

        return mem.read<vector3>(prim.address + off::primitive::size);
    }
}
