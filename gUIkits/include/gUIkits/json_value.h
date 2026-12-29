#pragma once

#include <gUIkits/export.h>

#include <cmath>
#include <iosfwd>
#include <iterator>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace gUIkits {

/// Lightweight C++17 JSON DOM backed by Salts::JsonParser (`json_parser.h`).
/// Fails fast on invalid JSON syntax or mismatched value conversions.
class GUIKITS_API JsonValue {
public:
    enum class Kind {
        Null,
        Bool,
        Int,
        Double,
        String,
        Array,
        Object
    };

    using Array = std::vector<JsonValue>;
    using Object = std::map<std::string, JsonValue, std::less<>>;
    using Storage = std::variant<std::nullptr_t, bool, std::int64_t, double, std::string, Array, Object>;

    JsonValue() noexcept : data_(nullptr) {}
    JsonValue(std::nullptr_t) noexcept : data_(nullptr) {}
    JsonValue(bool v) noexcept : data_(v) {}
    JsonValue(int v) noexcept : data_(static_cast<std::int64_t>(v)) {}
    JsonValue(long v) noexcept : data_(static_cast<std::int64_t>(v)) {}
    JsonValue(long long v) noexcept : data_(static_cast<std::int64_t>(v)) {}
    JsonValue(unsigned int v) noexcept : data_(static_cast<std::int64_t>(v)) {}
    JsonValue(unsigned long v) noexcept : data_(static_cast<std::int64_t>(v)) {}
    JsonValue(unsigned long long v) noexcept : data_(static_cast<std::int64_t>(v)) {}
    JsonValue(float v) noexcept : data_(static_cast<double>(v)) {}
    JsonValue(double v) noexcept : data_(v) {}
    JsonValue(const char* s) : data_(std::string(s ? s : "")) {}
    JsonValue(std::string s) noexcept : data_(std::move(s)) {}
    JsonValue(std::string_view s) : data_(std::string(s)) {}
    JsonValue(Array arr) noexcept : data_(std::move(arr)) {}
    JsonValue(Object obj) noexcept : data_(std::move(obj)) {}

    template <typename T, typename = std::enable_if_t<std::is_convertible_v<T, JsonValue>>>
    JsonValue(const std::vector<T>& vec) {
        Array arr;
        arr.reserve(vec.size());
        for (const auto& item : vec) arr.emplace_back(item);
        data_ = std::move(arr);
    }

    JsonValue(std::initializer_list<JsonValue> init);

    static JsonValue object() { return JsonValue(Object{}); }
    static JsonValue array() { return JsonValue(Array{}); }
    static JsonValue array(std::initializer_list<JsonValue> init) {
        return JsonValue(Array(init));
    }

    /// Parses JSON via Salts::JsonParser. Throws std::runtime_error on any syntax error.
    static JsonValue parse(std::string_view jsonText);

    /// Serializes JSON via Salts::JsonParser (`json_serialize`).
    std::string dump(int indent = -1) const;
    static JsonValue parse(std::istream& input);
    friend GUIKITS_API std::istream& operator>>(std::istream& input, JsonValue& value);
    friend GUIKITS_API std::ostream& operator<<(std::ostream& output, const JsonValue& value);

    Kind kind() const noexcept;
    bool is_null() const noexcept { return std::holds_alternative<std::nullptr_t>(data_); }
    bool is_boolean() const noexcept { return std::holds_alternative<bool>(data_); }
    bool is_number_integer() const noexcept { return std::holds_alternative<std::int64_t>(data_); }
    bool is_number_float() const noexcept { return std::holds_alternative<double>(data_); }
    bool is_number() const noexcept { return is_number_integer() || is_number_float(); }
    bool is_string() const noexcept { return std::holds_alternative<std::string>(data_); }
    bool is_array() const noexcept { return std::holds_alternative<Array>(data_); }
    bool is_object() const noexcept { return std::holds_alternative<Object>(data_); }

    std::size_t size() const noexcept;
    bool empty() const noexcept;
    void clear() noexcept;

    // Object access
    bool contains(std::string_view key) const noexcept;
    JsonValue& operator[](const std::string& key);
    JsonValue& operator[](const char* key) { return (*this)[std::string(key)]; }
    const JsonValue& operator[](const std::string& key) const;
    const JsonValue& operator[](const char* key) const { return (*this)[std::string(key)]; }
    const JsonValue& at(std::string_view key) const;
    JsonValue& at(std::string_view key);
    std::size_t erase(const std::string& key);

