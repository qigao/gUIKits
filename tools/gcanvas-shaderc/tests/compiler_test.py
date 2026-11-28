#!/usr/bin/env python3
"""Exercise the production asset compiler with the real pinned Slang toolchain."""

import argparse
import copy
import hashlib
import json
import os
import pathlib
import shutil
import subprocess


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def load(path):
    return json.loads(path.read_text(encoding="utf-8"))


def save(path, value):
    path.write_text(json.dumps(value, indent=2) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ("compiler", "slangc", "toolchain-lock", "asset", "work"):
        parser.add_argument("--" + option, required=True, type=pathlib.Path)
    args = parser.parse_args()
    args.work.mkdir(parents=True, exist_ok=True)
    runs = []

    def invoke(asset, output, error=None, lock=None, by_name=False, depfile=None):
        command = [args.compiler.name if by_name else str(args.compiler), "--asset", str(asset), "--slangc", str(args.slangc),
                   "--toolchain-lock", str(lock or args.toolchain_lock),
                   "--output", str(output), "--depfile", str(depfile or output / "asset.d")]
        environment = dict(os.environ)
        environment["PATH"] = str(args.compiler.parent) + os.pathsep + environment.get("PATH", "")
        result = subprocess.run(command, executable=str(args.compiler), env=environment,
                                capture_output=True, text=True, timeout=90)
        diagnostic = result.stdout + result.stderr
        if error is None:
            require(result.returncode == 0, diagnostic)
            require(not result.stderr, result.stderr)
        else:
            require(result.returncode != 0 and error in diagnostic,
                    f"Expected {error!r}; got {result.returncode}: {diagnostic}")
        runs.append({"asset": asset.name, "expected_error": error,
                     "exit_code": result.returncode, "diagnostic": diagnostic.strip()})
        print(diagnostic.strip(), flush=True)
        if error is None:
            return load(output / "manifest.json")
        return None

    def copy_asset(name):
        directory = args.work / name
        if directory.exists():
            shutil.rmtree(directory)
        directory.mkdir()
        for source in args.asset.parent.glob("*.slang"):
            shutil.copyfile(source, directory / source.name)
        destination = directory / args.asset.name
        shutil.copyfile(args.asset, destination)
        return destination

    original = copy_asset("source root with spaces")
    output = args.work / "output with spaces"
    first = invoke(original, output)
    editable_before = original.read_bytes()
    invoke(original, output, "depfile must be a .d file", depfile=original)
    invoke(original, output, "depfile must be a .d file", depfile=output / "manifest.json")
    require(original.read_bytes() == editable_before and load(output / "manifest.json") == first,
            "rejected depfile path changed editable source or manifest")
    require(first["profile"] == "portable-fragment-v1", "profile drift")
    require(first["requirements"]["vulkan"] == "1.1", "Vulkan minimum drift")
    require([target["target"] for target in first["targets"]] ==
            ["vulkan", "glsl410", "essl300"], "target list drift")
    for artifact in first["artifacts"].values():
        payload = output / artifact["path"]
        require(digest(payload) == artifact["sha256"], "payload digest mismatch")
        require(payload.stat().st_size == artifact["bytes"], "payload size mismatch")
    for target in first["targets"]:
        require(target["block"]["size"] == 80, "color-matrix block must occupy 80 bytes")
        matrix, bias = target["block"]["fields"]
        require(matrix["offset"] == 0 and matrix["matrix_stride"] == 16 and
                matrix["matrix_major"] == "column" and matrix["matrix_transposed"],
                "logical row-major matrix must retain transposed physical column-major axes")
        require(bias["offset"] == 64, "bias offset mismatch")
    for target, filename, version in ((first["targets"][1], "fragment.glsl410", "#version 410"),
                                      (first["targets"][2], "fragment.essl300", "#version 300 es")):
        source = (output / first["artifacts"][filename]["path"]).read_text()
        require(source.startswith(version), "wrong emitted source profile")
        require("#extension" not in source, "unexpected portability extension")
        require(target["block"]["name"] in source and target["texture"]["combined_name"] in source,
                "final GL symbols absent from emitted source")
        require("gcanvasUV" in source and "gcanvasColor" in source, "missing fixed fragment interface")
        require(target["texture"]["texture_unit"] == 0 and target["block"]["binding"] == 0,
                "GL runtime binding assignment mismatch")
    require("precision highp float" in (output / first["artifacts"]["fragment.essl300"]["path"]).read_text(),
            "ESSL fragment arithmetic must explicitly use highp")

    second_asset = copy_asset("another absolute source root")
    second_output = args.work / "second output"
    second = invoke(second_asset, second_output, by_name=True)
    require(first == second, "same inputs/toolchain differ across absolute paths")
    require(str(args.work) not in json.dumps(first), "manifest embeds an absolute workspace path")
    for name, artifact in first["artifacts"].items():
        require((output / artifact["path"]).read_bytes() ==
                (second_output / second["artifacts"][name]["path"]).read_bytes(),
                "cross-directory generated payload mismatch")

    source = original.parent / "color_matrix.slang"
    original_shader = source.read_text()
    helper = original.parent / "color_helper.slang"
    helper.write_text("float4 finishColor(float4 value) { return saturate(value); }\n")
    source.write_text("import color_helper;\n" + original_shader.replace("saturate(", "finishColor("))
    imported = invoke(original, output)
    require(any(item["path"] == "source/color_helper.slang" for item in imported["provenance"]["sources"]),
            "actual import is missing from artifact provenance")
    depfile = (output / "asset.d").read_text()
    require("color_helper.slang" in depfile and "source\\ root\\ with\\ spaces" in depfile,
            "Make depfile lost imported source or escaped spaces")
    helper.write_text("float4 finishColor(float4 value) { return saturate(value * 0.75); }\n")
    changed = invoke(original, output)
    require(imported["build_key"] != changed["build_key"] and
            imported["artifacts"]["fragment.spv"]["sha256"] != changed["artifacts"]["fragment.spv"]["sha256"],
            "import change did not invalidate artifact identity/code")
    require(imported["semantic_fingerprint"] == changed["semantic_fingerprint"],
            "source-code change incorrectly changed the parameter schema identity")

    document = load(original)
    document["optimization"] = "O0"
    save(original, document)
    unoptimized = invoke(original, output)
    require(unoptimized["build_key"] != changed["build_key"] and
            "-O0" in unoptimized["provenance"]["slang_options"], "compiler options missing from build identity")
    document["optimization"] = "O2"
    save(original, document)
    manifest_before = (output / "manifest.json").read_bytes()
    header_before = (output / "parameters.hpp").read_bytes()
    source.write_text(original_shader + "\nthis is not a valid shader;\n")
    invoke(original, output, "Slang compilation failed")
    require((output / "manifest.json").read_bytes() == manifest_before and
            (output / "parameters.hpp").read_bytes() == header_before,
            "failed compilation changed the published asset")
    source.write_text(original_shader.replace("float4 sampled =", "discard;\n    float4 sampled ="))
    invoke(original, output, "coverage")
    source.write_text(original_shader)

    invalid = copy.deepcopy(document)
    invalid["schema"]["fields"][0]["type"] = "bool"
    save(original, invalid)
    invoke(original, output, "parameter schema")
    invalid["schema"]["fields"][0]["type"] = "float4x4"
    invalid["schema"]["fields"][1]["id"] = invalid["schema"]["fields"][0]["id"]
    save(original, invalid)
    invoke(original, output, "parameter schema")
    save(original, document)
    text = original.read_text()
    original.write_text(text.replace('"asset_abi": 1', '"asset_abi": 1, "asset_abi": 1'))
    invoke(original, output, "duplicate JSON key")
    save(original, document)

    bad_lock = args.work / "bad-toolchain-lock.json"
    lock = load(args.toolchain_lock)
    lock["slang"]["files"][0]["sha256"] = "0" * 64
    save(bad_lock, lock)
    invoke(original, output, "Slang bundle hash mismatch", bad_lock)
    require((output / "manifest.json").read_bytes() == manifest_before,
            "rejected inputs replaced the old manifest")

    packing_asset = copy_asset("all admitted field types")
    packing = load(packing_asset)
    field_types = [("red", "float", [0]), ("pair", "float2", [0, 0]),
                   ("triple", "float3", [0, 0, 0]), ("tail", "float", [0]),
                   ("quad", "float4", [0, 0, 0, 0]),
                   ("matrix", "float4x4", [1 if i % 5 == 0 else 0 for i in range(16)])]
    packing["schema"]["fields"] = [{"name": name, "id": "gcanvas.test." + name,
                                       "type": value_type, "default": default}
                                      for name, value_type, default in field_types]
    save(packing_asset, packing)
    (packing_asset.parent / "color_matrix.slang").write_text('''import gcanvas_parameters;
[shader("fragment")]
float4 fragmentMain(float2 uv : TEXCOORD0) : SV_Target0
{
    float4 c = sourceImage.Sample(sourceSampler, uv);
    return saturate(mul(materialParams.matrix, c) + materialParams.quad +
        float4(materialParams.triple, materialParams.tail) +
        float4(materialParams.pair, materialParams.red, 0.0));
}
''')
    packing_result = invoke(packing_asset, args.work / "packing output")
    for target in packing_result["targets"]:
        require([field["offset"] for field in target["block"]["fields"]] == [0, 8, 16, 28, 32, 48],
                "actual std140 scalar/vector/matrix field offsets differ")
        require(target["block"]["size"] == 112, "actual std140 mixed block size differs")
    packing["schema"]["fields"] = [{"name": "gain", "id": "gcanvas.test.gain",
                                       "type": "float", "default": [1]}]
    save(packing_asset, packing)
    (packing_asset.parent / "color_matrix.slang").write_text('''import gcanvas_parameters;
[shader("fragment")]
float4 fragmentMain(float2 uv : TEXCOORD0) : SV_Target0
{
    return sourceImage.Sample(sourceSampler, uv) * materialParams.gain;
}
''')
    scalar_result = invoke(packing_asset, args.work / "scalar output")
    for target in scalar_result["targets"]:
        require(target["block"]["size"] == 16 and target["block"]["fields"][0]["offset"] == 0,
                "scalar-only material must retain the std140 block's 16-byte tail allocation")
    require(not list(output.glob(".stage-*")), "failed compilation leaked temporary staging resources")
    save(args.work / "results.json", {"result": "PASS", "invocations": runs,
                                     "initial_build_key": first["build_key"],
                                     "final_packing_build_key": packing_result["build_key"]})
    print(f"PASS: {len(runs)} real compiler invocations, deterministic assets, import/options invalidation, "
          "final target reflection, admitted field packing and failed-publication preservation", flush=True)


if __name__ == "__main__":
    main()
