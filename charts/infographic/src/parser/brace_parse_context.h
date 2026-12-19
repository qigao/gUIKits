#pragma once

#include <infographic/ir/unified_infographic.h>
#include <cstdint>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace flex::modules::infographic::detail {

// These four records are Lemon %type payloads living inside YYMINORTYPE. Lemon declares
// its union locals without initialisation, so every member must stay trivially default
// constructible: no default member initialisers here.
struct TokenSpan {
    uint32_t str_id;
    double number_val;
    int line;
    int column;
    bool bool_val;
};

enum class PropValKind : uint8_t {
    String = 0,
    Number,
    Bool,
    Color,
    ColorList,
    Array
};

struct PropValuePod {
    PropValKind kind;
    uint32_t handle;
    double number_val;
    bool bool_val;
    int line;
    int column;
};

struct ArrayElemPod {
    bool is_object;
    uint32_t handle;
    int line;
    int column;
};

struct ParsedProp {
    uint32_t key_str_id;
    int key_line;
    int key_col;
    PropValuePod val;
};

struct ParsedArray {
    std::vector<uint32_t> object_item_ids;
    std::vector<uint32_t> scalar_str_ids;
    bool has_objects = false;
    bool has_scalars = false;
};

class BraceParseContext {
public:
    BraceParseContext() {
        strings_.emplace_back("");
    }

    uint32_t intern_string(std::string s) {
        const auto id = static_cast<uint32_t>(strings_.size());
        strings_.push_back(std::move(s));
        return id;
    }

    const std::string& str(uint32_t id) const { return strings_[id]; }

    uint32_t new_prop_list() {
        prop_lists_.emplace_back();
        return static_cast<uint32_t>(prop_lists_.size() - 1);
    }
    void push_prop(uint32_t list_id, ParsedProp p) {
        prop_lists_[list_id].push_back(p);
    }

    uint32_t new_color_list(uint32_t first_str_id) {
        str_lists_.push_back({first_str_id});
        return static_cast<uint32_t>(str_lists_.size() - 1);
    }
    void push_color(uint32_t list_id, uint32_t color_str_id) {
        str_lists_[list_id].push_back(color_str_id);
    }

    uint32_t new_array() {
        arrays_.emplace_back();
        return static_cast<uint32_t>(arrays_.size() - 1);
    }
    void push_array_elem(uint32_t arr_id, ArrayElemPod elem) {
        ParsedArray& arr = arrays_[arr_id];
        if (elem.is_object) {
            arr.has_objects = true;
            arr.object_item_ids.push_back(elem.handle);
        } else {
            arr.has_scalars = true;
            arr.scalar_str_ids.push_back(elem.handle);
        }
    }

    uint32_t scalar_to_string_id(const PropValuePod& v) {
        if (v.kind == PropValKind::String || v.kind == PropValKind::Color) return v.handle;
        if (v.kind == PropValKind::Bool) return intern_string(v.bool_val ? "true" : "false");
        if (v.kind == PropValKind::Number) {
            std::ostringstream oss;
            oss << v.number_val;
            return intern_string(oss.str());
        }
        return 0;
    }

    void bind_header(const TokenSpan& kw, const TokenSpan& tpl) {
        if (has_error_) return;
        if (str(kw.str_id) != "infographic") {
            report_error(kw.line, kw.column,
                         "Expected 'infographic' header keyword, got '" + str(kw.str_id) + "'");
            return;
        }
        const std::string& tpl_name = str(tpl.str_id);
        auto resolved = try_resolve_template(tpl_name);
        if (!resolved) {
            report_error(tpl.line, tpl.column, "Unrecognized template name: '" + tpl_name + "'");
            return;
        }
        result_ = std::make_unique<UnifiedInfographic>();
        result_->template_type = resolved->type;
        result_->category      = resolved->descriptor.category;
        result_->descriptor    = resolved->descriptor;
        result_->set_prop("_raw_template", tpl_name);
    }

    uint32_t build_data_item(uint32_t prop_list_id) {
        auto item = std::make_unique<DataItem>();
        if (!has_error_) {
            for (const ParsedProp& p : prop_lists_[prop_list_id]) {
                apply_item_prop(*item, p);
                if (has_error_) break;
            }
        }
        items_.push_back(std::move(item));
        return static_cast<uint32_t>(items_.size() - 1);
    }

    void apply_top_block(const TokenSpan& block_kw, uint32_t prop_list_id) {
        if (has_error_ || !result_) return;
        const std::string& blk = str(block_kw.str_id);
        if (blk == "data") {
            for (const ParsedProp& p : prop_lists_[prop_list_id]) {
                apply_data_prop(p);
                if (has_error_) return;
            }
        } else if (blk == "theme") {
            for (const ParsedProp& p : prop_lists_[prop_list_id]) {
                apply_theme_prop(p);
                if (has_error_) return;
            }
        } else {
            report_error(block_kw.line, block_kw.column,
                         "Unknown top-level block '" + blk + "' (expected 'data' or 'theme')");
        }
    }

