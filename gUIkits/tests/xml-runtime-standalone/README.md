# Headless XML runtime qualification

The Slate `xml-runtime` suite runs the production XML admission, document
compiler, widget registry, plugin host, application loading, and Streaming
TUI tests under AddressSanitizer and UndefinedBehaviorSanitizer on Linux.
It includes chart adapters, the Markdown widget, service completion, and
the Toad controller used by the desktop editor.

Restore the gCanvas source release, Linux SDKs, and vcpkg dependencies using
the same settings as CI. [Dependency setup](../../../.github/workflows/runtime-conformance.yml)

```sh
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
  slate exec with-options -- test --preset linux-clang --sanitize address,undefined --label xml-runtime
```

On Windows, use `slate test --preset windows-llvm-mingw --label xml-runtime`
after restoring the Windows SDKs. Use `--filter test_toad_` to select the
controller and application tests. [Windows build setup](../../../README.md#build-with-slate)

Content-model checks cover registered tags, children and declared text.
Complete property, event, and binding schemas and stable internal reconciliation identity
remain tracked in issue #16. Natural text concatenates character data/CDATA,
trims outer XML formatting whitespace, and preserves internal whitespace.
Mixed text with element children is explicitly rejected. Text diagnostics anchor
the first contributing XML text node. their zero length does not claim an exact
raw range across entity/CDATA decoding and trimming. Anonymous nodes stay outside
the named index. Event and binding targets require an explicit id. The no-registry
instantiation overload remains an explicit structural compatibility path.
