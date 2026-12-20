#!/system/bin/sh
# Read-only check of the Bluetooth wake-up RC list on the REDMI G Pro 32U.
#
# Run from the existing root shell:
#   sh /data/local/tmp/wakeup-rc-check.sh
#
# Nothing here writes state. The values that matter for waking the display with
# the remote power key are `bluetooth.wake_up_rc`, the MCU/u-boot copy written by
# update_wakeup_rc.sh, and the BT driver's rclist node.

set -u

echo "== init service =="
echo "state: $(getprop init.svc.bt-wakeuprc)"
PID=$(getprop init.svc_debug_pid.bt-wakeuprc)
echo "pid:   ${PID:-<none>}"
if [ -n "${PID:-}" ] && [ -r "/proc/$PID/cmdline" ]; then
    printf 'cmdline: '
    tr '\0' ' ' < "/proc/$PID/cmdline"
    echo
fi

echo "== bluetooth.wake_up_rc (property) =="
getprop bluetooth.wake_up_rc

echo "== uuenv wake_up_rc (MCU/u-boot env) =="
uuenv get wake_up_rc 2>&1

echo "== stpbtfwlog rclist (BT driver) =="
cat /sys/devices/virtual/stpbtfwlog/stpbtfwlog/rclist 2>&1
