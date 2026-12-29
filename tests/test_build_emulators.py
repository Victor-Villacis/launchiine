"""Generated metadata, placeholder files and RGB tiles only. No external media."""
from contextlib import nullcontext
import csv
import json
from pathlib import Path
import shutil
import struct
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import build_emulators as emu


def rows(root):
    raw = (root / "wiiu/launchiine/emulator-v1.tsv").read_bytes()
    header, body = raw.split(b"\n", 1)
    version, count, crc = header.decode("ascii").split("\t")
    assert version == "LUE1" and crc == f"{zlib.crc32(body):08X}"
    assert body.endswith(b"\n") and b"\r" not in body
    records = [line.split("\t") for line in body.decode().splitlines()]
    assert len(records) == int(count) and all(len(row) == 11 for row in records)
    return records


def png(width, height, pixels):
    def chunk(kind, payload):
        return (struct.pack(">I", len(payload)) + kind + payload
                + struct.pack(">I", zlib.crc32(kind + payload)))
    image = b"".join(b"\0" + pixels for _ in range(height))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(image)) + chunk(b"IEND", b""))


RGB = bytes.fromhex("ff0000 00ff00 0000ff")
LCV = b"LCV1" + bytes.fromhex("0003 0001 F800 07E0 001F")


class Emulators(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.source = self.root / "nes"
        self.source.mkdir()
        self.slot = self.source / "Platformer.NES"
        self.slot.write_bytes(b"abc")
        self.options = [f"nes={self.source}"]
        self.output = self.root / "stage"
        self.csv = self.root / "source.csv"
        self.art = self.root / "art.lcv"
        self.art.write_bytes(LCV)

    def metadata(self, *records):
        with self.csv.open("w", encoding="utf-8-sig", newline="") as stream:
            writer = csv.writer(stream)
            writer.writerows(records)
        return self.csv

    def test_genesis_wuhb_names(self):
        for name in ("GenPlusGX", "Genesis Plus GX ULTIMATE"):
            emu.check_emulator("genesis", name)
            with self.assertRaises(ValueError):
                emu.check_emulator("nes", name)

    def test_all_extensions_no_rom_reads_and_repeatable_output(self):
        options = []
        self.slot.unlink()
        total = 0
        for platform, extensions in emu.EXTENSIONS.items():
            folder = self.root / platform
            (folder / "Folder").mkdir(parents=True)
            for suffix in extensions:
                (folder / "Folder" / ("Launch me." + suffix.upper())).write_bytes(b"data")
                total += 1
            (folder / "tracks.bin").write_bytes(b"companion")
            (folder / ".hidden").mkdir()
            (folder / ".hidden" / "test.nes").write_bytes(b"x")
            (folder / "._sidecar.nes").write_bytes(b"x")
            options.append(f"{platform}={folder}")
        with patch.object(Path, "open", side_effect=AssertionError("Opened source content")):
            counts, artwork, playlists, remaps = emu.build(self.output, options)
        self.assertEqual(set(counts), set(emu.EXTENSIONS))
        self.assertEqual((sum(counts.values()), artwork, playlists, remaps), (total, 0, 0, 0))
        first = rows(self.output)
        self.assertEqual(len(first), total)
        self.assertEqual(len({r[0] for r in first}), total)
        for row in first:
            self.assertRegex(row[0], r"^[0-9A-F]{16}$")
            self.assertTrue(row[2].startswith("Folder/Launch me."))
            self.assertEqual(row[3:], ["Launch me", "", "", "", "", "", "", "4"])
        second = self.root / "again"
        emu.build(second, list(reversed(options)))
        self.assertEqual(first, rows(second))
        self.assertEqual([p.name for p in second.rglob("*") if p.is_file()], ["emulator-v1.tsv"])

    def test_metadata_preference_art_and_playlists(self):
        (self.source / "日本").mkdir()
        (self.source / "日本" / "星.fds").write_bytes(b"x")
        n64 = self.root / "n64"
        n64.mkdir()
        (n64 / "Flight.v64").write_bytes(b"flight")
        options = self.options + [f"n64={n64}"]
        original = self.root / "original"
        emu.build(original, options)
        csv_path = self.metadata(
            ("platform", "path", "title", "publisher", "genre", "year", "players", "collection", "emulator", "art"),
            ("nes", "platformer.nes", "Café, Dash", "Studio", "Puzzle", "1992", "2", "Party", "FCE Ultra GX", "art.lcv"))
        result = emu.build(self.output, options, csv_path, [f"nes={self.art}"], ["nes=RetroArch"], True)
        self.assertEqual(result, ({"nes": 2, "n64": 1}, 2, 1, 0))
        records = rows(self.output)
        self.assertEqual({r[0] for r in records}, {r[0] for r in rows(original)})
        first = next(r for r in records if r[1] == "nes" and r[2] == "Platformer.NES")
        self.assertEqual(first[3:], ["Café, Dash", "Studio", "Puzzle", "1992", "2", "Party", "FCE Ultra GX", "3"])
        self.assertEqual(next(r[9] for r in records if r[3] == "星"), "RetroArch")
        folder = self.output / "wiiu/launchiine/emulator-art"
        self.assertEqual((folder / "nes.lcv").read_bytes(), LCV)
        self.assertEqual((folder / (first[0] + ".lcv")).read_bytes(), LCV)
        playlist = self.output / "retroarch/cores/playlists/Launchiine - nes.lpl"
        data = json.loads(playlist.read_text(encoding="utf-8"))
        self.assertEqual(data["version"], "1.0")
        self.assertEqual(len(data["items"]), 2)
        self.assertEqual(data["items"][0], {"path": "sd:/roms/nes/Platformer.NES", "label": "Café, Dash",
            "crc32": "DETECT", "core_name": "DETECT", "core_path": "DETECT", "db_name": playlist.name})
        self.assertTrue(data["items"][1]["path"].startswith("sd:/roms/nes/"))
        for path in self.output.rglob("*"):
            if path.is_file():
                self.assertNotIn(str(self.root).encode(), path.read_bytes())

    def test_retroarch_path_includes_prefix_and_utf8_terminator(self):
        self.slot.unlink()
        folder = self.source / ("a" * 240) / ("b" * 249)
        folder.mkdir(parents=True)
        game = folder / "星.nes"
        game.write_bytes(b"fixture")
        header = ("platform", "path", "core", "remap")
        relative = game.relative_to(self.source).as_posix()
        path = "sd:/roms/nes/" + relative
        self.assertEqual(len(path.encode()), 511)
        csv_path = self.metadata(header, ("nes", relative, "FCEUmm", "swap-ab"))
        counts = emu.build(self.output, self.options, csv_path, export_playlists=True)
        self.assertEqual(counts, ({"nes": 1}, 0, 1, 1))
        playlist = self.output / "retroarch/cores/playlists/Launchiine - nes.lpl"
        self.assertEqual(json.loads(playlist.read_text())["items"][0]["path"], path)

        game = game.rename(folder / "星x.nes")
        relative = game.relative_to(self.source).as_posix()
        self.assertEqual(len(("sd:/roms/nes/" + relative).encode()), 512)
        csv_path = self.metadata(header, ("nes", relative, "FCEUmm", "swap-ab"))
        target = self.root / "long"
        for opts in ({"export_playlists": True}, {"metadata": csv_path}):
            with self.subTest(options=opts), self.assertRaisesRegex(ValueError, "511 UTF-8 bytes"):
                emu.build(target, self.options, **opts)
            self.assertFalse(target.exists())
        emu.build(target, self.options)
        self.assertEqual(rows(target)[0][2], relative)

    def test_remaps_explicit_presets_and_basename(self):
        (self.source / "Folder").mkdir()
        (self.source / "Folder" / "Part.2.nes").write_bytes(b"x")
        (self.source / "Jump.fds").write_bytes(b"x")
        (self.source / "Unmapped.nes").write_bytes(b"x")
        data = self.metadata(
            ("platform", "path", "title", "core", "remap"),
            ("nes", "Platformer.NES", "Display label", "FCEUmm", "swap-ab"),
            ("nes", "Folder/Part.2.nes", "", "FCEUmm", "swap-ab-xy"),
            ("nes", "Jump.fds", "", "Nestopia", "swap-lr"))
        result = emu.build(self.output, self.options, data)
        self.assertEqual(result, ({"nes": 4}, 0, 0, 3))
        folder = self.output / "retroarch/config/remaps"
        actual = {p.relative_to(folder).as_posix(): p.read_bytes() for p in folder.rglob("*.rmp")}
        ab = b'input_player1_btn_a = "0"\ninput_player1_btn_b = "8"\n'
        self.assertEqual(actual, {
            "FCEUmm/Platformer.rmp": ab,
            "FCEUmm/Part.2.rmp": ab + b'input_player1_btn_x = "1"\ninput_player1_btn_y = "9"\n',
            "Nestopia/Jump.rmp": b'input_player1_btn_l = "11"\ninput_player1_btn_r = "10"\n',
        })
        self.assertEqual(len(rows(self.output)), 4)

    def test_prevent_remap_collisions(self):
        header = ("platform", "path", "core", "remap")
        item = ("nes", self.slot.name, "FCEUmm", "swap-ab")
        for core, preset in [("", "swap-ab"), ("FCEUmm", ""), ("FCEUmm", "invalid"),
                             ("../bad", "swap-ab"), ("a/b", "swap-ab"), ("x:", "swap-ab"),
                             ("a.", "swap-ab"), ("platformer", "swap-ab"), ("a" * 97, "swap-lr")]:
            with self.subTest(core=core, preset=preset), self.assertRaises(ValueError):
                data = self.metadata(header, ("nes", self.slot.name, core, preset))
                emu.build(self.output, self.options, data)
        for name in ["PLATFORMER", "other"]:
            folder = self.source / name
            folder.mkdir()
            game = folder / ("child.nes" if name == "PLATFORMER" else "PLATFORMER.fds")
            game.write_bytes(b"x")
            with self.assertRaises(ValueError):
                emu.build(self.output, self.options, self.metadata(header, item))
            game.unlink()
            folder.rmdir()
        for name in ["nes.nes", "title#member.nes", "bad..fds"]:
            game = self.source / name
            game.write_bytes(b"x")
            with self.assertRaises(ValueError):
                emu.build(self.output, self.options, self.metadata(header, ("nes", name, "FCEUmm", "swap-ab")))
            game.unlink()
        (self.source / "game.nes").write_bytes(b"x")
        data = self.metadata(header, item, ("nes", "game.nes", "fceumm", "swap-lr"))
        with self.assertRaises(ValueError):
            emu.build(self.output, self.options, data)
        arcade = self.root / "arcade"
        arcade.mkdir()
        (arcade / "game.zip").write_bytes(b"x")
        with self.assertRaises(ValueError):
            data = self.metadata(header, ("arcade", "game.zip", "FBNeo", "swap-ab"))
            emu.build(self.output, [f"arcade={arcade}"], data)
        self.assertFalse(self.output.exists())

    def test_reject_bad_overrides(self):
        for name, value in [
            ("title", "line\ntwo"), ("title", "tab\tinside"), ("title", "X\ufffd"), ("title", "X\x88"), ("title", "padding "),
            ("title", "漢" * 86), ("publisher", "x" * 129), ("genre", "x" * 129),
            ("year", "0999"), ("year", "９９９９"), ("year", "20000"),
            ("players", "0"), ("players", "100"), ("players", "-1"), ("collection", "x" * 97),
            ("emulator", "NooDS"), ("emulator", "path/app.rpx"), ("emulator", "retroarch"),
            ("art", "../hero.lcv"), ("art", "/file"), ("typo", "value"),
        ]:
            with self.subTest(name=name, value=value), self.assertRaises(ValueError):
                emu.build(self.output, self.options, self.metadata(("platform", "path", name),
                                                                 ("nes", self.slot.name, value)))
        header, item = ("platform", "path"), ("nes", self.slot.name)
        for records in [
            [header, item, ("nes", self.slot.name.upper())], [header, ("gba", "other.gba")],
            [header, ("nes", "missing.nes")], [header, ("nes",)], [header, ("nes", self.slot.name, "extra")],
            [("platform", "path", "path")], [("path",)], [header, ("unknown", "missing.x")],
        ]:
            with self.subTest(records=records), self.assertRaises(ValueError):
                emu.build(self.output, self.options, self.metadata(*records))
        self.assertFalse(self.output.exists())

    def test_case_aliases_are_checked_before_scanning(self):
        alias = self.root / "NES"
        (self.source / "nested").mkdir()
        # Use the Mac volume directly when possible. Simulate the equivalent
        # stat results on case-sensitive CI hosts.
        original = Path.stat

        def insensitive_stat(path, *args, **kwargs):
            if path == alias or alias in path.parents:
                path = self.source / path.relative_to(alias)
            return original(path, *args, **kwargs)

        context = nullcontext() if alias.exists() else patch.object(Path, "stat", insensitive_stat)
        with context, patch.object(emu, "scan", side_effect=AssertionError("Scanned overlapping sources")):
            self.assertTrue(alias.samefile(self.source))
            with self.assertRaisesRegex(ValueError, "Repeated source"):
                emu.build(self.output, self.options + [f"gb={alias}"])
            with self.assertRaisesRegex(ValueError, "Overlapping source"):
                emu.build(self.output, self.options + [f"gb={alias / 'nested'}"])
            with self.assertRaisesRegex(ValueError, "separate source and output"):
                emu.build(alias / "nested/stage", self.options)
        self.assertFalse((self.source / "nested/stage").exists())

    def test_source_guards(self):
        empty = self.root / "empty"
        empty.mkdir()
        for specs in [[], ["bad=x"], ["nes="], ["nes"], self.options * 2,
                      [f"nes={empty}"], self.options + [f"gb={self.root}"], self.options + [f"snes={self.source}"]]:
            with self.subTest(specs=specs), self.assertRaises(ValueError):
                emu.build(self.output, specs)
        for opts in [{"preferences": ["n64=Our64"]}, {"platform_art": [f"n64={self.art}"]},
                     {"preferences": ["nes=Genesis Plus GX"]}]:
            with self.assertRaises(ValueError):
                emu.build(self.output, self.options, **opts)
        with self.assertRaises(ValueError):
            emu.build(self.source / "output", self.options)
        link = self.source / "link"
        link.symlink_to(empty, target_is_directory=True)
        with self.assertRaises(ValueError):
            emu.build(self.output, self.options)
        link.unlink()
        link.symlink_to(self.slot)
        with self.assertRaises(ValueError):
            emu.build(self.output, self.options)
        link.unlink()
        self.slot.write_bytes(b"")
        with self.assertRaises(ValueError):
            emu.build(self.output, self.options)
        self.assertFalse(self.output.exists())

    def test_paths_and_key_collisions(self):
        for value in ["/x.nes", "../x.nes", "x//x.nes", "a/.hidden/x", "a/ .", "x./y",
                      "a */x", "x\\y", "a:x", "a\nx", "A\u2028.nes", "A\u2029.nes", "x" * 256, "漢/" * 130 + "a.nes"]:
            with self.subTest(value=value), self.assertRaises(ValueError):
                emu.check_relative(value)
        self.assertEqual(emu.identity("nes", "Café.nes"), emu.identity("nes", "CAFE\u0301.NES"))
        other = self.source / "extra.fds"
        other.write_bytes(b"extra")
        with patch.object(emu, "identity", return_value="nes/same"), self.assertRaises(ValueError):
            emu.build(self.output, self.options)
        other.rename(self.source / "archive#name.fds")
        with self.assertRaises(ValueError):
            emu.build(self.output, self.options, export_playlists=True)
        self.assertFalse(self.output.exists())

    def test_exclusive_publication_and_failure_cleanup(self):
        self.output.mkdir()
        with self.assertRaises(ValueError):
            emu.build(self.output, self.options)
        self.output.rmdir()
        self.output.symlink_to(self.root / "nonexistent")
        with self.assertRaises(ValueError):
            emu.build(self.output, self.options)
        self.output.unlink()
        original = set(self.root.iterdir())
        with patch.object(emu, "cover", side_effect=OSError("failed")), self.assertRaises(OSError):
            emu.build(self.output, self.options, platform_art=[f"nes={self.art}"])
        self.assertEqual(set(self.root.iterdir()), original)
        emu.build(self.output, self.options)
        data = rows(self.output)
        self.slot.write_bytes(b"changed bytes")
        with self.assertRaises(ValueError):
            emu.build(self.output, self.options)
        self.assertEqual(data, rows(self.output))

    def test_rgb565_and_cover_failures(self):
        self.assertEqual(emu.pack_lcv(3, 1, RGB), LCV)
        self.assertEqual(emu.pack_lcv(1, 1, b"\x12\x34\x56")[-2:], b"\x11\xaa")
        for data in [b"LCV1", LCV[:-1], LCV + b"x", b"LCV1\0\0\0\0", b"bad format"]:
            self.art.write_bytes(data)
            with self.assertRaises(ValueError):
                emu.cover(self.art)
        for w, h in [(481, 1), (1, 1025), (0, 0), (4, 1)]:
            with self.assertRaises(ValueError):
                emu.pack_lcv(w, h, RGB)
        self.art.write_bytes(png(3, 1, RGB))
        for exc in [FileNotFoundError(), subprocess.TimeoutExpired("magick", 30)]:
            with patch.object(subprocess, "run", side_effect=exc), self.assertRaises(ValueError):
                emu.cover(self.art)

    @unittest.skipUnless(shutil.which("magick"), "ImageMagick 7 is optional")
    def test_real_converter(self):
        self.art.write_bytes(png(3, 1, RGB))
        self.assertEqual(emu.cover(self.art), LCV)
        self.art.write_bytes(png(960, 4, RGB * 320))
        result = emu.cover(self.art)
        self.assertEqual(result[:8], b"LCV1" + struct.pack(">HH", 480, 2))
        self.assertEqual(len(result), 8 + 480 * 2 * 2)

    def test_bounds_and_large_catalog(self):
        row = emu.Entry("0000000000000001", "nes", "game.nes", "Game", 1, {})
        self.assertTrue(emu.encode([row] * 10000).startswith(b"LUE1\t10000\t"))
        large = emu.Entry(row.key, "nes", "a/" * 245 + "game.nes", "Game", 1, {})
        for items in [[], [row] * 10001, [large] * 10000]:
            with self.assertRaises(ValueError):
                emu.encode(items)


if __name__ == "__main__":
    unittest.main()
