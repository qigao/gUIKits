#pragma once

#include <gUIkits/json_value.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace gUIkits::tailwind {

class UtilityCatalog {
 public:
  explicit UtilityCatalog(gUIkits::JsonValue utility_whitelist);
  ~UtilityCatalog();

  UtilityCatalog(const UtilityCatalog&) = delete;
  UtilityCatalog& operator=(const UtilityCatalog&) = delete;
  UtilityCatalog(UtilityCatalog&&) noexcept;
  UtilityCatalog& operator=(UtilityCatalog&&) noexcept;

  bool contains(std::string_view token) const;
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

// Complete snapshot suitable for atomically replacing one runtime stylesheet.
struct UtilityCompileResult {
#ifdef GUIKITS_LEGACY_STYLES
  std::string stylesheet;
#endif
  std::vector<std::string> active_tokens;
  std::vector<std::string> added_tokens;
  std::vector<std::string> removed_tokens;
  std::vector<std::string> missing_tokens;
  std::uint64_t revision = 0;
  bool changed = false;
};

#ifdef GUIKITS_LEGACY_STYLES
/**
 * Compile Tailwind-style catalog tokens into deterministic CSS.
 *
 * @param utility_catalog JSON object containing an object-valued `tokens` field.
 * @param class_tokens Utility tokens to emit in the supplied order; duplicates
 *        are ignored.
 * @return CSS rules for known tokens. Unknown tokens emit no rule.
 * @throws std::runtime_error if the catalog shape is invalid.
 */
std::string emit_css(const gUIkits::JsonValue& utility_catalog,
                     const std::vector<std::string>& class_tokens);

#endif
/**
 * Find catalog misses without compiling CSS.
 *
 * @param utility_catalog JSON object containing an object-valued `tokens` field.
 * @param class_tokens Utility tokens to inspect.
 * @return Unique unknown tokens in first-seen order.
 * @throws std::runtime_error if the catalog shape is invalid.
 */
std::vector<std::string> find_missing_tokens(
    const gUIkits::JsonValue& utility_catalog,
    const std::vector<std::string>& class_tokens);

/**
 * Incremental immediate-mode Tailwind-style utility compiler.
 *
 * Definitions are compiled lazily and cached per token. The compiler owns no
 * UI tree or stylesheet slot; callers remain responsible for applying the
 * returned complete snapshot.
 */
class UtilityJit {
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

  // The UI consumes structured definitions. CSS text is only materialized
  // for callers of the legacy export API.
  UtilityCompileResult replace_native_tokens(const std::vector<std::string>& tokens);
  const UtilityCatalog& catalog() const;
  void reset();

#ifdef GUIKITS_LEGACY_STYLES
  const std::string& stylesheet() const;
#endif
  std::uint64_t revision() const;
  std::size_t active_token_count() const;
  std::size_t cached_token_count() const;
  bool contains(std::string_view token) const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace gUIkits::tailwind
