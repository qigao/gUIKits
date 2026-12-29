#pragma once

#include <gUIkits/export.h>

#include <graphics/types.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>

namespace gUIkits::expression {
class AstExpressionProgram;
}

namespace gUIkits {

class GUIKITS_API Box;
class GUIKITS_API Element;
class GUIKITS_API BoxPreparedMutation;
class GUIKITS_API UiBindingRuntime;
class GUIKITS_API UiDocumentInstantiator;
class GUIKITS_API WidgetRegistry;
struct GUIKITS_API UiNodeDefinition;

using UiBindingId = std::uint64_t;
using UiScalarValue = std::variant<std::string, double, bool>;

struct UiListItem {
  std::string key;
  std::unordered_map<std::string, UiScalarValue> fields;

  bool operator==(const UiListItem& other) const noexcept {
    return key == other.key && fields == other.fields;
  }
  bool operator!=(const UiListItem& other) const noexcept {
    return !(*this == other);
  }

  std::string field_string(const std::string& name,
                           const std::string& fallback = {}) const;
  bool field_bool(const std::string& name, bool fallback = false) const;
  double field_number(const std::string& name, double fallback = 0.0) const;
};

using UiListModel = std::vector<UiListItem>;

struct UiBindingHandle {
  UiBindingId id = 0;

  explicit operator bool() const { return id != 0; }
};

struct UiBindingStats {
  std::size_t binding_count = 0;
  std::uint64_t update_count = 0;
  std::uint64_t evaluation_count = 0;
};

struct UiRepeatOptions {
  std::size_t key_capacity = 1024;
  bool virtualized = false;
  float item_height = 0.0f;
  float gap = 0.0f;
  std::size_t overscan = 3;
};

/**
 * Typed input store for UI bindings.
 *
 * The context is single-threaded. Mutating an input invalidates only bindings
 * that depend on that input; unchanged values do not advance their version.
 */
class GUIKITS_API UiDataContext {
 public:
  static constexpr std::size_t kMaxListItems = 100000;

  void set_number(const std::string& name, double value);
  void set_bool(const std::string& name, bool value);
  void set_string(const std::string& name, std::string value);
  void set_list(const std::string& name, UiListModel items);
  double number(const std::string& name) const;
  bool boolean(const std::string& name) const;
  const std::string& string(const std::string& name) const;
  const UiListModel& list(const std::string& name) const;
  bool erase(const std::string& name);
  bool contains(const std::string& name) const;
  std::uint64_t revision() const;

 private:
  friend class BoxPreparedMutation;
  friend class UiBindingRuntime;
  // BoxPreparedMutation validates schema and revision first. These helpers
  // mutate existing storage without allocation or callback dispatch.
  bool commit_existing_number(const std::string& name, double value) noexcept;
  bool commit_existing_bool(const std::string& name, bool value) noexcept;
  bool commit_existing_string(const std::string& name,
                              std::string& value) noexcept;
  bool commit_existing_list(const std::string& name,
                            UiListModel& value) noexcept;
  struct Impl;
  explicit UiDataContext(std::function<void()> invalidated);
  ~UiDataContext();

  UiDataContext(const UiDataContext&) = delete;
  UiDataContext& operator=(const UiDataContext&) = delete;

