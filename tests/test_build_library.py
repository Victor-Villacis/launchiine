"""Offline, generated fixtures only. No local inventory or network required."""
import csv
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
import zipfile
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import build_library as lib


def game(code="AXYE", name="Café World", region="NTSC-U", kind="eShop",
         publisher="Publisher", genre="Family, Puzzle", year=2014):
    return (f'<game><id>{code}</id><type>{kind}</type><region>{region}</region>'
            f'<locale lang="EN"><title>{name}</title></locale>'
            f'<locale lang="JA"><title>パズル</title></locale>'
            f'<genre>{genre}</genre><date year="{year}"/><input players="4"/>'
            f'<publisher>{publisher}</publisher></game>')


def write_zip(path, *games, count=None):
    source = "WiiUTDB" if path.stem == "wiiutdb" else "WiiTDB"
    size = count if count is not None else len(games)
    data = f'<datafile><{source} games="{size}"/>{"".join(games)}</datafile>'
    with zipfile.ZipFile(path, "w", compression=zipfile.ZIP_DEFLATED) as archive:
        archive.writestr(path.stem + ".xml", data)


def read_rows(data):
    header, body = data.split(b"\n", 1)
    version, size, count, crc = header.decode("ascii").split("\t")
    assert version == "LUI1" and crc == f"{zlib.crc32(body):08X}"
    rows = [row.split("\t") for row in body.decode().splitlines()]
    assert all(len(row) == 14 for row in rows)
    assert len(rows) == int(size)
    assert sum(bool(r[12]) for r in rows) == int(count)
    return {row[0]: row for row in rows}


