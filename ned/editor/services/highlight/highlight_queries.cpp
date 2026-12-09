#include "highlight_queries.h"
#include "ned_query_sources.h"

extern "C" {
const TSLanguage *tree_sitter_c();
const TSLanguage *tree_sitter_cpp();
const TSLanguage *tree_sitter_c_sharp();
const TSLanguage *tree_sitter_css();
const TSLanguage *tree_sitter_go();
const TSLanguage *tree_sitter_hcl();
const TSLanguage *tree_sitter_html();
const TSLanguage *tree_sitter_java();
const TSLanguage *tree_sitter_json();
const TSLanguage *tree_sitter_javascript();
const TSLanguage *tree_sitter_kotlin();
const TSLanguage *tree_sitter_markdown();
const TSLanguage *tree_sitter_markdown_inline();
const TSLanguage *tree_sitter_python();
const TSLanguage *tree_sitter_ruby();
const TSLanguage *tree_sitter_rust();
const TSLanguage *tree_sitter_bash();
const TSLanguage *tree_sitter_toad();
const TSLanguage *tree_sitter_toml();
const TSLanguage *tree_sitter_tsx();
const TSLanguage *tree_sitter_xml();
}

namespace ned::highlight {

namespace {
const Query kMarkdownInline{{}, tree_sitter_markdown_inline, "markdown_inline.scm",
							source::markdown_inline};
} // namespace

const std::initializer_list<Query> kQueries = {
	{{"c"}, tree_sitter_c, "c.scm", source::c},
	{{"cpp", "c++", "h", "hpp", "mm", "cc", "cxx"}, tree_sitter_cpp, "cpp.scm", source::cpp},
	{{"cs", "csharp"}, tree_sitter_c_sharp, "csharp.scm", source::csharp},
	{{"css", "tailwindcss", "tailwind", "tailwind-css"}, tree_sitter_css, "css.scm", source::css},
	{{"go", "golang"}, tree_sitter_go, "go.scm", source::go},
	{{"tf", "hcl"}, tree_sitter_hcl, "hcl.scm", source::hcl},
	{{"html", "cshtml"}, tree_sitter_html, "html.scm", source::html},
	{{"java"}, tree_sitter_java, "java.scm", source::java},
	{{"json"}, tree_sitter_json, "json.scm", source::json},
	{{"js", "jsx", "javascript"}, tree_sitter_javascript, "jsx.scm", source::jsx},
	{{"kt", "kts"}, tree_sitter_kotlin, "kotlin.scm", source::kotlin},
	{{"md", "markdown", "mdown", "mkd", "mkdn"}, tree_sitter_markdown, "markdown.scm",
	 source::markdown, &kMarkdownInline},
	{{"py", "python"}, tree_sitter_python, "python.scm", source::python},
	{{"rb"}, tree_sitter_ruby, "rb.scm", source::rb},
	{{"rs", "rust"}, tree_sitter_rust, "rs.scm", source::rs},
	{{"sh", "bash"}, tree_sitter_bash, "sh.scm", source::sh},
	{{"toad", "toadscript"}, tree_sitter_toad, "toad.scm", source::toad},
	{{"toml"}, tree_sitter_toml, "toml.scm", source::toml},
	{{"tsx", "ts", "typescript"}, tree_sitter_tsx, "tsx.scm", source::tsx},
	{{"xml", "svg"}, tree_sitter_xml, "xml.scm", source::xml},
};

const Query *findQuery(std::string_view id)
{
	if (!id.empty() && id.front() == '.')
		id.remove_prefix(1);
	for (const auto &query : kQueries)
		for (const auto alias : query.languageIds)
			if (alias == id)
				return &query;
	return nullptr;
}

} // namespace ned::highlight
