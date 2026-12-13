#include <core/pch.hpp>
#include <core/memory.hpp>
#include <game/addresses.hpp>
#include <core/random.hpp>
#include <core/logging.hpp>
#include <game/systems.hpp>
#include <features/features.hpp>
#include <game/game_addresses.hpp>

namespace features::combat {

	// Aim/trigger are active only while their bound key is held (any key can be
        // bound in the menu). No key assigned -> the checkbox value decides.
        // Toggle/always bind modes keep their xui-maintained active state;
        // hold_on additionally checks the physical key so aim cannot stick
        // on if bind processing has not run this frame.
        static bool bind_key_active( const xui::setting& setting )
        {
                if ( !setting.value )
                {
                        return false;
                }
                if ( setting.bind.key == 0 || setting.bind.mode != xui::bind_mode::hold_on )
                {
                        return setting.bind.key == 0 ? true : setting.bind.active;
                }
                return ( GetAsyncKeyState( setting.bind.key ) & 0x8000 ) != 0;
        }

        void legit::on_create_move( systems::input::usercmd* cmd )
	{
		if ( !settings::g_combat.m_legitbot.enabled.value )
		{
			return;
		}

		auto& ctx = g_shared.ctx( );
		if ( !ctx.valid )
		{
			return;
		}

		if ( ctx.weapon_type < cstypes::weapon_type::pistol || ctx.weapon_type > cstypes::weapon_type::lmg )
		{
			return;
		}

		const auto& config = settings::g_combat.m_legitbot.get_group( ctx.weapon_type );
		const auto view_angles = systems::g_input.get_view_angles( );
		const auto local = systems::g_local.get( );
		const auto aim_punch = g_shared.get_aim_punch( local.pawn );

		this->m_cached_view_angles = view_angles;
		this->m_cached_aim_punch = aim_punch;

		const auto flags = memory::read<std::uint32_t>( local.pawn + SCHEMA( "C_BaseEntity", "m_fFlags"_hash ) );
		const auto in_air = !( flags & 1 ) && !( systems::g_prediction.pre( ).flags & 1 );
		if ( config.check_in_air.value && in_air )
		{
			this->m_last_target_pawn = 0;
			return;
		}

		if ( config.check_flash.value && is_flashed( local.pawn ) )
		{
			this->m_last_target_pawn = 0;
			return;
		}

		if ( config.autopistol.value && ctx.weapon_type == cstypes::weapon_type::pistol && ctx.item_def_idx != cstypes::item_definition_index::weapon_r8_revolver )
		{
			if ( cmd->buttons.value & cstypes::command_buttons::in_attack )
			{
				if ( this->m_autopistol_fired )
				{
					cmd->buttons.value &= ~cstypes::command_buttons::in_attack;
					cmd->buttons.value_changed |= cstypes::command_buttons::in_attack;
					cmd->buttons.value_scroll &= ~cstypes::command_buttons::in_attack;
					cmd->csgo_user_cmd.set_attack1_start_history_index( -1 );
					this->m_autopistol_fired = false;
				}
				else if ( g_shared.can_shoot( cmd, local.controller, true ) )
				{
					const auto history_index = cmd->csgo_user_cmd.input_history_size( ) - 1;
					if ( history_index >= 0 )
					{
						cmd->csgo_user_cmd.set_attack1_start_history_index( history_index );
					}
					this->m_autopistol_fired = true;
				}
				else
				{
					cmd->buttons.value &= ~cstypes::command_buttons::in_attack;
					cmd->buttons.value_changed |= cstypes::command_buttons::in_attack;
					cmd->buttons.value_scroll &= ~cstypes::command_buttons::in_attack;
					cmd->csgo_user_cmd.set_attack1_start_history_index( -1 );
				}
			}
			else
			{
				this->m_autopistol_fired = false;
			}
		}

		if ( config.standalone_rcs.value )
		{
			this->update_standalone_rcs( view_angles, aim_punch, config.standalone_rcs_strength.value, config.standalone_rcs_min.value, config.standalone_rcs_max.value, !config.aimbot.value, local );
		}

		this->m_target = {};

		if ( !g_shared.can_shoot( cmd, local.controller, false ) )
		{
			return;
		}

		auto shoot_position = g_shared.get_interpolated_shoot_position( local.pawn, false );
		ctx.spread = g_shared.get_spread( );
		ctx.inaccuracy = g_shared.get_inaccuracy( true );

		systems::g_prediction.simulate( cmd, local, [ & ]
			{
				shoot_position = g_shared.get_interpolated_shoot_position( local.pawn, false );

				ctx.spread = g_shared.get_spread( );
				ctx.inaccuracy = g_shared.get_inaccuracy( true );
			} );

		auto detection_angles = view_angles;
		if ( config.rcs.value && aim_punch.length_sqr( ) > 0.0001f )
		{
			detection_angles.x += aim_punch.x;
			detection_angles.y += aim_punch.y;
			math::helpers::normalize_angles( detection_angles );
		}

		if ( bind_key_active( config.aimbot ) )
		{
			this->m_target = this->find_target( shoot_position, detection_angles, config, local );
			if ( this->m_target.has_target( ) )
			{
				this->apply_aimbot( cmd, this->m_target, view_angles, aim_punch, config, local );
			}
		}

		if ( this->m_last_target_pawn != 0 && ( !this->m_target.has_target( ) || this->m_target.pawn != this->m_last_target_pawn ) )
		{
			if ( config.humanize.value && config.target_switch_delay.value > 0 )
			{
				this->m_target_switch_until = ctx.current_time + ( static_cast< float >( config.target_switch_delay.value ) / 1000.0f );
			}
			this->m_last_target_pawn = this->m_target.has_target( ) ? this->m_target.pawn : 0;
		}

		if ( ctx.item_def_idx == cstypes::item_definition_index::weapon_r8_revolver )
		{
			this->auto_revolver( cmd, local );
		}
		else
		{
			this->m_revolver_cock_ticks = 0;
		}

		if ( !g_shared.can_shoot( cmd, local.controller ) )
		{
			return;
		}

		if ( bind_key_active( config.triggerbot ) )
		{
			this->apply_triggerbot( cmd, shoot_position, view_angles, aim_punch, config, local );
		}
	}

