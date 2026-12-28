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

MENU = 0x00050000FB000001
FIRST = 0x00050000FA000001
AUDIO_MODES = {"off": (0, 0), "music": (1, 0), "effects": (0, 1), "both": (1, 1)}
# Each decimal digit is five rows of three bits. Keep the number legible
# even if the font system or title metadata is not available yet.
DIGITS = ("75557", "26227", "71747", "71717", "55711",
          "74717", "74757", "71111", "75757", "75717")


def icon(index):
    header = struct.pack("<BBB9xHHBB", 0, 0, 2, 128, 128, 32, 40)
    rgb = colorsys.hsv_to_rgb((index * 137 % 360) / 360, 0.8, 0.83)
    color = bytes(round(v * 255) for v in reversed(rgb)) + b"\xff"
    padding = color * (128 * 39)
    pixels = bytearray(padding)
    for y in range(5):
        row = bytearray(color * 10)
        for digit in f"{index:03d}":
            row.extend(color * 3)
            mask = int(DIGITS[int(digit)][y])
            for bit in (4, 2, 1):
                row.extend((b"\xff" * 4 if mask & bit else color) * 10)
            row.extend(color * 3)
        row.extend(color * 10)
        pixels.extend(row * 10)
    data = header + pixels + padding
    assert len(data) == 18 + 128 * 128 * 4
    return data


def title(root, title_id, index=None):
    for folder in ("meta", "code", "content"):
        (root / folder).mkdir(parents=True)
    if index is None:
        kind, binary, label, product = "90000001", "men.rpx", "Launchiine", "TEST"
    else:
        kind, binary = "80000000", "empty.rpx"
        label, product = f"Fixture {index:03d}", f"Z{index:03d}"
        (root / "meta/iconTex.tga").write_bytes(icon(index))
    identifier = f"<title_id>{title_id:016x}</title_id>"
    (root / "code/app.xml").write_text(
        f"<app>{identifier}<title_version>0000</title_version><app_type>{kind}</app_type>"
        "<group_id>00000000</group_id><os_version>0000000000000000</os_version></app>")
    (root / "code/cos.xml").write_text(f"<app><argstr>{binary}</argstr></app>")
    (root / "meta/meta.xml").write_text(
        f"<menu>{identifier}<product_code>WUP-P-{product}</product_code><title_version>0</title_version>"
        f"<region>2</region><longname_en>{label}</longname_en><shortname_en>{label}</shortname_en>"
        "<publisher_en>Launchiine test</publisher_en></menu>")


def prepare(args):
    if not args.rpx.is_file() or args.rpx.suffix.lower() != ".rpx":
        raise ValueError("Expected a built men.rpx")
    # Never write to an existing emulator profile, MLC, or SD directory.
    args.root.mkdir(exist_ok=False)
    portable = args.root / "portable"
    title(args.root / "launch", MENU)
    shutil.copyfile(args.rpx, args.root / "launch/code/men.rpx")
    library = portable / "mlc01/usr/title/00050000"
    for index in range(1, args.count + 1):
        tid = FIRST + index - 1
        title(library / f"{tid & 0xffffffff:08x}", tid, index)
    # Cemu reads the game profile when the RPX has a title wrapper.
    profiles = portable / "gameProfiles"
    profiles.mkdir()
    music, effects = AUDIO_MODES[args.audio]
    disabled = "false" if music or effects else "true"
    (profiles / f"{MENU:016x}.ini").write_text(f"[Audio]\ndisableAudio = {disabled}\n[CPU]\ncpuMode = 1\n")
    # OSConsole and unsupported API messages, dual screens, Vulkan, silent output.
    (portable / "settings.xml").write_text(
        "<content><logflag>131076</logflag><open_pad>true</open_pad>"
        "<window_size><x>800</x><y>450</y></window_size><pad_size><x>854</x><y>480</y></pad_size>"
        "<Audio><TVVolume>0</TVVolume><PadVolume>0</PadVolume></Audio>"
        "<check_update>false</check_update><use_discord_presence>false</use_discord_presence>"
        "<Graphic><api>1</api></Graphic></content>")
    prefs = portable / "sdcard/wiiu/launchiine"
    prefs.mkdir(parents=True)
    (prefs / "theme.txt").write_text(args.theme + "\n")
    (prefs / "lastTitle.txt").write_text(f"{FIRST + args.count - 1:016X}\n")
    (prefs / "quick-settings.txt").write_bytes(
        f"quick-v1\nhints=always\nmusic={music}\neffects={effects}\nmotion=0\nhistory=0\nend\n".encode("ascii"))
    print(f"Prepared {args.count} display-only fixtures in {args.root}")
    print("RPX SHA-256", hashlib.sha256(args.rpx.read_bytes()).hexdigest())


