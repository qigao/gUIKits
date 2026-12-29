#include <gUIkits/tailwindcss.h>

#include <gUIkits/json_value.h>

#include <algorithm>
#include <set>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace gUIkits::tailwind {

namespace {

using TokenSet = std::set<std::string>;

TokenSet unique_tokens(const std::vector<std::string>& class_tokens,
                       const UtilityJitOptions& options) {
  if (class_tokens.size() > options.max_tokens_per_update) {
    throw std::length_error("utility update exceeds max_tokens_per_update");
  }

  TokenSet result;
  for (const auto& token : class_tokens) {
    if (token.size() > options.max_token_length) {
      throw std::length_error("utility token exceeds max_token_length");
    }
    if (!token.empty()) {
      result.insert(token);
    }
  }
  return result;
}

std::vector<std::string> set_difference(const TokenSet& lhs,
                                        const TokenSet& rhs) {
  std::vector<std::string> result;
  std::set_difference(lhs.begin(), lhs.end(), rhs.begin(), rhs.end(),
                      std::back_inserter(result));
  return result;
}

}  // namespace

struct UtilityCatalog::Impl {
  explicit Impl(gUIkits::JsonValue value, bool native_compiler)
      : utility_whitelist(std::move(value)),
        enable_native_compiler(native_compiler) {
    if (!utility_whitelist.contains("tokens") ||
        !utility_whitelist.at("tokens").is_object()) {
      throw std::invalid_argument(
          "utility whitelist must contain an object named 'tokens'");
    }
    const auto& tokens = utility_whitelist.at("tokens");
    for (auto it = tokens.begin(); it != tokens.end(); ++it) {
      if (it.value().contains("selector") || it.value().contains("media"))
        throw std::invalid_argument("expected structured target and variants for " + it.key());
    }
  }

  gUIkits::JsonValue utility_whitelist;
  bool enable_native_compiler = false;
};

UtilityCatalog::UtilityCatalog(gUIkits::JsonValue utility_whitelist,
                               bool enable_native_compiler)
    : impl_(std::make_unique<Impl>(std::move(utility_whitelist),
                                   enable_native_compiler)) {}

UtilityCatalog UtilityCatalog::native_only() {
  return UtilityCatalog(
      gUIkits::JsonValue{{"version", 1}, {"tokens", gUIkits::JsonValue::object()}},
      true);
}

UtilityCatalog::~UtilityCatalog() = default;
UtilityCatalog::UtilityCatalog(UtilityCatalog&&) noexcept = default;
UtilityCatalog& UtilityCatalog::operator=(UtilityCatalog&&) noexcept = default;

bool UtilityCatalog::contains(std::string_view token) const {
  if (impl_->utility_whitelist.at("tokens").contains(std::string(token))) {
    return true;
  }
  return impl_->enable_native_compiler &&
         compile_utility_token(token).has_value();
}

bool UtilityCatalog::native_compiler_enabled() const noexcept {
  return impl_->enable_native_compiler;
}

std::optional<CompiledUtilityRule> UtilityCatalog::compile(
    std::string_view token) const {
  if (!impl_->enable_native_compiler) return std::nullopt;
  return compile_utility_token(token);
}

const gUIkits::JsonValue& UtilityCatalog::definitions() const {
  return impl_->utility_whitelist;
}

struct UtilityJit::Impl {
  Impl(std::shared_ptr<const UtilityCatalog> catalog_value,
       UtilityJitOptions limits)
      : utility_catalog(std::move(catalog_value)), options(limits) {
    if (!utility_catalog) {
      throw std::invalid_argument("utility catalog must not be null");
    }
    if (options.max_token_length == 0 ||
        options.max_tokens_per_update == 0 ||
        options.max_active_tokens == 0) {
      throw std::invalid_argument("utility JIT limits must be non-zero");
    }
  }

