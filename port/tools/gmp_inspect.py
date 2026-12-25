#!/usr/bin/env python3
"""Inspect and validate GTA2 GMP files without loading game data into the engine."""
import argparse
from collections import Counter
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import sys

BASE_BYTES = 256 * 256 * 4
RGEN_BYTES = 0x2210 + 2 * 0x1108 + 6
ENGINE_CHUNKS = {b"DMAP", b"ZONE", b"MOBJ", b"ANIM", b"LGHT", b"RGEN"}
OPAQUE_CHUNKS = {b"CMAP", b"PSXM", b"EDIT"}
MAX_FILE = 64 * 1024 * 1024


class InvalidMap(ValueError):
    def __init__(self, offset, message):
        super().__init__(message)
        self.offset = offset


def inspect(data):
    """Return a report; diagnostics contain absolute byte offsets."""
    issues = []
    chunks = []
    stats = {}
    error_count = 0
    omitted = 0

    def issue(offset, message, severity="error"):
        nonlocal error_count, omitted
        error_count += severity == "error"
        if len(issues) < 200:
            issues.append(dict(offset=offset, severity=severity, message=message))
        else:
            omitted += 1

    def fail(offset, message):
        raise InvalidMap(offset, message)

    def u32(at):
        return struct.unpack_from("<I", data, at)[0]

    try:
        if len(data) < 6 or data[:4] != b"GBMP":
            fail(0, "Expected GBMP header")
        version = struct.unpack_from("<H", data, 4)[0]
        stats["version"] = version
        if version != 500:
            issue(4, f"Unsupported version {version}; only version 500 is validated")
        pos = 6
        seen = set()
        while pos < len(data):
            if len(chunks) >= 4096:
                fail(pos, "Chunk count exceeds inspection limit")
            if len(data) - pos < 8:
                fail(pos, "Truncated chunk header")
            tag = data[pos:pos + 4]
            size = u32(pos + 4)
            start = pos + 8
            end = start + size
            label = "".join(chr(c) if 32 <= c <= 126 else f"\\x{c:02x}" for c in tag)
            chunks.append(dict(type=label, offset=pos, size=size))
            if end > len(data):
                fail(pos + 4, "Chunk extends past end of file")
            if tag in ENGINE_CHUNKS and tag in seen:
                issue(pos, "Duplicate engine chunk")
            seen.add(tag)
            if tag == b"DMAP":
                if size < BASE_BYTES + 8:
                    issue(start, "Truncated DMAP")
                else:
                    nc = u32(start + BASE_BYTES)
                    if nc > 0x20000 - 1024:
                        issue(start + BASE_BYTES, "Column word count exceeds engine limit")
                    block_count_at = start + BASE_BYTES + 4 + 4 * nc
                    if block_count_at + 4 > end:
                        issue(start + BASE_BYTES, "Column data extends past DMAP")
                    else:
                        nb = u32(block_count_at)
                        if nb > 0x20000 - 200:
                            issue(block_count_at, "Block count exceeds engine limit")
                        if block_count_at + 4 + nb * 12 != end:
                            issue(block_count_at, "Block data size does not match DMAP")
                        else:
                            columns_at = start + BASE_BYTES + 4
                            bases = struct.unpack_from("<65536I", data, start)
                            columns = struct.unpack_from(f"<{nc}I", data, columns_at)
                            spans = []
                            used_blocks = set()
                            first_base = {}
                            for cell, idx in enumerate(bases):
                                first_base.setdefault(idx, cell)
                            for idx in sorted(first_base):
                                if idx >= nc:
                                    issue(start + first_base[idx] * 4, "Column base index out of range")
                                    continue
                                word = columns[idx]
                                height, offset = word & 255, (word >> 8) & 255
                                stop = idx + 1 + height - offset
                                if height < offset or stop > nc:
                                    issue(columns_at + 4 * idx, "Invalid column height or span")
                                    continue
                                spans.append((idx, stop))
                                for j in range(idx + 1, stop):
                                    block = columns[j]
                                    if block >= nb:
                                        issue(columns_at + 4 * j, "Block index out of range")
                                        break
                                    else:
                                        used_blocks.add(block)
                            for left, right in zip(spans, spans[1:]):
                                if left[1] > right[0]:
                                    issue(columns_at + 4 * right[0], "Referenced column spans overlap")
                            stats["dmap"] = dict(column_words=nc, blocks=nb,
                                                 referenced_columns=len(spans), referenced_blocks=len(used_blocks))
            elif tag == b"ZONE":
                counts = Counter()
                p = start
                while p < end:
                    if end - p < 6:
                        issue(p, "Truncated zone header")
                        break
                    kind, x, y, w, h, length = struct.unpack_from("6B", data, p)
                    if p + 6 + length > end:
                        issue(p + 5, "Zone name extends past ZONE")
                        break
                    if not w or not h or x + w > 256 or y + h > 256:
                        issue(p + 1, "Zone rectangle outside map or empty")
                    if kind > 20:
                        issue(p, "Unknown zone type", "warning")
                    counts[kind] += 1
                    p += 6 + length
                stats["zones"] = dict(sorted(counts.items()))
            elif tag in (b"MOBJ", b"LGHT"):
                stride = 6 if tag == b"MOBJ" else 16
                if size % stride:
                    issue(start, f"{tag.decode()} size must be divisible by {stride}")
                stats[tag.decode().lower() + "_records"] = size // stride
            elif tag == b"ANIM":
                p, count = start, 0
                while p < end:
                    if end - p < 6:
                        issue(p, "Truncated animation header")
                        break
                    length = data[p + 4]
                    if p + 6 + 2 * length > end:
                        issue(p + 4, "Animation frames extend past ANIM")
                        break
                    count += 1
                    p += 6 + 2 * length
                stats["animations"] = count
            elif tag == b"RGEN":
                if size != RGEN_BYTES:
                    issue(start, f"RGEN must be {RGEN_BYTES} bytes for the engine loader")
            elif tag not in OPAQUE_CHUNKS:
                issue(pos, "Unknown chunk; payload not validated", "warning")
            pos = end
        if b"DMAP" not in seen:
            issue(6, "Required DMAP chunk missing")
        if b"RGEN" not in seen:
            issue(6, "No route data; route connectivity was not checked", "warning")
    except InvalidMap as exc:
        issue(exc.offset, str(exc))
    if omitted:
        issues.append(dict(offset=0, severity="warning", message=f"{omitted} further diagnostics omitted"))
    return dict(chunks=chunks, stats=stats, issues=issues, valid=error_count == 0)


