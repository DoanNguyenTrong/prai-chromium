#!/bin/bash
# Build a standalone permission-free ARMv7 test, separate from the PrAI product.
set -euo pipefail
cd "$(dirname "$0")"
work=$(cd "$1" && pwd)
sdk=${ANDROID_HOME:-"$HOME/Library/Android/sdk"}
ndk=${ANDROID_NDK_HOME:-"$sdk/ndk/27.2.12479018"}
case $(uname -s) in Darwin) host=darwin-x86_64 ;; Linux) host=linux-x86_64 ;; *) exit 1 ;; esac
export PATH="${JAVA_HOME:+$JAVA_HOME/bin:}$sdk/build-tools/36.0.0:$ndk/toolchains/llvm/prebuilt/$host/bin:$PATH"
jar=$sdk/platforms/android-28/android.jar
native/build.sh "$work"
python3 -B prepare.py "$work"
tmp=$(mktemp -d "$work/apk.XXXXXXXX")
trap 'find "$tmp" -depth -delete' EXIT
mkdir -p "$tmp/classes" "$tmp/lib/armeabi-v7a"
cp "$work"/lib{prjb,content_shell_content_view}.so "$tmp/lib/armeabi-v7a/"
javac -source 8 -target 8 -encoding UTF-8 -bootclasspath "$jar" -d "$tmp/classes" $(find java -name '*.java')
aapt2 link -I "$jar" --manifest AndroidManifest.xml -o "$tmp/test.apk"
cd "$tmp"
d8 --lib "$jar" --min-api 16 --output . $(find classes -name '*.class')
zip -q -1 test.apk classes.dex lib/armeabi-v7a/*.so
zipalign -f 4 test.apk aligned.apk
if [[ ! -e "$work/probe.p12" ]]; then
  keytool -genkeypair -keystore "$work/probe.p12" -alias probe -dname CN=OfflineTest \
      -keyalg RSA -keysize 2048 -validity 2 -storepass android -keypass android
fi
apksigner sign --ks "$work/probe.p12" --ks-pass pass:android --out "$work/probe.apk" aligned.apk
apksigner verify --min-sdk-version 16 "$work/probe.apk"
aapt dump permissions "$work/probe.apk"
cd - >/dev/null
python3 -B check.py "$work"
