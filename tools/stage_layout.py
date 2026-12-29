#!/usr/bin/env python3
"""Seed a private, unpacked Launchiine release on this computer. Never deploy to an SD card."""
import argparse
from contextlib import ExitStack
import os
from pathlib import Path
import re
import stat
import sys

from prepare_update import FILES


# QuickSettings::encode with just ultraFast changed. Leave personal settings alone.
FAST = (b"quick-v4\nlayout=classic\nfirst=favorites\nfast=1\nhints=auto\n"
        b"music=1\neffects=1\nmotion=1\nhistory=1\nend\n")
MAX_LAYOUT = 1024 * 1024
BLOCKED = {"/volumes", "/system/volumes", "/media", "/run/media", "/mnt",
           "/dev", "/proc", "/sys", "/net", "/network"}


def validate_layout(data):
    """Accept the Mac organizer's folder, base title assignment and color records."""
    if not 0 < len(data) <= MAX_LAYOUT or not data.endswith(b"\n"):
        raise ValueError("Expected a complete folder export up to 1 MiB")
    folders, titles, assigned, colors = set(), set(), set(), set()
    for number, line in enumerate(data.decode("utf-8").replace("\r\n", "\n")[:-1].split("\n"), 1):
        fields = line.split("\t")
        if len(fields) == 3 and fields[1].isascii():
            kind, key, value = fields
            key = key.upper()
            if kind == "folder" and re.fullmatch(r"FFFF0001[0-9A-F]{8}", key):
                if key not in folders and value.strip() and len(value) <= 32 and value.isprintable():
                    folders.add(key)
                    continue
            if kind == "move" and re.fullmatch(r"0005000[02][0-9A-F]{8}", key):
                if key not in titles and value.isascii():
                    titles.add(key)
                    assigned.add(value.upper())
                    continue
            if kind == "color" and re.fullmatch(r"[0-9A-Fa-f]{6}", value) and key not in colors:
                colors.add(key)
                continue
        raise ValueError(f"Invalid or duplicate folder record on line {number}")
    if not folders or assigned != folders or not colors <= folders:
        raise ValueError("Each folder must contain titles and all references must resolve")
    return len(folders), len(titles)


def local_directory(stack, directory):
    """Pin each directory without following links, including during output creation."""
    path = Path(directory).absolute()
    if path.anchor != "/" or ".." in path.parts or any(
            item.as_posix().casefold() in BLOCKED for item in (path, *path.parents)):
        raise ValueError("Use a direct local path away from mounted devices")
    # On macOS the writable data volume may have a different device from /.
    devices = {os.stat("/").st_dev}
    if sys.platform == "darwin":
        devices.add(os.stat("/Users").st_dev)
    fd = None
    for component in path.parts:
        fd = os.open(component, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW, dir_fd=fd)
        stack.callback(os.close, fd)
        if os.fstat(fd).st_dev not in devices:
            raise ValueError("Use the computer's internal disk for staging")
    return fd


def read_local(path, maximum, header=False):
    with ExitStack() as stack:
        parent = local_directory(stack, path.parent)
        fd = os.open(path.name, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK, dir_fd=parent)
        with os.fdopen(fd, "rb") as stream:
            info = os.fstat(fd)
            if not stat.S_ISREG(info.st_mode) or not 0 < info.st_size <= maximum:
                raise ValueError("Expected a regular local file within the size limit")
            if header:
                # Check the release tree shape. Trust and version come from release verification.
                prefix = stream.read(20)
                kind = b"PL" if path.suffix == ".wps" else b"\0\0"
                if (info.st_size < 1024 or prefix[:11] != b"\x7fELF\x01\x02\x01\xca\xfe" + kind
                        or prefix[16:20] != b"\xfe\x01\x00\x14"):
                    raise ValueError(f"Invalid release binary {path.name}")
                return
            data = stream.read(maximum + 1)
            if len(data) != info.st_size:
                raise OSError("Layout file changed during read")
            return data


def write_seeds(directory, seeds):
    created = {}
    try:
        for name, data in seeds.items():
            flags = os.O_RDWR | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW
            fd = os.open(name, flags, 0o600, dir_fd=directory)
            with os.fdopen(fd, "w+b") as stream:
                created[name] = os.fstat(fd)
                if stream.write(data) != len(data):
                    raise OSError("Short write during staging")
                stream.flush()
                os.fsync(fd)
                stream.seek(0)
                if stream.read(len(data) + 1) != data:
                    raise OSError("Staging verification failed")
    except BaseException:
        for name, original in created.items():
            try:
                current = os.stat(name, dir_fd=directory, follow_symlinks=False)
                if os.path.samestat(original, current):
                    os.unlink(name, dir_fd=directory)
            except FileNotFoundError:
                pass
        raise


def stage(release, folders=None, fast=False):
    if not folders and not fast:
        raise ValueError("Choose --folders, --fast or both")
    root = Path(release)
    for name, maximum in FILES:
        read_local(root / name, maximum, header=True)

    seeds = {}
    protected = []
    if folders:
        data = read_local(Path(folders), MAX_LAYOUT)
        validate_layout(data)
        seeds["folders.txt"] = data
        protected.extend(("folders.", "outsidefolders.", "grid-order."))
    if fast:
        seeds["quick-settings.txt"] = FAST
        protected.append("quick-settings.")

    with ExitStack() as stack:
        parent = local_directory(stack, root / "wiiu")
        try:
            os.mkdir("launchiine", 0o700, dir_fd=parent)
        except FileExistsError:
            pass
        directory = local_directory(stack, root / "wiiu" / "launchiine")
        for name in os.listdir(directory):
            if name.casefold().startswith(tuple(protected)):
                raise FileExistsError("Existing preferences or recovery files found. Keep them unchanged.")
        write_seeds(directory, seeds)
    return tuple(seeds)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("release", type=Path, help="Local directory containing the release's wiiu folder")
    parser.add_argument("--folders", type=Path, help="Local folders.txt from the folder organizer")
    parser.add_argument("--fast", action="store_true", help="Start the shared Classic layout in Ultra-fast mode")
    args = parser.parse_args()
    try:
        names = stage(args.release, args.folders, args.fast)
    except (ValueError, OSError) as exc:
        sys.exit(f"Unable to stage layout. {exc}")
    print(f"Verified {', '.join(names)} in the local release. Nothing was installed.")
    print("When deploying, preserve existing settings, folder assignments and recovery files.")
