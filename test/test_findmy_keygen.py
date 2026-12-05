# SPDX-License-Identifier: GPL-3.0-or-later
"""Check key generation, Macless import shape and the no-overwrite guarantee."""
import base64
import hashlib
import importlib.util
import json
import subprocess
import sys
import tempfile
from pathlib import Path

from cryptography.hazmat.primitives.asymmetric import ec


def test_keygen():
    script = Path(__file__).resolve().parents[1] / "scripts" / "findmy_keygen.py"
    spec = importlib.util.spec_from_file_location("findmy_keygen", script)
    keygen = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(keygen)
    # Macless-Haystack's generator excludes a slash in this part of the hash.
    assert not keygen.usable_public_key(bytes([1]) * 28)
    assert keygen.usable_public_key(bytes([2]) * 28)
    with tempfile.TemporaryDirectory() as directory:
        output = Path(directory) / "pager.json"
        cmd = [sys.executable, str(script), str(output), "--name", "T-Pager"]
        result = subprocess.run(cmd, check=True, capture_output=True, text=True)
        public = base64.b64decode(result.stdout.splitlines()[0].split(": ", 1)[1], validate=True)
        data = json.loads(output.read_text(encoding="utf-8"))
        assert len(data) == 1 and data[0]["name"] == "T-Pager"
        assert data[0]["isActive"] and data[0]["additionalKeys"] == []
        private = base64.b64decode(data[0]["privateKey"], validate=True)
        assert len(private) == len(public) == 28
        assert b"/" not in base64.b64encode(hashlib.sha256(public).digest())[:7]
        assert data[0]["privateKey"] not in result.stdout
        point = ec.derive_private_key(int.from_bytes(private, "big"), ec.SECP224R1()).public_key().public_numbers()
        assert point.x.to_bytes(28, "big") == public
        old = output.read_bytes()
        again = subprocess.run(cmd, capture_output=True, text=True)
        assert again.returncode != 0 and output.read_bytes() == old


if __name__ == "__main__":
    test_keygen()
    print("Find My key generation tests passed")
