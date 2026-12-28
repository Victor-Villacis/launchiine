#!/usr/bin/env python3
"""Compile a local GameTDB snapshot into Launchiine's offline search index."""
import argparse
from collections import defaultdict
import csv
from dataclasses import dataclass, field
from html.parser import HTMLParser
import io
import os
from pathlib import Path
import re
import stat
import sys
import tempfile
import unicodedata
import xml.etree.ElementTree as ET
import zipfile
import zlib


MIB = 1024 * 1024
MAX_ENTRIES = 24000
MAX_BYTES = 12 * MIB
VC = {"NES": "NES", "SNES": "Super NES", "PCE": "TurboGrafx-16", "N64": "Nintendo 64",
      "GBA": "Game Boy Advance", "DS": "Nintendo DS", "SMS": "Master System", "MD": "Mega Drive",
      "C64": "Commodore 64", "NEOGEO": "Neo Geo", "MSX": "MSX", "Arcade": "Arcade"}
COMPONENTS = {"00050000": "Game", "00050002": "Demo", "0005000E": "Update", "0005000C": "DLC"}
TITLE_ID = re.compile(r"(00050000|00050002|0005000E|0005000C)-?([0-9A-F]{8})")


def require(condition, message):
    if not condition:
        raise ValueError(message)


def local(path, *, directory=False, limit=16 * MIB):
    """Check each component before following it, including the output parent."""
    path = Path(os.path.abspath(path))
    current = Path(path.anchor)
    excluded = {"/volumes", "/system/volumes", "/media", "/run/media", "/mnt", "/dev",
                "/proc", "/sys", "/net", "/network"}
    require(not path.anchor.startswith(("//", "\\\\")), "Use a local path")
    for part in path.parts[1:]:
        current /= part
        require(current.as_posix().lower() not in excluded, "Use a local copy away from mounted devices")
        require(not current.is_symlink(), "Use direct paths without symlinks")
    info = path.stat()
    if directory:
        require(stat.S_ISDIR(info.st_mode), "Expected a directory")
    else:
        require(stat.S_ISREG(info.st_mode) and 0 < info.st_size <= limit, "Invalid or oversized input file")
    return path


def clean(text):
    return " ".join((text or "").replace("|", " ").split())


def normalize(text):
    # Strip marks only after Latin letters. Keep Japanese voicing marks intact.
    chars = []
    for char in text.lower():
        if char.isalnum():
            if "LATIN" in unicodedata.name(char, ""):
                char = unicodedata.normalize("NFD", char)[0]
            chars.append(char)
        elif not "\u0300" <= char <= "\u036f":
            chars.append(" ")
    return " ".join("".join(chars).split())


@dataclass
class Record:
    key: str
    code: str
    title: str
    platform: str
    region: str = ""
    year: str = ""
    players: str = ""
    genre: str = ""
    publisher: str = ""
    kind: str = "Game"
    tid: str = ""
    folder: str = ""
    aliases: list = field(default_factory=list)

    def row(self):
        names = {normalize(self.title): self.title}
        for value in self.aliases:
            text = normalize(value)
            if text:
                names.setdefault(text, value)
        fields = (self.key, self.tid, self.code, self.title, self.platform, self.region, self.year, self.players,
                  self.genre, self.publisher, "|".join(list(names.values())[1:]), self.kind, self.folder, "|".join(names))
        require(self.title and all(not re.search(r"[\x00-\x1f\x7f]", x) for x in fields), "Invalid row")
        line = ("\t".join(fields) + "\n").encode("utf-8")
        require(len(line) <= 8192, "Index row exceeds 8192 bytes")
        return line


def platform(source, kind, code):
    if kind.startswith("VC-"):
        return VC.get(kind[3:], kind[3:])
    if source == "W":
        return "GameCube" if kind == "GameCube" else "Wii"
    # Wii titles republished as downloadable Wii U software use V codes.
    return "Wii" if kind == "eShop" and code.startswith("V") else "Wii U"