class LibraryCompiler(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()
        self.u = self.root / "wiiutdb.zip"
        self.w = self.root / "wiitdb.zip"
        self.map = self.root / "titles.html"
        self.csv = self.root / "installers.csv"
        write_zip(self.u, game())
        self.map.write_text('<tr><td>00050000-12345678</td><td>Name</td><td>WUP-N-AXYE</td></tr>')
        self.base = ["00050000-12345678", "Folder [0005000012345678]", "AXYE", "Cafe World", "Game"]

    def inventory(self, *rows):
        with self.csv.open("w", encoding="utf-8-sig", newline="") as f:
            writer = csv.writer(f)
            writer.writerow(["Title ID", "Installer folder", "Product", "Title", "Content"])
            writer.writerows(rows)
        return self.csv

    def test_full_and_repeat(self):
        write_zip(self.u, game(), game("AXYP", "Europe", "PAL", genre="Puzzle, Family"),
                  game("AXYJ", "Unrelated", "NTSC-J", publisher="Someone else"))
        write_zip(self.w, game("AXYE", "Different system", kind="WiiWare"),
                  game("GXYE5d", "Cube", kind="GameCube"))
        update = ["0005000E-12345678", "Patch", "AXYE", "Title update", "Game"]
        settings = (self.u, self.w, self.map, self.inventory(self.base, update))
        data = lib.compile_index(*settings)
        self.assertEqual(data, lib.compile_index(*settings))
        rows = read_rows(data)
        self.assertEqual(len(rows), 6)
        title = rows["U:AXYE"]
        self.assertEqual(title[1], "0005000012345678")
        self.assertEqual(title[6:10], ["2014", "4", "Family, Puzzle", "Publisher"])
        self.assertEqual(title[12], self.base[1])
        self.assertEqual(title[13], "cafe world|パズル|europe")
        self.assertEqual(rows["W:GXYE5d"][4], "GameCube")
        self.assertEqual(rows["W:AXYE"][1], "")
        self.assertEqual(rows["T:0005000E12345678"][11:13], ["Update", "Patch"])
        self.assertNotIn("Unrelated", title[10])

    def test_product_without_map_and_unknown_package(self):
        unknown = ["00050000-00000005", "Exact!'s folder", "", "Other", "Game"]
        rows = read_rows(lib.compile_index(self.u, installers=self.inventory(self.base, unknown)))
        self.assertEqual(rows["U:AXYE"][12], self.base[1])
        self.assertEqual(rows["T:0005000000000005"][12], unknown[1])

    def test_no_edition_guess(self):
        write_zip(self.u, game(), game("AXYE01", kind="WiiU"))
        rows = read_rows(lib.compile_index(self.u, title_map=self.map, installers=self.inventory(self.base)))
        self.assertFalse(rows["U:AXYE"][1])
        self.assertFalse(rows["U:AXYE01"][1])
        self.assertEqual(rows["T:0005000012345678"][12], self.base[1])

    def test_ambiguous_map_never_picks_a_winner(self):
        html = self.map.read_text()
        self.map.write_text(html + html.replace("12345678", "45678901"))
        self.assertFalse(read_rows(lib.compile_index(self.u, title_map=self.map))["U:AXYE"][1])
        self.map.write_text(html + html.replace("AXYE", "AXYP"))
        self.assertFalse(read_rows(lib.compile_index(self.u, title_map=self.map))["U:AXYE"][1])

    def test_invalid_or_conflicting_csv(self):
        for index, text in [(0, "not an ID"), (0, "00050000-00000000"), (0, "00050000-11112222"),
                            (1, "../subdir"), (1, "."), (1, ".."), (1, "bad\nline"), (1, "bad\tfield"),
                            (1, "bad:device"), (1, ".hidden"), (1, "trailing."), (1, "trailing "),
                            (1, "bad|name"), (1, "é" * 128), (2, "AXYP")]:
            row = self.base[:]
            row[index] = text
            with self.subTest(text=text), self.assertRaises(ValueError):
                lib.compile_index(self.u, title_map=self.map, installers=self.inventory(row))
        with self.assertRaises(ValueError):
            lib.compile_index(self.u, installers=self.inventory(self.base, self.base))
        with self.assertRaises(ValueError):
            lib.compile_index(self.u, installers=self.csv, install_dir=self.root)

    def test_local_directory_metadata_only(self):
        install = self.root / "install"
        folder = install / "Example"
        folder.mkdir(parents=True)
        meta = folder / "title.tmd"
        meta.write_bytes(bytes(0x18C) + bytes.fromhex("0005000012345678"))
        rows = read_rows(lib.compile_index(self.u, title_map=self.map, install_dir=install))
        self.assertEqual(rows["U:AXYE"][12], folder.name)
        meta.write_bytes(b"too short")
        with self.assertRaises(ValueError):
            lib.compile_index(self.u, install_dir=install)
        meta.unlink()
        meta.symlink_to(self.u)
        with self.assertRaises(ValueError):
            lib.compile_index(self.u, install_dir=install)

    def test_incomplete_or_invalid_archives(self):
        for games in [(game(), game()), (game("BAD!"),), (game("ABCD", "y" * 8192),), ()]:
            write_zip(self.u, *games)
            with self.assertRaises(ValueError):
                lib.compile_index(self.u)
        write_zip(self.u, game(), count=99)
        with self.assertRaises(ValueError):
            lib.compile_index(self.u)
        with zipfile.ZipFile(self.u, "w") as z:
            z.writestr("wiiutdb.xml", '<!DOCTYPE datafile><datafile/>')
        with self.assertRaises(ValueError):
            lib.compile_index(self.u)
        with zipfile.ZipFile(self.u, "w") as z:
            z.writestr("../wiiutdb.xml", "<datafile/>")
        with self.assertRaises(ValueError):
            lib.compile_index(self.u)

    def test_bounds_and_safe_output(self):
        with patch.object(lib, "MAX_BYTES", 64), self.assertRaises(ValueError):
            lib.compile_index(self.u)
        with patch.object(lib, "MAX_ENTRIES", 0), self.assertRaises(ValueError):
            lib.compile_index(self.u)
        target = self.root / "library-v1.tsv"
        lib.write_index(target, b"original")
        with self.assertRaises(FileExistsError):
            lib.write_index(target, b"replacement")
        self.assertEqual(target.read_bytes(), b"original")
        link = self.root / "alias"
        link.symlink_to(self.root, target_is_directory=True)
        with self.assertRaises(ValueError):
            lib.write_index(link / "index", b"ignored")
        with patch.object(Path, "is_symlink", side_effect=AssertionError("Should not inspect storage")):
            for path in ("/Volumes/example", "/media/example"):
                with self.assertRaises(ValueError):
                    lib.local(Path(path) / "index")


if __name__ == "__main__":
    unittest.main()
