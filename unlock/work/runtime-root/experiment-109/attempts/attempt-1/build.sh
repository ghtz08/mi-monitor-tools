#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
SDK="${ANDROID_HOME:-$HOME/.android/sdk}"
NDK="$SDK/ndk/30.0.16248370"
BT="$SDK/build-tools/36.0.0"
PLATFORM="$SDK/platforms/android-37.0/android.jar"
CC="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/aarch64-linux-android34-clang"
STRIP="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip"
OUT="$ROOT/build"

rm -rf "$OUT/obj" "$OUT/classes" "$OUT/dex" "$OUT/lib" \
       "$OUT/app-unsigned.apk" "$OUT/app-aligned.apk" "$OUT/DFRootMin-109-test.apk"
mkdir -p "$OUT/obj" "$OUT/classes" "$OUT/dex" "$OUT/lib/arm64-v8a"

CFLAGS=(-O2 -fPIC -fno-stack-protector -fomit-frame-pointer -Wall -Wextra
        -I "$ROOT/jni")

"$CC" "${CFLAGS[@]}" -c "$ROOT/jni/exp.c" -o "$OUT/obj/exp.o"
"$CC" "${CFLAGS[@]}" -c "$ROOT/jni/elf_parser.c" -o "$OUT/obj/elf_parser.o"
"$CC" "${CFLAGS[@]}" -c "$ROOT/jni/payload.S" -o "$OUT/obj/payload.o"
"$CC" -fPIE -pie -Wl,-z,max-page-size=16384 \
    -o "$OUT/lib/arm64-v8a/libdfroot.so" \
    "$OUT/obj/exp.o" "$OUT/obj/elf_parser.o" "$OUT/obj/payload.o" -llog

cp "$OUT/lib/arm64-v8a/libdfroot.so" "$OUT/libdfroot.unstripped.so"
"$STRIP" --strip-unneeded "$OUT/lib/arm64-v8a/libdfroot.so"

/usr/bin/javac -source 11 -target 11 -Xlint:-options \
    -classpath "$PLATFORM" -d "$OUT/classes" \
    "$ROOT/java/df/rootmin/MainActivity.java"

find "$OUT/classes" -name '*.class' -print0 | \
    xargs -0 "$BT/d8" --release --min-api 28 --lib "$PLATFORM" \
    --output "$OUT/dex"

cp "$OUT/dex/classes.dex" "$OUT/classes.dex"
cp "$OUT/lib/arm64-v8a/libdfroot.so" "$OUT/libdfroot.stripped.so"

"$BT/aapt2" link -o "$OUT/app-unsigned.apk" -I "$PLATFORM" \
    --manifest "$ROOT/AndroidManifest.xml" \
    --min-sdk-version 28 --target-sdk-version 34 \
    --version-code 1 --version-name 0.1-test

python3 - "$OUT/app-unsigned.apk" "$OUT/classes.dex" \
    "$OUT/lib/arm64-v8a/libdfroot.so" <<'PY'
import sys, zipfile
apk, dex, lib = sys.argv[1:4]
with zipfile.ZipFile(apk, "r") as z:
    items = {name: z.read(name) for name in z.namelist()}
items["classes.dex"] = open(dex, "rb").read()
items["lib/arm64-v8a/libdfroot.so"] = open(lib, "rb").read()
with zipfile.ZipFile(apk, "w", zipfile.ZIP_DEFLATED) as z:
    for name, data in items.items():
        mandatory_stored = name in ("AndroidManifest.xml", "resources.arsc")
        z.writestr(name, data, compress_type=zipfile.ZIP_STORED
                   if mandatory_stored else zipfile.ZIP_DEFLATED)
PY

if [ ! -f "$OUT/test.keystore" ]; then
    keytool -genkeypair -keystore "$OUT/test.keystore" -storetype PKCS12 \
        -storepass dfrootmin -keypass dfrootmin -alias dfrootmin \
        -keyalg RSA -keysize 2048 -validity 10000 \
        -dname "CN=DFRootMin Test"
fi

"$BT/zipalign" -f -p 4 "$OUT/app-unsigned.apk" "$OUT/app-aligned.apk"
"$BT/zipalign" -c -p 4 "$OUT/app-aligned.apk"
"$BT/apksigner" sign --ks "$OUT/test.keystore" --ks-pass pass:dfrootmin \
    --key-pass pass:dfrootmin --ks-key-alias dfrootmin \
    --v1-signing-enabled false --v2-signing-enabled true \
    --v3-signing-enabled false \
    --out "$OUT/DFRootMin-109-test.apk" "$OUT/app-aligned.apk"

"$BT/apksigner" verify --verbose --print-certs "$OUT/DFRootMin-109-test.apk"
echo
sha256sum "$OUT/DFRootMin-109-test.apk" "$OUT/libdfroot.stripped.so" \
    "$OUT/libdfroot.unstripped.so"
