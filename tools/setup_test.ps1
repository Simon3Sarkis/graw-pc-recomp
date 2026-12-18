# First-start test of the setup window (graw.exe's launcher): a copy of the build in work\bin\<Name> with no
# game folder, the disc image picked through --game_data_root (read in place, never written), empty user data
# and cache folders, the driver's own shader cache off. The launcher checks the disc, prepares the shaders
# (this program again with --build_shaders), and LAUNCH is pressed by launcher_autoplay_ms.
# Usage: & .\tools\setup_test.ps1 -Name setup1 [-Seconds 150] [-AutoplayMs 5000] [-GameArgs @()]
# Logs of every process go to work\runs\<Name>*.log. Stops only the processes it started (and their children).
param([Parameter(Mandatory = $true)][string]$Name, [int]$Seconds = 150, [int]$AutoplayMs = 5000,
      [string[]]$GameArgs = @())
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$src = Join-Path $root 'out\build\win-amd64-relwithdebinfo'
$dst = Join-Path $root "work\bin\$Name"
if (Test-Path $dst) { throw "$dst exists; pick another -Name" }
New-Item -ItemType Directory -Force $dst | Out-Null
foreach ($e in 'graw', 'graw_campaign', 'graw_mp') {
  Copy-Item (Join-Path $src "$e.exe") $dst
  Copy-Item (Join-Path $root 'config\graw.runtime.toml') (Join-Path $dst "$e.toml")
}
Get-ChildItem (Join-Path $root 'third_party\rexglue-sdk\out\win-amd64') -Filter *.dll | Copy-Item -Destination $dst
$iso = Join-Path (Split-Path $root -Parent) "Tom Clancy's Ghost Recon - Advanced Warfighter.iso"
$work = Join-Path $root "work\setup\$Name"
New-Item -ItemType Directory -Force (Join-Path $work 'userdata'), (Join-Path $work 'cache') | Out-Null
$env:__GL_SHADER_DISK_CACHE = '0'
$args = @("--game_data_root=`"$iso`"", "--user_data_root=`"$(Join-Path $work 'userdata')`"",
          "--cache_root=`"$(Join-Path $work 'cache')`"", "--launcher_autoplay_ms=$AutoplayMs") + $GameArgs
$p = Start-Process (Join-Path $dst 'graw.exe') -WorkingDirectory $dst -ArgumentList $args -PassThru
"setup $Name pid $($p.Id)"
$started = Get-Date
$ours = @($p.Id)
while (((Get-Date) - $started).TotalSeconds -lt $Seconds) {
  $kids = Get-CimInstance Win32_Process -Filter "Name='graw.exe' OR Name='graw_campaign.exe' OR Name='graw_mp.exe'" |
    Where-Object { $ours -contains $_.ParentProcessId -and $ours -notcontains $_.ProcessId }
  foreach ($k in $kids) { $ours += $k.ProcessId; "child $($k.Name) pid $($k.ProcessId) at $([int]((Get-Date) - $started).TotalSeconds)s" }
  if (-not @($ours | Where-Object { Get-Process -Id $_ -ErrorAction SilentlyContinue }).Count) { break }
  Start-Sleep -Milliseconds 500
}
foreach ($id in $ours) { Stop-Process -Id $id -Force -ErrorAction SilentlyContinue }
$runs = Join-Path $root 'work\runs'
$i = 0
foreach ($l in @(Get-ChildItem (Join-Path $dst 'logs') -Filter *.log -ErrorAction SilentlyContinue | Sort-Object LastWriteTime)) {
  $out = Join-Path $runs ("$Name" + $(if ($i) { "_$i" } else { '' }) + '.log'); $i++
  Copy-Item $l.FullName $out -Force
  "log: $out"
}
