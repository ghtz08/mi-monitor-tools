#!/usr/bin/env bash
set -euo pipefail
: "${ANDROID_SERIAL:?请先设置 ANDROID_SERIAL 指定显示器}"
cd "$(dirname "$0")"
device() { adb -s "$ANDROID_SERIAL" "$@"; }
pkg=local.mi.autoinput
[[ $(device get-state) == device && $(device shell getprop ro.product.model) == MiTV-MFFU1 ]] ||
    { echo '请先连接指定显示器'; exit 1; }
case ${1:-check} in
    status)
        device shell 'date; getprop sys.boot_completed; getenforce; dumpsys package local.mi.autoinput | grep -E "versionName|stopped=|RECEIVE_BOOT_COMPLETED:|DUMP:|PACKAGE_USAGE_STATS:"; dumpsys activity services local.mi.autoinput | grep -E "ServiceRecord|app=ProcessRecord|isForeground=|createTime=|infoAllowStartForeground=|nothing"; dumpsys tv_input | grep "inputId:"; logcat -d -v time -s MiAutoInput:I | tail -6' ;;
    install) device install -r "${2:-build/MiAutoInput.apk}" ;;
    diagnostics)
        device shell pm grant "$pkg" android.permission.DUMP
        device shell pm grant "$pkg" android.permission.PACKAGE_USAGE_STATS
        device shell appops set "$pkg" GET_USAGE_STATS allow ;;
    background) device shell appops set "$pkg" SYSTEM_ALERT_WINDOW allow ;;
    check) device shell am broadcast --include-stopped-packages -a "$pkg.CHECK" -n "$pkg/.Diagnose" ;;
    stop) device shell am force-stop "$pkg" ;;
    *) echo '用法：bash setup.sh [install|diagnostics|check|status|background|stop]'; exit 2 ;;
esac
