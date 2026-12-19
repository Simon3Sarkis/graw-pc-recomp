# The installer proof (NOTES 41; after Top Spin 3's tools/setup_proof.ps1):
#  0. a copy of the build's port files in work\bin\<Name>_src (no game, no player settings), as a release has;
#  1. another game's disc (GRAW 2's) is refused: the setup window's page is saved (-Wrong, optional);
#  2. install from the ISO into work\<Name> (the window fills itself in, presses Install, closes at the end);
#     shortcuts go to work\<Name>_shortcuts (setup_shortcut_folder), never the real desktop or Start menu;
#  3. a later start, as from the shortcut: no window first, the title, borderless fullscreen;
#  4. a faked driver change (gpu.txt): the update window first, then a scripted front-end tour, and the installed
#     campaign program's Training tour; tools/offline_check.py counts what was built while playing.
# Usage: & .\tools\setup_proof.ps1 [-Name inst1] [-Wrong <other game's disc image>]
# Take _shared\locks\run.lock first (it runs the game and the shader step).
param([string]$Name = 'inst1', [string]$Wrong = '')
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$iso = Join-Path (Split-Path $root -Parent) "Tom Clancy's Ghost Recon - Advanced Warfighter.iso"
$build = Join-Path $root 'out\build\win-amd64-relwithdebinfo'
$src = Join-Path $root "work\bin\${Name}_src"
$inst = Join-Path $root "work\$Name"
$lnks = Join-Path $root "work\${Name}_shortcuts"
$snaps = Join-Path $root "work\snaps\$Name"
$runs = Join-Path $root 'work\runs'
foreach ($d in $src, $inst, $lnks) { if (Test-Path $d) { throw "$d exists; pick another -Name" } }
New-Item -ItemType Directory -Force $src, $lnks, $snaps, $runs | Out-Null

Add-Type @'
using System; using System.Runtime.InteropServices;
public static class W {
  [StructLayout(LayoutKind.Sequential)] public struct R { public int L, T, Rt, B; }
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r);
  [DllImport("user32.dll")] public static extern int GetWindowLong(IntPtr h, int i);
  [DllImport("user32.dll")] public static extern int GetSystemMetrics(int i);
}
'@

# 0. The port's files, as a release would hold them.
foreach ($e in 'graw', 'graw_campaign', 'graw_mp') {
  Copy-Item (Join-Path $build "$e.exe") $src
  Copy-Item (Join-Path $root 'config\graw.runtime.toml') (Join-Path $src "$e.toml")
}
Get-ChildItem $build -Filter *.dll | Copy-Item -Destination $src
"0. port files: $((Get-ChildItem $src -File).Name -join ', ')"

