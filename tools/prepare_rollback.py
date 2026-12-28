#!/usr/bin/env python3
"""Prepare a matched Launchiine rollback pair from a trusted local ZIP, offline."""
import argparse
import hashlib
import os
from pathlib import Path
import re
import stat
import sys
import zipfile
import zlib

import prepare_update as update


def local_archive(path):
    path = path.absolute()
    if not path.name or ".." in path.parts or path.anchor.startswith(("//", "\\\\")):
        raise ValueError("Choose a direct local path without parent traversal")
    # Reject common device and removable-media roots before inspecting entries.
    # Walk components individually so a link to a mounted card is never followed.
    current = Path(path.anchor)
    excluded = {"/volumes", "/system/volumes", "/media", "/run/media", "/mnt",
                "/dev", "/proc", "/sys", "/net", "/network"}
    for part in path.parts[1:]:
        current /= part
        if current.as_posix().lower() in excluded:
            raise ValueError("Keep the ZIP on the computer, away from mounted devices")
        info = current.lstat()
        if stat.S_ISLNK(info.st_mode):
            raise ValueError("Choose a local path without symlinks")
    if not stat.S_ISREG(info.st_mode) or not 0 < info.st_size <= update.MAX_ARCHIVE:
        raise ValueError("Expected a regular local release ZIP up to 20 MiB")
    return path


def prepare(version, archive, expected):
    if not update.TAG.fullmatch(version) and not re.fullmatch(r"[0-9a-f]{7,40}", version):
        raise ValueError("Use a numeric release tag or 7 to 40 lowercase commit hex digits")
    if archive.name != f"launchiine-{version}.zip":
        raise ValueError("Archive filename must match the selected version")
    if not re.fullmatch(r"[0-9A-Fa-f]{64}", expected):
        raise ValueError("Supply the 64 hexadecimal digits of the trusted SHA-256")
    archive = local_archive(archive)
    with archive.open("rb") as stream:
        data = stream.read(update.MAX_ARCHIVE + 1)
    digest = hashlib.sha256(data).hexdigest()
    if len(data) > update.MAX_ARCHIVE or digest != expected.lower():
        raise ValueError("Archive size or SHA-256 mismatch")
    pair = update.read_pair(data)
    lines = [f"Launchiine rollback {version}", f"Source {archive.name}", f"ZIP SHA-256 {digest}", ""]
    for name, payload in pair.items():
        lines.append(f"{name}  {len(payload)} bytes  SHA-256 {hashlib.sha256(payload).hexdigest()}")
    lines += ["", "Keep both files together. Nothing has been installed.",
              "Power off before any manual recovery. Preserve the old pair and update directory.",
              "Check restore-men.txt and men.rpx.launchiine-off before enabling the helper.",
              "Follow docs/rollback.md. Restore the helper first and the menu last.",
              "Verified pair complete."]
    pair["receipt.txt"] = ("\n".join(lines) + "\n").encode("ascii")
    output = archive.parent / f"rollback-{version}"
    output.mkdir(mode=0o700, exist_ok=False)
    created = []
    try:
        # Only publish a complete receipt after rereading both binaries.
        for name, payload in pair.items():
            path = output / name
            with path.open("xb") as stream:
                created.append(path)
                if stream.write(payload) != len(payload):
                    raise OSError("Short write during rollback preparation")
                stream.flush()
                os.fsync(stream.fileno())
            with path.open("rb") as stream:
                if stream.read(len(payload) + 1) != payload:
                    raise OSError("Rollback verification failed")
    except BaseException:
        for path in reversed(created):
            path.unlink(missing_ok=True)
        output.rmdir()
        raise
    return output


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("version", help="Numeric tag like v1.2.3 or local commit like 12ab345")
    parser.add_argument("archive", type=Path, help="Local launchiine-<version>.zip on this computer")
    parser.add_argument("--sha256", required=True, help="Trusted archive SHA-256 recorded for that version")
    args = parser.parse_args()
    try:
        dest = prepare(args.version, args.archive, args.sha256)
    except (OSError, ValueError, RuntimeError, zipfile.BadZipFile, zlib.error) as exc:
        sys.exit(f"Unable to prepare rollback. {exc}")
    print(f"Verified {args.version} in {dest}. Read receipt.txt and docs/rollback.md. Nothing was installed.")
