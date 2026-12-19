#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "rbx.h"

namespace cache
{
    struct entity final
    {
        std::uint64_t address{ 0 };
        std::uint64_t character{ 0 };
        std::uint64_t humanoid{ 0 };
        std::uint64_t root_prim{ 0 };

        std::string name;
        rbx::vector3 position{};
        rbx::vector3 bounds_min{};
        rbx::vector3 bounds_max{};
        rbx::vector3 corners[8]{};
        rbx::vector3 head{};
        rbx::vector3 torso{};
        rbx::vector3 leg_left{};
        rbx::vector3 leg_right{};
        // R15 extra bones for skeleton
        rbx::vector3 upper_torso{};
        rbx::vector3 lower_torso{};
        rbx::vector3 left_upper_arm{};
        rbx::vector3 left_lower_arm{};
        rbx::vector3 left_hand{};
        rbx::vector3 right_upper_arm{};
        rbx::vector3 right_lower_arm{};
        rbx::vector3 right_hand{};
        rbx::vector3 left_upper_leg{};
        rbx::vector3 left_lower_leg{};
        rbx::vector3 left_foot{};
        rbx::vector3 right_upper_leg{};
        rbx::vector3 right_lower_leg{};
        rbx::vector3 right_foot{};
        bool is_r15{ false };
        bool has_parts{ false };
        float health{ 0.0f };
        float max_health{ 0.0f };
        float distance{ 0.0f };

        bool is_local{ false };
        bool has_character{ false };
        bool has_bounds{ false };
    };

    struct snapshot final
    {
        bool ready{ false };
        std::string status{ "waiting for RobloxPlayerBeta.exe" };
        std::uint64_t datamodel{ 0 };
        std::uint64_t workspace{ 0 };
        std::uint64_t camera{ 0 };
        std::uint64_t sequence{ 0 };

        bool has_view{ false };
        float view[16]{};
        float view_width{ 0.0f };
        float view_height{ 0.0f };

        entity local{};
        std::vector<entity> players;
    };

    std::shared_ptr<const snapshot> get();

    bool game_focused();

    bool capture_ui_foreground();

    bool read_view(float (&view)[16], float& width, float& height);

    void start();
    void stop();
}
