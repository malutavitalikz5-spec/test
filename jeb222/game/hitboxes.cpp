#include <core/pch.hpp>
#include <core/memory.hpp>
#include <game/addresses.hpp>
#include <core/logging.hpp>

#include <game/systems.hpp>
#include <game/cstypes.hpp>

namespace systems {

    namespace {

        // every pointer pulled out of game memory is treated as untrusted: an invalid handle
        // (e.g. 0xFFFFFFFFFFFFFFFF "no model") must not be dereferenced. safe_read keeps a stale
        // or sentinel pointer from faulting the worker thread mid-scan.
        template <typename T>
        [[nodiscard]] inline T read_or( std::uintptr_t address, T fallback )
        {
            if ( !memory::is_valid_address( address ) )
            {
                return fallback;
            }

            return memory::safe_read<T>( address ).value_or( fallback );
        }

        [[nodiscard]] inline bool valid_ptr( std::uintptr_t address )
        {
            return memory::is_valid_address( address );
        }

    }

    hitboxes::set hitboxes::query( std::uintptr_t game_scene_node, bool seh )
    {
        ( void )seh;
        set result{};

        if ( !valid_ptr( game_scene_node ) )
        {
            return result;
        }

        auto model_handle = read_or<std::uintptr_t>( game_scene_node + 0x1E0, 0 );
        if ( !valid_ptr( model_handle ) )
        {
            model_handle = read_or<std::uintptr_t>( game_scene_node + 0x210, 0 );
        }

        if ( !valid_ptr( model_handle ) )
        {
            return result;
        }

        const auto cmodel = read_or<std::uintptr_t>( model_handle, 0 );
        if ( !valid_ptr( cmodel ) )
        {
            return result;
        }

        const auto render_mesh_array = read_or<std::uintptr_t>( cmodel + 0x78, 0 );
        if ( !valid_ptr( render_mesh_array ) )
        {
            return result;
        }

        const auto render_meshes = read_or<std::uintptr_t>( render_mesh_array, 0 );
        if ( !valid_ptr( render_meshes ) )
        {
            return result;
        }

        std::uintptr_t hitbox_set{};

        const auto set_count = read_or<int>( render_meshes + 0x174, 0 );
        if ( set_count > 0 && set_count <= 32 )
        {
            const auto storage_flags = read_or<std::uint32_t>( render_meshes + 0x164, 0 );
            hitbox_set = ( storage_flags & 0x7fffffff )
                ? read_or<std::uintptr_t>( render_meshes + 0x168, 0 )
                : render_meshes + 0x168;
        }

        if ( !valid_ptr( hitbox_set ) )
        {
            hitbox_set = read_or<std::uintptr_t>( render_meshes + 0x150, 0 );
        }

        if ( !valid_ptr( hitbox_set ) )
        {
            return result;
        }

        const auto count = read_or<int>( hitbox_set + 0x28, 0 );
        if ( count <= 0 || count > 20 )
        {
            return result;
        }

        const auto array_ptr = read_or<std::uintptr_t>( hitbox_set + 0x30, 0 );
        if ( !valid_ptr( array_ptr ) )
        {
            return result;
        }

        const auto remap_count = read_or<int>( cmodel + 0x220, 0 );
        const auto remap_table = read_or<std::uintptr_t>( cmodel + 0x228, 0 );
        const auto mesh_a = read_or<std::uintptr_t>( cmodel + 0x240, 0 );
        const auto mesh_b = read_or<std::uintptr_t>( cmodel + 0x2F0, 0 );

        constexpr auto k_hitbox_stride{ 0x70 };

        for ( auto i = 0; i < count && result.count < static_cast< int >( result.entries.size( ) ); ++i )
        {
            const auto base = array_ptr + static_cast< std::size_t >( i ) * k_hitbox_stride;

            auto bone = -1;

            if ( valid_ptr( remap_table ) && valid_ptr( mesh_a ) && valid_ptr( mesh_b ) && remap_count > 0 )
            {
                const auto hb_idx = read_or<std::uint16_t>( base + 0x48, 0 );
                const auto ofs_a = read_or<std::uint16_t>( mesh_a, 0 );
                const auto ofs_b = read_or<std::uint16_t>( mesh_b, 0 );
                const auto slot = static_cast< std::size_t >( hb_idx + ofs_a + ofs_b );

                if ( slot < static_cast< std::size_t >( remap_count ) )
                {
                    bone = read_or<std::int16_t>( remap_table + 2 * slot, -1 );
                }
            }

            if ( bone < 0 )
            {
                continue;
            }

            const auto radius = read_or<float>( base + 0x30, 0.0f );
            if ( radius < 0.0f || radius > 100.0f )
            {
                continue;
            }

            auto& hb = result.entries[ result.count++ ];
            hb.index = i;
            hb.bone = bone;
            hb.mins = read_or<math::vector3>( base + 0x18, math::vector3{} );
            hb.maxs = read_or<math::vector3>( base + 0x24, math::vector3{} );
            hb.radius = radius;
            hb.shape_type = read_or<std::uint8_t>( base + 0x3C, 0 );
            hb.translation_only = read_or<std::uint8_t>( base + 0x3D, 0 ) != 0;
        }

        return result;
    }

	int hitboxes::hitgroup_from_hitbox( int hitbox )
	{
		switch ( hitbox )
		{
		case 0:  return 1;
		case 1:  return 8;
		case 2:  return 3;
		case 3:  return 3;
		case 4:  return 2;
		case 5:  return 2;
		case 6:  return 2;
		case 7:  return 7;
		case 8:  return 6;
		case 9:  return 7;
		case 10: return 6;
		case 11: return 7;
		case 12: return 6;
		case 13: return 5;
		case 14: return 4;
		case 15: return 5;
		case 16: return 5;
		case 17: return 4;
		case 18: return 4;
		default: return 0;
		}
	}

	int hitboxes::hitgroup_from_bone( int bone )
	{
		using namespace cstypes::bone_ids;

		switch ( bone )
		{
		case head: return 1;
		case spine_0:
		case spine_1:
		case spine_2:
		case neck:
		case chest: return 2;
		case pelvis: return 3;
		case left_clavicle:
		case left_shoulder:
		case left_elbow:
		case left_hand: return 4;
		case right_clavicle:
		case right_shoulder:
		case right_elbow:
		case right_hand: return 5;
		case left_hip:
		case left_knee:
		case left_foot: return 6;
		case right_hip:
		case right_knee:
		case right_foot: return 7;
		default: return 0;
		}
	}

	const char* hitboxes::hitgroup_to_name( int hitgroup )
	{
		constexpr const char* k_names[ ]{ "body", "head", "chest", "stomach", "left arm", "right arm", "left leg", "right leg", "neck" };
		return hitgroup < 9 ? k_names[ hitgroup ] : "body";
	}

}
