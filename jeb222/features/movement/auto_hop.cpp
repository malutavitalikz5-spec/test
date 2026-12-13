#include <core/pch.hpp>
#include <core/memory.hpp>
#include <core/logging.hpp>
#include <game/systems.hpp>
#include <features/features.hpp>
#include <core/settings.hpp>

#include <features/movement/locomotion.hpp>
#include <game/game_addresses.hpp>

namespace features::movement {

    namespace {

        constexpr float k_subtick_grid{ 64.0f };

        [[nodiscard]] float snap_landing_when( float fraction )
        {
            // round UP to the sub-tick grid: pressing at or after contact guarantees the
            // player is already grounded when the jump is evaluated.
            const auto stepped = std::ceil( fraction * k_subtick_grid ) / k_subtick_grid;
            return std::clamp( stepped, 1.0f / k_subtick_grid, ( k_subtick_grid - 1.0f ) / k_subtick_grid );
        }

        struct landing_probe
        {
            math::vector3 origin{};
            math::vector3 velocity{};
            math::vector3 mins{};
            math::vector3 maxs{};
            std::uint64_t trace_mask{};
            float fall{};    // distance fallen during this tick (positive)
            float vz_avg{};  // average vertical velocity during this tick
        };

        [[nodiscard]] std::optional<float> contact_fraction( const landing_probe& probe, float contact_z )
        {
            const auto distance = probe.origin.z - contact_z;
            if ( !std::isfinite( distance ) )
            {
                return std::nullopt;
            }

            if ( distance <= 0.0f )
            {
                return 0.001f;
            }

            if ( probe.fall <= 0.001f )
            {
                return std::nullopt;
            }

            const auto fraction = distance / probe.fall;
            if ( !std::isfinite( fraction ) || fraction <= 0.0f )
            {
                return 0.001f;
            }

            if ( fraction > 1.0f )
            {
                return std::nullopt;
            }

            return snap_landing_when( fraction );
        }

        // thin ray from just above the feet; reuses the same trace helper the aimbot
        // uses for visibility checks, so it is known to work in-game.
        [[nodiscard]] std::optional<float> trace_ray_landing(
            std::uintptr_t local_pawn,
            const landing_probe& probe,
            float standable_normal )
        {
            constexpr auto up{ 1.0f };
            const math::vector3 start{ probe.origin.x, probe.origin.y, probe.origin.z + up };
            const math::vector3 end{
                probe.origin.x + probe.velocity.x * cstypes::tick_interval,
                probe.origin.y + probe.velocity.y * cstypes::tick_interval,
                probe.origin.z + probe.vz_avg * cstypes::tick_interval - up
            };

            const auto result = systems::g_tracing.trace( start, end, local_pawn, probe.trace_mask, 11 );

            if ( result.all_solid || ( std::isfinite( result.fraction ) && result.fraction <= 0.0f ) )
            {
                return 0.001f;
            }

            if ( !std::isfinite( result.fraction ) || result.fraction >= 1.0f )
            {
                return std::nullopt;
            }

            if ( !std::isfinite( result.normal.z ) || result.normal.z < standable_normal )
            {
                return std::nullopt;
            }

            const auto contact_z = start.z + ( end.z - start.z ) * result.fraction;
            return contact_fraction( probe, contact_z );
        }

        [[nodiscard]] std::optional<float> trace_bbox_landing(
            std::uintptr_t local_pawn,
            std::uintptr_t movement_services,
            const landing_probe& probe,
            float standable_normal )
        {
            constexpr auto probe_down{ 2.0f };
            const math::vector3 end{
                probe.origin.x + probe.velocity.x * cstypes::tick_interval,
                probe.origin.y + probe.velocity.y * cstypes::tick_interval,
                probe.origin.z + probe.vz_avg * cstypes::tick_interval - probe_down
            };

            const auto filter = systems::g_tracing.make_player_movement_filter( local_pawn, probe.trace_mask, 11 );
            const auto result = systems::g_tracing.trace_player_bbox(
                probe.origin, end, { probe.mins, probe.maxs }, filter, movement_services );

            if ( result.all_solid || ( std::isfinite( result.fraction ) && result.fraction <= 0.0f ) )
            {
                return std::nullopt;
            }

            if ( !std::isfinite( result.fraction ) || result.fraction >= 1.0f )
            {
                return std::nullopt;
            }

            if ( !std::isfinite( result.normal.z ) || result.normal.z < standable_normal )
            {
                return std::nullopt;
            }

            const auto contact_z = probe.origin.z + ( end.z - probe.origin.z ) * result.fraction;
            return contact_fraction( probe, contact_z );
        }

