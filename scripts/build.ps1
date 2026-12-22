# Runs the tests, builds the DLL and PDB, and packs the mod manager zip into dist/.
#   scripts\build.ps1 -CommonLib <CommonLibVR checkout> -Vcpkg <vcpkg folder> [-Jobs 4] [-Work <build folder>]
# Needs Visual Studio 2022 or its Build Tools (C++ and "C++ CMake tools for Windows").
param(
    [Parameter(Mandatory)] [string]$CommonLib,
    [string]$Vcpkg = $env:VCPKG_ROOT,
    [int]$Jobs = 4,
    [string]$Work = ''
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot
$dist = "$repo\dist"
if (-not $Work) { $Work = "$repo\build" }
if (-not $Vcpkg) { throw 'Pass -Vcpkg or set VCPKG_ROOT' }

. "$PSScriptRoot\vsenv.ps1"
$env:VCPKG_ROOT = $Vcpkg
$env:VCPKG_DISABLE_METRICS = '1'
$env:VCPKG_MAX_CONCURRENCY = "$Jobs"
# keep other folders of this PC out of the PDB: libraries built here, not from the vcpkg cache, and temp files in $Work
$env:VCPKG_BINARY_SOURCES = 'clear'
New-Item -ItemType Directory -Force "$Work\tmp" | Out-Null
$env:TMP = $env:TEMP = (Resolve-Path "$Work\tmp").Path

& "$PSScriptRoot\test.ps1"
if ($LASTEXITCODE) { throw 'tests failed' }

cmake -S $repo -B $Work -G Ninja -DCMAKE_BUILD_TYPE=Release `
    "-DCMAKE_TOOLCHAIN_FILE=$Vcpkg/scripts/buildsystems/vcpkg.cmake" `
    -DVCPKG_TARGET_TRIPLET=x64-windows-static-md "-DCOMMONLIB_PATH=$CommonLib"
if ($LASTEXITCODE) { throw 'configure failed' }
cmake --build $Work --parallel $Jobs --target NPCHeightWeightFix
if ($LASTEXITCODE) { throw 'build failed' }

# the compiler and linker note the folders of this PC in the PDB: write neutral names of the same length over them
$latin1 = [Text.Encoding]::Latin1
$pdb = $latin1.GetString([IO.File]::ReadAllBytes("$Work/NPCHeightWeightFix.pdb"))
$folders = Convert-Path $Work, $repo, $CommonLib, $Vcpkg
# their parents too: the PDB cuts long command lines, sometimes in the middle of a folder name
foreach ($folder in $folders + (Split-Path $folders)) {
    $full = $folder.TrimEnd('\')
    if ($full.Length -le 3) { continue }
    foreach ($path in $full, $full.Replace('\', '/')) {
        $pdb = $pdb.Replace($path, $path.Substring(0, 3) + 'x' * ($path.Length - 3), [StringComparison]::OrdinalIgnoreCase)
    }
}
[IO.File]::WriteAllBytes("$Work/NPCHeightWeightFix.clean.pdb", $latin1.GetBytes($pdb))

$version = ([regex]'VERSION (\d+\.\d+\.\d+) LANGUAGES').Match((Get-Content -Raw "$repo\CMakeLists.txt")).Groups[1].Value
Remove-Item -Recurse -Force $dist -ErrorAction Ignore
New-Item -ItemType Directory -Force "$dist\mod\SKSE\Plugins", "$dist\mod\Docs\NPCHeightWeightFix", "$dist\pdb\SKSE\Plugins" | Out-Null
Copy-Item "$Work\NPCHeightWeightFix.dll" "$dist\mod\SKSE\Plugins"
Copy-Item "$Work\NPCHeightWeightFix.clean.pdb" "$dist\pdb\SKSE\Plugins\NPCHeightWeightFix.pdb"
Copy-Item "$repo\README.md", "$repo\CHANGELOG.md", "$repo\LICENSE", "$repo\NOTICE", "$repo\THIRD-PARTY-NOTICES.txt" "$dist\mod\Docs\NPCHeightWeightFix"
$zips = "NPCHeightWeightFix-$version.zip", "NPCHeightWeightFix-$version-pdb.zip"
Compress-Archive "$dist\mod\*" "$dist\$($zips[0])"
Compress-Archive "$dist\pdb\*" "$dist\$($zips[1])"
Remove-Item -Recurse -Force "$dist\mod", "$dist\pdb"
$zips | ForEach-Object { "$((Get-FileHash "$dist\$_").Hash.ToLower())  $_" } | Tee-Object "$dist\SHA256SUMS.txt"