# 1. Another game: refused before anything is copied (the test fills in the disc and presses Install; the page
#    with the message is saved, then the window is closed here).
if ($Wrong) {
  $wrongDir = Join-Path $root "work\${Name}_wrong"
  $p = Start-Process (Join-Path $src 'graw.exe') -WorkingDirectory $src -PassThru -ArgumentList @(
    "`"--setup_test_choices=$Wrong|$wrongDir`"", "`"--setup_test_snap_dir=$snaps\wrong`"",
    "`"--setup_shortcut_folder=$lnks`"")
  if (-not $p.WaitForExit(40000)) { Stop-Process -Id $p.Id -Force }
  "1. another game: install folder made: $(Test-Path $wrongDir); pages $((Get-ChildItem "$snaps\wrong" -ErrorAction SilentlyContinue).Name -join ', ')"
}

# 2. Install.
$t0 = Get-Date
$p = Start-Process (Join-Path $src 'graw.exe') -WorkingDirectory $src -PassThru -ArgumentList @(
  "`"--setup_test_choices=$iso|$inst`"", "`"--setup_test_snap_dir=$snaps\setup`"",
  "`"--setup_shortcut_folder=$lnks`"")
if (-not $p.WaitForExit(1800000)) { Stop-Process -Id $p.Id -Force; throw 'install timed out' }
"2. install: exit $($p.ExitCode) in $([int]((Get-Date) - $t0).TotalSeconds) s"
foreach ($f in 'graw.exe', 'graw_campaign.exe', 'graw_mp.exe', 'graw.toml', 'portable.txt', 'setup.txt', 'gpu.txt',
               'graw.ico', 'game\default.xex', 'game\Yeti.big', 'userdata\graw_icon.png') {
  $path = Join-Path $inst $f
  "   {0,-28} {1}" -f $f, $(if (Test-Path $path) { (Get-Item $path).Length } else { 'MISSING' })
}
"   gpu.txt: $(Get-Content (Join-Path $inst 'gpu.txt'))"
"   game files: $((Get-ChildItem (Join-Path $inst 'game') -Recurse -File).Count), " +
  "$([math]::Round(((Get-ChildItem (Join-Path $inst 'game') -Recurse -File | Measure-Object Length -Sum).Sum) / 1GB, 2)) GB"
"   shader store: " + ((Get-ChildItem (Join-Path $inst 'userdata\cache') -Recurse -File -ErrorAction SilentlyContinue |
  ForEach-Object { "$($_.Name) $($_.Length)" }) -join '; ')
$i = 0
Get-ChildItem (Join-Path $inst 'logs') -Filter *.log | Sort-Object LastWriteTime | ForEach-Object {
  Copy-Item $_.FullName (Join-Path $runs "${Name}_build$i.log") -Force
  $b = Select-String -Path $_.FullName -Pattern 'build_shaders: done|shader preparation:|libraries' | Select-Object -First 3
  "   build log $i ($($_.Name)): " + (($b | ForEach-Object { $_.Line.Substring([Math]::Min(55, $_.Line.Length)) }) -join ' | ')
  $i++
}
$shell = New-Object -ComObject WScript.Shell
Get-ChildItem $lnks -Recurse -Filter *.lnk | ForEach-Object {
  $l = $shell.CreateShortcut($_.FullName)
  "   shortcut $($_.Directory.Name)\$($_.Name): target $($l.TargetPath), icon $($l.IconLocation), folder $($l.WorkingDirectory)"
}

# 3. A later start, as from the shortcut: no window first, straight into the game.
$exe = Join-Path $inst 'graw.exe'
$p = Start-Process $exe -WorkingDirectory $inst -PassThru
Start-Sleep -Seconds 25
$p.Refresh()
$r = New-Object W+R; [void][W]::GetWindowRect($p.MainWindowHandle, [ref]$r)
$style = [W]::GetWindowLong($p.MainWindowHandle, -16)
"3. later start (pid $($p.Id)): title '$($p.MainWindowTitle)', window $($r.L),$($r.T) $($r.Rt - $r.L)x$($r.B - $r.T), " +
  "screen $([W]::GetSystemMetrics(0))x$([W]::GetSystemMetrics(1)), caption $(if ($style -band 0x00C00000) { 'yes' } else { 'no' })"
Stop-Process -Id $p.Id -Force
Start-Sleep -Seconds 3
$log = Get-ChildItem (Join-Path $inst 'logs') -Filter *.log | Sort-Object LastWriteTime | Select-Object -Last 1
Copy-Item $log.FullName (Join-Path $runs "${Name}_start.log") -Force
Select-String -Path $log.FullName -Pattern 'internal resolution|Setup:' | ForEach-Object { '   ' + $_.Line.Substring([Math]::Min(55, $_.Line.Length)) }

# 4. A faked driver change: the update window, then the front end's tour; then the campaign's Training.
$gpu = Join-Path $inst 'gpu.txt'
$real = Get-Content $gpu
'faked driver line' | Set-Content $gpu -Encoding ascii
"4. gpu.txt faked"
$common = @('--log_flush_interval=1', '--input_script_clock_from_first_poll=true', '--fullscreen=false')
$tours = @(
  @('graw', 'tests\input\fe_to_mp.txt', 180, @('--graw_relaunch=false', "`"--setup_test_snap_dir=$snaps\update`"")),
  @('graw_campaign', 'tests\input\train1.txt', 200, @('--headless=true')))
foreach ($t in $tours) {
  $before = @(Get-ChildItem (Join-Path $inst 'logs') -Filter *.log | ForEach-Object FullName)
  $t0 = Get-Date
  $p = Start-Process (Join-Path $inst "$($t[0]).exe") -WorkingDirectory $inst -PassThru -ArgumentList (@(
    "`"--input_script=$(Join-Path $root $t[1])`"", "`"--input_script_snap_dir=$snaps\$($t[0])`"") + $common + $t[3])
  if (-not $p.WaitForExit($t[2] * 1000)) { Stop-Process -Id $p.Id -Force }
  $log = Get-ChildItem (Join-Path $inst 'logs') -Filter *.log | Where-Object { $before -notcontains $_.FullName } |
    Sort-Object LastWriteTime | Select-Object -Last 1
  $n = "${Name}_$($t[0])"
  Copy-Item $log.FullName (Join-Path $runs "$n.log") -Force
  "   $($t[0]): $([int]((Get-Date) - $t0).TotalSeconds) s, log work\runs\$n.log"
  Select-String -Path $log.FullName -Pattern 'Setup:' | ForEach-Object { '     ' + $_.Line.Substring([Math]::Min(55, $_.Line.Length)) }
}
"   gpu.txt back to the real line: $(if ((Get-Content $gpu) -eq $real) { 'yes' } else { "no: $(Get-Content $gpu)" })"
Set-Location $root
python tools/offline_check.py "${Name}_graw" "${Name}_graw_campaign"
Get-ChildItem $snaps -Recurse -Filter *.bmp | ForEach-Object {
  python -c "import sys;from PIL import Image;Image.open(sys.argv[1]).save(sys.argv[1][:-4]+'.png')" $_.FullName
  Remove-Item $_.FullName
}
Get-ChildItem $snaps -Recurse -File | Where-Object { $_.Directory.Name -in 'setup', 'update', 'wrong' } |
  ForEach-Object { "   page $($_.FullName.Substring($snaps.Length + 1))" }
