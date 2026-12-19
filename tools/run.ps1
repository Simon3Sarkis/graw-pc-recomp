# Stage and run GRAW for a while (or until a script's quit), then print the log's errors and tail.
# Usage: & .\tools\run.ps1 [-Exe graw|graw_campaign|graw_mp] [-Seconds 60] [-Name run1] [-Script tests\input\x.txt]
#        [-Save work\saves\<folder>] [-Cache work\<folder>] [-Affinity 0xF] [-Bin work\bin\<folder>] [-GameArgs @('--x=y')]
# Each run gets its own user-data folder work\userdata\<Name> (saves, launch data), shader cache in
# work\cache. Snaps from `snap` lines land in work\snaps\<Name>. Logs of every program the run
# started (front end and campaign hand over to each other) are copied to work\runs\<Name>*.log.
# Stops only the processes this run started (by id).
# -Bin: run from a frozen copy of the build (made from the current build and SDK DLLs on first use), so a long
# queued proof keeps the binaries it was queued with while the build folder is rebuilt.
param([string]$Exe = 'graw', [int]$Seconds = 60, [string]$Name = '', [string]$Script = '',
      [string]$Save = '', [string]$Cache = '', [long]$Affinity = 0, [Alias('Bin')] [string]$FrozenBin = '', [string[]]$GameArgs = @())

$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$build = Join-Path $root 'out\build\win-amd64-relwithdebinfo'
$bin = $build
if (-not $Name) { $Name = "$Exe" + '_' + (Get-Date -Format 'HHmmss') }

# Staging: runtime DLLs (built in the SDK tree), settings, game junction.
if ($FrozenBin) {  # (not $Bin: PowerShell names ignore case, $bin is the folder used below)
  $bin = Join-Path $root $FrozenBin
  if (-not (Test-Path (Join-Path $bin 'graw.exe'))) {
    New-Item -ItemType Directory -Force $bin | Out-Null
    Copy-Item (Join-Path $build '*.exe') $bin
    Get-ChildItem (Join-Path $root 'third_party\rexglue-sdk\out\win-amd64') -Filter *.dll | Copy-Item -Destination $bin
    if (Test-Path (Join-Path $build 'graw.user.toml')) { Copy-Item (Join-Path $build 'graw.user.toml') $bin }
    "frozen copy of the build in $bin"
  }
} else {
  Get-ChildItem (Join-Path $root 'third_party\rexglue-sdk\out\win-amd64') -Filter *.dll | Copy-Item -Destination $bin -Force
}
foreach ($e in 'graw', 'graw_campaign', 'graw_mp') { Copy-Item (Join-Path $root 'config\graw.runtime.toml') (Join-Path $bin "$e.toml") -Force }
if (-not (Test-Path (Join-Path $bin 'game'))) { cmd /c mklink /J "$(Join-Path $bin 'game')" "$(Join-Path $root 'game')" | Out-Null }

$userData = Join-Path $root "work\userdata\$Name"
if (Test-Path $userData) { throw "user data folder $userData exists; pick another -Name" }
New-Item -ItemType Directory -Force $userData | Out-Null
if ($Save) { Copy-Item (Join-Path (Resolve-Path $Save).Path '*') $userData -Recurse -Force }
# -Cache: another shader cache folder (e.g. an empty one for a cold-cache run).
$cache = Join-Path $root $(if ($Cache) { $Cache } else { 'work\cache' }); New-Item -ItemType Directory -Force $cache | Out-Null
$snapDir = Join-Path $root "work\snaps\$Name"

$logDir = Join-Path $bin 'logs'
$before = @(Get-ChildItem $logDir -Filter *.log -ErrorAction SilentlyContinue | ForEach-Object FullName)
# Script time from the game's first input poll: the offline shader mode (NOTES 38) makes the start's length vary.
$args = @("--fullscreen=false", "--input_script_clock_from_first_poll=true", "--user_data_root=`"$userData`"", "--cache_root=`"$cache`"", "--input_script_snap_dir=`"$snapDir`"") + $GameArgs
if ($Script) { $args += "--input_script=`"$((Resolve-Path $Script).Path)`"" }
$p = Start-Process (Join-Path $bin "$Exe.exe") -WorkingDirectory $bin -ArgumentList $args -PassThru
"run $Name pid $($p.Id)"
# -Affinity: CPU mask for the game (test only: fewer cores changes thread timing, to provoke races).
if ($Affinity) { $p.ProcessorAffinity = [IntPtr]$Affinity }
$started = Get-Date
$deadline = $started.AddSeconds($Seconds)
# Follow hand-overs: a child started by our process (graw <-> graw_campaign / graw_mp) is ours too.
$ours = @($p.Id)
while ((Get-Date) -lt $deadline) {
  $kids = Get-CimInstance Win32_Process -Filter "Name='graw.exe' OR Name='graw_campaign.exe' OR Name='graw_mp.exe'" |
    Where-Object { $ours -contains $_.ParentProcessId -and $ours -notcontains $_.ProcessId }
  foreach ($k in $kids) { $ours += $k.ProcessId; "handover -> $($k.Name) pid $($k.ProcessId) at $([int]((Get-Date) - $started).TotalSeconds)s" }
  $alive = @($ours | Where-Object { Get-Process -Id $_ -ErrorAction SilentlyContinue })
  if ($alive.Count -eq 0) { break }
  Start-Sleep -Milliseconds 500
}
$alive = @($ours | Where-Object { Get-Process -Id $_ -ErrorAction SilentlyContinue })
foreach ($id in $alive) { Stop-Process -Id $id -Force -ErrorAction SilentlyContinue }
"alive at end: $($alive.Count) (stopped), ran $([int]((Get-Date) - $started).TotalSeconds)s"

$runs = Join-Path $root 'work\runs'; New-Item -ItemType Directory -Force $runs | Out-Null
$logs = @(Get-ChildItem $logDir -Filter *.log | Where-Object { $before -notcontains $_.FullName } | Sort-Object LastWriteTime)
$i = 0
foreach ($l in $logs) {
  $dst = Join-Path $runs ("$Name" + $(if ($i) { "_$i" } else { '' }) + '.log'); $i++
  Copy-Item $l.FullName $dst -Force
  "log: $dst"
  # Owner's rule: every run on the RTX 4090, never the integrated Radeon 780M.
  $dev = Select-String -Path $dst -Pattern "Vulkan device '([^']+)'" | Select-Object -First 1
  if ($dev) {
    "gpu: $($dev.Matches[0].Groups[1].Value)"
    if ($dev.Matches[0].Groups[1].Value -notmatch 'RTX 4090') { "WARNING: not the RTX 4090 - stop testing on this GPU" }
  }
  Select-String -Path $dst -Pattern 'critical|FATAL|\[error\]|\[graw\]|Unimplemented|unregistered' | Select-Object -First 25 |
    ForEach-Object { $_.Line.Substring([Math]::Min(26, $_.Line.Length)) }
  Get-Content $dst -Tail 6
}
if (Test-Path $snapDir) {
  python -c "import glob,os,sys;from PIL import Image;fs=glob.glob(os.path.join(sys.argv[1],'*.bmp'));[(Image.open(f).save(f[:-4]+'.png'),os.remove(f)) for f in fs];print(f'snaps: {len(fs)}')" $snapDir
}
