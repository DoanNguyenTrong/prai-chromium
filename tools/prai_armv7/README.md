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
