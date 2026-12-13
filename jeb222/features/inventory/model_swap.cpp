#include <core/pch.hpp>
#include <core/memory.hpp>
#include <game/addresses.hpp>
#include <game/systems.hpp>
#include <features/features.hpp>
#include <core/settings.hpp>
#include <game/game_addresses.hpp>

namespace features::changer {

namespace {

	void safe_set_player_model( std::uintptr_t fn, std::uintptr_t pawn, const char* model_path )
	{
		__try
		{
			memory::call<void>( fn, pawn, model_path );
		}
		__except ( EXCEPTION_EXECUTE_HANDLER )
		{
		}
	}

}


	void agents::on_frame_stage_notify( )
	{
		const auto local = systems::g_local.get( );
		if ( !local.is_alive || systems::g_local.is_in_cinematic( ) || !local.pawn )
		{
			return;
		}

		const auto team = memory::safe_read<int>( local.pawn + SCHEMA( "C_BaseEntity", "m_iTeamNum"_hash ) ).value_or( 0 );
		const auto selected_def_index = ( team == 3 ) ? settings::g_changer.agents.ct_def : ( team == 2 ) ? settings::g_changer.agents.t_def : static_cast< std::int16_t >( 0 );

		const econ_item_system::item_def* selected{ nullptr };
		if ( selected_def_index != 0 )
		{
			selected = g_econ_item_system.find_def( selected_def_index );
		}

		if ( this->m_tracked_pawn != local.pawn )
		{
			this->m_original_model.clear( );
			this->m_overridden = false;
			this->m_applied_handle = 0;
			this->m_applied_def = 0;
			this->m_tracked_team = 0;
			this->m_tracked_pawn = local.pawn;
		}

		const auto game_scene_node = memory::safe_read<std::uintptr_t>( local.pawn + SCHEMA( "C_BaseEntity", "m_pGameSceneNode"_hash ) ).value_or( 0 );
		if ( !game_scene_node )
		{
			return;
		}

		const auto model_state = game_scene_node + SCHEMA( "CSkeletonInstance", "m_modelState"_hash );

		if ( !selected || selected->model_player.empty( ) )
		{
			if ( this->m_overridden && !this->m_original_model.empty( ) )
			{
				if ( const auto set_model = PATTERN( patterns::set_player_model ) )
				{
					safe_set_player_model( set_model, local.pawn, this->m_original_model.c_str( ) );
				}

				this->m_applied_handle = 0;
				this->m_applied_def = 0;
				this->m_tracked_team = 0;
				this->m_overridden = false;
			}
			return;
		}

		if ( !this->m_overridden && this->m_original_model.empty( ) )
		{
			const auto model_name_ptr = memory::safe_read<std::uintptr_t>( model_state + SCHEMA( "CModelState", "m_ModelName"_hash ) ).value_or( 0 );
			if ( model_name_ptr && memory::is_valid_address( model_name_ptr ) )
			{
				this->m_original_model = memory::read_string( model_name_ptr );
			}
		}

		const auto current_handle = memory::safe_read<std::uintptr_t>( model_state + SCHEMA( "CModelState", "m_hModel"_hash ) ).value_or( 0 );
		const auto selection_matches = ( this->m_applied_def == selected->def_index );
		const auto team_matches = ( this->m_tracked_team == team );
		const auto handle_matches = ( this->m_applied_handle != 0 && current_handle == this->m_applied_handle );

		if ( this->m_overridden && selection_matches && team_matches && handle_matches )
		{
			return;
		}

		if ( this->m_overridden && !team_matches )
		{
			this->m_original_model.clear( );
			this->m_overridden = false;

			const auto model_name_ptr = memory::safe_read<std::uintptr_t>( model_state + SCHEMA( "CModelState", "m_ModelName"_hash ) ).value_or( 0 );
			if ( model_name_ptr && memory::is_valid_address( model_name_ptr ) )
			{
				this->m_original_model = memory::read_string( model_name_ptr );
			}
		}

		const auto set_model = PATTERN( patterns::set_player_model );
		if ( !set_model )
		{
			return;
		}
		safe_set_player_model( set_model, local.pawn, selected->model_player.c_str( ) );

		this->m_applied_handle = memory::safe_read<std::uintptr_t>( model_state + SCHEMA( "CModelState", "m_hModel"_hash ) ).value_or( 0 );
		this->m_applied_def = selected->def_index;
		this->m_tracked_team = team;
		this->m_overridden = true;
	}

}
