#!/usr/bin/env python3
"""Prepare one pinned open-source Chromium ContentShell for a local ARM32 loader test."""
import argparse
import binascii
import hashlib
import io
from pathlib import Path
import struct
import subprocess
import zipfile
import zlib

REV = 1465706
URL = f"https://storage.googleapis.com/chromium-browser-snapshots/Android/{REV}/chrome-android.zip"
APK_HASH = "d1d90868e972e15e6d1cd099eb9a22de141101dc270968232d9e3b7f0fb00211"
LIB_HASH = "c1bb07cc747d621fbf2e9c7c737eacb2eacf421f6c7f675163fc43244da9fe29"
LIB = "libcontent_shell_content_view.so"


def require(test, message):
    if not test:
        raise ValueError(message)


def fetch(path):
    def read_range(span):
        return subprocess.check_output(["curl", "-fsS", "--retry", "2", "--max-filesize",
                                        "78000000", "--range", span, URL])
    # Range support avoids downloading Chromium and the System WebView APKs.
    with zipfile.ZipFile(io.BytesIO(read_range("-8192"))) as archive:
        info = archive.getinfo("chrome-android/apks/ContentShell.apk")
        offset = info.header_offset - archive.infolist()[0].header_offset
        require(info.file_size == 123210445 and info.compress_size == 73287479 and
                info.compress_type == 8 and offset >= 0, "archive changed")
    data = read_range(f"{offset}-{offset+info.compress_size+4095}")
    require(data[:4] == b"PK\x03\x04", "bad zip range")
    start = 30 + sum(struct.unpack_from("<HH", data, 26))
    decoder = zlib.decompressobj(-15)
    apk = decoder.decompress(data[start:start + info.compress_size], info.file_size + 1)
    require(decoder.eof and binascii.crc32(apk) == info.CRC and
            hashlib.sha256(apk).hexdigest() == APK_HASH, "unexpected APK")
    path.write_bytes(apk)


def legacy_hash(name):
    # System V ABI .hash, for Bionic's symbol lookup before API 23.
    value = 0
    for c in name:
        value = (value << 4) + c
        high = value & 0xf0000000
        value = (value ^ (high >> 24)) & ~high
    return value


def adapt(image):
    require(hashlib.sha256(image).hexdigest() == LIB_HASH, "unexpected ContentShell ELF")
    elf = bytearray(image)
    phoff, shoff = struct.unpack_from("<II", elf, 28)
    _, phnum, _, shnum, names = struct.unpack_from("<5H", elf, 42)
    sections = [struct.unpack_from("<10I", elf, shoff + 40*i) for i in range(shnum)]

    def string(start):
        return bytes(elf[start:elf.index(0, start)])

    index = {string(sections[names][4] + s[0]): i for i, s in enumerate(sections)}
    syms = sections[index[b".dynsym"]]
    strings = sections[index[b".dynstr"]][4]
    count = syms[5] // 16
    buckets, chains = [0] * 97, [0] * count
    for i in range(1, count):
        offset = syms[4] + 16 * i
        if struct.unpack_from("<H", elf, offset + 14)[0] == 0:
            continue
        name = string(strings + struct.unpack_from("<I", elf, offset)[0])
        bucket = legacy_hash(name) % len(buckets)
        chains[i] = buckets[bucket]
        buckets[bucket] = i
    table = struct.pack("<%dI" % (2 + count + len(buckets)), len(buckets), count,
                        *buckets, *chains)

    # Make the already reserved RELRO padding file-backed. Do not move code,
    # change segment permissions, remove RELRO or create any writable code.
    idx = index[b".relro_padding"]
    pad = sections[idx]
    require(pad[1] == 8 and len(table) <= pad[5] and not any(elf[pad[4]:pad[4]+pad[5]]),
            "no space for SysV table")
    elf[pad[4]:pad[4]+len(table)] = table
    shname = sections[names][4] + pad[0]
    elf[shname:shname+6] = b".hash\0"
    struct.pack_into("<10I", elf, shoff+40*idx, pad[0], 5, 2, pad[3], pad[4],
                     len(table), index[b".dynsym"], 0, 4, 4)
    backed = protected = False
    for offset in range(phoff, phoff + 32 * phnum, 32):
        kind, pos, addr, _, filesz, memsz, flags, _ = struct.unpack_from("<8I", elf, offset)
        if pos + filesz != pad[4] or addr + filesz != pad[3]:
            continue
        require(filesz + pad[5] == memsz, "unexpected RELRO layout")
        if kind == 1 and flags == 6:
            backed = True
        elif kind == 0x6474e552 and flags == 4:
            protected = True
        else:
            raise ValueError("unexpected segment")
        struct.pack_into("<I", elf, offset+16, memsz)
    require(backed and protected, "missing RELRO protection")

    dyn = sections[index[b".dynamic"]]
    entries = []
    replaced = set()
    for off in range(dyn[4], dyn[4]+dyn[5], 8):
        tag, val = struct.unpack_from("<II", elf, off)
        if tag == 1:
            name = string(strings + val)
            if name in (b"libtest_trace_processor.so", b"libaaudio.so", b"libmediandk.so"):
                replaced.add(name)
                if name == b"libtest_trace_processor.so":
                    # Its sole required export is __emutls_get_address from compiler-rt.
                    elf[strings+val:strings+val+11] = b"libprjb.so\0"
                else:
                    continue
        if not tag:
            break
        entries.append((tag, val))
    require(len(replaced) == 3, "unexpected dependencies")
    entries.extend([(4, pad[3]), (0, 0)])
    data = b"".join(struct.pack("<II", *pair) for pair in entries)
    require(len(data) <= dyn[5], "dynamic table overflow")
    elf[dyn[4]:dyn[4]+dyn[5]] = data.ljust(dyn[5], b"\0")
    return elf


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("work", type=Path)
    args = parser.parse_args()
    apk = args.work / f"ContentShell-{REV}.apk"
    if not apk.exists():
        fetch(apk)
    require(hashlib.sha256(apk.read_bytes()).hexdigest() == APK_HASH, "wrong APK digest")
    subprocess.run(["apksigner", "verify", apk], check=True)
    with zipfile.ZipFile(apk) as archive:
        (args.work / LIB).write_bytes(adapt(archive.read("lib/armeabi-v7a/" + LIB)))


if __name__ == "__main__":
    main()
