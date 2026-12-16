"""Import gUIkits's DaisyUI presets and identify the documented components."""

import argparse
import base64
import hashlib
import io
import json
from pathlib import Path
import re
import tarfile
import urllib.request


VERSION = "5.8.3"
INTEGRITY = "BCMsfKOgxxYWt4tYezGkn9VR/4IUqtnPFRSBvBjavI3n8sfk2t0CE1oGk4yQJSsd5x6beT1oGZt/WUvVeEP40g=="
PACKAGE = f"https://registry.npmjs.org/daisyui/-/daisyui-{VERSION}.tgz"
OUTPUT = Path(__file__).resolve().parents[2] / "gUIkits/assets/daisyui"

COMPONENT_NAMES = {
    "chat": "chat-bubble",
    "fileinput": "file-input",
    "hover3d": "hover-3d",
    "hovergallery": "hover-gallery",
    "radialprogress": "radial-progress",
    "tab": "tabs",
    "textrotate": "text-rotate",
}


def import_package(data):
    actual = base64.b64encode(hashlib.sha512(data).digest()).decode("ascii")
    if actual != INTEGRITY:
        raise ValueError(f"DaisyUI {VERSION} archive does not match the pinned SHA-512")

    with tarfile.open(fileobj=io.BytesIO(data), mode="r:gz") as package:
        def read(path):
            return package.extractfile(f"package/{path}").read().decode("utf-8")

        theme_object = read("theme/object.js").strip()
        themes = json.loads(theme_object.removeprefix("export default ").removesuffix(";"))
        names = ["light", "dark", *sorted(themes.keys() - {"light", "dark"})]
        stylesheet = [f"/* Generated from DaisyUI {VERSION}. See LICENSE. */\n"]
        for name in names:
            if not re.fullmatch(r"[a-z][a-z0-9-]*", name):
                raise ValueError(f"Invalid theme name {name!r}")
            selector = f'.daisy-ui[data-theme="{name}"]'
            if name == "light":
                selector = f".daisy-ui, {selector}"
            declarations = "".join(f"  {key}: {value};\n" for key, value in themes[name].items())
            stylesheet.append(f"{selector} {{\n{declarations}}}\n")

        files = (
            Path(path).stem for path in package.getnames()
            if re.fullmatch(r"package/components/[a-z0-9]+\.css", path)
        )
        components = {COMPONENT_NAMES.get(name, name) for name in files}
        components.remove("mockup")
        components.update(f"mockup-{name}" for name in ("browser", "code", "phone", "window"))
        components.update({"accordion", "join", "pagination", "theme-controller"})
        if len(names) != 35 or len(components) != 68:
            raise ValueError("Update the gallery coverage when upgrading DaisyUI")

        return {
            "themes.css": "\n".join(stylesheet),
            "catalog.json": json.dumps({
                "version": VERSION, "themes": names, "components": sorted(components),
            }, indent=2) + "\n",
            "LICENSE": read("LICENSE"),
        }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", type=Path, help="Read the pinned package from a local .tgz")
    parser.add_argument("--check", action="store_true", help="Check the repository assets byte-for-byte")
    args = parser.parse_args()
    if args.archive:
        package = args.archive.read_bytes()
    else:
        with urllib.request.urlopen(PACKAGE, timeout=30) as response:
            package = response.read()
    outputs = import_package(package)
    if args.check:
        stale = [name for name, value in outputs.items() if (OUTPUT / name).read_bytes() != value.encode("utf-8")]
        if stale:
            parser.error("stale generated assets: " + ", ".join(stale))
    else:
        OUTPUT.mkdir(parents=True, exist_ok=True)
        for name, value in outputs.items():
            (OUTPUT / name).write_bytes(value.encode("utf-8"))


if __name__ == "__main__":
    main()
