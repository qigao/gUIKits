#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "quadrant/quadrant_ast.h"
#include "quadrant_parser_gen.h"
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


void *QuadrantParserAlloc(void *(*mallocProc)(size_t));
void QuadrantParser(void *yyp, int yymajor, void* yyminor, QuadrantParserContext *ctx);
void QuadrantParserFree(void *p, void (*freeProc)(void*));

typedef struct {
    const char *start;
    const char *cursor;
    const char *limit;
    const char *marker;
    int line;
} Scanner;

void quadrant_scan(Scanner *s, void *parser, QuadrantParserContext *ctx);

QuadrantDiagram* quadrant_parse(const char* input) {
    if(!input) return NULL;

    QuadrantParserContext ctx;
    ctx.diagram = quadrant_create_diagram();
    if (!ctx.diagram) return NULL;
    ctx.error_count = 0;
    ctx.error_message = NULL;

    void* parser = QuadrantParserAlloc(malloc);
    if (!parser) {
        quadrant_free_diagram(ctx.diagram);
        return NULL;
    }
    
    Scanner s;
    s.start = input;
    s.cursor = input;
    s.limit = input + strlen(input);
    s.marker = NULL;
    s.line = 1;

    quadrant_scan(&s, parser, &ctx);
    
    // Ensure we send a newline to flush any pending statements
    QuadrantParser(parser, QUADRANT_NL, NULL, &ctx);
    
    QuadrantParser(parser, 0, NULL, &ctx);
    QuadrantParserFree(parser, free);

    if (ctx.error_count > 0) {
        if(ctx.error_message) {
             printf("Quadrant Parser Error: %s\n", ctx.error_message);
             free(ctx.error_message);
        }
        quadrant_free_diagram(ctx.diagram);
        return NULL;
    }

    return ctx.diagram;
}

// --- JSON Serialization ---

static json_value_t* serialize_points(QuadrantPoint* p) {
    json_value_t* arr = json_create_array();
    while (p) {
        json_value_t* obj = json_create_object();
        json_object_set_string(obj, "text", p->text ? p->text : "");
        if (p->className) {
            json_object_set_string(obj, "className", p->className);
        }
        json_object_set_number(obj, "x", p->x);
        json_object_set_number(obj, "y", p->y);
        if (!mermaid_json_arr_add(arr, obj)) { json_free(arr); return NULL; }
        p = p->next;
    }
    return arr;
}

char* quadrant_to_json(QuadrantDiagram* diagram) {
    if (!diagram) return NULL;

    json_value_t* root = json_create_object();
    json_object_set_string(root, "type", "quadrantChart");

    if (diagram->title) {
        json_object_set_string(root, "title", diagram->title);
    }
    if (diagram->accTitle) {
        json_object_set_string(root, "accTitle", diagram->accTitle);
    }
    if (diagram->accDescr) {
        json_object_set_string(root, "accDescr", diagram->accDescr);
    }

    // X-axis
    if (diagram->xAxisLeft || diagram->xAxisRight) {
        json_value_t* xAxis = json_create_object();
        if (diagram->xAxisLeft) json_object_set_string(xAxis, "left", diagram->xAxisLeft);
        if (diagram->xAxisRight) json_object_set_string(xAxis, "right", diagram->xAxisRight);
        if (!mermaid_json_obj_add(root, "xAxis", xAxis)) { json_free(root); return NULL; }
    }

    // Y-axis
    if (diagram->yAxisBottom || diagram->yAxisTop) {
        json_value_t* yAxis = json_create_object();
        if (diagram->yAxisBottom) json_object_set_string(yAxis, "bottom", diagram->yAxisBottom);
        if (diagram->yAxisTop) json_object_set_string(yAxis, "top", diagram->yAxisTop);
        if (!mermaid_json_obj_add(root, "yAxis", yAxis)) { json_free(root); return NULL; }
    }

    // Quadrant labels
    json_value_t* quadrants = json_create_object();
    if (diagram->quadrant1Text) json_object_set_string(quadrants, "q1", diagram->quadrant1Text);
    if (diagram->quadrant2Text) json_object_set_string(quadrants, "q2", diagram->quadrant2Text);
    if (diagram->quadrant3Text) json_object_set_string(quadrants, "q3", diagram->quadrant3Text);
    if (diagram->quadrant4Text) json_object_set_string(quadrants, "q4", diagram->quadrant4Text);
    if (diagram->quadrant1Text || diagram->quadrant2Text || diagram->quadrant3Text || diagram->quadrant4Text) {
        if (!mermaid_json_obj_add(root, "quadrants", quadrants)) { json_free(root); return NULL; }
    } else {
        json_free(quadrants);
    }

    // Points
    if (!mermaid_json_obj_add(root, "points", serialize_points(diagram->points))) { json_free(root); return NULL; }

    size_t len;
    char* str = json_serialize_pretty(root, &len);
    json_free(root);
    return str;
}
