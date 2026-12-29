"""Check that app.asar packs the Electron entry files and the entire web build under web/.

Usage: python verify_asar.py <path/to/app.asar> [--min-web-files N]

Reads the ASAR header directly (no Node/Electron needed) and fails with a non-zero
exit code when the archive does not look like the portable layout expects:
  main.cjs, preload.cjs, package.json and web/index.html at the archive root.
"""
import json
import struct
import sys

MIN_WEB_FILES = 1000


def load_archive(path):
    with open(path, "rb") as fh:
        head = fh.read(16)
        if len(head) < 16:
            raise ValueError("file is too small to be an ASAR archive")
        size_pickle_payload, header_buf_size, header_payload_size, json_len = struct.unpack("<IIII", head)
        if size_pickle_payload != 4:
            raise ValueError(f"unexpected size pickle prefix: {size_pickle_payload}")
        if header_buf_size != header_payload_size + 4:
            raise ValueError("inconsistent ASAR header sizes")
        raw = fh.read(json_len)
        if len(raw) != json_len:
            raise ValueError("truncated ASAR header")
        header = json.loads(raw.decode("utf-8"))
        fh.seek(0, 2)
        archive_size = fh.tell()
    data_offset = 8 + header_buf_size
    return header, data_offset, archive_size


def walk(node, prefix=""):
    for name, entry in (node.get("files") or {}).items():
        rel = f"{prefix}/{name}" if prefix else name
        if "files" in entry:
            yield from walk(entry, rel)
        else:
            if entry.get("unpacked"):
                raise ValueError(f"unexpected unpacked entry: {rel}")
            yield rel, int(entry["size"]), int(entry["offset"])


def main(argv):
    args = [a for a in argv[1:]]
    min_web = MIN_WEB_FILES
    if "--min-web-files" in args:
        idx = args.index("--min-web-files")
        min_web = int(args[idx + 1])
        del args[idx:idx + 2]
    if len(args) != 1:
        print(__doc__.strip().splitlines()[0])
        return 2
    asar_path = args[0]

    header, data_offset, archive_size = load_archive(asar_path)
    entries = list(walk(header))
    by_path = {rel: (size, offset) for rel, size, offset in entries}

    required = ["main.cjs", "preload.cjs", "package.json", "web/index.html"]
    missing = [rel for rel in required if rel not in by_path]
    if missing:
        raise AssertionError(f"app.asar is missing required entries: {missing}")

    web_entries = [(rel, size, offset) for rel, size, offset in entries if rel.startswith("web/")]
    if len(web_entries) < min_web:
        raise AssertionError(f"web/ has only {len(web_entries)} files in app.asar (expected >= {min_web})")
    if "web/assets" not in {rel.rsplit("/", 1)[0] for rel, _, _ in web_entries}:
        raise AssertionError("web/assets directory is missing from app.asar")

    exts = {rel.rsplit(".", 1)[-1].lower() for rel, _, _ in web_entries if "." in rel}
    for ext in ("html", "js", "css", "wasm", "svg", "png", "woff2"):
        if ext not in exts:
            raise AssertionError(f"web/ in app.asar has no .{ext} files")

    for rel, (size, offset) in by_path.items():
        if offset < 0 or offset + size > archive_size - data_offset:
            raise AssertionError(f"entry {rel} points outside the archive data section")

    print(f"app.asar OK: {len(entries)} files total, {len(web_entries)} under web/, "
          f"{archive_size} bytes archive, {len(by_path)} entries checked")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv))
    except Exception as exc:  # noqa: BLE001
        print(f"verify_asar failed: {exc}", file=sys.stderr)
        sys.exit(1)
