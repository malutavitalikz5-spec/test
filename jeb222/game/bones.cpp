#include <core/pch.hpp>
#include <core/memory.hpp>
#include <game/addresses.hpp>
#include <game/systems.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace systems
{
    bones::data bones::get(std::uintptr_t entity, std::uint32_t bone_id)
    {
        data result{};

        int count = 0;
        const auto cache = this->get_bone_cache(entity, &count);

        if (!cache || count <= 0)
            return result;

        if (bone_id >= static_cast<std::uint32_t>(count))
            return result;

        const auto offset =
            static_cast<std::size_t>(bone_id) * sizeof(data);

        result = memory::read<data>(cache + offset);

        return result;
    }

    std::array<bones::data, 128> bones::get_skeleton(std::uintptr_t entity)
    {
        static constexpr std::array<std::uint32_t, 21> k_bones
        {
            cstypes::bone_ids::pelvis,
            cstypes::bone_ids::spine_0,
            cstypes::bone_ids::spine_1,
            cstypes::bone_ids::spine_2,
            cstypes::bone_ids::neck,
            cstypes::bone_ids::head,
            cstypes::bone_ids::left_clavicle,
            cstypes::bone_ids::left_shoulder,
            cstypes::bone_ids::left_elbow,
            cstypes::bone_ids::left_hand,
            cstypes::bone_ids::right_clavicle,
            cstypes::bone_ids::right_shoulder,
            cstypes::bone_ids::right_elbow,
            cstypes::bone_ids::right_hand,
            cstypes::bone_ids::left_hip,
            cstypes::bone_ids::left_knee,
            cstypes::bone_ids::left_foot,
            cstypes::bone_ids::right_hip,
            cstypes::bone_ids::right_knee,
            cstypes::bone_ids::right_foot,
            cstypes::bone_ids::chest
        };

        std::array<data, 128> skeleton{};

        int count = 0;
        const auto cache = this->get_bone_cache(entity, &count);

        if (!cache || count <= 0)
            return skeleton;

        for (const auto bone_id : k_bones)
        {
            if (bone_id >= static_cast<std::uint32_t>(count))
                continue;

            if (bone_id >= skeleton.size())
                continue;

            const auto offset =
                static_cast<std::size_t>(bone_id) * sizeof(data);

            skeleton[bone_id] = memory::read<data>(cache + offset);
        }

        return skeleton;
    }

    std::uintptr_t bones::get_bone_cache(
        std::uintptr_t entity,
        int* out_count)
    {
        if (!entity)
            return 0;

        const auto game_scene_node = memory::read<std::uintptr_t>(
            entity + SCHEMA("C_BaseEntity", "m_pGameSceneNode"_hash)
        );

        if (!game_scene_node)
            return 0;

        const auto model_state =
            game_scene_node +
            SCHEMA("CSkeletonInstance", "m_modelState"_hash);

        const auto bone_cache = memory::read<std::uintptr_t>(
            model_state + 0x80
        );

        if (!bone_cache)
            return 0;

        if (out_count)
        {
            const auto raw_count = memory::read<int>(
                model_state + 0x8c
            );

            *out_count = std::clamp(raw_count, 0, 128);
        }

        return bone_cache;
    }
}