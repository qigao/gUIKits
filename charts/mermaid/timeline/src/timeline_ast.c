#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "timeline/timeline_ast.h"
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

TimelineDiagram* timeline_create_diagram() {
    TimelineDiagram* d = (TimelineDiagram*)malloc(sizeof(TimelineDiagram));
    if(d) {
        memset(d, 0, sizeof(TimelineDiagram));
    }
    return d;
}

static void free_events(TimelineEvent* e) {
    while(e) {
        TimelineEvent* next = e->next;
        free(e->text);
        free(e);
        e = next;
    }
}

static void free_periods(TimelinePeriod* p) {
    while(p) {
        TimelinePeriod* next = p->next;
        free(p->title);
        free_events(p->events);
        free(p);
        p = next;
    }
}

void timeline_free_diagram(TimelineDiagram* d) {
    if(!d) return;
    free(d->title);
    free(d->accTitle);
    free(d->accDescr);
    TimelineSection* s = d->sections;
    while(s) {
        TimelineSection* next = s->next;
        free(s->title);
        free_periods(s->periods);
        free(s);
        s = next;
    }
    free(d);
}

void timeline_set_title(TimelineParserContext* ctx, const char* title) {
    if(ctx && ctx->diagram) {
        if(ctx->diagram->title) free(ctx->diagram->title);
        ctx->diagram->title = copy_string(title);
    }
}

void timeline_set_acc_title(TimelineParserContext* ctx, const char* title) {
    if(ctx && ctx->diagram) {
        if(ctx->diagram->accTitle) free(ctx->diagram->accTitle);
        ctx->diagram->accTitle = copy_string(title);
    }
}

void timeline_set_acc_descr(TimelineParserContext* ctx, const char* descr) {
    if(ctx && ctx->diagram) {
        if(ctx->diagram->accDescr) free(ctx->diagram->accDescr);
        ctx->diagram->accDescr = copy_string(descr);
    }
}

void timeline_add_section(TimelineParserContext* ctx, const char* title) {
    if(!ctx || !ctx->diagram) return;
    TimelineSection* s = (TimelineSection*)malloc(sizeof(TimelineSection));
    if(s) {
        memset(s, 0, sizeof(TimelineSection));
        s->title = copy_string(title);
        if(!ctx->diagram->sections) {
            ctx->diagram->sections = s;
        } else {
            ctx->diagram->last_section->next = s;
        }
        ctx->diagram->last_section = s;
        ctx->current_section = s;
        ctx->current_period = NULL;
    }
}

void timeline_add_period(TimelineParserContext* ctx, const char* title) {
    if(!ctx || !ctx->diagram) return;
    
    // If no section yet, create a default anonymous section
    if(!ctx->current_section) {
        timeline_add_section(ctx, "");
    }
    
    TimelinePeriod* p = (TimelinePeriod*)malloc(sizeof(TimelinePeriod));
    if(p) {
        memset(p, 0, sizeof(TimelinePeriod));
        p->title = copy_string(title);
        if(!ctx->current_section->periods) {
            ctx->current_section->periods = p;
        } else {
            ctx->current_section->last_period->next = p;
        }
        ctx->current_section->last_period = p;
        ctx->current_period = p;
    }
}

void timeline_add_event(TimelineParserContext* ctx, const char* text) {
    if(!ctx || !ctx->current_period) return;
    
    TimelineEvent* e = (TimelineEvent*)malloc(sizeof(TimelineEvent));
    if(e) {
        memset(e, 0, sizeof(TimelineEvent));
        e->text = copy_string(text);
        if(!ctx->current_period->events) {
            ctx->current_period->events = e;
        } else {
            ctx->current_period->last_event->next = e;
        }
        ctx->current_period->last_event = e;
    }
}

char* timeline_to_json(const TimelineDiagram* d) {
    if(!d) {
        json_value_t *null_val = json_create_null();
        size_t len;
        char *s = json_serialize_pretty_crlf(null_val, &len);
        json_free(null_val);
        return s;
    }

    json_value_t *root = json_create_object();

    json_value_t *sections = json_create_array();
    for(const TimelineSection* s = d->sections; s; s = s->next) {
        json_value_t *section = json_create_object();
        json_object_set_string(section, "name", s->title ? s->title : "");

        json_value_t *periods = json_create_array();
        for(const TimelinePeriod* p = s->periods; p; p = p->next) {
            json_value_t *period = json_create_object();

            json_value_t *events = json_create_array();
            for(const TimelineEvent* e = p->events; e; e = e->next) {
                json_value_t *event = json_create_object();
                json_object_set_string(event, "text", e->text ? e->text : "");
                if (!mermaid_json_arr_add(events, event)) { json_free(events); return NULL; }
            }
            if (!mermaid_json_obj_add(period, "events", events)) { json_free(period); return NULL; }
            json_object_set_string(period, "name", p->title ? p->title : "");

            if (!mermaid_json_arr_add(periods, period)) { json_free(periods); return NULL; }
        }
        if (!mermaid_json_obj_add(section, "periods", periods)) { json_free(section); return NULL; }

        if (!mermaid_json_arr_add(sections, section)) { json_free(sections); return NULL; }
    }
    if (!mermaid_json_obj_add(root, "sections", sections)) { json_free(root); return NULL; }

    if(d->title)
        json_object_set_string(root, "title", d->title);
    else
        json_object_set_null(root, "title");

    json_object_set_string(root, "type", "timeline");

    size_t out_len;
    char *json_str = json_serialize_pretty_crlf(root, &out_len);
    json_free(root);

    return json_str;
}