    // Array access
    JsonValue& back() { return as_array().at(size() - 1); }
    const JsonValue& back() const { return as_array().at(size() - 1); }
    JsonValue& operator[](std::size_t index);
    const JsonValue& operator[](std::size_t index) const;
    JsonValue& operator[](int index) { return (*this)[static_cast<std::size_t>(index)]; }
    const JsonValue& operator[](int index) const { return (*this)[static_cast<std::size_t>(index)]; }
    void push_back(JsonValue val);
    void emplace_back(JsonValue val) { push_back(std::move(val)); }

    // Typed extraction (fail-fast: throws std::runtime_error on type mismatch)
    template <typename T>
    T get() const {
        if constexpr (std::is_same_v<T, JsonValue>) return *this;
        else if constexpr (std::is_same_v<T, std::vector<std::string>> ||
                           std::is_same_v<T, std::vector<int>>) {
            T result;
            result.reserve(as_array().size());
            for (const auto& item : as_array()) result.push_back(item.get<typename T::value_type>());
            return result;
        } else if constexpr (std::is_integral_v<T>) {
            if (!is_number_integer()) throw std::runtime_error("Expected integer");
            return static_cast<T>(std::get<std::int64_t>(data_));
        } else {
            static_assert(!sizeof(T), "Unsupported JSON conversion");
        }
    }

    template <typename Ref>
    Ref get_ref() const;

    template <typename T>
    T value(std::string_view key, const T& fallback) const {
        if (!is_object()) return fallback;
        const auto& obj = std::get<Object>(data_);
        auto it = obj.find(key);
        if (it == obj.end() || it->second.is_null()) return fallback;
        return it->second.get<T>();
    }

    std::string value(std::string_view key, const char* fallback) const {
        return value<std::string>(key, std::string(fallback ? fallback : ""));
    }

    // Unified iterator supporting array range-for and object it.key()/it.value()
    class const_iterator {
    public:
        using difference_type = std::ptrdiff_t;
        using value_type = JsonValue;
        using pointer = const JsonValue*;
        using reference = const JsonValue&;
        using iterator_category = std::bidirectional_iterator_tag;

        const_iterator() = default;
        explicit const_iterator(Array::const_iterator ait) : mode_(Mode::Arr), ait_(ait) {}
        explicit const_iterator(Object::const_iterator oit) : mode_(Mode::Obj), oit_(oit) {}

        const JsonValue& operator*() const {
            return mode_ == Mode::Arr ? *ait_ : oit_->second;
        }
        const JsonValue* operator->() const { return &(**this); }
        const std::string& key() const {
            if (mode_ != Mode::Obj) throw std::runtime_error("JsonValue::iterator::key() requires object");
            return oit_->first;
        }
        const JsonValue& value() const { return **this; }

        const_iterator& operator++() {
            if (mode_ == Mode::Arr) ++ait_;
            else if (mode_ == Mode::Obj) ++oit_;
            return *this;
        }
        const_iterator operator++(int) { auto tmp = *this; ++(*this); return tmp; }
        const_iterator& operator--() {
            if (mode_ == Mode::Arr) --ait_;
            else if (mode_ == Mode::Obj) --oit_;
            return *this;
        }

        bool operator==(const const_iterator& other) const {
            if (mode_ != other.mode_) return false;
            if (mode_ == Mode::Arr) return ait_ == other.ait_;
            if (mode_ == Mode::Obj) return oit_ == other.oit_;
            return true;
        }
        bool operator!=(const const_iterator& other) const { return !(*this == other); }

    private:
        enum class Mode { Empty, Arr, Obj };
        Mode mode_ = Mode::Empty;
        Array::const_iterator ait_{};
        Object::const_iterator oit_{};
    };

    class iterator {
    public:
        using difference_type = std::ptrdiff_t;
        using value_type = JsonValue;
        using pointer = JsonValue*;
        using reference = JsonValue&;
        using iterator_category = std::bidirectional_iterator_tag;

        iterator() = default;
        explicit iterator(Array::iterator ait) : mode_(Mode::Arr), ait_(ait) {}
        explicit iterator(Object::iterator oit) : mode_(Mode::Obj), oit_(oit) {}

        JsonValue& operator*() const {
            return mode_ == Mode::Arr ? *ait_ : oit_->second;
        }
        JsonValue* operator->() const { return &(**this); }
        const std::string& key() const {
            if (mode_ != Mode::Obj) throw std::runtime_error("JsonValue::iterator::key() requires object");
            return oit_->first;
        }
        JsonValue& value() const { return **this; }

