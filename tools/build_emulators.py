#!/usr/bin/env python3
"""Build a local Launchiine emulator catalog, optional cover cache and playlists."""
import argparse
from collections import Counter
import csv
from dataclasses import dataclass
import hashlib
import json
import os
from pathlib import Path
import re
import stat
import struct
import subprocess
import tempfile
import unicodedata
import zlib

from build_library import MIB, local, require, write_index


EXTENSIONS = {
    "nes": {"nes", "fds"}, "snes": {"sfc", "smc"}, "gb": {"gb"}, "gbc": {"gbc"},
    "gba": {"gba"}, "genesis": {"md", "gen", "smd"}, "n64": {"z64", "n64", "v64"},
    "nds": {"nds"}, "pce": {"pce"}, "psx": {"cue", "chd", "pbp"}, "arcade": {"zip", "7z"},
}
EMULATORS = {
    "RetroArch": set(EXTENSIONS) - {"n64", "nds"},
    "FCE Ultra GX": {"nes"}, "FCEUGX": {"nes"}, "Snes9x GX": {"snes"}, "Snes9xGX": {"snes"},
    "VBA GX": {"gb", "gbc", "gba"}, "VBAGX": {"gb", "gbc", "gba"},
    "Visual Boy Advance GX": {"gb", "gbc", "gba"},
    "mGBA": {"gb", "gbc", "gba"}, "Gambatte": {"gb", "gbc"},
    "Genesis Plus GX": {"genesis"}, "Genesis Plus GX ULTIMATE": {"genesis"}, "GenPlusGX": {"genesis"}, "Our64": {"n64"}, "NooDS": {"nds", "gba"},
    "WiiUStation": {"psx"}, "PCSX-ReARMed": {"psx"}, "FinalBurn Neo": {"arcade"}, "FBNeo": {"arcade"},
}
LIMITS = {"title": 255, "publisher": 128, "genre": 128, "collection": 96, "emulator": 96}
MAX_ROWS, MAX_BYTES = 10000, 4 * MIB
FAT_INVALID = re.compile(r'[/\\:*?"<>|\x00-\x1f\x7f]')
UNSAFE_TEXT = re.compile(r"[\x00-\x1f\x7f-\x9f\u2028\u2029\ufffd]")
REMAPS = {
    "swap-ab": {"a": 0, "b": 8},
    "swap-ab-xy": {"a": 0, "b": 8, "x": 1, "y": 9},
    "swap-lr": {"l": 11, "r": 10},
}
MAX_WIDTH, MAX_HEIGHT = 480, 1024


def assignments(specs, label):
    result = {}
    for spec in specs:
        platform, _, value = spec.partition("=")
        require(platform in EXTENSIONS and value, f"Expected {label} as platform=value")
        require(platform not in result, f"Duplicate {label} for {platform}")
        result[platform] = value
    return result


def identity(platform, relative):
    # Case-insensitive identity survives metadata edits and host path changes.
    return platform + "/" + unicodedata.normalize("NFC", relative.casefold())


def valid_component(value):
    return (0 < len(value.encode()) <= 255 and not value.startswith((" ", "."))
            and not value.endswith((" ", ".")) and not FAT_INVALID.search(value) and not UNSAFE_TEXT.search(value))


def check_relative(relative):
    require(len(relative.encode()) <= 512 and all(valid_component(p) for p in relative.split("/")),
            f"Unsafe or long relative path {relative!r}")


def check_emulator(platform, name):
    require(not name or platform in EMULATORS.get(name, ()),
            f"Unknown or incompatible emulator display name for {platform}: {name!r}")


