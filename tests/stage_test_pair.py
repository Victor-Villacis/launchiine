"""Pass a staged release to the production update dialog in an isolated host test."""
import io
from pathlib import Path
import sys
from unittest.mock import patch
import zipfile

from test_prepare_update import update, RPX, WPS, TAG


def main():
    scratch = Path(sys.argv[1])
    paths = [Path(arg) for arg in sys.argv[2:]]
    if len(paths) == 1:
        # Check the exact ZIP that the release job will publish.
        data = paths[0].read_bytes()
        tag = paths[0].stem.removeprefix("launchiine-")
        if not update.TAG.fullmatch(tag):
            raise ValueError("Expected a numeric release tag in the ZIP filename")
    else:
        if len(paths) not in (0, 2):
            raise ValueError("Expected a release ZIP or both build artifacts")
        tag = TAG
        # Include large, non-aligned files in ordinary host runs.
        blobs = [p.read_bytes() for p in paths] or [RPX + bytes(131073), WPS + bytes(16387)]
        buf = io.BytesIO()
        with zipfile.ZipFile(buf, "w", zipfile.ZIP_DEFLATED) as package:
            for (name, _), blob in zip(update.FILES, blobs):
                package.writestr(name, blob)
        data = buf.getvalue()

    if not 0 < len(data) <= update.MAX_ARCHIVE:
        raise ValueError("Package outside updater limits")
    virtual = scratch / "fs:/vol/external01/wiiu/launchiine"
    virtual.mkdir(parents=True, exist_ok=False)
    # Only the network fetch is replaced. Staging, manifest generation,
    # confirmation, verification and installation all use production code.
    with patch.object(update, "fetch_release", return_value=data):
        update.prepare(tag, virtual / "update")
    (scratch / "expected-tag").write_text(tag)


if __name__ == "__main__":
    main()
