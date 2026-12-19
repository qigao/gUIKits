#!/usr/bin/env python3
"""Embed gUIkits text assets as portable C++ raw string literals."""

import json
import re
from pathlib import Path
import sys


def utility_target(template):
    """Lower the catalog's relative utility variants to component steps."""
    path = []
    via = None
    for token in re.split(r"\s*([>+~])\s*|\s+", template):
        if not token:
            continue
        if token in (">", "+", "~"):
            via = {">": "parent", "+": "previous", "~": "sibling"}[token]
            continue
        step = {"via": via} if via else {}
        via = None
        while token:
            match = re.match(
                r'(&)|(\.[\w/-]+)|([\w-]+)|(\[[^\]]+\])|(:not\(\[hidden\]\))|'
                r'(:has\([^()]+\))|(::[\w-]+)|(:[\w-]+)', token)
            if not match:
                raise ValueError(f"Unsupported utility target {template!r}")
            value = match.group()
            if value == "&":
                step["anchor"] = True
            elif value.startswith("."):
                step.setdefault("class", []).append(value[1:])
            elif value.startswith("["):
                attr = [v.strip('"') for v in value[1:-1].split("=", 1)]
                step.setdefault("attrs", []).append(attr)
            elif value.startswith(":not"):
                step["unlessAttr"] = "hidden"
            elif value.startswith(":has"):
                step["has"] = utility_target(value[5:-1])
            elif value.startswith("::"):
                step["part"] = value[2:]
            elif value.startswith(":"):
                step.setdefault("state", []).append(value[1:])
            else:
                step["tag"] = value
            token = token[len(value):]
        path.append(step)
    return path


def compile_catalog(contents):
    catalog = json.loads(contents)
    for item in catalog["tokens"].values():
        if "selector" in item:
            item["target"] = utility_target(item["selector"].replace("\\/", "/"))
        if "media" in item:
            if item["media"] == "(prefers-color-scheme: dark)":
                item["dark"] = True
            else:
                match = re.fullmatch(r"\(min-width: (\d+)px\)", item["media"])
                if not match:
                    raise ValueError(f"Unsupported utility media {item['media']!r}")
                item["minWidth"] = int(match[1])
    return json.dumps(catalog, ensure_ascii=False, separators=(",", ":"))


def cpp_literals(path):
    contents = path.read_text(encoding="utf-8")
    if path.name == "utility_whitelist.json":
        contents = compile_catalog(contents)
    if ')GUIKITS_ASSET"' in contents:
        raise ValueError(f"Raw string delimiter found in {path}")
    # Each chunk is at most 8192 bytes in UTF-8.
    return "\n".join(f'R"GUIKITS_ASSET({contents[start:start + 2048]})GUIKITS_ASSET"'
                     for start in range(0, len(contents), 2048))


def main():
    template, output, *assets = sys.argv[1:]
    output = Path(output)
    source = Path(template).read_text(encoding="utf-8")
    if "@PRESET_NAME@" in source:
        if not re.fullmatch(r"[a-z][a-z0-9_]*", output.stem):
            raise ValueError(f"Invalid C++ preset name in {output}")
        source = source.replace("@PRESET_NAME@", output.stem)
    for name, asset in zip(assets[::2], assets[1::2], strict=True):
        token = f"@{name}@"
        if token not in source:
            raise ValueError(f"Missing {token} in {template}")
        source = source.replace(token, cpp_literals(Path(asset)))
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(source, encoding="utf-8")


if __name__ == "__main__":
    main()
