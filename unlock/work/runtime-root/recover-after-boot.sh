#!/usr/bin/env bash
# Host-side recovery for the next boot: wait for sys.boot_completed=1,
# give the on-device BOOT_COMPLETED receiver time to run, then use the
# root shell/watchdog path. Launch the Activity only as a fallback so a
# successful on-device boot recovery can be distinguished in the log.
set -u

ADB=$HOME/.android/sdk/platform-tools/adb
TARGET=10.1.0.22:5555
IP=10.1.0.22
LOG="${1:-$HOME/projects/mi-monitor-unlock/work/runtime-root/logs/recover-after-boot.log}"
mkdir -p "$(dirname "$LOG")"
exec >> "$LOG" 2>&1

log() { printf '%s %s\n' "$(date '+%Y-%m-%d %H:%M:%S')" "$*"; }
root_check() {
  printf 'id; getenforce; cat /proc/self/attr/current; echo; exit\n' | nc -w 3 127.0.0.1 2323 2>/dev/null
}
wait_root() {
  for _ in $(seq 1 5); do
    if root_check | grep -q 'uid=0'; then return 0; fi
    sleep 2
  done
  return 1
}
start_watchdog_and_finalize() {
  log "root shell present; starting watchdog and finalizing v12"
  timeout 5 "$ADB" -s "$TARGET" forward tcp:2323 tcp:2323 >/dev/null 2>&1 || true
  {
    printf '%s\n' 'rm -f /dev/dfw'
    printf '%s\n' '/system/bin/toybox setsid /system/bin/sh -c '\''while true; do if ! /system/bin/grep -q ":15B3 " /proc/net/tcp; then setprop persist.service.adb.enable 1; setprop persist.adb.tcp.port 5555; setprop service.adb.tcp.port 5555; setprop sys.usb.config adb; setprop ctl.restart adbd; fi; sleep 3; done'\'' >/dev/null 2>&1 &'
    printf '%s\n' 'touch /dev/dfw'
    printf '%s\n' 'exit'
  } | nc -w 5 127.0.0.1 2323 >/dev/null 2>&1 || true
  sleep 10
  local wd
  wd=$(timeout 5 "$ADB" -s "$TARGET" shell 'test -e /dev/dfw && echo yes || echo no' 2>/dev/null | tr -d '\r\n')
  if timeout 3 nc -z -w 1 "$IP" 5555 2>/dev/null && [ "$wd" = "yes" ]; then
    log "watchdog verified (/dev/dfw); running finalize"
    bash $HOME/projects/mi-monitor-unlock/work/runtime-root/finalize-v10-on-recovery.sh "$(dirname "$LOG")/finalize-v12.log" || log "finalize failed"
    return 0
  fi
  log "watchdog verification failed (wd=$wd)"
  return 1
}

log "recover-after-boot monitor started"
last_state=""; last_ping=""; last_bc=""
fallback_tried=0

while true; do
  ping_up=0; timeout 2 ping -c 1 -W 1 "$IP" >/dev/null 2>&1 && ping_up=1
  if [ "$ping_up" != "$last_ping" ]; then log "ping=$ping_up"; last_ping="$ping_up"; fi

  state="none"
  if timeout 2 nc -z -w 1 "$IP" 5555 2>/dev/null; then
    state=$(timeout 5 "$ADB" -s "$TARGET" get-state 2>/dev/null | tr -d '\r\n')
    if [ "$state" != "device" ]; then
      timeout 5 "$ADB" connect "$TARGET" >/dev/null 2>&1 || true
      state=$(timeout 5 "$ADB" -s "$TARGET" get-state 2>/dev/null | tr -d '\r\n')
    fi
  fi
  if [ "$state" != "$last_state" ]; then
    log "adb_state=$state"
    last_state="$state"
    if [ "$state" != "device" ]; then
      last_bc=""
      fallback_tried=0
    fi
  fi

  if [ "$state" = "device" ]; then
    bc=$(timeout 4 "$ADB" -s "$TARGET" shell getprop sys.boot_completed 2>/dev/null | tr -d '\r\n')
    if [ "$bc" != "$last_bc" ]; then log "boot_completed=$bc"; last_bc="$bc"; fi
    if [ "$bc" = "1" ]; then
      timeout 5 "$ADB" -s "$TARGET" forward tcp:2323 tcp:2323 >/dev/null 2>&1 || true
      if root_check | grep -q 'uid=0'; then
        log "root shell already present at boot_completed"
        start_watchdog_and_finalize || true
        break
      fi
      log "no root at boot_completed; waiting 15s for on-device boot trigger"
      sleep 15
      state2=$(timeout 5 "$ADB" -s "$TARGET" get-state 2>/dev/null | tr -d '\r\n')
      if [ "$state2" = "device" ]; then
        if root_check | grep -q 'uid=0'; then
          log "root shell appeared after boot trigger"
          start_watchdog_and_finalize || true
          break
        fi
        if [ "$fallback_tried" -eq 0 ]; then
          fallback_tried=1
          log "fallback: launching MainActivity"
          timeout 10 "$ADB" -s "$TARGET" shell am start -W -n df.rootmin/.MainActivity >/dev/null 2>&1 || true
          sleep 10
          if root_check | grep -q 'uid=0'; then
            log "root shell appeared after fallback launch"
            start_watchdog_and_finalize || true
            break
          fi
          log "fallback launch did not produce a root shell"
        fi
      else
        log "ADB dropped before the boot trigger produced a root shell"
      fi
    fi
  fi
  sleep 3
done

log "recover-after-boot monitor finished"
