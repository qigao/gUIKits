"""Prepare Noto's color bitmap font for gCanvas's 64 px glyph atlas."""

import hashlib
from io import BytesIO
from pathlib import Path
from urllib.request import urlopen


SOURCE = ("https://raw.githubusercontent.com/googlefonts/noto-emoji/"
          "99701e07d3d1fe1bdbcdb14964547f0fd592966f/2D/fonts/")
FILES = {
    "NotoColorEmoji.ttf": "15671215ab769fdc7162a045d56fd7d7e477c51b04e6b3c761d914d8fdd6cc44",
    "LICENSE": "6a73f9541c2de74158c0e7cf6b0a58ef774f5a780bf191f2d7ec9cc53efe2bf2",
}
ATLAS_PPEM = 64


def source_file(directory, name):
    file = directory / name
    expected = FILES[name]
    if not file.exists() or hashlib.sha256(file.read_bytes()).hexdigest() != expected:
        with urlopen(SOURCE + name, timeout=30) as response:
            content = response.read()
        if hashlib.sha256(content).hexdigest() != expected:
            raise ValueError(f"Unexpected checksum for {name}")
        file.write_bytes(content)
    return file


def prepare(directory: Path):
    from fontTools.ttLib import TTFont
    from PIL import Image

    directory.mkdir(parents=True, exist_ok=True)
    source = source_file(directory, "NotoColorEmoji.ttf")
    license_path = source_file(directory, "LICENSE")
    result = directory / "TelemojiEmoji64.ttf"
    if result.is_file() and result.stat().st_mtime_ns >= max(
        source.stat().st_mtime_ns, Path(__file__).stat().st_mtime_ns
    ):
        return result, license_path

    with TTFont(source) as font:
        strike, = font["CBLC"].strikes
        size = strike.bitmapSizeTable
        ratio = ATLAS_PPEM / size.ppemY
        size.ppemX = size.ppemY = ATLAS_PPEM
        for metrics in (size.hori, size.vert):
            for key in ("ascender", "descender", "widthMax", "minOriginSB",
                        "minAdvanceSB", "maxBeforeBL", "minAfterBL"):
                setattr(metrics, key, round(getattr(metrics, key) * ratio))
        for glyph in font["CBDT"].strikeData[0].values():
            metrics = glyph.metrics
            width = max(1, round(metrics.width * ratio))
            height = max(1, round(metrics.height * ratio))
            with Image.open(BytesIO(glyph.imageData)) as image:
                bitmap = image.convert("RGBA").resize((width, height), Image.Resampling.LANCZOS)
                encoded = BytesIO()
                bitmap.save(encoded, format="PNG")
                glyph.imageData = encoded.getvalue()
            metrics.width, metrics.height = width, height
            for key in ("BearingX", "BearingY", "Advance"):
                setattr(metrics, key, round(getattr(metrics, key) * ratio))
        # Give the modified face its own family name and keep Noto's license metadata.
        font["name"].removeNames(nameID=16)
        font["name"].removeNames(nameID=17)
        for name_id, name in ((1, "Telemoji Emoji"), (2, "Regular"),
                              (3, "TelemojiEmoji64"), (4, "Telemoji Emoji"),
                              (6, "TelemojiEmoji64")):
            for record in font["name"].names:
                if record.nameID == name_id:
                    record.string = name
        temporary = result.with_suffix(".tmp")
        font.save(temporary)
        temporary.replace(result)
    return result, license_path