        iterator& operator++() {
            if (mode_ == Mode::Arr) ++ait_;
            else if (mode_ == Mode::Obj) ++oit_;
            return *this;
        }
        iterator operator++(int) { auto tmp = *this; ++(*this); return tmp; }
        iterator& operator--() {
            if (mode_ == Mode::Arr) --ait_;
            else if (mode_ == Mode::Obj) --oit_;
            return *this;
        }

        bool operator==(const iterator& other) const {
            if (mode_ != other.mode_) return false;
            if (mode_ == Mode::Arr) return ait_ == other.ait_;
            if (mode_ == Mode::Obj) return oit_ == other.oit_;
            return true;
        }
        bool operator!=(const iterator& other) const { return !(*this == other); }

    private:
        enum class Mode { Empty, Arr, Obj };
        Mode mode_ = Mode::Empty;
        Array::iterator ait_{};
        Object::iterator oit_{};
    };

    const_iterator begin() const;
    const_iterator end() const;
    iterator begin();
    iterator end();
    const_iterator find(std::string_view key) const;

    Object& as_object() {
        if (!is_object()) throw std::runtime_error("JsonValue is not an object");
        return std::get<Object>(data_);
    }
    const Object& as_object() const {
        if (!is_object()) throw std::runtime_error("JsonValue is not an object");
        return std::get<Object>(data_);
    }
    const Array& as_array() const {
        if (!is_array()) throw std::runtime_error("JsonValue is not an array");
        return std::get<Array>(data_);
    }
    Array& as_array() {
        if (!is_array()) throw std::runtime_error("JsonValue is not an array");
        return std::get<Array>(data_);
    }

    bool operator==(const JsonValue& rhs) const;
    bool operator!=(const JsonValue& rhs) const { return !(*this == rhs); }
    bool operator<(const JsonValue& rhs) const;
    bool operator>(const JsonValue& rhs) const { return rhs < *this; }

    bool operator==(std::string_view s) const {
        return is_string() && std::get<std::string>(data_) == s;
    }
    bool operator!=(std::string_view s) const { return !(*this == s); }
    bool operator==(const char* s) const {
        return is_string() && s && std::get<std::string>(data_) == s;
    }
    bool operator!=(const char* s) const { return !(*this == s); }
    bool operator==(const std::string& s) const {
        return is_string() && std::get<std::string>(data_) == s;
    }
    bool operator!=(const std::string& s) const { return !(*this == s); }

private:
    Storage data_;
};

template <>
inline bool JsonValue::get<bool>() const {
    if (!is_boolean()) throw std::runtime_error("JsonValue: expected boolean");
    return std::get<bool>(data_);
}

template <>
inline int JsonValue::get<int>() const {
    if (is_number_integer()) return static_cast<int>(std::get<std::int64_t>(data_));
    if (is_number_float()) return static_cast<int>(std::get<double>(data_));
    throw std::runtime_error("JsonValue: expected number for int");
}

template <>
inline long long JsonValue::get<long long>() const {
    if (is_number_integer()) return static_cast<long long>(std::get<std::int64_t>(data_));
    if (is_number_float()) return static_cast<long long>(std::get<double>(data_));
    throw std::runtime_error("JsonValue: expected number for long long");
}

template <>
inline std::size_t JsonValue::get<std::size_t>() const {
    if (is_number_integer()) return static_cast<std::size_t>(std::get<std::int64_t>(data_));
    if (is_number_float()) return static_cast<std::size_t>(std::get<double>(data_));
    throw std::runtime_error("JsonValue: expected number for size_t");
}

template <>
inline float JsonValue::get<float>() const {
    if (is_number_float()) return static_cast<float>(std::get<double>(data_));
    if (is_number_integer()) return static_cast<float>(std::get<std::int64_t>(data_));
    throw std::runtime_error("JsonValue: expected number for float");
}

template <>
inline double JsonValue::get<double>() const {
    if (is_number_float()) return std::get<double>(data_);
    if (is_number_integer()) return static_cast<double>(std::get<std::int64_t>(data_));
    throw std::runtime_error("JsonValue: expected number for double");
}

template <>
inline std::string JsonValue::get<std::string>() const {
    if (!is_string()) throw std::runtime_error("JsonValue: expected string");
    return std::get<std::string>(data_);
}

template <>
inline const std::string& JsonValue::get_ref<const std::string&>() const {
    if (!is_string()) throw std::runtime_error("JsonValue: expected string ref");
    return std::get<std::string>(data_);
}

} // namespace gUIkits
