#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Make an SD-card provisioning file from an experimentally registered item.

The input is esp32-findmy-integration's private tracker.private.json, next to
its registration.json journal. The output omits the location-decryption private
key but contains a rolling secret and must still be kept private.
"""
import argparse
import hashlib
import json
import os
import struct
import sys
import time
from datetime import datetime
from pathlib import Path

try:
    from cryptography.hazmat.primitives.asymmetric import ec
    from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat
except ImportError:
    sys.exit("Install cryptography first: python -m pip install cryptography")


def make_file(tracker, journal, now):
    if not isinstance(tracker, dict) or not isinstance(journal, dict):
        raise ValueError("The tracker or registration journal has an invalid format.")
    if tracker.get("type") != "accessory":
        raise ValueError("The tracker file is not an accessory.")
    if (journal.get("status") != "created_verified" or
            tracker.get("identifier") not in journal.get("ids", [])):
        raise ValueError("The matching account registration has not been verified.")
    try:
        master = bytes.fromhex(tracker["master_key"])
        seed = bytes.fromhex(tracker["skn"])
        paired = datetime.fromisoformat(tracker["paired_at"])
    except (KeyError, TypeError, ValueError):
        raise ValueError("The tracker file is missing valid key or time data.") from None
    if len(master) != 28 or len(seed) != 32 or not any(seed) or paired.tzinfo is None:
        raise ValueError("The tracker key or pairing time has an invalid format.")
    paired_at = int(paired.timestamp())
    if not 1577836800 <= paired_at <= now <= 0xffffffff:
        raise ValueError("Check the computer clock and tracker pairing time.")
    try:
        private = ec.derive_private_key(int.from_bytes(master, "big"), ec.SECP224R1())
        point = private.public_key().public_bytes(Encoding.X962, PublicFormat.UncompressedPoint)
    except ValueError:
        raise ValueError("The tracker master key is invalid.") from None
    index = (now - paired_at) // 900
    if index > 0xffffffff:
        raise ValueError("The tracker pairing time is outside the supported range.")
    for _ in range(index):
        seed = hashlib.sha256(seed + b"\0\0\0\1update").digest()
    body = b"WFM1" + struct.pack(">II", paired_at, index) + point + seed
    return body + hashlib.sha256(body).digest()[:8], index


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tracker", type=Path, help="registered tracker.private.json")
    parser.add_argument("output", type=Path, help="new findmy.wdb file on the SD card")
    args = parser.parse_args()
    try:
        tracker = json.loads(args.tracker.read_text(encoding="utf-8"))
        journal = json.loads((args.tracker.parent / "registration.json").read_text(encoding="utf-8"))
        data, index = make_file(tracker, journal, int(time.time()))
        fd = os.open(args.output, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        with os.fdopen(fd, "wb") as out:
            out.write(data)
    except FileExistsError:
        sys.exit("Output already exists; choose a new file. Nothing was overwritten.")
    except (OSError, ValueError, TypeError, json.JSONDecodeError) as error:
        sys.exit("Could not create provisioning file: " + str(error))
    print("Provisioning file created; current key period:", index)
    print("Import it on the device and protect or remove the SD-card copy.")


if __name__ == "__main__":
    main()