  std::vector<std::string> ordered_tokens(const TokenSet& tokens) const {
    const auto& definitions = utility_catalog->definitions().at("tokens");
    std::vector<std::pair<std::int64_t, std::string>> keyed;
    keyed.reserve(tokens.size());
    for (const auto& token : tokens) {
      std::int64_t order = 0;
      const auto it = definitions.find(token);
      if (it != definitions.end() && it->contains("order")) {
        order = it->value("order", 0);
      } else if (const auto compiled = utility_catalog->compile(token)) {
        order = compiled->order;
      } else if (it != definitions.end()) {
        order = it->value("order", 0);
      }
      keyed.emplace_back(order, token);
    }
    std::sort(keyed.begin(), keyed.end(),
              [](const auto& lhs, const auto& rhs) {
                return lhs.first != rhs.first ? lhs.first < rhs.first
                                              : lhs.second < rhs.second;
              });
    std::vector<std::string> result;
    result.reserve(keyed.size());
    for (auto& entry : keyed) {
      result.push_back(std::move(entry.second));
    }
    return result;
  }

  UtilityCompileResult update(const std::vector<std::string>& class_tokens,
                              bool replace_active) {
    const TokenSet requested = unique_tokens(class_tokens, options);
    std::vector<std::string> missing;
    TokenSet valid_requested;
    for (const auto& token : requested) {
      if (utility_catalog->contains(token)) {
        valid_requested.insert(token);
      } else {
        missing.push_back(token);
      }
    }

    TokenSet next = replace_active ? valid_requested : active_tokens;
    if (!replace_active) {
      next.insert(valid_requested.begin(), valid_requested.end());
    }
    if (next.size() > options.max_active_tokens) {
      throw std::length_error("utility program exceeds max_active_tokens");
    }

    UtilityCompileResult result;
    result.added_tokens = set_difference(next, active_tokens);
    result.removed_tokens = set_difference(active_tokens, next);
    result.missing_tokens = missing;
    result.changed = next != active_tokens;

    if (result.changed) {
      active_tokens = std::move(next);
      ++program_revision;
    }

    result.active_tokens = ordered_tokens(active_tokens);
    result.revision = program_revision;
    return result;
  }

  std::shared_ptr<const UtilityCatalog> utility_catalog;
  UtilityJitOptions options;
  TokenSet active_tokens;
  std::uint64_t program_revision = 0;
};

UtilityJit::UtilityJit(gUIkits::JsonValue utility_whitelist,
                       UtilityJitOptions options)
    : UtilityJit(
          std::make_shared<const UtilityCatalog>(std::move(utility_whitelist)),
          options) {}

UtilityJit::UtilityJit(
    std::shared_ptr<const UtilityCatalog> utility_catalog,
    UtilityJitOptions options)
    : impl_(std::make_unique<Impl>(std::move(utility_catalog), options)) {}

UtilityJit::~UtilityJit() = default;
UtilityJit::UtilityJit(UtilityJit&&) noexcept = default;
UtilityJit& UtilityJit::operator=(UtilityJit&&) noexcept = default;

UtilityCompileResult UtilityJit::ensure_tokens(
    const std::vector<std::string>& class_tokens) {
  return impl_->update(class_tokens, false);
}

UtilityCompileResult UtilityJit::replace_tokens(
    const std::vector<std::string>& class_tokens) {
  return impl_->update(class_tokens, true);
}

const UtilityCatalog& UtilityJit::catalog() const { return *impl_->utility_catalog; }

void UtilityJit::reset() {
  const bool program_changed = !impl_->active_tokens.empty();
  impl_->active_tokens.clear();
  if (program_changed) {
    ++impl_->program_revision;
  }
}

std::uint64_t UtilityJit::revision() const {
  return impl_->program_revision;
}

std::size_t UtilityJit::active_token_count() const {
  return impl_->active_tokens.size();
}

bool UtilityJit::contains(std::string_view token) const {
  return impl_->utility_catalog->contains(token);
}

}  // namespace gUIkits::tailwind
