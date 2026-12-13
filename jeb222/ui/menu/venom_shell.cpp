#include <core/pch.hpp>
#include <core/memory.hpp>
#include <game/addresses.hpp>
#include <core/settings.hpp>
#include <game/steam.hpp>

#include <ui/render_mgr.hpp>
#include <ui/menu/venom_menu.hpp>

#include <algorithm>
#include <cmath>

// VENOM menu shell, rewritten from scratch.
// Owns the window frame, flat navigation rail, header search, footer and
// page dispatch. Page bodies live in tab_*.cpp and keep every setting
// binding; this file only decides which page is shown and where.

namespace rendering {

        namespace detail {

                [[nodiscard]] static std::string to_lower_copy( std::string_view v )
                {
                        std::string out( v );
                        std::transform( out.begin( ), out.end( ), out.begin( ), [ ]( unsigned char c )
                                {
                                        return static_cast< char >( std::tolower( c ) );
                                } );
                        return out;
                }

                [[nodiscard]] static int parse_weapon_subtab( const std::string& category_lower )
                {
                        if ( category_lower.find( "pistols" ) != std::string::npos ) return 0;
                        if ( category_lower.find( "smg" ) != std::string::npos ) return 1;
                        if ( category_lower.find( "rifles" ) != std::string::npos ) return 2;
                        if ( category_lower.find( "shotguns" ) != std::string::npos ) return 3;
                        if ( category_lower.find( "snipers" ) != std::string::npos ) return 4;
                        if ( category_lower.find( "lmg" ) != std::string::npos ) return 5;
                        return 0;
                }

                // Maps a setting category (as stored in the config) to the
                // menu tab/subtab that hosts it. Used by search activation.
                [[nodiscard]] static std::pair<int, int> map_category_to_tab( const std::string& category_lower )
                {
                        if ( category_lower.find( "ragebot" ) != std::string::npos || category_lower.find( "anti aim" ) != std::string::npos || category_lower.find( "peek assistance" ) != std::string::npos || category_lower.find( "zeusbot" ) != std::string::npos || category_lower.find( "knifebot" ) != std::string::npos || category_lower.find( "autos" ) != std::string::npos )
                        {
                                return { 0, parse_weapon_subtab( category_lower ) };
                        }
                        if ( category_lower.find( "legitbot" ) != std::string::npos )
                        {
                                return { 0, parse_weapon_subtab( category_lower ) };
                        }
                        if ( category_lower.find( "enemy" ) != std::string::npos || category_lower.find( "player enemies" ) != std::string::npos )
                        {
                                return { 1, 0 };
                        }
                        if ( category_lower.find( "allies" ) != std::string::npos || category_lower.find( "teammate" ) != std::string::npos || category_lower.find( "friendly" ) != std::string::npos )
                        {
                                return { 1, 1 };
                        }
                        if ( category_lower.find( "local" ) != std::string::npos )
                        {
                                return { 1, 2 };
                        }
                        if ( category_lower.find( "knife" ) != std::string::npos || category_lower.find( "glove" ) != std::string::npos || category_lower.find( "agent" ) != std::string::npos || category_lower.find( "skin" ) != std::string::npos || category_lower.find( "paint" ) != std::string::npos || category_lower.find( "sticker" ) != std::string::npos || category_lower.find( "wear" ) != std::string::npos )
                        {
                                return { 2, 0 };
                        }
                        if ( category_lower.find( "scene" ) != std::string::npos || category_lower.find( "removals" ) != std::string::npos || category_lower.find( "weather" ) != std::string::npos || category_lower.find( "world" ) != std::string::npos || category_lower.find( "projectile" ) != std::string::npos || category_lower.find( "item" ) != std::string::npos || category_lower.find( "bomb" ) != std::string::npos || category_lower.find( "spectator" ) != std::string::npos || category_lower.find( "camera" ) != std::string::npos || category_lower.find( "viewmodel" ) != std::string::npos || category_lower.find( "hud" ) != std::string::npos || category_lower.find( "music" ) != std::string::npos || category_lower.find( "movement" ) != std::string::npos || category_lower.find( "bhop" ) != std::string::npos )
                        {
                                return { 3, 0 };
                        }
                        if ( category_lower.find( "config" ) != std::string::npos )
                        {
                                return { 4, 0 };
                        }
                        return { 3, 0 };
                }

                // Minimal line-drawn glyphs, sized to fit a 18px box at (cx, cy).
                static void draw_nav_glyph( xdraw::draw_list& dl, venom_menu::icon glyph, float cx, float cy, xdraw::color col )
                {
                        constexpr float r = 7.0f;
                        constexpr float t = 1.5f;
                        switch ( glyph )
                        {
                        case venom_menu::icon::crosshair:
                                dl.circle( cx, cy, r - 1.5f, col, t );
                                dl.line( cx, cy - r - 2.0f, cx, cy - r + 2.0f, col, t );
                                dl.line( cx, cy + r - 2.0f, cx, cy + r + 2.0f, col, t );
                                dl.line( cx - r - 2.0f, cy, cx - r + 2.0f, cy, col, t );
                                dl.line( cx + r - 2.0f, cy, cx + r + 2.0f, cy, col, t );
                                dl.circle_filled( cx, cy, 1.6f, col, 10 );
                                break;
                        case venom_menu::icon::eye:
                                dl.circle( cx, cy, r - 1.0f, col, t );
                                dl.circle_filled( cx, cy, 2.6f, col, 14 );
                                dl.line( cx - r - 1.0f, cy, cx - r + 3.0f, cy - 3.0f, col, t );
                                dl.line( cx + r + 1.0f, cy, cx + r - 3.0f, cy - 3.0f, col, t );
                                break;
                        case venom_menu::icon::globe:
                                dl.circle( cx, cy, r, col, t );
                                dl.line( cx - r, cy, cx + r, cy, col, t );
                                dl.line( cx, cy - r, cx, cy + r, col, t );
                                break;
                        case venom_menu::icon::sliders:
                                dl.line( cx - r, cy - 4.0f, cx + r, cy - 4.0f, col, t );
                                dl.line( cx - r, cy, cx + r, cy, col, t );
                                dl.line( cx - r, cy + 4.0f, cx + r, cy + 4.0f, col, t );
                                dl.circle_filled( cx - 3.0f, cy - 4.0f, 2.2f, col, 12 );
                                dl.circle_filled( cx + 3.5f, cy, 2.2f, col, 12 );
                                dl.circle_filled( cx - 1.0f, cy + 4.0f, 2.2f, col, 12 );
                                break;
                        case venom_menu::icon::star:
                                dl.line( cx, cy - r - 1.0f, cx, cy + r + 1.0f, col, t );
                                dl.line( cx - r - 1.0f, cy, cx + r + 1.0f, cy, col, t );
                                dl.line( cx - 5.0f, cy - 5.0f, cx + 5.0f, cy + 5.0f, col, t );
                                dl.line( cx + 5.0f, cy - 5.0f, cx - 5.0f, cy + 5.0f, col, t );
                                break;
                        case venom_menu::icon::folder:
                        default:
                                dl.rect( cx - r, cy - 5.0f, r * 2.0f, 11.0f, col, xdraw::corner_radius{ 2.0f }, t );
                                dl.line( cx - r, cy - 5.0f, cx - 3.0f, cy - 5.0f, col, t );
                                dl.line( cx - 3.0f, cy - 5.0f, cx - 1.0f, cy - 8.0f, col, t );
                                dl.line( cx - 1.0f, cy - 8.0f, cx + 3.0f, cy - 8.0f, col, t );
                                break;
                        }
                }

