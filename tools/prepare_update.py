#!/usr/bin/env python3
"""Verify a tagged Launchiine release on a computer and stage a matched pair."""
import argparse
import hashlib
from http.client import HTTPException
import io
import json
from pathlib import Path
import re
import stat
import sys
from urllib.error import HTTPError
from urllib.parse import urlsplit
from urllib.request import HTTPRedirectHandler, Request, build_opener
import zipfile
import zlib

REPO = "Victor-Villacis/launchiine"
API = f"https://api.github.com/repos/{REPO}/releases/tags/"
DOWNLOAD = f"https://github.com/{REPO}/releases/download/"
ASSET_HOSTS = {"release-assets.githubusercontent.com", "objects.githubusercontent.com",
               "github-releases.githubusercontent.com"}
COMPONENT = r"(?:0|[1-9][0-9]{0,4})"
TAG = re.compile(rf"v{COMPONENT}\.{COMPONENT}\.{COMPONENT}")
MAX_METADATA = 1024 * 1024
MAX_ARCHIVE = 20 * 1024 * 1024
PREFIX = "wiiu/environments/aroma/"
FILES = ((PREFIX + "men.rpx", 16 * 1024 * 1024),
         (PREFIX + "plugins/launchiine_helper.wps", 2 * 1024 * 1024))
DIRECTORIES = {"wiiu/", "wiiu/environments/", PREFIX, PREFIX + "plugins/"}


class NoRedirect(HTTPRedirectHandler):
    def redirect_request(self, *args):
        return None  # Inspect each redirect before reading any response body.


def download(url, limit):
    opener = build_opener(NoRedirect())
    allow_assets = url.startswith(DOWNLOAD)
    for _ in range(4):
        request = Request(url, headers={"User-Agent": "Launchiine-release-stager",
                                        "Accept-Encoding": "identity"})
        try:
            response = opener.open(request, timeout=20)
        except HTTPError as error:
            error.close()
            if error.code not in (301, 302, 303, 307, 308):
                raise
            url = error.headers.get("Location", "")
            dest = urlsplit(url)
            if (not allow_assets or dest.scheme != "https"
                    or dest.netloc not in ASSET_HOSTS or dest.fragment):
                raise ValueError("Unexpected release redirect")
            continue
        with response:
            size = response.headers.get("Content-Length")
            if response.status != 200 or (size is not None and not 0 < int(size) <= limit):
                raise ValueError("Unexpected HTTP response or release size")
            data = response.read(limit + 1)
            if not data or len(data) > limit or (size is not None and len(data) != int(size)):
                raise ValueError("Incomplete or oversized download")
            return data
    raise ValueError("Too many release redirects")


def fetch_release(tag):
    if not TAG.fullmatch(tag):
        raise ValueError("Supply a numeric release tag like v1.2.3")
    release = json.loads(download(API + tag, MAX_METADATA))
    if (not isinstance(release, dict) or release.get("tag_name") != tag
            or release.get("draft") is not False or not isinstance(release.get("assets"), list)):
        raise ValueError("Expected the requested published GitHub release")
    name = f"launchiine-{tag}.zip"
    matches = [a for a in release["assets"] if isinstance(a, dict) and a.get("name") == name]
    if len(matches) != 1:
        raise ValueError("Missing or duplicate release ZIP")
    asset = matches[0]
    url = f"{DOWNLOAD}{tag}/{name}"
    size, digest = asset.get("size"), asset.get("digest")
    if (asset.get("state") != "uploaded" or asset.get("browser_download_url") != url
            or type(size) is not int or not 0 < size <= MAX_ARCHIVE
            or not isinstance(digest, str) or not re.fullmatch(r"sha256:[0-9a-f]{64}", digest)):
        raise ValueError("GitHub asset location, status, size or SHA-256 unavailable")
    data = download(url, size)
    if len(data) != size or "sha256:" + hashlib.sha256(data).hexdigest() != digest:
        raise ValueError("Release ZIP size or SHA-256 mismatch")
    return data


def read_pair(data):
    # Never extract member-supplied paths. GitHub release ZIPs may include
    # directory entries for the four ancestors of the two binaries.
    result = {}
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        seen = set()
        for info in archive.infolist():
            path = info.filename
            kind = stat.S_IFMT(info.external_attr >> 16)
            if (path in seen or path != info.orig_filename or info.flag_bits & 1
                    or info.compress_type not in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED)):
                raise ValueError("Duplicate or unsupported ZIP entry")
            seen.add(path)
            if path in DIRECTORIES and not info.file_size and kind in (0, stat.S_IFDIR):
                continue
            if path not in dict(FILES) or kind not in (0, stat.S_IFREG):
                raise ValueError("Unexpected release ZIP entry")
        for path, maximum in FILES:
            if path not in seen or not 1024 <= archive.getinfo(path).file_size <= maximum:
                raise ValueError("Missing or invalid release binary size")
            with archive.open(path) as member:
                payload = member.read(maximum + 1)
            kind_bytes = b"PL" if path.endswith(".wps") else b"\0\0"
            if (len(payload) != archive.getinfo(path).file_size
                    or payload[:9] != b"\x7fELF\x01\x02\x01\xca\xfe"
                    or payload[9:11] != kind_bytes or payload[16:20] != b"\xfe\x01\x00\x14"):
                raise ValueError("Invalid Wii U release binary")
            result[Path(path).name] = payload
    return result


def prepare(tag, output):
    if output.exists() or output.is_symlink() or not output.parent.is_dir():
        raise ValueError("Choose a new output folder in an existing directory")
    pair = read_pair(fetch_release(tag))
    lines = ["launchiine-v1", tag]
    for data in pair.values():
        lines.append(f"{len(data)} {zlib.crc32(data):08x}")
    # Write the manifest last, after rereading both output files.
    pair["manifest.txt"] = ("\n".join(lines) + "\n").encode("ascii")
    output.mkdir(exist_ok=False)
    created = []
    try:
        for name, data in pair.items():
            path = output / name
            with path.open("xb") as stream:
                created.append(path)
                if stream.write(data) != len(data):
                    raise OSError("Short write while staging release")
            with path.open("rb") as stream:
                if stream.read(len(data) + 1) != data:
                    raise OSError("Release staging verification failed")
    except BaseException:
        for path in reversed(created):
            path.unlink(missing_ok=True)
        output.rmdir()
        raise


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tag", help="Published release tag such as v1.2.3")
    parser.add_argument("output", type=Path, help="New staging folder on this computer")
    args = parser.parse_args()
    try:
        prepare(args.tag, args.output)
    except (OSError, HTTPException, ValueError, RuntimeError, zipfile.BadZipFile, zlib.error) as exc:
        sys.exit(f"Unable to prepare release. {exc}")
    print(f"Verified and staged {args.tag} in {args.output}. Nothing was installed.")
