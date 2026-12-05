#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Generate a Find My beacon key and a Macless-Haystack import file.

Requires the cryptography package. The output JSON contains a private key: the
public advertisement key is printed separately for entry on the radio.
"""
import argparse
import base64
import hashlib
import json
import os
import secrets
import sys

try:
    from cryptography.hazmat.primitives.asymmetric import ec
except ImportError:
    sys.exit("Install the cryptography package first: python -m pip install cryptography")


def usable_public_key(public):
    # The BLE controller rejects all-zero or all-one random address bits.
    if (public[0] & 0x3f, public[1:6]) in (
        (0, b"\0" * 5), (0x3f, b"\xff" * 5)
    ):
        return False
    # Match Macless-Haystack's generator, which excludes a slash in the first
    # seven characters of the Base64-encoded key hash.
    return b"/" not in base64.b64encode(hashlib.sha256(public).digest())[:7]


def generate_keypair():
    while True:
        private = ec.generate_private_key(ec.SECP224R1())
        public = private.public_key().public_numbers().x.to_bytes(28, "big")
        if usable_public_key(public):
            return private.private_numbers().private_value.to_bytes(28, "big"), public


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", help="new private JSON file to import into Macless-Haystack")
    parser.add_argument("--name", default="WadaMesh", help="device name in the location app")
    args = parser.parse_args()

    private, public = generate_keypair()
    device = [{
        "id": secrets.randbelow(10_000_000),
        "colorComponents": [0, 1, 0, 1],
        "name": args.name,
        "privateKey": base64.b64encode(private).decode("ascii"),
        "icon": "",
        "isActive": True,
        "additionalKeys": [],
    }]
    try:
        # Never replace an existing key. On POSIX, only the owner can read it;
        # Windows permissions follow the destination directory's access rules.
        fd = os.open(args.output, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        with os.fdopen(fd, "w", encoding="utf-8", newline="\n") as out:
            json.dump(device, out, ensure_ascii=False, indent=2)
            out.write("\n")
    except FileExistsError:
        sys.exit("Output already exists; choose a new file. Nothing was overwritten.")
    except OSError as error:
        sys.exit("Could not write output: " + str(error))

    print("Advertisement key: " + base64.b64encode(public).decode("ascii"))
    print("Import the private JSON into Macless-Haystack and keep it secure: " + args.output)


if __name__ == "__main__":
    main()