                static void draw_gear_glyph( xdraw::draw_list& dl, float cx, float cy, float r, xdraw::color col )
                {
                        dl.circle( cx, cy, r, col, 1.6f );
                        dl.circle( cx, cy, r * 0.42f, col, 1.6f );
                        for ( int i = 0; i < 6; ++i )
                        {
                                const auto a = static_cast< float >( i ) * 1.0471976f;
                                const auto dx = std::cos( a );
                                const auto dy = std::sin( a );
                                dl.line( cx + dx * r, cy + dy * r, cx + dx * ( r + 3.0f ), cy + dy * ( r + 3.0f ), col, 1.8f );
                        }
                }

        static xdraw::color lerp_color( xdraw::color a, xdraw::color b, float t )
                {
                        const auto u = std::clamp( t, 0.0f, 1.0f );
                        const auto ch = [ u ]( std::uint8_t x, std::uint8_t y ) -> std::uint8_t
                        {
                                return static_cast< std::uint8_t >( static_cast< float >( x ) + ( static_cast< float >( y ) - static_cast< float >( x ) ) * u + 0.5f );
                        };
                        return xdraw::color{ ch( a.r, b.r ), ch( a.g, b.g ), ch( a.b, b.b ), ch( a.a, b.a ) };
                }

                } // namespace detail

        void menu::initialize_graphics( )
        {
                if ( this->m_intro_base_graphics_ready )
                        return;

                // The VENOM shell draws its glyphs with lines, so no atlas icons
                // are required. Mark base graphics ready; the intro waits for
                // the font atlas declared by context::ui_assets_ready().
                if ( auto* srv = this->m_textures.user.resource.Get( ) ) { srv->Release( ); this->m_textures.user.resource.Detach( ); }
                this->m_intro_base_graphics_ready = true;
        }

        void menu::rebuild_search_index( )
        {
                this->m_search_entries.clear( );
                this->m_search_visible_indices.clear( );

                for ( auto* s : xui::binds::all( ) )
                {
                        if ( !s || s->name.empty( ) )
                                continue;

                        search_entry e{};
                        e.name = s->name;
                        e.category = s->category;
                        e.name_lower = detail::to_lower_copy( s->name );
                        e.category_lower = detail::to_lower_copy( s->category );
                        const auto [ tab, subtab ] = detail::map_category_to_tab( e.category_lower );
                        e.tab = tab;
                        e.subtab = subtab;
                        e.bind_key = s->bind.key;
                        this->m_search_entries.push_back( std::move( e ) );
                }
        }

        void menu::close_search( )
        {
                this->m_search_open = false;
                this->m_search_query.clear( );
                this->m_search_highlight = 0;
                this->m_search_visible_indices.clear( );
        }

        void menu::activate_search_result( const std::size_t index )
        {
                if ( index >= this->m_search_entries.size( ) )
                        return;
                const auto& chosen = this->m_search_entries[ index ];
                this->m_dashboard = false;
                this->m_tab = chosen.tab;
                this->m_subtab = chosen.subtab;
                this->m_search_open = false;
                xui::set_highlight_target( chosen.name, 1.2f );
        }

        void menu::draw_search_results( float x, float y, float w, float h )
        {
                xui::layout::set_cursor( x - this->m_x, y - this->m_y );

                this->m_search_visible_indices.clear( );
                const auto query_lower = detail::to_lower_copy( this->m_search_query );

                for ( std::size_t i = 0; i < this->m_search_entries.size( ); ++i )
                {
                        const auto& e = this->m_search_entries[ i ];
                        if ( e.name_lower.find( query_lower ) != std::string::npos || e.category_lower.find( query_lower ) != std::string::npos )
                        {
                                this->m_search_visible_indices.push_back( i );
                                if ( this->m_search_visible_indices.size( ) >= 50 )
                                        break;
                        }
                }

                if ( this->m_search_highlight < 0 )
                        this->m_search_highlight = 0;
                if ( !this->m_search_visible_indices.empty( ) && this->m_search_highlight >= static_cast< int >( this->m_search_visible_indices.size( ) ) )
                        this->m_search_highlight = static_cast< int >( this->m_search_visible_indices.size( ) ) - 1;

                auto& dl = xui::draw::current( );
                const float row_h = 30.0f;
                const float avail_h = std::max( 0.0f, h - 6.0f );
                const int visible_rows = static_cast< int >( std::min<float>( static_cast< float >( this->m_search_visible_indices.size( ) ), avail_h / row_h ) );

                if ( this->m_search_visible_indices.empty( ) )
                {
                        dl.text( x + 4.0f, y + 8.0f, "no settings match \"" + this->m_search_query + "\"", tokens::col_text_dim );
                        return;
                }

                const int scroll = std::clamp( this->m_search_highlight - visible_rows + 1, 0, std::max( 0, static_cast< int >( this->m_search_visible_indices.size( ) ) - visible_rows ) );

                for ( int row = 0; row < visible_rows; ++row )
                {
                        const int idx = scroll + row;
                        if ( idx < 0 || idx >= static_cast< int >( this->m_search_visible_indices.size( ) ) )
                                continue;

                        const auto& e = this->m_search_entries[ this->m_search_visible_indices[ static_cast< std::size_t >( idx ) ] ];
                        const auto ry = y + 2.0f + static_cast< float >( row ) * row_h;
                        const auto highlighted = idx == this->m_search_highlight;

                        if ( highlighted )
                        {
                                dl.rect_filled( x, ry, w, row_h - 4.0f, xdraw::color{ 181, 255, 50, 36 }, xdraw::corner_radius{ 8.0f } );
                                dl.rect_filled( x, ry + 4.0f, 3.0f, row_h - 12.0f, tokens::col_accent, xdraw::corner_radius{ 1.5f } );
                        }
                        dl.text( x + 12.0f, ry + 4.0f, e.name, highlighted ? tokens::col_text : tokens::col_text_dim );
                        if ( !e.category.empty( ) )
                        {
                                xdraw::push_font( rendering::g_fonts.gui_font[ rendering::fonts::size::petite ] );
                                dl.text( x + w - xdraw::measure_text( e.category ).first - 12.0f, ry + 7.0f, e.category, tokens::col_text_dim );
                                xdraw::pop_font( );
                        }
                }
        }

