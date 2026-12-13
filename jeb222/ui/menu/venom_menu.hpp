#pragma once

// VENOM menu — navigation table and layout constants for the from-scratch
// shell in venom_shell.cpp. Tab ids bind to rendering::menu::tab:
// ragebot=0, legitbot=1 (unused in nav), player/visuals=1.. see render_mgr.
// The values below mirror the dispatch in venom_shell.cpp draw():
//   tab 0 -> draw_legitbot (m_combat_mode selects mode)
//   tab 1 -> draw_player / draw_world (m_visuals_world)
//   tab 2 -> draw_skins
//   tab 3 -> draw_misc (m_subtab: 0 main, 1 camera, 2 hud, 3 music, 4 movement)
//   tab 4 -> draw_config (Library)

namespace rendering::venom_menu {

        enum class icon : int
        {
                crosshair,
                eye,
                globe,
                sliders,
                star,
                folder,
                count
        };

        struct nav_item
        {
                const char* section; // rendered as a muted caption above the first item of each run
                const char* label;
                int tab;
                int subtab;
                int mode;  // combat mode for tab 0, -1 = unused
                bool world; // visuals world flag for tab 1
                icon glyph;
        };

        // Flat rail: every destination is visible at once, no collapsing groups.
        inline constexpr nav_item k_nav[]
        {
                { "AIMBOT",  "Legitbot",  0, 0,  1, false, icon::crosshair },
                { "VISUALS", "Entities",  1, 0, -1, false, icon::eye },
                { "VISUALS", "World",     1, 0, -1, true,  icon::globe },
                { "MISC",    "Main",      3, 0, -1, false, icon::sliders },
                { "MISC",    "Camera",    3, 1, -1, false, icon::sliders },
                { "MISC",    "HUD",       3, 2, -1, false, icon::sliders },
                { "MISC",    "Movement",  3, 4, -1, false, icon::sliders },
                { "SKINS",   "Loadout",   2, 0, -1, false, icon::star },
                { "SYSTEM",  "Library",   4, 0, -1, false, icon::folder },
        };

        inline constexpr int k_nav_count = static_cast< int >( std::size( k_nav ) );

        // Rail / content geometry.
        inline constexpr float k_rail_w = 236.0f;
        inline constexpr float k_rail_pad = 14.0f;
        inline constexpr float k_content_pad = 14.0f; // shared inset: tabs, header and footer all align to this
        inline constexpr float k_brand_h = 92.0f;
        inline constexpr float k_nav_row_h = 38.0f;
        inline constexpr float k_nav_gap = 4.0f;
        inline constexpr float k_section_h = 30.0f;
        inline constexpr float k_user_card_h = 64.0f;
        inline constexpr float k_content_inset = 22.0f;      // rail -> content box (left)
        inline constexpr float k_content_right_inset = 22.0f; // content box -> window edge (right)
        inline constexpr float k_page_top = 4.0f;             // body top inset used by every tab
        inline constexpr float k_page_bottom = 10.0f;         // body bottom inset used by every tab
        inline constexpr float k_header_h = 46.0f;
        inline constexpr float k_footer_h = 34.0f;

        inline constexpr float k_min_w = 920.0f;
        inline constexpr float k_min_h = 560.0f;

} // namespace rendering::venom_menu
