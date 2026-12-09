// A token grammar for highlighting ToadScript while it is being edited.
// Regenerate parser.c and tree_sitter/parser.h with:
// tree-sitter generate --abi 14 --output generated grammar.js
module.exports = grammar({
  name: "toad",
  extras: () => [],
  externals: $ => [
    $.keyword, $.constant, $.identifier, $.function_name, $.number,
    $.string, $.regex, $.comment, $.operator, $.punctuation, $._other,
    $._brace_open, $._brace_close, $._template_start, $._template_end,
    $.template_text, $._interpolation_start, $._interpolation_end,
  ],
  rules: {
    source_file: $ => repeat($._code),
    _code: $ => choice(
      $.keyword, $.constant, $.identifier, $.function_name, $.number,
      $.string, $.regex, $.comment, $.operator, $.punctuation, $._other,
      $.block, $.template_string,
    ),
    block: $ => seq(
      alias($._brace_open, $.brace), repeat($._code), alias($._brace_close, $.brace),
    ),
    template_string: $ => seq(
      alias($._template_start, $.template_delimiter),
      repeat(choice($.template_text, $.interpolation)),
      alias($._template_end, $.template_delimiter),
    ),
    interpolation: $ => seq(
      alias($._interpolation_start, $.interpolation_delimiter),
      repeat($._code),
      alias($._interpolation_end, $.interpolation_delimiter),
    ),
  },
});
