#!/usr/bin/env bash
# 需预先安装性能测试版，不切换输入源。
set -euo pipefail
: "${ANDROID_SERIAL:?请先设置 ANDROID_SERIAL 指定显示器}"
device() { adb -s "$ANDROID_SERIAL" "$@"; }
[[ $(device shell getprop ro.product.model) = MiTV-MFFU1 ]]
device shell '
set -e
pkg=local.mi.autoinput
[ "$(settings get system current_source_for_tvplayer)" = 23 ]
dumpsys activity activities | grep topResumedActivity | grep -qF com.xiaomi.mitv.tvplayer/.ExternalSourceActivity
[ "$(getconf CLK_TCK)" = 100 ]
service=$pkg/.Benchmark
am start-foreground-service -n "$service"
trap "am stopservice -n $service" EXIT
sleep 5
pid=$(pidof "$pkg")
server=$(pidof system_server)
player=$(pidof com.xiaomi.mitv.tvplayer)
for i in $(seq 0 30); do
    echo "sample $i $(date +%s.%3N) $(settings get system current_source_for_tvplayer)"
    for p in "$pid" "$server" "$player"; do
        cut -d " " -f1,14-17 /proc/$p/stat
    done
    if [ $((i%3)) = 0 ]; then
        dumpsys meminfo "$pid" | grep "TOTAL PSS"
    fi
    if [ "$i" != 30 ]; then sleep 10; fi
done
logcat --pid="$pid" -d -v raw -s InputBench:I MiAutoInput:I | tail -48
'
