# Shader proof on a fresh install: every run starts with an EMPTY shader store (only what the game's own
# preparation adds: graw_shader_prep.cpp rebuilds the campaign's .sdf shaders from the player's file) and an
# EMPTY NVIDIA driver cache of its own (__GL_SHADER_DISK_CACHE_PATH = work\nvcache\<run>, as GRAW 2's
# proof_cold.ps1: the Vulkan driver honours the path, not __GL_SHADER_DISK_CACHE=0), so the driver compiles
# everything as on a new PC. Then tools/offline_check.py counts what was built while playing.
# usage: tools\proof_cold.ps1 -Prefix pc1 [-Only train,miss,fe,mp] [-Bin work\bin\<folder>] (run.ps1's frozen copy)
#        [-Extra @('--x=y')] (more switches for every run)
param([string]$Prefix = 'pc', [string[]]$Only = @('train', 'miss', 'fe', 'mp'), [string]$Bin = '', [string[]]$Extra = @())
$root = Split-Path $PSScriptRoot -Parent
Set-Location $root
$common = @('--log_flush_interval=1', '--input_script_clock_from_first_poll=true') + $Extra
$tours = [ordered]@{
  train = @('graw_campaign', 'tests\input\train1.txt', 170, @('--headless=true'))
  miss  = @('graw_campaign', 'tests\input\camp_missions.txt', 330, @('--headless=true'))
  fe    = @('graw', 'tests\input\fe_to_mp.txt', 120, @('--graw_relaunch=false'))
  mp    = @('graw_mp', 'tests\input\mp_tour.txt', 170, @())
}
$saved = @{ path = $env:__GL_SHADER_DISK_CACHE_PATH; size = $env:__GL_SHADER_DISK_CACHE_SIZE }
try {
  foreach ($key in $tours.Keys) {
    if ($Only -notcontains $key) { continue }
    $t = $tours[$key]
    $name = "${Prefix}_$key"
    $drv = [IO.Path]::GetFullPath((Join-Path $root "work\nvcache\$name"))
    if (Test-Path $drv) { throw "$drv exists; pick another -Prefix" }
    New-Item -ItemType Directory -Force $drv | Out-Null
    $env:__GL_SHADER_DISK_CACHE_PATH = $drv
    $env:__GL_SHADER_DISK_CACHE_SIZE = '10737418240'  # a folder of its own is capped at 1 GiB otherwise (GRAW 2)
    $o = & (Join-Path $PSScriptRoot 'run.ps1') -Exe $t[0] -Seconds $t[2] -Name $name -Script $t[1] `
      -Cache "work\cold\$name" -Bin $Bin -GameArgs ($common + $t[3])
    "$name " + ($o | Select-String 'alive at end').Line
  }
} finally {
  $env:__GL_SHADER_DISK_CACHE_PATH = $saved.path
  $env:__GL_SHADER_DISK_CACHE_SIZE = $saved.size
}
$names = [string[]]@($tours.Keys | Where-Object { $Only -contains $_ } | ForEach-Object { "${Prefix}_$_" })
python (Join-Path $PSScriptRoot 'offline_check.py') $names
foreach ($n in $names) {
  $worst = Select-String -Path "work\runs\$n.log" -Pattern 'worst ([\d.]+) ms' | ForEach-Object { [double]$_.Matches[0].Groups[1].Value }
  "$n frame stats lines $($worst.Count), worst frame $(($worst | Measure-Object -Maximum).Maximum) ms"
}
