# Compiles and runs the tests. No game and no CommonLib needed.
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot
if (-not (Get-Command cl -ErrorAction Ignore)) { . "$PSScriptRoot\vsenv.ps1" }
$tmp = Join-Path ([IO.Path]::GetTempPath()) "hwk_test_$PID"
New-Item -ItemType Directory -Force $tmp | Out-Null
cl /nologo /std:c++latest /EHsc /W4 /WX /utf-8 "/Fo$tmp\" "/Fe$tmp\keeper_test.exe" "$repo\tests\keeper_test.cpp"
$code = $LASTEXITCODE
if ($code -eq 0) {
    & "$tmp\keeper_test.exe"
    $code = $LASTEXITCODE
}
Remove-Item -Recurse -Force $tmp
exit $code
