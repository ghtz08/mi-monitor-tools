#!/system/bin/sh
# Restore the Bluetooth wake-up RC list from the existing root shell.
#
# Usage: sh /data/local/tmp/wakeup-rc-fix.sh AA:BB:CC:DD:EE:FF
#
# Requires UID 0 (the 2323 root shell) and the documented Permissive SELinux
# state. It writes the real remote address back to uuenv and clears the test
# addresses that the root trigger leaves in bluetooth.wake_up_rc.
#
# This repairs the current boot only. If the 2323 listener was started from the
# bt-wakeuprc init service, the next boot can hijack the service again; rebuild
# the payload as described in the adaptation notes for a permanent fix.

set -u

MAC=${1:-}

case "$MAC" in
    [0-9A-Fa-f][0-9A-Fa-f]:[0-9A-Fa-f][0-9A-Fa-f]:[0-9A-Fa-f][0-9A-Fa-f]:[0-9A-Fa-f][0-9A-Fa-f]:[0-9A-Fa-f][0-9A-Fa-f]:[0-9A-Fa-f][0-9A-Fa-f]) ;;
    *)
        echo "usage: $0 AA:BB:CC:DD:EE:FF" >&2
        exit 2
        ;;
esac

MAC=$(echo "$MAC" | tr 'a-f' 'A-F')

uuenv set wake_up_rc "${MAC}@"
# property_service checks the caller's SELinux domain; from bt_wake-svc the
# set is denied even in Permissive mode, so write it from the init domain.
if ! runcon u:r:init:s0 setprop bluetooth.wake_up_rc "${MAC};" 2>/dev/null; then
    if ! setprop bluetooth.wake_up_rc "${MAC};"; then
        echo "warning: setprop bluetooth.wake_up_rc failed" >&2
    fi
fi

printf 'uuenv:  %s\n' "$(uuenv get wake_up_rc 2>&1)"
printf 'prop:   %s\n' "$(getprop bluetooth.wake_up_rc)"
printf 'rclist: %s\n' "$(cat /sys/devices/virtual/stpbtfwlog/stpbtfwlog/rclist 2>&1)"
