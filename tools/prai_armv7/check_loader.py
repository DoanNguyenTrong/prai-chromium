#!/usr/bin/env python3
"""Cross-link a small C++ TLS fixture with the ARMv7 ContentShell flags.

This verifies ELF layout only. Android 4.1 still needs a symbol audit. Set
ANDROID_NDK_HOME for a standalone NDK, or use the standard SDK installation.
"""
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PROBE = """
namespace {
thread_local unsigned hits;
// Force at least one relative data relocation even under ThinLTO.
unsigned anchor = 7;
unsigned* volatile pointer = &anchor;
}
extern "C" unsigned probe() { return ++hits + *pointer; }
"""


def toolchain():
    for var in ("ANDROID_NDK_HOME", "ANDROID_NDK_ROOT"):
        if os.getenv(var):
            ndks = [Path(os.environ[var])]
            break
    else:
        sdk = os.getenv("ANDROID_HOME") or os.getenv("ANDROID_SDK_ROOT")
        roots = (
            [Path(sdk)]
            if sdk
            else [Path.home() / p for p in ("Library/Android/sdk", "Android/Sdk")]
        )
        ndks = [ROOT / "third_party/android_toolchain/ndk"]
        for root in roots:
            ndks.extend(sorted((root / "ndk").glob("*"), reverse=True))
    for ndk in ndks:
        for path in ndk.glob("toolchains/llvm/prebuilt/*/bin"):
            if (path / "clang++").is_file() and (path / "llvm-readelf").is_file():
                return path
    raise SystemExit("Set ANDROID_NDK_HOME to the installed Android NDK.")


def loader_flags():
    # Read the flags from the real GN targets so a regression changes the binary.
    android = ROOT / "build/config/android"
    config = (android / "config.gni").read_text()
    assert re.search(r"^\s*prai_armv7_loader = false$", config, re.M)
    api = re.search(
        r"if \(prai_armv7_loader_enabled\) \{[^}]*android_ndk_api_level = (\d+)", config
    )
    assert api and api[1] == "23"
    compiler = (android / "BUILD.gn").read_text()
    shell = (ROOT / "content/shell/android/BUILD.gn").read_text()
    compile_block = compiler.split("if (prai_armv7_loader_enabled) {")[1].split("}")[0]
    link_block = shell.split("if (is_android && prai_armv7_loader_enabled &&")[1].split("}")[0]
    assert 'target_name == "libcontent_shell_content_view"' in link_block
    cflags = re.findall(r'"(-f[^"]+)"', compile_block)
    ldflags = re.findall(r'"(-Wl,[^"]+)"', link_block)
    assert cflags and ldflags
    return api[1], cflags, ldflags


def build(tools, directory, name, api, cflags, ldflags):
    output = directory / f"{name}.so"
    # Explicit modern defaults model Chromium's Clang even on older NDKs.
    # The driver passes these before the target's own linker flags.
    cmd = [
        tools / "clang++",
        f"--target=arm-linux-androideabi{api}",
        "-march=armv7-a",
        "-mthumb",
        "-O2",
        "-std=c++17",
        "-fPIC",
        "-shared",
        "-fuse-ld=lld",
        "-nostdlib++",
        "-Wl,-z,defs,-z,noexecstack,-z,relro,-z,now",
        "-Wl,--no-rosegment",
        "-Wl,--hash-style=gnu",
        "-Wl,--pack-dyn-relocs=android+relr",
        *cflags,
        *ldflags,
        "-x",
        "c++",
        "-",
        "-o",
        output,
    ]
    subprocess.run(cmd, input=PROBE, text=True, cwd=directory, check=True)
    return subprocess.check_output([tools / "llvm-readelf", "-WhAldrs", output], text=True)


def check_elf(elf):
    assert re.search(r"Class:\s+ELF32", elf) and "ARM v7" in elf
    assert "(HASH)" in elf and "(GNU_HASH)" in elf
    assert "(REL)" in elf and "R_ARM_RELATIVE" in elf
    assert not re.search(r"\((ANDROID_REL|RELR|RELA)|TEXTREL|R_ARM_TLS|__tls_get_addr", elf)
    assert not re.search(r"^\s*TLS\s", elf, re.M)
    assert re.search(r"FUNC\s+\w+\s+\w+\s+\d+\s+__emutls_get_address", elf)
    assert "GNU_RELRO" in elf and "BIND_NOW" in elf
    assert re.search(r"^\s*GNU_STACK\s+.*\sRW\s", elf, re.M)
    assert not re.search(r"^\s*LOAD\s+.*W\s*E", elf, re.M)


def main():
    if not __debug__:
        raise SystemExit("Run without -O to enable assertions.")
    api, cflags, ldflags = loader_flags()
    tools = toolchain()
    with tempfile.TemporaryDirectory(prefix="prai-armv7-") as temp:
        directory = Path(temp)
        control = build(tools, directory, "modern", "29", [], [])
        assert "(HASH)" not in control and ("(RELR)" in control or "(ANDROID_RELR)" in control)
        assert re.search(r"^\s*TLS\s", control, re.M)
        # API 29 does not use emulated TLS by default. Test the switch directly.
        check_elf(build(tools, directory, "forced", "29", cflags, ldflags))
        for mode in ([], ["-flto=thin"]):
            elf = build(tools, directory, "loader", api, cflags + mode, ldflags)
            check_elf(elf)
        print("PASS: ARMv7 ELF, both hashes, unpacked REL, emulated TLS, RELRO/NOW/NX, ThinLTO")
        if "UND __register_atfork" in elf:
            print("API 16 blocker: NDK startup code still imports __register_atfork.")


if __name__ == "__main__":
    main()
