#include "cache.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <mutex>
#include <thread>

#include "memory.h"
#include "offsets.h"
#include "native_chams.h"
#include "mesh/mesh_chams.h"

namespace
{
    std::mutex publish_mtx;
    std::shared_ptr<const cache::snapshot> published{ std::make_shared<cache::snapshot>() };

    std::atomic<bool> running{ false };
    std::thread worker;

    constexpr std::size_t max_players = 256;

    rbx::instance find_root_part(rbx::instance character, rbx::instance humanoid)
    {

        for (const char* candidate : { "HumanoidRootPart", "Torso", "Head" })
        {
            const rbx::instance part = rbx::find_child(character, candidate);
            if (part)
                return part;
        }

        if (humanoid)
            return rbx::instance{ mem.read<std::uint64_t>(humanoid.address + off::humanoid::humanoid_root_part) };

        return {};
    }

    void compute_bounds(cache::entity& e, rbx::instance character)
    {
        rbx::vector3 mn{ 1.0e9f, 1.0e9f, 1.0e9f };
        rbx::vector3 mx{ -1.0e9f, -1.0e9f, -1.0e9f };
        int parts = 0;

        for (const rbx::instance& child : rbx::get_children(character))
        {
            const rbx::vector3 size = rbx::get_part_size(child);
            if (size.x <= 0.2f || size.x > 24.0f ||
                size.y <= 0.2f || size.y > 24.0f ||
                size.z <= 0.2f || size.z > 24.0f)
                continue;

            const rbx::vector3 pos = rbx::get_part_position(child);
            if (pos.x == 0.0f && pos.y == 0.0f && pos.z == 0.0f)
                continue;

            mn.x = std::min(mn.x, pos.x - size.x * 0.5f);
            mn.y = std::min(mn.y, pos.y - size.y * 0.5f);
            mn.z = std::min(mn.z, pos.z - size.z * 0.5f);
            mx.x = std::max(mx.x, pos.x + size.x * 0.5f);
            mx.y = std::max(mx.y, pos.y + size.y * 0.5f);
            mx.z = std::max(mx.z, pos.z + size.z * 0.5f);
            ++parts;
        }

        if (parts < 1)
            return;

        const float dx = mx.x - mn.x;
        const float dy = mx.y - mn.y;
        const float dz = mx.z - mn.z;
        if (dy < 1.0f || dy > 20.0f || dx > 25.0f || dz > 25.0f)
            return;

        e.bounds_min = mn;
        e.bounds_max = mx;
        e.has_bounds = true;

        int i = 0;
        for (int xi = 0; xi < 2; ++xi)
            for (int yi = 0; yi < 2; ++yi)
                for (int zi = 0; zi < 2; ++zi)
                    e.corners[i++] = { xi ? mx.x : mn.x, yi ? mx.y : mn.y, zi ? mx.z : mn.z };
    }

    bool read_character(cache::entity& e)
    {
        const rbx::instance character{ mem.read<std::uint64_t>(e.address + off::player::model_instance) };
        if (!character)
            return false;

        e.character = character.address;
        e.has_character = true;

        const rbx::instance humanoid = rbx::find_child_of_class(character, "Humanoid");
        if (!humanoid)
            return false;

        e.humanoid = humanoid.address;

        const rbx::instance root = find_root_part(character, humanoid);
        if (!root)
            return false;

        e.health = mem.read<float>(humanoid.address + off::humanoid::health);
        e.max_health = mem.read<float>(humanoid.address + off::humanoid::max_health);
        e.position = rbx::get_part_position(root);
        e.root_prim = rbx::get_primitive_owner(root).address;

        compute_bounds(e, character);

        {
            const rbx::instance head = rbx::find_child(character, "Head");
            if (head)
                e.head = rbx::get_part_position(head);

            rbx::instance upper_torso = rbx::find_child(character, "UpperTorso");
            e.is_r15 = upper_torso.address != 0;

            if (e.is_r15)
            {
                e.upper_torso = rbx::get_part_position(upper_torso);
                e.torso = e.upper_torso;

                auto fc = [&](const char* n) -> rbx::vector3 {
                    rbx::instance p = rbx::find_child(character, n);
                    return p ? rbx::get_part_position(p) : rbx::vector3{};
                };
                e.lower_torso     = fc("LowerTorso");
                e.left_upper_arm  = fc("LeftUpperArm");
                e.left_lower_arm  = fc("LeftLowerArm");
                e.left_hand       = fc("LeftHand");
                e.right_upper_arm = fc("RightUpperArm");
                e.right_lower_arm = fc("RightLowerArm");
                e.right_hand      = fc("RightHand");
                e.left_upper_leg  = fc("LeftUpperLeg");
                e.left_lower_leg  = fc("LeftLowerLeg");
                e.left_foot       = fc("LeftFoot");
                e.right_upper_leg = fc("RightUpperLeg");
                e.right_lower_leg = fc("RightLowerLeg");
                e.right_foot      = fc("RightFoot");
                e.leg_left  = e.left_lower_leg;
                e.leg_right = e.right_lower_leg;
            }
            else
            {
                rbx::instance torso = rbx::find_child(character, "Torso");
                if (torso)
                    e.torso = rbx::get_part_position(torso);

                rbx::instance leg_l = rbx::find_child(character, "Left Leg");
                if (leg_l)
                    e.leg_left = rbx::get_part_position(leg_l);

                rbx::instance leg_r = rbx::find_child(character, "Right Leg");
                if (leg_r)
                    e.leg_right = rbx::get_part_position(leg_r);
            }

            e.has_parts = (e.head.x != 0.0f || e.head.y != 0.0f || e.head.z != 0.0f);
        }

        return true;
    }

