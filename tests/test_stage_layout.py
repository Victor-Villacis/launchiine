"""Exercise the local layout stager with synthetic release trees only."""
import os
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import stage_layout as layout
from test_prepare_update import MENU, PLUGIN, RPX, WPS


GROUP = b"FFFF000100000001"
GAME = b"0005000012345678"
EXPORT = (b"folder\t" + GROUP + b"\tArcade\nmove\t" + GAME + b"\t" + GROUP +
          b"\ncolor\t" + GROUP + b"\t123abc\n")


class StageLayout(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()
        self.release = self.root / "release"
        self.dest = self.release / "wiiu/launchiine"
        self.source = self.root / "export.txt"
        self.source.write_bytes(EXPORT)
        for path, data in ((MENU, RPX), (PLUGIN, WPS)):
            binary = self.release / path
            binary.parent.mkdir(parents=True, exist_ok=True)
            binary.write_bytes(data)

    def test_seed_both_into_release_without_changing_pair(self):
        self.assertEqual(layout.stage(self.release, self.source, True), ("folders.txt", "quick-settings.txt"))
        self.assertEqual((self.dest / "folders.txt").read_bytes(), EXPORT)
        self.assertEqual((self.dest / "quick-settings.txt").read_bytes(),
                         b"quick-v4\nlayout=classic\nfirst=favorites\nfast=1\nhints=auto\n"
                         b"music=1\neffects=1\nmotion=1\nhistory=1\nend\n")
        self.assertEqual((self.release / MENU).read_bytes(), RPX)
        self.assertEqual((self.release / PLUGIN).read_bytes(), WPS)
        self.assertEqual(self.source.read_bytes(), EXPORT)
        with self.assertRaises(FileExistsError):
            layout.stage(self.release, self.source, True)

    def test_independent_options_preserve_personal_preferences_and_index(self):
        personal = self.dest / "profiles/test/quick-settings.txt"
        personal.parent.mkdir(parents=True)
        personal.write_bytes(b"personal")
        index = self.dest / "library-v1.tsv"
        index.write_bytes(b"index")
        self.assertEqual(layout.stage(self.release, fast=True), ("quick-settings.txt",))
        self.assertEqual(layout.stage(self.release, self.source), ("folders.txt",))
        self.assertEqual(personal.read_bytes(), b"personal")
        self.assertEqual(index.read_bytes(), b"index")

    def test_validate_organizer_export(self):
        self.assertEqual(layout.validate_layout(EXPORT.replace(b"Arcade", "Café".encode())), (1, 1))
        self.assertEqual(layout.validate_layout(EXPORT.lower().replace(b"\n", b"\r\n")), (1, 1))
        self.assertEqual(layout.validate_layout(EXPORT + b"move\t0005000212345678\t" + GROUP + b"\n"), (1, 2))

    def test_reject_corrupt_or_unsafe_records_before_any_staging(self):
        invalid = (b"", EXPORT[:-1], EXPORT + b"\n", EXPORT.replace(b"Arcade", b" \t"),
                   EXPORT.replace(b"Arcade", b"\xff"), EXPORT.replace(b"Arcade", b" \x00"),
                   EXPORT.replace(b"Arcade", b"A" * 33), EXPORT.replace(b"Arcade", b"  "),
                   EXPORT.replace(GROUP, b"FFFF000000000001"), EXPORT.replace(GROUP, b"FFFF000100000002", 1),
                   EXPORT.replace(b"move", b"unknown"), EXPORT.replace(b"123abc", b"12345g"),
                   EXPORT.replace(GAME, b"0005000E12345678"), EXPORT.replace(GAME, b"0005000C12345678"),
                   EXPORT + b"move\t" + GAME + b"\t" + GROUP + b"\n",
                   EXPORT + b"folder\t" + GROUP.lower() + b"\tOther\n",
                   EXPORT + b"folder\tFFFF000100000002\tEmpty\n",
                   EXPORT + b"color\tFFFF000100000002\t123456\n",
                   EXPORT + b"color\t" + GROUP + b"\tFFFFFF\n", b"x" * (layout.MAX_LAYOUT + 1))
        for number, data in enumerate(invalid):
            with self.subTest(case=number):
                self.source.write_bytes(data)
                with self.assertRaises(ValueError):
                    layout.stage(self.release, self.source, True)
                self.assertFalse(self.dest.exists())

    def test_refuse_legacy_current_and_recovery_state_as_one_preflight(self):
        self.dest.mkdir()
        for name in ("folders.txt", "FOLDERS.TXT", "outsideFolders.txt", "folders.prev", "grid-order.txt",
                     "grid-order.prev", "grid-order.tmp", "quick-settings.txt", "quick-settings.prev",
                     "quick-settings.tmp", "quick-settings.txt.bak"):
            with self.subTest(name=name):
                path = self.dest / name
                path.write_bytes(b"unmodified")
                with self.assertRaises(FileExistsError):
                    layout.stage(self.release, self.source, True)
                self.assertEqual(path.read_bytes(), b"unmodified")
                self.assertEqual(len(list(self.dest.iterdir())), 1)
                path.unlink()

    def test_refuse_wrong_release_or_no_options(self):
        with self.assertRaises(ValueError):
            layout.stage(self.release)
        plugin = self.release / PLUGIN
        for data in (RPX, b"short", b""):
            plugin.write_bytes(data)
            with self.assertRaises(ValueError):
                layout.stage(self.release, fast=True)
        plugin.unlink()
        with self.assertRaises(FileNotFoundError):
            layout.stage(self.release, fast=True)
        self.assertFalse(self.dest.exists())

    def test_reject_volume_paths_before_open(self):
        with patch.object(os, "open", side_effect=AssertionError("Unexpected file access")):
            for base in ("/Volumes", "/VOLUMES", "/System/Volumes", "/media", "/mnt", "//host",
                         "/dev", "/run/media", "/Users/example/.."):
                with self.subTest(base=base), self.assertRaises(ValueError):
                    layout.stage(Path(base) / "disk", fast=True)

    def test_refuse_links_at_all_boundaries(self):
        other = self.root / "other"
        other.mkdir()
        alias = self.root / "alias"
        alias.symlink_to(self.release, target_is_directory=True)
        with self.assertRaises(OSError):
            layout.stage(alias, fast=True)
        source = self.root / "linked-export"
        source.symlink_to(self.source)
        with self.assertRaises(OSError):
            layout.stage(self.release, source)
        self.dest.symlink_to(other, target_is_directory=True)
        with self.assertRaises(OSError):
            layout.stage(self.release, fast=True)
        self.assertFalse(list(other.iterdir()))
        self.dest.unlink()
        self.dest.mkdir()
        link = self.dest / "folders.txt"
        link.symlink_to(other / "absent")
        with self.assertRaises(FileExistsError):
            layout.stage(self.release, self.source, True)
        self.assertTrue(link.is_symlink())
        self.assertFalse(list(other.iterdir()))

    def test_failure_rolls_back_just_our_files(self):
        self.dest.mkdir()
        original = self.dest / "theme.txt"
        original.write_bytes(b"preserved")
        with patch.object(os, "fsync", side_effect=[None, OSError("Disk full")]):
            with self.assertRaisesRegex(OSError, "Disk full"):
                layout.stage(self.release, self.source, True)
        self.assertEqual(list(self.dest.iterdir()), [original])
        self.assertEqual(original.read_bytes(), b"preserved")


if __name__ == "__main__":
    unittest.main()
