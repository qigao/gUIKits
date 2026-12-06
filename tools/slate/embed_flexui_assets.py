#!/usr/bin/env python3
"""Embed the default FlexUI styles using the production C++ template."""

from pathlib import Path
import sys


def cpp_literals(path):
    contents = path.read_text(encoding="utf-8")
    if ')FLEXUI_ASSET"' in contents:
        raise ValueError(f"Raw string delimiter found in {path}")
    # Each chunk is at most 8192 bytes in UTF-8.
    return "\n".join(f'R"FLEXUI_ASSET({contents[start:start + 2048]})FLEXUI_ASSET"'
                     for start in range(0, len(contents), 2048))


def main():
    template, whitelist, theme, output = map(Path, sys.argv[1:])
    source = template.read_text(encoding="utf-8")
    source = source.replace("@FLEXUI_DEFAULT_UTILITY_WHITELIST_CPP@", cpp_literals(whitelist))
    source = source.replace("@FLEXUI_DEFAULT_THEME_CPP@", cpp_literals(theme))
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(source, encoding="utf-8")


if __name__ == "__main__":
    main()
