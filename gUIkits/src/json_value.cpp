#include <gUIkits/json_value.h>
#include <istream>
#include <ostream>
#include <memory>

#include <json_parser.h>

#include <cstdlib>
#include <cstring>

namespace gUIkits {

namespace {

using Node = std::unique_ptr<json_value_t, decltype(&json_free)>;

bool isIntegerToken(const char* txt, std::size_t len) {
    if (!txt || len == 0) return false;
    std::size_t i = 0;
    if (txt[0] == '-' || txt[0] == '+') ++i;
    if (i >= len) return false;
    for (; i < len; ++i) {
        if (txt[i] < '0' || txt[i] > '9') return false;
    }
    return true;
}

JsonValue fromSaltsNode(const json_value_t* node) {
    if (!node) return JsonValue(nullptr);
    switch (json_type(node)) {
        case JSON_NULL:
            return JsonValue(nullptr);
        case JSON_BOOL:
            return JsonValue(bool(json_bool(node)));
        case JSON_NUMBER: {
            std::size_t tokLen = 0;
            const char* tok = json_number_text(node, &tokLen);
            if (isIntegerToken(tok, tokLen)) {
                char* end = nullptr;
                const std::string s(tok, tokLen);
                errno = 0;
                const long long iv = std::strtoll(s.c_str(), &end, 10);
                if (errno == 0 && end == s.c_str() + s.size()) {
                    return JsonValue(static_cast<std::int64_t>(iv));
                }
            }
            return JsonValue(json_number(node));
        }
        case JSON_STRING: {
            const char* s = json_string(node);
            const std::size_t len = json_string_len(node);
            return JsonValue(std::string(s ? s : "", len));
        }
        case JSON_ARRAY: {
            const std::size_t n = json_array_size(node);
            JsonValue::Array arr;
            arr.reserve(n);
            for (std::size_t i = 0; i < n; ++i) {
                arr.push_back(fromSaltsNode(json_array_get(node, i)));
            }
            return JsonValue(std::move(arr));
        }
        case JSON_OBJECT: {
            const std::size_t n = json_object_size(node);
            JsonValue::Object obj;
            for (std::size_t i = 0; i < n; ++i) {
                const char* k = json_object_key(node, i);
                const std::size_t klen = json_object_key_len(node, i);
                obj.emplace(std::string(k ? k : "", klen), fromSaltsNode(json_object_value(node, i)));
            }
            return JsonValue(std::move(obj));
        }
    }
    throw std::runtime_error("Salts::JsonParser returned unknown JSON node type");
}

json_value_t* toSaltsNode(const JsonValue& val) {
    switch (val.kind()) {
        case JsonValue::Kind::Null:
            return json_create_null();
        case JsonValue::Kind::Bool:
            return json_create_bool(val.get<bool>());
        case JsonValue::Kind::Int:
            return json_create_int64(val.get<long long>());
        case JsonValue::Kind::Double:
            return json_create_number(val.get<double>());
        case JsonValue::Kind::String: {
            const auto& s = val.get_ref<const std::string&>();
            return json_create_string_n(s.data(), s.size());
        }
        case JsonValue::Kind::Array: {
            Node arr(json_create_array(), json_free);
            if (!arr) throw std::bad_alloc();
            for (const auto& item : val.as_array()) {
                json_value_t* child = toSaltsNode(item);
                if (!child || !json_array_add_checked(arr.get(), child)) {
                    json_free(child);
                    throw std::runtime_error("Salts::JsonParser failed to append array element");
                }
            }
            return arr.release();
        }
        case JsonValue::Kind::Object: {
            Node obj(json_create_object(), json_free);
            if (!obj) throw std::bad_alloc();
            for (const auto& [k, v] : val.as_object()) {
                json_value_t* child = toSaltsNode(v);
                if (!child || !json_object_add_n(obj.get(), k.data(), k.size(), child)) {
                    json_free(child);
                    throw std::runtime_error("Salts::JsonParser failed to insert object property");
                }
            }
            return obj.release();
        }
    }
    throw std::runtime_error("Unknown JsonValue kind");
}

} // namespace

JsonValue::JsonValue(std::initializer_list<JsonValue> init) {
    bool isObj = init.size() > 0;
    for (const auto& elem : init) {
        if (!elem.is_array() || elem.size() != 2 || !elem[std::size_t{0}].is_string()) {
            isObj = false;
            break;
        }
    }
    if (isObj) {
        Object obj;
        for (const auto& elem : init) {
            obj[elem[std::size_t{0}].get_ref<const std::string&>()] = elem[std::size_t{1}];
        }
        data_ = std::move(obj);
    } else {
        data_ = Array(init);
    }
}

JsonValue JsonValue::parse(std::string_view jsonText) {
    if (jsonText.empty()) {
        throw std::runtime_error("Empty JSON input");
    }
    if (jsonText.find('\0') != std::string_view::npos) {
        throw std::runtime_error("JSON input contains embedded NUL byte");
    }
    Node root(json_parse(jsonText.data(), jsonText.size()), json_free);
    if (!root) {
        const char* err = json_get_error();
        throw std::runtime_error(err && *err ? std::string(err) : "Salts::JsonParser syntax error");
    }
    return fromSaltsNode(root.get());
}

JsonValue JsonValue::parse(std::istream& input) {
    const std::string text{std::istreambuf_iterator<char>(input), {}};
    if (input.bad()) throw std::runtime_error("Failed to read JSON");
    return parse(text);
}

std::istream& operator>>(std::istream& input, JsonValue& value) {
    value = JsonValue::parse(input);
    return input;
}

std::ostream& operator<<(std::ostream& output, const JsonValue& value) {
    return output << value.dump();
}

std::string JsonValue::dump(int indent) const {
    Node node(toSaltsNode(*this), json_free);
    if (!node) throw std::runtime_error("Salts::JsonParser failed to build DOM for serialization");
    std::size_t outLen = 0;
    std::unique_ptr<char, decltype(&json_serialize_free)> serialized(
        indent < 0 ? json_serialize(node.get(), &outLen) : json_serialize_pretty(node.get(), &outLen),
        json_serialize_free);
    if (!serialized) throw std::runtime_error("Salts::JsonParser json_serialize failed");
    return std::string(serialized.get(), outLen);
}

JsonValue::Kind JsonValue::kind() const noexcept {
    if (is_null()) return Kind::Null;
    if (is_boolean()) return Kind::Bool;
    if (is_number_integer()) return Kind::Int;
    if (is_number_float()) return Kind::Double;
    if (is_string()) return Kind::String;
    if (is_array()) return Kind::Array;
    return Kind::Object;
}

std::size_t JsonValue::size() const noexcept {
    if (is_array()) return std::get<Array>(data_).size();
    if (is_object()) return std::get<Object>(data_).size();
    if (is_null()) return 0;
    return 1;
}

bool JsonValue::empty() const noexcept {
    if (is_null()) return true;
    if (is_array()) return std::get<Array>(data_).empty();
    if (is_object()) return std::get<Object>(data_).empty();
    if (is_string()) return std::get<std::string>(data_).empty();
    return false;
}

void JsonValue::clear() noexcept {
    if (is_array()) std::get<Array>(data_).clear();
    else if (is_object()) std::get<Object>(data_).clear();
    else if (is_string()) std::get<std::string>(data_).clear();
    else data_ = nullptr;
}

bool JsonValue::contains(std::string_view key) const noexcept {
    if (!is_object()) return false;
    return std::get<Object>(data_).find(key) != std::get<Object>(data_).end();
}

JsonValue& JsonValue::operator[](const std::string& key) {
    if (is_null()) data_ = Object{};
    if (!is_object()) throw std::runtime_error("JsonValue::operator[key] on non-object");
    return std::get<Object>(data_)[key];
}

const JsonValue& JsonValue::operator[](const std::string& key) const {
    return at(key);
}

const JsonValue& JsonValue::at(std::string_view key) const {
    if (!is_object()) throw std::runtime_error("JsonValue::at(key) on non-object");
    const auto& obj = std::get<Object>(data_);
    auto it = obj.find(key);
    if (it == obj.end()) throw std::out_of_range("JsonValue missing key: " + std::string(key));
    return it->second;
}

JsonValue& JsonValue::at(std::string_view key) {
    if (!is_object()) throw std::runtime_error("JsonValue::at(key) on non-object");
    auto& obj = std::get<Object>(data_);
    auto it = obj.find(key);
    if (it == obj.end()) throw std::out_of_range("JsonValue missing key: " + std::string(key));
    return it->second;
}

std::size_t JsonValue::erase(const std::string& key) {
    if (!is_object()) throw std::runtime_error("JsonValue::erase(key) on non-object");
    return std::get<Object>(data_).erase(key);
}

JsonValue& JsonValue::operator[](std::size_t index) {
    if (!is_array()) throw std::runtime_error("JsonValue::operator[index] on non-array");
    auto& arr = std::get<Array>(data_);
    if (index >= arr.size()) throw std::out_of_range("JsonValue array index out of range");
    return arr[index];
}

const JsonValue& JsonValue::operator[](std::size_t index) const {
    if (!is_array()) throw std::runtime_error("JsonValue::operator[index] on non-array");
    const auto& arr = std::get<Array>(data_);
    if (index >= arr.size()) throw std::out_of_range("JsonValue array index out of range");
    return arr[index];
}

void JsonValue::push_back(JsonValue val) {
    if (is_null()) data_ = Array{};
    if (!is_array()) throw std::runtime_error("JsonValue::push_back on non-array");
    std::get<Array>(data_).push_back(std::move(val));
}

JsonValue::const_iterator JsonValue::begin() const {
    if (is_array()) return const_iterator(std::get<Array>(data_).begin());
    if (is_object()) return const_iterator(std::get<Object>(data_).begin());
    return const_iterator{};
}

JsonValue::const_iterator JsonValue::end() const {
    if (is_array()) return const_iterator(std::get<Array>(data_).end());
    if (is_object()) return const_iterator(std::get<Object>(data_).end());
    return const_iterator{};
}

JsonValue::iterator JsonValue::begin() {
    if (is_array()) return iterator(std::get<Array>(data_).begin());
    if (is_object()) return iterator(std::get<Object>(data_).begin());
    return iterator{};
}

JsonValue::iterator JsonValue::end() {
    if (is_array()) return iterator(std::get<Array>(data_).end());
    if (is_object()) return iterator(std::get<Object>(data_).end());
    return iterator{};
}

JsonValue::const_iterator JsonValue::find(std::string_view key) const {
    if (!is_object()) return const_iterator{};
    const auto& obj = std::get<Object>(data_);
    return const_iterator(obj.find(key));
}

bool JsonValue::operator==(const JsonValue& rhs) const {
    if (is_number() && rhs.is_number()) {
        return get<double>() == rhs.get<double>();
    }
    return data_ == rhs.data_;
}

bool JsonValue::operator<(const JsonValue& rhs) const {
    if (is_number() && rhs.is_number()) return get<double>() < rhs.get<double>();
    if (is_string() && rhs.is_string()) return std::get<std::string>(data_) < std::get<std::string>(rhs.data_);
    return static_cast<int>(kind()) < static_cast<int>(rhs.kind());
}

} // namespace gUIkits