	void legit::on_render( xdraw::draw_list& draw_list )
	{
		if ( !settings::g_combat.m_legitbot.enabled.value )
		{
			return;
		}

		const auto& ctx = g_shared.ctx( );
		if ( !ctx.valid )
		{
			return;
		}

		if ( ctx.weapon_type < cstypes::weapon_type::pistol || ctx.weapon_type > cstypes::weapon_type::lmg )
		{
			return;
		}

		const auto& config = settings::g_combat.m_legitbot.get_group( ctx.weapon_type );

		if ( config.visualize_fov.value )
		{
			this->draw_fov( draw_list, this->m_cached_view_angles, this->m_cached_aim_punch, config.fov.value, config.fov_color, config.rcs.value );
		}
	}

	void legit::invalidate_if_needed( )
	{
		const auto local = systems::g_local.get( );
		if ( !local.is_alive || !local.pawn || !local.controller )
		{
			this->m_trigger_release_time = 0.0f;
			this->m_trigger_pending_pawn = 0;
			this->m_trigger_delay_start = 0.0f;
			this->m_revolver_cock_ticks = 0;
			this->m_last_target_pawn = 0;
			this->m_target_acquired_time = 0.0f;
			this->m_target_switch_until = 0.0f;
			this->m_autopistol_fired = false;
		}
	}

	bool legit::is_line_through_smoke( const math::vector3& start, const math::vector3& end )
	{
		for ( const auto& proj : systems::g_entities.get_by_type( systems::entities::type::projectile ) )
		{
			if ( !proj.ptr || proj.schema_hash != "C_SmokeGrenadeProjectile"_hash )
			{
				continue;
			}

			const auto effect_tick = memory::read<int>( proj.ptr + SCHEMA( "C_SmokeGrenadeProjectile", "m_nSmokeEffectTickBegin"_hash ) );
			if ( effect_tick <= 0 )
			{
				continue;
			}

			const auto game_scene_node = memory::read<std::uintptr_t>( proj.ptr + SCHEMA( "C_BaseEntity", "m_pGameSceneNode"_hash ) );
			if ( !game_scene_node )
			{
				continue;
			}

			const auto smoke_origin = memory::read<math::vector3>( game_scene_node + SCHEMA( "CGameSceneNode", "m_vecAbsOrigin"_hash ) );
			constexpr auto smoke_radius{ 175.0f };
			constexpr auto smoke_radius_sqr{ smoke_radius * smoke_radius };

			const auto seg = end - start;
			const auto seg_len_sqr = seg.length_sqr( );
			if ( seg_len_sqr < 0.001f )
			{
				if ( ( start - smoke_origin ).length_sqr( ) <= smoke_radius_sqr )
				{
					return true;
				}
				continue;
			}

			const auto t = std::clamp( ( smoke_origin - start ).dot( seg ) / seg_len_sqr, 0.0f, 1.0f );
			const auto closest_point = start + seg * t;
			if ( ( closest_point - smoke_origin ).length_sqr( ) <= smoke_radius_sqr )
			{
				return true;
			}
		}
		return false;
	}

	bool legit::is_flashed( std::uintptr_t local_pawn )
	{
		if ( !local_pawn )
		{
			return false;
		}

		const auto flash_alpha = memory::read<float>( local_pawn + SCHEMA( "C_CSPlayerPawnBase", "m_flFlashOverlayAlpha"_hash ) );
		return flash_alpha > 110.0f;
	}

	legit::target_result legit::find_target( const math::vector3& shoot_position, const math::vector3& view_angles, const settings::combat::legitbot::weapon_group& config, const systems::local::snapshot& local ) const
	{
		target_result best{};
		float best_eff_fov{ 999.0f };

		if ( config.humanize.value && config.target_switch_delay.value > 0 )
		{
			const auto current_time = g_shared.ctx( ).current_time;
			if ( current_time < this->m_target_switch_until )
			{
				return best;
			}
		}

		for ( const auto& p : systems::g_entities.get_by_type( systems::entities::type::player ) )
		{
			if ( !p.ptr || p.ptr == local.controller )
			{
				continue;
			}

			if ( !memory::read<bool>( p.ptr + SCHEMA( "CCSPlayerController", "m_bPawnIsAlive"_hash ) ) )
			{
				continue;
			}

			const auto pawn_handle = memory::read<std::uint32_t>( p.ptr + SCHEMA( "CBasePlayerController", "m_hPawn"_hash ) );
			const auto pawn = systems::g_entities.lookup( pawn_handle );

			if ( !pawn || pawn == local.pawn )
			{
				continue;
			}

			const auto team = memory::read<std::int32_t>( pawn + SCHEMA( "C_BaseEntity", "m_iTeamNum"_hash ) );
			if ( !local.is_this_other_team( team ) )
			{
				continue;
			}

			const auto health = memory::read<std::int32_t>( pawn + SCHEMA( "C_BaseEntity", "m_iHealth"_hash ) );
			if ( health <= 0 )
			{
				continue;
			}

			if ( memory::read<bool>( pawn + SCHEMA( "C_CSPlayerPawn", "m_bGunGameImmunity"_hash ) ) )
			{
				continue;
			}

			const auto records = g_shared.lc( ).get_valid_records( pawn );
			if ( records.empty( ) )
			{
				continue;
			}

			const auto check_count = config.backtrack.value ? records.size( ) : 1u;
			for ( auto r_idx = 0u; r_idx < check_count; ++r_idx )
			{
				const auto record = records[ r_idx ];
				if ( !record || !record->valid )
				{
					continue;
				}

				const auto point = this->scan_player( pawn, record, shoot_position, view_angles, config, local );
				if ( !point.valid )
				{
					continue;
				}

				const auto aim = math::helpers::calculate_angle( shoot_position, point.position );
				const auto fov = math::helpers::angle_distance( view_angles, aim );

				const auto score = ( 180.0f - fov ) * 1000.0f + point.damage;
				// Stick to the current target and prefer visible points:
								// effective fov is discounted so a rival must be
								// clearly closer to steal the lock (no flicker).
								const auto eff_fov = fov * ( point.visible ? 0.9f : 1.0f ) * ( pawn == this->m_last_target_pawn ? 0.7f : 1.0f );
								const auto is_better = !best.has_target( ) ||
					eff_fov < best_eff_fov - 0.001f ||
					( std::fabsf( eff_fov - best_eff_fov ) <= 0.001f && point.damage > best.best_point.damage );

				if ( is_better )
				{
					best.pawn = pawn;
					best.aim_angle = aim;
					best.hitchance = 1.0f;
					best.score = score;
					best_eff_fov = eff_fov;
					best.fov = fov;
					best.health = health;
					best.record = record;
					best.best_point = point;
				}
				// Records are newest-first: once this pawn yielded a valid point,
				// older records must not override it. Aiming where a moving enemy
				// was ticks ago is the classic legit miss; older records are only
				// a fallback when the newest record is blocked or invalid.
				if ( point.valid )
				{
					break;
				}
			}
		}

		return best;
	}

