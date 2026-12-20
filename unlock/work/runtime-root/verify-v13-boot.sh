#!/usr/bin/env bash
# Read-only post-reboot verification for the v13 bootstrap.  The caller must
# explicitly approve the one device-state action in this script: adb reboot.
# The script never starts an Activity, never runs a recovery/finalize helper,
# and never changes any device property or file.
set -u

ADB="${ADB:-$HOME/.android/sdk/platform-tools/adb}"
TARGET="10.1.0.22:5555"
RAW="${1:?usage: $0 RAW_LOG_PATH}"
mkdir -p "$(dirname "$RAW")"
SKIP_REBOOT="${SKIP_REBOOT:-0}"
PRE_HASH_OVERRIDE="${PRE_HASH_OVERRIDE:-}"

log() {
    local line
    line="$(date -Iseconds) $*"
    printf '%s\n' "$line"
    printf '%s\n' "$line" >> "$RAW"
}

log "pre-reboot state"
if [ "$SKIP_REBOOT" -eq 1 ]; then
    pre_hash="$PRE_HASH_OVERRIDE"
    if [ -z "$pre_hash" ]; then
        log "SKIP_REBOOT=1 requires PRE_HASH_OVERRIDE"
        exit 2
    fi
    printf 'boot_id_sha256_before=%s\n' "$pre_hash" >> "$RAW"
    log "observe-only mode: reboot was already requested"
else
    state=$(timeout 6 "$ADB" -s "$TARGET" get-state 2>/dev/null | tr -d '\r\n')
    pre_hash=$(timeout 6 "$ADB" -s "$TARGET" shell \
        'sha256sum /proc/sys/kernel/random/boot_id' 2>/dev/null |
        awk '{print $1}')
    pre_selinux=$(timeout 6 "$ADB" -s "$TARGET" shell getenforce 2>/dev/null |
        tr -d '\r\n')
    {
        printf 'host_time=%s\n' "$(date -Iseconds)"
        printf 'adbd_state=%s\n' "$state"
        printf 'boot_id_sha256_before=%s\n' "$pre_hash"
        printf 'selinux_before=%s\n' "$pre_selinux"
    } >> "$RAW"

    if [ "$state" != "device" ] || [ -z "$pre_hash" ]; then
        log "pre-reboot ADB/root identity check failed; refusing reboot"
        exit 2
    fi

    log "issuing approved reboot"
    reboot_rc=0
    timeout 10 "$ADB" -s "$TARGET" reboot || reboot_rc=$?
    # The client can time out because the transport drops during reboot.
    # Continue observing and let the boot-identity check decide the outcome.
    log "adb reboot client exit=$reboot_rc; continuing observation"
fi

overall_deadline=$((SECONDS + 900))
root_deadline=0
next_connect=0
new_boot_seen=0
adb_seen=0
root_seen=0
fw_added=0

cleanup_forward() {
    if [ "$fw_added" -eq 1 ]; then
        timeout 5 "$ADB" -s "$TARGET" forward --remove tcp:2323 \
            >/dev/null 2>&1 || true
        fw_added=0
    fi
}
trap cleanup_forward EXIT

while [ "$SECONDS" -lt "$overall_deadline" ]; do
    state=$(timeout 4 "$ADB" -s "$TARGET" get-state 2>/dev/null |
        tr -d '\r\n')
    if [ "$state" != "device" ]; then
        if [ "$SECONDS" -ge "$next_connect" ]; then
            timeout 3 "$ADB" -s "$TARGET" connect "$TARGET" \
                >/dev/null 2>&1 || true
            next_connect=$((SECONDS + 5))
        fi
        sleep 2
        continue
    fi

    cur_hash=$(timeout 4 "$ADB" -s "$TARGET" shell \
        'sha256sum /proc/sys/kernel/random/boot_id' 2>/dev/null |
        awk '{print $1}')
    if [ -z "$cur_hash" ] || [ "$cur_hash" = "$pre_hash" ]; then
        sleep 2
        continue
    fi

    if [ "$new_boot_seen" -eq 0 ]; then
        new_boot_seen=1
        log "new boot identity detected after reboot"
        printf 'boot_id_sha256_after=%s\n' "$cur_hash" >> "$RAW"
    fi

    boot_completed=$(timeout 4 "$ADB" -s "$TARGET" shell \
        'getprop sys.boot_completed' 2>/dev/null | tr -d '\r\n')
    if [ "$boot_completed" != "1" ]; then
        sleep 2
        continue
    fi

    if [ "$adb_seen" -eq 0 ]; then
        adb_seen=1
        root_deadline=$((SECONDS + 600))
        log "ADB is reachable on the new boot; host only polled/reconnected"
        timeout 6 "$ADB" -s "$TARGET" shell \
            'echo date=$(date -Iseconds); echo boot_completed=$(getprop sys.boot_completed); echo adbd=$(getprop init.svc.adbd); echo service_port=$(getprop service.adb.tcp.port); echo persist_port=$(getprop persist.adb.tcp.port); echo usb_config=$(getprop sys.usb.config); echo adb_enabled=$(settings get global adb_enabled)' \
            2>/dev/null | sed 's/^/new_boot: /' >> "$RAW"
        timeout 10 "$ADB" -s "$TARGET" logcat -d -v threadtime -s dfrootmin \
            2>/dev/null | tail -n 240 >> "$RAW"
    fi

    if [ "$root_deadline" -gt 0 ] && [ "$SECONDS" -gt "$root_deadline" ]; then
        log "root shell did not appear within 300 seconds after boot"
        break
    fi

    if [ "$fw_added" -eq 0 ]; then
        if timeout 5 "$ADB" -s "$TARGET" forward tcp:2323 tcp:2323 \
            >/dev/null 2>&1; then
            fw_added=1
        else
            sleep 2
            continue
        fi
    fi

    probe="$(
        printf 'echo __ROOT_BEGIN__; id; echo SELINUX=$(getenforce); echo CTX=$(cat /proc/$$/attr/current); echo __ROOT_END__; exit\n' |
        timeout 5 nc 127.0.0.1 2323 2>/dev/null || true
    )"
    if printf '%s' "$probe" | grep -q 'uid=0(root)' &&
       printf '%s' "$probe" | grep -q 'SELINUX=Permissive'; then
        root_seen=1
        log "root shell UID 0 and SELinux Permissive detected"
        printf '%s\n' "$probe" | sed 's/^/root_probe: /' >> "$RAW"
        timeout 10 "$ADB" -s "$TARGET" logcat -d -v threadtime -s dfrootmin \
            2>/dev/null | tail -n 240 >> "$RAW"
        break
    fi
    sleep 3
done

cleanup_forward
if [ "$root_seen" -eq 1 ]; then
    log "VERIFY SUCCESS"
    exit 0
fi

log "VERIFY FAILURE new_boot_seen=$new_boot_seen adb_seen=$adb_seen root_seen=$root_seen"
exit 1
