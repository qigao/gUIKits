#pragma once

#include <gUIkits/export.h>

#include <gUIkits/json_value.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gUIkits::tailwind {

struct CompiledUtilityRule {
  struct AttrCondition {
    std::string name;
    std::string value;
    bool has_value = false;
  };
  struct ContainerCondition {
    std::string name;
    std::optional<float> min_width;
    std::optional<float> max_width;
  };

  int order = 0;
  bool important = false;
  std::vector<std::string> states;
  std::vector<AttrCondition> attrs;
  std::vector<std::string> group_classes;
  std::vector<std::string> group_states;
  std::vector<AttrCondition> group_attrs;
  std::string pseudo_part;
  std::string widget_part;
  std::optional<float> min_width;
  std::optional<float> max_width;
  std::optional<float> min_height;
  std::optional<float> max_height;
  std::optional<bool> dark;
  std::optional<bool> reduce_motion;
  std::string orientation;
  std::string prefers_contrast;
  std::string direction;
  std::optional<ContainerCondition> container;
  std::vector<std::pair<std::string, std::string>> decls;

  bool is_unconditional() const noexcept {
    return states.empty() && attrs.empty() && group_classes.empty() &&
           group_states.empty() && group_attrs.empty() &&
           pseudo_part.empty() && widget_part.empty() &&
           !min_width.has_value() && !max_width.has_value() &&
           !min_height.has_value() && !max_height.has_value() &&
           !dark.has_value() && !reduce_motion.has_value() &&
           orientation.empty() && prefers_contrast.empty() &&
           direction.empty() && !container.has_value();
  }
};

/**
 * Compile one Tailwind utility candidate directly into structured native rules
 * without emitting or parsing CSS text. Returns std::nullopt if the token is
 * not a recognized Tailwind utility/variant combination.
 */
GUIKITS_API std::optional<CompiledUtilityRule> compile_utility_token(std::string_view token);

class GUIKITS_API UtilityCatalog {
 public:
  explicit UtilityCatalog(gUIkits::JsonValue utility_whitelist,
                          bool enable_native_compiler = false);
  static UtilityCatalog native_only();
  ~UtilityCatalog();

  UtilityCatalog(const UtilityCatalog&) = delete;
  UtilityCatalog& operator=(const UtilityCatalog&) = delete;
  UtilityCatalog(UtilityCatalog&&) noexcept;
  UtilityCatalog& operator=(UtilityCatalog&&) noexcept;

  bool contains(std::string_view token) const;
  bool native_compiler_enabled() const noexcept;
  std::optional<CompiledUtilityRule> compile(std::string_view token) const;
  const gUIkits::JsonValue& definitions() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

struct UtilityJitOptions {
  std::size_t max_token_length = 512;
  std::size_t max_tokens_per_update = 4096;
  std::size_t max_active_tokens = 4096;
};

// Complete snapshot suitable for atomically replacing one native utility layer.
struct UtilityCompileResult {
  std::vector<std::string> active_tokens;
  std::vector<std::string> added_tokens;
  std::vector<std::string> removed_tokens;
  std::vector<std::string> missing_tokens;
  std::uint64_t revision = 0;
  bool changed = false;
};

/**
 * Find catalog misses without changing the active tokens.
 *
 * @param utility_catalog JSON object containing an object-valued `tokens` field.
 * @param class_tokens Utility tokens to inspect.
 * @return Unique unknown tokens in first-seen order.
 * @throws std::runtime_error if the catalog shape is invalid.
 */
GUIKITS_API std::vector<std::string> find_missing_tokens(
    const gUIkits::JsonValue& utility_catalog,
    const std::vector<std::string>& class_tokens);

/**
 * Incremental immediate-mode Tailwind-style utility compiler.
 *
 * Updates return all active tokens in cascade order for StyleEngine::set_utilities.
 */
class GUIKITS_API UtilityJit {
 public:
  explicit UtilityJit(gUIkits::JsonValue utility_whitelist,
                      UtilityJitOptions options = {});
  explicit UtilityJit(std::shared_ptr<const UtilityCatalog> utility_catalog,
                      UtilityJitOptions options = {});
  ~UtilityJit();

  UtilityJit(const UtilityJit&) = delete;
  UtilityJit& operator=(const UtilityJit&) = delete;
  UtilityJit(UtilityJit&&) noexcept;
  UtilityJit& operator=(UtilityJit&&) noexcept;

  UtilityCompileResult ensure_tokens(
      const std::vector<std::string>& class_tokens);
  UtilityCompileResult replace_tokens(
      const std::vector<std::string>& class_tokens);

  const UtilityCatalog& catalog() const;
  void reset();

  std::uint64_t revision() const;
  std::size_t active_token_count() const;
  bool contains(std::string_view token) const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace gUIkits::tailwind
