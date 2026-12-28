"""Isolated release metadata, transport and ZIP staging checks. No network."""
import hashlib
import io
import json
from pathlib import Path
import stat
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
from urllib.error import HTTPError
import warnings
import zipfile
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import prepare_update as update

TAG = "v1.2.3"
NAME = "launchiine-v1.2.3.zip"
URL = update.DOWNLOAD + TAG + "/" + NAME
MENU, PLUGIN = (path for path, _ in update.FILES)
HEADER = b"\x7fELF\x01\x02\x01\xca\xfe"
RPX = HEADER + bytes(7) + b"\xfe\x01\x00\x14" + bytes(1004)
WPS = HEADER + b"PL" + RPX[11:] + bytes(37)


def archive(entries):
    data = io.BytesIO()
    with zipfile.ZipFile(data, "w", zipfile.ZIP_DEFLATED) as output, warnings.catch_warnings():
        warnings.filterwarnings("ignore", message="Duplicate name:")
        for name, payload in entries:
            output.writestr(name, payload)
    return data.getvalue()


class PrepareUpdate(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.target = Path(temp.name) / "new"
        self.data = archive([(p, b"") for p in update.DIRECTORIES] + [(PLUGIN, WPS), (MENU, RPX)])
        self.asset = dict(state="uploaded", name=NAME, browser_download_url=URL,
                          size=len(self.data), digest="sha256:" + hashlib.sha256(self.data).hexdigest())
        self.release = dict(tag_name=TAG, draft=False, prerelease=True, assets=[self.asset])

    def run_fake(self):
        def fetch(url, limit):
            if url == update.API + TAG:
                self.assertEqual(limit, update.MAX_METADATA)
                return json.dumps(self.release).encode()
            self.assertEqual((url, limit), (URL, self.asset["size"]))
            return self.data
        with patch.object(update, "download", side_effect=fetch):
            update.prepare(TAG, self.target)

    def test_matched_pair_manifest_and_no_overwrite(self):
        self.run_fake()
        expected = f"launchiine-v1\n{TAG}\n1024 {zlib.crc32(RPX):08x}\n1061 {zlib.crc32(WPS):08x}\n"
        self.assertEqual({p.name: p.read_bytes() for p in self.target.iterdir()},
                         {"men.rpx": RPX, "launchiine_helper.wps": WPS, "manifest.txt": expected.encode()})
        with patch.object(update, "download") as download, self.assertRaises(ValueError):
            update.prepare(TAG, self.target)
        download.assert_not_called()

    def test_tags_and_metadata(self):
        with patch.object(update, "download") as download:
            for tag in ("v0.1", "v-1.2.3", "v1.2.3-beta", "v1.02.3", "v1.2.3\n", "v1.2.3/foo"):
                with self.assertRaises(ValueError):
                    update.prepare(tag, self.target)
            download.assert_not_called()
        for bad in (dict(draft=True), dict(tag_name="v0.3.1"), dict(assets=[]),
                    dict(assets=[self.asset, self.asset])):
            with patch.dict(self.release, bad), self.assertRaises(ValueError):
                self.run_fake()
        for bad in (dict(digest=None), dict(digest="sha256:" + "0" * 64), dict(state="new"),
                    dict(browser_download_url="https://example.org/game.zip"),
                    dict(size=12), dict(size=True), dict(size=update.MAX_ARCHIVE + 1)):
            with patch.dict(self.asset, bad), self.assertRaises(ValueError):
                self.run_fake()
        self.assertFalse(self.target.exists())

    def test_zip_rejects_malformed_or_unexpected_members_before_writing(self):
        symlink = zipfile.ZipInfo(MENU)
        symlink.external_attr = (stat.S_IFLNK | 0o777) << 16
        pair = [(MENU, RPX), (PLUGIN, WPS)]
        for bad in (pair[:-1], pair + [pair[0]], pair + [("../outside", b"escape")],
                    [(symlink, RPX), pair[1]], [(MENU, RPX[:-1]), pair[1]],
                    [(MENU, bytes(1024)), pair[1]], [(MENU, WPS), (PLUGIN, RPX)],
                    [pair[0], (PLUGIN, WPS + bytes(2 * 1024 * 1024))]):
            with patch.object(update, "fetch_release", return_value=archive(bad)), self.assertRaises(ValueError):
                update.prepare(TAG, self.target)
            self.assertFalse(self.target.exists())
        self.assertFalse((self.target.parent / "outside").exists())

    def test_cleanup_on_output_failure(self):
        original = Path.open
        def fail(path, *args, **kwargs):
            if path.name == "manifest.txt":
                raise OSError("Simulated full disk")
            return original(path, *args, **kwargs)
        with patch.object(Path, "open", fail), self.assertRaises(OSError):
            self.run_fake()
        self.assertFalse(self.target.exists())

    def test_https_asset_redirects_and_stream_bounds(self):
        def redirect(location):
            return HTTPError(URL, 302, "", {"Location": location}, io.BytesIO())
        def body():
            response = io.BytesIO(b"1234")
            response.status, response.headers = 200, {}
            return response
        allowed = "https://release-assets.githubusercontent.com/asset"
        with patch.object(update, "build_opener") as opener:
            load = opener.return_value.open
            load.side_effect = [redirect(allowed), body()]
            self.assertEqual(update.download(URL, 4), b"1234")
            for url, target in ((update.API + TAG, allowed), (URL, "http://objects.githubusercontent.com/"),
                                (URL, allowed.replace(".com", ".com.evil")), (URL, "file:///test")):
                load.side_effect = [redirect(target)]
                with self.assertRaises(ValueError):
                    update.download(url, 4)
            load.side_effect = [body()]
            with self.assertRaises(ValueError):
                update.download(URL, 3)


if __name__ == "__main__":
    unittest.main()
