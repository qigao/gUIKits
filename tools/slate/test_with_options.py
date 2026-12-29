"""Check Slate option handling without a platform SDK or compiler."""
import json
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import with_options as options


class BuildOptionsTest(unittest.TestCase):
    def setUp(self):
        self.manifest = json.loads((options.ROOT / "slate.json").read_text(encoding="utf-8"))

    def test_only_platform_compiler_pairs_and_native_are_presets(self):
        presets = self.manifest["presets"]
        self.assertEqual(set(presets), set(options.FEATURES))
        self.assertEqual(self.manifest["defaultPreset"], "native")
        pairs = set()
        for fragment in self.manifest["include"]:
            data = json.loads((options.ROOT / fragment).read_text(encoding="utf-8"))
            self.assertNotIn("presets", data)
            for platform, definition in data.get("platforms", {}).items():
                pairs.update((platform, tool["id"]) for tool in definition["toolchains"])
        for name, settings in presets.items():
            self.assertNotIn("features", settings)
            self.assertNotIn("sanitizers", settings.get("options", {}))
            if name != "native":
                self.assertEqual(set(settings), {"inherits", "targetPlatform", "toolchain"})
                pairs.remove((settings["targetPlatform"], settings["toolchain"]))
        self.assertFalse(pairs)

    def test_platform_linkage(self):
        root = options.ROOT / "gUIkits"
        targets = json.loads((root / "module.json").read_text(encoding="utf-8"))["targets"]
        targets.update(json.loads((root / "mobile-libraries.json").read_text(encoding="utf-8"))["targets"])
        self.assertEqual(targets["gUIkits"]["kind"], "shared")
        self.assertEqual(targets["gUIkits_host"]["kind"], "shared")
        self.assertEqual(targets["gUIkits_host_static"]["kind"], "static")
        for name in ("gUIkits_mobile_core", "gUIkits_mobile_toad"):
            self.assertEqual(targets[name]["kind"], "static")

        def dependencies(target, os_name, arch):
            result = []
            for variant in targets[target]["variants"]:
                when = variant["when"]
                systems = when["os"] if isinstance(when["os"], list) else [when["os"]]
                if os_name in systems and when.get("arch", arch) == arch:
                    result.extend(variant["public"]["deps"])
            return result

        for fragment in self.manifest["include"]:
            data = json.loads((options.ROOT / fragment).read_text(encoding="utf-8"))
            for platform, spec in data.get("platforms", {}).items():
                with self.subTest(platform=platform):
                    system, arch = spec["os"], spec["arch"]
                    host = dependencies("gUIkits_platform", system, arch)
                    scripts = dependencies("gUIkits_app_toad", system, arch)
                    if system in ("android", "ios"):
                        self.assertIn(f"guikits_{system}_presentation", host)
                        self.assertNotIn("gUIkits_host_static", host)
                        self.assertEqual(scripts, ["gUIkits_mobile_toad"])
                    else:
                        self.assertEqual(host, ["gUIkits_host_static"])
                        self.assertIn("gUIkits", scripts)
                        self.assertIn("gUIkits_toad", scripts)

    def test_mobile_feature_dependencies(self):
        settings = options.configure(self.manifest, "android-ndk-arm64",
                                     "turbo-audio,turbo-rtc,turbo-camera,turbo-video", None)
        self.assertEqual(set(settings["features"]), {
            "turbo-audio", "turbo-playback", "turbo-video", "turbo-rtc",
            "turbo-camera", "video-frames", "video-surface",
        })
        for renderer in ("moltenvk", "metal"):
            ios = options.configure(self.manifest, "ios-clang-arm64", renderer + ",turbo-audio", None)
            self.assertEqual(set(ios["features"]), {renderer, "turbo-playback", "turbo-audio"})

    def test_invalid_options_fail_before_build(self):
        for preset, features, sanitize in (
            ("ios-clang-arm64", "metal,moltenvk", None),
            ("ios-clang-arm64", "turbo-rtc", None),
            ("android-ndk-arm64", "metal", None),
            ("windows-llvm-mingw", "typo", None),
            ("macos-clang", "", "address,undefined"),
        ):
            with self.subTest(preset=preset, features=features), self.assertRaises(ValueError):
                options.configure(self.manifest, preset, features, sanitize)

    def test_linux_instrumentation_does_not_inherit_release_flags(self):
        settings = options.configure(self.manifest, "linux-clang", "", "address,undefined")
        self.assertNotIn("inherits", settings)
        self.assertNotIn("NDEBUG", settings.get("defines", {}))
        self.assertEqual(settings["cStd"], "gnu11")
        self.assertEqual(settings["options"]["optimization"], "none")
        self.assertEqual(settings["options"]["debugInfo"], "full")
        self.assertEqual(settings["options"]["sanitizers"], "address,undefined")
        for key in ("cFlags", "cxxFlags"):
            self.assertIn("-fno-omit-frame-pointer", settings["options"][key])

    def test_project_isolation_paths_and_argument_forwarding(self):
        with tempfile.TemporaryDirectory() as folder, patch("subprocess.run") as run:
            root = Path(folder).resolve()
            (root / "gUIkits").mkdir()
            manifest = root / "slate.json"
            original = json.dumps(dict(self.manifest, include=[]))
            manifest.write_text(original, encoding="utf-8")
            (root / ".env").write_text('GCANVAS_SDK_ROOT="local sdk"\nCMETA_ROOT=unused\n', encoding="utf-8")
            with patch.object(options, "ROOT", root), patch.dict(os.environ, {"CMETA_ROOT": "ci/sdk"}, clear=True):
                args = ["run", "--preset", "android-ndk-arm64", "--features", "turbo-camera",
                        "--target", "app", "--", "--features", "passed-to-app"]
                options.main(args)
                command = run.call_args.args[0]
                view = command[command.index("--root") + 1]
                output = command[command.index("--build-dir") + 1]
                self.assertEqual(command[-5:], args[-5:])
                env = run.call_args.kwargs["env"]
                self.assertEqual(Path(env["GCANVAS_SDK_ROOT"]), root / "local sdk")
                self.assertEqual(Path(env["CMETA_ROOT"]), root / "ci/sdk")
                self.assertTrue((view / "gUIkits").samefile(root / "gUIkits"))
                generated = (view / "slate.json").read_text(encoding="utf-8")
                self.assertIn("video-surface", generated)
                self.assertNotIn("local sdk", generated)
                options.main(["build", "--preset", "android-ndk-arm64", "--features", "turbo-audio"])
                self.assertNotIn(view, run.call_args.args[0])
                self.assertNotIn(output, run.call_args.args[0])
                self.assertEqual((view / "slate.json").read_text(encoding="utf-8"), generated)
                self.assertEqual(manifest.read_text(encoding="utf-8"), original)


if __name__ == "__main__":
    unittest.main()
