# Builds and runs the Configuration Mode / typing tests with an MSVC build tree on Windows.
#   powershell -ep bypass -File tools\win\run_tests.ps1 -Build C:\Users\winuser\dev\build-x86 -Lang C:\Users\winuser\dev\hotd2-re\lang
# Run it from a shell that has the MSVC environment (msvc\setup_x86.bat), or the ninja build step fails.
# Tests that need the original game data (typing_multiplayer/original_world/magician/campaign/hud/report/model_bindings/reference) are not run here.
# The tests registered with add_test get the lang directory; the others take no arguments. Prints one PASS/FAIL line per test.
param([string]$Build = "C:\Users\winuser\dev\build-x86", [string]$Lang = "C:\Users\winuser\dev\hotd2-re\lang", [switch]$NoBuild)
$withLang = "typing_dictionary_test","config_editor_test","typing_symbol_test","typing_language_test","config_symbols_test","typing_duplicates_test","typing_shaper_test"
$plain = "config_ui_test","typing_mode_test","typing_drill_test","typing_profile_test","typing_rules_test","key_layout_test","typing_boss_rules_test","typing_event_test","typing_drill_world_test","typing_audio_test"
$all = $withLang + $plain
if (-not $NoBuild) { & cmake --build $Build --target $all 2>&1 | Select-Object -Last 15 }
$pass = 0; $fail = 0
foreach ($t in $all) {
    $exe = Join-Path $Build "$t.exe"
    if (-not (Test-Path $exe)) { $exe = Join-Path $Build "src\port\$t.exe" }
    if (-not (Test-Path $exe)) { "MISSING $t"; $fail++; continue }
    $argv = @(); if ($withLang -contains $t) { $argv = @($Lang) }
    $out = & $exe @argv 2>&1 | Out-String
    if ($LASTEXITCODE -eq 0) { "PASS $t"; $pass++ } else { "FAIL $t (exit $LASTEXITCODE)"; ($out -split "`n" | Select-Object -Last 3) -join "`n"; $fail++ }
}
"TOTAL pass=$pass fail=$fail"
