#!/usr/bin/env python3
"""Assert one Markdown grammar owner: imported SaltsBase, no gUIkits fallback."""
from pathlib import Path
import json
import re

ROOT = Path(__file__).resolve().parents[3]

def require(ok: bool, reason: str) -> None:
    if not ok:
        raise SystemExit("gUIkits canonical Markdown: " + reason)

def read(p: str) -> str:
    return (ROOT / p).read_text(encoding="utf-8-sig")

def main() -> None:
    module = json.loads(read("shared/markdown/module.json"))
    lib = module["targets"]["ui_core"]
    deps = lib["public"]["deps"]
    sources = lib["sources"]["files"]
    packages = json.loads(read("slate.json"))["libraries"]
    adapter = read("shared/markdown/src/markdown_adapter.c")
    ui = read("shared/markdown/src/ui_core.c")
    header = read("shared/markdown/include/gUIkits/ui_core.h")
    widget = read("gUIkits/src/components/content/markdown_widget.cpp")
    tests = module["tests"]
    for name in ("markdown_c11.c", "markdown_entities.c",
                 "markdown_entities.h", "markdown_entities_table.inc",
                 "markdown_html.c"):
        require(not (ROOT / "shared/markdown/src" / name).exists(),
                "duplicate Markdown source: " + name)
    require(not (ROOT / "tools/md/test/spec.txt").exists(),
            "original CommonMark spec corpus must belong to SaltsBase")
    expected = {
        "tests": {"ui_core_test.c", "markdown_adapter_test.c",
                  "markdown_tango_candidate_test.c", "verify_single_markdown_parser.py"},
        "renderer/tests": {"markdown_renderer_test.cpp"},
    }
    for directory, allowed in expected.items():
        actual = {p.name for p in (ROOT / "shared/markdown" / directory).iterdir()
                  if p.is_file()}
        require(actual == allowed, f"unexpected or missing Markdown files in {directory}: "
                + repr(sorted(actual ^ allowed)))
    renderer = json.loads(read("shared/markdown/renderer/module.json"))
    require("markdown_renderer_test" in renderer["tests"], "native preview test missing")
    for target in ("markdown_parser", "markdown_html"):
        require(target in deps and
                f"${{envPath:SALTS_BASE_ROOT}}/share/slate/{target}/pkg.json" in packages,
                "missing imported " + target)
    require("src/markdown_adapter.c" in sources, "missing forwarder")
    require("src/markdown_c11.c" not in sources and
            "src/markdown_html.c" not in sources,
            "gUIkits Markdown grammar/renderer reintroduced")
    require(re.search(r"\bmd_parse\s*\(", adapter) is not None and
            re.search(r"\bmd_get_document_view\s*\(", adapter) is not None,
            "public gUIkits C API must forward into canonical parser")
    require(re.search(r"\b(?:md_parse|ui_markdown_parse)\s*\(", ui) is None,
            "UI runtime must not parse Markdown")
    require("#include <markdown.h>" in header,
            "Markdown types must alias canonical RichDoc types")
    require("ui_markdown_parse(" in widget and
            "ui_markdown_document_destroy" in widget and
            "ui_markdown_document_view" in widget,
            "real MarkdownWidget not using gUIkits forwarding entrypoint")
    require("markdown_adapter_test" in tests and
            "markdown_tango_candidate_test" in tests,
            "gUIkits real consumer tests missing")
    require(re.search(r'^\s*"test_markdown_widget"\s*:',
                      read("gUIkits/tests/module.json"), re.MULTILINE) is not None,
            "real MarkdownWidget test missing")
    for folder in (ROOT / "shared/markdown", ROOT / "gUIkits", ROOT / "openui"):
        for f in folder.rglob("*"):
            if not f.is_file() or f.suffix not in (".h",".hpp",".c",".cc",".cpp"):
                continue
            require(not re.search(r"\bmd::parse\s*\(",f.read_text(encoding="utf-8-sig")),
                    "deprecated C++ grammar: " + str(f))
    print("PASS: gUIkits uses one imported SaltsBase Markdown frontend")

if __name__ == "__main__":
    main()
