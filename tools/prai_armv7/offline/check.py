#!/usr/bin/env python3
"""Check the offline test inputs, ARM32 ELF properties and optional API 16 exports."""
import argparse
from pathlib import Path
import re
import subprocess
import xml.etree.ElementTree as ET
from zipfile import ZipFile

from prepare import LIB, require


def elf(path):
    return subprocess.check_output(["llvm-readelf", "-W", "-h", "-l", "-d",
                                    "--dyn-syms", path], text=True)


def symbols(data, imports=False):
    result = set()
    for line in data.splitlines():
        row = line.split()
        if len(row) < 8 or not row[0].rstrip(":").isdigit():
            continue
        if row[4] not in ("WEAK", "GLOBAL") or (row[6] == "UND") != imports:
            continue
        if imports and row[4] == "WEAK":
            continue
        if not imports and row[5] not in ("DEFAULT", "PROTECTED"):
            continue
        result.add(row[7].split("@")[0])
    return result


def check_elf(data):
    require("ELF32" in data and re.search(r"Machine:\s+ARM", data), "expected ARM32")
    for marker in ("(HASH)", "(REL)", "GNU_RELRO", "BIND_NOW"):
        require(marker in data, f"missing {marker}")
    require(re.search(r"^\s*GNU_STACK\s+.*\sRW\s", data, re.M), "stack permissions")
    require(not re.search(r"^\s*LOAD\s+.*W\s*E", data, re.M), "writable code")
    require(not re.search(r"\((ANDROID_REL|RELR|RELA)|TEXTREL|^\s*TLS\s", data, re.M),
            "modern ELF feature or text relocation")


def check(work, system):
    root = ET.parse(Path(__file__).with_name("AndroidManifest.xml")).getroot()
    attr = "{http://schemas.android.com/apk/res/android}"
    require(not root.findall("uses-permission"), "probe must not request permissions")
    services = root.findall("application/service")
    slots = [s for s in services if s.get(attr+"isolatedProcess") == "true"]
    require(len(services) == 3 and len(slots) == 2, "unexpected services")
    require(all(s.get(attr+"exported") == "false" for s in slots) and
            {s.get(attr+"process") for s in slots} == {":renderer", ":renderer2"},
            "unsafe renderer slots")
    require(services[0].get(attr+"permission") == "android.permission.DUMP", "unguarded host")
    output = {name: elf(work / name) for name in (LIB, "libprjb.so")}
    with ZipFile(work / "probe.apk") as apk:
        require(apk.read("classes.dex")[:8] == b"dex\n035\0", "requires Dalvik DEX 035")
        for name, data in output.items():
            check_elf(data)
            require(apk.read("lib/armeabi-v7a/" + name) == (work / name).read_bytes(),
                    f"APK differs from {name}")
    require({"JNI_OnLoad", "Java_J_N_OO"} <= symbols(output[LIB]), "wrong JNI layout")
    require("__emutls_get_address" in symbols(output["libprjb.so"]), "missing compiler-rt TLS")
    if system:
        for name, data in output.items():
            dependencies = re.findall(r"Shared library: \[([a-zA-Z0-9_.]+)\]", data)
            require(dependencies, "missing dynamic dependencies")
            exports = set()
            for lib in dependencies:
                exports |= symbols(output[lib] if lib in output else elf(system / lib))
            missing = symbols(data, True) - exports
            require(not missing, f"{name} unresolved: {sorted(missing)}")
    print("PASS isolated manifest, DEX 035, ARM32 load format, JNI exports and hardening" +
          (", device symbols" if system else ""))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("work", type=Path)
    parser.add_argument("--system", type=Path, help="device /system/lib library copies")
    args = parser.parse_args()
    check(args.work, args.system)
