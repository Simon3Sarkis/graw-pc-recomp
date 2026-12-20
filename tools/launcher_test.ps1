# Imitates RecompLauncher on the release zip (tools\package.ps1): unpacks it into a fresh test install, starts
# graw.exe with the launcher's variables (RECOMPLAUNCHER=1, _VERSION, _MODE, _PAD, _DATA = {install}\recompdata)
# and checks where everything lands. Two runs:
#   1. Hand-over: an input script goes from the front end to the campaign, which quits (tests\input\rl_*.txt).
#      The first graw.exe must stay (the launcher's session) until the campaign has ended, all programs must
#      share {data}, and the first graw.exe's exit code must be the campaign's.
#   2. A player's start: the settings file as the launcher writes it (game_data_root and two settings), no
#      script; after a while the game's window is closed.
# Then: every new file is under {install} (settings, logs) or {data} (saves, cache, hand-over file), and no GRAW
# folder appeared in Documents, AppData\Local or AppData\Roaming. Report: <Test>\report.txt.
#
#   powershell -File tools\launcher_test.ps1 -Game <disc image or game folder> [-Zip dist\graw-v0.1.0-windows-x64.zip]
param(
    [Parameter(Mandatory)] [string]$Game,
    [string]$Zip = "dist\graw-v0.1.0-windows-x64.zip",
    [string]$Test = "work\rltest",
    [int]$Seconds = 240
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if (-not [IO.Path]::IsPathRooted($Zip)) { $Zip = Join-Path $root $Zip }
if (-not [IO.Path]::IsPathRooted($Test)) { $Test = Join-Path $root $Test }
$install = Join-Path $Test "install"
$data = Join-Path $install "recompdata"
$snaps = Join-Path $Test "snaps"
$report = New-Object System.Collections.Generic.List[string]
function Note([string]$line) { $report.Add($line); Write-Host $line }

# Only this test's own folder is removed.
if (Test-Path $Test) { Remove-Item -Recurse -Force $Test }
New-Item -ItemType Directory -Force $install, $snaps | Out-Null
Expand-Archive -Path $Zip -DestinationPath $install
$shipped = @(Get-ChildItem -Recurse -File $install | ForEach-Object { $_.FullName })

$elsewhere = @([Environment]::GetFolderPath("MyDocuments"), $env:LOCALAPPDATA, $env:APPDATA)
function GrawFolders { foreach ($d in $elsewhere) { Get-ChildItem -Directory $d -ErrorAction SilentlyContinue |
    Where-Object { $_.Name -match '^graw' -and $_.Name -notmatch '^graw2' } | ForEach-Object { $_.FullName } } }
$before = @(GrawFolders)

$env:RECOMPLAUNCHER = "1"
$env:RECOMPLAUNCHER_VERSION = "0.0.0-test"
$env:RECOMPLAUNCHER_MODE = "desktop"
$env:RECOMPLAUNCHER_PAD = "xbox"
$env:RECOMPLAUNCHER_DATA = $data

function Programs {
    @(Get-CimInstance Win32_Process | Where-Object { $_.ExecutablePath -and $_.ExecutablePath.StartsWith($install) })
}

# Runs graw.exe; returns its exit code. $close: seconds after which the playing program's window is closed.
function Run([string]$label, [string[]]$arguments, [int]$close = 0) {
    $p = Start-Process -FilePath (Join-Path $install "graw.exe") -ArgumentList $arguments -WorkingDirectory $install -PassThru
    $seen = @{}
    $start = Get-Date
    $closed = $false
    while (-not $p.HasExited -and ((Get-Date) - $start).TotalSeconds -lt $Seconds) {
        foreach ($q in Programs) {
            if (-not $seen.ContainsKey($q.ProcessId)) {
                $seen[$q.ProcessId] = 1
                Note ("{0}: {1,6:N1} s  {2} pid {3} (parent {4})" -f $label, ((Get-Date) - $start).TotalSeconds,
                    $q.Name, $q.ProcessId, $q.ParentProcessId)
            }
        }
        if ($close -gt 0 -and -not $closed -and ((Get-Date) - $start).TotalSeconds -ge $close) {
            $playing = Programs | Where-Object { $_.ProcessId -ne $p.Id } | Select-Object -First 1
            if ($playing) {
                Note "${label}: closing the window of pid $($playing.ProcessId)"
                [void](Get-Process -Id $playing.ProcessId).CloseMainWindow()
                $closed = $true
            }
        }
        Start-Sleep -Milliseconds 500
    }
    if (-not $p.HasExited) {
        Note "${label}: FAIL still running after $Seconds s: stopping this test's programs"
        Programs | ForEach-Object { Stop-Process -Id $_.ProcessId -Force }
        $p.WaitForExit()
    }
    $p.WaitForExit()
    $left = Programs
    if ($left) { Note "${label}: FAIL programs left: $($left.ProcessId -join ', ')" }
    Note "${label}: first graw.exe exit code $($p.ExitCode), $($seen.Count) programs seen"
    return $seen.Count
}

$fe = Join-Path $root "tests\input\rl_fe_to_campaign.txt"
$camp = Join-Path $root "tests\input\rl_campaign.txt"
$n1 = Run "handover" @("--graw_setup=false", "`"--game_data_root=$Game`"", "--fullscreen=false",
    "--input_script_clock_from_first_poll=true", "`"--input_script=$fe`"", "`"--graw_launched_input_script=$camp`"",
    "`"--input_script_snap_dir=$snaps`"")

# The settings file as the launcher writes it (config.game_path plus two settings rows).
$toml = "game_data_root = `"$($Game -replace '\\', '\\')`"`nfullscreen = false`nshow_fps_counter = true`n"
[IO.File]::WriteAllText((Join-Path $install "graw.user.toml"), $toml)
$n2 = Run "player" @("--graw_setup=false") 45

# Where everything went.
$new = @(Get-ChildItem -Recurse -File $install | ForEach-Object { $_.FullName } | Where-Object { $shipped -notcontains $_ })
$inData = @($new | Where-Object { $_.StartsWith($data) })
$inLogs = @($new | Where-Object { $_.StartsWith((Join-Path $install "logs")) })
$other = @($new | Where-Object { -not $_.StartsWith($data) -and -not $_.StartsWith((Join-Path $install "logs")) })
Note "new files: $($new.Count): {data} $($inData.Count), {install}\logs $($inLogs.Count), elsewhere in {install}: $($other.Count)"
$other | ForEach-Object { Note "  {install}: $($_.Substring($install.Length + 1))" }
$inData | Where-Object { $_ -notmatch '\\cache\\' } | ForEach-Object { Note "  {data}: $($_.Substring($data.Length + 1))" }
Note "  {data}\cache: $(@($inData | Where-Object { $_ -match '\\cache\\' }).Count) files"
$appeared = @(GrawFolders | Where-Object { $before -notcontains $_ })
if ($appeared) { $appeared | ForEach-Object { Note "FAIL written outside: $_" } } else { Note "nothing in Documents or AppData" }
$lines = Get-ChildItem (Join-Path $install "logs") -Filter *.log | Select-String -Pattern "RecompLauncher: user data|started graw|launch data from"
$lines | ForEach-Object { Note ("  log {0}: {1}" -f $_.Filename, ($_.Line -replace '^.*?\] ', '')) }
$settings = Get-Content (Join-Path $install "graw.user.toml") -Raw
Note ("settings file keeps the launcher's keys: " + [bool]($settings -match 'show_fps_counter = true' -and $settings -match 'game_data_root'))
$report | Set-Content -Encoding utf8 (Join-Path $Test "report.txt")