    void publish(std::shared_ptr<cache::snapshot> snap)
    {
        std::lock_guard lock(publish_mtx);
        published = std::move(snap);
    }

    void tick()
    {
        auto snap = std::make_shared<cache::snapshot>();
        snap->sequence = cache::get()->sequence + 1;

        if (!mem.attached() && !mem.attach(L"RobloxPlayerBeta.exe"))
        {
            snap->status = "waiting for RobloxPlayerBeta.exe";
            publish(std::move(snap));
            return;
        }

        const std::uint64_t base = mem.base();
        const std::uint64_t fake_addr = base + off::fake_datamodel::pointer;
        const std::uint64_t fake = mem.read<std::uint64_t>(fake_addr);
        const std::uint64_t datamodel = valid_addr(fake)
            ? mem.read<std::uint64_t>(fake + off::fake_datamodel::real_datamodel)
            : 0;

        if (!valid_addr(datamodel))
        {
            char buf[256];
            snprintf(buf, sizeof(buf),
                "dm not ready | base=0x%llX fake_addr=0x%llX fake=0x%llX dm=0x%llX",
                (unsigned long long)base, (unsigned long long)fake_addr,
                (unsigned long long)fake, (unsigned long long)datamodel);
            snap->status = buf;
            publish(std::move(snap));
            return;
        }

        snap->datamodel = datamodel;

        {
            const rbx::instance workspace = rbx::find_child_of_class(rbx::instance{ datamodel }, "Workspace");
            if (workspace)
            {
                snap->workspace = workspace.address;
                snap->camera = mem.read<std::uint64_t>(workspace.address + off::workspace::current_camera);
            }
        }

        const std::uint64_t ve = mem.read<std::uint64_t>(mem.base() + off::visual_engine::pointer);
        if (valid_addr(ve))
        {
            struct dims_t final { float x, y; };

            mem.read_raw(ve + off::visual_engine::view_matrix, snap->view, sizeof(snap->view));

            dims_t dims{};
            mem.read_raw(ve + off::visual_engine::dimensions, &dims, sizeof(dims));

            if (dims.x > 16.0f && dims.y > 16.0f)
            {
                snap->view_width = dims.x;
                snap->view_height = dims.y;
                snap->has_view = true;
            }
        }

        const rbx::instance players = rbx::find_child_of_class(rbx::instance{ datamodel }, "Players");
        if (!players)
        {
            // diagnostic: show the datamodel name and first children so a wrong offset or a non-game datamodel is obvious
            const auto kids = rbx::get_children(rbx::instance{ datamodel });
            std::string seen;
            for (std::size_t i = 0; i < kids.size() && i < 8; ++i) seen += rbx::get_name(kids[i]) + "/" + rbx::get_class_name(kids[i]) + ",";
            snap->status = "datamodel up, no Players service (dm=\"" + rbx::get_name(rbx::instance{ datamodel }) + "\" children=" + std::to_string(kids.size()) + ": " + seen + ")";
            publish(std::move(snap));
            return;
        }

        const std::uint64_t local_address = mem.read<std::uint64_t>(players.address + off::players::local_player);

        snap->players.reserve(32);

        for (const rbx::instance& player : rbx::get_children(players))
        {
            if (snap->players.size() >= max_players)
                break;

            cache::entity e;
            e.address = player.address;
            e.name = rbx::get_name(player);

            if (e.name.empty())
                continue;

            e.is_local = player.address == local_address;
            read_character(e);

            snap->players.push_back(std::move(e));
        }

        if (snap->players.empty())
        {
            snap->status = "no players cached yet";
            publish(std::move(snap));
            return;
        }

        auto local_it = std::find_if(snap->players.begin(), snap->players.end(),
                                     [](const cache::entity& e) { return e.is_local; });

        if (local_it != snap->players.end())
        {
            snap->local = *local_it;

            for (cache::entity& e : snap->players)
            {
                if (e.is_local || !e.has_character || !snap->local.has_character)
                    continue;

                const float dx = e.position.x - snap->local.position.x;
                const float dy = e.position.y - snap->local.position.y;
                const float dz = e.position.z - snap->local.position.z;
                e.distance = std::sqrt(dx * dx + dy * dy + dz * dz);
            }

            std::stable_sort(snap->players.begin(), snap->players.end(),
                             [](const cache::entity& a, const cache::entity& b)
                             {
                                 if (a.is_local != b.is_local)
                                     return a.is_local;
                                 return a.distance < b.distance;
                             });
        }

        snap->ready = true;
        snap->status = "ok";

        publish(std::move(snap));
    }