        bool menu::draw_intro( )
        {
                if ( this->m_intro_finished )
                        return false;

                auto& dl = xdraw::get( xdraw::layer::top );
                this->m_intro_elapsed += xdraw::delta_time( );
                this->m_intro_bar_phase += xdraw::delta_time( );

                const auto ready = g_context.ui_assets_ready( );
                if ( ready && this->m_intro_assets_ready_at < 0.0f )
                        this->m_intro_assets_ready_at = this->m_intro_elapsed;

                const auto elapsed = this->m_intro_elapsed;
                const auto phase = std::min( 1.0f, elapsed / 0.9f );
                const auto fade = std::min( 1.0f, elapsed / 0.25f );

                if ( ready && phase >= 0.35f )
                {
                        this->m_intro_finished = true;
                        return false;
                }

                const auto [screen_w, screen_h] = xdraw::viewport_size( );
                dl.rect_filled( 0.0f, 0.0f, static_cast< float >( screen_w ), static_cast< float >( screen_h ), xdraw::color{ 9, 11, 10, static_cast< std::uint8_t >( 242.0f * fade ) } );

                auto accent = tokens::col_accent;
                accent.a = static_cast< std::uint8_t >( 255.0f * fade );
                const auto cx = static_cast< float >( screen_w ) * 0.5f;
                const auto cy = static_cast< float >( screen_h ) * 0.5f;

                dl.rect_filled( cx - 26.0f, cy - 62.0f, 52.0f, 52.0f, accent, xdraw::corner_radius{ 12.0f } );
                dl.line( cx - 12.0f, cy - 46.0f, cx, cy - 26.0f, xdraw::color{ 9, 11, 10, accent.a }, 4.0f );
                dl.line( cx, cy - 26.0f, cx + 12.0f, cy - 46.0f, xdraw::color{ 9, 11, 10, accent.a }, 4.0f );

                xdraw::push_font( rendering::g_fonts.gui_font_bold[ rendering::fonts::size::big ] );
                auto text_col = tokens::col_text;
                text_col.a = accent.a;
                const auto title = "VENOM";
                dl.text( cx - xdraw::measure_text( title ).first * 0.5f, cy + 4.0f, title, text_col );
                xdraw::pop_font( );

                xdraw::push_font( rendering::g_fonts.gui_font[ rendering::fonts::size::petite ] );
                auto dim_col = tokens::col_text_dim;
                dim_col.a = accent.a;
                const auto sub = "DARK INDUSTRIAL";
                dl.text( cx - xdraw::measure_text( sub ).first * 0.5f, cy + 42.0f, sub, dim_col );
                xdraw::pop_font( );

                const float bar_w = 220.0f;
                const float bar_x = cx - bar_w * 0.5f;
                const float bar_y = cy + 78.0f;
                dl.rect_filled( bar_x, bar_y, bar_w, 4.0f, xdraw::color{ 27, 36, 28, accent.a }, xdraw::corner_radius{ 2.0f } );
                dl.rect_filled( bar_x, bar_y, bar_w * phase, 4.0f, accent, xdraw::corner_radius{ 2.0f } );

                return true;
        }

        void menu::apply_saved_cursor( )
        {
                if ( !this->m_has_saved_cursor )
                        return;
                SetCursorPos( this->m_saved_cursor_x, this->m_saved_cursor_y );
        }

        void menu::try_load_user_avatar( )
        {
                if ( this->m_textures.user.resource )
                        return;

                this->m_user_avatar_retry_delay -= xdraw::delta_time( );
                if ( this->m_user_avatar_retry_delay > 0.0f )
                        return;
                this->m_user_avatar_retry_delay = 1.0f;

                const auto steam_id = steam::user::get_steam_id( );
                if ( !steam_id )
                        return;

                const auto image = steam::friends::get_medium_friend_avatar( steam_id );
                if ( image <= 0 )
                        return;

                std::uint32_t width{}, height{};
                if ( !steam::utils::get_image_size( image, &width, &height ) || !width || !height )
                        return;

                std::vector<std::uint8_t> rgba( width * height * 4 );
                if ( !steam::utils::get_image_rgba( image, rgba.data( ), static_cast< int >( rgba.size( ) ) ) )
                        return;

                this->m_textures.user.resource = xdraw::create_srv_from_rgba( rgba.data( ), static_cast< int >( width ), static_cast< int >( height ) );
                this->m_textures.user.width = static_cast< int >( width );
                this->m_textures.user.height = static_cast< int >( height );
        }

        void menu::draw_theme_swatches( float, float )
        {
                // VENOM is a fixed palette; swatches from the old shell are gone.
        }

