"""Fixture generator and evidence checks, independent of the emulator."""
import io
from contextlib import redirect_stdout
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import struct
import unittest
import zlib

import cemu


def resident_pack(version, scene=0, still=0):
    """Single opaque 64 x 96 sprite in the legacy, scene or compressed format."""
    image = struct.pack("<BBB9xHHBB", 0, 0, 2, 64, 96, 32, 40) + bytes([255]) * (64 * 96 * 4)
    flags = b"" if version == 1 else bytes([scene, still, 0, 0])
    header = struct.pack(">4sII", f"LPR{version}".encode(), 1, zlib.crc32(flags + image))
    return header + flags + (zlib.compress(image) if version == 3 else image)


class EmulatorTest(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name) / "trial"
        self.args = SimpleNamespace(root=self.root, rpx=self.root.parent / "men.rpx",
                                    count=3, theme="midnight", audio="off", layout="classic", recovery=False)
        self.args.rpx.write_bytes(b"placeholder")
        with redirect_stdout(io.StringIO()):
            cemu.prepare(self.args)
        self.profile = self.root / "portable"
        self.prefs = self.profile / "sdcard/wiiu/launchiine"
        self.log = self.profile / "log.txt"
        self.log.write_text(
            "Loaded module 'men'\nCPU-Mode: 1 (gameprofile)\nStarting launchiine\n"
            "Entering main loop, cores=3 render_core=1 budget_us=16667\n"
            "Menu first details batch at 83 ms, 3 titles\n"
            "Enabled TV and GamePad on first frame\nMenu first frame at 3 ms\n"
            "Menu first successful scan observed at 4 ms\nDetails ready: 3 titles, 3 textures, 196662 TGA bytes\n"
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

    def test_single_window_only_changes_host_presentation(self):
        default = (self.profile / "settings.xml").read_text()
        self.assertIn("<open_pad>true</open_pad>", default)
        self.args.root = self.root.parent / "one-window"
        self.args.single_window = True
        with redirect_stdout(io.StringIO()):
            cemu.prepare(self.args)
        other = self.args.root / "portable"
        self.assertEqual((other / "settings.xml").read_text(),
                         default.replace("<open_pad>true", "<open_pad>false"))
        for file in other.rglob("*"):
            if file.is_file() and file.name != "settings.xml":
                self.assertEqual(file.read_bytes(), (self.profile / file.relative_to(other)).read_bytes())

    def library_profile(self):
        # macOS /var may be a symlink. Use the same direct local paths required by the compiler.
        self.args.root = self.root.parent.resolve() / "library"
        self.args.rpx = self.args.rpx.resolve()
        self.args.count = 30
        self.args.library_index = self.args.root.parent / "library-v1.tsv"
        body = b"".join(cemu.build_library.Record(f"U:XY0{i}", f"XY0{i}", f"Demo {i}", "Wii U",
                                                 tid=f"000500001111000{i}", folder=f"Package {i}").row()
                        for i in range(6))
        data = f"LUI1\t6\t6\t{zlib.crc32(body):08X}\n".encode() + body
        self.args.library_index.write_bytes(data)
        return data

    def test_library_profile_requires_opt_in_and_only_copies_metadata(self):
        self.assertFalse((self.prefs / "cemu-library.test").exists())
        self.assertFalse((self.prefs / "library-v1.tsv").exists())
        data = self.library_profile()
        self.args.fast = True
        self.args.audio = "both"
        (self.args.root.parent / "Package 1").mkdir()
        (self.args.root.parent / "Package 1/title.tmd").write_bytes(b"never copy")
        with redirect_stdout(io.StringIO()):
            cemu.prepare(self.args)
        profile = self.args.root / "portable"
        prefs = profile / "sdcard/wiiu/launchiine"
        self.assertIn("WUP-N-JZ13", (profile / "mlc01/usr/title/00050000/fa00000d/meta/meta.xml").read_text())
        self.assertTrue((prefs / "cemu-library.test").is_file())
        self.assertEqual((prefs / "library-v1.tsv").read_bytes(), data)
        self.assertEqual((prefs / "covers/AMKE01.lcv").read_bytes(), cemu.poster(1))
        self.assertEqual((prefs / "emulator-art/nes.lcv").read_bytes(), cemu.poster(2))
        self.assertTrue((prefs / "emulator-v1.tsv").read_bytes().startswith(b"LUE1\t2\t"))
        self.assertEqual((profile / "sdcard/roms/nes/Example.nes").read_bytes(), b"fixture")
        self.assertEqual((profile / "sdcard/fceugx/roms/Family/Native.nes").read_bytes(), b"fixture")
        self.assertFalse((profile / "sdcard/roms/gba/Missing.gba").exists())
        self.assertFalse(list(profile.rglob("*.tmd")))
        self.assertFalse(list(profile.rglob("*.rpx")))
        self.assertEqual(len(list(profile.rglob("iconTex.tga"))), 30)
        with self.assertRaises(FileExistsError):
            cemu.prepare(self.args)
        self.assertEqual(self.args.library_index.read_bytes(), data)

    def test_max_emulator_profile_has_ten_thousand_distinct_rows(self):
        header, body = cemu.emulator_fixture(1000).split(b"\n", 1)
        self.assertEqual(header, f"LUE1\t10000\t{zlib.crc32(body):08X}".encode())
        self.assertEqual(len({row.split(b"\t")[0] for row in body.splitlines()}), 10000)
        self.assertEqual(body.count(b"\tFamily\t"), 1)
        self.assertLess(len(body), 4 * 1024 * 1024)

    def test_library_rejects_incompatible_profiles_before_creating_root(self):
        data = self.library_profile()
        for key, value in (("count", 29), ("count", 1001), ("layout", "rows"), ("recovery", True),
                           ("stress", True), ("usb", True), ("lifecycle", True), ("warm", True),
                           ("manual", True), ("pin", "Fixture")):
            args = SimpleNamespace(**vars(self.args))
            setattr(args, key, value)
            with self.subTest(key=key, value=value), self.assertRaises(ValueError):
                cemu.prepare(args)
            self.assertFalse(args.root.exists())
        for bad in (b"wrong format", data[:-1], data.replace(b"Demo", b"Test"),
                    data.replace(b"LUI1\t6\t6", b"LUI1\t6\t5")):
            self.args.library_index.write_bytes(bad)
            with self.assertRaises(ValueError):
                cemu.prepare(self.args)
            self.assertFalse(self.args.root.exists())
        self.args.library_index.write_bytes(data)
        alias = self.args.root.parent / "linked.tsv"
        alias.symlink_to(self.args.library_index)
        self.args.library_index = alias
        with self.assertRaisesRegex(ValueError, "symlink"):
            cemu.prepare(self.args)
        self.assertFalse(self.args.root.exists())

    def test_library_driver_logs_cannot_pass_standard_verification(self):
        log = self.log.read_text()
        for line in ("Universal test begin", "Universal test FAIL", "Universal test PASS"):
            self.log.write_text(log + line)
            with self.assertRaisesRegex(ValueError, "verify_library"):
                cemu.verify(self.args)

    def test_lifecycle_requires_ordered_returns_and_clean_exit(self):
        log = self.log.read_text() + "PROCUI_STATUS_IN_FOREGROUND\nCemu lifecycle build, titles=30\n"
        for phase, samples in (("idle", 60), ("navigation", 60), ("dialogs", 80)):
            log += (f"Lifecycle phase={phase} intervals={samples} fps_x10=598 p95_us=16990 peak_us=21445 "
                    "slow=1 work_p95_us=8200 work_peak_us=10100\n")
        for index in (1, 2):
            log += ("SYSSwitchToEManual called\nPROCUI_STATUS_RELEASE_FOREGROUND\nPROCUI_STATUS_IN_FOREGROUND\n"
                    f"Lifecycle restored={index} dialog={index - 1}\nEnabled TV and GamePad on first frame\n"
                    "Menu first restored frame in 12 ms\n")
        log += ("Launch failed 00050000FA00001E reason 2\nLifecycle edges=3 views=3 chooser=1 residents=1 scenes=1\n"
                "SYSSwitchToEManual called\nPROCUI_STATUS_RELEASE_FOREGROUND\nPROCUI_STATUS_IN_FOREGROUND\n"
                "Lifecycle restored=3 dialog=1\nEnabled TV and GamePad on first frame\nMenu first restored frame in 11 ms\n"
                "Menu workers stopped in 20 ms\n"
                "Lifecycle guards swaps=2 pointer=1 identities=3 handoff=1\nLifecycle PASS restores=3 moves=12 dialogs=5 refusals=1\n"
                "Stop sound handler\nMain application stopped (0)\ncoreinit.exit(0)\n")
        with redirect_stdout(io.StringIO()):
            cemu.check_lifecycle(log, 30)
        stopped = "Menu workers stopped in 20 ms\n"
        late = log.replace(stopped, "").replace("Stop sound handler", stopped + "Stop sound handler")
        for bad in (late, log.replace(stopped, ""), log + stopped, log + "Lifecycle guards swaps=2",
                    log.replace("handoff=1", "handoff=0"), log.replace("identities=3", "identities=2"),
                    log.replace("restored=3", "restored=2"), log.replace("restored=2", "restored=1"), log.replace("dialog=1", "dialog=0"),
                    log.replace("fps_x10=598", "fps_x10=0"), log.replace("intervals=80", "intervals=79"),
                    log.replace("coreinit.exit(0)", ""), log.replace("stopped (0)", "stopped (1)"),
                    log.replace("Launch failed", "Lifecycle FAIL"), log + "AXFreeVoice() called on free voice",
                    log + "Audio frame still running", log + "Launch preparation took 1 ms", log + log):
            with self.assertRaises(ValueError):
                cemu.check_lifecycle(bad, 30)
        self.log.write_text(log)
        with self.assertRaises(ValueError):
            cemu.verify(self.args)

    def test_isolation_and_complete_evidence(self):
        with self.assertRaises(FileExistsError):
            cemu.prepare(self.args)
        self.assertFalse(list((self.profile / "mlc01").rglob("*.rpx")))
        self.assertEqual((self.root / "launch/code/men.rpx").read_bytes(), b"placeholder")
        with redirect_stdout(io.StringIO()):
            cemu.verify(self.args)

    def test_startup_trace_uses_latest_boot(self):
        self.assertFalse((self.prefs / "diagnostics.txt").exists())
        self.args.trace = True
        self.args.root = self.root.parent / "trace"
        with redirect_stdout(io.StringIO()):
            cemu.prepare(self.args)
        prefs = self.args.root / "portable/sdcard/wiiu/launchiine"
        self.assertEqual((prefs / "diagnostics.txt").read_bytes(), cemu.TRACE_TOKEN)
        trace = prefs / "boot-trace.txt"
        start = b"launchiine trace v1\nboot\npreferences\naudio-off\nprocess-init\nwindow-init\n"
        ui = b"pointers-ready\nview-init\nuser-tile\ncheck-startup-user\nfirst-frame\n"
        library = b"library-start\nlibrary-dispatched\nlibrary-scan\nlibrary-details\n"
        valid = start + ui + library + b"startup-complete\n"
        trace.write_bytes(valid)
        cemu.check_trace(prefs, False, False, "off")
        with self.assertRaisesRegex(ValueError, "No new boot"):
            cemu.check_trace(prefs, False, False, "off", len(valid))
        trace.write_bytes(valid + valid.split(b"\n", 1)[1])
        cemu.check_trace(prefs, False, False, "off", len(valid))
        for bad in (valid + b"boot\n", valid[:-1], valid + b"recovery\n", valid + b"marker-cleanup-failed\n",
                    valid + b"audio-setup\n", valid + b"x\n" * 4100, valid + b"recovery-prompt\n",
                    valid.replace(b"pointers-ready\n", b""), valid.replace(b"view-init\n", b""),
                    valid.replace(b"library-start\n", b""), valid.replace(b"library-dispatched\n", b""),
                    valid.replace(b"first-frame\nlibrary-start", b"library-start\nfirst-frame"),
                    valid.replace(b"pointers-ready\nview-init", b"view-init\npointers-ready"),
                    valid.replace(b"library-start\nlibrary-dispatched", b"library-dispatched\nlibrary-start")):
            trace.write_bytes(bad)
            with self.assertRaisesRegex(ValueError, "startup trace"):
                cemu.check_trace(prefs, False, False, "off")
        manual = (valid + b"boot\nrecovery\naudio-off\nprocess-init\nwindow-init\npointers-ready\nview-init\n"
                  b"recovery-prompt\nfirst-frame\n" + library)
        trace.write_bytes(manual)
        cemu.check_trace(prefs, True, True, "off")
        for forbidden in (b"user-tile", b"check-startup-user", b"startup-complete", b"updates-start"):
            trace.write_bytes(manual + forbidden + b"\n")
            with self.assertRaisesRegex(ValueError, "startup trace"):
                cemu.check_trace(prefs, True, True, "off")

    def test_return_trace_requires_a_fresh_dispatch_after_first_frame(self):
        (self.prefs / "diagnostics.txt").write_bytes(cemu.TRACE_TOKEN)
        trace = self.prefs / "boot-trace.txt"
        start = b"boot\npreferences\naudio-setup\nprocess-init\nwindow-init\n"
        ui = b"pointers-ready\nview-init\nuser-tile\ncheck-startup-user\nfirst-frame\n"
        dispatch = b"library-start\nlibrary-dispatched\n"
        ready = (b"library-scan\ngrid-interactive\nusb-games-listed\nlibrary-details\nupdates-start\n"
                 b"startup-complete\nforeground-release\nforeground-restored\n")
        valid = start + ui + dispatch + ready
        previous = b"launchiine trace v1\n" + valid + b"foreground-release\nexit-begin\nrender-stopped\n"
        trace.write_bytes(previous + valid)
        cemu.check_trace(self.prefs, False, False, "both", len(previous))

        # Two observed game returns stopped at library-start. A previous
        # render-stopped and a successful scan must never validate a new boot.
        for bad in (start + b"library-start\n", start + ui + b"library-start\n",
                    start + ui + dispatch, start + dispatch + ui + ready, valid + dispatch):
            trace.write_bytes(previous + bad)
            with self.assertRaisesRegex(ValueError, "startup trace"):
                cemu.check_trace(self.prefs, False, False, "both", len(previous))
        for event in (b"usb-no-games", b"usb-games-listed", b"usb-count-dropped",
                      b"usb-media-error", b"title-scan-failed"):
            with self.subTest(event=event):
                early = valid.replace(b"library-dispatched", event + b"\nlibrary-dispatched")
                trace.write_bytes(previous + early)
                with self.assertRaisesRegex(ValueError, "USB activity"):
                    cemu.check_trace(self.prefs, False, False, "both")

    def check_pending_markers(self, prefs):
        for n in (1, 2):
            marker = prefs / f"startup-{n}.pending"
            original = marker.read_bytes()
            marker.write_bytes(b"foreign")
            with self.assertRaisesRegex(ValueError, "startup markers"):
                cemu.verify(self.args)
            marker.unlink()
            with self.assertRaisesRegex(ValueError, "startup markers"):
                cemu.verify(self.args)
            marker.write_bytes(original)

    def test_recovery_prompt_waits_for_continue(self):
        self.args.trace = True
        self.args.audio = "both"
        self.args.layout = "rows"
        start = b"launchiine trace v1\nboot\nrecovery\naudio-off\nprocess-init\nwindow-init\n"
        prompt = start + b"pointers-ready\nview-init\nrecovery-prompt\nfirst-frame\n"
        for manual in (False, True):
            with self.subTest(manual=manual), redirect_stdout(io.StringIO()):
                self.args.manual, self.args.recovery = manual, not manual
                self.args.before_continue = True
                self.args.root = self.root.parent / ("manual-prompt" if manual else "auto-prompt")
                cemu.prepare(self.args)
                profile = self.args.root / "portable"
                prefs = profile / "sdcard/wiiu/launchiine"
                trace = prefs / "boot-trace.txt"
                log = profile / "log.txt"
                line = cemu.MANUAL_LOG if manual else cemu.RECOVERY_LOG
                full = self.log.read_text().replace("Theme: midnight\nLast title: 00050000FA000003",
                                                    line + "\nMenu layout: classic")
                idle = "".join(row for row in full.splitlines(keepends=True)
                               if not row.startswith(("Menu first details", "Menu first successful", "Details ready:",
                                                      "MCP_TitleList:", "Scan ")))
                log.write_text(idle)
                trace.write_bytes(prompt)
                cemu.verify(self.args)
                for bad in (start, prompt.replace(b"recovery-prompt\nfirst-frame", b"first-frame\nrecovery-prompt"),
                            prompt + b"library-start\n", prompt + b"library-dispatched\n", prompt + b"updates-start\n",
                            prompt + b"library-scan\n", prompt + b"library-details\n", prompt + b"usb-media-error\n",
                            prompt + b"usb-no-games\n", prompt + b"usb-games-listed\n",
                            prompt + b"usb-count-dropped\n", prompt + b"title-scan-failed\n",
                            prompt + b"startup-complete\n", prompt + b"user-tile\n", prompt + b"audio-setup\n"):
                    trace.write_bytes(bad)
                    with self.assertRaisesRegex(ValueError, "startup trace"):
                        cemu.verify(self.args)
                trace.write_bytes(prompt)
                for message in ("MCP_TitleList: 4 titles total", "Scan 1 at 1 ms: failed=1", "Details ready: 3 titles"):
                    log.write_text(idle + message)
                    with self.assertRaisesRegex(ValueError, "before Continue"):
                        cemu.verify(self.args)
                log.write_text(idle)
                for name in ("names.txt", "icons.bin"):
                    (prefs / name).touch()
                    with self.assertRaisesRegex(ValueError, "before Continue"):
                        cemu.verify(self.args)
                    (prefs / name).unlink()
                if not manual:
                    self.check_pending_markers(prefs)
                # The same fixture is checked again once the user accepts the prompt.
                self.args.before_continue = False
                log.write_text(full)
                for name in ("icons.bin", "names.txt"):
                    (prefs / name).write_bytes((self.prefs / name).read_bytes())
                complete = prompt + b"library-start\nlibrary-dispatched\nlibrary-scan\nlibrary-details\n"
                if not manual:
                    complete += b"startup-complete\n"
                    trace.write_bytes(complete)
                    with self.assertRaisesRegex(ValueError, "startup markers"):
                        cemu.verify(self.args)
                    for n in (1, 2):
                        (prefs / f"startup-{n}.pending").unlink()
                for bad in (prompt, complete.replace(b"library-start\n", b""),
                            complete.replace(b"first-frame\nlibrary-start", b"library-start\nfirst-frame"),
                            complete.replace(b"library-dispatched\nlibrary-scan", b"library-scan\nlibrary-dispatched"),
                            complete.replace(b"library-dispatched", b"usb-games-listed\nlibrary-dispatched"),
                            complete + b"updates-start\n"):
                    trace.write_bytes(bad)
                    with self.assertRaisesRegex(ValueError, "startup trace"):
                        cemu.verify(self.args)
                trace.write_bytes(complete)
                cemu.verify(self.args)

    def test_recovery_markers_and_saved_preferences(self):
        self.args.recovery = True
        self.args.layout = "rows"
        self.args.audio = "both"
        self.args.root = self.root.parent / "recovery"
        with redirect_stdout(io.StringIO()):
            cemu.prepare(self.args)
            profile = self.args.root / "portable"
            prefs = profile / "sdcard/wiiu/launchiine"
            for name in ("icons.bin", "names.txt"):
                (prefs / name).write_bytes((self.prefs / name).read_bytes())
            (profile / "log.txt").write_text(self.log.read_text().replace(
                "Theme: midnight\nLast title: 00050000FA000003",
                "Recovery mode after two incomplete starts\nMenu layout: classic"))
            for n in (1, 2):
                marker = prefs / f"startup-{n}.pending"
                self.assertEqual(marker.read_bytes(), b"launchiine startup v1\n")
                with self.assertRaisesRegex(ValueError, "startup markers"):
                    cemu.verify(self.args)
                marker.unlink()
            cemu.verify(self.args)
            (prefs / "quick-settings.txt").write_bytes(b"changed")
            with self.assertRaisesRegex(ValueError, "preferences"):
                cemu.verify(self.args)

    def test_manual_recovery_overrides_fast_settings(self):
        self.args.manual = self.args.fast = True
        self.args.layout = "rows"
        self.args.audio = "both"
        self.args.root = self.root.parent / "manual"
        with redirect_stdout(io.StringIO()):
            cemu.prepare(self.args)
            profile = self.args.root / "portable"
            prefs = profile / "sdcard/wiiu/launchiine"
            marker = prefs / "safe-mode.txt"
            self.assertEqual(marker.read_bytes(), b"launchiine safe v1\n")
            self.assertFalse(list(prefs.glob("startup-*.pending")))
            for name in ("icons.bin", "names.txt"):
                (prefs / name).write_bytes((self.prefs / name).read_bytes())
            log = profile / "log.txt"
            evidence = self.log.read_text().replace(
                "Theme: midnight\nLast title: 00050000FA000003",
                "Recovery mode from safe-mode.txt\nMenu layout: classic")
            for bad in (evidence.replace(cemu.MANUAL_LOG, cemu.RECOVERY_LOG),
                        evidence + cemu.RECOVERY_LOG, evidence + "Fast grid settled: 2 textures, 1 deferred"):
                log.write_text(bad)
                with self.assertRaises(ValueError):
                    cemu.verify(self.args)
            log.write_text(evidence)
            cemu.verify(self.args)
            marker.write_bytes(b"")
            with self.assertRaisesRegex(ValueError, "recovery marker"):
                cemu.verify(self.args)

    def test_plaza_requires_successful_asset_load_and_honors_motion(self):
        original = self.log.read_text()
        for mode in ("both", "companion", "background"):
            self.args.plaza = mode
            self.args.motion = mode == "both"
            data = cemu.preferences(self.args)
            self.assertTrue(data.startswith(b"quick-v5\nlayout=classic\nfirst=favorites\nplaza="))
            (self.prefs / "quick-settings.txt").write_bytes(data)
            self.log.write_text(original)
            with self.assertRaisesRegex(ValueError, "View ready"):
                cemu.verify(self.args)
            base = original + f"View ready mode={cemu.PLAZA[mode]} motion={int(self.args.motion)}\n"
            if mode != "background":
                self.log.write_text(base)
                with self.assertRaisesRegex(ValueError, "world ready"):
                    cemu.verify(self.args)
                base += "Plaza world ready=1\n"
            self.log.write_text(base)
            with redirect_stdout(io.StringIO()):
                cemu.verify(self.args)
            self.log.write_text(original + "Optional plaza artwork unavailable\n")
            with self.assertRaisesRegex(ValueError, "assets failed"):
                cemu.verify(self.args)

    def test_residents_require_positive_evidence_and_explicit_fallback(self):
        original = self.log.read_text()
        self.args.plaza = "companion"
        base = original + "View ready mode=2 motion=0 portrait=0\nPlaza world ready=1\n"
        pack = self.prefs / "residents.lpr"
        pack.write_bytes(resident_pack(1))
        for cast, code in (("heroes", 1), ("mixed", 2), ("custom", 3)):
            self.args.residents = cast
            data = cemu.preferences(self.args)
            self.assertIn(f"plaza=companion\nresidents={cast}\n".encode(), data)
            self.assertTrue(data.startswith(b"quick-v6\n"))
            (self.prefs / "quick-settings.txt").write_bytes(data)
            self.log.write_text(base)
            with self.assertRaisesRegex(ValueError, "residents ready"):
                cemu.verify(self.args)
            self.log.write_text(base + f"Plaza residents ready={code} still=0\n")
            with redirect_stdout(io.StringIO()):
                cemu.verify(self.args)
        pack.unlink()
        with self.assertRaisesRegex(ValueError, "Missing custom pack"):
            cemu.verify(self.args)
        self.log.write_text(base + "Plaza residents unavailable=3, using visitors\n")
        with self.assertRaisesRegex(ValueError, "fallback state"):
            cemu.verify(self.args)
        self.args.expect_pack_fallback = True
        with redirect_stdout(io.StringIO()):
            cemu.verify(self.args)
        self.log.write_text(self.log.read_text() + "Plaza residents ready=3\n")
        with self.assertRaisesRegex(ValueError, "Invalid pack"):
            cemu.verify(self.args)

    def test_scene_precedence_and_required_prop(self):
        self.args.plaza = "companion"
        self.args.residents = "custom"
        base = self.log.read_text() + "View ready mode=2 motion=0\nPlaza residents ready=3 still=1\n"
        for version in (2, 3):
            with self.subTest(version=version), redirect_stdout(io.StringIO()):
                self.args.world = "market"
                data = cemu.preferences(self.args)
                self.assertTrue(data.startswith(b"quick-v7\n"))
                self.assertIn(b"residents=custom\nworld=market\n", data)
                (self.prefs / "quick-settings.txt").write_bytes(data)
                (self.prefs / "residents.lpr").write_bytes(resident_pack(version, 3, 1))
                self.log.write_text(base + "Plaza world ready=2\n")
                with self.assertRaisesRegex(ValueError, "prop ready"):
                    cemu.verify(self.args)
                self.log.write_text(base + "Plaza world ready=2\nPlaza prop ready=2\n")
                cemu.verify(self.args)
                self.args.world = "auto"
                (self.prefs / "quick-settings.txt").write_bytes(cemu.preferences(self.args))
                with self.assertRaisesRegex(ValueError, "Expected world"):
                    cemu.verify(self.args)
                self.log.write_text(base + "Plaza world ready=4\nPlaza prop ready=4\n")
                cemu.verify(self.args)

    def test_background_pack_still_flag_required_without_landscape(self):
        self.args.plaza = "background"
        self.args.residents = "custom"
        self.args.motion = True
        (self.prefs / "quick-settings.txt").write_bytes(cemu.preferences(self.args))
        pack = self.prefs / "residents.lpr"
        base = self.log.read_text() + "View ready mode=1 motion=1\nPlaza residents ready=3"
        for version, still in ((1, 0), (2, 1), (3, 0), (3, 1)):
            with self.subTest(version=version, still=still), redirect_stdout(io.StringIO()):
                pack.write_bytes(resident_pack(version, 2, still))
                self.log.write_text(base + f" still={still}\n")
                cemu.verify(self.args)
                for wrong in ("", f" still={1 - still}", f" still={still}\nPlaza residents ready=3 still={1 - still}"):
                    self.log.write_text(base + wrong + "\n")
                    with self.assertRaisesRegex(ValueError, "still flag"):
                        cemu.verify(self.args)

    def test_bad_pack_header_cannot_pass_as_legacy(self):
        pack = self.prefs / "residents.lpr"
        data = resident_pack(3, 3, 1)
        for invalid in (data[:11], data[:15], b"LPR4" + data[4:], data[:4] + bytes(4) + data[8:],
                        data[:12] + bytes([4, 0, 0, 0]), data[:12] + bytes([3, 2, 0, 0]),
                        data[:12] + bytes([3, 0, 1, 0]), data[:12] + bytes([3, 0, 0, 1])):
            pack.write_bytes(invalid)
            with self.assertRaisesRegex(ValueError, "Invalid custom pack"):
                cemu.pack_settings(pack)

    def test_fast_start_requires_interactive_grid_and_all_titles(self):
        original = self.log.read_text()
        self.args.fast = True
        self.args.pin = "Fixture"
        settings = cemu.preferences(self.args)
        self.assertTrue(settings.startswith(b"quick-v4\nlayout=classic\nfirst=favorites\nfast=1\npin=Fixture\n"))
        (self.prefs / "quick-settings.txt").write_bytes(settings)
        evidence = original.replace("3 textures, 196662", "1 textures, 65554")
        interactive = "Menu first interactive grid at 38 ms\n"
        settled = "Fast grid settled: 2 textures, 1 deferred\n"
        good = evidence + interactive + settled
        with redirect_stdout(io.StringIO()):
            self.log.write_text(good)
            cemu.verify(self.args)
            for bad in (original, evidence + interactive, evidence + settled, good + interactive,
                        good.replace("2 textures, 1 deferred", "0 textures, 3 deferred"),
                        good.replace("1 deferred", "0 deferred"), good.replace("1 deferred", "2 deferred"),
                        good.replace("Details ready: 3 titles", "Details ready: 2 titles")):
                self.log.write_text(bad)
                with self.assertRaises(ValueError):
                    cemu.verify(self.args)
            self.log.write_text(good)
            (self.prefs / "icons.bin").write_bytes(b"LIC1")
            with self.assertRaisesRegex(ValueError, "cached icon"):
                cemu.verify(self.args)

    def test_full_eager_upload_cannot_pass_fast_large_profile(self):
        log = "Menu first interactive grid at 10 ms\nFast grid settled: 500 textures, 0 deferred"
        with self.assertRaises(ValueError):
            cemu.check_fast(log, 500)
        with redirect_stdout(io.StringIO()):
            cemu.check_fast(log.replace("500 textures, 0 deferred", "0 textures, 500 deferred"), 500, "NoSuchTitle")

    def test_four_digit_fixture_uses_distinct_product_code_and_visible_digits(self):
        codes = {cemu.product_code(i) for i in range(1, 1001)}
        self.assertEqual(len(codes), 1000)
        self.assertTrue(all(len(code) == 4 for code in codes))
        self.assertIn("Z999", codes)
        self.assertEqual(cemu.product_code(1000), "ZA00")
        self.assertIn(1000, cemu.cover_indices(1000))
        rows = cemu.metadata(1000).splitlines()
        self.assertEqual(len(rows), 1000)
        self.assertTrue(rows[-1].startswith("ZA00\tFixture 1000\t"))
        self.assertTrue(rows[-1].endswith("\tZA00"))
        last = self.root / "last"
        cemu.title(last, cemu.FIRST + 999, 1000)
        meta = (last / "meta/meta.xml").read_text()
        self.assertIn("<product_code>WUP-P-ZA00</product_code>", meta)
        self.assertIn("<shortname_en>Fixture 1000</shortname_en>", meta)
        icon = (last / "meta/iconTex.tga").read_bytes()
        poster = cemu.poster(1000)
        self.assertEqual(len(icon), 18 + 128 * 128 * 4)
        self.assertEqual(len(poster), 8 + 128 * 176 * 2)
        # Sample the first horizontal stripe of every digit in each format.
        for data, start, stride, size in ((icon, 18 + (128 * 39 + 7) * 4, 30, 8),
                                          (poster, 8 + (128 * 124 + 8) * 2, 28, 7)):
            depth = 4 if data is icon else 2
            for digit in range(4):
                pixels = [start + depth * (digit * stride + bit * size) for bit in range(3)]
                self.assertEqual([data[i:i + depth] == b"\xff" * depth for i in pixels],
                                 [False, True, False] if digit == 0 else [True, True, True])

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
            self.args.audio = mode
            (self.prefs / "quick-settings.txt").write_bytes(cemu.preferences(self.args))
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

    def test_music_loop_evidence(self):
        log = "\n".join(f"Music wrap={i} frames=694033 blocks={b} raw_step=-3017 joined_step=0 errors=0"
                        for i, b in enumerate((172, 339, 511), 1))
        with redirect_stdout(io.StringIO()):
            cemu.check_music_loops(log, 3)
        for old, new in (("wrap=2", "wrap=1"), ("339", "172"), ("172", "209"), ("511", "508"),
                         ("694033", "694030"), ("-3017", "0"), ("joined_step=0", "joined_step=2"),
                         ("errors=0", "errors=1"), ("blocks=", "??")):
            with self.subTest(new=new), self.assertRaises(ValueError):
                cemu.check_music_loops(log.replace(old, new), 3)
        with self.assertRaises(ValueError):
            cemu.check_music_loops(log, 4)
        self.log.write_text(self.log.read_text() + "\nMusic decoder stopped after a read or seek failure")
        with self.assertRaisesRegex(ValueError, "music decoder"):
            cemu.verify(self.args)

    def test_pinned_search_and_typeface(self):
        with redirect_stdout(io.StringIO()):
            self.args.pin = "@wiiu Fixture 3"
            self.args.typeface = "atkinson"
            (self.prefs / "typeface.txt").write_text("atkinson\n")
            prefs = cemu.preferences(self.args)
            self.assertIn(b"quick-v3\nlayout=classic\nfirst=favorites\npin=@wiiu Fixture 3\n", prefs)
            (self.prefs / "quick-settings.txt").write_bytes(prefs)
            with self.assertRaises(ValueError):
                cemu.verify(self.args)
            self.log.write_text(self.log.read_text() + "Bundled typeface: atkinson.ttf\n")
            cemu.verify(self.args)
            for invalid in ("é" * 33, "a\nb", "   "):
                self.args.pin = invalid
                with self.assertRaises(ValueError):
                    cemu.preferences(self.args)

    def test_tv_and_gamepad_orientation(self):
        self.args.grid_on_tv = True
        with redirect_stdout(io.StringIO()):
            self.args.root = self.root.parent / "tv"
            cemu.prepare(self.args)
            profile = self.args.root / "portable"
            prefs = profile / "sdcard/wiiu/launchiine"
            for name in ("icons.bin", "names.txt"):
                (prefs / name).write_bytes((self.prefs / name).read_bytes())
            log = profile / "log.txt"
            log.write_text(self.log.read_text())
            with self.assertRaisesRegex(ValueError, "Icon grid on the TV"):
                cemu.verify(self.args)
            log.write_text(self.log.read_text() + "Icon grid on the TV\n")
            cemu.verify(self.args)
            (prefs / "screens.txt").write_text("gridOnTv=0\ntvInfo=1\n")
            with self.assertRaisesRegex(ValueError, "screen preference"):
                cemu.verify(self.args)

    def test_custom_layout_profiles(self):
        with redirect_stdout(io.StringIO()):
            self.args.layout = "rows"
            self.args.root = self.root.parent / "rows"
            self.args.count = 317
            cemu.prepare(self.args)
            prefs = self.args.root / "portable/sdcard/wiiu/launchiine"
            text = (prefs / "quick-settings.txt").read_text()
            self.assertTrue(text.startswith("quick-v2\nlayout=rows\nfirst=favorites\n"))
            self.assertIn("history=1\n", text)
            self.assertEqual(text.count("favorite="), 5)
            self.assertEqual(text.count("recent="), 5)
            self.assertIn("recent=00050000FA00000A\n", text)
            self.assertEqual(list(cemu.cover_indices(317)), list(range(301, 318)))
            self.assertEqual(len(cemu.cover_indices(315)), 30)

    def test_layout_and_poster_evidence(self):
        original = self.log.read_text()
        with redirect_stdout(io.StringIO()):
            self.args.layout = "covers"
            self.args.root = self.root.parent / "covers"
            cemu.prepare(self.args)
            profile = self.args.root / "portable"
            prefs = profile / "sdcard/wiiu/launchiine"
            log = profile / "log.txt"
            for name in ("icons.bin", "names.txt"):
                (prefs / name).write_bytes((self.prefs / name).read_bytes())
            for bad in ("", "Menu layout: rows\n", "Menu layout: classic\nMenu layout: covers\n"):
                log.write_text(original + bad)
                with self.assertRaises(ValueError):
                    cemu.verify(self.args)
            log.write_text(original + "Menu layout: covers\n")
            cemu.verify(self.args)
            poster = prefs / "covers/Z003.lcv"
            data = poster.read_bytes()
            self.assertEqual(data[:8], struct.pack(">4sHH", b"LCV1", 128, 176))
            self.assertEqual(len(data), 8 + 128 * 176 * 2)
            self.assertNotEqual(data, (prefs / "covers/Z002.lcv").read_bytes())
            for path in (poster, prefs / "gamedb8.txt", prefs / "quick-settings.txt"):
                original_data = path.read_bytes()
                path.write_bytes(original_data[:-1])
                with self.assertRaises(ValueError):
                    cemu.verify(self.args)
                path.write_bytes(original_data)

    def test_no_false_pass_for_crash_duplicate_or_short_scan(self):
        original = self.log.read_text()
        for bad in (original + "Error: signal 10:", original.replace("0 new", "3 new"),
                    original.replace("3 for the menu", "2 for the menu", 1),
                    original.replace("failed=0", "failed=1"), original.split("Scan 3")[0]):
            self.log.write_text(bad)
            with self.assertRaises(ValueError):
                cemu.verify(self.args)

    def test_renderer_and_warm_evidence(self):
        original = self.log.read_text()
        for item in ("render_core=1", "first details batch", "Enabled TV", "Menu first frame", "successful scan", "3 textures", "196662 TGA bytes"):
            self.log.write_text(original.replace(item, "missing"))
            with self.assertRaisesRegex(ValueError, "startup evidence"):
                cemu.verify(self.args)
        self.args.warm = True
        warm = original + "Loaded 3 cached icons, rejected 0 (shared 196702 bytes)\n"
        for bad in (original, warm + "USB simulation scan=", warm.replace("rejected 0", "rejected 1"), warm + "Saved 3 icons to the cache",
                    warm + "Stress begin", warm + "Cemu stress build, synthetic input only"):
            self.log.write_text(bad)
            with self.assertRaises(ValueError):
                cemu.verify(self.args)
        self.log.write_text(warm)
        with redirect_stdout(io.StringIO()):
            cemu.verify(self.args)
        (self.prefs / "startup-1.pending").touch()
        with self.assertRaisesRegex(ValueError, "markers"):
            cemu.verify(self.args)

    def test_workload_requires_all_actions_and_stable_counts(self):
        swaps = "Icon grid on the GamePad\nIcon grid on the TV\n" * 200
        final = "Stress PASS swaps=400 dialogs=40 queries=80 jumps=200\n"
        samples = "".join(f"Stress round={n} frames=300 mean_us=5012 peak_us=31001 slow=2 "
                          f"images=77 sounds=8 disk={n * 20} p95_us=7200 p99_us=9210 over=3\n"
                          f"Stress cadence round={n} intervals=300 fps_x10=598 p95_us=16800 p99_us=19000 slow=3\n" for n in range(1, 11))
        dialogs = "".join(f"Stress dialog {i} open_us=1601\n" for i in range(1, 41))
        trace = "Stress trace steps=192 sorts=24 mean_us=2010 p95_us=2450 peak_us=2520\n"
        log = "Cemu stress build, synthetic input only\nStress begin\nStress desktop carousel and dashboard complete\n" + trace + swaps + dialogs + samples + final
        with redirect_stdout(io.StringIO()):
            cemu.check_workload(log, True)
        for bad in (log[:-70], log + "Stress FAIL", log.replace("round=10", "round=9"),
                    log.replace("77", "88", 1), log.replace("GamePad", "TV", 1),
                    log.replace("intervals=300", "intervals=299"), log.replace("fps_x10=598", "fps_x10=0"),
                    log.replace("p99_us=19000", "p99_us=20001"), log.replace("Stress cadence", "missing"),
                    log.replace("frames=300", "frames=3", 1), log.replace("disk=200", "disk=1"),
                    log.replace("mean_us=5012", "mean_us=0"), log.replace("slow=2", "slow=0"),
                    log.replace("dialog 40 ", "dialog 41 "), log.replace("Cemu stress", "invalid"),
                    log.replace("over=3", "over=1"), log.replace("over=3", "over=4"),
                    log.replace("p95_us=7200", "p95_us=9999"), log.replace("sorts=24", "sorts=23"),
                    log.replace("steps=192", "steps=191"), log.replace("peak_us=2520", "peak_us=20"),
                    log + trace, log.replace("dialogs=40", "dialogs=39")):
            with self.assertRaises(ValueError):
                cemu.check_workload(bad, True)
        with self.assertRaises(ValueError):
            cemu.check_workload(log, False)

    def test_delayed_usb_disappears_and_recovers(self):
        for total in (181, 317):
            log = ""
            rows = [(7, 0, 7), (7, 0, 0), (181, 174, 174), (7, 174, 0),
                    (total, total - 7, total - 181), (total, total - 7, 0)]
            for i, (visible, seen, new) in enumerate(rows, 1):
                menu = visible + int(visible > 7)
                log += (f"USB simulation scan={i} available={visible} total={total}\n"
                        f"MCP_TitleList: {menu + 1} titles total, {menu} for the menu, 0 homebrew\n"
                        f"Scan {i} at 1 ms: 1 ms, USB {visible - 7} listed/{seen} seen, {new} new menu entries, failed=0\n")
            log += f"USB simulation PASS internal=7 external={total - 7} focus={total}\n"
            with redirect_stdout(io.StringIO()):
                cemu.check_usb(log, total)
            for bad in (log.replace("0 listed/174 seen", "0 listed/0 seen"),
                        log.replace("174 new", "175 new"), log.replace("scan=5", "scan=3"),
                        log.replace("182 for the menu", "181 for the menu"),
                        log.replace("internal=7", "internal=8"), log + "USB simulation FAIL",
                        log.replace("failed=0", "failed=1", 1), log.replace("Scan 4", "omitted")):
                with self.assertRaises(ValueError):
                    cemu.check_usb(bad, total)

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
