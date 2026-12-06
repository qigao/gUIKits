#!/usr/bin/env python3
"""Fill C++ templates with their checked-in assets."""

from pathlib import Path
import sys


def main():
    template, output, *substitutions = sys.argv[1:]
    text = Path(template).read_text(encoding="utf-8")
    for name, asset in zip(substitutions[::2], substitutions[1::2], strict=True):
        token = f"@{name}@"
        if token not in text:
            raise ValueError(f"Missing {token} in {template}")
        text = text.replace(token, Path(asset).read_text(encoding="utf-8"))
    destination = Path(output)
    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_text(text, encoding="utf-8")


if __name__ == "__main__":
    main()