        void menu::apply_theme_preset( int index )
        {
                this->m_theme_preset = std::clamp( index, 0, 4 );
                tokens::col_accent = xdraw::color{ 181, 255, 50, 255 };
                tokens::col_text = xdraw::color{ 240, 245, 237, 250 };
                tokens::col_text_dim = xdraw::color{ 132, 145, 132, 232 };
                tokens::col_card = xdraw::color{ 21, 27, 22, 235 };
                tokens::col_elevated = xdraw::color{ 27, 36, 28, 240 };
                tokens::col_dark = xdraw::color{ 9, 11, 10, 245 };
                settings::g_misc.m_hud_accent.color = tokens::col_accent;
        }

	void menu::sync_theme_style( ) const
	{
		// VENOM Dark Industrial palette. HUD accent settings do not recolor the menu.
		tokens::col_accent = xdraw::color{ 181, 255, 50, 255 }; // VENOM #B5FF32
		tokens::col_text = xdraw::color{ 240, 245, 237, 250 }; // #F0F5ED
		tokens::col_text_dim = xdraw::color{ 132, 145, 132, 232 }; // #849184
		tokens::col_card = xdraw::color{ 21, 27, 22, 235 }; // #151B16
		tokens::col_elevated = xdraw::color{ 27, 36, 28, 240 }; // #1B241C
		tokens::col_dark = xdraw::color{ 9, 11, 10, 245 }; // #090B0A

		auto& style = xui::ctx( ).style;
		style.accent = tokens::col_accent;
		style.rounding = 16.0f;
		style.window_bg = xdraw::color{ 9, 11, 10, 248 };
		style.child_bg = xdraw::color{ 21, 27, 22, 240 };
		style.child_border = xdraw::color{ 41, 53, 42, 255 };
		style.border_thickness = 1.0f;
		style.item_spacing_x = 12.0f;
		style.item_spacing_y = 13.0f;
		style.window_bottom_reserve = 0.0f;
		style.checkbox_size = 19.0f;
		style.checkbox_rounding = 6.0f;
		style.checkbox_bg = xdraw::color{ 27, 36, 28, 245 };
		style.checkbox_border = xdraw::color{ 41, 53, 42, 255 };
		style.checkbox_mark = tokens::col_accent;
		style.checkbox_mark_icon = xdraw::color{ 9, 11, 10, 255 };
		style.slider_h = 8.0f;
		style.slider_track = xdraw::color{ 27, 36, 28, 245 };
		style.slider_fill = tokens::col_accent;
		style.button_bg = xdraw::color{ 27, 36, 28, 245 };
		style.button_border = xdraw::color{ 41, 53, 42, 255 };
		style.button_hovered = xdraw::color{ 139, 234, 36, 255 }; // #8BEA24
		style.button_active = tokens::col_accent;
		style.button_rounding = 12.0f;
		style.keybind_bg = style.button_bg;
		style.keybind_border = style.button_border;
		style.keybind_waiting = tokens::col_accent;
		style.combo_bg = xdraw::color{ 21, 27, 22, 248 };
		style.combo_border = xdraw::color{ 41, 53, 42, 255 };
		style.combo_arrow = tokens::col_text_dim;
		style.combo_hovered = xdraw::color{ 27, 36, 28, 248 };
		style.combo_popup_bg = xdraw::color{ 16, 20, 17, 252 }; // #101411
		style.combo_popup_border = xdraw::color{ 41, 53, 42, 255 };
		style.combo_popup_item_hovered = tokens::col_card;
		style.combo_popup_item_selected = tokens::col_accent.alpha( 56 );
		style.popup_bg = style.combo_popup_bg;
		style.popup_border = style.combo_popup_border;
		style.picker_bg = xdraw::color{ 21, 27, 22, 248 };
		style.picker_border = style.combo_popup_border;
		style.picker_popup_bg = style.combo_popup_bg;
		style.picker_popup_border = style.combo_popup_border;
		style.swatch_w = 28.0f;
		style.swatch_h = 18.0f;
		style.color_swatch_rounding = 6.0f;
		style.text_input_bg = xdraw::color{ 21, 27, 22, 248 };
		style.text_input_border = xdraw::color{ 41, 53, 42, 255 };
		style.separator = xdraw::color{ 41, 53, 42, 255 };
		style.keybind_w = 96.0f;
		style.keybind_h = 26.0f;
		style.keybind_rounding = 8.0f;
		style.combo_h = 28.0f;
		style.combo_item_h = 26.0f;
		style.combo_rounding = 9.0f;
		style.popup_rounding = 12.0f;
		style.combo_popup_rounding = 12.0f;
		style.picker_popup_rounding = 12.0f;
		style.text_input_h = 28.0f;
		style.text_input_rounding = 9.0f;
		style.slider_rounding = 3.0f;
		style.window_pad_x = 18.0f;
		style.window_pad_y = 16.0f;
		style.frame_pad_x = 10.0f;
		style.frame_pad_y = 6.0f;
		style.window_border = xdraw::color{ 41, 53, 42, 255 };
		style.text = tokens::col_text;
		style.text_dim = tokens::col_text_dim;
		style.accent = tokens::col_accent;
	}

        void menu::shutdown( ) const
        {
                if ( this->m_open )
                {
                        memory::call_vfunc<void>( addresses::globals::input_system, 76, this->m_saved_relative_mouse != 0 );
                }
        }

