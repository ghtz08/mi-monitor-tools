#!/usr/bin/env bash
# Called after ADB and a root shell have been recovered. Installs the
# offline-prepared v10 APK, updates the bootstrap helper on the device,
# grants notification-listener access when possible, and launches the
# Activity once so the persisted JobScheduler fallback is scheduled.
# This script never reboots the device.
set -u

ADB=$HOME/.android/sdk/platform-tools/adb
TARGET=10.1.0.22:5555
APK=$HOME/projects/mi-monitor-unlock/work/runtime-root/experiment-109-lkm/build/DFRootMin-109-lkm-v12.apk
BOOT=$HOME/projects/mi-monitor-unlock/work/runtime-root/experiment-109-lkm/boot/bootstrap
LOG="${1:-$HOME/projects/mi-monitor-unlock/work/runtime-root/logs/finalize-v10.log}"
mkdir -p "$(dirname "$LOG")"
exec >> "$LOG" 2>&1
log() { printf '%s %s\n' "$(date '+%Y-%m-%d %H:%M:%S')" "$*"; }

log "finalize start"
state=$(timeout 6 "$ADB" -s "$TARGET" get-state 2>/dev/null | tr -d '\r\n')
if [ "$state" != "device" ]; then
  log "ADB not device: $state"; exit 1
fi

timeout 8 "$ADB" -s "$TARGET" forward tcp:2323 tcp:2323 >/dev/null 2>&1 || true
root_out=$(printf 'id; getenforce; cat /proc/self/attr/current; echo; exit\n' | nc -w 5 127.0.0.1 2323 2>/dev/null)
if ! printf '%s' "$root_out" | grep -q 'uid=0'; then
  log "root shell unavailable"; exit 1
fi
log "root shell available"

if [ ! -f "$APK" ] || [ ! -f "$BOOT" ]; then
  log "missing host artifacts"; exit 1
fi

log "installing v10"
timeout 30 "$ADB" -s "$TARGET" install -r "$APK"

log "pushing v10 bootstrap"
timeout 15 "$ADB" -s "$TARGET" push "$BOOT" /data/local/tmp/dfroot_boot_v10

log "copying bootstrap through root shell"
printf 'cp /data/local/tmp/dfroot_boot_v10 /data/user_de/0/df.rootmin/boot; chown 0:0 /data/user_de/0/df.rootmin/boot; chmod 0755 /data/user_de/0/df.rootmin/boot; sha256sum /data/user_de/0/df.rootmin/boot; exit\n' | nc -w 8 127.0.0.1 2323

log "granting notification listener"
timeout 10 "$ADB" -s "$TARGET" shell cmd notification allow_listener df.rootmin/.RecoveryListener
timeout 10 "$ADB" -s "$TARGET" shell cmd notification allow_listener --user 0 df.rootmin/.RecoveryListener || true

log "launching app once to schedule persisted job"
timeout 15 "$ADB" -s "$TARGET" shell am start -W -n df.rootmin/.MainActivity
sleep 3

log "post-install state"
timeout 10 "$ADB" -s "$TARGET" shell 'dumpsys package df.rootmin 2>/dev/null | grep -E "versionCode=|versionName=|stopped=" | head -n 6; echo LISTENERS; settings get secure enabled_notification_listeners 2>/dev/null | tr ":" "\n" | grep -i rootmin || true; echo JOB; dumpsys jobscheduler 2>/dev/null | grep -i -A6 -B2 "df.rootmin" | head -n 40'
log "finalize done; no reboot performed"
