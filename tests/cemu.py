#!/usr/bin/env python3
"""Build a disposable, offline Cemu 2.6 test library with no game executables."""

import argparse
import colorsys
import hashlib
from pathlib import Path
import re
import shutil
import struct
import sys
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import build_library

MENU = 0x00050000FB000001
FIRST = 0x00050000FA000001
TRACE_TOKEN = b"launchiine diagnostics v1\n"
MANUAL_TOKEN = b"launchiine safe v1\n"
STARTUP_TOKEN = b"launchiine startup v1\n"
MANUAL_LOG = "Recovery mode from safe-mode.txt"
RECOVERY_LOG = "Recovery mode after two incomplete starts"
AUDIO_MODES = {"off": (0, 0), "music": (1, 0), "effects": (0, 1), "both": (1, 1)}
# Each decimal digit is five rows of three bits. Keep the number legible
# even if the font system or title metadata is not available yet.
DIGITS = ("75557", "26227", "71747", "71717", "55711",
          "74717", "74757", "71111", "75757", "75717")


def product_code(index):
    # Product IDs are exactly four characters in both meta.xml and the cover DB.
    return "ZA00" if index == 1000 else f"Z{index:03d}"


def icon(index):
    header = struct.pack("<BBB9xHHBB", 0, 0, 2, 128, 128, 32, 40)
    rgb = colorsys.hsv_to_rgb((index * 137 % 360) / 360, 0.8, 0.83)
    color = bytes(round(v * 255) for v in reversed(rgb)) + b"\xff"
    padding = color * (128 * 39)
    pixels = bytearray(padding)
    digits = f"{index:03d}"
    width = 10 if len(digits) == 3 else 8
    margin = (128 - (width * 3 + 6) * len(digits)) // 2
    for y in range(5):
        row = bytearray(color * margin)
        for digit in digits:
            row.extend(color * 3)
            mask = int(DIGITS[int(digit)][y])
            for bit in (4, 2, 1):
                row.extend((b"\xff" * 4 if mask & bit else color) * width)
            row.extend(color * 3)
        row.extend(color * margin)
        pixels.extend(row * 10)
    data = header + pixels + padding
    assert len(data) == 18 + 128 * 128 * 4
    return data


def title(root, title_id, index=None, virtual_console=False):
    for folder in ("meta", "code", "content"):
        (root / folder).mkdir(parents=True)
    if index is None:
        kind, binary, label, product = "90000001", "men.rpx", "Launchiine", "TEST"
    else:
        kind, binary = "80000000", "empty.rpx"
        label, product = f"Fixture {index:03d}", product_code(index)
        (root / "meta/iconTex.tga").write_bytes(icon(index))
    code = "WUP-N-JZ13" if virtual_console else f"WUP-P-{product}"
    identifier = f"<title_id>{title_id:016x}</title_id>"
    (root / "code/app.xml").write_text(
        f"<app>{identifier}<title_version>0000</title_version><app_type>{kind}</app_type>"
        "<group_id>00000000</group_id><os_version>0000000000000000</os_version></app>")
    (root / "code/cos.xml").write_text(f"<app><argstr>{binary}</argstr></app>")
    (root / "meta/meta.xml").write_text(
        f"<menu>{identifier}<product_code>{code}</product_code><title_version>0</title_version>"
        f"<region>2</region><longname_en>{label}</longname_en><shortname_en>{label}</shortname_en>"
        "<publisher_en>Launchiine test</publisher_en></menu>")


RESIDENTS = {"visitors": 0, "heroes": 1, "mixed": 2, "custom": 3}
WORLDS = {"auto": 0, "courtyard": 1, "market": 2, "sky": 3, "night": 4}
PLAZA = {"off": 0, "background": 1, "companion": 2, "both": 3, "gallery": 4}


def preferences(args):
    music, effects = AUDIO_MODES[args.audio]
    pin = getattr(args, "pin", "")
    fast = getattr(args, "fast", False)
    mode = getattr(args, "plaza", "off")
    motion = int(getattr(args, "motion", False))
    cast = getattr(args, "residents", "visitors")
    world = getattr(args, "world", "auto")
    version = 4 if fast else 3 if pin else 2 if args.layout != "classic" else 1
    if mode != "off":
        version = 5
    if cast != "visitors":
        version = 6
    if world != "auto":
        version = 7
    text = f"quick-v{version}\n"
    if version >= 2:
        text += f"layout={args.layout}\nfirst=favorites\n"
    if mode != "off":
        text += f"plaza={mode}\n"
    if cast != "visitors":
        text += f"residents={cast}\n"
    if version == 7:
        text += f"world={world}\n"
    if fast:
        text += "fast=1\n"
    if pin:
        if len(pin.encode("utf-8")) > 64 or not pin.isprintable() or not pin.strip():
            raise ValueError("A pinned search needs 1–64 printable UTF-8 bytes")
        text += f"pin={pin}\n"
    stress = getattr(args, "stress", False)
    text += f"hints=always\nmusic={music}\neffects={effects}\nmotion={motion}\nhistory={int(args.layout == 'rows' or stress)}\n"
    if args.layout == "rows":
        for i in range(min(args.count, 10)):
            key = "favorite" if i < 5 else "recent"
            text += f"{key}={FIRST + i:016X}\n"
    if stress:
        for i in range(3):
            text += f"recent={FIRST + i:016X}\n"
    return (text + "end\n").encode("utf-8")


