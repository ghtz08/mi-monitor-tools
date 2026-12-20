#!/usr/bin/env bash
# Host-side recovery monitor for the REDMI G Pro 27U.
# It targets only 10.1.0.22:5555. It acts as soon as the ADB transport
# appears, even before sys.boot_completed=1, because on this device the
# early adbd is often stopped by the boot-time USB reconfiguration.
set -u

ADB=$HOME/.android/sdk/platform-tools/adb
TARGET=10.1.0.22:5555
IP=10.1.0.22
LOG="${1:-$HOME/projects/mi-monitor-unlock/work/runtime-root/logs/recovery-monitor.log}"
mkdir -p "$(dirname "$LOG")"
exec >> "$LOG" 2>&1

log() { printf '%s %s\n' "$(date '+%Y-%m-%d %H:%M:%S')" "$*"; }

log "monitor started"
last_state=""
last_ping=""
last_bc=""
attempted_launch=0
recovered=0

while true; do
  ping_up=0
  if timeout 2 ping -c 1 -W 1 "$IP" >/dev/null 2>&1; then ping_up=1; fi
  if [ "$ping_up" != "$last_ping" ]; then
    log "ping=$ping_up"
    last_ping="$ping_up"
  fi

  port_up=0
  if timeout 2 nc -z -w 1 "$IP" 5555 2>/dev/null; then port_up=1; fi

  state="none"
  if [ "$port_up" -eq 1 ]; then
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
      attempted_launch=0
      last_bc=""
    fi
  fi

  if [ "$state" = "device" ]; then
    bc=$(timeout 4 "$ADB" -s "$TARGET" shell getprop sys.boot_completed 2>/dev/null | tr -d '\r\n')
    if [ "$bc" != "$last_bc" ]; then
      log "boot_completed=$bc"
      last_bc="$bc"
    fi

    timeout 4 "$ADB" -s "$TARGET" forward tcp:2323 tcp:2323 >/dev/null 2>&1 || true
    root_out=""
    if [ "$bc" = "1" ]; then
      root_out=$(printf 'id; getenforce; cat /proc/self/attr/current; echo; exit\n' | nc -w 2 127.0.0.1 2323 2>/dev/null)
    fi
    if ! printf '%s' "$root_out" | grep -q 'uid=0' && [ "$attempted_launch" -eq 0 ]; then
      # Do this even while boot_completed is still empty: the early adbd
      # on this device is short-lived.
      log "launching MainActivity (boot_completed=$bc)"
      launch_out=$(timeout 10 "$ADB" -s "$TARGET" shell 'dumpsys package df.rootmin 2>/dev/null | grep -E "stopped=" | head -n 1; getenforce; am start -W -n df.rootmin/.MainActivity' 2>&1 | tr -d '\r\n')
      log "launch result: $launch_out"
      if printf '%s' "$launch_out" | grep -qiE 'Error:|Exception|Can.t find service|not found|unable to resolve'; then
        attempted_launch=0
      else
        attempted_launch=1
      fi
    fi

    root_out=$(printf 'id; getenforce; cat /proc/self/attr/current; echo; exit\n' | nc -w 2 127.0.0.1 2323 2>/dev/null)
    if printf '%s' "$root_out" | grep -q 'uid=0'; then
      log "sending adbd watchdog through root shell"
      {
        printf '%s\n' 'rm -f /dev/dfw'
        printf '%s\n' '/system/bin/toybox setsid /system/bin/sh -c '\''while true; do if ! /system/bin/grep -q ":15B3 " /proc/net/tcp; then setprop persist.service.adb.enable 1; setprop persist.adb.tcp.port 5555; setprop service.adb.tcp.port 5555; setprop sys.usb.config adb; setprop ctl.restart adbd; fi; sleep 3; done'\'' >/dev/null 2>&1 &'
        printf '%s\n' 'touch /dev/dfw'
        printf '%s\n' 'exit'
      } | nc -w 5 127.0.0.1 2323 >/dev/null 2>&1 || true
      sleep 10
      wd=$(timeout 5 "$ADB" -s "$TARGET" shell 'test -e /dev/dfw && echo yes || echo no' 2>/dev/null | tr -d '\r\n')
      if timeout 3 nc -z -w 1 "$IP" 5555 2>/dev/null && [ "$wd" = "yes" ]; then
        log "RECOVERED: ADB still up after watchdog and /dev/dfw exists"
        finalize_log="$(dirname "$LOG")/finalize-v10.log"
        bash $HOME/projects/mi-monitor-unlock/work/runtime-root/finalize-v10-on-recovery.sh "$finalize_log" || log "finalize-v10 failed"
        recovered=1
        break
      fi
      log "watchdog command sent but verification failed: adb_port_or_dfw"
    fi
  fi

  if [ "$recovered" -eq 1 ]; then break; fi
  sleep 2
done

log "monitor finished"
