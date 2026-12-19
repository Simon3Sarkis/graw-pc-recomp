# Runs a block of game runs under the shared run lock, following _shared\locks\queue.txt:
# a wait file (locks\wait\graw.txt) while waiting, the lock only when it is free and no older wait file exists,
# the wait file deleted on taking the lock, the lock deleted when the block ends (also on failure).
# Example:
#   .\tools\run_locked.ps1 -What "settings proof (2 runs)" -Block {
#     & .\tools\run.ps1 -Exe graw -Seconds 150 -Name fap6 -Script "$PWD\tests\input\fe_pc_apply.txt"
#   }
param(
  [Parameter(Mandatory)] [string]$What,
  [Parameter(Mandatory)] [scriptblock]$Block,
  [int]$MaxHoldMinutes = 15
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$shared = Join-Path (Split-Path -Parent $root) '_shared\locks'
$lock = Join-Path $shared 'run.lock'
$waitDir = Join-Path $shared 'wait'
$mine = Join-Path $waitDir 'graw.txt'
New-Item -ItemType Directory -Force $waitDir | Out-Null
# A fresh wait file each time (after a release we queue again behind anyone already waiting).
Set-Content -Path $mine -Value "GRAW $What, waiting since $(Get-Date -Format s)" -Encoding utf8
$myTime = (Get-Item $mine).LastWriteTime
$said = $false
while ($true) {
  $older = Get-ChildItem $waitDir -Filter *.txt | Where-Object { $_.Name -ne 'graw.txt' -and $_.LastWriteTime -lt $myTime }
  if (-not $older) {
    try {
      $fs = [System.IO.File]::Open($lock, 'CreateNew', 'Write')
      $w = New-Object System.IO.StreamWriter($fs)
      $w.WriteLine("GRAW $What $(Get-Date -Format s)")
      $w.Close()
      break
    } catch {}
  }
  if (-not $said) { Write-Host "waiting for the run lock ($What)"; $said = $true }
  Start-Sleep -Milliseconds 250
}
Remove-Item $mine -ErrorAction SilentlyContinue
Write-Host "run lock taken $(Get-Date -Format HH:mm:ss) ($What; hold at most $MaxHoldMinutes min)"
Set-Location $root
try {
  & $Block
} finally {
  Remove-Item $lock -ErrorAction SilentlyContinue
  Write-Host "run lock released $(Get-Date -Format HH:mm:ss)"
}
