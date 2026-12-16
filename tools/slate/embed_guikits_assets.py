#!/usr/bin/env python3
"""Embed gUIkits text assets as portable C++ raw string literals."""

from pathlib import Path
import sys


def cpp_literals(path):
    contents = path.read_text(encoding="utf-8")
    if ')GUIKITS_ASSET"' in contents:
        raise ValueError(f"Raw string delimiter found in {path}")
    # Each chunk is at most 8192 bytes in UTF-8.
    return "\n".join(f'R"GUIKITS_ASSET({contents[start:start + 2048]})GUIKITS_ASSET"'
                     for start in range(0, len(contents), 2048))


def main():
    template, output, *assets = sys.argv[1:]
    source = Path(template).read_text(encoding="utf-8")
    for name, asset in zip(assets[::2], assets[1::2], strict=True):
        token = f"@{name}@"
        if token not in source:
            raise ValueError(f"Missing {token} in {template}")
        source = source.replace(token, cpp_literals(Path(asset)))
    output = Path(output)
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(source, encoding="utf-8")


if __name__ == "__main__":
    main()
