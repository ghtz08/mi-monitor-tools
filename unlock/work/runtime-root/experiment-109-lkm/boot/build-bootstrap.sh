#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
SDK="${ANDROID_HOME:-$HOME/.android/sdk}"
NDK="$SDK/ndk/30.0.16248370"
CC="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android34-clang"

OUT_SU="$ROOT/su-v15"
OUT_DAEMON="$ROOT/dfrootd-v15"
OUT_BOOT="$ROOT/bootstrap-v15"
TMP="$(mktemp -d "${TMPDIR:-/tmp}/dfroot-build.XXXXXX")"
trap 'rm -rf "$TMP"' EXIT

if [ ! -f "$ROOT/dfroot-policy-v15.bin" ]; then
    echo "缺少 dfroot-policy-v15.bin：请按 ../../experiment-selinux/README.md 在设备上编译后放到本目录" >&2
    exit 1
fi

CFLAGS=(-O2 -Wall -Wextra -Werror -static -s)

"$CC" "${CFLAGS[@]}" -o "$OUT_SU" "$ROOT/su.c"
"$CC" "${CFLAGS[@]}" -o "$OUT_DAEMON" "$ROOT/dfrootd.c"

xxd -i -n kSuBlob "$OUT_SU" > "$TMP/su_blob.h"
xxd -i -n kDaemonBlob "$OUT_DAEMON" > "$TMP/daemon_blob.h"
xxd -i -n kPolicyBlob "$ROOT/dfroot-policy-v15.bin" > "$TMP/policy_blob.h"
cat "$TMP/su_blob.h" "$TMP/daemon_blob.h" "$TMP/policy_blob.h" \
    > "$TMP/dfroot_blobs.h"

"$CC" "${CFLAGS[@]}" -I "$TMP" -I "$ROOT" \
    -o "$OUT_BOOT" "$ROOT/bootstrap.c"

file "$OUT_SU" "$OUT_DAEMON" "$OUT_BOOT"
sha256sum "$OUT_SU" "$OUT_DAEMON" "$OUT_BOOT" "$ROOT/dfroot-policy-v15.bin"
