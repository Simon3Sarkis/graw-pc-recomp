# Wait until no graw program of ours is still running or closing (two of our runs at once would fight over
# the staged DLLs). Other games don't block: owner, 2026-12-18, "We have a powerful PC. We should be able to
# run 5 games at the same time." (RECOMP_BRIEF.md; perf.lock is only a note of who is measuring now). Callers
# log which other games ran. Returns $true when free, $false after -Minutes (never starts anything itself;
# callers must not run on $false). Only the final zero-stutter proof shown to the owner runs with no other game.
# Usage: if (-not (& .\tools\wait_slot.ps1 -Minutes 20)) { 'busy'; return }
param([int]$Minutes = 20)
$t0 = Get-Date
while (((Get-Date) - $t0).TotalMinutes -lt $Minutes) {
  $ours = @(Get-Process | Where-Object { $_.Name -match '^graw(_campaign|_mp)?$' })
  if ($ours.Count -eq 0) { return $true }
  Start-Sleep 5
}
return $false
