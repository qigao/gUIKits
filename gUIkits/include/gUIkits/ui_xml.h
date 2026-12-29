#pragma once

#include <gUIkits/export.h>

#include <gUIkits/ui_document.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace gUIkits {

/// Parses one `<ui>` XML document into a parser-independent definition.
///
/// The document must contain a non-empty `name`, exactly one widget root and
/// at most one optional `<resources>` section. Widget elements require an `id`.
/// Event, binding and raw attributes use `on:`, `bind:` and `attr:` prefixes.
GUIKITS_API UiDocumentParseResult parse_ui_xml(std::string_view source, const UiDocumentLimits &limits = {});

/// Typed XML admission through the SAME parser and the caller's immutable
/// WidgetRegistry descriptor. String Props remain strings even when they look
/// numeric; unknown or invalid declared Props fail before a Widget is built.
GUIKITS_API UiDocumentParseResult parse_ui_xml(std::string_view source,
                                   const WidgetRegistry &registry,
                                   const UiDocumentLimits &limits);

/// Parses and semantically lowers one XML UI document into an immutable program.
GUIKITS_API UiDocumentCompileResult compile_ui_xml(std::string_view source,
                                       const UiDocumentLimits &limits = {});

/// Compile via the one XML compiler and preflight typed Registry schemas
/// without calling any factory, mounting a Box, or publishing a partial UI.
/// The registry-aware source may also declare one local <components> section:
/// <component name="Panel"><interface><prop name="title" type="string"
/// required="true"/><slot name="actions"/></interface>
/// <template><div><label text="$props.title"/><slot name="actions"/>
/// </div></template></component>
/// Invocations <Panel id="x" title="T"><fill name="actions"><button/>
/// </fill></Panel> become a structural host and a statically scoped
/// component using the SAME compile_scoped_ui_components pipeline.
/// M2b: no external imports, nested calls in fills, dynamic props, optional
/// slots or multiple-root fills. The untyped overload is unchanged.
GUIKITS_API UiDocumentCompileResult compile_ui_xml(std::string_view source,
                                       const WidgetRegistry &registry,
                                       const UiDocumentLimits &limits);


/**
 * Immutable, host-admitted module source bytes. The caller owns the storage
 * for the duration of the synchronous compilation. This is NOT a loader or
 * file-system/network capability: the app's explicit <import> must name a
 * matching relative source and verified SHA-256 before its declarations can
 * enter the one WidgetRegistry / CompiledUiProgram pipeline.
 */
struct UiXmlModuleSource {
  std::string source;
  std::string xml;
};

/** A REQUIRED trusted-host SHA-256 implementation for imported source bytes.
 * The borrowed bytes and the output digest are valid for this synchronous
 * callback only. The host must use its canonical cryptographic provider.
 * No default hashing implementation, lazy import or fallback is installed.
 * Return false if the provider fails; no module is then admitted.
 */
struct UiXmlSha256Provider {
  bool (*compute)(const void *bytes, std::size_t count,
                  std::uint8_t digest[32], void *userdata) = nullptr;
  void *userdata = nullptr;
};

/**
 * M2c: compile explicit, SHA-256-pinned <imports> from a bounded immutable
 * source catalog and a required host SHA-256 provider. Each module source is <module namespace="urn:..." version="1">
 * <components>...</components></module>; only its native component definitions
 * are admitted. Imported tags are bound by <import prefix="studio"
 * namespace="urn:studio:ui" source="components/editor.ui.xml"
 * version="1" sha256="lowercase64hex"/> and a matching ui xmlns:studio.
 *
 * All parsing uses the existing XML adapter and static scoped component
 * compiler. No implicit filesystem/network imports, recursive module
 * dependencies, dynamic module runtime, or fallback. The prior overloads
 * remain source-compatible and reject undeclared imported tags.
 */
GUIKITS_API UiDocumentCompileResult compile_ui_xml(
    std::string_view source, const WidgetRegistry &registry,
    const std::vector<UiXmlModuleSource> &modules,
    const UiXmlSha256Provider &sha256,
    const UiDocumentLimits &limits = {});


/** One strictly validated import declaration, independent of file access.
 * The source path is a safe relative catalog key, never an absolute path,
 * network URL or authorization to access a file.
 */
struct UiXmlImportSpec {
  std::string source;
  std::string namespace_uri;
  std::string prefix;
  std::string version;
  std::string sha256;
};

struct UiXmlImportInspectionResult {
  std::vector<UiXmlImportSpec> imports;
  UiDocumentError error;

  explicit operator bool() const noexcept { return !static_cast<bool>(error); }
};

/** Read only the explicit imports manifest from the canonical XML adapter.
 * Validates UTF-8, XML structure, paths, URI, version, namespace binding,
 * count and digest shape. Does not read, hash or admit any module source.
 * Both inspection and full compilation share the same import policy.
 */
GUIKITS_API UiXmlImportInspectionResult inspect_ui_xml_imports(
    std::string_view source, const UiDocumentLimits &limits = {});

} // namespace gUIkits
