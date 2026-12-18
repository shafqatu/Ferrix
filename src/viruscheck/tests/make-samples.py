#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Harmless files for trying the virus check: make-samples.py FOLDER

The "virus" in them is EICAR's test file, 68 letters every checker knows by
agreement (eicar.org). It's put together here, so this script isn't one itself.
"""
import hashlib, io, os, struct, sys, zipfile, zlib

out = sys.argv[1]
os.makedirs(out, exist_ok=True)
EICAR = (r"X5O!P%@AP[4\PZX54(P^)7CC)7}$" + "EICAR-STANDARD-" + "ANTIVIRUS-TEST-FILE!$H+H*").encode()
assert hashlib.sha256(EICAR).hexdigest() == "275a021bbfb6489e54d471899f7db9d1663fc695ec2fe2a2c4538aabf651fd0f"


def put(name, data):
    path = os.path.join(out, name)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data)


def zipped(files):
    b = io.BytesIO()
    with zipfile.ZipFile(b, "w", zipfile.ZIP_DEFLATED) as z:
        for n, d in files.items():
            z.writestr(n, d)
    return b.getvalue()


def zip_locked(name, data, password):
    """The old zip password (ZipCrypto), which Python only reads"""
    table = [0] * 256
    for i in range(256):
        c = i
        for _ in range(8):
            c = (c >> 1) ^ 0xEDB88320 if c & 1 else c >> 1
        table[i] = c
    crc32 = lambda c, b: (c >> 8) ^ table[(c ^ b) & 0xFF]
    k = [0x12345678, 0x23456789, 0x34567890]

    def key(b):
        k[0] = crc32(k[0], b)
        k[1] = ((k[1] + (k[0] & 0xFF)) * 134775813 + 1) & 0xFFFFFFFF
        k[2] = crc32(k[2], k[1] >> 24)

    for b in password:
        key(b)
    crc = zlib.crc32(data) & 0xFFFFFFFF
    body = bytearray()
    for b in bytes(11) + bytes([crc >> 24]) + data:
        t = (k[2] | 2) & 0xFFFF
        body.append(b ^ (((t * (t ^ 1)) >> 8) & 0xFF))
        key(b)
    n = name.encode()
    local = struct.pack("<IHHHHHIIIHH", 0x04034B50, 20, 1, 0, 0, 0x5A21, crc, len(body), len(data), len(n), 0) + n + bytes(body)
    central = struct.pack("<IHHHHHHIIIHHHHHII", 0x02014B50, 20, 20, 1, 0, 0, 0x5A21, crc, len(body), len(data), len(n), 0, 0, 0, 0, 0, 0) + n
    return local + central + struct.pack("<IHHHHIIH", 0x06054B50, 0, 0, 1, 1, len(central), len(local), 0)


def rar_stored(name, data):
    """RAR 4, not squeezed"""
    n = name.encode()

    def block(kind, flags, rest, extra=b""):
        head = struct.pack("<BHH", kind, flags, 7 + len(rest)) + rest
        return struct.pack("<H", zlib.crc32(head) & 0xFFFF) + head + extra

    file = struct.pack("<IIBIIBBHI", len(data), len(data), 3, zlib.crc32(data) & 0xFFFFFFFF, 0x5A210000, 20, 0x30, len(n), 0o100644) + n
    return b"Rar!\x1a\x07\x00" + block(0x73, 0, bytes(6)) + block(0x74, 0x8000, file, data) + block(0x7B, 0x4000, b"")


put("notes.txt", b"Milk, bread, a new lamp.\n" * 40)
put("test virus.com", EICAR)
put("inside.zip", zipped({"holiday/a.txt": b"hello " * 500, "holiday/test.com": EICAR}))
put("twice inside.zip", zipped({"inner.zip": zipped({"test.com": EICAR})}))
put("fine.zip", zipped({"a.txt": b"hello " * 500, "b/c.txt": b"there " * 900}))
put("locked (secret).zip", zip_locked("test.com", EICAR, b"secret"))
put("locked fine (secret).zip", zip_locked("letter.txt", b"Dear all, " * 30, b"secret"))
put("archive.rar", rar_stored("test.com", EICAR))
put("fine.rar", rar_stored("letter.txt", b"Dear all, " * 30))
whole = zipped({"a.bin": os.urandom(40000), "b.bin": os.urandom(40000)})
put("broken off.zip", whole[: len(whole) // 2])
put("broken off.rar", rar_stored("letter.txt", b"Dear all, " * 300)[:900])
put("more/folder/deep.txt", b"deep")
with open(os.path.join(out, "film.mkv"), "wb") as f:     # 3 GB of nothing (it takes no room)
    f.truncate(3 << 30)
print(len(EICAR), "letters of test virus; samples in", out)
