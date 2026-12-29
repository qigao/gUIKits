#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "tinytest.h"
#include "sankey/sankey_ast.h"
#include "json_parser.h"

#ifndef REQUIRE
#define REQUIRE(cond) do { if (!(cond)) { check(0, #cond); return; } } while (0)
#endif

extern SankeyDiagram* sankey_parse(const char* input);
extern void sankey_free_diagram(SankeyDiagram* diagram);

#ifndef GOLDEN_DIR
#define GOLDEN_DIR "."
#endif

static char* read_file(const char* path) {
    FILE* f = fopen(path, "rb");
    if(!f) return NULL;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    char* buf = (char*)malloc(len + 1);
    fread(buf, 1, len, f);
    buf[len] = '\0';
    fclose(f);
    return buf;
}

static char* golden_path(const char* filename) {
    size_t dlen = strlen(GOLDEN_DIR);
    size_t flen = strlen(filename);
    char* path = (char*)malloc(dlen + 1 + flen + 1);
    sprintf(path, "%s/%s", GOLDEN_DIR, filename);
    return path;
}

// Compare two JSON strings by parsing and re-serializing to compact form
static int json_equal(const char* a, const char* b) {
    json_value_t *ja = NULL, *jb = NULL;
    if (!(ja = json_parse(a, strlen(a)))) return 0;
    if (!(jb = json_parse(b, strlen(b)))) {
        json_free(ja);
        return 0;
    }
    char *sa = json_serialize(ja, NULL);
    char *sb = json_serialize(jb, NULL);
    int eq = (sa && sb && strcmp(sa, sb) == 0);
    json_serialize_free(sa);
    json_serialize_free(sb);
    json_free(ja);
    json_free(jb);
    return eq;
}

#ifdef check_double_eq
#undef check_double_eq
#endif
#define check_double_eq(a, b) do { \
    double diff = (a) - (b); \
    if (diff < 0) diff = -diff; \
    if (diff > 0.0001) { \
        printf("Expected %f, got %f\n", (double)(b), (double)(a)); \
        REQUIRE(0 && "Double mismatch"); \
    } \
} while(0)

spec("sankey_parser") {
    describe("parsing basics") {
        it("should parse simple sankey chart") {
             const char* input = 
                "sankey-beta\n"
                "source,target,10\n"
                "a,b,5\n";
             
             SankeyDiagram* diagram = sankey_parse(input);
             REQUIRE(diagram != NULL);
             
             REQUIRE(diagram->links != NULL);
             SankeyLink* l1 = diagram->links;
             check_true(l1->source != NULL && strcmp(l1->source, "source") == 0);
             check_true(l1->target != NULL && strcmp(l1->target, "target") == 0);
             check_double_eq(l1->value, 10.0);
             
             SankeyLink* l2 = l1->next;
             REQUIRE(l2 != NULL);
             check_true(l2->source != NULL && strcmp(l2->source, "a") == 0);
             check_true(l2->target != NULL && strcmp(l2->target, "b") == 0);
             check_double_eq(l2->value, 5.0);
             
             sankey_free_diagram(diagram);
        }

        it("should parse quoted fields") {
             const char* input = 
                "sankey-beta\n"
                "\"Long Source Name\",\"Target, Name\",12.5\n";
             
             SankeyDiagram* diagram = sankey_parse(input);
             REQUIRE(diagram != NULL);
             
             REQUIRE(diagram->links != NULL);
             SankeyLink* l = diagram->links;
             check_true(l->source != NULL && strcmp(l->source, "Long Source Name") == 0);
             check_true(l->target != NULL && strcmp(l->target, "Target, Name") == 0);
             check_double_eq(l->value, 12.5);
             
             sankey_free_diagram(diagram);
        }

        it("should evaluate link value expressions with the shared AST") {
             const char* input =
                "sankey-beta\n"
                "source,target,2*3\n"
                "a,b,\"pow(2,3)\"\n";

             SankeyDiagram* diagram = sankey_parse(input);
             if (!diagram) {
                 check(0, "diagram parsed");
                 return;
             }

             if (!diagram->links) {
                 check(0, "first link parsed");
                 sankey_free_diagram(diagram);
                 return;
             }
             check_double_eq(diagram->links->value, 6.0);

             if (!diagram->links->next) {
                 check(0, "second link parsed");
                 sankey_free_diagram(diagram);
                 return;
             }
             check_double_eq(diagram->links->next->value, 8.0);

             sankey_free_diagram(diagram);
        }
    }

    describe("golden tests") {
         it("render-simple") {
             char* mmd_path = golden_path("render-simple.mmd");
             char* json_path = golden_path("render-simple.json");
             char* input = read_file(mmd_path);
             REQUIRE(input != NULL);
             char* expected = read_file(json_path);
             REQUIRE(expected != NULL);

             SankeyDiagram* diagram = sankey_parse(input);
             REQUIRE(diagram != NULL);

             char* actual = sankey_to_json(diagram);
             REQUIRE(actual != NULL);

             check(json_equal(actual, expected), "JSON mismatch");

             json_serialize_free(actual);
             sankey_free_diagram(diagram);
             free(expected);
             free(input);
             free(json_path);
             free(mmd_path);
         }

         it("render-complex") {
             char* mmd_path = golden_path("render-complex.mmd");
             char* json_path = golden_path("render-complex.json");
             char* input = read_file(mmd_path);
             REQUIRE(input != NULL);
             char* expected = read_file(json_path);
             REQUIRE(expected != NULL);

             SankeyDiagram* diagram = sankey_parse(input);
             REQUIRE(diagram != NULL);

             char* actual = sankey_to_json(diagram);
             REQUIRE(actual != NULL);

             check(json_equal(actual, expected), "JSON mismatch");

             json_serialize_free(actual);
             sankey_free_diagram(diagram);
             free(expected);
             free(input);
             free(json_path);
             free(mmd_path);
         }

         it("render-decimal") {
             char* mmd_path = golden_path("render-decimal.mmd");
             char* json_path = golden_path("render-decimal.json");
             char* input = read_file(mmd_path);
             REQUIRE(input != NULL);
             char* expected = read_file(json_path);
             REQUIRE(expected != NULL);

             SankeyDiagram* diagram = sankey_parse(input);
             REQUIRE(diagram != NULL);

             char* actual = sankey_to_json(diagram);
             REQUIRE(actual != NULL);

             check(json_equal(actual, expected), "JSON mismatch");

             json_serialize_free(actual);
             sankey_free_diagram(diagram);
             free(expected);
             free(input);
             free(json_path);
             free(mmd_path);
         }
    }
}
