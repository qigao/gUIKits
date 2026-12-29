"""Rebuild the desktop example font and UTF-8 glyph map from the same pinned
Noto Color Emoji source as ../telemoji/prepare_emoji_font.py.

python -m pip install fonttools pillow regex
python gUIkits/examples/fonts/prepare_emoji.py build/android-telemoji/emoji-font
Only the generator needs these packages. The examples use the staged assets.
"""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
import sys

from fontTools.ttLib import TTFont
from PIL import Image
import regex


def verified(source, digest):
    data = source.read_bytes()
    if sha256(data).hexdigest() != digest:
        raise ValueError(f"Unexpected file {source}")
    return data


def prepare(source, dest):
    data = verified(source / "NotoColorEmoji.ttf",
                    "15671215ab769fdc7162a045d56fd7d7e477c51b04e6b3c761d914d8fdd6cc44")
    license_text = verified(source / "LICENSE",
                            "6a73f9541c2de74158c0e7cf6b0a58ef774f5a780bf191f2d7ec9cc53efe2bf2")
    with TTFont(BytesIO(data), recalcTimestamp=False) as font:
        # gCanvas looks up scalar values. Give each ligature an additional
        # private-use cmap entry. Keep the original cmap and GSUB intact.
        cmap = font.getBestCmap()
        glyphs = {name: chr(cp) for cp, name in cmap.items()}
        ligatures = font["GSUB"].table.LookupList.Lookup[0].SubTable[0].ligatures
        bitmap = font["CBDT"].strikeData[0]
        aliases = {}
        for first, entries in ligatures.items():
            for sub in entries:
                seq = "".join(glyphs[name] for name in [first] + sub.Component)
                # Some intermediate OpenType substitutions span boundaries.
                # The UI only substitutes complete single graphemes.
                if sub.LigGlyph not in bitmap or not regex.fullmatch(r"\X", seq):
                    continue
                code = 0xF0000 + font.getGlyphID(sub.LigGlyph)
                cmap[code] = sub.LigGlyph
                aliases[seq] = chr(code)
        if len(aliases) != 3759:
            raise ValueError("Unexpected combination coverage. Check the source and Unicode tables.")

        # Match the 64-pixel atlas. A per-glyph indexed palette keeps the
        # compressed font small enough to ship without a runtime download.
        size = font["CBLC"].strikes[0].bitmapSizeTable
        ratio = 64 / size.ppemY
        size.ppemX = size.ppemY = 64
        for metrics in (size.hori, size.vert):
            for key in ("ascender", "descender", "widthMax", "minOriginSB",
                        "minAdvanceSB", "maxBeforeBL", "minAfterBL"):
                setattr(metrics, key, round(getattr(metrics, key) * ratio))
        for glyph in bitmap.values():
            metrics = glyph.metrics
            w, h = max(1, round(metrics.width * ratio)), max(1, round(metrics.height * ratio))
            with Image.open(BytesIO(glyph.imageData)) as image:
                strike = image.convert("RGBA").resize((w, h), Image.Resampling.LANCZOS)
                encoded = BytesIO()
                strike.quantize(16, method=Image.Quantize.FASTOCTREE).save(
                    encoded, format="PNG", bits=4, optimize=True)
                glyph.imageData = encoded.getvalue()
            metrics.width, metrics.height = w, h
            for key in ("BearingX", "BearingY", "Advance"):
                setattr(metrics, key, round(getattr(metrics, key) * ratio))

        font["name"].removeNames(nameID=16)
        for nid, name in ((1, "Studio Emoji"), (2, "Regular"), (3, "StudioEmoji64"),
                          (4, "Studio Emoji"), (6, "StudioEmoji64")):
            for record in font["name"].names:
                if record.nameID == nid:
                    record.string = name
        font.save(dest / "studio-emoji.ttf")
        with (dest / "studio-emoji.tsv").open("w", encoding="utf-8", newline="\n") as out:
            for key, value in sorted(aliases.items()):
                out.write(f"{key}\t{value}\n")
        (dest / "OFL-Emoji.txt").write_bytes(
            b"Copyright 2022 Google Inc.\nStudio Emoji is derived from Noto Color Emoji.\n\n" + license_text)


if __name__ == "__main__":
    prepare(Path(sys.argv[1]), Path(__file__).resolve().parent)