def read_catalog(path, source):
    filename = "wiiutdb.xml" if source == "U" else "wiitdb.xml"
    with zipfile.ZipFile(local(path, limit=64 * MIB)) as archive:
        members = [x for x in archive.infolist() if x.filename.lower() == filename]
        require(len(members) == 1 and 0 < members[0].file_size <= 64 * MIB, f"Expected one bounded {filename}")
        raw = archive.read(members[0])
    require(b"\0" not in raw and b"<!DOCTYPE" not in raw and b"<!ENTITY" not in raw, "Unexpected XML declaration")
    records = []
    expected = None
    for _, game in ET.iterparse(io.BytesIO(raw)):
        if game.tag == ("WiiUTDB" if source == "U" else "WiiTDB"):
            expected = int(game.get("games", "0"))
        if game.tag != "game":
            continue
        code = clean(game.findtext("id"))
        require(re.fullmatch(r"[A-Za-z0-9]{4}(?:[A-Za-z0-9]{2})?", code), "Invalid GameTDB ID")
        kind = clean(game.findtext("type")) or ("Wii" if source == "W" else "WiiU")
        titles = [clean(x.text) for x in game.findall("locale/title") if clean(x.text)]
        title = clean(game.findtext('locale[@lang="EN"]/title')) or (titles[0] if titles else clean(game.get("name")))
        date, inputs = game.find("date"), game.find("input")
        year = date.get("year", "") if date is not None else ""
        players = inputs.get("players", "") if inputs is not None else ""
        records.append(Record(source + ":" + code, code, title, platform(source, kind, code),
                              clean(game.findtext("region")), year if re.fullmatch("[0-9]{4}", year) else "",
                              players if re.fullmatch("[0-9]{1,3}", players) else "", clean(game.findtext("genre")),
                              clean(game.findtext("publisher")), kind, aliases=titles))
        require(len(records) <= MAX_ENTRIES, "Too many GameTDB entries")
        game.clear()
    require(records and (expected is None or len(records) == expected), "Incomplete GameTDB archive")
    return records


def regional_aliases(records):
    # Regional spellings are search hints only. Never infer identity, storage
    # or availability from the shared family code.
    groups = defaultdict(list)
    for row in records:
        if row.region and row.publisher and row.kind not in ("Homebrew", "CUSTOM", "Channel"):
            genres = tuple(sorted(x.strip().casefold() for x in row.genre.split(",")))
            groups[row.key[:2], row.kind, row.code[:3], row.code[4:], row.publisher.casefold(), genres].append(row)
    for family in groups.values():
        if len(family) < 2 or len(family) > 12:
            continue
        for row in family:
            for other in family:
                if (other.region != row.region and row.year and other.year
                        and abs(int(row.year) - int(other.year)) <= 2):
                    row.aliases.append(other.title)


class TitleMap(HTMLParser):
    """Read game ID / product pairs from a local WiiUBrew Title database snapshot."""
    def __init__(self):
        super().__init__()
        self.cells = []
        self.value = None
        self.products = defaultdict(set)
        self.ids = defaultdict(set)

    def handle_starttag(self, tag, attrs):
        if tag == "tr":
            self.cells = []
        elif tag == "td":
            self.value = []

    def handle_data(self, data):
        if self.value is not None:
            self.value.append(data)

    def handle_endtag(self, tag):
        if tag == "td" and self.value is not None:
            self.cells.append("".join(self.value).strip().upper())
            self.value = None
        if tag == "tr" and len(self.cells) >= 3:
            tid = TITLE_ID.fullmatch(self.cells[0])
            code = re.fullmatch("WUP-[A-Z]-([A-Z0-9]{4})", self.cells[2])
            if tid and tid[1] == "00050000" and code:
                self.products[code[1]].add(tid[1] + tid[2])
                self.ids[tid[1] + tid[2]].add(code[1])

    def read(self, path):
        self.feed(local(path).read_text(encoding="utf-8-sig"))
        self.close()
        require(self.products, "No usable WiiUBrew product IDs in title map")
        return self


def inventory(csv_path=None, install_dir=None):
    if csv_path:
        with local(csv_path).open(encoding="utf-8-sig", newline="") as f:
            rows = csv.DictReader(f)
            require({"Title ID", "Installer folder"} <= set(rows.fieldnames or []), "Missing installer CSV headers")
            for item in rows:
                require(None not in item and None not in item.values(), "Malformed CSV")
                yield item
    if install_dir:
        # Read only the fixed game identity field of a local package copy.
        for path in sorted(local(install_dir, directory=True).iterdir()):
            if path.name.startswith("."):
                continue
            require(not path.is_symlink(), "Linked package directory")
            if not path.is_dir():
                continue
            with local(path / "title.tmd").open("rb") as stream:
                stream.seek(0x18C)
                yield {"Title ID": stream.read(8).hex().upper(), "Installer folder": path.name}