def read_map(path):
    if path.stat().st_size > MAX_FILE:
        raise ValueError(f"File exceeds {MAX_FILE} byte inspection limit")
    return inspect(path.read_bytes())


def resource_name(name, ext):
    return bool(re.fullmatch(r"[A-Za-z0-9_-]{1,63}\." + ext, name, re.IGNORECASE | re.ASCII))


def check_bundle(root, names):
    errors = []
    for name, ext in zip(names, ("gmp", "sty", "scr")):
        if not resource_name(name, ext):
            errors.append(f"Invalid {ext} filename: {name}")
            continue
        path = root / "data" / name
        if not path.is_file():
            errors.append(f"Missing resource: {path}")
        elif ext == "gmp":
            report = read_map(path)
            if not report["valid"]:
                errors.append(f"Invalid GMP: {path}")
                errors.extend(f"  0x{i['offset']:X}: {i['message']}" for i in report["issues"] if i["severity"] == "error")
        elif ext == "sty":
            with path.open("rb") as f:
                if f.read(6) != b"GBST\xbc\x02":
                    errors.append(f"Expected STY version 700: {path}")
        elif ext == "scr" and not 77538 <= path.stat().st_size <= 82656:
            errors.append(f"SCR size outside engine read limits: {path}")
    return errors


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    for name in ("inspect", "validate"):
        p = sub.add_parser(name)
        p.add_argument("files", nargs="+", type=Path)
        p.add_argument("--json", action="store_true")
    for name in ("check-stage", "launch"):
        p = sub.add_parser(name)
        p.add_argument("--root", required=True, type=Path, help="Game folder containing data/")
        for ext in ("gmp", "sty", "scr"):
            p.add_argument("--" + ext, required=True, help=f"{ext.upper()} filename in data/")
        if name == "launch":
            p.add_argument("--game", required=True, type=Path, help="Game executable")
    args = parser.parse_args()
    if args.command in ("check-stage", "launch"):
        root = args.root.resolve()
        names = (args.gmp, args.sty, args.scr)
        try:
            errors = check_bundle(root, names)
        except (OSError, ValueError) as exc:
            errors = [str(exc)]
        if errors:
            print("\n".join(errors), file=sys.stderr)
            return 1
        if args.command == "check-stage":
            print("Stage files present; GMP validation passed.")
            return 0
        game = args.game.resolve()
        if not game.is_file():
            print(f"Executable not found: {game}", file=sys.stderr)
            return 1
        env = os.environ.copy()
        env["GTA2_DIR"] = str(root)
        env["GTA2_CUSTOM_STAGE"] = ",".join(names)
        try:
            return subprocess.run([str(game), "--data", str(root)], cwd=root, env=env, check=False).returncode
        except OSError as exc:
            print(f"Cannot start {game}: {exc}", file=sys.stderr)
            return 1
    result = []
    for path in args.files:
        try:
            report = read_map(path)
        except (OSError, ValueError) as exc:
            report = dict(valid=False, chunks=[], stats={}, issues=[dict(offset=0, severity="error", message=str(exc))])
        result.append(dict(file=str(path), **report))
    if args.json:
        print(json.dumps(result, indent=2, ensure_ascii=False))
    else:
        for report in result:
            print(f"{report['file']}: {'OK' if report['valid'] else 'INVALID'}")
            if args.command == "inspect":
                for c in report["chunks"]:
                    print(f"  {c['type']} @ 0x{c['offset']:X} ({c['size']} bytes)")
                print(f"  {report['stats']}")
            for i in report["issues"]:
                print(f"  {i['severity']} @ 0x{i['offset']:X}: {i['message']}")
    return int(any(not report["valid"] for report in result))


if __name__ == "__main__":
    sys.exit(main())
