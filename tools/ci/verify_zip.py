#!/usr/bin/env python3
"""Verify the TG Bot Client portable ZIP layout.

Usage: verify_zip.py <TG-Bot-Client-Portable.zip>
"""
import hashlib
import os
import struct
import sys
import zipfile

ROOT = "TG-Bot-Client/"


def main() -> int:
    if len(sys.argv) != 2:
        print("usage: verify_zip.py <zip>", file=sys.stderr)
        return 2
    path = sys.argv[1]
    with zipfile.ZipFile(path) as z:
        names = z.namelist()
        root_items = sorted({
            n.split("/")[1]
            for n in names
            if n.startswith(ROOT) and len(n.split("/")) > 1 and n.split("/")[1]
        })
        print("zip entries:", len(names))
        print("root items:", root_items)
        assert root_items == [
            "TG-Bot-Client.exe", "log.txt", "modules", "tdata",
        ], root_items
        assert ROOT + "tdata/" in names, "missing tdata/ directory entry"
        assert ROOT + "modules/" in names, "missing modules/ directory entry"
        exe = z.read(ROOT + "TG-Bot-Client.exe")
        assert exe[:2] == b"MZ", "TG-Bot-Client.exe is not a PE file"
        pe_offset = struct.unpack_from("<I", exe, 0x3C)[0]
        assert exe[pe_offset:pe_offset + 4] == b"PE\0\0", "missing PE header"
        machine = struct.unpack_from("<H", exe, pe_offset + 4)[0]
        assert machine == 0x8664, f"unexpected PE machine: {machine:#x}"
        assert len(z.read(ROOT + "log.txt")) == 0, "log.txt should start empty"
        for n in names:
            if n.startswith(ROOT + "modules/") and not n.endswith("/"):
                print("module:", n, len(z.read(n)))
    digest = hashlib.sha256(open(path, "rb").read()).hexdigest()
    print("exe size:", len(exe))
    print("zip size:", os.path.getsize(path))
    print("zip sha256:", digest)
    print("portable zip layout OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