def add_installers(records, mapping, items):
    products = defaultdict(list)
    for row in records:
        if row.key.startswith("U:"):
            products[row.code[:4]].append(row)
    by_id = {}
    for product, tids in mapping.products.items():
        if len(tids) == 1 and len(products[product]) == 1:
            tid = next(iter(tids))
            if len(mapping.ids[tid]) == 1:
                row = products[product][0]
                row.tid = tid
                by_id[tid] = row
    seen, folders = set(), set()
    for item in items:
        folder = item["Installer folder"]
        require(folder and len(folder.encode()) <= 255 and not folder.startswith(".")
                and not folder.endswith((".", " ")) and not re.search(r'[/\\:"*?<>|\x00-\x1f\x7f]', folder),
                "Invalid installer folder")
        match = TITLE_ID.fullmatch(item["Title ID"].strip().upper())
        require(match and match[2] != "00000000", "Invalid package title ID")
        tid = match[1] + match[2]
        require(tid not in seen and folder.casefold() not in folders, "Duplicate installer ID or folder")
        seen.add(tid)
        folders.add(folder.casefold())
        product = item.get("Product", "").strip().upper()
        require(not product or re.fullmatch("[A-Z0-9]{4}", product), "Invalid package product code")
        component = COMPONENTS[match[1]]
        row = by_id.get(tid)
        if row:
            require(not product or row.code[:4] == product, "Package conflicts with title map")
        elif component == "Game" and product and product in mapping.products:
            require(tid in mapping.products[product], "Package conflicts with title map")
        elif component == "Game" and product and len(products[product]) == 1:
            row = products[product][0]
            require(not row.tid and tid not in mapping.ids, "Package conflicts with catalog")
            row.tid = tid
        title = clean(item.get("Title"))
        if row is None:
            kind = clean(item.get("Content")) if component == "Game" else component
            row = Record("T:" + tid, "", title or clean(folder), clean(item.get("Original platform")) or "Wii U",
                         clean(item.get("Region")), genre=clean(item.get("Genre")),
                         publisher=clean(item.get("Publisher")), kind=kind or component, tid=tid)
            if product:
                row.aliases.append(product)
            records.append(row)
        if title:
            row.aliases.append(title)
        row.folder = folder
        require(len(records) <= MAX_ENTRIES, "Too many installer rows")


def compile_index(wiiu, wii=None, title_map=None, installers=None, install_dir=None):
    require(not (installers and install_dir), "Choose one installer source")
    records = read_catalog(wiiu, "U")
    if wii:
        records += read_catalog(wii, "W")
    require(len(records) <= MAX_ENTRIES, "Too many entries")
    regional_aliases(records)
    mapping = TitleMap()
    if title_map:
        mapping.read(title_map)
    add_installers(records, mapping, inventory(installers, install_dir))
    require(len(set(r.key for r in records)) == len(records), "Duplicate catalog key")
    rows = sorted(records, key=lambda r: (normalize(r.title), r.key))
    body = bytearray()
    for row in rows:
        body.extend(row.row())
        require(len(body) <= MAX_BYTES, "Index too large")
    count = sum(bool(r.folder) for r in rows)
    header = f"LUI1\t{len(rows)}\t{count}\t{zlib.crc32(body):08X}\n".encode()
    require(len(header) + len(body) <= MAX_BYTES, "Index too large")
    return header + body


def write_index(output, data):
    # Publish only complete files, never overwrite an existing personal index.
    target = local(output.parent, directory=True) / output.name
    with tempfile.NamedTemporaryFile(dir=target.parent) as stream:
        stream.write(data)
        stream.flush()
        os.fsync(stream.fileno())
        os.link(stream.name, target)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--wiiu", type=Path, required=True, help="Local GameTDB wiiutdb.zip")
    parser.add_argument("--wii", type=Path, help="Optional Wii / GameCube GameTDB wiitdb.zip")
    parser.add_argument("--title-map", type=Path, help="Optional local WiiUBrew title database HTML")
    source = parser.add_mutually_exclusive_group()
    source.add_argument("--installers", type=Path, help="Saved installer CSV")
    source.add_argument("--install-dir", type=Path, help="Computer-local copy of install/ with title.tmd metadata")
    parser.add_argument("--output", type=Path, required=True, help="New local library-v1.tsv file")
    args = parser.parse_args()
    try:
        data = compile_index(args.wiiu, args.wii, args.title_map, args.installers, args.install_dir)
        write_index(args.output, data)
        _, rows, count, crc = data.split(b"\n", 1)[0].decode().split("\t")
        print(f"Built {rows} entries with {count} installer folders, {len(data)} bytes, CRC32 {crc}")
    except (OSError, ValueError, csv.Error, ET.ParseError, zipfile.BadZipFile, zlib.error) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