        void set_jump_button( systems::input::usercmd* cmd, proto::base_usercmd_pb* base, bool pressed )
        {
            constexpr auto jump = cstypes::command_buttons::in_jump;

            if ( pressed )
            {
                cmd->buttons.value |= jump;
                cmd->buttons.value_changed |= jump;
            }
            else
            {
                cmd->buttons.value &= ~jump;
                cmd->buttons.value_changed &= ~jump;
            }

            if ( auto* pb = base ? const_cast<proto::in_button_state_pb*>( base->buttons_pb( ) ) : nullptr )
            {
                const auto state = pb->buttonstate1( );
                pb->set_buttonstate1( pressed ? ( state | jump ) : ( state & ~jump ) );
            }
        }

        void log_landing_hit( const char* source, float when, float vel_z )
        {
            static std::atomic<int> n{};
            const auto i = n.fetch_add( 1, std::memory_order_relaxed ) + 1;
            if ( i <= 8 || ( i % 64 ) == 0 )
            {
                logging::console::print( xs( "[bhop] landing jump #{} ({}): when={:.4f} vel_z={:.1f}" ), i, source, when, vel_z );
            }
        }

        void log_landing_miss( float fraction, float normal_z, float vel_z )
        {
            static std::atomic<int> n{};
            const auto i = n.fetch_add( 1, std::memory_order_relaxed ) + 1;
            if ( i <= 5 || ( i % 512 ) == 0 )
            {
                logging::console::print( xs( "[bhop] landing miss #{}: fraction={:.3f} normal_z={:.3f} vel_z={:.1f}" ), i, fraction, normal_z, vel_z );
            }
        }

        int clear_jump_subticks( proto::base_usercmd_pb* base )
        {
            const auto subtick_moves = base->mutable_subtick_moves( );
            if ( !subtick_moves )
            {
                return -1;
            }
			constexpr int k_capacity = 32;
			proto::subtick_move_step preserved[ k_capacity ]{};
			int preserved_count = 0;
			const auto native_count = std::clamp( subtick_moves->m_current_size, 0, k_capacity );
			for ( int i = 0; i < native_count; ++i )
			{
				auto* native = proto::impl_ptr<proto::subtick_move_step>( subtick_moves->m_rep->elements[ i ] );
				if ( native->button( ) != cstypes::command_buttons::in_jump )
				{
					preserved[ preserved_count++ ] = *native;
				}
			}

			for ( int i = 0; i < preserved_count; ++i )
			{
				*proto::impl_ptr<proto::subtick_move_step>( subtick_moves->m_rep->elements[ i ] ) = preserved[ i ];
			}
			subtick_moves->m_current_size = preserved_count;
			return preserved_count;
		}

		// emits release/press pairs starting at `when` and then every quarter tick.
		// an early estimate is harmless (the press just happens mid-air) while a late
		// one still gets caught by a later attempt, so this survives estimation error.
		void apply_landing_jump( proto::base_usercmd_pb* base, float when )
		{
			const auto subtick_moves = base->mutable_subtick_moves( );
			if ( !subtick_moves )
			{
				return;
			}

			constexpr auto attempt_step{ 0.25f };
			constexpr auto release_gap{ 1.0f / k_subtick_grid };
			constexpr auto last_when{ 0.98f };

			const auto first = std::clamp( when, 0.0f, last_when );

			const auto preserved_count = clear_jump_subticks( base );
			if ( preserved_count < 0 )
			{
				return;
			}

			const auto add_step = [ & ]( float at, bool pressed ) -> bool
			{
				const auto step = systems::g_input.acquire_subtick_step( subtick_moves );
				if ( !step )
				{
					return false;
				}

				step->set_button( cstypes::command_buttons::in_jump );
				step->set_pressed( pressed );
				step->set_when( std::clamp( at, 0.0f, 0.985f ) );
				return true;
			};

			float attempts[ 6 ]{};
			int attempt_count = 0;
			attempts[ attempt_count++ ] = first;

			for ( auto k = 1; k < 4; ++k )
			{
				const auto at = first + attempt_step * static_cast< float >( k );
				if ( at < last_when - 0.001f )
				{
					attempts[ attempt_count++ ] = at;
				}
			}

			if ( attempt_count > 0 && last_when > attempts[ attempt_count - 1 ] + 0.001f )
			{
				attempts[ attempt_count++ ] = last_when;
			}

			for ( auto i = 0; i < attempt_count; ++i )
			{
				const auto at = attempts[ i ];
				const auto release_at = at > release_gap ? at - release_gap : 0.0f;

				if ( !add_step( release_at, false ) || !add_step( at, true ) )
				{
					subtick_moves->m_current_size = preserved_count;
					return;
				}
			}
        }

    }