        // Flat navigation rail: brand block, section captions with plain rows,
        // user card at the bottom. No collapsible groups, no header band.
        void menu::draw_sidebar( )
        {
                if ( this->is_skin_popup_open( ) )
                        return;

                auto& dl = xui::draw::current( );
                const auto& input = xui::ctx( ).input;

                const float wx = this->m_x;
                const float wy = this->m_y;
                const float wh = this->m_h;
                const float rail_w = venom_menu::k_rail_w;
                const float pad = venom_menu::k_rail_pad;
                const float fade = xui::ease::out_cubic( xui::anim::lerp( xui::fnv1a( "venom_rail_open" ), this->m_open ? 1.0f : 0.0f, 9.0f, 0.0f ) );

                // Rail surface: solid sidebar panel with an acid spine on the left edge.
                dl.rect_filled( wx, wy, rail_w, wh, xdraw::color{ 16, 20, 17, static_cast< std::uint8_t >( 255.0f * fade ) }, xdraw::corner_radius{ 16.0f, 0.0f, 0.0f, 16.0f } );
                dl.rect_filled( wx, wy, rail_w - 1.0f, wh, xdraw::color{ 16, 20, 17, 0 }, xdraw::corner_radius{ 16.0f, 0.0f, 0.0f, 16.0f } );
                dl.rect( wx, wy, rail_w, wh, xdraw::color{ 41, 53, 42, static_cast< std::uint8_t >( 255.0f * fade ) }, xdraw::corner_radius{ 16.0f, 0.0f, 0.0f, 16.0f }, 1.0f );
                dl.line( wx + rail_w - 0.5f, wy + 1.0f, wx + rail_w - 0.5f, wy + wh - 1.0f, xdraw::color{ 41, 53, 42, static_cast< std::uint8_t >( 255.0f * fade ) }, 1.0f );

                // Brand block.
                const float brand_y = wy + 18.0f;
                dl.rect_filled( wx + pad, brand_y, 44.0f, 44.0f, tokens::col_accent.alpha( static_cast< std::uint8_t >( 255.0f * fade ) ), xdraw::corner_radius{ 12.0f } );
                dl.line( wx + pad + 14.0f, brand_y + 13.0f, wx + pad + 22.0f, brand_y + 31.0f, tokens::col_dark, 4.0f );
                dl.line( wx + pad + 22.0f, brand_y + 31.0f, wx + pad + 30.0f, brand_y + 13.0f, tokens::col_dark, 4.0f );

                xdraw::push_font( rendering::g_fonts.gui_font_bold[ rendering::fonts::size::big ] );
                dl.text( wx + pad + 56.0f, brand_y + 1.0f, "VENOM", tokens::col_text.alpha( static_cast< std::uint8_t >( 250.0f * fade ) ) );
                xdraw::pop_font( );
                xdraw::push_font( rendering::g_fonts.gui_font[ rendering::fonts::size::petite ] );
                dl.text( wx + pad + 57.0f, brand_y + 26.0f, "DARK INDUSTRIAL", tokens::col_text_dim.alpha( static_cast< std::uint8_t >( 232.0f * fade ) ) );
                xdraw::pop_font( );

                dl.rect_filled( wx + pad, brand_y + 58.0f, 34.0f, 3.0f, tokens::col_accent.alpha( static_cast< std::uint8_t >( 255.0f * fade ) ), xdraw::corner_radius{ 1.5f } );
                dl.line( wx + pad + 40.0f, brand_y + 59.5f, wx + rail_w - pad, brand_y + 59.5f, xdraw::color{ 41, 53, 42, static_cast< std::uint8_t >( 255.0f * fade ) }, 1.0f );

                const bool nav_enabled = !xui::ctx( ).overlay_blocking( ) && !this->m_font_settings_open;

                float nav_y = brand_y + 74.0f;
                const char* last_section = nullptr;

                for ( int i = 0; i < venom_menu::k_nav_count; ++i )
                {
                        const auto& item = venom_menu::k_nav[ i ];

                        if ( last_section == nullptr || std::string_view( item.section ) != std::string_view( last_section ) )
                        {
                                nav_y += venom_menu::k_section_h * 0.55f;
                                xdraw::push_font( rendering::g_fonts.gui_font[ rendering::fonts::size::petite ] );
                                dl.text( wx + pad, nav_y, item.section, tokens::col_text_dim.alpha( static_cast< std::uint8_t >( 200.0f * fade ) ) );
                                xdraw::pop_font( );
                                nav_y += venom_menu::k_section_h * 0.62f;
                                last_section = item.section;
                        }

                        const bool active = !this->m_search_open && !this->m_dashboard && this->m_tab == item.tab
                                && ( item.tab != 0 || this->m_combat_mode == item.mode )
                                && ( item.tab != 1 || this->m_visuals_world == item.world )
                                && ( item.tab != 3 || this->m_subtab == item.subtab );

                        const xui::rect row{ wx + pad, nav_y, rail_w - pad * 2.0f, venom_menu::k_nav_row_h };
                        const bool hovered = nav_enabled && input.in_rect( row );
                        const auto hover_t = xui::anim::lerp( xui::fnv1a( "venom_nav_h" ) + i, hovered ? 1.0f : 0.0f, 11.0f );
                        const auto active_t = xui::anim::lerp( xui::fnv1a( "venom_nav_a" ) + i, active ? 1.0f : 0.0f, 11.0f );

                        if ( hover_t > 0.01f || active_t > 0.01f )
                        {
                                const auto bg = xui::lerp( xdraw::color{ 21, 27, 22, 0 }, xdraw::color{ 21, 27, 22, 255 }, hover_t );
                                dl.rect_filled( row.x, row.y, row.w, row.h, bg.alpha( static_cast< std::uint8_t >( 255.0f * fade ) ), xdraw::corner_radius{ 10.0f } );
                        }
                        if ( active_t > 0.01f )
                        {
                                dl.rect_filled( row.x, row.y, row.w, row.h, xdraw::color{ 27, 36, 28, static_cast< std::uint8_t >( 235.0f * active_t * fade ) }, xdraw::corner_radius{ 10.0f } );
                                dl.rect( row.x, row.y, row.w, row.h, xdraw::color{ 41, 53, 42, static_cast< std::uint8_t >( 255.0f * active_t * fade ) }, xdraw::corner_radius{ 10.0f }, 1.0f );
                                dl.rect_filled( row.x, row.y + 8.0f, 3.5f, row.h - 16.0f, tokens::col_accent.alpha( static_cast< std::uint8_t >( 255.0f * active_t * fade ) ), xdraw::corner_radius{ 1.75f } );
                        }

                        auto glyph_col = xui::lerp( tokens::col_text_dim, tokens::col_text, hover_t );
                        if ( active )
                                glyph_col = tokens::col_accent;
                        glyph_col.a = static_cast< std::uint8_t >( 255.0f * fade );
                        detail::draw_nav_glyph( dl, item.glyph, row.x + 20.0f, row.center_y( ), glyph_col );

                        auto label_col = xui::lerp( tokens::col_text_dim, tokens::col_text, std::max( hover_t, active_t ) );
                        label_col.a = static_cast< std::uint8_t >( 250.0f * fade );
                        dl.text( row.x + 40.0f, row.y + 10.0f, item.label, label_col );

                        if ( active_t > 0.01f )
                        {
                                dl.circle_filled( row.x + row.w - 14.0f, row.center_y( ), 3.0f, tokens::col_accent.alpha( static_cast< std::uint8_t >( 255.0f * active_t * fade ) ), 12 );
                        }

                        if ( nav_enabled && hovered && input.mouse_clicked )
                        {
                                this->m_dashboard = false;
                                this->m_tab = item.tab;
                                if ( item.tab == 0 ) this->m_combat_mode = item.mode;
                                else if ( item.tab == 1 ) this->m_visuals_world = item.world;
                                else if ( item.tab == 3 ) this->m_subtab = item.subtab;
                                else this->m_subtab = 0;
                                this->close_search( );
                        }

                        nav_y += venom_menu::k_nav_row_h + venom_menu::k_nav_gap;
                }

                // User card pinned to the rail bottom. Click opens Library,
                // the gear toggles the settings/music popup.
                const float card_y = wy + wh - venom_menu::k_user_card_h - 14.0f;
                const xui::rect card{ wx + pad, card_y, rail_w - pad * 2.0f, venom_menu::k_user_card_h };
                const bool card_hovered = !xui::ctx( ).overlay_blocking( ) && input.in_rect( card );
                const auto card_hover_t = xui::anim::lerp( xui::fnv1a( "venom_user_card_h" ), card_hovered ? 1.0f : 0.0f, 11.0f );

                dl.rect_filled( card.x, card.y, card.w, card.h, xdraw::color{ 21, 27, 22, static_cast< std::uint8_t >( 240.0f * fade ) }, xdraw::corner_radius{ 12.0f } );
                dl.rect( card.x, card.y, card.w, card.h, detail::lerp_color( xdraw::color{ 41, 53, 42, 255 }, tokens::col_accent, card_hover_t * 0.6f ).alpha( static_cast< std::uint8_t >( 255.0f * fade ) ), xdraw::corner_radius{ 12.0f }, 1.0f );

                if ( this->m_textures.user.resource )
                {
                        dl.image( card.x + 10.0f, card.y + 10.0f, 44.0f, 44.0f, this->m_textures.user.resource.Get( ), tokens::col_text.alpha( static_cast< std::uint8_t >( 255.0f * fade ) ) );
                }
                else
                {
                        dl.circle_filled( card.x + 32.0f, card.center_y( ), 22.0f, xdraw::color{ 27, 36, 28, static_cast< std::uint8_t >( 255.0f * fade ) }, 28 );
                        xdraw::push_font( rendering::g_fonts.gui_font_bold[ rendering::fonts::size::normal ] );
                        dl.text( card.x + 32.0f - xdraw::measure_text( "V" ).first * 0.5f, card.center_y( ) - 9.0f, "V", tokens::col_accent.alpha( static_cast< std::uint8_t >( 255.0f * fade ) ) );
                        xdraw::pop_font( );
                }
                dl.circle_filled( card.x + 46.0f, card.y + 50.0f, 5.0f, tokens::col_accent.alpha( static_cast< std::uint8_t >( 255.0f * fade ) ), 14 );
                dl.circle( card.x + 46.0f, card.y + 50.0f, 5.0f, xdraw::color{ 9, 11, 10, static_cast< std::uint8_t >( 255.0f * fade ) }, 1.5f );

                dl.text( card.x + 62.0f, card.y + 13.0f, "VENOM USER", tokens::col_text.alpha( static_cast< std::uint8_t >( 250.0f * fade ) ) );
                xdraw::push_font( rendering::g_fonts.gui_font[ rendering::fonts::size::petite ] );
                dl.text( card.x + 62.0f, card.y + 34.0f, "online", tokens::col_text_dim.alpha( static_cast< std::uint8_t >( 232.0f * fade ) ) );
                xdraw::pop_font( );

                if ( card_hovered && input.mouse_clicked && !this->m_font_settings_open )
                {
                        this->m_dashboard = false;
                        this->m_tab = 4;
                        this->m_subtab = 0;
                        this->close_search( );
                }

                const xui::rect gear{ card.x + card.w - 40.0f, card.center_y( ) - 14.0f, 28.0f, 28.0f };
                const bool gear_hovered = !xui::ctx( ).overlay_blocking( ) && input.in_rect( gear );
                const auto gear_t = xui::anim::lerp( xui::fnv1a( "venom_gear_h" ), gear_hovered || this->m_font_settings_open ? 1.0f : 0.0f, 12.0f );
                if ( gear_t > 0.01f )
                        dl.rect_filled( gear.x, gear.y, gear.w, gear.h, xdraw::color{ 27, 36, 28, static_cast< std::uint8_t >( 255.0f * gear_t * fade ) }, xdraw::corner_radius{ 8.0f } );
                auto gear_col = xui::lerp( tokens::col_text_dim, tokens::col_accent, gear_t );
                gear_col.a = static_cast< std::uint8_t >( 255.0f * fade );
                detail::draw_gear_glyph( dl, gear.center_x( ), gear.center_y( ), 7.0f, gear_col );

                if ( gear_hovered && input.mouse_clicked )
                        this->m_font_settings_open = !this->m_font_settings_open;

                // Off-visuals popup: music player toggles bound to the real settings.
                if ( this->m_tab != 1 && this->m_font_settings_open )
                {
                        const xui::rect popup{ card.x, card.y - 196.0f, card.w, 186.0f };
                        const bool popup_hovered = popup.contains( input.mouse_x, input.mouse_y );
                        if ( input.mouse_clicked && !popup_hovered && !gear.contains( input.mouse_x, input.mouse_y ) && !card.contains( input.mouse_x, input.mouse_y ) && !xui::ctx( ).overlay_blocking( ) )
                                this->m_font_settings_open = false;

                        dl.rect_filled_blurred( popup.x, popup.y, popup.w, popup.h, xdraw::corner_radius{ 12.0f } );
                        dl.rect_filled( popup.x, popup.y, popup.w, popup.h, xdraw::color{ 16, 20, 17, 252 }, xdraw::corner_radius{ 12.0f } );
                        dl.rect( popup.x, popup.y, popup.w, popup.h, xdraw::color{ 41, 53, 42, 255 }, xdraw::corner_radius{ 12.0f }, 1.0f );
                        dl.rect_filled( popup.x + 12.0f, popup.y + 10.0f, 26.0f, 3.0f, tokens::col_accent, xdraw::corner_radius{ 1.5f } );
                        xdraw::push_font( rendering::g_fonts.gui_font[ rendering::fonts::size::petite ] );
                        dl.text( popup.x + 12.0f, popup.y + 18.0f, "MUSIC PLAYER", tokens::col_text_dim );
                        xdraw::pop_font( );

                        auto& mp = settings::g_misc.m_music_player;
                        xui::layout::set_cursor( popup.x + 12.0f - wx, popup.y + 38.0f - wy );
                        xui::checkbox( "enabled", mp.enabled );
                        xui::checkbox( "loop playlist", mp.loop_playlist );
                        xui::checkbox( "loop track", mp.loop_track );
                        xui::checkbox( "shuffle", mp.shuffle );
                        xui::checkbox( "auto next", mp.auto_next );
                }
        }

