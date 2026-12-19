#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "memory.h"

namespace rbx
{
    struct vector3 final
    {
        float x{ 0.0f };
        float y{ 0.0f };
        float z{ 0.0f };
    };

    struct instance final
    {
        std::uint64_t address{ 0 };

        explicit operator bool() const { return valid_addr(address); }
    };

    std::vector<instance> get_children(instance node);
    instance find_child(instance parent, std::string_view name);
    std::string get_name(instance node);
    std::string get_class_name(instance node);
    instance find_child_of_class(instance parent, std::string_view class_name);

    instance get_primitive_owner(instance part);
    vector3 get_part_position(instance part);
    vector3 get_part_size(instance part);
}
