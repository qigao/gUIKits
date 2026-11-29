"""Canonical native desktop SDK identity shared by packaging and publication."""

PROFILES = {
    "windows-llvm-mingw-x64": "qigao-x64-windows-llvm-mingw",
    "linux-clang-x64": "x64-linux",
    "macos-clang-arm64": "arm64-osx",
}
COMPONENTS = ["Core", "OpenGL", "Window", "FontDiscovery"]