  std::unique_ptr<Impl> impl_;
};

/**
 * Projects typed C++ data into the gUIkits rectangle tree.
 *
 * Numeric and boolean expressions are parsed once into an immutable AST. String
 * bindings are direct typed references. A target is exclusively owned by one
 * binding until unbind() or clear() restores its previous value.
 */
class GUIKITS_API UiBindingTargets {
 public:
  UiBindingHandle bind_class(Element& target, std::string class_name,
                             std::string bool_expression);
  UiBindingHandle bind_classes(Element& target, std::string string_input);
  UiBindingHandle bind_utility(Element& target, std::string utility,
                               std::string bool_expression);
  UiBindingHandle bind_utilities(Element& target, std::string string_input);
  UiBindingHandle bind_attribute(Element& target, std::string attribute,
                                 std::string string_input);
  UiBindingHandle bind_attribute(Element& target, std::string attribute,
                                 std::string bool_expression,
                                 std::string true_value,
                                 std::string false_value);
  UiBindingHandle bind_text(Element& target, std::string string_input);
  UiBindingHandle bind_value(Element& target, std::string string_input);
  UiBindingHandle bind_checked(Element& target, std::string bool_input);
  UiBindingHandle bind_selected(Element& target, std::string string_input);
  UiBindingHandle bind_visible(Element& target, std::string bool_expression);
  UiBindingHandle bind_disabled(Element& target, std::string bool_expression);
  UiBindingHandle bind_custom_property(Element& target, std::string property,
                                       std::string string_input);
  UiBindingHandle bind_custom_property(Element& target, std::string property,
                                       std::string number_expression,
                                       std::string suffix);
  UiBindingHandle bind_style_number(Element& target, std::string property,
                                    std::string number_expression);

  using RepeatItemClickCallback =
      std::function<void(const std::string& key, Element& row)>;
  void set_repeat_item_click_callback(Element& repeat_host,
                                      RepeatItemClickCallback callback);

  bool unbind(UiBindingId id);
  void clear();

 private:
  friend class UiBindingRuntime;
  explicit UiBindingTargets(UiBindingRuntime& runtime);

  UiBindingRuntime* runtime_ = nullptr;
};

class GUIKITS_API UiBindingRuntime {
 public:
  explicit UiBindingRuntime(std::function<void()> invalidated = {});
  ~UiBindingRuntime();

  UiBindingRuntime(const UiBindingRuntime&) = delete;
  UiBindingRuntime& operator=(const UiBindingRuntime&) = delete;

  UiDataContext& inputs();
  const UiDataContext& inputs() const;
  UiBindingTargets& targets();
  const UiBindingTargets& targets() const;

  bool update();
  bool is_updating() const noexcept;
  /// Allocation-free target-ownership query used by Box retirement preflight.
  /// The pointer is compared by identity and is never dereferenced.
  bool has_binding_target(const Element *element) const noexcept;
  UiBindingStats stats() const;
  std::uint64_t expression_compile_count() const;

 private:
  friend class UiBindingTargets;
  friend class UiDocumentInstantiator;
  friend class Box;

  struct TransactionCheckpoint {
    std::size_t binding_count = 0;
    UiBindingId next_id = 0;
    bool active = false;
  };

  // In-place structural destruction is staged by Box, not by a caller with
  // free access to Binding handles. A prevalidated target set can be removed
  // without restoring state only when all target Elements are being destroyed.
  bool can_retire_target_set(
      const std::unordered_set<Element *> &targets) const noexcept;
  void discard_retired_target_set(
      const std::unordered_set<Element *> &targets) noexcept;

  TransactionCheckpoint begin_transaction();
  void commit_transaction(TransactionCheckpoint& checkpoint);
  void rollback_transaction(TransactionCheckpoint& checkpoint) noexcept;
  UiBindingHandle bind_compiled_class(
      Element& target, std::string class_name,
      const std::vector<std::string>& dependencies,
      std::shared_ptr<const gUIkits::expression::AstExpressionProgram> program);
  UiBindingHandle bind_compiled_visible(
      Element& target,
      const std::vector<std::string>& dependencies,
      std::shared_ptr<const gUIkits::expression::AstExpressionProgram> program);
  UiBindingHandle bind_compiled_disabled(
      Element& target,
      const std::vector<std::string>& dependencies,
      std::shared_ptr<const gUIkits::expression::AstExpressionProgram> program);
  UiBindingHandle bind_repeat(
      Box& box, Element& host, std::string list_input, std::string key_field,
      std::string item_alias, const UiNodeDefinition& template_root,
      const WidgetRegistry* registry, UiRepeatOptions options = {});

  struct Impl;
  std::unique_ptr<Impl> impl_;
  UiBindingTargets targets_;
};

}  // namespace gUIkits