    void bhop::on_create_move( systems::input::usercmd* cmd )
    {
        this->m_active_this_tick = false;
        this->m_approaching = false;

        if ( !cmd )
        {
            return;
        }

        if ( !settings::g_movement.bhop.value )
        {
            return;
        }

        if ( CONVAR( "sv_autobunnyhopping" )->get<bool>( ) )
        {
            return;
        }

        const auto local = systems::g_local.get( );
        if ( !local.pawn || !local.controller || !local.is_alive )
        {
            return;
        }

        const auto move_type = memory::read<std::uint8_t>( local.pawn + SCHEMA( "C_BaseEntity", "m_nActualMoveType"_hash ) );
        if ( move_type == cstypes::move_type::ladder || move_type == cstypes::move_type::noclip )
        {
            return;
        }

        constexpr auto jump = cstypes::command_buttons::in_jump;
        if ( !( cmd->buttons.value & jump ) && !( cmd->buttons.value_scroll & jump ) )
        {
            return;
        }

        if ( features::movement::g_jumpbug.active_this_tick( )
             || features::movement::g_jumpbug.preparing( )
             || features::movement::g_edgebug.active_this_tick( )
             || features::movement::g_edgebug.approaching( ) )
        {
            return;
        }

        const auto movement_services = memory::read<std::uintptr_t>( local.pawn + SCHEMA( "C_BasePlayerPawn", "m_pMovementServices"_hash ) );
        if ( !movement_services )
        {
            return;
        }

        const auto base = cmd->csgo_user_cmd.mutable_base( );
        if ( !base )
        {
            return;
        }

        clear_jump_subticks( base );

        const auto& prestate = systems::g_prediction.pre( );

        // already on the ground: jump immediately so we leave the ground on this tick.
        if ( ( prestate.flags & cstypes::entity_flags::on_ground ) != 0 )
        {
            this->m_active_this_tick = true;
            set_jump_button( cmd, base, true );
            apply_landing_jump( base, 0.0f );
            return;
        }

        auto velocity = prestate.networked_velocity;
        if ( !std::isfinite( velocity.x ) || !std::isfinite( velocity.y ) || !std::isfinite( velocity.z ) )
        {
            velocity = prestate.velocity;
        }

        // rising or at the apex: nothing can be gained by pressing jump now.
        if ( !std::isfinite( velocity.z ) || velocity.z >= -1.0f )
        {
            set_jump_button( cmd, base, false );
            return;
        }

        auto origin = prestate.origin;
        if ( !std::isfinite( origin.x ) || !std::isfinite( origin.y ) || !std::isfinite( origin.z ) )
        {
            origin = prestate.networked_origin;
        }

        const auto collision = local.pawn + SCHEMA( "C_BaseModelEntity", "m_Collision"_hash );
        auto mins = memory::read<math::vector3>( collision + SCHEMA( "CCollisionProperty", "m_vecMins"_hash ) );
        auto maxs = memory::read<math::vector3>( collision + SCHEMA( "CCollisionProperty", "m_vecMaxs"_hash ) );
        if ( mins.length_sqr( ) < 0.001f || maxs.length_sqr( ) < 0.001f )
        {
            const auto ducking = ( cmd->buttons.value & cstypes::command_buttons::in_duck ) != 0;
            mins = { -16.0f, -16.0f, 0.0f };
            maxs = { 16.0f, 16.0f, ducking ? 54.0f : 72.0f };
        }

        std::uint64_t trace_mask{ 0 };
        {
            const auto attr = collision + SCHEMA( "CCollisionProperty", "m_collisionAttribute"_hash );
            trace_mask = memory::read<std::uint64_t>( attr + SCHEMA( "VPhysicsCollisionAttribute_t", "m_nInteractsWith"_hash ) );

            if ( !trace_mask )
            {
                trace_mask = memory::read<std::uint64_t>( local.pawn + 0xd50 );
            }

            if ( !trace_mask )
            {
                if ( const auto pawn_ptr = memory::read<std::uintptr_t>( movement_services + 56 ) )
                {
                    trace_mask = memory::read<std::uint64_t>( pawn_ptr + 0xd48 );
                    if ( !trace_mask )
                    {
                        trace_mask = memory::read<std::uint64_t>( pawn_ptr + 0xd50 );
                    }
                }
            }

            if ( !trace_mask )
            {
                trace_mask = 0x1c300b;
            }

            const auto flags = memory::read<std::uint32_t>( local.pawn + SCHEMA( "C_BaseEntity", "m_fFlags"_hash ) );
            if ( flags & 0x10 )
            {
                trace_mask |= 0x20;
            }
        }

        const auto sv_gravity = CONVAR( "sv_gravity" )->get<float>( );
        const auto sv_standable_normal = CONVAR( "sv_standable_normal" )->get<float>( );
        const auto gravity_scale = memory::read<float>( local.pawn + SCHEMA( "C_BaseEntity", "m_flGravityScale"_hash ) );

        const auto gravity = ( std::isfinite( gravity_scale ) ? gravity_scale : 1.0f )
            * ( std::isfinite( sv_gravity ) ? sv_gravity : 800.0f );
        const auto dt = cstypes::tick_interval;
        const auto vz_avg = velocity.z - gravity * dt * 0.5f;
        const auto fall = -vz_avg * dt;

        if ( !std::isfinite( fall ) || fall <= 0.001f )
        {
            set_jump_button( cmd, base, false );
            return;
        }

        const auto standable = std::isfinite( sv_standable_normal ) ? sv_standable_normal : 0.7f;

        const landing_probe probe{ origin, velocity, mins, maxs, trace_mask, fall, vz_avg };

        std::optional<float> when;
        const char* source = nullptr;

        if ( auto estimate = trace_ray_landing( local.pawn, probe, standable ) )
        {
            when = *estimate;
            source = "ray";
        }

        if ( auto estimate = trace_bbox_landing( local.pawn, movement_services, probe, standable ) )
        {
            if ( !when || *estimate > *when )
            {
                when = *estimate;
                source = "bbox";
            }
        }

        // last resort: simulate this tick with jump cleared and derive the landing
        // fraction from the resulting ground height.
        if ( !when )
        {
            set_jump_button( cmd, base, false );

            float end_z = origin.z;
            bool grounded = false;
            const auto simulated = systems::g_prediction.simulate( cmd, local, [ & ]( )
            {
                const auto flags = memory::read<std::uint32_t>( local.pawn + SCHEMA( "C_BaseEntity", "m_fFlags"_hash ) );
                grounded = ( flags & cstypes::entity_flags::on_ground ) != 0;

                const auto scene = memory::read<std::uintptr_t>( local.pawn + SCHEMA( "C_BaseEntity", "m_pGameSceneNode"_hash ) );
                if ( scene )
                {
                    end_z = memory::read<math::vector3>( scene + SCHEMA( "CGameSceneNode", "m_vecAbsOrigin"_hash ) ).z;
                }
            } );

            if ( simulated && grounded && std::isfinite( end_z ) )
            {
                if ( auto estimate = contact_fraction( probe, end_z ) )
                {
                    when = *estimate;
                    source = "sim";
                }
            }
        }

        if ( !when )
        {
            log_landing_miss( 1.0f, 0.0f, velocity.z );
            set_jump_button( cmd, base, false );
            return;
        }

        this->m_approaching = true;
        this->m_active_this_tick = true;
        set_jump_button( cmd, base, true );
        apply_landing_jump( base, *when );
        log_landing_hit( source ? source : "?", *when, velocity.z );
    }

}
