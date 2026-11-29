# Native compiler cache

The existing setup-ccache action downloads the pinned ccache 4.14.2 archive
through curl, verifies SHA-256 and restores a cache per toolchain/profile.
Set CMake's C/C++ compiler launchers before configuring Ninja. Compiler
content, command line and source/header content define the ordinary cache
identity. vcpkg and released SDK caches remain separate.

Caching is a build acceleration mechanism only. Native build and behavior
test results determine acceptance; no cache-hit minimum, ccache-statistics
gate, cache-probe test, warm-cache-only commit or version-probe job.
The old report-ccache.sh and its gate are removed. Historical measurements
and qualification records remain in Git history.

Windows selects the pinned shared LLVM-MinGW toolchain. Linux and macOS
use the runner's native Clang. Missing required compiler or dependency input
fails the actual configure/build rather than invoking an alternate compiler.
