#include <core/pch.hpp>
#include <core/settings.hpp>

#include <ui/render_mgr.hpp>
#include <ui/menu/venom_menu.hpp>

namespace rendering {

        namespace detail {

                constexpr const auto hitbox_group_count{ static_cast< int >( settings::combat::legitbot::k_hitbox_group_count ) };
                constexpr const char* spread_names[ ]{ "seed", "no-spread" };
                constexpr const char* curve_type_names[ ]{ "bezier arc", "whip / acceleration", "s-curve", "dynamic easing" };

        }

        void menu::draw_legitbot( float group_w ) const
        {
                auto& s = settings::g_combat;
                auto& lb = s.m_legitbot;
                auto& wg = lb.groups[ this->m_subtab ];

                // --- CHANGED: m_x → m_body_x, m_w → m_body_w (rail layout) ---
                const auto wx = this->m_body_x;
                const auto wy = this->m_y;
                const auto content_x = wx + venom_menu::k_content_pad;
                const auto body_y = this->m_body_y + venom_menu::k_page_top;
                const auto content_w = this->m_body_w - venom_menu::k_content_pad * 2.0f;
                const auto col_w = ( content_w - tokens::gap ) * 0.5f;
                const auto col_h = this->m_body_h - venom_menu::k_page_top - venom_menu::k_page_bottom;
                const auto right_x = content_x + col_w + tokens::gap;

                xui::layout::set_cursor( content_x - wx, body_y - wy );

                if ( !lb.enabled.value )
                {
                        if ( xui::begin_child( "##legit_master_off", content_w, 60.0f, false ) )
                        {
                                xui::checkbox( "enabled", lb.enabled );
                                xui::end_child( );
                        }
                        return;
                }

                if ( xui::begin_child( "##legit_col_left", col_w, col_h, true ) )
                {
                        xui::checkbox( "enabled", lb.enabled );
                        xui::checkbox( "aimbot", wg.aimbot );

                        xui::slider_float( "fov", wg.fov, 0.5f, 30.0f, "%.1f°" );
                        xui::slider_int( "smooth", wg.smooth, 0, 100, "%d" );
                        xui::slider_int( "multipoint", wg.multipoint, 0, 4, "%d" );
                        xui::multicombo( "hitboxes", wg.hitbox_groups, settings::combat::legitbot::k_hitbox_group_names, detail::hitbox_group_count );

                        xui::checkbox( "humanization", wg.humanize );
                        if ( xui::begin_popup( "##humanize_popup", 240.0f ) )
                        {
                                xui::combo( "curve type", wg.curve_type.value, detail::curve_type_names, 4 );
                                xui::slider_int( "curve strength", wg.curve_strength, 0, 100, "%d%%" );
                                xui::slider_int( "speed variance", wg.speed_variance, 0, 50, "%d%%" );
                                xui::slider_int( "reaction delay", wg.reaction_delay, 0, 300, "%d ms" );
                                xui::slider_int( "target switch delay", wg.target_switch_delay, 0, 500, "%d ms" );
                                xui::slider_int( "overshoot chance", wg.overshoot_chance, 0, 100, "%d%%" );
                                if ( wg.overshoot_chance.value > 0 )
                                {
                                        xui::slider_int( "overshoot amount", wg.overshoot_strength, 100, 150, "%d%%" );
                                }
                                xui::slider_int( "hand tremor", wg.hand_jitter, 0, 100, "%d%%" );
                                xui::slider_float( "deadzone", wg.deadzone, 0.0f, 1.0f, "%.2f°" );
                                xui::checkbox( "distance scaling", wg.distance_scaling );
                                xui::end_popup( );
                        }

                        xui::checkbox( "draw fov", wg.visualize_fov );
                        if ( xui::begin_popup( "##fov_color_popup", 220.0f ) )
                        {
                                xui::color_picker( "color##fov", wg.fov_color );
                                xui::end_popup( );
                        }

                        xui::checkbox( "rcs", wg.rcs );
                        if ( xui::begin_popup( "##rcs_popup", 220.0f ) )
                        {
                                xui::slider_int( "min##rcs", wg.rcs_min, 50, 150, "%d%%" );
                                xui::slider_int( "max##rcs", wg.rcs_max, 50, 150, "%d%%" );
                                xui::end_popup( );
                        }

                        xui::checkbox( "standalone rcs", wg.standalone_rcs );
                        if ( xui::begin_popup( "##srcs_popup", 220.0f ) )
                        {
                                xui::slider_int( "strength##srcs", wg.standalone_rcs_strength, 0, 100, "%d%%" );
                                xui::slider_int( "min##srcs", wg.standalone_rcs_min, 50, 150, "%d%%" );
                                xui::slider_int( "max##srcs", wg.standalone_rcs_max, 50, 150, "%d%%" );
                                xui::end_popup( );
                        }

                        xui::end_child( );
                }

                xui::layout::set_cursor( right_x - wx, body_y - wy );
                if ( xui::begin_child( "##legit_col_right", col_w, col_h, true ) )
                {
                        xui::checkbox( "triggerbot", wg.triggerbot );
                        xui::slider_int( "delay", wg.trigger_delay, 0, 250, "%d ms" );
                        xui::slider_int( "hitchance", wg.trigger_hitchance, 0, 100, "%d%%" );
                        xui::checkbox( "seed prediction", wg.give_me_your_seed );

                        xui::checkbox( "no spread", wg.no_spread );
                        if ( xui::begin_popup( "##nospread_popup", 220.0f ) )
                        {
                                xui::combo( "mode##nospread", wg.spread_mode.value, detail::spread_names, 2 );
                                xui::end_popup( );
                        }

                        xui::checkbox( "backtrack", wg.backtrack );
                        if ( wg.backtrack.value )
                        {
                                xui::slider_int( "backtrack ticks", wg.backtrack_ticks, 1, 16, "%d tick(s)" );
                        }
                        xui::checkbox( "autowall", wg.autowall );
                        xui::slider_int( "min damage", wg.min_damage, 1, 125, "%d" );

                        xui::checkbox( "flash check", wg.check_flash );
                        xui::checkbox( "smoke check", wg.check_smoke );
                        xui::checkbox( "in-air check", wg.check_in_air );
                        xui::checkbox( "autopistol", wg.autopistol );

                        xui::checkbox( "auto revolver", s.m_autos.revolver );
                        xui::checkbox( "revolver on rmb", s.m_autos.revolver_secondary );

                        xui::end_child( );
                }
        }

}