	legit::scan_point legit::scan_player( std::uintptr_t pawn, shared::lagcomp::record* record, const math::vector3& shoot_position, const math::vector3& view_angles, const settings::combat::legitbot::weapon_group& config, const systems::local::snapshot& local ) const
	{
		if ( !pawn || !record || !record->valid )
		{
			return {};
		}

		const auto pen_ctx = g_shared.pen( ).prepare_target( pawn, record );
		const auto skeleton = g_shared.lc( ).get_skeleton( *record );

		scan_point best{};
		best.fov = 999.0f;
		best.damage = -1.0f;

		const auto group_enabled = [ &config ]( int g )
		{
			auto any_selected{ false };
			for ( const auto v : config.hitbox_groups.values )
			{
				any_selected = any_selected || v;
			}
			// An entirely empty selection (e.g. zeroed by a stale config)
			// must not silently disable the aimbot: fall back to all groups.
			return !any_selected || config.hitbox_groups.values[ g ];
		};

		// Scan the model's real hitbox set rather than a short list of guessed
		// bone centers, and keep only the hitboxes attached to a bone that is
		// ticked in the menu's hitbox groups.
		for ( const auto& hb : pen_ctx.hitboxes )
		{
			if ( hb.index < 0 || hb.bone < 0 || static_cast<std::size_t>( hb.bone ) >= skeleton.size() || hb.bone >= record->bone_count )
			{
				continue;
			}

			const auto requested_bone = settings::combat::legitbot::hitbox_group_index( hb.bone );
			// only hitboxes whose bone is ticked in the "hitboxes" list may be aimed at
			if ( requested_bone < 0 || !group_enabled( requested_bone ) )
			{
				continue;
			}

			const auto& bone = skeleton[ static_cast<std::size_t>( hb.bone ) ];
			if ( bone.position.length_sqr( ) < 1.0f )
			{
				continue;
			}

			const auto local_center = ( hb.mins + hb.maxs ) * 0.5f;
			const auto extents = ( hb.maxs - hb.mins ) * 0.5f;

			// Multipoint: centre first, then scaled offsets inside the real
			// hitbox. First point of this hitbox that passes wins, which
			// keeps the penetration cost bounded to one extra ray per
			// blocked centre instead of a full grid scan.
			std::array<math::vector3, 13> candidates{};
			auto candidate_count = 1;
			candidates[ 0 ] = local_center;
			if ( config.multipoint.value > 0 )
				{
					const auto axial = 0.65f;
					candidates[ candidate_count++ ] = local_center + math::vector3{ extents.x * axial, 0.0f, 0.0f };
					candidates[ candidate_count++ ] = local_center + math::vector3{ -extents.x * axial, 0.0f, 0.0f };
					candidates[ candidate_count++ ] = local_center + math::vector3{ 0.0f, extents.y * axial, 0.0f };
					candidates[ candidate_count++ ] = local_center + math::vector3{ 0.0f, -extents.y * axial, 0.0f };
					candidates[ candidate_count++ ] = local_center + math::vector3{ 0.0f, 0.0f, extents.z * axial };
					candidates[ candidate_count++ ] = local_center + math::vector3{ 0.0f, 0.0f, -extents.z * axial };
				}
			if ( config.multipoint.value > 1 )
				{
					const auto diag = 0.45f;
					candidates[ candidate_count++ ] = local_center + math::vector3{ extents.x * diag, extents.y * diag, 0.0f };
					candidates[ candidate_count++ ] = local_center + math::vector3{ -extents.x * diag, extents.y * diag, 0.0f };
					candidates[ candidate_count++ ] = local_center + math::vector3{ extents.x * diag, -extents.y * diag, 0.0f };
					candidates[ candidate_count++ ] = local_center + math::vector3{ -extents.x * diag, -extents.y * diag, 0.0f };
				}
			if ( config.multipoint.value > 2 )
				{
					const auto diag = 0.45f;
					candidates[ candidate_count++ ] = local_center + math::vector3{ extents.x * diag, 0.0f, extents.z * diag };
					candidates[ candidate_count++ ] = local_center + math::vector3{ -extents.x * diag, 0.0f, extents.z * diag };
				}

			for ( auto c_idx = 0; c_idx < candidate_count; ++c_idx )
			{
				const auto point = bone.rotation.rotate_vector( candidates[ c_idx ] ) + bone.position;
				const auto aim = math::helpers::calculate_angle( shoot_position, point );
				const auto fov = math::helpers::angle_distance( view_angles, aim );
				if ( fov > config.fov.value )
					{
						continue;
					}

				if ( config.check_smoke.value && is_line_through_smoke( shoot_position, point ) )
					{
						continue;
					}

				shared::penetration::result pen{};
				if ( !g_shared.pen( ).run( shoot_position, point, pen_ctx, local.pawn, local.team, pen ) )
					{
						continue;
					}

				// The ray can intersect a different hitbox first (overlapping neck,
				// chest and head capsules). Do not count it unless that actual bone
				// is selected; otherwise a body-only selection can silently become head-only.
				const systems::hitboxes::entry* actual_hb{ nullptr };
				for ( const auto& entry : pen_ctx.hitboxes )
					{
						if ( entry.index == pen.hitbox )
							{
								actual_hb = &entry;
								break;
							}
					}

				const auto actual_bone = actual_hb ? settings::combat::legitbot::hitbox_group_index( actual_hb->bone ) : -1;
				// Head/neck/chest capsules overlap: a ray to a neck centre point usually
				// enters the head capsule first. The shot still lands on the aimed point,
				// so within this upper chain the requested group is what counts; outside
				// it the actual first-hit group must be selected (no silent head-only).
				const auto in_upper_chain = []( int g ) { return g >= 0 && g <= 2; };
				if ( actual_bone < 0 ||
					( !group_enabled( actual_bone ) &&
					  !( in_upper_chain( requested_bone ) && in_upper_chain( actual_bone ) ) ) )
				{
					continue;
				}

				const auto visible = !pen.penetrated;
				if ( !visible && !config.autowall.value )
					{
						continue;
					}

				if ( !visible && pen.damage < static_cast< float >( config.min_damage.value ) )
					{
						continue;
					}

				// Centre points get a 1 degree head start: a multipoint near the
				// capsule edge may sit closer to the crosshair, but aiming at the
				// edge throws away hitbox margin and misses on any movement.
				const auto cand_key = fov - ( c_idx == 0 ? 1.0f : 0.0f );
				const auto best_key = best.fov - ( best.is_center ? 1.0f : 0.0f );
				const auto is_better = !best.valid ||
					cand_key < best_key - 0.001f ||
					( std::fabsf( cand_key - best_key ) <= 0.001f && pen.damage > best.damage );
				if ( is_better )
					{
						best.position = point;
						best.damage = pen.damage;
						best.fov = fov;
						best.hitgroup = pen.hitgroup;
						best.hitbox = hb;
						best.cfg_index = static_cast< std::size_t >( actual_bone );
						best.bone_index = hb.bone;
						best.visible = visible;
						best.is_center = c_idx == 0;
						best.valid = true;
					}

				// first usable point of this hitbox is enough
				break;
			}
		}

		return best;
	}

