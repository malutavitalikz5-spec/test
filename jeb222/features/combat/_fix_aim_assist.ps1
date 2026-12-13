$ErrorActionPreference = 'Stop'
$p = Join-Path (Get-Location).Path 'jeb222\features\combat\aim_assist.cpp'
$t = [IO.File]::ReadAllText($p)
$t = $t.Replace('const auto requested_hitgroup = systems::g_hitboxes.hitgroup_from_bone( hb.bone );', 'const auto requested_bone = settings::combat::legitbot::bone_index( hb.bone );')
$t = $t.Replace('const auto requested_cfg = hitgroup_to_cfg( requested_hitgroup );', 'const auto requested_cfg = hitgroup_to_cfg( requested_bone );')
$t = $t.Replace('if ( requested_cfg < 0 || requested_cfg >= 5 || !config.hitboxes.values[ requested_cfg ] )', 'if ( requested_bone < 0 || !config.bones.values[ requested_bone ] )')
$t = $t.Replace('best.cfg_index = actual_cfg;', 'best.cfg_index = static_cast<std::size_t>(actual_bone);')
$t = $t.Replace('const auto actual_cfg = hitgroup_to_cfg( pen.hitgroup );', 'const auto actual_bone = actual_hb ? settings::combat::legitbot::bone_index( actual_hb->bone ) : -1;')
$t = $t.Replace('if ( actual_cfg < 0 || actual_cfg >= 5 || !config.hitboxes.values[ actual_cfg ] )', 'if ( actual_bone < 0 || !config.bones.values[ actual_bone ] )')
$t = $t.Replace('best.cfg_index = actual_cfg;', 'best.cfg_index = static_cast<std::size_t>(actual_bone);')
[IO.File]::WriteAllText($p, $t, (New-Object Text.UTF8Encoding($false)))
'OK'
