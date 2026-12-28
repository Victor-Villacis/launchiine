"""Fixture generator and evidence checks, independent of the emulator."""
import io
from contextlib import redirect_stdout
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import struct
import unittest

import cemu


class EmulatorTest(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name) / "trial"
        self.args = SimpleNamespace(root=self.root, rpx=self.root.parent / "men.rpx",
                                    count=3, theme="midnight", audio="off")
        self.args.rpx.write_bytes(b"placeholder")
        with redirect_stdout(io.StringIO()):
            cemu.prepare(self.args)
        self.profile = self.root / "portable"
        self.prefs = self.profile / "sdcard/wiiu/launchiine"
        self.log = self.profile / "log.txt"
        self.log.write_text(
            "Loaded module 'men'\nCPU-Mode: 1 (gameprofile)\nStarting launchiine\n"
            "Audio disabled at startup\nTheme: midnight\nLast title: 00050000FA000003\n" +
            "".join("MCP_TitleList: 4 titles total, 3 for the menu, 0 homebrew\n"
                    f"Scan {n} at 1 ms: 0 ms, USB 0 listed/0 seen, {new} new menu entries, failed=0\n"
                    for n, new in enumerate((3, 0, 0), 1)))
        icons = bytearray(b"LIC1")
        names = []
        for i in range(1, 4):
            tid = 0x00050000FA000000 + i
            entry = self.profile / f"mlc01/usr/title/00050000/fa00000{i}"
            data = (entry / "meta/iconTex.tga").read_bytes()
            self.assertEqual(len(data), 18 + 128 * 128 * 4)
            self.assertEqual(struct.unpack_from("<HHBB", data, 12), (128, 128, 32, 40))
            icons += struct.pack(">QI", tid, len(data)) + data
            names.append(f"{tid:016X}\tFixture 00{i}\tFixture 00{i}\tWUP-P-Z00{i}\n")
        (self.prefs / "icons.bin").write_bytes(icons)
        (self.prefs / "names.txt").write_text("".join(names))

    def test_isolation_and_complete_evidence(self):
        with self.assertRaises(FileExistsError):
            cemu.prepare(self.args)
        self.assertFalse(list((self.profile / "mlc01").rglob("*.rpx")))
        self.assertEqual((self.root / "launch/code/men.rpx").read_bytes(), b"placeholder")
        with redirect_stdout(io.StringIO()):
            cemu.verify(self.args)

    def test_audio_profiles_always_mute_host_output(self):
        for mode, music, effects in (("off", 0, 0), ("music", 1, 0), ("effects", 0, 1), ("both", 1, 1)):
            with self.subTest(mode=mode), redirect_stdout(io.StringIO()):
                self.args.root = self.root.parent / mode
                self.args.audio = mode
                cemu.prepare(self.args)
                profile = self.args.root / "portable"
                ini = (profile / f"gameProfiles/{cemu.MENU:016x}.ini").read_text()
                self.assertIn("disableAudio = " + ("true" if mode == "off" else "false"), ini)
                settings = (profile / "settings.xml").read_text()
                self.assertIn("<TVVolume>0</TVVolume><PadVolume>0</PadVolume>", settings)
                prefs = (profile / "sdcard/wiiu/launchiine/quick-settings.txt").read_text()
                self.assertIn(f"music={music}\neffects={effects}\n", prefs)

    def test_audio_evidence_must_match_requested_mode(self):
        original = self.log.read_text()
        off, active = "Audio disabled at startup", "Audio callback active"
        music = "\nMusic: built-in bgMusic.ogg (198557 bytes)"
        effects = "\nSounds: 0 of 8 from the SD card"
        for mode, markers in (("off", off), ("music", active + music), ("effects", active + effects),
                              ("both", active + music + effects)):
            self.log.write_text(original.replace(off, markers))
            for requested in cemu.AUDIO_MODES:
                with self.subTest(mode=mode, requested=requested), redirect_stdout(io.StringIO()):
                    self.args.audio = requested
                    if mode == requested:
                        cemu.verify(self.args)
                    else:
                        with self.assertRaises(ValueError):
                            cemu.verify(self.args)
        self.args.audio = "both"
        for bad in (music + effects, active + music + effects + "\n" + off,
                    active + music + effects + "\nError: signal 10:"):
            self.log.write_text(original.replace(off, bad))
            with self.assertRaises(ValueError):
                cemu.verify(self.args)

    def test_no_false_pass_for_crash_duplicate_or_short_scan(self):
        original = self.log.read_text()
        for bad in (original + "Error: signal 10:", original.replace("0 new", "3 new"),
                    original.replace("3 for the menu", "2 for the menu", 1),
                    original.replace("failed=0", "failed=1"), original.split("Scan 3")[0]):
            self.log.write_text(bad)
            with self.assertRaises(ValueError):
                cemu.verify(self.args)

    def test_bad_names_and_icons(self):
        for name in ("names.txt", "icons.bin"):
            file = self.prefs / name
            original = file.read_bytes()
            for bad in (original[:-7], original + b"unexpected", original.replace(b"Fixture", b"Example")
                        if name == "names.txt" else original[:81] + b"\x01" + original[82:]):
                file.write_bytes(bad)
                with self.assertRaises(ValueError):
                    cemu.verify(self.args)
            file.write_bytes(original)


if __name__ == "__main__":
    unittest.main()
