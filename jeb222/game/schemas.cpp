#include <core/pch.hpp>
#include <core/memory.hpp>
#include <game/addresses.hpp>

#include <game/systems.hpp>

namespace systems {

	std::uint32_t schemas::lookup( const char* class_name, std::uint32_t field_hash )
	{
		if ( !addresses::globals::schema_system )
		{
			return 0;
		}

		const auto type_scope = memory::call_vfunc<std::uintptr_t>( addresses::globals::schema_system, 13, xs( "client.dll" ), nullptr );
		if ( !type_scope )
		{
			return 0;
		}

		auto class_info{ 0ull };
		memory::call_vfunc<void>( type_scope, 2, &class_info, class_name );

		if ( !class_info )
		{
			return 0;
		}

		const auto fields_ptr = memory::safe_read<std::uintptr_t>( class_info + 0x30 ).value_or( 0 );
		const auto field_count = memory::safe_read<std::uint16_t>( class_info + 0x24 ).value_or( 0 );

		if ( !fields_ptr || !field_count )
		{
			return 0;
		}

		for ( std::uint16_t i = 0; i < field_count; ++i )
		{
			const auto field_addr = fields_ptr + ( static_cast< std::size_t >( i ) * 0x20 );
			const auto name_ptr = memory::safe_read<std::uintptr_t>( field_addr ).value_or( 0 );

			if ( !name_ptr )
			{
				continue;
			}

			if ( fnv1a::runtime_hash( reinterpret_cast< const char* >( name_ptr ) ) == field_hash )
			{
				return memory::safe_read<std::uint32_t>( field_addr + 0x10 ).value_or( 0 );
			}
		}

		return 0;
	}

}