    void run()
    {
        while (running.load(std::memory_order_relaxed))
        {
            __try { tick(); } __except (EXCEPTION_EXECUTE_HANDLER) {}
            __try { native_chams::tick(); } __except (EXCEPTION_EXECUTE_HANDLER) {}
            __try { mesh_chams::tick(); } __except (EXCEPTION_EXECUTE_HANDLER) {}
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }

        mem.detach();
    }
}

namespace cache
{
    std::shared_ptr<const snapshot> get()
    {
        std::lock_guard lock(publish_mtx);
        return published;
    }

    bool capture_ui_foreground()
    {
        const HWND foreground = GetForegroundWindow();
        if (!foreground)
            return false;

        DWORD pid = 0;
        GetWindowThreadProcessId(foreground, &pid);
        if (!pid)
            return false;

        HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!proc)
            return false;

        wchar_t path[MAX_PATH]{};
        DWORD size = MAX_PATH;
        const bool ok = QueryFullProcessImageNameW(proc, 0, path, &size) != 0;
        CloseHandle(proc);

        if (!ok)
            return false;

        std::wstring exe(path);
        const std::size_t cut = exe.find_last_of(L"\\/");
        if (cut != std::wstring::npos)
            exe.erase(0, cut + 1);

        for (wchar_t& c : exe)
            if (c >= L'A' && c <= L'Z')
                c = static_cast<wchar_t>(c - L'A' + L'a');

        return exe == L"snippingtool.exe"
            || exe == L"screensketch.exe"
            || exe == L"screenclippinghost.exe"
            || exe == L"gamebar.exe";
    }

    bool game_focused()
    {
        const std::uint32_t game_pid = mem.pid();
        if (!game_pid)
            return false;

        const HWND foreground = GetForegroundWindow();
        if (!foreground)
            return false;

        DWORD foreground_pid = 0;
        GetWindowThreadProcessId(foreground, &foreground_pid);

        if (foreground_pid == game_pid || foreground_pid == GetCurrentProcessId())
            return true;

        return capture_ui_foreground();
    }

    bool read_view(float (&view)[16], float& width, float& height)
    {
        if (!mem.attached())
            return false;

        const std::uint64_t ve = mem.read<std::uint64_t>(mem.base() + off::visual_engine::pointer);
        if (!valid_addr(ve))
            return false;

        struct dims_t final { float x, y; };
        dims_t dims{};

        if (!mem.read_raw(ve + off::visual_engine::view_matrix, view, sizeof(view)))
            return false;
        if (!mem.read_raw(ve + off::visual_engine::dimensions, &dims, sizeof(dims)))
            return false;

        if (dims.x < 16.0f || dims.y < 16.0f)
            return false;

        width = dims.x;
        height = dims.y;
        return true;
    }

    void start()
    {
        if (running.exchange(true))
            return;

        worker = std::thread(run);
    }

    void stop()
    {
        if (!running.exchange(false))
            return;

        if (worker.joinable())
            worker.join();
    }
}