def metadata_rows(path):
    if not path:
        return {}
    path = local(path, limit=MAX_BYTES)
    result = {}
    with path.open(encoding="utf-8-sig", newline="") as stream:
        reader = csv.DictReader(stream, strict=True)
        headers = reader.fieldnames or []
        require(len(headers) == len(set(headers)) and {"platform", "path"} <= set(headers)
                <= {"platform", "path", "year", "players", "art", "core", "remap", *LIMITS}, "Invalid metadata CSV headers")
        for row in reader:
            require(None not in row and None not in row.values(), "Malformed metadata CSV")
            platform, relative = row["platform"], row["path"]
            require(platform in EXTENSIONS, f"Unknown metadata platform on line {reader.line_num}")
            check_relative(relative)
            key = identity(platform, relative)
            require(key not in result, f"Duplicate metadata on line {reader.line_num}")
            for name, limit in LIMITS.items():
                value = row.get(name, "")
                require(value == value.strip() and len(value.encode()) <= limit
                        and not UNSAFE_TEXT.search(value),
                        f"Invalid {name} on line {reader.line_num}")
            require(re.fullmatch("[1-9][0-9]{3}|", row.get("year", "")), "Expected a four-digit year")
            require(re.fullmatch("[1-9][0-9]?|", row.get("players", "")), "Expected 1–99 players")
            check_emulator(platform, row.get("emulator"))
            if row.get("core") or row.get("remap"):
                core = row.get("core", "")
                require(platform in EMULATORS["RetroArch"] and row.get("remap") in REMAPS,
                        "Expected an explicit supported RetroArch remap preset")
                require(re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9 .()+_-]{0,95}", core)
                        and valid_component(core) and ".." not in core, "Invalid RetroArch core name")
            if row.get("art"):
                check_relative(row["art"])
                row["art"] = path.parent / row["art"]
            result[key] = row
            require(len(result) <= MAX_ROWS, "Too many metadata records")
    return result


def files(root, platform):
    # Never open ROMs or inspect the contents of archives. Ignore hidden Mac
    # sidecars, cues' companion tracks and other files outside the allowlist.
    pending, seen = [root], set()
    while pending:
        directory = pending.pop()
        for path in directory.iterdir():
            if path.name.startswith("."):
                continue
            info = path.lstat()
            require(not stat.S_ISLNK(info.st_mode), "Linked entries are unsupported")
            relative = path.relative_to(root).as_posix()
            if stat.S_ISDIR(info.st_mode):
                check_relative(relative)
                pending.append(local(path, directory=True))
            elif path.suffix[1:].lower() in EXTENSIONS[platform]:
                check_relative(relative)
                require(stat.S_ISREG(info.st_mode) and 0 < info.st_size <= 0xffffffff,
                        f"Expected a nonempty regular file of FAT32 size: {relative!r}")
                yield relative, info.st_size
            else:
                continue
            key = identity(platform, relative)
            require(key not in seen, "Duplicate path after normalization")
            seen.add(key)
            require(len(seen) <= 100000, "Too many files or subdirectories")


@dataclass(frozen=True)
class Entry:
    key: str
    platform: str
    relative: str
    title: str
    size: int
    fields: dict

    def row(self):
        values = (self.key, self.platform, self.relative, self.title,
                  *(self.fields.get(k, "") for k in ("publisher", "genre", "year", "players", "collection", "emulator")),
                  str(self.size))
        line = ("\t".join(values) + "\n").encode()
        require(len(line) <= 2048, "Catalog row too large")
        return line


def scan(roots, metadata, preferences):
    overrides = metadata_rows(metadata)
    entries, keys = [], set()
    for platform, root in roots.items():
        preference = preferences.get(platform, "")
        check_emulator(platform, preference)
        count = len(entries)
        for relative, size in files(root, platform):
            canonical = identity(platform, relative)
            key = hashlib.sha256(canonical.encode()).hexdigest()[:16].upper()
            require(key != "0" * 16 and key not in keys, "Duplicate or invalid game key")
            keys.add(key)
            fields = overrides.pop(canonical, {})
            fields["emulator"] = fields.get("emulator") or preference
            title = fields.get("title") or Path(relative).stem.strip()
            require(title and len(title.encode()) <= LIMITS["title"], "Invalid game title")
            entries.append(Entry(key, platform, relative, title, size, fields))
            require(len(entries) <= MAX_ROWS, "Catalog exceeds 10,000 entries")
        require(len(entries) > count, f"No recognized files for {platform}")
    require(not overrides, "Metadata contains files absent from the selected sources")
    return sorted(entries, key=lambda e: (e.title.casefold(), e.platform, e.key))