    void on_syntax_error(const TokenSpan& tok) {
        if (has_error_) return;
        const std::string token_text = tok.str_id ? (" near '" + str(tok.str_id) + "'") : "";
        report_error(tok.line, tok.column, "Syntax error in infographic DSL" + token_text);
    }

    void report_error(int line, int col, std::string msg) {
        if (has_error_) return;
        has_error_ = true;
        err_line_  = line;
        err_col_   = col;
        err_msg_   = std::move(msg);
    }

    bool has_error() const noexcept { return has_error_; }
    int error_line() const noexcept { return err_line_; }
    int error_column() const noexcept { return err_col_; }
    const std::string& error_message() const noexcept { return err_msg_; }
    std::unique_ptr<UnifiedInfographic> take_result() noexcept { return std::move(result_); }

private:
    void apply_item_prop(DataItem& item, const ParsedProp& p) {
        const std::string& k = str(p.key_str_id);
        const PropValuePod& v = p.val;

        if (k == "children") {
            if (v.kind != PropValKind::Array || arrays_[v.handle].has_scalars) {
                report_error(v.line, v.column, "'children' expects an array of item objects [...]");
                return;
            }
            for (uint32_t child_id : arrays_[v.handle].object_item_ids) {
                if (items_[child_id]) item.children.push_back(std::move(items_[child_id]));
            }
            return;
        }
        if (v.kind == PropValKind::Array || v.kind == PropValKind::ColorList) {
            report_error(v.line, v.column, "Field '" + k + "' expects a scalar value");
            return;
        }

        if (k == "value") {
            if (v.kind != PropValKind::Number) {
                report_error(v.line, v.column, "'value' expects a numeric literal");
                return;
            }
            item.value = v.number_val;
        } else if (k == "done") {
            if (v.kind != PropValKind::Bool) {
                report_error(v.line, v.column, "'done' expects a boolean (true/false)");
                return;
            }
            item.done = v.bool_val;
        } else {
            const std::string& sv = str(scalar_to_string_id(v));
            if      (k == "label") item.label = sv;
            else if (k == "desc")  item.desc  = sv;
            else if (k == "icon")  item.icon  = sv;
            else if (k == "illus") item.illus = sv;
            else if (k == "time")  item.time  = sv;
            else                   item.set_prop(k, sv);
        }
    }

    void apply_data_prop(const ParsedProp& p) {
        const std::string& k = str(p.key_str_id);
        const PropValuePod& v = p.val;
        if (k == "items") {
            if (v.kind != PropValKind::Array || arrays_[v.handle].has_scalars) {
                report_error(v.line, v.column, "'items' expects an array of objects: items: [ { ... } ]");
                return;
            }
            for (uint32_t item_id : arrays_[v.handle].object_item_ids) {
                if (items_[item_id]) result_->add_item(std::move(items_[item_id]));
            }
            return;
        }
        if (v.kind == PropValKind::Array || v.kind == PropValKind::ColorList) {
            report_error(v.line, v.column, "Data field '" + k + "' expects a scalar value");
            return;
        }
        const std::string& sv = str(scalar_to_string_id(v));
        if      (k == "title") result_->set_title(sv);
        else if (k == "desc")  result_->set_desc(sv);
        else                   result_->set_prop(k, sv);
    }

    void apply_theme_prop(const ParsedProp& p) {
        const std::string& k = str(p.key_str_id);
        const PropValuePod& v = p.val;
        if (k == "palette") {
            result_->theme.palette.clear();
            if (v.kind == PropValKind::Color) {
                result_->theme.palette.push_back(str(v.handle));
            } else if (v.kind == PropValKind::ColorList) {
                for (uint32_t cid : str_lists_[v.handle]) {
                    result_->theme.palette.push_back(str(cid));
                }
            } else if (v.kind == PropValKind::Array && !arrays_[v.handle].has_objects) {
                for (uint32_t cid : arrays_[v.handle].scalar_str_ids) {
                    result_->theme.palette.push_back(str(cid));
                }
            } else {
                report_error(v.line, v.column,
                             "'palette' expects color literals (#rrggbb ...) or a color array [...]");
            }
            return;
        }
        if (v.kind == PropValKind::Array || v.kind == PropValKind::ColorList) {
            report_error(v.line, v.column, "Theme field '" + k + "' expects a scalar value");
            return;
        }
        const std::string& sv = str(scalar_to_string_id(v));
        if      (k == "preset")  result_->theme.preset  = sv;
        else if (k == "stylize") result_->theme.stylize = sv;
        else                     result_->theme.custom_properties[k] = sv;
    }

    std::vector<std::string> strings_;
    std::vector<std::unique_ptr<DataItem>> items_;
    std::vector<std::vector<ParsedProp>> prop_lists_;
    std::vector<std::vector<uint32_t>> str_lists_;
    std::vector<ParsedArray> arrays_;

    std::unique_ptr<UnifiedInfographic> result_;
    bool has_error_ = false;
    int err_line_ = 0;
    int err_col_ = 0;
    std::string err_msg_;
};

} // namespace flex::modules::infographic::detail
