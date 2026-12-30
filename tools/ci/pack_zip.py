#!/usr/bin/env python3
"""Pack the staged portable folder into an AyuGram-style ZIP.

Usage: pack_zip.py <staged_dir> <output.zip>

The staged directory itself (e.g. TG-Bot-Client) becomes the root folder in
the archive, with explicit directory entries for empty folders such as tdata/.
"""
import os
import sys
import zipfile


def dir_info(name: str) -> zipfile.ZipInfo:
    info = zipfile.ZipInfo(name)
    info.compress_type = zipfile.ZIP_STORED
    info.external_attr = (0o40755 << 16) | 0x10
    return info


def main() -> int:
    if len(sys.argv) != 3:
        print("usage: pack_zip.py <staged_dir> <output.zip>", file=sys.stderr)
        return 2
    src = os.path.abspath(sys.argv[1])
    out = os.path.abspath(sys.argv[2])
    if not os.path.isdir(src):
        print(f"staged directory not found: {src}", file=sys.stderr)
        return 1
    root = os.path.basename(os.path.normpath(src))

    count = 0
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        z.writestr(dir_info(root + "/"), b"")
        for dirpath, dirnames, filenames in os.walk(src):
            dirnames.sort()
            filenames.sort()
            rel_dir = os.path.relpath(dirpath, src).replace(os.sep, "/")
            if rel_dir != ".":
                z.writestr(dir_info(f"{root}/{rel_dir}/"), b"")
            for name in filenames:
                full = os.path.join(dirpath, name)
                rel = f"{root}/{(rel_dir + '/') if rel_dir != '.' else ''}{name}"
                z.write(full, rel)
                count += 1
    print(f"packed {count} files into {out} ({os.path.getsize(out)} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
