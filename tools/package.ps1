# Makes the portable release zip RecompLauncher reads (_shared/recomplauncher-docs/DEVELOPERS.md, "Where the file
# goes" and "Releases that install cleanly"): dist\graw-v<version>-windows-x64.zip, with the three programs, their
# shipped settings (graw.toml, graw_campaign.toml, graw_mp.toml: defaults only, never the player's graw.user.toml),
# the SDK's libraries, LICENSE, README.md and packaging\recomplauncher.json at the top. Nothing from the game.
# Local only: it publishes nothing.
#
#   powershell -File tools\package.ps1 [-Version 0.1.0] [-Build out\build\win-amd64-relwithdebinfo]
param(
    [string]$Version = "0.1.0",
    [string]$Build = "out\build\win-amd64-relwithdebinfo"
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root $Build
$name = "graw-v$Version-windows-x64"
$dist = Join-Path $root "dist"
$stage = Join-Path $dist $name
$zip = Join-Path $dist "$name.zip"

# The manifest must pass the schema: a file that doesn't is skipped whole by the launcher.
& python (Join-Path $root "tools\check_manifest.py")
if ($LASTEXITCODE -ne 0) { throw "packaging\recomplauncher.json doesn't pass the schema" }

if (Test-Path (Join-Path $root "src\graw_shader_prep.inc")) {
    Write-Warning "This build has the local shader recipe (src\graw_shader_prep.inc) compiled in; the owner decides whether it may ship."
}

$files = @("graw.exe", "graw_campaign.exe", "graw_mp.exe", "graw.toml", "graw_campaign.toml", "graw_mp.toml")
$files += Get-ChildItem -Path $build -Filter *.dll | ForEach-Object { $_.Name }
foreach ($f in $files) {
    if (-not (Test-Path (Join-Path $build $f))) { throw "$f isn't in $build (build graw, graw_campaign and graw_mp first)" }
}

if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
if (Test-Path $zip) { Remove-Item -Force $zip }
New-Item -ItemType Directory -Force $stage | Out-Null
foreach ($f in $files) { Copy-Item (Join-Path $build $f) $stage }
Copy-Item (Join-Path $root "packaging\recomplauncher.json") $stage
Copy-Item (Join-Path $root "LICENSE") $stage
Copy-Item (Join-Path $root "README.md") $stage

# Nothing the player owns or the game holds (A6, A8).
$bad = Get-ChildItem -Recurse $stage | Where-Object {
    $_.Name -in @("graw.user.toml", "portable.txt", "setup.txt", "gpu.txt", "graw.ico") -or
    $_.Extension -in @(".iso", ".xex", ".pdb", ".log") -or $_.Name -eq "game" -or $_.Name -eq "recompdata"
}
if ($bad) { throw "Not for a release: $($bad.Name -join ', ')" }

Compress-Archive -Path (Join-Path $stage "*") -DestinationPath $zip
$size = [math]::Round((Get-Item $zip).Length / 1MB, 1)
Write-Output "made $zip ($size MB, $($files.Count + 3) files; recomplauncher.json at the top)"
