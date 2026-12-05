# SPDX-License-Identifier: GPL-3.0-or-later
"""Check the native registration export without an Apple account."""
import hashlib
import importlib.util
import json
import subprocess
import sys
import tempfile
from datetime import datetime, timezone
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[1] / "scripts" / "findmy_native_export.py"
spec = importlib.util.spec_from_file_location("findmy_native_export", SCRIPT)
export = importlib.util.module_from_spec(spec)
spec.loader.exec_module(export)


def test_export():
    private = (0x123456789ABCDEF00112233445566778899AABBCCDDEEFF).to_bytes(28, "big")
    tracker = {
        "type": "accessory", "identifier": "test-item", "master_key": private.hex(),
        "skn": bytes(range(32)).hex(),
        "paired_at": datetime.fromtimestamp(1700000000, timezone.utc).isoformat(),
    }
    journal = {"status": "created_verified", "ids": ["test-item", "test-name"]}
    blob, index = export.make_file(tracker, journal, 1700001800)
    assert len(blob) == 109 and index == 2 and blob[:4] == b"WFM1"
    assert blob[12:69].hex() == (
        "0422934cf40242b419c1b96193b0c32762616607c561192ae552544eb9"
        "2cf22f4f214ad541bd061e0dd360b7c9c924d784b56cdd2a832f260d"
    )
    assert blob[69:101].hex() == "c168863ff66bb923146220018a6a6f619011896d9dc7c2871fd152ae17a98d63"
    assert blob[101:] == hashlib.sha256(blob[:101]).digest()[:8]
    assert private not in blob
    for invalid in ({"status": "prepared", "ids": ["test-item"]},
                    {"status": "created_verified", "ids": ["other"]}):
        try:
            export.make_file(tracker, invalid, 1700001800)
            raise AssertionError("Unverified registration accepted")
        except ValueError:
            pass
    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory)
        (path / "tracker.private.json").write_text(json.dumps(tracker), encoding="utf-8")
        (path / "registration.json").write_text(json.dumps(journal), encoding="utf-8")
        target = path / "findmy.wdb"
        command = [sys.executable, str(SCRIPT), str(path / "tracker.private.json"), str(target)]
        result = subprocess.run(command, capture_output=True, text=True, check=True)
        assert tracker["master_key"] not in result.stdout and tracker["skn"] not in result.stdout
        first = target.read_bytes()
        again = subprocess.run(command, capture_output=True, text=True)
        assert again.returncode != 0 and target.read_bytes() == first


if __name__ == "__main__":
    test_export()
    print("Find My native export tests passed")