def poster(index):
    """An original numbered test card in Launchiine's big-endian LCV1 format."""
    width, height = 128, 176
    hue = (index * 137 % 360) / 360

    def color(offset, light):
        r, g, b = colorsys.hsv_to_rgb((hue + offset) % 1, 0.74, light)
        return struct.pack(">H", (round(r * 31) << 11) | (round(g * 63) << 5) | round(b * 31))

    sky, disk, ridge, shadow = color(0, 0.85), color(0.18, 1), color(0.05, 0.54), color(0.1, 0.26)
    data = bytearray(struct.pack(">4sHH", b"LCV1", width, height))
    digits = f"{index:03d}"
    left = (width - len(digits) * 28) // 2
    for y in range(height):
        for x in range(width):
            pixel = sky
            if (x - 86) ** 2 + (y - 47) ** 2 < 29 ** 2:
                pixel = disk
            if y >= 59 + abs(x - 36) * 2 // 3:
                pixel = ridge
            if y >= min(110, 74 + abs(x - 99)):
                pixel = shadow
            if 124 <= y < 159 and left <= x < width - left:
                column, bit = divmod((x - left) // 7, 4)
                digit = int(digits[column])
                if bit < 3 and int(DIGITS[digit][(y - 124) // 7]) & (4 >> bit):
                    pixel = b"\xff\xff"
            data.extend(pixel)
    return data


def metadata(count):
    return "".join(f"{product_code(i)}\tFixture {i:03d}\tOffline test card {i:03d}\tLaunchiine\t"
                   f"Launchiine\t2026\tDemo\t1\t{product_code(i)}\n" for i in range(1, count + 1))


def cover_indices(count):
    # Include the preceding page because the last page can contain just one item.
    return range(max(0, ((count - 1) // 15 - 1) * 15) + 1, count + 1)


def posters_for(args):
    if getattr(args, "stress", False):
        return range(1, args.count + 1)
    return cover_indices(args.count)


def library_fixture(args):
    """Opt in to the isolated library driver without visiting installer paths."""
    if (not 30 <= args.count <= 1000 or args.layout == "rows" or
            any(getattr(args, key, False) for key in
                ("recovery", "manual", "pin", "lifecycle", "stress", "usb", "warm"))):
        raise ValueError("Library testing needs 30–1000 classic or cover tiles without another test mode or pin")
    # Apply the compiler's local-only checks to the destination and both
    # inputs before creating anything. Never follow paths embedded in the TSV.
    args.root = build_library.local(args.root.parent, directory=True) / args.root.name
    args.rpx = build_library.local(args.rpx)
    data = build_library.local(args.library_index, limit=build_library.MAX_BYTES).read_bytes()
    header, _, body = data.partition(b"\n")
    match = re.fullmatch(rb"LUI1\t([0-9]{1,5})\t([0-9]{1,5})\t([0-9A-F]{8})", header)
    if (not match or not 6 <= int(match[2]) <= int(match[1]) <= build_library.MAX_ENTRIES or
            body.count(b"\n") != int(match[1]) or zlib.crc32(body) != int(match[3], 16)):
        raise ValueError("Expected an intact library-v1.tsv with at least six installers for pagination")
    return data


def emulator_fixture(count):
    # The largest library profile also stresses the parser limit. Only
    # Example has a file and only that game belongs to the Family collection.
    body = (b"1234567890ABCDEF\tnes\tExample.nes\tExample\tSample\tPuzzle\t1993\t2\tFamily\tRetroArch\t7\n"
            b"1234567890ABCDE0\tgba\tMissing.gba\tMissing\tSample\tPuzzle\t2005\t1\tPortable\t\t9\n")
    if count == 1000:
        body += b"".join(f"{i:016X}\tnes\tLoad{i}.nes\tLoad {i}\tStudio\tTest\t1992\t1\tLarge\t\t7\n".encode()
                         for i in range(1, 9999))
    rows = body.count(b"\n")
    return f"LUE1\t{rows}\t{zlib.crc32(body):08X}\n".encode() + body


def prepare(args):
    index_data = library_fixture(args) if getattr(args, "library_index", None) else None
    if not args.rpx.is_file() or args.rpx.suffix.lower() != ".rpx":
        raise ValueError("Expected a built men.rpx")
    # Never write to an existing emulator profile, MLC, or SD directory.
    args.root.mkdir(mode=0o700, exist_ok=False)
    portable = args.root / "portable"
    title(args.root / "launch", MENU)
    shutil.copyfile(args.rpx, args.root / "launch/code/men.rpx")
    library = portable / "mlc01/usr/title/00050000"
    for index in range(1, args.count + 1):
        tid = FIRST + index - 1
        title(library / f"{tid & 0xffffffff:08x}", tid, index, virtual_console=bool(index_data) and index == 13)
    # Cemu reads the game profile when the RPX has a title wrapper.
    profiles = portable / "gameProfiles"
    profiles.mkdir()
    music, effects = AUDIO_MODES[args.audio]
    disabled = "false" if music or effects else "true"
    (profiles / f"{MENU:016x}.ini").write_text(f"[Audio]\ndisableAudio = {disabled}\n[CPU]\ncpuMode = 1\n")
    # Only change host presentation. The RPX still renders the TV and GamePad.
    open_pad = "false" if getattr(args, "single_window", False) else "true"
    (portable / "settings.xml").write_text(
        f"<content><logflag>131076</logflag><open_pad>{open_pad}</open_pad>"
        "<window_size><x>800</x><y>450</y></window_size><pad_size><x>854</x><y>480</y></pad_size>"
        "<Audio><TVVolume>0</TVVolume><PadVolume>0</PadVolume></Audio>"
        "<check_update>false</check_update><use_discord_presence>false</use_discord_presence>"
        "<Graphic><api>1</api></Graphic></content>")
    prefs = portable / "sdcard/wiiu/launchiine"
    prefs.mkdir(parents=True)
    (prefs / "theme.txt").write_text(args.theme + "\n")
    if getattr(args, "grid_on_tv", False):
        (prefs / "screens.txt").write_text("gridOnTv=1\ntvInfo=1\n")
    if getattr(args, "typeface", None):
        (prefs / "typeface.txt").write_text(args.typeface + "\n")
    (prefs / "lastTitle.txt").write_text(f"{FIRST + args.count - 1:016X}\n")
    (prefs / "quick-settings.txt").write_bytes(preferences(args))
    if getattr(args, "trace", False):
        (prefs / "diagnostics.txt").write_bytes(TRACE_TOKEN)
    if getattr(args, "manual", False):
        (prefs / "safe-mode.txt").write_bytes(MANUAL_TOKEN)
    elif args.recovery:
        for n in (1, 2):
            (prefs / f"startup-{n}.pending").write_bytes(STARTUP_TOKEN)
    if args.layout == "covers" or getattr(args, "plaza", "off") == "gallery":
        (prefs / "gamedb8.txt").write_text(metadata(args.count))
        (prefs / "covers").mkdir()
        for i in posters_for(args):
            (prefs / "covers" / f"{product_code(i)}.lcv").write_bytes(poster(i))
    if index_data is not None:
        (prefs / "library-v1.tsv").write_bytes(index_data)
        (prefs / "covers").mkdir(exist_ok=True)
        (prefs / "covers/AMKE01.lcv").write_bytes(poster(1))
        # Inert content stubs only. Leave the 10,000-row stress case full.
        if args.count < 1000:
            native = portable / "sdcard/fceugx/roms/Family"
            native.mkdir(parents=True)
            (native / "Native.nes").write_bytes(b"fixture")
            (native / "._Native.nes").write_bytes(b"sidecar")
        games = portable / "sdcard/roms/nes"
        games.mkdir(parents=True)
        (games / "Example.nes").write_bytes(b"fixture")
        (prefs / "emulator-art").mkdir()
        (prefs / "emulator-art/nes.lcv").write_bytes(poster(2))
        (prefs / "emulator-v1.tsv").write_bytes(emulator_fixture(args.count))
        (prefs / "cemu-library.test").touch()
    print(f"Prepared {args.count} display-only fixtures in {args.root}")
    print("RPX SHA-256", hashlib.sha256(args.rpx.read_bytes()).hexdigest())


def check_workload(log, tv):
    """Require completed render-thread actions, independent of title discovery."""
    if "Stress FAIL" in log or log.count("Stress begin") != 1 or log.count("Cemu stress build, synthetic input only") != 1:
        raise ValueError("Missing or failed stress driver")
    if log.count("Stress desktop carousel and dashboard complete") != 1:
        raise ValueError("Incomplete desktop navigation")
    traces = re.findall(r"Stress trace steps=192 sorts=24 mean_us=(\d+) p95_us=(\d+) peak_us=(\d+)", log)
    if len(traces) != 1:
        raise ValueError("Missing or repeated boundary and sorting trace")
    avg, tail, worst = map(int, traces[0])
    if not (0 < avg <= worst and 0 < tail <= worst):
        raise ValueError("Invalid sorting measurement")
    results = re.findall(
        r"Stress round=(\d+) frames=(\d+) mean_us=(\d+) peak_us=(\d+) slow=(\d+) "
        r"images=(\d+) sounds=(\d+) disk=(\d+) p95_us=(\d+) p99_us=(\d+) over=(\d+)", log)
    if len(results) != 10 or log.count("Stress PASS swaps=400 dialogs=40 queries=80 jumps=200") != 1:
        raise ValueError("Incomplete stress workload")
    cadence = re.findall(r"Stress cadence round=(\d+) intervals=(\d+) fps_x10=(\d+) p95_us=(\d+) p99_us=(\d+) slow=(\d+)", log)
    if len(cadence) != 10:
        raise ValueError("Missing frame interval windows")
    rates = []
    for i, row in enumerate(cadence, 1):
        index, samples, rate, p95, p99, slow = map(int, row)
        if (index != i or samples != 300 or not rate or not 0 < p95 <= p99 or slow > samples or
                (p95 > 20000) != (slow > 15) or (p99 > 20000) != (slow > 3)):
            raise ValueError("Invalid frame intervals")
        rates.append(rate / 10)
    refs = set()
    previous = 0
    misses = 0
    for i, row in enumerate(results, 1):
        index, frames, mean, peak, slow, images, sounds, disk, p95, p99, over = map(int, row)
        if (index != i or frames != 300 or not 0 < mean <= peak or not slow <= over <= frames or
                not 0 < p95 <= p99 <= peak or bool(over) != (peak > 16667) or
                (p95 > 16667) != (over > 15) or (p99 > 16667) != (over > 3) or
                bool(slow) != (peak > 20000) or not images or disk < previous):
            raise ValueError("Invalid frame or resource sample")
        misses += over
        previous = disk
        refs.add((images, sounds))
    if len(refs) != 1:
        raise ValueError("Image or sound references grew or changed")
    # Independently verify output orientation. A printed counter cannot prove
    # that any screen ever changed, or that the correct view was restored.
    sequence = re.findall(r"Icon grid on the (TV|GamePad)", log.split("Stress begin")[1])
    if sequence != (["GamePad", "TV"] if tv else ["TV", "GamePad"]) * 200:
        raise ValueError("Incorrect or missing screen swaps")
    if previous <= 48:
        raise ValueError("Cover workload did not exceed memory cache capacity")
    opens = re.findall(r"Stress dialog (\d+) open_us=(\d+)", log)
    if [int(i) for i, _ in opens] != list(range(1, 41)):
        raise ValueError("Missing dialog opening measurements")
    times = [int(t) for _, t in opens]
    print(f"Render cadence over ten windows of 300 intervals ranged from {min(rates):.1f} to {max(rates):.1f} FPS.")
    print(f"24 alphabetical sorts, mean {avg} us, P95 {tail} us, peak {worst} us.")
    print(f"{misses} of 3000 frames above 16667 us before VSync.")
    print(f"First dialog {times[0]} us, median repeat {sorted(times[1:])[19]} us.")
    print(f"Menu stress PASS over 3000 frames, {previous} disk hits, {images} image and {sounds} sound references.")


def check_usb(log, count):
    """Check the simulated device timeline independently of the final cache."""
    if count not in (181, 317) or "USB simulation FAIL" in log:
        raise ValueError("Invalid simulated USB profile")
    marker = f"USB simulation PASS internal=7 external={count - 7} focus={count}"
    if log.count(marker) != 1 or log.count("USB simulation PASS") != 1:
        raise ValueError("Missing USB search and focus evidence")
    stages = re.findall(r"USB simulation scan=(\d+) available=(\d+) total=(\d+)", log)
    scans = re.findall(r"Scan (\d+) at \d+ ms: \d+ ms, USB (\d+) listed/(\d+) seen, "
                       r"(\d+) new menu entries, failed=(\d+)", log)
    raw = re.findall(r"MCP_TitleList: (\d+) titles total, (\d+) for the menu, (\d+) homebrew", log)
    if len(stages) < 5 or len(stages) != len(scans) or len(raw) != len(scans):
        raise ValueError("Incomplete USB scan sequence")
    retained = 0
    for i, (stage, scan, snapshot) in enumerate(zip(stages, scans, raw), 1):
        visible = 7 if i in (1, 2, 4) else 181 if i == 3 else count
        menu = visible + int(visible > 7)  # one deliberately duplicated USB record
        if (tuple(map(int, stage)) != (i, visible, count) or
                tuple(map(int, snapshot)) != (menu + 1, menu, 0)):
            raise ValueError("Unexpected USB snapshot")
        added = max(visible - retained, 0)
        retained += added
        if tuple(map(int, scan)) != (i, visible - 7, retained - 7, added, 0):
            raise ValueError("USB deduplication or recovery failed")
    print(f"Simulated USB PASS after {len(scans)} scans with {retained - 7} external titles.")


def check_fast(log, count, pin=""):
    """Validate deferred uploads independently of the complete on-disk cache."""
    interactive = re.findall(r"Menu first interactive grid at (\d+) ms\b", log)
    samples = re.findall(r"Fast grid settled: (\d+) textures, (\d+) deferred\b", log)
    if len(interactive) != 1 or not samples:
        raise ValueError("Missing fast startup evidence for interactive or settled grid")
    textures, deferred = map(int, samples[-1])
    empty_pin = bool(pin) and not any(pin.lower() in f"fixture {i:03d}" for i in range(1, count + 1))
    if (not textures and not empty_pin) or textures + deferred != count or (count >= 300 and not deferred):
        raise ValueError("Fast grid texture totals disagree with library size")
    print(f"Interactive grid at {interactive[0]} ms. Settled at {textures} textures and {deferred} deferred.")


def check_lifecycle(log, count):
    """Require three Cemu-driven foreground cycles and a completed RPX exit."""
    if any(marker in log for marker in ("Lifecycle FAIL", "Audio frame still running", "Audio callback removal failed",
                                        "AXFreeVoice() called on free voice", "Launch preparation took", "Cannot start or join")):
        raise ValueError("Lifecycle failure, unsafe handoff or audio teardown error")
    phases = re.findall(r"Lifecycle phase=(\w+) intervals=(\d+) fps_x10=(\d+) p95_us=(\d+) peak_us=(\d+) "
                        r"slow=(\d+) work_p95_us=(\d+) work_peak_us=(\d+)", log)
    if [(p, int(n)) for p, n, *_ in phases] != [("idle", 60), ("navigation", 60), ("dialogs", 80)]:
        raise ValueError("Missing lifecycle frame windows")
    for phase, n, *stats in phases:
        rate, p95, peak, slow, work95, work_peak = map(int, stats)
        if not (rate and 0 < p95 <= peak and slow <= int(n) and 0 < work95 <= work_peak):
            raise ValueError("Inconsistent frame measurements")
    markers = [f"Cemu lifecycle build, titles={count}", "Lifecycle phase=idle", "Lifecycle phase=navigation",
               "Lifecycle phase=dialogs"]
    for index in (1, 2):
        markers += ["SYSSwitchToEManual called", "PROCUI_STATUS_RELEASE_FOREGROUND", "PROCUI_STATUS_IN_FOREGROUND",
                    f"Lifecycle restored={index} dialog={index - 1}", "Enabled TV and GamePad on first frame",
                    "Menu first restored frame in "]
    markers += [f"Launch failed {FIRST + count - 1:016X} reason 2", "Lifecycle edges=3 views=3 chooser=1 residents=1 scenes=1",
                "SYSSwitchToEManual called", "PROCUI_STATUS_RELEASE_FOREGROUND", "PROCUI_STATUS_IN_FOREGROUND",
                "Lifecycle restored=3 dialog=1", "Enabled TV and GamePad on first frame", "Menu first restored frame in ",
                "Menu workers stopped in ",
                "Lifecycle guards swaps=2 pointer=1 identities=3 handoff=1", "Lifecycle PASS restores=3 moves=12 dialogs=5 refusals=1",
                "Stop sound handler", "Main application stopped (0)", "coreinit.exit(0)"]
    if (log.count("Starting launchiine") != 1 or log.count("PROCUI_STATUS_RELEASE_FOREGROUND") != 3 or
            log.count("PROCUI_STATUS_IN_FOREGROUND") != 4 or log.count("Launch failed ") != 1 or
            log.count("Menu workers stopped in ") != 1 or log.count("Lifecycle guards ") != 1 or
            log.count("Lifecycle PASS") != 1 or log.count("Main application stopped") != 1):
        raise ValueError("Unexpected lifecycle activity")
    cursor = 0
    for marker in markers:
        position = log.find(marker, cursor)
        if position < 0:
            raise ValueError("Missing or out-of-order lifecycle evidence for " + marker)
        cursor = position + len(marker)
    for phase, n, rate, p95, peak, slow, *_ in phases:
        print(f"{phase} {int(rate) / 10:.1f} FPS over {n} intervals, P95 {p95} us, peak {peak} us, over 20 ms {slow}")
    print("Lifecycle PASS for three simulated returns, pointer and user guards, refusal, cancellation and test-driven menu exit.")


def pack_settings(path):
    """Read only the header. The loader checks image data and the decoded CRC."""
    if not path.is_file():
        raise ValueError("Missing custom pack fixture")
    with path.open("rb") as stream:
        meta = stream.read(16)
    if len(meta) < 12 or not 1 <= int.from_bytes(meta[4:8], "big") <= 8:
        raise ValueError("Invalid custom pack header")
    if meta[:4] == b"LPR1":
        return WORLDS["courtyard"], 0
    # LPR3 compresses only the image records. Scene flags stay in the clear.
    if (meta[:4] not in (b"LPR2", b"LPR3") or len(meta) != 16 or
            meta[12] > 3 or meta[13] > 1 or any(meta[14:16])):
        raise ValueError("Invalid custom pack scene settings")
    return meta[12] + 1, meta[13]


def check_trace(prefs, recovery, manual, audio, after=0, *, before_continue=False):
    if (prefs / "diagnostics.txt").read_bytes() != TRACE_TOKEN:
        raise ValueError("Changed startup trace request")
    with (prefs / "boot-trace.txt").open("rb") as stream:
        data = stream.read(8193)
    if len(data) > 8192 or not data.startswith(b"launchiine trace v1\nboot\n") or not data.endswith(b"\n"):
        raise ValueError("Damaged startup trace")
    # A warm restart appends to the previous session. Never accept stale evidence.
    start = data.rfind(b"\nboot\n") + 1
    if not 0 <= after <= start:
        raise ValueError("No new boot in startup trace")
    stages = data[start:].decode("ascii").splitlines()[1:]
    # A normal boot must draw its first frame before dispatching the reader.
    # Recovery also waits for Continue, and never starts the badge worker.
    ordered = ["recovery" if recovery else "preferences", "process-init", "window-init",
               "pointers-ready", "view-init"]
    forbidden = {"marker-cleanup-failed", "audio-setup" if audio == "off" else "audio-off"}
    if recovery:
        ordered += ["recovery-prompt", "first-frame"]
        forbidden.update(("preferences", "user-tile", "check-startup-user", "updates-start"))
    else:
        ordered += ["user-tile", "check-startup-user", "first-frame"]
        forbidden.update(("recovery", "recovery-prompt"))
    library = ["library-start", "library-dispatched", "library-scan", "library-details"]
    if before_continue:
        forbidden.update(library)
        forbidden.add("grid-interactive")
    else:
        ordered += library
    required = ordered + ["audio-off" if audio == "off" else "audio-setup"]
    if manual or before_continue:
        forbidden.add("startup-complete")
    else:
        required.append("startup-complete")
    if forbidden.intersection(stages) or any(stages.count(stage) != 1 for stage in required):
        raise ValueError("Unexpected or missing startup trace stage")
    if [stage for stage in stages if stage in ordered] != ordered:
        raise ValueError("Out-of-order startup trace stage")
    # USB reports are optional and sampled independently of the first scan.
    early = stages if before_continue else stages[:stages.index("library-dispatched")]
    if any(stage.startswith("usb-") or stage == "title-scan-failed" for stage in early):
        raise ValueError("USB activity before library dispatch in startup trace")


def check_music_loops(log, required):
    """Check the bundled 44.1 kHz Ogg against the running AX voice in an idle trial."""
    pattern = re.compile(r"Music wrap=(\d+) frames=(\d+) blocks=(\d+) raw_step=(-?\d+) joined_step=(-?\d+) errors=(\d+)")
    records = pattern.findall(log)
    if len(records) < required or len(records) != log.count("Music wrap="):
        raise ValueError(f"Expected at least {required} complete music loop reports")
    for index, record in enumerate(records, 1):
        count, frames, blocks, raw, joined, errors = map(int, record)
        if count != index or frames != 694033 or not raw or joined or errors:
            raise ValueError(f"Unexpected decoder result at music loop {index}")
        # One 16 KiB stereo block yields 4096 mono frames. The render
        # heartbeat samples every 30 frames, normally within six blocks.
        # Allow a second heartbeat, but flag stall or host overload.
        crossing = count * frames // 4096 + 1
        if not crossing <= blocks <= crossing + 12:
            raise ValueError(f"AX progress out of range at music loop {index} ({blocks} blocks)")
    print(f"Music PASS for {len(records)} full loops with continuous sample joins and advancing AX blocks.")


def verify(args):
    portable = args.root / "portable"
    log = (portable / "log.txt").read_text(errors="replace")
    if "Music decoder stopped" in log:
        raise ValueError("The music decoder reported a read or seek failure")
    if re.search(r"Error: signal|Crashlog|Unhandled exception", log, re.I):
        raise ValueError("Cemu reported a crash")
    if "Universal test " in log:
        raise ValueError("Use tests/verify_library.py for the isolated library test")
    expected = (
        "Loaded module 'men'", "CPU-Mode: 1 (gameprofile)", "Starting launchiine",
    )
    prefs = portable / "sdcard/wiiu/launchiine"
    expected += ("Enabled TV and GamePad on first frame", "Menu first frame at ")
    manual = getattr(args, "manual", False)
    recovery = args.recovery or manual
    before_continue = getattr(args, "before_continue", False)
    if before_continue:
        if not recovery or not getattr(args, "trace", False) or getattr(args, "warm", False):
            raise ValueError("Before Continue needs a fresh recovery fixture with --trace")
        # Cross-check the trace against failed scans and new cache files too.
        activity = (r"Scan [0-9]+ at |MCP_(?:TitleList:|(?:Open|TitleCount|TitleList) failed)|"
                    r"Menu first (?:successful scan|details batch)|Details ready:|Fast grid settled:")
        if re.search(activity, log) or any((prefs / name).exists() for name in ("names.txt", "icons.bin")):
            raise ValueError("Library activity before Continue")
    else:
        expected += ("Menu first successful scan observed at ",)
    if getattr(args, "fast", False) and not recovery:
        expected += (f"Details ready: {args.count} titles,",)
        check_fast(log, args.count, getattr(args, "pin", ""))
    elif not before_continue:
        expected += (f"Details ready: {args.count} titles, {args.count} textures, {args.count * len(icon(1))} TGA bytes",)
        if "Fast grid settled:" in log:
            raise ValueError("Unexpected fast startup")
    usb = getattr(args, "usb", False)
    if usb:
        check_usb(log, args.count)
    elif "USB simulation" in log:
        raise ValueError("USB simulation used outside its test profile")
    if not before_continue and not re.search(
            rf"Menu first details batch at \d+ ms, {7 if usb else args.count} titles\b", log):
        raise ValueError("Missing startup evidence for first ready details")
    if not re.search(r"Entering main loop, cores=3 render_core=1 budget_us=16667\b", log):
        raise ValueError("Missing startup evidence for CPU and render affinity")
    if getattr(args, "lifecycle", False):
        check_lifecycle(log, args.count)
    elif "Cemu lifecycle build" in log or "Lifecycle " in log:
        raise ValueError("Lifecycle executable used outside its test profile")
    if getattr(args, "stress", False):
        check_workload(log, getattr(args, "grid_on_tv", False))
    elif "Cemu stress build" in log or "Stress begin" in log or "Stress FAIL" in log:
        raise ValueError("Test executable used for a normal run")
    if getattr(args, "warm", False):
        size = 4 + args.count * (len(icon(1)) + 12)
        expected += (f"Loaded {args.count} cached icons, rejected 0 (shared {size} bytes)",)
        if re.search(r"Saved [0-9]+ (?:names|icons) to the cache", log):
            raise ValueError("Unexpected warm-cache rewrite")
    if log.count(MANUAL_LOG) != int(manual) or log.count(RECOVERY_LOG) != int(recovery and not manual):
        raise ValueError("Unexpected recovery mode")
    if manual and (prefs / "safe-mode.txt").read_bytes() != MANUAL_TOKEN:
        raise ValueError("Manual recovery marker changed")
    mode = getattr(args, "plaza", "off")
    ready = re.findall(r"View ready mode=(\d+) motion=(\d+)", log)
    if recovery and ready:
        raise ValueError("Decorative view appeared in recovery")
    if mode != "off" and not recovery:
        expected += (f"View ready mode={PLAZA[mode]} motion={int(getattr(args, 'motion', False))}",)
    cast = getattr(args, "residents", "visitors")
    world = WORLDS[getattr(args, "world", "auto")]
    failed = "Plaza residents unavailable=" in log
    if recovery and ("Plaza residents ready=" in log or failed):
        raise ValueError("Decorative cast appeared in recovery")
    if not recovery and mode in ("background", "both", "companion") and cast != "visitors":
        fallback = getattr(args, "expect_pack_fallback", False)
        if failed != fallback:
            raise ValueError("Unexpected plaza cast fallback state")
        action = "unavailable" if fallback else "ready"
        expected += (f"Plaza residents {action}={RESIDENTS[cast]}",)
        if fallback and "Plaza residents ready=3" in log:
            raise ValueError("Invalid pack was activated")
        if cast == "custom" and not fallback:
            packed_world, still = pack_settings(prefs / "residents.lpr")
            world = world or packed_world
            states = re.findall(r"Plaza residents ready=3 still=(\d+)\b", log)
            if not states or any(value != str(still) for value in states):
                raise ValueError("Plaza residents ready=3 missing or incorrect still flag")
    if recovery and ("Plaza world ready=" in log or "Plaza prop ready=" in log):
        raise ValueError("World appeared in recovery")
    if not recovery and mode in ("both", "companion"):
        # Older packs and built-in casts default to the original courtyard.
        world = world or WORLDS["courtyard"]
        expected += (f"Plaza world ready={world}",)
        loaded = re.findall(r"Plaza world ready=(\d+)", log)
        if loaded and int(loaded[-1]) != world:
            raise ValueError("Expected world was not selected")
        if world > 1:
            expected += (f"Plaza prop ready={world}",)
    if "Optional plaza artwork unavailable" in log or "Plaza world unavailable=" in log:
        raise ValueError("Decorative assets failed")
    if recovery:
        expected += ("Menu layout: classic",)
        if (prefs / "theme.txt").read_text() != args.theme + "\n":
            raise ValueError("Recovery changed the selected theme")
    else:
        expected += (f"Theme: {args.theme}", f"Last title: {FIRST + args.count - 1:016X}")
    if getattr(args, "typeface", None):
        if (prefs / "typeface.txt").read_text() != args.typeface + "\n":
            raise ValueError("Typeface preference changed")
        font = "atkinson.ttf" if not recovery and args.typeface == "atkinson" else "font.ttf"
        expected += ("Bundled typeface: " + font,)
    if getattr(args, "grid_on_tv", False):
        if recovery and "Icon grid on the TV" in log:
            raise ValueError("Recovery restored the screen swap")
        if not recovery:
            expected += ("Icon grid on the TV",)
        if (prefs / "screens.txt").read_text() != "gridOnTv=1\ntvInfo=1\n":
            raise ValueError("Saved screen preference changed")
    markers = [prefs / f"startup-{n}.pending" for n in (1, 2)]
    if before_continue and not manual:
        if (prefs / "safe-mode.txt").exists():
            raise ValueError("Unexpected manual recovery marker")
        if any(not path.is_file() or path.read_bytes() != STARTUP_TOKEN for path in markers):
            raise ValueError("Changed or missing startup markers before Continue")
    elif any(path.exists() for path in markers):
        raise ValueError("Menu has not cleared its startup markers")
    for message in expected:
        if message not in log:
            raise ValueError("Missing startup evidence for " + message)
    layouts = re.findall(r"Menu layout: (\w+)", log)
    layout = "classic" if recovery else args.layout
    if (layouts or layout != "classic") and layouts != [layout]:
        raise ValueError("Menu layout disagrees with the requested test")
    if (prefs / "quick-settings.txt").read_bytes() != preferences(args):
        raise ValueError("Launcher preferences differ from the prepared profile")
    if args.layout == "covers" or getattr(args, "plaza", "off") == "gallery":
        if (prefs / "gamedb8.txt").read_text() != metadata(args.count):
            raise ValueError("The offline cover catalog changed")
        for i in posters_for(args):
            if (prefs / "covers" / f"{product_code(i)}.lcv").read_bytes() != poster(i):
                raise ValueError(f"Corrupt synthetic cover {i}")
    audio = "off" if recovery else args.audio
    if getattr(args, "trace", False):
        after = getattr(args, "trace_after", None)
        if after is None and getattr(args, "warm", False):
            raise ValueError("Warm trace verification needs --trace-after with the pre-boot byte count")
        check_trace(prefs, recovery, manual, audio, after or 0, before_continue=before_continue)
    music, effects = AUDIO_MODES[audio]
    if getattr(args, "music_loops", 0):
        if not music or not getattr(args, "trace", False):
            raise ValueError("Music loop verification needs --trace and active music")
        check_music_loops(log, args.music_loops)
    for message, enabled in (("Audio disabled at startup", not (music or effects)),
                             ("Audio callback active", music or effects),
                             ("Music: built-in bgMusic.ogg", music),
                             ("Sounds: 0 of 8 from the SD card", effects)):
        if (message in log) != enabled:
            raise ValueError(f"Audio mode {audio} disagrees with log evidence for {message}")
    if before_continue:
        print("Recovery prompt PASS. No library activity observed. "
              "Choose Continue and verify again without --before-continue.")
        return
    scans = re.findall(r"Scan (\d+) at \d+ ms: .*? (\d+) new menu entries, failed=(\d+)", log)
    if not usb:
        if len(scans) < 3 or any(int(number) != i or int(error) or int(new) != (args.count if i == 1 else 0)
                                for i, (number, new, error) in enumerate(scans, 1)):
            raise ValueError("Expected three or more successful scans without duplicate entries")
        counts = re.findall(r"MCP_TitleList: (\d+) titles total, (\d+) for the menu, (\d+) homebrew", log)
        if counts != [(str(args.count + 1), str(args.count), "0")] * len(scans):
            raise ValueError("Menu title count changed or incomplete scan")
    if any(error in log for error in ("unsupported or broken icon", "no icon file", "creating the texture failed")):
        raise ValueError("One or more icons could not load")
    names = (prefs / "names.txt").read_text().splitlines()
    expected_names = {
        f"{FIRST + i - 1:016X}\tFixture {i:03d}\tFixture {i:03d}\tWUP-P-{product_code(i)}"
        for i in range(1, args.count + 1)
    }
    if len(names) != args.count or set(names) != expected_names:
        raise ValueError("Name cache differs from the synthetic library")
    # The LIC1 writer stores entries by title ID. Read a record at a time
    # and never use an on-disk length to allocate a buffer.
    with (prefs / "icons.bin").open("rb") as cache:
        if cache.read(4) != b"LIC1":
            raise ValueError("Wrong icon cache format")
        for i in range(1, args.count + 1):
            data = icon(i)
            header = struct.pack(">QI", FIRST + i - 1, len(data))
            if cache.read(12) != header or cache.read(len(data)) != data:
                raise ValueError(f"Missing or mismatched cached icon {i}")
        if cache.read(1):
            raise ValueError("Unexpected data after final icon")
    print(f"Discovery PASS for {args.count} fixture IDs, names and icons in {len(scans)} scans.")
    print(f"Launchiine audio startup matched {audio}. Audible output was not measured.")
    if recovery:
        if manual:
            print("Manual recovery PASS. Remove the fixture safe-mode.txt before testing a normal restart.")
        else:
            print("Recovery PASS. Restart in the same profile and verify again without --recovery.")
        return
    if getattr(args, "single_window", False):
        print("One-window timing profile. Check both displays separately in the default profile.")
        return
    if getattr(args, "pin", ""):
        print("Check the search controls, selected hit and count or empty state on both displays.")
        return
    print(f"Confirm the {args.layout} layout and Fixture {args.count:03d} on both displays.")
    if args.layout == "covers" or getattr(args, "plaza", "off") == "gallery":
        print("Check the numbered posters visually. Cache validation cannot confirm drawing.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("prepare", "verify"))
    parser.add_argument("root", type=Path, help="New directory for an isolated Cemu test")
    parser.add_argument("--rpx", type=Path, default=Path("men.rpx"))
    parser.add_argument("--single-window", action="store_true",
                        help="Run timing tests without opening a separate GamePad window on the host")
    parser.add_argument("--theme", choices=("light", "dark", "midnight", "retro90s"), default="midnight")
    parser.add_argument("--audio", choices=AUDIO_MODES, default="off",
                        help="Exercise launcher audio at startup with host output muted (default off)")
    parser.add_argument("--music-loops", type=int, help="Verify at least this many traced bundled music loops")
    parser.add_argument("--world", choices=WORLDS, default="auto", help="Library scene override or pack default")
    parser.add_argument("--residents", choices=RESIDENTS, default="visitors", help="Select a plaza cast")
    parser.add_argument("--expect-pack-fallback", action="store_true", help="Expect a missing or invalid character pack")
    parser.add_argument("--plaza", choices=PLAZA, default="off", help="Optional grid or second-screen scene")
    parser.add_argument("--motion", action="store_true", help="Enable animation in the test profile")
    parser.add_argument("--layout", choices=("classic", "rows", "covers"), default="classic")
    parser.add_argument("--recovery", action="store_true",
                        help="Simulate two incomplete starts in a fresh profile or verify the recovery boot")
    parser.add_argument("--trace-after", type=int, help="Trace size in bytes before a repeat boot")
    parser.add_argument("--trace", action="store_true", help="Request and verify the SD startup trace")
    parser.add_argument("--manual", action="store_true", help="Prepare or verify recovery via safe-mode.txt")
    parser.add_argument("--before-continue", action="store_true",
                        help="Verify a fresh traced recovery prompt without selecting Continue or scanning titles")
    parser.add_argument("--fast", action="store_true", help="Enable fast startup with deferred offscreen textures")
    parser.add_argument("--grid-on-tv", action="store_true", help="Start with grid on the TV and details on the GamePad")
    parser.add_argument("--pin", default="", help="Synthetic startup search, up to 64 UTF-8 bytes")
    parser.add_argument("--typeface", choices=("automatic", "classic", "atkinson"))
    parser.add_argument("--library-index", type=Path,
                        help="Prepare only, copy a local library-v1.tsv for cemu-library.rpx and tests/verify_library.py")
    parser.add_argument("--lifecycle", action="store_true",
                        help="Cemu-only grid, dialogs, two foreground cycles and clean test exit")
    parser.add_argument("--stress", action="store_true",
                        help="Use the isolated 999-title stress build, with every poster present")
    parser.add_argument("--usb", action="store_true",
                        help="Test-only delayed USB profile, requires cemu-usb.rpx and 181 or 317 titles")
    parser.add_argument("--warm", action="store_true",
                        help="Require an intact icon cache and no metadata rewrites on a repeat run")
    parser.add_argument("--count", type=int, default=317)
    options = parser.parse_args()
    if options.music_loops is not None and (options.action != "verify" or options.music_loops < 1):
        parser.error("Use --music-loops with verify and a positive count")
    options.recovery = options.recovery or options.manual
    if options.before_continue and (options.action != "verify" or not options.recovery or not options.trace or options.warm):
        parser.error("Use --before-continue with verify --trace and --recovery or --manual in a fresh profile")
    if options.expect_pack_fallback and (options.residents != "custom" or options.recovery or options.plaza in ("off", "gallery")):
        parser.error("Pack fallback needs a custom cast and visible plaza outside recovery")
    if options.library_index and options.action != "prepare":
        parser.error("Use --library-index only for preparation and tests/verify_library.py for verification")
    if options.lifecycle and (options.count < 30 or options.usb or options.stress or options.recovery or
                              options.pin or options.layout == "rows"):
        parser.error("Lifecycle needs 30–1000 classic or cover tiles without recovery, stress, USB or pins")
    if options.usb and (options.count not in (181, 317) or options.stress or options.recovery or
                        options.pin or options.layout != "classic"):
        parser.error("USB simulation needs 181 or 317 classic tiles without recovery, stress or pins")
    if options.stress and (options.count != 999 or options.layout != "covers" or options.pin or options.recovery):
        parser.error("Stress needs --layout covers --count 999 without a pinned query or recovery")
    if options.trace_after is not None and (options.action != "verify" or not options.trace or options.trace_after < 0):
        parser.error("Use --trace-after with verify --trace and a nonnegative byte count")
    if options.warm and options.action != "verify":
        parser.error("Use --warm only for repeat-run verification")
    if not 1 <= options.count <= 1000:
        parser.error("Count must be 1–1000")
    try:
        (prepare if options.action == "prepare" else verify)(options)
    except (OSError, ValueError) as exc:
        sys.exit(str(exc))