def verify(args):
    portable = args.root / "portable"
    log = (portable / "log.txt").read_text(errors="replace")
    if re.search(r"Error: signal|Crashlog|Unhandled exception", log, re.I):
        raise ValueError("Cemu reported a crash")
    expected = (
        "Loaded module 'men'", "CPU-Mode: 1 (gameprofile)", "Starting launchiine",
        f"Theme: {args.theme}", f"Last title: {FIRST + args.count - 1:016X}",
    )
    for message in expected:
        if message not in log:
            raise ValueError("Missing startup evidence for " + message)
    music, effects = AUDIO_MODES[args.audio]
    for message, enabled in (("Audio disabled at startup", not (music or effects)),
                             ("Audio callback active", music or effects),
                             ("Music: built-in bgMusic.ogg", music),
                             ("Sounds: 0 of 8 from the SD card", effects)):
        if (message in log) != enabled:
            raise ValueError(f"Audio mode {args.audio} disagrees with log evidence for {message}")
    scans = re.findall(r"Scan (\d+) at \d+ ms: .*? (\d+) new menu entries, failed=(\d+)", log)
    if len(scans) < 3 or any(int(number) != i or int(error) or int(new) != (args.count if i == 1 else 0)
                            for i, (number, new, error) in enumerate(scans, 1)):
        raise ValueError("Expected three or more successful scans without duplicate entries")
    counts = re.findall(r"MCP_TitleList: (\d+) titles total, (\d+) for the menu, (\d+) homebrew", log)
    if counts != [(str(args.count + 1), str(args.count), "0")] * len(scans):
        raise ValueError("Menu title count changed or incomplete scan")
    if any(error in log for error in ("unsupported or broken icon", "no icon file", "creating the texture failed")):
        raise ValueError("One or more icons could not load")
    prefs = portable / "sdcard/wiiu/launchiine"
    names = (prefs / "names.txt").read_text().splitlines()
    expected_names = {
        f"{FIRST + i - 1:016X}\tFixture {i:03d}\tFixture {i:03d}\tWUP-P-Z{i:03d}"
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
    print(f"Launchiine audio startup matched {args.audio}. Audible output was not measured.")
    print(f"Confirm Fixture {args.count:03d} on page {(args.count + 14) // 15} and on the TV view.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("prepare", "verify"))
    parser.add_argument("root", type=Path, help="New directory for an isolated Cemu test")
    parser.add_argument("--rpx", type=Path, default=Path("men.rpx"))
    parser.add_argument("--theme", choices=("light", "dark", "midnight", "retro90s"), default="midnight")
    parser.add_argument("--audio", choices=AUDIO_MODES, default="off",
                        help="Exercise launcher audio at startup with host output muted (default off)")
    parser.add_argument("--count", type=int, default=317)
    options = parser.parse_args()
    if not 1 <= options.count <= 999:
        parser.error("Count must be 1–999 for the three-digit icons")
    try:
        (prepare if options.action == "prepare" else verify)(options)
    except (OSError, ValueError) as exc:
        sys.exit(str(exc))