	void legit::apply_aimbot( systems::input::usercmd* cmd, const target_result& tgt, const math::vector3& view_angles, const math::vector3& aim_punch, const settings::combat::legitbot::weapon_group& config, const systems::local::snapshot& local )
	{
		const auto current_time = g_shared.ctx( ).current_time;
		if ( this->m_last_target_pawn != tgt.pawn )
		{
			this->m_last_target_pawn = tgt.pawn;
			this->m_target_acquired_time = current_time;
			this->m_curve_offset_factor = random::floating( -1.0f, 1.0f );
		}

		if ( config.humanize.value && config.reaction_delay.value > 0 )
		{
			const auto elapsed_ms = ( current_time - this->m_target_acquired_time ) * 1000.0f;
			if ( elapsed_ms < static_cast< float >( config.reaction_delay.value ) )
			{
				return;
			}
		}

		auto aim_angle = tgt.aim_angle;

		if ( config.rcs.value )
		{
			this->apply_rcs( aim_angle, aim_punch, config.rcs_min.value, config.rcs_max.value );
		}

		if ( config.smooth.value > 0 )
		{
			auto delta = aim_angle - view_angles;
			math::helpers::normalize_angles( delta );

			const auto delta_length = std::sqrtf( delta.x * delta.x + delta.y * delta.y );
			if ( delta_length < 0.001f )
			{
				this->m_remainder_x = 0.0f;
				this->m_remainder_y = 0.0f;
				return;
			}

			if ( config.humanize.value && delta_length <= config.deadzone.value )
			{
				this->m_remainder_x = 0.0f;
				this->m_remainder_y = 0.0f;
				return;
			}

			auto base_smooth = static_cast< float >( config.smooth.value );

			if ( config.humanize.value && config.distance_scaling.value )
			{
				const auto eye_pos = systems::g_view.origin( );
				const auto dist_meters = eye_pos.distance( tgt.best_point.position ) * 0.01905f;
				const auto dist_factor = std::clamp( dist_meters / 20.0f, 0.75f, 1.8f );
				base_smooth *= dist_factor;
			}

			if ( config.humanize.value )
			{
				const auto distance_factor = std::clamp( delta_length / std::max( config.fov.value, 1.0f ), 0.0f, 1.0f );
				float ease_factor{ 1.0f };

				switch ( config.curve_type.value )
				{
				case 0:
					ease_factor = std::sinf( distance_factor * 1.5707963f );
					break;
				case 1:
					ease_factor = distance_factor * distance_factor * ( 3.0f - 2.0f * distance_factor );
					break;
				case 2:
					ease_factor = 1.0f / ( 1.0f + std::expf( -6.0f * ( distance_factor - 0.5f ) ) );
					break;
				case 3:
				default:
					ease_factor = 1.0f - std::powf( 1.0f - distance_factor, 3.0f );
					break;
				}

				const auto effective_smooth = base_smooth * ( 0.65f + ( 1.0f - ease_factor ) * 0.50f );
				auto step_fraction = 1.0f / std::max( 1.0f, effective_smooth );

				if ( config.speed_variance.value > 0 )
				{
					const auto variance_pct = static_cast< float >( config.speed_variance.value ) / 100.0f;
					step_fraction *= random::normal_clamped( 1.0f, variance_pct * 0.5f, 1.0f - variance_pct, 1.0f + variance_pct );
				}

				auto move_x = delta.x * step_fraction;
				auto move_y = delta.y * step_fraction;

				if ( config.curve_strength.value > 0 && delta_length > 0.2f )
				{
					const auto curve_pct = static_cast< float >( config.curve_strength.value ) / 100.0f;
					const auto inv_len = 1.0f / delta_length;
					const auto perp_x = -delta.y * inv_len;
					const auto perp_y = delta.x * inv_len;

					const auto arc_magnitude = std::sinf( distance_factor * 3.14159265f ) * ( delta_length * 0.25f * curve_pct ) * this->m_curve_offset_factor;
					move_x += perp_x * arc_magnitude * step_fraction;
					move_y += perp_y * arc_magnitude * step_fraction;
				}

				if ( config.hand_jitter.value > 0 && delta_length > 0.15f )
				{
					const auto jitter_pct = static_cast< float >( config.hand_jitter.value ) / 100.0f;
					const auto jitter_x = random::normal_clamped( 0.0f, 0.015f, -0.04f, 0.04f ) * jitter_pct;
					const auto jitter_y = random::normal_clamped( 0.0f, 0.015f, -0.04f, 0.04f ) * jitter_pct;
					move_x += jitter_x;
					move_y += jitter_y;
				}

				if ( config.overshoot_chance.value > 0 && delta_length < 2.5f && delta_length > 0.4f )
				{
					const auto chance_pct = static_cast< float >( config.overshoot_chance.value ) / 100.0f;
					if ( random::floating( 0.0f, 1.0f ) < chance_pct * 0.20f )
					{
						const auto mult = static_cast< float >( config.overshoot_strength.value ) / 100.0f;
						move_x *= mult;
						move_y *= mult;
					}
				}

				aim_angle = view_angles + math::vector3{ move_x, move_y, 0.0f };
				math::helpers::normalize_angles( aim_angle );
			}
			else
			{
				const auto distance_factor = std::clamp( delta_length / 10.0f, 0.0f, 1.0f );
				const auto ease = 1.0f - std::powf( distance_factor, 2.0f );
				auto smooth_factor = ( 0.3f + ease * 0.7f ) / base_smooth;

				auto move_x = delta.x * smooth_factor;
				auto move_y = delta.y * smooth_factor;

				aim_angle = view_angles + math::vector3{ move_x, move_y, 0.0f };
				math::helpers::normalize_angles( aim_angle );
			}
		}

		auto want_x = aim_angle.x - view_angles.x;
		auto want_y = aim_angle.y - view_angles.y;

		if ( config.no_spread.value && config.spread_mode.value == 1 )
		{
			const auto tick_base = memory::read<std::int32_t>( local.controller + SCHEMA( "CBasePlayerController", "m_nTickBase"_hash ) );
			const auto corrected = g_shared.find_spread_correction( aim_angle, tick_base );
			if ( corrected.x != 0.0f || corrected.y != 0.0f || corrected.z != 0.0f )
			{
				aim_angle = corrected;
				math::helpers::normalize_angles( aim_angle );

				want_x = aim_angle.x - view_angles.x;
				want_y = aim_angle.y - view_angles.y;
			}
		}

		want_x += this->m_remainder_x;
		want_y += this->m_remainder_y;

		const auto sensitivity = CONVAR ("sensitivity")->get<float>( );
		const auto fov_adjust = memory::read<float>( local.pawn + SCHEMA( "C_BasePlayerPawn", "m_flFOVSensitivityAdjust"_hash ) );
		const auto deg_per_count = sensitivity * 0.022f * fov_adjust;

		const auto counts_x = std::roundf( want_x / deg_per_count );
		const auto counts_y = std::roundf( want_y / deg_per_count );

		this->m_remainder_x = want_x - counts_x * deg_per_count;
		this->m_remainder_y = want_y - counts_y * deg_per_count;

		systems::g_legit_input.add_mouse_delta( counts_x * deg_per_count, counts_y * deg_per_count );
	}

