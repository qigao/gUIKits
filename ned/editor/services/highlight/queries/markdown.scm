(atx_heading (inline) @keyword)
(setext_heading (paragraph) @keyword)

[
  (atx_h1_marker)
  (atx_h2_marker)
  (atx_h3_marker)
  (atx_h4_marker)
  (atx_h5_marker)
  (atx_h6_marker)
  (setext_h1_underline)
  (setext_h2_underline)
  (list_marker_plus)
  (list_marker_minus)
  (list_marker_star)
  (list_marker_dot)
  (list_marker_parenthesis)
  (block_quote_marker)
  (block_continuation)
  (thematic_break)
  (fenced_code_block_delimiter)
  (pipe_table_delimiter_row)
  "|"
] @punctuation.delimiter

[
  (task_list_marker_checked)
  (task_list_marker_unchecked)
] @constant

(info_string (language) @type)

[
  (link_title)
  (link_destination)
  (indented_code_block)
  (code_fence_content)
] @string

(link_label) @function