        void menu::draw( )
        {
                if ( this->m_last_open != this->m_open )
                {
                        if ( this->m_open )
                        {
                                this->m_saved_relative_mouse = memory::read<std::uint8_t>( addresses::globals::input_system + 84 );
                                memory::call_vfunc<void>( addresses::globals::input_system, 76, false );
                                this->apply_saved_cursor( );
                        }
                        else
                        {
                                POINT pt{};
                                if ( GetCursorPos( &pt ) )
                                { this->m_saved_cursor_x = pt.x; this->m_saved_cursor_y = pt.y; this->m_has_saved_cursor = true; }
                                memory::call_vfunc<void>( addresses::globals::input_system, 76, this->m_saved_relative_mouse != 0 );
                        }
                        this->m_last_open = this->m_open;
                }

                if ( !g_context.ui_assets_ready( ) ) { this->draw_intro( ); return; }
                if ( this->draw_intro( ) ) return;

                if ( !this->m_open )
                {
                        const auto dt = xdraw::delta_time( );
                        this->m_open_anim += ( 0.0f - this->m_open_anim ) * std::min( 16.0f * dt, 1.0f );
                        if ( this->m_open_anim < 0.01f )
                        { this->m_open_anim = 0.0f; xui::begin( ); xui::end( ); return; }
                }

                this->try_load_user_avatar( );

                xui::begin( );
                this->sync_theme_style( );
                {
                        const auto dt = xdraw::delta_time( );
                        const auto tgt = this->m_open ? 1.0f : 0.0f;
                        this->m_open_anim += ( tgt - this->m_open_anim ) * std::min( ( this->m_open ? 14.0f : 16.0f ) * dt, 1.0f );
                        if ( this->m_open_anim < 0.01f && !this->m_open ) { xui::end( ); return; }

                        const auto mr = xui::ease::out_cubic( this->m_open_anim );

                        static bool centered{ false };
                        if ( !centered )
                        {
                                const auto [ sw, sh ] = xdraw::viewport_size( );
                                if ( sw > 0 && sh > 0 )
                                { this->m_x = std::round( ( sw - this->m_w ) * 0.5f ); this->m_y = std::round( ( sh - this->m_h ) * 0.5f ); centered = true; }
                        }

                        const auto wx = this->m_x;
                        const auto wy = this->m_y;
                        const auto ww = this->m_w;
                        const auto wh = this->m_h;

                        const float rail_w = venom_menu::k_rail_w;
                        const float content_x = wx + rail_w + venom_menu::k_content_inset;
                        const float content_w = ww - ( content_x - wx ) - venom_menu::k_content_right_inset;
                        const float title_y = wy + 20.0f;
                        const float body_y = title_y + 52.0f;
                        const float footer_y = wy + wh - venom_menu::k_footer_h;
                        const float body_h = footer_y - body_y - 14.0f;

                        // Search field lives in the header row, right aligned.
                        const float search_w = 280.0f;
                        const float search_x = content_x + content_w - venom_menu::k_content_pad - search_w;

                        // Drag by the title row or the brand block, never by the search field.
                        auto& drag_input = xui::ctx( ).input;
                        static bool venom_dragging{ false };
                        const xui::rect drag_area{ wx + rail_w + venom_menu::k_content_inset, title_y - 8.0f, std::max( 0.0f, search_x - ( wx + rail_w + venom_menu::k_content_inset ) ), 44.0f };
                        const xui::rect brand_area{ wx, wy, rail_w, venom_menu::k_brand_h + 24.0f };
                        if ( drag_input.mouse_released )
                                venom_dragging = false;
                        if ( this->m_open_anim >= 0.98f && !xui::ctx( ).overlay_blocking( ) && drag_input.mouse_clicked && ( drag_input.in_rect( drag_area ) || drag_input.in_rect( brand_area ) ) )
                                venom_dragging = true;
                        if ( venom_dragging && drag_input.mouse_down )
                        {
                                const auto [ viewport_w, viewport_h ] = xdraw::viewport_size( );
                                this->m_x += drag_input.mouse_delta_x( );
                                this->m_y += drag_input.mouse_delta_y( );
                                this->m_x = std::clamp( this->m_x, 0.0f, std::max( 0.0f, viewport_w - this->m_w ) );
                                this->m_y = std::clamp( this->m_y, 0.0f, std::max( 0.0f, viewport_h - this->m_h ) );
                        }

                        float bx = wx, by = wy, bw = ww, bh = wh;
                        if ( !xui::begin_window( "##venom_menu", bx, by, bw, bh, false, venom_menu::k_min_w, venom_menu::k_min_h, mr, false ) ) { xui::end( ); return; }
                        auto& dl = xui::draw::current( );
                        const auto& input = xui::ctx( ).input;

                        this->draw_sidebar( );

                        // Header: breadcrumb, page title, acid segment, search.
                        if ( this->m_search_open )
                        {
                                xdraw::push_font( rendering::g_fonts.gui_font_bold[ rendering::fonts::size::big ] );
                                dl.text( content_x + venom_menu::k_content_pad, title_y, "Search", tokens::col_text );
                                xdraw::pop_font( );
                        }
                        else
                        {
                                const char* page_title = this->m_tab == 0 ? "Legitbot" : this->m_tab == 1 ? ( this->m_visuals_world ? "World" : "Visuals" ) : this->m_tab == 2 ? "Loadout" : this->m_tab == 3 ? "Misc" : "Library";
                                xdraw::push_font( rendering::g_fonts.gui_font[ rendering::fonts::size::petite ] );
                                dl.text( content_x + venom_menu::k_content_pad, title_y - 2.0f, "VENOM", tokens::col_text_dim );
                                xdraw::pop_font( );
                                xdraw::push_font( rendering::g_fonts.gui_font_bold[ rendering::fonts::size::big ] );
                                dl.text( content_x + venom_menu::k_content_pad, title_y + 12.0f, page_title, tokens::col_text );
                                xdraw::pop_font( );
                                dl.rect_filled( content_x + venom_menu::k_content_pad, title_y + 42.0f, 44.0f, 3.0f, tokens::col_accent, xdraw::corner_radius{ 1.5f } );
                        }

                        xui::layout::set_cursor( search_x - wx, title_y + 8.0f - wy );
                        if ( xui::text_input( "##venom_search", this->m_search_query, 64, "search settings...", search_w ) )
                        {
                                if ( !this->m_search_query.empty( ) && this->m_search_entries.empty( ) )
                                        this->rebuild_search_index( );
                                this->m_search_open = !this->m_search_query.empty( );
                                this->m_search_highlight = 0;
                        }

                        if ( this->m_search_open )
                        {
                                const auto visible_count = [ this ]( ) -> int
                                {
                                        const auto q = detail::to_lower_copy( this->m_search_query );
                                        int n = 0;
                                        for ( const auto& e : this->m_search_entries )
                                                if ( e.name_lower.find( q ) != std::string::npos || e.category_lower.find( q ) != std::string::npos ) ++n;
                                        return n;
                                }( );

                                if ( input.key_presses( ).size( ) > 0 )
                                {
                                        for ( const auto key : input.key_presses( ) )
                                        {
                                                if ( key == VK_DOWN ) this->m_search_highlight = std::min( this->m_search_highlight + 1, std::max( 0, visible_count - 1 ) );
                                                if ( key == VK_UP ) this->m_search_highlight = std::max( 0, this->m_search_highlight - 1 );
                                                if ( key == VK_ESCAPE ) this->close_search( );
                                                if ( key == VK_RETURN && visible_count > 0 )
                                                {
                                                        const auto q = detail::to_lower_copy( this->m_search_query );
                                                        int seen = -1;
                                                        for ( std::size_t idx = 0; idx < this->m_search_entries.size( ); ++idx )
                                                        {
                                                                const auto& e = this->m_search_entries[ idx ];
                                                                if ( e.name_lower.find( q ) == std::string::npos && e.category_lower.find( q ) == std::string::npos )
                                                                        continue;
                                                                if ( ++seen == this->m_search_highlight )
                                                                {
                                                                        this->activate_search_result( idx );
                                                                        break;
                                                                }
                                                        }
                                                }
                                        }
                                }
                        }

                        // Content body.
                        this->m_body_x = content_x;
                        this->m_body_y = body_y;
                        this->m_body_w = content_w;
                        this->m_body_h = body_h;

                        if ( this->m_search_open )
                        {
                                this->draw_search_results( content_x, body_y, content_w, body_h );
                        }
                        else
                        {
                                const auto old_x = this->m_x, old_y = this->m_y, old_w = this->m_w, old_h = this->m_h;
                                this->m_x = content_x;
                                this->m_y = body_y;
                                this->m_w = content_w;
                                this->m_h = body_h;
                                this->m_body_x = content_x;
                                this->m_body_y = body_y;
                                this->m_body_w = content_w;
                                this->m_body_h = body_h;

                                auto& child_style = xui::ctx( ).style;
                                const auto saved_child_bg = child_style.child_bg;
                                const auto saved_child_border = child_style.child_border;
                                child_style.child_bg = xdraw::color{ 0, 0, 0, 0 };
                                child_style.child_border = xdraw::color{ 0, 0, 0, 0 };
                                xui::layout::set_cursor( content_x - wx, body_y - wy );
                                const bool clip_open = xui::begin_child( "##venom_settings_clip", content_w, body_h, false );
                                child_style.child_bg = saved_child_bg;
                                child_style.child_border = saved_child_border;
                                if ( clip_open )
                                {
                                        switch ( this->m_tab )
                                        {
                                        case 0: this->draw_legitbot( content_w ); break;
                                        case 1: this->m_visuals_world ? this->draw_world( content_w ) : this->draw_player( content_w ); break;
                                        case 2: this->draw_skins( content_w ); break;
                                        case 3: this->draw_misc( content_w ); break;
                                        case 4: this->draw_config( content_w ); break;
                                        }
                                        xui::end_child( );
                                }
                                this->m_x = old_x; this->m_y = old_y; this->m_w = old_w; this->m_h = old_h;
                        }

                        // Footer strip.
                        dl.line( content_x + venom_menu::k_content_pad, footer_y, content_x + content_w - venom_menu::k_content_pad, footer_y, xdraw::color{ 41, 53, 42, 255 }, 1.0f );
                        xdraw::push_font( rendering::g_fonts.gui_font[ rendering::fonts::size::petite ] );
                        dl.text( content_x + venom_menu::k_content_pad, footer_y + 10.0f, "VENOM BUILD 2.0", tokens::col_text_dim );
                        const char* page_name = this->m_search_open ? "Search" : this->m_tab == 0 ? "Legitbot" : this->m_tab == 1 ? ( this->m_visuals_world ? "World" : "Visuals" ) : this->m_tab == 2 ? "Loadout" : this->m_tab == 3 ? "Misc" : "Library";
                        dl.text( content_x + content_w - venom_menu::k_content_pad - xdraw::measure_text( page_name ).first, footer_y + 10.0f, page_name, tokens::col_text_dim );
                        xdraw::pop_font( );
                        dl.circle_filled( content_x + venom_menu::k_content_pad + xdraw::measure_text( "VENOM BUILD 2.0" ).first + 18.0f, footer_y + 15.5f, 3.0f, tokens::col_accent, 12 );

                        xui::end_window( );
                }
                xui::end( );
        }

} // namespace rendering