	void legit::apply_triggerbot( systems::input::usercmd* cmd, const math::vector3& shoot_position, const math::vector3& view_angles, const math::vector3& aim_punch, const settings::combat::legitbot::weapon_group& config, const systems::local::snapshot& local )
	{
		const auto& ctx = g_shared.ctx( );
		const auto seed_mode = config.give_me_your_seed.value;

		if ( this->m_trigger_release_time > 0.0f )
		{
			if ( ctx.current_time >= this->m_trigger_release_time )
			{
				this->m_trigger_release_time = 0.0f;
				this->m_trigger_pending_pawn = 0;
				return;
			}

			const auto is_revolver_secondary =
				( ctx.item_def_idx == cstypes::item_definition_index::weapon_r8_revolver ) &&
				settings::g_combat.m_autos.revolver_secondary.value;

			if ( is_revolver_secondary )
			{
				cmd->buttons.value &= ~cstypes::command_buttons::in_attack;
				cmd->buttons.value_changed |= cstypes::command_buttons::in_attack;
				cmd->buttons.value_scroll &= ~cstypes::command_buttons::in_attack;

				cmd->buttons.value |= cstypes::command_buttons::in_second_attack;
				cmd->buttons.value_changed |= cstypes::command_buttons::in_second_attack;
				cmd->buttons.value_scroll |= cstypes::command_buttons::in_second_attack;
			}
			else
			{
				cmd->buttons.value |= cstypes::command_buttons::in_attack;
				cmd->buttons.value_changed |= cstypes::command_buttons::in_attack;
				cmd->buttons.value_scroll |= cstypes::command_buttons::in_attack;
			}
			return;
		}

		auto corrected_angles = view_angles;
		if ( config.rcs.value && aim_punch.length_sqr( ) > 0.0001f )
		{
			corrected_angles.x += aim_punch.x;
			corrected_angles.y += aim_punch.y;
			math::helpers::normalize_angles( corrected_angles );
		}

		math::vector3 bullet_dir{};
		std::uint32_t seed{};
		math::vector2 spread{};
		const auto shoot_tick = memory::read<std::int32_t>( local.controller + SCHEMA( "CBasePlayerController", "m_nTickBase"_hash ) );

		if ( seed_mode )
		{
			seed = g_shared.get_spread_seed( corrected_angles, shoot_tick );
			spread = g_shared.calculate_spread( seed, ctx.inaccuracy, ctx.spread, ctx.recoil_index, ctx.item_def_idx, ctx.num_bullets );

			math::vector3 forward{}, left{}, up{};
			math::helpers::angle_vectors_left( corrected_angles, &forward, &left, &up );

			bullet_dir = ( forward + left * spread.x + up * spread.y ).normalized( );
		}

		auto hit_pawn{ 0ull };
		shared::penetration::result pen{};
		shared::lagcomp::record* hit_record{ nullptr };
		auto found{ false };

		const auto gather_records = [ & ]( std::uintptr_t pawn ) -> std::array<shared::lagcomp::record*, 3>
			{
				std::array<shared::lagcomp::record*, 3> out{ nullptr, nullptr, nullptr };

				const auto records = g_shared.lc( ).get_valid_records( pawn );
				if ( records.empty( ) || !records.front( ) || !records.front( )->valid )
				{
					return out;
				}

				out[ 0 ] = records.front( );

				if ( config.backtrack.value )
				{
					if ( records.size( ) > 2 )
					{
						const auto mid = records.size( ) / 2;

						if ( records[ mid ] && records[ mid ]->valid )
						{
							out[ 1 ] = records[ mid ];
						}

						if ( records.back( ) && records.back( )->valid )
						{
							out[ 2 ] = records.back( );
						}
					}
					else if ( records.size( ) > 1 )
					{
						if ( records.back( ) && records.back( )->valid )
						{
							out[ 1 ] = records.back( );
						}
					}
				}

				return out;
			};

		for ( const auto& p : systems::g_entities.get_by_type( systems::entities::type::player ) )
		{
			if ( !p.ptr || p.ptr == local.controller )
			{
				continue;
			}

			if ( !memory::read<bool>( p.ptr + SCHEMA( "CCSPlayerController", "m_bPawnIsAlive"_hash ) ) )
			{
				continue;
			}

			const auto pawn_handle = memory::read<std::uint32_t>( p.ptr + SCHEMA( "CBasePlayerController", "m_hPawn"_hash ) );
			const auto pawn = systems::g_entities.lookup( pawn_handle );

			if ( !pawn || pawn == local.pawn )
			{
				continue;
			}

			const auto team = memory::read<std::int32_t>( pawn + SCHEMA( "C_BaseEntity", "m_iTeamNum"_hash ) );
			if ( !local.is_this_other_team( team ) )
			{
				continue;
			}

			const auto health = memory::read<std::int32_t>( pawn + SCHEMA( "C_BaseEntity", "m_iHealth"_hash ) );
			if ( health <= 0 )
			{
				continue;
			}

			if ( memory::read<bool>( pawn + SCHEMA( "C_CSPlayerPawn", "m_bGunGameImmunity"_hash ) ) )
			{
				continue;
			}

			const auto recs = gather_records( pawn );
			if ( !recs[ 0 ] )
			{
				continue;
			}

			const auto game_scene_node = memory::read<std::uintptr_t>( pawn + SCHEMA( "C_BaseEntity", "m_pGameSceneNode"_hash ) );
			const auto hitbox_set = systems::g_hitboxes.query( game_scene_node );

			for ( const auto rec : recs )
			{
				if ( !rec )
				{
					continue;
				}

				const auto skeleton = g_shared.lc( ).get_skeleton( *rec );

				if ( seed_mode )
				{
					for ( const auto& hb : hitbox_set )
					{
						if ( hb.bone < 0 || hb.bone >= 28 )
						{
							continue;
						}

						const auto& bone = skeleton[ hb.bone ];
						if ( bone.position.length_sqr( ) < 1.0f )
						{
							continue;
						}

						const auto capsule_start = bone.rotation.rotate_vector( hb.mins ) + bone.position;
						const auto capsule_end = bone.rotation.rotate_vector( hb.maxs ) + bone.position;
						const auto radius = hb.radius > 0.0f ? hb.radius * 0.9f : 1.8f;

						auto fraction{ 1.0f };
						if ( !g_shared.ray_vs_capsule( shoot_position, bullet_dir * ctx.range, capsule_start, capsule_end, radius, fraction ) )
						{
							continue;
						}

						const auto hitgroup = systems::g_hitboxes.hitgroup_from_hitbox( hb.index );

						if ( config.trigger_head_only.value && hitgroup != 1 )
						{
							continue;
						}

						const auto hit_point = shoot_position + bullet_dir * ctx.range * fraction;
						if ( config.check_smoke.value && is_line_through_smoke( shoot_position, hit_point ) )
						{
							continue;
						}

						const auto pen_ctx = g_shared.pen( ).prepare_target( pawn, rec );

						shared::penetration::result candidate_pen{};
						if ( !g_shared.pen( ).run( shoot_position, hit_point, pen_ctx, local.pawn, local.team, candidate_pen ) )
						{
							continue;
						}

						if ( candidate_pen.penetrated && candidate_pen.damage < static_cast< float >( config.min_damage.value ) )
						{
							continue;
						}

						if ( !found || candidate_pen.damage > pen.damage )
						{
							hit_pawn = pawn;
							hit_record = rec;
							pen = candidate_pen;
							found = true;
						}

						break;
					}
				}
				else
				{
					const systems::hitboxes::entry* closest_hb{ nullptr };
					auto closest_fov{ FLT_MAX };

					for ( const auto& entry : hitbox_set )
					{
						if ( entry.bone < 0 || entry.bone >= 28 )
						{
							continue;
						}

						const auto& bone = skeleton[ entry.bone ];
						if ( bone.position.length_sqr( ) < 1.0f )
						{
							continue;
						}

						const auto center = bone.rotation.rotate_vector( ( entry.mins + entry.maxs ) * 0.5f ) + bone.position;
						const auto aim = math::helpers::calculate_angle( shoot_position, center );
						const auto fov = math::helpers::angle_distance( corrected_angles, aim );

						if ( fov > 2.0f )
						{
							continue;
						}

						if ( fov < closest_fov )
						{
							closest_fov = fov;
							closest_hb = &entry;
						}
					}

					if ( !closest_hb )
					{
						continue;
					}

					const auto& bone = skeleton[ closest_hb->bone ];
					const auto target_point = bone.rotation.rotate_vector( ( closest_hb->mins + closest_hb->maxs ) * 0.5f ) + bone.position;

					if ( config.check_smoke.value && is_line_through_smoke( shoot_position, target_point ) )
					{
						continue;
					}

					const auto pen_ctx = g_shared.pen( ).prepare_target( pawn, rec );

					shared::penetration::result candidate_pen{};
					if ( !g_shared.pen( ).run( shoot_position, target_point, pen_ctx, local.pawn, local.team, candidate_pen ) )
					{
						continue;
					}

					const auto visible = !candidate_pen.penetrated;
					if ( !visible )
					{
						if ( !config.autowall.value )
						{
							continue;
						}

						if ( candidate_pen.damage < static_cast< float >( config.min_damage.value ) )
						{
							continue;
						}
					}

					if ( !found || candidate_pen.damage > pen.damage )
					{
						hit_pawn = pawn;
						hit_record = rec;
						pen = candidate_pen;
						found = true;
					}
				}
			}
		}

		if ( !found )
		{
			this->m_trigger_pending_pawn = 0;
			return;
		}

		if ( config.trigger_head_only.value && pen.hitgroup != 1 )
		{
			this->m_trigger_pending_pawn = 0;
			return;
		}

		if ( pen.damage < static_cast< float >( config.min_damage.value ) )
		{
			this->m_trigger_pending_pawn = 0;
			return;
		}

		if ( !seed_mode )
		{
			const auto skeleton = g_shared.lc( ).get_skeleton( *hit_record );
			const auto game_scene_node = memory::read<std::uintptr_t>( hit_pawn + SCHEMA( "C_BaseEntity", "m_pGameSceneNode"_hash ) );
			const auto hitbox_set = systems::g_hitboxes.query( game_scene_node );

			const systems::hitboxes::entry* best_hb{ nullptr };

			for ( const auto& entry : hitbox_set )
			{
				if ( entry.index == pen.hitbox )
				{
					best_hb = &entry;
					break;
				}
			}

			if ( best_hb && best_hb->bone >= 0 && best_hb->bone < 28 )
			{
				hit_record->apply( );
				const auto hc = g_shared.calculate_hitchance( shoot_position, corrected_angles, *best_hb, skeleton[ best_hb->bone ], ctx.inaccuracy, ctx.spread );
				hit_record->restore( );

				const auto min_hc = static_cast< float >( config.trigger_hitchance.value ) / 100.0f;
				if ( hc < min_hc && !g_shared.is_max_accuracy( ctx.inaccuracy ) )
				{
					this->m_trigger_pending_pawn = 0;
					return;
				}
			}

			const auto delay_ms = static_cast< float >( config.trigger_delay.value );

			if ( this->m_trigger_pending_pawn != hit_pawn )
			{
				this->m_trigger_pending_pawn = hit_pawn;
				this->m_trigger_delay_start = ctx.current_time;
			}

			const auto elapsed_ms = ( ctx.current_time - this->m_trigger_delay_start ) * 1000.0f;
			if ( elapsed_ms < delay_ms )
			{
				return;
			}
		}

		g_shared.last_shoot_tick( ) = memory::read<std::int32_t>( local.controller + SCHEMA( "CBasePlayerController", "m_nTickBase"_hash ) );

		const auto record_time = cstypes::tick_fraction::from_value( hit_record->simulation_time / cstypes::tick_interval );
		const auto input_history_size = cmd->csgo_user_cmd.input_history_size( );
		const auto history_angles = seed_mode ? corrected_angles : math::vector3{ view_angles.x - aim_punch.x, view_angles.y - aim_punch.y, 0.0f };

		for ( auto i = 0; i < input_history_size; ++i )
		{
			const auto entry = cmd->csgo_user_cmd.mutable_input_history( i );
			if ( !entry )
			{
				continue;
			}

			if ( const auto angles = entry->mutable_view_angles( ) )
			{
				angles->set_x( history_angles.x );
				angles->set_y( history_angles.y );
			}

			entry->set_render_tick_count( record_time.tick + 1 );
			entry->set_render_tick_fraction( 0.0f );
			entry->set_player_tick_count( shoot_tick );

			if ( entry->has_sv_interp0( ) )
			{
				const auto interp = entry->mutable_sv_interp0( );
				interp->set_src_tick( -1 );
				interp->set_dst_tick( -1 );
				interp->set_frac( 0.0f );
			}

			if ( entry->has_sv_interp1( ) )
			{
				const auto interp = entry->mutable_sv_interp1( );
				interp->set_src_tick( -1 );
				interp->set_dst_tick( -1 );
				interp->set_frac( 0.0f );
			}

			if ( entry->has_cl_interp( ) )
			{
				const auto interp = entry->mutable_cl_interp( );
				interp->set_frac( 0.0f );
			}
		}

		if ( seed_mode )
		{
			if ( const auto base = cmd->csgo_user_cmd.mutable_base( ) )
			{
				if ( const auto angles = base->mutable_viewangles( ) )
				{
					angles->set_x( history_angles.x );
					angles->set_y( history_angles.y );
				}
			}
		}

		const auto is_revolver_secondary =
			( ctx.item_def_idx == cstypes::item_definition_index::weapon_r8_revolver ) &&
			settings::g_combat.m_autos.revolver_secondary.value;

		if ( is_revolver_secondary )
		{
			cmd->buttons.value &= ~cstypes::command_buttons::in_attack;
			cmd->buttons.value_changed |= cstypes::command_buttons::in_attack;
			cmd->buttons.value_scroll &= ~cstypes::command_buttons::in_attack;

			cmd->buttons.value |= cstypes::command_buttons::in_second_attack;
			cmd->buttons.value_changed |= cstypes::command_buttons::in_second_attack;
			cmd->buttons.value_scroll |= cstypes::command_buttons::in_second_attack;

			if ( input_history_size > 0 )
			{
				cmd->csgo_user_cmd.set_attack2_start_history_index( input_history_size - 1 );
				cmd->csgo_user_cmd.set_attack1_start_history_index( -1 );
			}
		}
		else
		{
			cmd->buttons.value |= cstypes::command_buttons::in_attack;
			cmd->buttons.value_changed |= cstypes::command_buttons::in_attack;
			cmd->buttons.value_scroll |= cstypes::command_buttons::in_attack;

			if ( input_history_size > 0 )
			{
				cmd->csgo_user_cmd.set_attack1_start_history_index( input_history_size - 1 );
			}
		}

		this->m_trigger_release_time = ctx.current_time + random::hold_duration( );
	}

