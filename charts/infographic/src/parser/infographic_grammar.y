%name InfographicBraceParse
%token_type { flex::modules::infographic::detail::TokenSpan }
%extra_argument { flex::modules::infographic::detail::BraceParseContext* ctx }

%include {
#include "brace_parse_context.h"
#include <cassert>
using namespace flex::modules::infographic::detail;
}

%syntax_error {
    ctx->on_syntax_error(TOKEN);
}

%stack_overflow {
    ctx->report_error(0, 0, "Infographic parser nesting depth exceeded Lemon stack capacity");
}

%type prop_list   { uint32_t }
%type prop        { flex::modules::infographic::detail::ParsedProp }
%type prop_val    { flex::modules::infographic::detail::PropValuePod }
%type scalar_val  { flex::modules::infographic::detail::PropValuePod }
%type color_seq   { uint32_t }
%type array_lit   { uint32_t }
%type array_elems { uint32_t }
%type array_elem  { flex::modules::infographic::detail::ArrayElemPod }
%type object_lit  { uint32_t }

document ::= header top_block_list.

header ::= BTOK_IDENT(Kw) BTOK_IDENT(Tpl). {
    ctx->bind_header(Kw, Tpl);
}

top_block_list ::= .
top_block_list ::= top_block_list top_block.

top_block ::= BTOK_IDENT(Blk) opt_colon BTOK_LBRACE prop_list(Props) BTOK_RBRACE. {
    ctx->apply_top_block(Blk, Props);
}

opt_colon ::= .
opt_colon ::= BTOK_COLON.

opt_comma ::= .
opt_comma ::= BTOK_COMMA.

prop_list(R) ::= . {
    R = ctx->new_prop_list();
}
prop_list(R) ::= prop_list(L) prop(P) opt_comma. {
    ctx->push_prop(L, P);
    R = L;
}

prop(R) ::= BTOK_IDENT(K) BTOK_COLON prop_val(V). {
    R = ParsedProp{K.str_id, K.line, K.column, V};
}

prop_val(R) ::= scalar_val(S). { R = S; }

prop_val(R) ::= BTOK_COLOR(C). {
    R = PropValuePod{PropValKind::Color, C.str_id, 0.0, false, C.line, C.column};
}
prop_val(R) ::= color_seq(ListId) BTOK_COLOR(C). {
    ctx->push_color(ListId, C.str_id);
    R = PropValuePod{PropValKind::ColorList, ListId, 0.0, false, C.line, C.column};
}
prop_val(R) ::= array_lit(ArrId). {
    R = PropValuePod{PropValKind::Array, ArrId, 0.0, false, 0, 0};
}

color_seq(R) ::= BTOK_COLOR(C1) BTOK_COLOR(C2). {
    uint32_t id = ctx->new_color_list(C1.str_id);
    ctx->push_color(id, C2.str_id);
    R = id;
}
color_seq(R) ::= color_seq(L) BTOK_COLOR(C). {
    ctx->push_color(L, C.str_id);
    R = L;
}

scalar_val(R) ::= BTOK_STRING(S). {
    R = PropValuePod{PropValKind::String, S.str_id, 0.0, false, S.line, S.column};
}
scalar_val(R) ::= BTOK_IDENT(I). {
    R = PropValuePod{PropValKind::String, I.str_id, 0.0, false, I.line, I.column};
}
scalar_val(R) ::= BTOK_NUMBER(N). {
    R = PropValuePod{PropValKind::Number, 0, N.number_val, false, N.line, N.column};
}
scalar_val(R) ::= BTOK_BOOL(B). {
    R = PropValuePod{PropValKind::Bool, 0, 0.0, B.bool_val, B.line, B.column};
}

array_lit(R) ::= BTOK_LBRACKET(Lb) array_elems(A) BTOK_RBRACKET. {
    (void)Lb;
    R = A;
}

array_elems(R) ::= . {
    R = ctx->new_array();
}
array_elems(R) ::= array_elems(A) array_elem(E) opt_comma. {
    ctx->push_array_elem(A, E);
    R = A;
}

array_elem(R) ::= object_lit(ItemId). {
    R = ArrayElemPod{true, ItemId, 0, 0};
}
array_elem(R) ::= scalar_val(S). {
    R = ArrayElemPod{false, ctx->scalar_to_string_id(S), S.line, S.column};
}
array_elem(R) ::= BTOK_COLOR(C). {
    R = ArrayElemPod{false, C.str_id, C.line, C.column};
}

object_lit(R) ::= BTOK_LBRACE prop_list(Props) BTOK_RBRACE. {
    R = ctx->build_data_item(Props);
}
