# Offline Android 4.1 native load test

This test runs a fixed set of Chromium URL parsing calls in two Android
isolated processes. It has no launcher UI, permission requests, mechanism to
supply URLs, or access to the browser profile. The entry point requires
the caller to hold the Android DUMP permission. The child services are
private and use distinct process names.

The test uses the ARMv7 ContentShell library from [upstream snapshot
1465706](https://storage.googleapis.com/chromium-browser-snapshots/Android/1465706/REVISIONS)
at the [Chromium 138 branch point](https://chromium.googlesource.com/chromium/src/+/d5de512dc9dc8ddfe4e6d71b0637578bb6158683).
Its regular APK targets a minimum of API 26. This is a separate experiment
from compiling the current Chromium 162 sources in this repository.
Do not use this test APK as a browser or distribute the generated artifacts.

## Build

Use JDK 17, Python 3, curl, zip, Android platform 28, build tools 36.0.0
and the Android NDK 27.2.12479018. Set ANDROID_HOME, JAVA_HOME and
optionally ANDROID_NDK_HOME. Start in this directory.

```sh
work=$(mktemp -d)
./build.sh "$work"
```

The build retrieves only the ContentShell member of the official snapshot
using HTTP ranges. It verifies the pinned SHA-256 digests and APK signature,
extracts the one library and adds a SysV symbol table in its existing
RELRO padding. The pinned input already uses ARM REL relocations.
The test keeps the executable segment and its code unchanged. It retains
the GNU hash table, immediate binding, RELRO and non-executable stack.
It uses the NDK compiler-rt implementation of `__emutls_get_address`,
the sole required symbol exported by the original test trace dependency.
Android 4.1 uses a different set of libc symbols and lacks the NDK media
APIs. The compatibility library provides checked C interfaces, a C/UTF-8
locale subset and unsupported responses for absent media facilities.
The Java classes implement the minimum JNI Zero load hooks and check
the dispatch table identity of this exact binary.

`check.py` runs automatically. For a static comparison with an API 16
device, put copies of the public system libraries libandroid, libc, libdl,
libjnigraphics, liblog and libm in a temporary folder. Keep the .so suffixes.
Run with the NDK's llvm-readelf on PATH.

```sh
python3 -B check.py "$work" --system "$work/system"
```

The check compares required symbol names with the direct dependencies.
It cannot verify the behavior of every API. The bridge has no general
monotonic pthread condition clock support, no NDK media, a limited loader
iterator and no unloading support. Single-precision parsing uses strtod.
These limits matter beyond this fixed test. Unicode character data in
locale.c is covered by [the Unicode license](native/LICENSE-UNICODE).

## Device check

Use an idle API 16 ARMv7 device with NEON and sufficient free data space.
Select one device by serial. Ensure the package is absent before starting.
The build uses a temporary test keystore in the work directory.

```sh
adb -s "$serial" install "$work/probe.apk"
adb -s "$serial" shell am startservice -n com.prai.chromium.probe/.Probe
adb -s "$serial" logcat -d -s PrAIChromium
```

Wait for a new host marker and the final PASS or FAIL line. Repeat the
start to exercise service teardown and reuse. Remove the newly installed
test with `adb -s "$serial" uninstall com.prai.chromium.probe` and discard
only this test's temporary work directory. The test never installs
ContentShell itself.

## Results on 29 December 2026

On an HTC Sensation with Android 4.1.2, two consecutive runs each loaded
the native library in two separate workers and completed JNI initialization.
The host checked that both Binder handles were alive together and the two
isolated UIDs differed from each other and the parent. Each worker failed
to open the host-only marker file and had no INTERNET permission. The test
performed no network connection. Both workers normalized a default HTTPS
port, kept an explicit non-default HTTP port and rejected a malformed URL
via the Chromium GURL implementation. A fresh build reproduced both native
libraries byte for byte.

This exercises the Android loader, JNI and GURL. It does not start Blink,
V8 or a Chromium renderer, run the fork's full child launcher, measure
rendering memory, or prove Chromium's sandbox on this kernel.