	void legit::apply_rcs( math::vector3& aim_angle, const math::vector3& aim_punch, int rand_min, int rand_max ) const
	{
		if ( aim_punch.length_sqr( ) < 0.0001f )
		{
			return;
		}

		const auto factor = this->compute_rcs_factor( rand_min, rand_max );

		aim_angle.x -= aim_punch.x * factor;
		aim_angle.y -= aim_punch.y * factor;
		math::helpers::normalize_angles( aim_angle );
	}

	void legit::update_standalone_rcs( const math::vector3& view_angles, const math::vector3& aim_punch, int amount, int rand_min, int rand_max, bool apply, const systems::local::snapshot& local )
	{
		const auto shots_fired = memory::read<int>( local.pawn + SCHEMA( "C_CSPlayerPawn", "m_iShotsFired"_hash ) );
		if ( shots_fired > 1 )
		{
			const auto factor = this->compute_rcs_factor( rand_min, rand_max );
			const auto scale = static_cast< float >( amount ) / 100.0f;

			const auto punch_scaled = math::vector3
			{
				aim_punch.x * scale * factor,
				aim_punch.y * scale * factor,
				0.0f
			};

			if ( apply )
			{
				auto new_angles = view_angles;
				new_angles.x += this->m_old_punch.x - punch_scaled.x;
				new_angles.y += this->m_old_punch.y - punch_scaled.y;
				math::helpers::normalize_angles( new_angles );

				systems::g_input.set_view_angles( new_angles );
			}

			this->m_old_punch = punch_scaled;
		}
		else
		{
			this->m_old_punch = {};
		}
	}

