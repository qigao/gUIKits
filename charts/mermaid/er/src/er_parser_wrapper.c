#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "er/er_ast.h"
#include "er_parser_gen.h"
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


void *ERParserAlloc(void *(*mallocProc)(size_t));
void ERParser(void *yyp, int yymajor, void* yyminor, ERParserContext *ctx);
void ERParserFree(void *p, void (*freeProc)(void*));

typedef struct {
    const char *start;
    const char *cursor;
    const char *limit;
    const char *marker;
    int line;
} Scanner;

void er_scan(Scanner *s, void *parser, ERParserContext *ctx);

static void free_entity(EREntity* e) {
    while (e) {
        EREntity* next = e->next;
        free(e->name);
        ERAttribute* a = e->attributes;
        while(a) {
            ERAttribute* anext = a->next;
            free(a->name);
            free(a->type);
            free(a->keys);
            free(a->comment);
            free(a);
            a = anext;
        }
        free(e);
        e = next;
    }
}

static void free_relationships(ERRelationship* r) {
    while (r) {
        ERRelationship* next = r->next;
        free(r->entity1);
        free(r->entity2);
        free(r->role);
        free(r);
        r = next;
    }
}

void er_free(ERDiagram* diagram) {
    if (!diagram) return;
    free(diagram->title);
    free_entity(diagram->entities);
    free_relationships(diagram->relationships);
    free(diagram);
}

ERDiagram* er_parse(const char* input) {
    if (!input) return NULL;
    ERParserContext ctx;
    ctx.diagram = (ERDiagram*)malloc(sizeof(ERDiagram));
    if (!ctx.diagram) return NULL;
    memset(ctx.diagram, 0, sizeof(ERDiagram));
    ctx.error_count = 0;
    ctx.error_message = NULL;

    void* parser = ERParserAlloc(malloc);
    if (!parser) {
        er_free(ctx.diagram);
        return NULL;
    }
    
    Scanner s;
    s.start = input;
    s.cursor = input;
    s.limit = input + strlen(input);
    s.marker = NULL;
    s.line = 1;

    er_scan(&s, parser, &ctx);
    
    // Explicitly signal end of input to Lemon parser
    ERParser(parser, 0, NULL, &ctx);
    
    ERParserFree(parser, free);

    if (ctx.error_count > 0) {
        er_free(ctx.diagram);
        return NULL;
    }

    return ctx.diagram;
}

static const char* map_cardinality(ERCardinality c) {
    switch(c) {
        case ER_CARDINALITY_ZERO_OR_ONE: return "ZERO_OR_ONE";
        case ER_CARDINALITY_ZERO_OR_MORE: return "ZERO_OR_MORE";
        case ER_CARDINALITY_ONE_OR_MORE: return "ONE_OR_MORE";
        case ER_CARDINALITY_ONLY_ONE: return "ONLY_ONE";
        default: return "UNKNOWN";
    }
}

static const char* map_rel_type(ERRelType t) {
    switch(t) {
        case ER_REL_NON_IDENTIFYING: return "NON_IDENTIFYING";
        case ER_REL_IDENTIFYING: return "IDENTIFYING";
        default: return "UNKNOWN";
    }
}

char* er_to_json(ERDiagram* diagram) {
    if (!diagram) return NULL;

    json_value_t* root = json_create_object();
    json_object_set_string(root, "direction", "TB"); // Default
    json_object_set_string(root, "type", "erDiagram");
    if (!mermaid_json_obj_add(root, "classDefs", json_create_object())) { json_free(root); return NULL; }
    if (!mermaid_json_obj_add(root, "classes", json_create_object())) { json_free(root); return NULL; }
    if (!mermaid_json_obj_add(root, "styles", json_create_object())) { json_free(root); return NULL; }

    // Entities
    json_value_t* entities_obj = json_create_object();
    EREntity* e = diagram->entities;
    while(e) {
        if (e->name) {
            json_value_t* e_obj = json_create_object();
            json_object_set_string(e_obj, "name", e->name);
            
            json_value_t* attrs_arr = json_create_array();
            ERAttribute* a = e->attributes;
            while(a) {
                json_value_t* a_obj = json_create_object();
                if (a->name) json_object_set_string(a_obj, "name", a->name);
                if (a->type) json_object_set_string(a_obj, "type", a->type);
                if (a->keys) json_object_set_string(a_obj, "keys", a->keys);
                if (a->comment) json_object_set_string(a_obj, "comment", a->comment);
                if (!mermaid_json_arr_add(attrs_arr, a_obj)) { json_free(attrs_arr); return NULL; }
                a = a->next;
            }
            if (!mermaid_json_obj_add(e_obj, "attributes", attrs_arr)) { json_free(e_obj); return NULL; }
            if (!mermaid_json_obj_add(entities_obj, e->name, e_obj)) { json_free(entities_obj); return NULL; }
            // Hint: In render-basic.json, entities is a map, keyed by name.
        }
        e = e->next;
    }
    if (!mermaid_json_obj_add(root, "entities", entities_obj)) { json_free(root); return NULL; }

    // Relationships
    json_value_t* rels_arr = json_create_array();
    ERRelationship* r = diagram->relationships;
    while(r) {
        json_value_t* r_obj = json_create_object();
        json_object_set_string(r_obj, "entityA", r->entity1 ? r->entity1 : "");
        json_object_set_string(r_obj, "entityB", r->entity2 ? r->entity2 : "");
        json_object_set_string(r_obj, "role", r->role ? r->role : "");
        
        json_value_t* spec = json_create_object();
        json_object_set_string(spec, "cardA", map_cardinality(r->card1));
        json_object_set_string(spec, "cardB", map_cardinality(r->card2));
        json_object_set_string(spec, "relType", map_rel_type(r->type));
        if (!mermaid_json_obj_add(r_obj, "relSpec", spec)) { json_free(r_obj); return NULL; }

        if (!mermaid_json_arr_add(rels_arr, r_obj)) { json_free(rels_arr); return NULL; }
        r = r->next;
    }
    if (!mermaid_json_obj_add(root, "relationships", rels_arr)) { json_free(root); return NULL; }

    size_t len;
    char* str = json_serialize_pretty(root, &len);
    json_free(root);
    return str;
}
