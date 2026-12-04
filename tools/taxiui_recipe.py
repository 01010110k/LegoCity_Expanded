"""taxiui_recipe.py - the recipe Setup uses to build Mods\\TaxiUI\\taxiui.dds on the player's PC (Notes 70, 0.1.3).

The Frantic Fares HUD atlas (World\\cut\\taxiui\\make_taxiui.py, Notes 79 sections 7 / 8) is made of the game's own
gui\\textures\\taxiui art, so it is never shipped. This writes `taxiui.recipe`: which stock archive entries to decode
(archive, file index, decoded size, MD5 of the decoded bytes), where each goes in the atlas, and the text masks of the
seven composed banners (our own text, rendered here in Segoe UI Bold exactly as make_taxiui.py renders it). Setup
(lcurel.h TaxiAtlas) decodes the textures from the player's GAME*.DAT and repeats make_taxiui.py's arithmetic in
doubles, so the result is the same file byte for byte; the recipe carries its SHA-256 and Setup checks it.

    python -I taxiui_recipe.py <game folder (read only)> <out taxiui.recipe> <reference taxiui.dds from make_taxiui.py>

Format (little-endian):
  "LCUTXU01"
  u32 atlasW, atlasH, tileW, tileH, cols, maxLevels
  u32 nSources; per: u16 len + archive name, u32 fileIndex, u32 rawSize, u8 md5[16], u16 len + engine path
  u32 nOps;     per: u8 kind (0 tile, 1 keyed title 1x2 tiles, 2 composed banner), u8 tile, u8 source, u8 mask
  u32 bandY0, bandY1, edgeA0, edgeA1, edgeB0, edgeB1, fillX0, fillX1; f64 ink, keyLo, keyRange
  u32 nMasks;   per: tileW * tileH bytes (text coverage, 0..255)
  u64 outSize; u8 outSha256[32]
"""
import os, sys, struct, hashlib, importlib.util

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLKIT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
from datindex import entries
from recipe_plan import key_md5

ARCHIVES = ["GAME.DAT"] + ["GAME%d.DAT" % i for i in range(9)]


def load_make_taxiui():
    p = os.path.join(TOOLKIT, "World", "cut", "taxiui", "make_taxiui.py")
    spec = importlib.util.spec_from_file_location("make_taxiui", p)
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def text_mask(mt, text):
    """make_taxiui.compose's text coverage, the same steps (Pillow, Segoe UI Bold, 4x, Lanczos)."""
    import numpy as np
    from PIL import Image, ImageDraw, ImageFont
    S = 4
    for size in range(36, 14, -1):
        f = ImageFont.truetype(mt.FONT, size * S)
        box = f.getbbox(text)
        if (box[2] - box[0]) <= 452 * S:
            break
    w, h = box[2] - box[0], box[3] - box[1]
    canvas = Image.new("L", (mt.TW * S, mt.TH * S), 0)
    d = ImageDraw.Draw(canvas)
    y0, y1 = mt.BAND
    cy = (y0 + y1) / 2.0 * S
    d.text(((mt.TW * S - w) / 2 - box[0], cy - h / 2 - box[1]), text, font=f, fill=255)
    return np.array(canvas.resize((mt.TW, mt.TH), Image.LANCZOS)).astype(np.uint8)


def main():
    game, out, ref = sys.argv[1:4]
    mt = load_make_taxiui()
    # where each texture is in the stock archives
    where = {}
    for ai, a in enumerate(ARCHIVES):
        for k, e in entries(os.path.join(game, a)).items():
            if k.startswith(mt.SRC):
                where.setdefault(k, (a, e))
    names = sorted(set(list(mt.TILES.values()) + [mt.TITLE, mt.PLATE]))
    src_ix, sources = {}, []
    for n in names:
        k = mt.SRC + n + "_dx11.tex"
        assert k in where, "not in the stock archives: " + k
        a, e = where[k]
        md5 = key_md5(e)
        assert md5 != bytes(16)
        src_ix[n] = len(sources)
        sources.append((a, e["fi"], e["raw"], md5, k))
    ops, masks = [], []
    for t, n in sorted(mt.TILES.items()):
        ops.append((0, t, src_ix[n], 0))
    ops.append((1, 3, src_ix[mt.TITLE], 0))
    for t, text in sorted(mt.COMPOSED.items()):
        ops.append((2, t, src_ix[mt.PLATE], len(masks)))
        masks.append(text_mask(mt, text).tobytes())
    b = bytearray(b"LCUTXU01")
    b += struct.pack("<6I", mt.COLS * mt.TW, mt.ROWS * mt.TH, mt.TW, mt.TH, mt.COLS, 9)
    b += struct.pack("<I", len(sources))
    for a, fi, raw, md5, k in sources:
        b += struct.pack("<H", len(a)) + a.encode() + struct.pack("<II", fi, raw) + md5 + struct.pack("<H", len(k)) + k.encode()
    b += struct.pack("<I", len(ops))
    for o in ops:
        b += struct.pack("<4B", *o)
    y0, y1 = mt.BAND
    b += struct.pack("<8I", y0, y1, 18, 30, 482, 494, 16, 496)
    b += struct.pack("<3d", 20.0, 0.03, 0.10)
    b += struct.pack("<I", len(masks))
    for m in masks:
        assert len(m) == mt.TW * mt.TH
        b += m
    refb = open(ref, "rb").read()
    b += struct.pack("<Q", len(refb)) + hashlib.sha256(refb).digest()
    if not (os.path.exists(out) and open(out, "rb").read() == bytes(b)):     # unchanged: keep the mtime (make_release's pack cache)
        open(out, "wb").write(bytes(b))
    print("taxiui.recipe: %d sources, %d ops, %d masks, %d bytes; output %d bytes sha256 %s"
          % (len(sources), len(ops), len(masks), len(b), len(refb), hashlib.sha256(refb).hexdigest()))


if __name__ == "__main__":
    main()