def encode(entries):
    require(0 < len(entries) <= MAX_ROWS, "Empty or oversized catalog")
    body = bytearray()
    for entry in entries:
        body.extend(entry.row())
        require(len(body) <= MAX_BYTES, "Catalog exceeds 4 MiB")
    header = f"LUE1\t{len(entries)}\t{zlib.crc32(body):08X}\n".encode()
    require(len(header) + len(body) <= MAX_BYTES, "Catalog exceeds 4 MiB")
    return header + body


def pack_lcv(width, height, rgb):
    require(0 < width <= MAX_WIDTH and 0 < height <= MAX_HEIGHT and len(rgb) == 3 * width * height,
            "Invalid converted cover dimensions")
    out = bytearray(struct.pack(">4sHH", b"LCV1", width, height))
    for r, g, b in zip(*[iter(rgb)] * 3):
        out.append((r & 0xf8) | (g >> 5))
        out.append(((g & 0x1c) << 3) | (b >> 3))
    return out


def cover(path):
    data = local(path).read_bytes()
    if data.startswith(b"LCV1") and len(data) >= 8:
        w, h = struct.unpack(">HH", data[4:8])
        require(0 < w <= MAX_WIDTH and 0 < h <= MAX_HEIGHT and len(data) == 8 + w * h * 2,
                "Invalid LCV1 cover")
        return data
    # Force one known decoder and pass bytes over stdin. No filename is ever
    # interpreted as an ImageMagick expression, command or remote resource.
    if data.startswith(b"\x89PNG\r\n\x1a\n"):
        codec = "png"
    elif data.startswith(b"\xff\xd8\xff"):
        codec = "jpeg"
    else:
        raise ValueError("Expected a local JPEG, PNG or LCV1 cover")
    try:
        ppm = subprocess.run([
            "magick", "-limit", "thread", "1", "-limit", "disk", "0", "-limit", "map", "0",
            "-limit", "memory", "256MiB", "-limit", "width", "8192", "-limit", "height", "8192",
            codec + ":-[0]", "-auto-orient", "-thumbnail", f"{MAX_WIDTH}x{MAX_HEIGHT}>",
            "-background", "black", "-alpha", "remove", "-colorspace", "sRGB", "-strip", "-depth", "8", "ppm:-",
        ], input=data, capture_output=True, check=True, timeout=30).stdout
    except FileNotFoundError as exc:
        raise ValueError("JPEG or PNG artwork requires ImageMagick 7 (magick)") from exc
    except subprocess.SubprocessError as exc:
        raise ValueError(f"Could not convert cover {path.name!r}") from exc
    match = re.match(rb"P6\n([0-9]{1,4}) ([0-9]{1,4})\n255\n", ppm)
    require(match, "Unexpected converter output")
    return pack_lcv(int(match[1]), int(match[2]), ppm[match.end():])


def retroarch_path(entry):
    # Wii U RetroArch stores the entire path in PATH_MAX_LENGTH bytes,
    # including the terminator. An index-only entry has its own wider limit.
    path = f"sd:/roms/{entry.platform}/{entry.relative}"
    require(len(path.encode("utf-8")) < 512, "Wii U RetroArch content paths must fit in 511 UTF-8 bytes")
    require("#" not in entry.relative, "RetroArch reserves # for paths inside archives")
    return path


def playlists(root, entries):
    groups = {}
    for row in entries:
        if row.platform not in EMULATORS["RetroArch"]:
            continue
        name = f"Launchiine - {row.platform}.lpl"
        groups.setdefault(name, []).append({
            "path": retroarch_path(row), "label": row.title,
            "core_path": "DETECT", "core_name": "DETECT", "crc32": "DETECT", "db_name": name,
        })
    if groups:
        folder = root / "retroarch/cores/playlists"
        folder.mkdir(parents=True)
        for name, items in groups.items():
            data = json.dumps({"version": "1.0", "items": items}, ensure_ascii=False, indent=2)
            write_index(folder / name, (data + "\n").encode())
    return len(groups)


