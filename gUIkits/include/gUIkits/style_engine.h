/*
 * gUIkits - StyleEngine
 *
 * Native style layers, utility programs and rule matching
 */

#ifndef GUIKITS_STYLE_ENGINE_H
#define GUIKITS_STYLE_ENGINE_H

#include <gUIkits/export.h>

#include "computed_style.h"
#include "style_program.h"
#include <gUIkits/detail/style_motion.h>
#include <gUIkits/core/element.h>
#include <string>
#include <memory>
#include <cstdint>
#include <vector>

namespace gUIkits {

namespace tailwind { class UtilityCatalog; }

using StylesheetId = uint64_t;

// The smallest safe restyle scope for selector mutations in the current layers.
enum class SelectorScope { Subtree, Siblings, Tree };

// Native component presets and utilities share the property registry and cascade.
class GUIKITS_API StyleEngine {
public:
  StyleEngine();
  ~StyleEngine();

  // A nonzero id replaces that layer in place after the entire program compiles.
  StylesheetId load_style_layer(const StyleLayerSpec& spec, StylesheetId id = 0);
  StylesheetId set_utilities(StylesheetId id, const tailwind::UtilityCatalog& catalog,
                             const std::vector<std::string>& tokens);
  bool remove_styles(StylesheetId id);
  void apply_styles(Element* elem);
  bool matches(const Element* elem, const std::string& selector) const;
  const CompiledAnimationProgram* keyframes(const std::string& name) const;
  bool uses_pseudo_class(Symbol pseudo) const;
  SelectorScope selector_scope() const;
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
