"""Prepare Telemoji's shared demo and font as Android assets."""

import argparse
from pathlib import Path
import runpy
import shutil

TELEMOJI = Path(__file__).resolve().parents[1]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cache", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    prepare = runpy.run_path(str(TELEMOJI / "prepare_emoji_font.py"))["prepare"]
    font, license_path = prepare(args.cache)
    args.output.mkdir(parents=True, exist_ok=True)
    shutil.copy2(TELEMOJI / "demo-data.json", args.output / "demo-data.json")
    shutil.copy2(font, args.output / font.name)
    shutil.copy2(license_path, args.output / "TelemojiEmoji-OFL.txt")
