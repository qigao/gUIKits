/*
 * gUIkits - StyleEngine
 *
 * CSS parsing and rule matching engine
 */

#ifndef GUIKITS_STYLE_ENGINE_H
#define GUIKITS_STYLE_ENGINE_H

#include "computed_style.h"
#include "transition.h"
#include "element.h"
#include <string>
#include <memory>
#include <cstdint>
#include <vector>

namespace gUIkits {

namespace tailwind { class UtilityCatalog; }

using StylesheetId = uint64_t;

enum class CssDiagnosticSeverity {
  Warning,
  Error,
};

struct CssDiagnostic {
  CssDiagnosticSeverity severity = CssDiagnosticSeverity::Warning;
  std::string source;
  size_t line = 0;
  size_t column = 0;
  std::string selector;
  std::string property;
  std::string value;
  std::string message;
};

#ifdef GUIKITS_LEGACY_STYLES
struct CssLoadOptions {
  std::string source = "<inline>";
  // Strict mode rejects the whole load when any warning or error is found.
  bool strict = false;
};

struct CssLoadResult {
  StylesheetId stylesheet_id = 0;
  bool applied = false;
  std::vector<CssDiagnostic> diagnostics;

  bool has_errors() const;
};

#endif
// Native component presets and utilities share the property registry and cascade.
class StyleEngine {
public:
  StyleEngine();
  ~StyleEngine();

  StylesheetId load_native_styles(const std::string& program);
  StylesheetId set_utilities(StylesheetId id, const tailwind::UtilityCatalog& catalog,
                             const std::vector<std::string>& tokens);
#ifdef GUIKITS_LEGACY_STYLES
  void parse_css(const std::string& css);
  void append_css(const std::string& css);
  CssLoadResult load_stylesheet(const std::string& css,
                                const CssLoadOptions& options = {});
  CssLoadResult replace_stylesheet(StylesheetId stylesheet_id,
                                   const std::string& css,
                                   const CssLoadOptions& options = {});
  bool remove_stylesheet(StylesheetId id) { return remove_styles(id); }
#endif
  bool remove_styles(StylesheetId id);
  void apply_styles(Element* elem);
  bool matches(const Element* elem, const std::string& selector) const;
  const CompiledAnimationProgram* keyframes(const std::string& name) const;
  bool uses_pseudo_class(Symbol pseudo) const;
  void clear();
  void clear_baseline_styles();
  // A retired Box-owned Element must not leave pointer-keyed CSS baselines
  // or container query metadata that could corrupt a reused address.
  void forget_element(const Element* element) noexcept;
  size_t tracked_element_count() const noexcept;

private:
  class Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace gUIkits

#endif // GUIKITS_STYLE_ENGINE_H
