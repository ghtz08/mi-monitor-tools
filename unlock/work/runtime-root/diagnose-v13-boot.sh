#!/usr/bin/env bash
# Read-only diagnosis after a manual ADB recovery.  The only host-side state
# change is a temporary localhost port forward for the existing root shell;
# it is removed again on exit.  This script never starts an Activity, never
# reboots, and never writes a device property or file.
set -u

ADB="${ADB:-$HOME/.android/sdk/platform-tools/adb}"
TARGET="10.1.0.22:5555"
RAW="${1:?usage: $0 RAW_LOG_PATH}"
mkdir -p "$(dirname "$RAW")"

log() {
    local line
    line="$(date -Iseconds) $*"
    printf '%s\n' "$line"
    printf '%s\n' "$line" >> "$RAW"
}

state=$(timeout 6 "$ADB" -s "$TARGET" get-state 2>/dev/null | tr -d '\r\n')
if [ "$state" != "device" ]; then
    log "ADB target unavailable (state=${state:-unavailable})"
    exit 1
fi

log "device diagnostic start"
{
    date -Iseconds
    echo '=== device basics ==='
    timeout 10 "$ADB" -s "$TARGET" shell \
        'echo date=$(date -Iseconds); echo uptime=$(cat /proc/uptime); echo boot_id_sha256=$(sha256sum /proc/sys/kernel/random/boot_id); for p in ro.product.model ro.product.device ro.build.version.incremental ro.boot.slot_suffix ro.boot.verifiedbootstate sys.boot_completed init.svc.adbd service.adb.tcp.port persist.adb.tcp.port sys.usb.config; do printf "%s=" "$p"; getprop "$p"; done; echo adb_enabled=$(settings get global adb_enabled); echo "id=$(id)"; echo "selinux=$(getenforce) enforce=$(cat /sys/fs/selinux/enforce)"'
    echo '=== package and listener ==='
    timeout 10 "$ADB" -s "$TARGET" shell \
        'dumpsys package df.rootmin 2>/dev/null | grep -E "versionCode=|versionName=|User 0:|stopped=" | head -n 8; echo LISTENERS; settings get secure enabled_notification_listeners 2>/dev/null'
    echo '=== markers and processes ==='
    timeout 10 "$ADB" -s "$TARGET" shell \
        'for f in /dev/df4 /dev/df_boot /dev/df_adb /dev/dfw; do if [ -e "$f" ]; then ls -l "$f"; else echo "missing $f"; fi; done; ps -A | grep -E "df.rootmin|toybox|adbd"'
    echo '=== relevant logcat ==='
    timeout 15 "$ADB" -s "$TARGET" logcat -d -v threadtime 2>/dev/null |
        grep -E 'dfrootmin|RecoveryListener|adbd|adb_enabled|service\.adb\.tcp\.port|ctl\.(start|restart)|Unable to set property|avc:.*denied' |
        tail -n 240
} >> "$RAW" 2>&1

had_forward=0
if timeout 5 "$ADB" -s "$TARGET" forward --list 2>/dev/null |
    grep -q 'tcp:2323 tcp:2323'; then
    had_forward=1
else
    timeout 5 "$ADB" -s "$TARGET" forward tcp:2323 tcp:2323 \
        >/dev/null 2>&1 || true
fi

{
    echo '=== root channel ==='
    printf 'echo __ROOT_BEGIN__; id; getenforce; echo -n ctx=; cat /proc/$$/attr/current; echo; echo BOOT_FILES; ls -lZ /data/user_de/0/df.rootmin/boot /data/user_de/0/df.rootmin/boot.v10 /data/user_de/0/df.rootmin/boot.v13.tmp 2>&1; echo BOOT_HASHES; sha256sum /data/user_de/0/df.rootmin/boot /data/user_de/0/df.rootmin/boot.v10 2>&1; echo WATCHDOG_LOG; cat /data/user_de/0/df.rootmin/adbd-watchdog.log 2>&1; echo ROOT_PROCESSES; ps -A | grep -E "df.rootmin|toybox|adbd" | head -n 20; echo __ROOT_END__; exit\n' |
        timeout 8 nc 127.0.0.1 2323 2>/dev/null || true
} >> "$RAW" 2>&1

if [ "$had_forward" -eq 0 ]; then
    timeout 5 "$ADB" -s "$TARGET" forward --remove tcp:2323 \
        >/dev/null 2>&1 || true
fi

log "device diagnostic saved to $RAW"
