#!/usr/bin/env bash
# 只读检查，不打开应用或唤醒屏幕。
set -euo pipefail
: "${ANDROID_SERIAL:?请先设置 ANDROID_SERIAL 指定显示器}"
device() { timeout 12 adb -s "$ANDROID_SERIAL" "$@"; }
wait_seconds=${1:-120}
[[ $wait_seconds =~ ^[0-9]+$ ]] || exit 2
end=$((SECONDS + wait_seconds))
attempted=false
until [[ $(device get-state 2>/dev/null || true) == device ]]; do
    if ((SECONDS >= end)); then echo '等待超时，未确认恢复'; exit 2; fi
    if [[ $attempted == false && $ANDROID_SERIAL =~ ^[a-zA-Z0-9.-]+:[0-9]+$ ]]; then
        attempted=true
        timeout 10 adb connect "$ANDROID_SERIAL" || true
    fi
    sleep 5
done
[[ $(device shell getprop ro.product.model) == MiTV-MFFU1 ]] || exit 2
for pass in 1 2; do
    device shell date
    device shell settings get system str_killbackgroud_pkg_white_list | tr ',' '\n' | grep -Fx 'local.mi.autoinput' || echo '未读到助手待机名单项'
    component=$(device shell settings get secure enabled_accessibility_services |
        tr ':' '\n' | grep -Ex 'local[.]mi[.]autoinput/(local[.]mi[.]autoinput)?[.]PlayerEvents' || true)
    echo "${component:-未读到助手窗口通知授权}"
    services=$(device shell dumpsys activity services local.mi.autoinput/.PlayerEvents)
    state=$(device shell dumpsys package local.mi.autoinput | grep 'User 0:.*stopped=')
    printf '%s\n' "$state"
    printf '%s\n' "$services" | grep -E 'ServiceRecord|app=ProcessRecord|isForeground=' || true
    device shell dumpsys tv_input | grep 'inputId:' || true
    device shell logcat -d -v time -s MiAutoInput:I | tail -8
    if [[ -n $component && $state == *stopped=false* && $services == *'/.PlayerEvents}'* &&
          $services == *'app=ProcessRecord{'* ]]; then
        echo '系统已绑定播放器通知服务。还需核对最新监测日志和输入源。'
        exit 0
    fi
    if ((pass == 1)); then sleep 15; fi
done
echo '没有确认系统绑定服务，未手动启动助手。'
exit 1
