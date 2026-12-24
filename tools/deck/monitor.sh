#!/bin/bash
# On the Deck: while a GRAW program runs, every INTERVAL s log the busiest threads (% of a core over the
# interval, and the CPU each is on - CPUs 2k/2k+1 are SMT siblings of core k), mean CPU MHz, GPU clock
# and APU power; "c0" = clock of core 0, read as often as the power. Usage: tools/deck/monitor.sh <out> [interval_s]   (started by run_native.sh; from the Forza 3 port)
OUT="$1"; IV="${2:-4}"
C0=/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq  # the GPU command thread sits on core 0
HZ=$(getconf CLK_TCK)
D=$(for d in /sys/class/drm/card*/device; do [ -f "$d/pp_dpm_sclk" ] && echo "$d" && break; done)
H=$(ls -d "$D"/hwmon/hwmon* 2>/dev/null | head -1)
CT=$(for h in /sys/class/hwmon/hwmon*; do [ "$(cat "$h/name" 2>/dev/null)" = k10temp ] && echo "$h/temp1_input" && break; done)
for i in $(seq 1 30); do P=$(pgrep -x 'graw(_campaign|_mp)?' | head -1); [ -n "$P" ] && break; sleep 2; done
[ -n "$P" ] || exit 0
snap() {  # tid ticks cpu name
  for t in /proc/$P/task/*; do
    s=$(cat "$t/stat" 2>/dev/null) || continue
    n=$(cat "$t/comm" 2>/dev/null)
    r=${s##*) }; set -- $r
    echo "${t##*/} $(( ${12} + ${13} )) ${37} ${n// /_}"
  done
}
A=$(snap); TA=$(date +%s%N)
while kill -0 "$P" 2>/dev/null; do
  # Power: the mean of a reading every half second, not one reading per interval.
  uw=0; un=0; cs=0; cn=0
  for k in $(seq 1 $((IV * 2))); do
    sleep 0.5
    read -r v < "$H/power1_average" 2>/dev/null && uw=$((uw + v)) && un=$((un + 1))
    read -r v < "$C0" 2>/dev/null && cs=$((cs + v)) && cn=$((cn + 1))
  done
  [ "$un" -gt 0 ] && W=$(awk -v s="$uw" -v n="$un" 'BEGIN{printf "%.2f", s/n/1e6}') || W=0
  B=$(snap); TB=$(date +%s%N)
  {
    echo "t $(date +%T.%3N) cpu $(awk '/MHz/{s+=$4;n++} END{printf "%.0f", s/n}' /proc/cpuinfo) MHz c0 $(( cn ? cs / cn / 1000 : 0 )) MHz gpu $(grep '\*' "$D/pp_dpm_sclk" 2>/dev/null | awk '{print $2}') busy $(cat "$D/gpu_busy_percent" 2>/dev/null)% apu $W W temp cpu $(( $(cat "$CT" 2>/dev/null || echo 0) / 1000 )) gpu $(( $(cat "$H/temp1_input" 2>/dev/null || echo 0) / 1000 )) C"
    awk -v hz="$HZ" -v iv="$(( (TB - TA) / 1000000 ))" 'NR==FNR{a[$1]=$2; next} ($1 in a){p=100*($2-a[$1])/hz/iv*1000; if (p>=4) printf "  %5.1f%% cpu%s %s\n", p, $3, $4}' <(echo "$A") <(echo "$B") | sort -rn | head -8
  } >> "$OUT"
  A="$B"; TA=$TB
done