	float legit::compute_rcs_factor( int rand_min, int rand_max ) const
	{
		const auto seed = static_cast< std::uint32_t >( g_shared.ctx( ).current_time * 1000.0f );
		const auto t = static_cast< float >( seed % 1000 ) / 1000.0f;
		const auto min_scale = static_cast< float >( rand_min ) / 100.0f;
		const auto max_scale = static_cast< float >( rand_max ) / 100.0f;
		return min_scale + ( max_scale - min_scale ) * t;
	}

	void legit::draw_fov( xdraw::draw_list& draw_list, const math::vector3& view_angles, const math::vector3& aim_punch, float fov_degrees, const config::col& color, bool rcs_active ) const
	{
		const auto [screen_w, screen_h] = xdraw::viewport_size( );
		const auto sw = static_cast< float >( screen_w );
		const auto sh = static_cast< float >( screen_h );

		const auto camera_fov_rad = math::helpers::deg_to_rad( systems::g_view.fov( ) );
		const auto aimbot_fov_rad = math::helpers::deg_to_rad( fov_degrees );
		const auto radius = std::tanf( aimbot_fov_rad ) / std::tanf( camera_fov_rad * 0.5f ) * ( sw * 0.5f );

		auto offset_x{ 0.0f };
		auto offset_y{ 0.0f };

		if ( rcs_active )
		{
			const auto punch_magnitude = aim_punch.length_sqr( );
			const auto current_time = g_shared.ctx( ).current_time;

			if ( punch_magnitude > 0.5f )
			{
				this->m_last_significant_punch_time = current_time;
			}

			const auto time_since = current_time - this->m_last_significant_punch_time;
			if ( time_since < 0.3f && punch_magnitude > 0.01f )
			{
				auto corrected = view_angles;
				corrected.x -= aim_punch.x;
				corrected.y -= aim_punch.y;
				math::helpers::normalize_angles( corrected );

				math::vector3 center_dir{}, corrected_dir{};
				math::helpers::angle_vectors_left( view_angles, &center_dir );
				math::helpers::angle_vectors_left( corrected, &corrected_dir );

				const auto render_origin = systems::g_frame_data.origin( );
				const auto cs = systems::g_view.project( render_origin + center_dir * 1000.0f );
				const auto ns = systems::g_view.project( render_origin + corrected_dir * 1000.0f );

				if ( systems::g_view.projection_valid( cs ) && systems::g_view.projection_valid( ns ) )
				{
					offset_x = ( cs.x - ns.x ) * 0.5f;
					offset_y = ( cs.y - ns.y ) * 0.5f;
				}
			}
		}

		const auto cx = sw * 0.5f + offset_x;
		const auto cy = sh * 0.5f + offset_y;
		const auto& c = color.value;

		draw_list.circle( cx, cy, radius, xdraw::color{ c.r, c.g, c.b, c.a }, 1.5f, 64 );
	}

