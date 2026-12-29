# Chromium for legacy ARMv7 Android

This experimental branch starts at Chromium 162.0.8246.0
(`3f4773acb159152b099c04f8e6568cec8d97b6d8`). The first target
is an offline ContentShell fixture on an Android 4.1 ARMv7 phone.
The current source tree still requires a newer Android SDK at runtime.
There is no browser release for Android 4.1 yet.

## Renderer startup

Android 10 introduced dynamic isolated-service instances. Older devices
need fixed, numbered Android services. The Java service generator and both
ContentShell manifests now share the number of slots. On API 16–28 the
launcher selects the fixed allocator, checks the manifest for each service
and rejects external or named bindings. The child refuses its parent app's
UID. Android 10 and newer keep dynamic allocation.

Run the host check from the repository root with Python 3, Jinja2 and a JDK.

```sh
python3 tools/prai_armv7/check_slots.py
```

This renders both manifests and compiles selected launcher and service
methods with test doubles. It exercises API 16, 19, 24, 28 and 29 decisions,
invalid service configurations and the UID check. It does not compile
the whole app or verify Binder behavior on a device.

## Release gates

- [x] Restore fixed-slot selection for legacy Android and test the routing.
- [ ] Build ARM32 ContentShell with an Android 4.1-compatible native ABI.
- [ ] Verify API calls and Dalvik bytecode for startup and child processes.
- [ ] Exercise two isolated UIDs, process death and reuse on hardware.
- [ ] Start Blink and V8, render a bundled document, scroll and interact.
- [ ] Verify resource limits, isolation, sandbox and certificate checks
      before considering remote content. Refuse network rendering while
      the required protections remain unavailable.

See the [Android build instructions](../../docs/android_build_instructions.md)
for the supported Linux build environment. The SDK floor and seccomp
requirements have not been relaxed.

## Legacy ELF loader profile

Use a separate GN output directory. The profile is off by default.

```gn
target_os = "android"
target_cpu = "arm"
arm_version = 7
is_component_build = false
use_mold = false
prai_armv7_loader = true
```

The profile selects the supported NDK API 23 floor for the default toolchain
and uses emulated thread-local storage across C/C++ compilation units.
ContentShell's main shared library requests both SysV and GNU symbol tables
and ordinary ARM relocations. Existing no-execute stack, RELRO and immediate
binding settings remain in effect. Check every packaged shared library
separately, including any linked test support library.

```sh
python3 tools/prai_armv7/check_loader.py
```

The check needs an Android NDK. It reads the flags from the GN files and
cross-links a small C++ thread-local fixture with and without ThinLTO.
It also builds an API 29 control. This covers ELF format only. An API 23
library can still import symbols missing on API 16. For example, the NDK
r27 startup object references `__register_atfork`. A complete Android 4.1
build needs compatible dependencies and Dalvik bindings as well.

## Device evidence

The [standalone offline load test](offline/README.md) runs a pinned
Chromium 138 library under Dalvik with no Internet permission. It passed
on an ARMv7 HTC Sensation running Android 4.1.2. This provides a working
reference for the earlier loader ABI and two isolated Android services.
A hardware run of this branch's full Chromium 162 engine remains pending.
