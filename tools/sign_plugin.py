#!/usr/bin/env python3
"""Signe les pilotes, et donne la clef publique au firmware. S'appuie sur openssl.

    python3 tools/sign_plugin.py sign <clef-privee.pem> <pilote.oicp> <sortie.oicp>
    python3 tools/sign_plugin.py verify <clef-publique.pem> <pilote-signe.oicp>
    python3 tools/sign_plugin.py header <clef-publique.pem> <oic_key.h>

ECDSA P-256 sur le SHA-256 de l'image ; la signature (r puis s, 64 octets) suit l'image. La clef privée ne vit que
dans les secrets de la CI, réservée à la branche main ; plugin/signing_key.pub.pem est sa moitié publique.
"""
import subprocess
import sys
import tempfile
from pathlib import Path

SIGNATURE_LEN = 64
HALF = SIGNATURE_LEN // 2


def openssl(*args, data=None):
    return subprocess.run(["openssl", *map(str, args)], input=data, check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE).stdout


def der_to_raw(der):
    """SEQUENCE { INTEGER r, INTEGER s } vers r || s."""
    if der[0] != 0x30 or der[1] != len(der) - 2:
        raise ValueError("signature DER inattendue")
    at, out = 2, b""
    for _ in range(2):
        if der[at] != 0x02:
            raise ValueError("entier DER attendu")
        n = der[at + 1]
        out += der[at + 2:at + 2 + n].lstrip(b"\0").rjust(HALF, b"\0")
        at += 2 + n
    return out


def raw_to_der(raw):
    body = b""
    for half in (raw[:HALF], raw[HALF:]):
        v = half.lstrip(b"\0") or b"\0"
        v = b"\0" + v if v[0] & 0x80 else v
        body += bytes((0x02, len(v))) + v
    return bytes((0x30, len(body))) + body


def sign(key, image):
    return image + der_to_raw(openssl("dgst", "-sha256", "-sign", key, data=image))


def verify(public, signed):
    with tempfile.NamedTemporaryFile() as f:
        f.write(raw_to_der(signed[-SIGNATURE_LEN:]))
        f.flush()
        try:
            openssl("dgst", "-sha256", "-verify", public, "-signature", f.name, data=signed[:-SIGNATURE_LEN])
        except subprocess.CalledProcessError:
            return False
    return True


def header(public):
    point = openssl("pkey", "-pubin", "-in", public, "-outform", "DER")[-65:]   # 04 || X || Y, à la fin du DER
    if point[0] != 4:
        raise ValueError("clef P-256 non compressée attendue")
    rows = ["    " + ", ".join("0x%02X" % b for b in point[i:i + 16]) + "," for i in range(0, 65, 16)]
    return "/* ENGENDRÉ par tools/sign_plugin.py header. Ne pas modifier. */\n#pragma once\n#include <stdint.h>\nstatic const uint8_t OIC_PUBLIC_KEY[65] = {\n%s\n};\n" % "\n".join(rows)


def main(argv):
    if len(argv) == 4 and argv[0] == "sign":
        Path(argv[3]).write_bytes(sign(argv[1], Path(argv[2]).read_bytes()))
    elif len(argv) == 3 and argv[0] == "verify":
        if not verify(argv[1], Path(argv[2]).read_bytes()):
            print("REFUSÉ : signature invalide", file=sys.stderr)
            return 1
        print("signature valide")
    elif len(argv) == 3 and argv[0] == "header":
        Path(argv[2]).parent.mkdir(parents=True, exist_ok=True)
        Path(argv[2]).write_text(header(argv[1]), encoding="utf-8")
    else:
        print(__doc__, file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
