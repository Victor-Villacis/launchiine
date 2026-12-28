"""Offline rollback tests with synthetic binaries and isolated output."""
import hashlib
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
from zipfile import BadZipFile

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import prepare_rollback as rollback
from test_prepare_update import MENU, PLUGIN, RPX, WPS, archive


def digest(data):
    return hashlib.sha256(data).hexdigest()


class PrepareRollback(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name).resolve()
        self.version = "v1.2.3"
        self.source = self.root / f"launchiine-{self.version}.zip"
        self.target = self.root / f"rollback-{self.version}"
        self.data = archive([(MENU, RPX), (PLUGIN, WPS)])
        self.source.write_bytes(self.data)
        offline = patch.object(rollback.update, "download", side_effect=AssertionError("Unexpected network"))
        offline.start()
        self.addCleanup(offline.stop)

    def test_release_and_local_builds_are_separate(self):
        for version in (self.version, "45ce376", "b" * 40):
            with self.subTest(version=version):
                path = self.root / f"launchiine-{version}.zip"
                path.write_bytes(self.data)
                dest = rollback.prepare(version, path, digest(self.data).upper())
                self.assertEqual(dest, self.root / f"rollback-{version}")
                self.assertEqual({p.name for p in dest.iterdir()}, {"men.rpx", "launchiine_helper.wps", "receipt.txt"})
                receipt = (dest / "receipt.txt").read_text()
                for text in (path.name, digest(self.data), digest(RPX), digest(WPS), "restore-men.txt"):
                    self.assertIn(text, receipt)
                self.assertTrue(receipt.endswith("Verified pair complete.\n"))
                self.assertEqual((dest / "men.rpx").read_bytes(), RPX)
                self.assertEqual((dest / "launchiine_helper.wps").read_bytes(), WPS)
                self.assertEqual(path.read_bytes(), self.data)

    def test_version_and_digest_are_required_before_unpacking(self):
        correct = digest(self.data)
        with patch.object(rollback.update, "read_pair") as read:
            for version, expected in (("v2.0.0", correct), ("123abc", correct), ("../bad", correct),
                                      (self.version, ""), (self.version, "0" * 64), (self.version, "z" * 64)):
                with self.assertRaises(ValueError):
                    rollback.prepare(version, self.source, expected)
            read.assert_not_called()
        self.assertFalse(self.target.exists())

    def test_damaged_zip_or_invalid_pair(self):
        for data in (self.data[:-11], archive([(MENU, RPX), (PLUGIN, RPX)]),
                     archive([(MENU, RPX), (PLUGIN, WPS), ("../bad", b"bad")])):
            self.source.write_bytes(data)
            with self.assertRaises((BadZipFile, ValueError)):
                rollback.prepare(self.version, self.source, digest(data))
            self.assertFalse(self.target.exists())
            self.assertFalse((self.root / "bad").exists())

    def test_never_overwrite_existing_or_interrupted_output(self):
        self.target.mkdir()
        old = self.target / "men.rpx"
        old.write_bytes(b"interrupted")
        with self.assertRaises(FileExistsError):
            rollback.prepare(self.version, self.source, digest(self.data))
        self.assertEqual(list(self.target.iterdir()), [old])
        self.assertEqual(old.read_bytes(), b"interrupted")

    def test_reject_indirect_mounts_and_links(self):
        with patch.object(Path, "lstat", side_effect=AssertionError("Unexpected inspection")):
            with self.assertRaises(ValueError):
                rollback.prepare(self.version, Path("/media/card") / self.source.name, digest(self.data))
        indirect = self.root / "alias"
        indirect.symlink_to(self.root, target_is_directory=True)
        with self.assertRaises(ValueError):
            rollback.prepare(self.version, indirect / self.source.name, digest(self.data))
        self.target.symlink_to(self.root / "absent", target_is_directory=True)
        with self.assertRaises(FileExistsError):
            rollback.prepare(self.version, self.source, digest(self.data))
        self.assertTrue(self.target.is_symlink())

    def test_interrupted_write_and_readback_failure_leave_no_receipt(self):
        original = Path.open
        for name, mode, error in (("launchiine_helper.wps", "xb", OSError),
                                  ("men.rpx", "rb", OSError), ("receipt.txt", "xb", KeyboardInterrupt)):
            def fail(path, method, *args, **kwargs):
                if path.name == name and method == mode:
                    raise error("Simulated interruption")
                return original(path, method, *args, **kwargs)

            with patch.object(Path, "open", fail), self.assertRaises(error):
                rollback.prepare(self.version, self.source, digest(self.data))
            self.assertFalse(self.target.exists())
            self.assertEqual(self.source.read_bytes(), self.data)


if __name__ == "__main__":
    unittest.main()