def write_remaps(root, entries):
    selected = [e for e in entries if e.fields.get("remap")]
    if not selected:
        return 0
    # RetroArch resolves game, content-directory and core remaps in the same
    # namespace. Reject a game-specific file that could become a broader rule.
    stems = Counter(identity("", Path(e.relative).stem) for e in entries)
    folders = {identity("", Path(e.relative).parent.name or e.platform) for e in entries}
    cores = {}
    for entry in selected:
        preset, core = entry.fields["remap"], entry.fields["core"]
        source = Path(entry.relative)
        retroarch_path(entry)
        require(source.suffix.lower() not in (".zip", ".7z"), "Per-game remaps require an unarchived filename")
        stem = source.stem
        require(valid_component(stem) and valid_component(stem + ".rmp"), "Unsafe remap filename")
        name, group = identity("", stem), identity("", core)
        require(stems[name] == 1 and name not in folders and name != group,
                "Remap basename collides with another game, content folder or core")
        require(cores.setdefault(group, core) == core, "Inconsistent case for RetroArch core")
        directory = root / "retroarch/config/remaps" / core
        directory.mkdir(exist_ok=True, parents=True)
        body = "".join(f'input_player1_btn_{button} = "{value}"\n'
                       for button, value in REMAPS[preset].items())
        write_index(directory / (stem + ".rmp"), body.encode("ascii"))
    return len(selected)


def directory_id(path):
    # A case-insensitive Mac volume may resolve distinct spellings to one directory.
    info = path.stat()
    return info.st_dev, info.st_ino


def build(output, sources, metadata=None, platform_art=(), preferences=(), export_playlists=False):
    output = Path(output)
    require(output.name not in ("", ".", ".."), "Use a new output directory")
    target = local(output.parent, directory=True) / output.name
    require(not os.path.lexists(target), "Output already exists")
    roots = {p: local(d, directory=True) for p, d in assignments(sources, "source").items()}
    require(roots, "Provide one or more sources")
    source_ids = {directory_id(root) for root in roots.values()}
    require(len(source_ids) == len(roots), "Repeated source folders")
    for root in roots.values():
        require(root.parent != root and all(directory_id(p) not in source_ids for p in root.parents),
                "Overlapping source folders")
    require(all(directory_id(p) not in source_ids for p in target.parents), "Choose separate source and output folders")
    art = assignments(platform_art, "platform artwork")
    prefs = assignments(preferences, "preference")
    require((art.keys() | prefs.keys()) <= roots.keys(), "Option for an unselected platform")
    entries = scan(roots, metadata, prefs)
    data = encode(entries)
    art.update({e.key: e.fields["art"] for e in entries if e.fields.get("art")})
    # Build on the same filesystem as the final directory. A failed conversion
    # leaves no partial catalog or mismatched cover set at the destination.
    with tempfile.TemporaryDirectory(dir=target.parent) as tmp:
        stage = Path(tmp) / "package"
        folder = stage / "wiiu/launchiine"
        folder.mkdir(parents=True)
        write_index(folder / "emulator-v1.tsv", data)
        if art:
            (folder / "emulator-art").mkdir()
            for key, path in art.items():
                write_index(folder / "emulator-art" / (key + ".lcv"), cover(path))
        count = playlists(stage, entries) if export_playlists else 0
        remaps = write_remaps(stage, entries)
        require(not os.path.lexists(target), "Output already exists")
        stage.rename(target)
    return Counter(e.platform for e in entries), len(art), count, remaps


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", action="append", required=True, metavar="PLATFORM=DIR",
                        help="Local ROM directory, one per platform: " + ", ".join(EXTENSIONS))
    parser.add_argument("--metadata", type=Path, help="Optional local metadata CSV")
    parser.add_argument("--platform-art", action="append", default=[], metavar="PLATFORM=FILE")
    parser.add_argument("--prefer", action="append", default=[], metavar="PLATFORM=NAME")
    parser.add_argument("--playlists", action="store_true", help="Also stage compatible RetroArch JSON playlists")
    parser.add_argument("--output", type=Path, required=True, help="New local staging folder")
    args = parser.parse_args()
    try:
        counts, artwork, lists, remaps = build(args.output, args.source, args.metadata, args.platform_art,
                                               args.prefer, args.playlists)
        print(", ".join(f"{k}={v}" for k, v in sorted(counts.items())))
        print(f"Staged {sum(counts.values())} entries, {artwork} covers, {lists} playlists and {remaps} remaps. No ROMs copied.")
    except (ValueError, OSError, csv.Error) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
