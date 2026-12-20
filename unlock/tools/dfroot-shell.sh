#!/usr/bin/env bash
set -euo pipefail

# Open an interactive ADB shell whose PATH includes the root request client.
# The device selector is intentionally fixed; this helper never scans or picks
# another device.  It does not change any device file.
if [ "$#" -ne 0 ]; then
    echo "usage: tools/dfroot-shell.sh" >&2
    exit 2
fi

ADB="${ADB:-$HOME/.android/sdk/platform-tools/adb}"
exec "$ADB" -s 10.1.0.22:5555 shell -t \
    'unset ENV; PATH=/data/local/tmp/dfroot:$PATH; export PATH; exec /system/bin/sh -i'
