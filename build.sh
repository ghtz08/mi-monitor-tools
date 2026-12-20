#!/usr/bin/env bash
set -euo pipefail
case ${1:-debug} in
    debug|test|test-dex|trial|bench|release) ;;
    *) echo "用法：bash build.sh [debug|test|test-dex|trial|bench|release]" >&2; exit 2 ;;
esac
cd "$(dirname "$0")"
sdk=${ANDROID_HOME:-$HOME/.android/sdk}
tools="$sdk/build-tools/36.0.0"
android="$sdk/platforms/android-36/android.jar"
out="$PWD/build"
dir=${MI_SIGNING_DIR:-$HOME/.local/share/mi-monitor-tools}
if [[ ${1:-} != test && ${1:-} != test-dex ]]; then
    if [[ ${1:-} == release || -n ${MI_SIGNING_DIR:-} || -e "$dir/release.p12" || -e "$dir/release.pass" ]]; then
        key="$dir/release.p12"
        password="file:$dir/release.pass"
        if [[ ! -r "$key" || ! -r "$dir/release.pass" ]]; then
            echo "签名文件不完整，请检查 $dir 下的 release.p12 和 release.pass" >&2
            exit 1
        fi
    else
        key="$out/local.p12"
        password=pass:android
    fi
fi
mkdir -p "$out"
work=$(mktemp -d "$out/tmp.XXXXXX")
trap 'rm -rf "$work"' EXIT
if command -v kotlinc >/dev/null; then
    compiler=(kotlinc)
    lib="$(dirname "$(realpath "$(command -v kotlinc)")")/../lib"
    std="$lib/kotlin-stdlib.jar"
else
    lib=$(echo "$HOME"/.gradle/wrapper/dists/gradle-9.6.1-bin/*/gradle-9.6.1/lib)
    compiler=(java -cp "$lib/*" org.jetbrains.kotlin.cli.jvm.K2JVMCompiler)
    std=$(echo "$HOME"/.gradle/caches/modules-2/files-2.1/org.jetbrains.kotlin/kotlin-stdlib/2.2.10/*/kotlin-stdlib-2.2.10.jar)
fi
compile() {
    "${compiler[@]}" -language-version 2.2 -no-stdlib -no-reflect -jvm-target 1.8 -classpath "$std:$android" "$@"
}
compile src/Search.kt src/Cadence.kt src/Parser.kt src/Player.kt tests/*.kt -d "$work/tests.jar"
python3 tests/replay.py | java -cp "$work/tests.jar:$std" local.mi.autoinput.TestsKt
if [[ ${1:-} == test ]]; then exit 0; fi
if [[ ${1:-} == test-dex ]]; then
    "$tools/d8" --min-api 34 --lib "$android" --output "$work" "$work/tests.jar" "$std"
    mv "$work/classes.dex" "$out/tests.dex"
    exit 0
fi
manifest=AndroidManifest.xml
variant=MiAutoInput
extra=()
if [[ ${1:-} == trial ]]; then
    manifest="$work/trial.xml"
    variant=Trial
    sed '/<service android:name=".Monitor"/i\        <service android:name=".Trial" android:exported="true" android:permission="android.permission.DUMP" android:foregroundServiceType="specialUse"><property android:name="android.app.PROPERTY_SPECIAL_USE_FGS_SUBTYPE" android:value="Single DP recovery test"/></service>' AndroidManifest.xml >"$manifest"
    extra=(trial/Trial.kt)
elif [[ ${1:-} == bench ]]; then
    manifest="$work/bench.xml"
    variant=Benchmark
    sed '/<service android:name=".Monitor"/i\        <service android:name=".Benchmark" android:exported="true" android:permission="android.permission.DUMP" android:foregroundServiceType="specialUse"><property android:name="android.app.PROPERTY_SPECIAL_USE_FGS_SUBTYPE" android:value="Read-only performance measurement"/></service>' AndroidManifest.xml >"$manifest"
    extra=(bench/Benchmark.kt)
fi
compile src/*.kt "${extra[@]}" -d "$work/app.jar"
"$tools/d8" --min-api 34 --lib "$android" --output "$work" "$work/app.jar" "$std"
"$tools/aapt2" compile --dir res -o "$work/resources.zip"
"$tools/aapt2" link -I "$android" --manifest "$manifest" --version-code 7 --version-name 0.1.0 -o "$work/base.apk" "$work/resources.zip"
(cd "$work"; jar uf base.apk classes.dex)
"$tools/zipalign" -f 4 "$work/base.apk" "$work/aligned.apk"
if [[ ${1:-} == release ]]; then
    variant=MiAutoInput-v0.1.0
elif [[ "$key" == "$out/local.p12" && ! -f "$key" ]]; then
    (umask 077; keytool -genkeypair -keystore "$key" -storetype PKCS12 -storepass android -alias local -keyalg RSA -validity 3650 -dname CN=MiAutoInput)
fi
"$tools/apksigner" sign --ks "$key" --ks-pass "$password" --out "$work/MiAutoInput.apk" "$work/aligned.apk"
"$tools/apksigner" verify "$work/MiAutoInput.apk"
mv "$work/MiAutoInput.apk" "$out/$variant.apk"
echo "$out/$variant.apk"
