# Compiles and runs the tests. No game and no CommonLib needed.
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot
if (-not (Get-Command cl -ErrorAction Ignore)) { . "$PSScriptRoot\vsenv.ps1" }
$tmp = Join-Path ([IO.Path]::GetTempPath()) "nhwf_test_$PID"
New-Item -ItemType Directory -Force $tmp | Out-Null
cl /nologo /std:c++latest /EHsc /W4 /WX /utf-8 "/Fo$tmp\" "/Fe$tmp\sizes_test.exe" "$repo\tests\sizes_test.cpp"
$code = $LASTEXITCODE
if ($code -eq 0) {
    & "$tmp\sizes_test.exe"
    $code = $LASTEXITCODE
}
if ($code -eq 0) {
    cl /nologo /std:c++latest /EHsc /W4 /WX /utf-8 "/Fo$tmp\" "/Fe$tmp\log_test.exe" "$repo\tests\log_test.cpp"
    $code = $LASTEXITCODE
    if ($code -eq 0) {
        & "$tmp\log_test.exe"
        $code = $LASTEXITCODE
    }
}
if ($code -eq 0) {
    $inc = "/I$repo\tests\fake", "/I$repo\src"
    cl /nologo /std:c++latest /EHsc /W4 /WX /utf-8 $inc "/Fo$tmp\" "/Fe$tmp\throw_test.exe" "$repo\tests\throw_test.cpp" "$repo\src\Sizes.cpp"
    $code = $LASTEXITCODE
    if ($code -eq 0) {
        & "$tmp\throw_test.exe"
        $code = $LASTEXITCODE
    }
}
if ($code -eq 0) {
    cl /nologo /O2 /std:c++latest /EHsc /W4 /WX /utf-8 "/Fo$tmp\" "/Fe$tmp\cost.exe" "$repo\tests\cost.cpp"
    $code = $LASTEXITCODE
    if ($code -eq 0) { & "$tmp\cost.exe" }
}
Remove-Item -Recurse -Force $tmp
exit $code
