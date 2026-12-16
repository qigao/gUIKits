#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "expression/expr_c.h"
#include "journey/journey_ast.h"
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


static char* copy_string(const char* s) {
    if(!s) return NULL;
    return strdup(s);
}

static int eval_score_expr(const char* begin, const char* end) {
    while(begin < end && (*begin == ' ' || *begin == '\t')) begin++;
    while(end > begin && (end[-1] == ' ' || end[-1] == '\t')) end--;

    size_t len = (size_t)(end - begin);
    char* expr = (char*)malloc(len + 1);
    if(!expr) return 0;
    memcpy(expr, begin, len);
    expr[len] = '\0';

    int value = 0;
    if(!flex_expr_eval_i32(expr, &value)) {
        value = 0;
    }
    free(expr);
    return value;
}

JourneyDiagram* journey_create_diagram() {
    JourneyDiagram* d = (JourneyDiagram*)malloc(sizeof(JourneyDiagram));
    if(d) {
        memset(d, 0, sizeof(JourneyDiagram));
    }
    return d;
}

void journey_free_diagram(JourneyDiagram* d) {
    if(!d) return;
    free(d->title);
    free(d->acc_title);
    free(d->acc_descr);
    
    JourneySection* s = d->sections;
    while(s) {
        JourneySection* next_s = s->next;
        free(s->title);
        
        JourneyTask* t = s->tasks;
        while(t) {
            JourneyTask* next_t = t->next;
            free(t->title);
            if(t->actors) {
                for(int i=0; i<t->actor_count; i++) {
                    free(t->actors[i]);
                }
                free(t->actors);
            }
            free(t);
            t = next_t;
        }
        
        free(s);
        s = next_s;
    }
    free(d);
}

void journey_set_title(JourneyDiagram* d, const char* title) {
    if(d) {
        if(d->title) free(d->title);
        d->title = copy_string(title);
    }
}

void journey_set_acc_title(JourneyDiagram* d, const char* title) {
    if(d) {
        if(d->acc_title) free(d->acc_title);
        d->acc_title = copy_string(title);
    }
}

void journey_set_acc_descr(JourneyDiagram* d, const char* descr) {
    if(d) {
        if(d->acc_descr) free(d->acc_descr);
        d->acc_descr = copy_string(descr);
    }
}

void journey_add_section(JourneyParserContext* ctx, const char* title) {
    if(ctx && ctx->diagram) {
        JourneySection* s = (JourneySection*)malloc(sizeof(JourneySection));
        memset(s, 0, sizeof(JourneySection));
        s->title = copy_string(title);
        
        // Append to list.
        if(!ctx->diagram->sections) {
            ctx->diagram->sections = s;
        } else {
            // Find last section
            JourneySection* cur = ctx->diagram->sections;
            while(cur->next) cur = cur->next;
            cur->next = s;
        }
        ctx->current_section = s;
    }
}

void journey_add_task(JourneyParserContext* ctx, const char* title, const char* data) {
    // data format: ": score: actors"
    // e.g. ": 5: Me, Cat"
    if(ctx && ctx->current_section) {
        JourneyTask* t = (JourneyTask*)malloc(sizeof(JourneyTask));
        memset(t, 0, sizeof(JourneyTask));
        t->title = copy_string(title);
        
        // Parse data
        const char *p = data;
        while(*p == ':' || *p == ' ') p++;
        
        // Find next colon
         const char *colon = strchr(p, ':');
         const char *score_end = colon ? colon : p + strlen(p);

         // Parse score through the shared MIR backend.
         t->score = eval_score_expr(p, score_end);

         if(colon) {
             const char *actors_str = colon + 1;
             int count = 1;
             const char *tmp = actors_str;
             while(*tmp) {
                 if(*tmp == ',') count++;
                 tmp++;
             }
             
             t->actors = (char**)malloc(sizeof(char*) * count);
             t->actor_count = 0;
             
             char* buf = strdup(actors_str);
             char* token = strtok(buf, ",");
             while(token) {
                 while(*token == ' ') token++;
                 t->actors[t->actor_count++] = strdup(token);
                 token = strtok(NULL, ",");
             }
             free(buf);
         }
        
        // Append to current section
        if(!ctx->current_section->tasks) {
            ctx->current_section->tasks = t;
        } else {
            JourneyTask* cur = ctx->current_section->tasks;
            while(cur->next) cur = cur->next;
            cur->next = t;
        }
    }
}

char* journey_to_json(JourneyDiagram* d) {
    if(!d) {
        json_value_t *null_val = json_create_null();
        size_t len;
        char *s = json_serialize_pretty_crlf(null_val, &len);
        json_free(null_val);
        return s;
    }

    json_value_t *root = json_create_object();

    json_value_t *sections = json_create_array();
    for(JourneySection* s = d->sections; s; s = s->next) {
        json_value_t *section = json_create_object();
        json_object_set_string(section, "name", s->title ? s->title : "");

        json_value_t *tasks = json_create_array();
        for(JourneyTask* t = s->tasks; t; t = t->next) {
            json_value_t *task = json_create_object();

            json_value_t *actors = json_create_array();
            for(int i = 0; i < t->actor_count; i++) {
                if (!mermaid_json_arr_add(actors, json_create_string(t->actors[i]))) { json_free(actors); return NULL; }
            }
            if (!mermaid_json_obj_add(task, "actors", actors)) { json_free(task); return NULL; }
            json_object_set_string(task, "name", t->title ? t->title : "");
            json_object_set_number(task, "score", t->score);

            if (!mermaid_json_arr_add(tasks, task)) { json_free(tasks); return NULL; }
        }
        if (!mermaid_json_obj_add(section, "tasks", tasks)) { json_free(section); return NULL; }

        if (!mermaid_json_arr_add(sections, section)) { json_free(sections); return NULL; }
    }
    if (!mermaid_json_obj_add(root, "sections", sections)) { json_free(root); return NULL; }
    json_object_set_string(root, "title", d->title ? d->title : "");
    json_object_set_string(root, "type", "journey");

    size_t out_len;
    char *json_str = json_serialize_pretty_crlf(root, &out_len);
    json_free(root);

    return json_str;
}
