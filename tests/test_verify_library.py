"""Synthetic logs test the Cemu verifier without opening any profile."""
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest

from verify_library import SCREENS, verify


EVENTS = (
    "Universal test begin",
    "Universal test loaded records=13069 installers=139 live=30",
    "Universal results scope=0 hits=30 us=91",
    "Universal results scope=1 hits=139 us=125",
    "Universal results scope=2 hits=13069 us=8120",
    "Universal results scope=2 hits=4 us=3987",
    "Universal results scope=2 hits=6 us=15331",
    "Universal results scope=2 hits=1 us=1539",
    "Search frames count=300 fps_x10=599 p95_us=16908 peak_us=34152 cpu_p95_us=5829",
    "Universal test PASS pages=2 detail=1 wishlist=2 query=3 package=1 poster=1 cancel=1 emulators=2 vc=1 profiles=1 plugins=1",
    "Menu workers stopped in 6 ms",
    "Main application stopped (0)",
    "The title terminated the process by calling coreinit.exit(0)",
)
LOG = "\n".join(EVENTS)


class LibraryLogTest(unittest.TestCase):
    def test_full_and_small(self):
        counts, samples = verify(LOG, True)
        self.assertEqual(counts, (13069, 139, 30))
        self.assertEqual(samples, [(0, 30, 91), (1, 139, 125), (2, 13069, 8120), (2, 4, 3987), (2, 6, 15331), (2, 1, 1539)])
        small = LOG.replace("13069", "8").replace("139", "3").replace("live=30", "live=2").replace("hits=30", "hits=2")
        self.assertEqual(verify(small)[0], (8, 3, 2))
        with self.assertRaises(ValueError):
            verify(small, True)
        with self.assertRaises(ValueError):
            verify(LOG, True, 31)
        self.assertEqual(verify(LOG, True, 30)[0], counts)

    def test_duplicate_missing_and_misordered(self):
        for i, event in enumerate(EVENTS):
            for replacement in ("", event + "\n" + event):
                with self.subTest(i=i, replacement=replacement), self.assertRaises(ValueError):
                    verify(LOG.replace(event, replacement), True)
        for a, b in ((0, 1), (1, 2), (2, 3), (6, 7), (7, 8), (8, 9), (9, 10), (10, 11), (11, 12)):
            changed = list(EVENTS)
            changed[a], changed[b] = changed[b], changed[a]
            with self.assertRaises(ValueError):
                verify(changed, True)

    def test_shelf_traversal(self):
        rows = [f"Shelf screen={name} total=8 focus=0" for name in SCREENS]
        rows.append("Shelf frames count=300 fps_x10=600 p95_us=16900 peak_us=33332 cpu_p95_us=4712")
        complete = LOG.replace(EVENTS[9], "\n".join([*rows, EVENTS[9]]))
        samples = []
        verify(complete, shelf_frames=samples)
        self.assertEqual(samples, [(300, 600, 16900, 33332, 4712)])
        with self.assertRaises(ValueError):
            verify(LOG, shelf_frames=[])
        for item in rows:
            with self.assertRaises(ValueError):
                verify(complete.replace(item, ""))
        for old, new in (("focus=0", "focus=8"), ("screen=nes ", "screen=private "),
                         ("peak_us=33332", "peak_us=33332 title=private"), ("fps_x10=600", "fps_x10=0")):
            with self.assertRaises(ValueError):
                verify(complete.replace(old, new))

    def test_counts_and_status(self):
        for old, new in (("13069", "13068"), ("139", "138"), ("30", "29"), ("live=30", "live=31"),
                         ("hits=139", "hits=137"), ("hits=13069", "hits=13068"),
                         ("us=91", "us=-1"), ("scope=0", "scope=2"), ("wishlist=2", "wishlist=1"),
                         ("query=3", "query=10"), ("count=300", "count=299"), ("peak_us=34152", "peak_us=37"), ("stopped (0)", "stopped (1)"), ("exit(0)", "exit(6)")):
            with self.subTest(old=old, new=new), self.assertRaises(ValueError):
                verify(LOG.replace(old, new), True)

    def test_reject_warnings_and_private_fields(self):
        for warning in ("Universal test FAIL", "Launch preparation took 5 ms", "Launch failed",
                        "AXFreeVoice() called on free voice", "Audio frame still running at exit",
                        "Audio callback removal failed", "Error: signal 6", "Crashlog", "Unhandled exception",
                        "Universal private title", "Universal results scope=2 hits=4 us=17 query=private"):
            with self.subTest(warning=warning), self.assertRaises(ValueError):
                verify(LOG + "\n" + warning)
        with self.assertRaises(ValueError):
            verify(LOG.replace("us=91", "us=91 title=private"))

    def test_cli_prefixes_and_privacy(self):
        prefix = "[09:54:20.300] [OSConsole] [         MainWindow.cpp]    load@L0259: "
        log = "Title name: Universal example\n" + "\r\n".join(prefix + row for row in EVENTS[:-1])
        log += "\r\n[09:54:20.352] " + EVENTS[-1]
        with TemporaryDirectory() as folder:
            path = Path(folder) / "test log.txt"
            command = [sys.executable, "-B", str(Path(__file__).with_name("verify_library.py")), str(path), "--full"]
            for invalid in (False, True):
                path.write_text(log + ("\nUniversal title=secret" if invalid else ""), encoding="utf-8")
                run = subprocess.run(command, text=True, capture_output=True)
                self.assertEqual(run.returncode, int(invalid))
                self.assertEqual("Library PASS" in run.stdout, not invalid)
                self.assertNotIn("secret", run.stdout + run.stderr)
                self.assertNotIn("Universal example", run.stdout + run.stderr)


if __name__ == "__main__":
    unittest.main()
