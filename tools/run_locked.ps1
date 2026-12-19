# Runs a block of game runs under the shared run slots, following _shared\locks\queue.txt:
# a wait file (locks\wait\graw.txt) while waiting; a slot only when no older wait file exists; the wait file
# deleted on taking the slot(s), the slot(s) deleted when the block ends (also on failure).
# Two slots, run.lock and run2.lock. Picture, menu, input and function checks take one (-Slots one, the
# default: run.lock first, else run2.lock). Timing proofs (frame time, stutter, hitches, cold shaders,
# stopwatch speed) take both (-Slots both: only when both are free).
# A wait file left by an interrupted wait of this script keeps its place (only GRAW's script writes graw.txt;
# it is deleted whenever a slot is taken, so after a release the next call queues behind anyone waiting).
# Example:
#   .\tools\run_locked.ps1 -What "settings proof (2 runs)" -Block {
#     & .\tools\run.ps1 -Exe graw -Seconds 150 -Name fap6 -Script "$PWD\tests\input\fe_pc_apply.txt"
#   }
param(
  [Parameter(Mandatory)] [string]$What,
  [Parameter(Mandatory)] [scriptblock]$Block,
  [ValidateSet('one', 'both')] [string]$Slots = 'one',
  [int]$MaxHoldMinutes = 15
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$shared = Join-Path (Split-Path -Parent $root) '_shared\locks'
$slotFiles = @((Join-Path $shared 'run.lock'), (Join-Path $shared 'run2.lock'))
$waitDir = Join-Path $shared 'wait'
$mine = Join-Path $waitDir 'graw.txt'
New-Item -ItemType Directory -Force $waitDir | Out-Null
if (-not ((Test-Path $mine) -and ((Get-Date) - (Get-Item $mine).LastWriteTime).TotalMinutes -lt 60)) {
  Set-Content -Path $mine -Value "GRAW $What, waiting since $(Get-Date -Format s)" -Encoding utf8
}
$myTime = (Get-Item $mine).LastWriteTime
$line = "GRAW $What ($Slots slot$(if ($Slots -eq 'both') { 's' })) $(Get-Date -Format s)"

function Get-Slot([string]$path) {
  try {
    $fs = [System.IO.File]::Open($path, 'CreateNew', 'Write')
    $w = New-Object System.IO.StreamWriter($fs)
    $w.WriteLine($line)
    $w.Close()
    return $true
  } catch { return $false }
}

$held = @()
$said = $false
while ($true) {
  $older = Get-ChildItem $waitDir -Filter *.txt | Where-Object { $_.Name -ne 'graw.txt' -and $_.LastWriteTime -lt $myTime }
  if (-not $older) {
    if ($Slots -eq 'both') {
      if (-not (Test-Path $slotFiles[0]) -and -not (Test-Path $slotFiles[1])) {
        if (Get-Slot $slotFiles[0]) {
          if (Get-Slot $slotFiles[1]) { $held = $slotFiles; break }
          Remove-Item $slotFiles[0] -ErrorAction SilentlyContinue  # someone took the other one: try again
        }
      }
    } else {
      foreach ($s in $slotFiles) { if (Get-Slot $s) { $held = @($s); break } }
      if ($held) { break }
    }
  }
  if (-not $said) { Write-Host "waiting for $Slots run slot$(if ($Slots -eq 'both') { 's' }) ($What)"; $said = $true }
  Start-Sleep -Milliseconds 250
}
Remove-Item $mine -ErrorAction SilentlyContinue
Write-Host "run slot taken $(Get-Date -Format HH:mm:ss): $(($held | ForEach-Object { Split-Path $_ -Leaf }) -join ', ') ($What; hold at most $MaxHoldMinutes min)"
Set-Location $root
try {
  & $Block
} finally {
  foreach ($s in $held) { Remove-Item $s -ErrorAction SilentlyContinue }
  Write-Host "run slot released $(Get-Date -Format HH:mm:ss)"
}
