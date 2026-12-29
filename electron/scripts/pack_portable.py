"""Zip the AyuGram-style portable folder, keeping its empty tdata/ directory."""
import os
import sys
import zipfile


def main():
    if len(sys.argv) != 3:
        print("usage: pack_portable.py <portable-root-dir> <output-zip>")
        return 2

    root = os.path.abspath(sys.argv[1])
    out = os.path.abspath(sys.argv[2])
    parent = os.path.dirname(root)
    root_name = os.path.basename(root)
    if not os.path.isdir(root):
        print("missing folder:", root)
        return 1

    out_dir = os.path.dirname(out)
    if out_dir and not os.path.isdir(out_dir):
        os.makedirs(out_dir)

    count = 0
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
        zf.writestr(root_name + "/", b"")
        for dirpath, dirnames, filenames in os.walk(root):
            dirnames.sort()
            filenames.sort()
            rel = os.path.relpath(dirpath, parent).replace(os.sep, "/")
            if rel != root_name:
                zf.writestr(rel + "/", b"")
            for name in filenames:
                full = os.path.join(dirpath, name)
                arc = os.path.relpath(full, parent).replace(os.sep, "/")
                zf.write(full, arc)
                count += 1

    print("wrote %s (%d files, %d bytes)" % (out, count, os.path.getsize(out)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
