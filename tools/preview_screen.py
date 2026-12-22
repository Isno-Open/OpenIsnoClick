#!/usr/bin/env python3
"""Montre un écran YAML sans boîtier : le moteur du firmware (oic_view.c), compilé ici, le dessine dans un PNG.

    python3 tools/preview_screen.py <sortie.png> <entities.yaml> <carte.json> <valeurs.yaml> <ecran.yaml> [--zoom 6]

valeurs.yaml donne à chaque entité une valeur (un nombre, un texte, ou le mot d'une enum ou d'un binaire) ; pour une
courbe, une liste, de la plus ancienne à la plus récente. Une entité absente n'a pas de valeur. Demande un compilateur C.
"""
import argparse
import ctypes as c
import functools
import os
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import gen_click as g  # noqa: E402
import gen_screen as s  # noqa: E402

SRC = g.ROOT / "openisnoclick" / "src"
TEXT_MAX = 64      # OIC_VIEW_TEXT_MAX
TICK_MS = 500      # OIC_VIEW_TICK_MS


class Value(c.Structure):
    _fields_ = [("number", c.c_float), ("text", c.c_char * TEXT_MAX)]


class Screen(c.Structure):
    _fields_ = [("name", c.c_char_p), ("width", c.c_uint16), ("height", c.c_uint16), ("widgets", c.c_void_p), ("count", c.c_size_t)]


CC = (os.environ.get("CC", "cc"), "-std=gnu17", "-Wall", "-Wextra", "-Werror", "-fPIC", "-I", str(g.ROOT / "openisnoclick" / "include"), "-I", str(g.ROOT / "plugin"), "-I", str(SRC))
SOURCE = c.CFUNCTYPE(c.c_bool, c.c_char_p, c.POINTER(Value), c.c_void_p)


@functools.lru_cache
def engine_objects(source, flags):
    """Le moteur compilé, une fois par programme : seuls les écrans changent d'un appel à l'autre."""
    d = tempfile.TemporaryDirectory()
    objects = []
    for path in (Path(source) / "oic_view.c", SRC / "oic_font.c"):
        objects.append(str(Path(d.name) / (path.stem + ".o")))
        subprocess.run([*CC, *flags, "-c", str(path), "-o", objects[-1]], check=True)
    return d, objects


class Engine:
    """Le moteur, avec les écrans donnés. `source` : le dossier d'oic_view.c, que les témoins de mutation remplacent."""

    def __init__(self, screens, entities, voc, source=SRC, flags=("-O1",)):
        self.entities = {e["name"]: e for e in entities}
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / "screens.c").write_text(s.generate(screens, entities, voc), encoding="utf-8")
            lib = Path(d) / "view.so"
            subprocess.run([*CC, *flags, "-shared", str(Path(d) / "screens.c"), *engine_objects(source, flags)[1], "-lm", "-o", str(lib)], check=True)
            self.lib = c.CDLL(str(lib))
        self.lib.oic_view_new.restype = c.c_void_p
        self.screens = {x.name.decode(): x for x in (Screen * len(screens)).in_dll(self.lib, "OIC_SCREENS")}

    def view(self, name):
        return View(self, self.screens[name])


class View:
    def __init__(self, engine, screen):
        self.engine, self.screen = engine, screen
        self.ptr = c.c_void_p(engine.lib.oic_view_new(c.byref(screen)))

    def update(self, values, now_ms):
        def source(name, out, _ctx):
            name = name.decode()
            value = values.get(name)
            if value is None:
                return False
            words = s.ranks(self.engine.entities[name])
            if words and isinstance(value, str):
                value = words.index(value)
            if isinstance(value, str):
                out.contents.text = value.encode()[:TEXT_MAX - 1]
            else:
                out.contents.number = value
            return True
        self.engine.lib.oic_view_update(self.ptr, SOURCE(source), None, c.c_uint32(now_ms))

    def render(self, rows=8):
        """L'image entière, assemblée de bandes de `rows` rangées : une liste de rangées de couleurs RGB565."""
        w, h, image = self.screen.width, self.screen.height, []
        for y in range(0, h, rows):
            n = min(rows, h - y)
            band = c.create_string_buffer(2 * w * n)
            self.engine.lib.oic_view_render(self.ptr, c.c_uint16(y), c.c_uint16(n), band)
            px = struct.unpack(">%dH" % (w * n), band.raw)
            image += [px[i * w:(i + 1) * w] for i in range(n)]
        return image


def png(image, zoom):
    rows = []
    for row in image:
        line = b"".join(bytes(((p >> 11) * 255 // 31, (p >> 5 & 63) * 255 // 63, (p & 31) * 255 // 31)) * zoom for p in row)
        rows += [b"\0" + line] * zoom
    chunk = lambda tag, data: struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))
    size = struct.pack(">IIBBBBB", len(image[0]) * zoom, len(image) * zoom, 8, 2, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", size) + chunk(b"IDAT", zlib.compress(b"".join(rows))) + chunk(b"IEND", b"")


def play(view, screen, values):
    """Rejoue les listes, une valeur par colonne de sa courbe, puis montre le dernier instant."""
    column = {i["entity"]: s.column_ms(i) for i in screen["items"] if i["type"] == s.GRAPH}
    period = {k: column.get(k, TICK_MS) for k, v in values.items() if isinstance(v, list)}
    end = max([(len(values[k]) - 1) * ms for k, ms in period.items()] + [0])

    def at(k, now):
        if k not in period:
            return values[k]
        last = end // period[k]   # la courbe prend sa dernière colonne ici, et la dernière valeur avec
        rank = len(values[k]) - 1 - max(last - -(-now // period[k]), 0)
        return values[k][rank] if rank >= 0 else None

    for now in sorted({end}.union(*(range(0, end + 1, ms) for ms in period.values()))):
        view.update({k: at(k, now) for k in values}, now)


def value_errors(values, entities):
    """Une valeur d'exemple que l'entité ne peut pas avoir."""
    known, errors = {e["name"]: e for e in entities}, []
    for name, given in values.items():
        if name not in known:
            errors.append("entité inconnue « %s »" % name)
            continue
        words, text = s.ranks(known[name]), known[name]["kind"] in (g.KIND_TEXT, g.KIND_TIMESTAMP)
        for v in given if isinstance(given, list) else [given]:
            fits = v in words if words else isinstance(v, str) if text else isinstance(v, (int, float)) and not isinstance(v, bool)
            if v is not None and not fits:
                errors.append("%s ne vaut jamais « %s »" % (name, v))
    return errors


def main(argv):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for name in ("out", "entities", "board", "values", "screen"):
        p.add_argument(name)
    p.add_argument("--zoom", type=int, default=6)
    a = p.parse_args(argv)
    try:
        voc = g.vocabulary()
        entities = g.expand(g.load_entities(a.entities, voc)["provides"], g.read_board(a.board))
        screen, values = s.load_screen(a.screen, entities), g.read_yaml(a.values)
        errors = value_errors(values, entities)
        if errors:
            raise g.Refused(["%s : %s" % (a.values, m) for m in errors])
    except g.Refused as r:
        print("\n".join("REFUSÉ " + m for m in r.errors), file=sys.stderr)
        return 1
    view = Engine([screen], entities, voc).view(screen["screen"])
    play(view, screen, values)
    Path(a.out).write_bytes(png(view.render(), a.zoom))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
