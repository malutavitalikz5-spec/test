$ErrorActionPreference = 'Stop'
$p = Join-Path (Get-Location).Path 'jeb222\ui\menu\tab_assist.cpp'
$t = [IO.File]::ReadAllText($p)
$t = $t.Replace('xui::multicombo( "hitboxes", wg.hitboxes, detail::hitbox_names_legit, 5 );', 'xui::multicombo( "bones", wg.bones, settings::combat::legitbot::k_bone_names, detail::bone_count );')
[IO.File]::WriteAllText($p, $t, (New-Object Text.UTF8Encoding($false)))
'OK'
