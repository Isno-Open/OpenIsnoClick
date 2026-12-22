"""La signature, le catalogue et les adresses partagées entre l'édition de liens et le firmware."""
import json
import re
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import build_plugin  # noqa: E402
import catalog  # noqa: E402
import gen_click as g  # noqa: E402
import sign_plugin  # noqa: E402


def image(click, body=b"\0" * 8):
    size = struct.calcsize(build_plugin.IMAGE_HEAD) + len(body)
    head = struct.pack(build_plugin.IMAGE_HEAD, 0x5043494F, 1, 9, size, 0, 0, 0, 0, 0, 0, click["id"].encode(), click["driver"]["version"].encode())
    return head + body


class Tools(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory()
        self.addCleanup(t.cleanup)
        self.dir = Path(t.name)
        self.key, self.pub = self.dir / "k.pem", self.dir / "p.pem"
        subprocess.run(["openssl", "ecparam", "-name", "prime256v1", "-genkey", "-noout", "-out", str(self.key)], check=True)
        subprocess.run(["openssl", "pkey", "-in", str(self.key), "-pubout", "-out", str(self.pub)], check=True)
        old, catalog.PUBLIC_KEY = catalog.PUBLIC_KEY, self.pub
        self.addCleanup(setattr, catalog, "PUBLIC_KEY", old)
        self.clicks = g.load_clicks(g.vocabulary())
        for c in self.clicks:
            (self.dir / (c["id"] + ".oicp")).write_bytes(image(c))

    def test_signature(self):
        # r ou s commence parfois par un octet nul, ou un bit haut : assez de tirages pour voir les deux.
        for i in range(60):
            data = b"pilote %d" % i
            signed = sign_plugin.sign(self.key, data)
            self.assertEqual(len(signed), len(data) + sign_plugin.SIGNATURE_LEN)
            self.assertTrue(sign_plugin.verify(self.pub, signed))
            self.assertFalse(sign_plugin.verify(self.pub, b"P" + signed[1:]))

    def test_first_publication_then_nothing_new(self):
        out = self.dir / "out"
        self.assertEqual(catalog.make(self.key, self.dir, out, {}), 0)
        doc = json.loads((out / "catalog.json").read_text())
        self.assertEqual([d["id"] for d in doc["drivers"]], [c["id"] for c in self.clicks])
        for d in doc["drivers"]:
            data = (out / d["file"]).read_bytes()
            self.assertEqual((len(data), catalog.digest(data)), (d["size"], d["sha256"]))
            self.assertTrue(sign_plugin.verify(self.pub, data))
        self.assertEqual(catalog.make(self.key, self.dir, self.dir / "out2", doc), catalog.NOTHING_NEW)

    def test_real_test_noted_later_is_published(self):
        self.assertEqual(catalog.make(self.key, self.dir, self.dir / "o", {}), 0)
        doc = json.loads((self.dir / "o" / "catalog.json").read_text())
        noted = [dict(c, tested_on="Super v1.1") for c in self.clicks]
        old, g.load_clicks = g.load_clicks, lambda voc: noted
        self.addCleanup(setattr, g, "load_clicks", old)
        self.assertEqual(catalog.make(self.key, self.dir, self.dir / "o2", doc), 0)
        again = json.loads((self.dir / "o2" / "catalog.json").read_text())
        self.assertEqual({d["tested_on"] for d in again["drivers"]}, {"Super v1.1"})
        self.assertEqual(catalog.make(self.key, self.dir, self.dir / "o3", again), catalog.NOTHING_NEW)

    def refused(self, needle, fn):
        with self.assertRaises(g.Refused) as ctx:
            fn()
        self.assertIn(needle, str(ctx.exception))

    def test_versions(self):
        published = {"drivers": catalog.collect(self.dir)}
        catalog.against_published(catalog.collect(self.dir), published)
        (self.dir / (self.clicks[0]["id"] + ".oicp")).write_bytes(image(self.clicks[0], b"\1" * 8))
        self.refused("monter `driver.version`", lambda: catalog.make(self.key, self.dir, self.dir / "o", published))
        major = catalog.numbers(self.clicks[0]["driver"]["version"])[0]
        published["drivers"][0]["version"] = "%d.9.10" % (major - 1)
        catalog.against_published(catalog.collect(self.dir), published)   # 1.0.0 est plus récent que 0.9.10
        published["drivers"][0]["version"] = "%d.0.0" % (major + 1)
        self.refused("plus ancienne", lambda: catalog.against_published(catalog.collect(self.dir), published))

    def test_wrong_key_and_wrong_image(self):
        catalog.PUBLIC_KEY = ROOT / "plugin" / "signing_key.pub.pem"
        self.refused("la clef de la CI", lambda: catalog.make(self.key, self.dir, self.dir / "o", {}))
        c = dict(self.clicks[0], driver=dict(self.clicks[0]["driver"], version="9.9.9"))
        (self.dir / (c["id"] + ".oicp")).write_bytes(image(c))
        self.refused("ne correspond pas", lambda: catalog.collect(self.dir))

    def test_pins_agree(self):
        h = (ROOT / "plugin" / "oic_plugin.h").read_text()
        enum = re.search(r"typedef enum \{([^}]*)\} oic_pin_t;", h).group(1)
        self.assertEqual([n.lower() for n in re.findall(r"OIC_PIN_(\w+)", enum)], [*g.PINS, "count"])

    def test_slug_length_agrees(self):
        h = (ROOT / "openisnoclick" / "include" / "oic_ha.h").read_text()
        self.assertEqual(int(re.search(r"#define OIC_SLUG_MAX\s+(\d+)", h).group(1)) - 1, g.SLUG_MAX)
        self.assertIn("char label[%d], label_en[%d]" % ((g.LABEL_MAX + 1,) * 2), h)

    def test_kinds_agree(self):
        """Python et C numérotent les natures d'entité pareil, et s'accordent sur celles qui se commandent."""
        h = (ROOT / "plugin" / "oic_types.h").read_text()
        names = [n.lower() for n in re.findall(r"OIC_KIND_(\w+)", re.search(r"typedef enum \{([^}]*)\} oic_kind_t;", h).group(1))]
        self.assertEqual(names, list(g.KINDS))
        self.assertEqual(set(names[names.index("switch"):]), g.ORDERS)

    def test_index_and_contract_agree(self):
        """Le firmware demande l'index de son contrat, sous le nom qu'on publie."""
        abi = re.search(r"#define OIC_PLUGIN_ABI\s+(\d+)u", (ROOT / "plugin" / "oic_plugin.h").read_text()).group(1)
        self.assertIn('INDEX_URL RELEASES "index-%s.txt"' % abi, (ROOT / "openisnoclick" / "src" / "oic_runtime.c").read_text())
        self.assertIn('HEAD "%s"' % catalog.INDEX_HEAD, (ROOT / "openisnoclick" / "src" / "oic_index.c").read_text())
        self.assertEqual(catalog.make(self.key, self.dir, self.dir / "o", {}), 0)
        lines = (self.dir / "o" / "index-1.txt").read_text().splitlines()   # le contrat que portent les images de l'essai
        self.assertEqual([l.split("|")[0] for l in lines[1:]], [c["id"] for c in self.clicks])
        for l in lines[1:]:
            self.assertEqual(int(l.split("|")[3]), (self.dir / "o" / (l.split("|")[0] + ".oicp")).stat().st_size)

    def test_addresses_agree(self):
        """plugin.ld et oic_plugin.h disent les mêmes adresses : deux fichiers, une seule vérité."""
        h = (ROOT / "plugin" / "oic_plugin.h").read_text()
        ld = (ROOT / "plugin" / "plugin.ld").read_text()
        define = lambda n: int(re.search(r"#define %s\s+(0x[0-9A-F]+)u" % n, h).group(1), 16)
        region = lambda n: re.search(r"^  %s .*ORIGIN = (0x[0-9A-F]+), LENGTH = (\d+)K" % n, ld, re.M).groups()
        for name, addr, size in (("rodata", "OIC_PLUGIN_DBUS", "OIC_PLUGIN_MAX_SIZE"), ("code", "OIC_PLUGIN_IBUS", "OIC_PLUGIN_MAX_SIZE"), ("ram", "OIC_PLUGIN_RAM", "OIC_PLUGIN_RAM_SIZE")):
            origin, length = region(name)
            self.assertEqual((int(origin, 16), int(length) * 1024), (define(addr), define(size)), name)
        self.assertEqual(set(re.findall(r"0x(?:3DF|43F)[0-9A-F]{5}", ld)), {"0x3DFC0000", "0x43FC0000"})
        self.assertIn("_image_size <= 0x%X" % (define("OIC_PLUGIN_MAX_SIZE") - sign_plugin.SIGNATURE_LEN), ld)


if __name__ == "__main__":
    unittest.main()
