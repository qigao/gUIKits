/*
 * Unit tests for tree-sitter C language plugin
 */

#include <tinytest.hpp>
#include "../ts_plugin.h"
#include <cstring>
#include <string>

extern "C" const TSPluginInfo* ts_plugin_info(void);

spec("Tree-sitter C language plugin") {
    it("Plugin info is valid") {
        const TSPluginInfo* info = ts_plugin_info();

        check(info != nullptr);
        if (!info) return;
        check(std::string(info->name) == "c");
        check(info->highlight != nullptr);
        check(info->free_result != nullptr);
    }

    it("Highlight empty string") {
        const TSPluginInfo* info = ts_plugin_info();

        TSHighlightResult* result = info->highlight("", 0);
        check(result != nullptr);
        if (!result) return;
        check(result->count == 0);

        info->free_result(result);
    }

    it("Highlight preprocessor directive") {
        const TSPluginInfo* info = ts_plugin_info();
        const char* code = "#include <stdio.h>";

        TSHighlightResult* result = info->highlight(code, strlen(code));
        check(result != nullptr);
        if (!result) return;
        check(result->count > 0);

        bool found_preproc = false;
        bool found_string = false;
        for (uint32_t i = 0; i < result->count; i++) {
            if (result->tokens[i].type == TS_HIGHLIGHT_PREPROCESSOR) found_preproc = true;
            if (result->tokens[i].type == TS_HIGHLIGHT_STRING) found_string = true;
        }

        check(found_preproc);
        check(found_string);

        info->free_result(result);
    }

    it("Highlight types") {
        const TSPluginInfo* info = ts_plugin_info();
        const char* code = "int x; void* p; char c;";

        TSHighlightResult* result = info->highlight(code, strlen(code));
        check(result != nullptr);
        if (!result) return;

        int type_count = 0;
        for (uint32_t i = 0; i < result->count; i++) {
            if (result->tokens[i].type == TS_HIGHLIGHT_TYPE) type_count++;
        }

        check(type_count >= 3);

        info->free_result(result);
    }

    it("Highlight numbers") {
        const TSPluginInfo* info = ts_plugin_info();
        const char* code = "int x = 42; float y = 3.14;";

        TSHighlightResult* result = info->highlight(code, strlen(code));
        check(result != nullptr);
        if (!result) return;

        int num_count = 0;
        for (uint32_t i = 0; i < result->count; i++) {
            if (result->tokens[i].type == TS_HIGHLIGHT_NUMBER) num_count++;
        }

        check(num_count >= 2);

        info->free_result(result);
    }

    it("Highlight strings") {
        const TSPluginInfo* info = ts_plugin_info();
        const char* code = "char* s = \"hello\"; char c = 'x';";

        TSHighlightResult* result = info->highlight(code, strlen(code));
        check(result != nullptr);
        if (!result) return;

        int str_count = 0;
        for (uint32_t i = 0; i < result->count; i++) {
            if (result->tokens[i].type == TS_HIGHLIGHT_STRING) str_count++;
        }

        check(str_count >= 2);

        info->free_result(result);
    }

    it("Highlight keywords") {
        const TSPluginInfo* info = ts_plugin_info();
        const char* code = "if (x) { return 1; } else { return 0; }";

        TSHighlightResult* result = info->highlight(code, strlen(code));
        check(result != nullptr);
        if (!result) return;

        int kw_count = 0;
        for (uint32_t i = 0; i < result->count; i++) {
            if (result->tokens[i].type == TS_HIGHLIGHT_KEYWORD) kw_count++;
        }

        check(kw_count >= 3);  // if, return, else, return

        info->free_result(result);
    }

    it("Highlight comments") {
        const TSPluginInfo* info = ts_plugin_info();
        const char* code = "int x; // line comment\nint y; /* block */";

        TSHighlightResult* result = info->highlight(code, strlen(code));
        check(result != nullptr);
        if (!result) return;

        int comment_count = 0;
        for (uint32_t i = 0; i < result->count; i++) {
            if (result->tokens[i].type == TS_HIGHLIGHT_COMMENT) comment_count++;
        }

        check(comment_count >= 2);

        info->free_result(result);
    }

    it("Full function highlighting") {
        const TSPluginInfo* info = ts_plugin_info();
        const char* code = R"(
int main(void) {
    int x = 42;
    if (x > 0) {
        return 1;
    }
    return 0;
}
)";

        TSHighlightResult* result = info->highlight(code, strlen(code));
        check(result != nullptr);
        if (!result) return;
        check(result->count > 0);

        bool has_type = false, has_number = false, has_keyword = false;
        for (uint32_t i = 0; i < result->count; i++) {
            if (result->tokens[i].type == TS_HIGHLIGHT_TYPE) has_type = true;
            if (result->tokens[i].type == TS_HIGHLIGHT_NUMBER) has_number = true;
            if (result->tokens[i].type == TS_HIGHLIGHT_KEYWORD) has_keyword = true;
        }

        check(has_type);
        check(has_number);
        check(has_keyword);

        info->free_result(result);
    }

    it("Highlight bounded dense input and clean large-source refusal") {
        const TSPluginInfo* info = ts_plugin_info();
        check(info != nullptr);
        if (!info) return;
        std::string input;
        for (unsigned i = 0; i < 2500u; ++i)
            input += "int v=7;\n";
        TSHighlightResult* result = info->highlight(
            input.data(), static_cast<uint32_t>(input.size()));
        check(result != nullptr);
        if (!result) return;
        check(result->count <= 1024u);
        check(result->capacity <= 1024u);
        check(result->count <= result->capacity);
        info->free_result(result);

        input.assign(64u * 1024u + 1u, 'x');
        result = info->highlight(input.data(), static_cast<uint32_t>(input.size()));
        check(result != nullptr);
        if (!result) return;
        check(result->count == 0u);
        check(result->capacity == 0u);
        info->free_result(result);
    }
}
