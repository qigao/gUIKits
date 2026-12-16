#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "json_parser.h"

static int mermaid_json_obj_add(json_value_t* obj, const char* key, json_value_t* val) {
    if (!obj || !val) {
        json_free(val);
        return 0;
    }
    if (!json_object_add_checked(obj, key, val)) {
        json_free(val);
        return 0;
    }
    return 1;
}

static int mermaid_json_arr_add(json_value_t* arr, json_value_t* val) {
    if (!arr || !val) {
        json_free(val);
        return 0;
    }
    if (!json_array_add_checked(arr, val)) {
        json_free(val);
        return 0;
    }
    return 1;
}


#include "statediagram/statediagram_ast.h"
#include "statediagram_parser_gen.h"

// Lexer and Parser functions (generated)
void *StateParserAlloc(void *(*mallocProc)(size_t));
void StateParser(void *yyp, int yymajor, void* yyminor, StateParserContext *ctx);
void StateParserFree(void *p, void (*freeProc)(void*));

typedef struct {
    const char *start;
    const char *cursor;
    const char *limit;
    const char *marker;
    int line;
} Scanner;

void statediagram_scan(Scanner *s, void *parser, StateParserContext *ctx);

static void free_nodes(StateNode* n);
static void free_transitions(StateTransition* t);

static void free_doc(StateDoc* doc) {
    if (!doc) return;
    free_nodes(doc->nodes);
    free_transitions(doc->transitions);
    free(doc);
}

static void free_nodes(StateNode* n) {
    while (n) {
        StateNode* next = n->next;
        free(n->id);
        free(n->description);
        if (n->doc) free_doc(n->doc);
        free(n);
        n = next;
    }
}

static void free_transitions(StateTransition* t) {
    while (t) {
        StateTransition* next = t->next;
        free(t->id1);
        free(t->id2);
        free(t->description);
        free(t);
        t = next;
    }
}

void statediagram_free(StateDiagram* diagram) {
    if (!diagram) return;
    free(diagram->title);
    free(diagram->direction);
    free_doc(diagram->root);
    free(diagram);
}

StateDiagram* statediagram_parse(const char* input) {
    if (!input) return NULL;
    StateParserContext ctx;
    ctx.diagram = (StateDiagram*)malloc(sizeof(StateDiagram));
    if (!ctx.diagram) return NULL;
    memset(ctx.diagram, 0, sizeof(StateDiagram));
    ctx.diagram->root = (StateDoc*)malloc(sizeof(StateDoc));
    if (!ctx.diagram->root) {
        free(ctx.diagram);
        return NULL;
    }
    memset(ctx.diagram->root, 0, sizeof(StateDoc));
    
    ctx.current_doc = ctx.diagram->root;
    ctx.doc_stack = NULL;
    ctx.error_count = 0;
    ctx.error_message = NULL;

    void* parser = StateParserAlloc(malloc);
    if (!parser) {
        statediagram_free(ctx.diagram);
        return NULL;
    }
    
    Scanner s;
    s.start = input;
    s.cursor = input;
    s.limit = input + strlen(input);
    s.marker = NULL;
    s.line = 1;

    statediagram_scan(&s, parser, &ctx);
    
    // Send trailing NL
    StateParser(parser, STATE_NL, NULL, &ctx);
    // Send EOF
    StateParser(parser, 0, NULL, &ctx);
    StateParserFree(parser, free);

    if (ctx.error_count > 0) {
        statediagram_free(ctx.diagram);
        return NULL;
    }

    return ctx.diagram;
}


static json_value_t* serialize_nodes(StateNode* n);
static json_value_t* serialize_transitions(StateTransition* t);

static json_value_t* serialize_doc(StateDoc* doc) {
    if (!doc) return NULL;
    json_value_t* obj = json_create_object();
    if (doc->nodes) {
        if (!mermaid_json_obj_add(obj, "nodes", serialize_nodes(doc->nodes))) { json_free(obj); return NULL; }
    }
    if (doc->transitions) {
        if (!mermaid_json_obj_add(obj, "transitions", serialize_transitions(doc->transitions))) { json_free(obj); return NULL; }
    }
    return obj;
}

static json_value_t* serialize_nodes(StateNode* n) {
    json_value_t* arr = json_create_array();
    while (n) {
        json_value_t* obj = json_create_object();
        json_object_set_string(obj, "id", n->id ? n->id : "");
        if (n->description) {
            json_object_set_string(obj, "description", n->description);
        }
        if (n->doc) {
            if (!mermaid_json_obj_add(obj, "doc", serialize_doc(n->doc))) {
                json_free(obj);
                json_free(arr);
                return NULL;
            }
        }
        if (!mermaid_json_arr_add(arr, obj)) { json_free(arr); return NULL; }
        n = n->next;
    }
    return arr;
}

static json_value_t* serialize_transitions(StateTransition* t) {
    json_value_t* arr = json_create_array();
    while (t) {
        json_value_t* obj = json_create_object();
        json_object_set_string(obj, "id1", t->id1 ? t->id1 : "");
        json_object_set_string(obj, "id2", t->id2 ? t->id2 : "");
        if (t->description) {
            json_object_set_string(obj, "description", t->description);
        }
        if (!mermaid_json_arr_add(arr, obj)) { json_free(arr); return NULL; }
        t = t->next;
    }
    return arr;
}

char* statediagram_to_json(StateDiagram* diagram) {
    if (!diagram) return NULL;

    json_value_t* root = json_create_object();
    json_object_set_string(root, "type", "stateDiagram");

    if (diagram->title) {
        json_object_set_string(root, "title", diagram->title);
    }

    if (diagram->root) {
        if (!mermaid_json_obj_add(root, "root", serialize_doc(diagram->root))) { json_free(root); return NULL; }
    }

    size_t len;
    char* result = json_serialize_pretty_crlf(root, &len);
    json_free(root);
    return result;
}