	void legit::auto_revolver( systems::input::usercmd* cmd, const systems::local::snapshot& local )
	{
		if ( !settings::g_combat.m_legitbot.enabled.value )
		{
			this->m_revolver_cock_ticks = 0;
			return;
		}

		if ( !g_shared.can_shoot( cmd, local.controller, false ) )
		{
			this->m_revolver_cock_ticks = 0;
			return;
		}

		if ( settings::g_combat.m_autos.revolver_secondary.value )
		{
			this->m_revolver_cock_ticks = 0;

			if ( cmd->buttons.value & cstypes::command_buttons::in_attack )
			{
				cmd->buttons.value &= ~cstypes::command_buttons::in_attack;
				cmd->buttons.value_changed |= cstypes::command_buttons::in_attack;
				cmd->buttons.value_scroll &= ~cstypes::command_buttons::in_attack;

				cmd->buttons.value |= cstypes::command_buttons::in_second_attack;
				cmd->buttons.value_changed |= cstypes::command_buttons::in_second_attack;
				cmd->buttons.value_scroll |= cstypes::command_buttons::in_second_attack;
			}

			if ( const auto base = cmd->csgo_user_cmd.mutable_base( ) )
			{
				for ( int i = 0; i < base->subtick_moves_size( ); ++i )
				{
					if ( const auto step = base->mutable_subtick_moves( i ) )
					{
						if ( step->button( ) == cstypes::command_buttons::in_attack )
						{
							step->set_button( cstypes::command_buttons::in_second_attack );
						}
					}
				}
			}

			if ( this->m_target.has_target( ) || ( cmd->buttons.value & cstypes::command_buttons::in_second_attack ) )
			{
				cmd->buttons.value |= cstypes::command_buttons::in_second_attack;
				cmd->buttons.value_changed |= cstypes::command_buttons::in_second_attack;
				cmd->buttons.value_scroll |= cstypes::command_buttons::in_second_attack;

				const auto history_index = cmd->csgo_user_cmd.input_history_size( ) - 1;
				if ( history_index >= 0 )
				{
					cmd->csgo_user_cmd.set_attack2_start_history_index( history_index );
					cmd->csgo_user_cmd.set_attack1_start_history_index( -1 );
				}
			}
			return;
		}

		if ( !settings::g_combat.m_autos.revolver.value )
		{
			this->m_revolver_cock_ticks = 0;
			return;
		}

		constexpr auto cock_ticks{ 13 };

		if ( this->m_target.has_target( ) || ( cmd->buttons.value & cstypes::command_buttons::in_attack ) )
		{
			cmd->buttons.value |= cstypes::command_buttons::in_attack;
			cmd->buttons.value_changed |= cstypes::command_buttons::in_attack;
			cmd->buttons.value_scroll |= cstypes::command_buttons::in_attack;

			const auto history_index = cmd->csgo_user_cmd.input_history_size( ) - 1;
			if ( history_index >= 0 )
			{
				cmd->csgo_user_cmd.set_attack1_start_history_index( history_index );
			}
			return;
		}

		if ( this->m_revolver_cock_ticks >= cock_ticks - 1 )
		{
			cmd->buttons.value &= ~cstypes::command_buttons::in_attack;
			cmd->buttons.value_changed |= cstypes::command_buttons::in_attack;
			cmd->buttons.value_scroll &= ~cstypes::command_buttons::in_attack;
			cmd->csgo_user_cmd.set_attack1_start_history_index( -1 );
			this->m_revolver_cock_ticks = 0;
			return;
		}

		cmd->buttons.value |= cstypes::command_buttons::in_attack;
		cmd->buttons.value_changed |= cstypes::command_buttons::in_attack;
		cmd->buttons.value_scroll |= cstypes::command_buttons::in_attack;

		const auto history_index = cmd->csgo_user_cmd.input_history_size( ) - 1;
		if ( history_index >= 0 )
		{
			cmd->csgo_user_cmd.set_attack1_start_history_index( history_index );
		}

		++this->m_revolver_cock_ticks;
	}

}
