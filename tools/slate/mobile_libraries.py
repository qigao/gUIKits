"""Derive mobile static libraries from the desktop targets. Slate fixes kind before variants."""

import argparse
import json
from pathlib import Path


def mobile_libraries(targets):
    result = {}
    names = {"gUIkits": "gUIkits_mobile_core", "gUIkits_toad": "gUIkits_mobile_toad"}
    for source, name in names.items():
        desktop = targets[source]
        library = {
            "kind": "static",
            "when": {"os": ["android", "ios"], "arch": "arm64"},
            "public": dict(desktop["public"]),
            "private": dict(desktop["private"]),
            "sources": desktop["sources"],
        }
        if "preTasks" in desktop:
            library["preTasks"] = desktop["preTasks"]
        for usage in (library["public"], library["private"]):
            usage["deps"] = [names.get(d, d) for d in usage["deps"] if d != "release_link"]
        defines = {k: v for k, v in library["private"].pop("defines").items()
                   if k not in ("GUIKITS_BUILD", "GUIKITS_TOAD_BUILD")}
        if defines:
            library["private"]["defines"] = defines
        result[name] = library
    return {"targets": result}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    root = Path(__file__).resolve().parents[2] / "gUIkits"
    targets = json.loads((root / "module.json").read_text(encoding="utf-8"))["targets"]
    output = root / "mobile-libraries.json"
    expected = mobile_libraries(targets)
    if parser.parse_args().check:
        if json.loads(output.read_text(encoding="utf-8")) != expected:
            raise SystemExit("Run python tools/slate/mobile_libraries.py to update the mobile targets")
    else:
        output.write_text(json.dumps(expected, indent=2) + "\n", encoding="utf-8")
