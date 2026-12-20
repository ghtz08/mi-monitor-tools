#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
SDK="${ANDROID_HOME:-$HOME/.android/sdk}"
NDK="$SDK/ndk/30.0.16248370"
CC="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android34-clang"

OUT_SU="$ROOT/su-v14"
OUT_DAEMON="$ROOT/dfrootd-v14"
OUT_BOOT="$ROOT/bootstrap-v14"
TMP="$(mktemp -d "${TMPDIR:-/tmp}/dfroot-build.XXXXXX")"
trap 'rm -rf "$TMP"' EXIT

CFLAGS=(-O2 -Wall -Wextra -Werror -static -s)

"$CC" "${CFLAGS[@]}" -o "$OUT_SU" "$ROOT/su.c"
"$CC" "${CFLAGS[@]}" -o "$OUT_DAEMON" "$ROOT/dfrootd.c"

xxd -i -n kSuBlob "$OUT_SU" > "$TMP/su_blob.h"
xxd -i -n kDaemonBlob "$OUT_DAEMON" > "$TMP/daemon_blob.h"
cat "$TMP/su_blob.h" "$TMP/daemon_blob.h" > "$TMP/dfroot_blobs.h"

"$CC" "${CFLAGS[@]}" -I "$TMP" -I "$ROOT" \
    -o "$OUT_BOOT" "$ROOT/bootstrap-v14.c"

file "$OUT_SU" "$OUT_DAEMON" "$OUT_BOOT"
sha256sum "$OUT_SU" "$OUT_DAEMON" "$OUT_BOOT"
