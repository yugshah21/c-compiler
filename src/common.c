#include "common.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void diag_list_init(DiagList *list) {
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
    list->error_count = 0;
    list->warning_count = 0;
}

void diag_list_free(DiagList *list) {
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
    list->error_count = 0;
    list->warning_count = 0;
}

void diag_add(DiagList *list, DiagSeverity severity, const char *phase,
              int line, int col, const char *message, const char *hint) {
    if (list->count == list->capacity) {
        size_t new_cap = list->capacity == 0 ? 16 : list->capacity * 2;
        Diagnostic *tmp = (Diagnostic *)realloc(list->items, new_cap * sizeof(Diagnostic));
        if (!tmp) return;
        list->items = tmp;
        list->capacity = new_cap;
    }

    Diagnostic *d = &list->items[list->count++];
    d->severity = severity;
    snprintf(d->phase, sizeof(d->phase), "%s", phase ? phase : "Compiler");
    d->line = line;
    d->col = col;
    snprintf(d->message, sizeof(d->message), "%s", message ? message : "");
    snprintf(d->hint, sizeof(d->hint), "%s", hint ? hint : "");

    if (severity == DIAG_ERROR) {
        list->error_count++;
    } else {
        list->warning_count++;
    }
}

char *cinc_strdup(const char *s) {
    if (!s) return NULL;
    size_t len = strlen(s);
    char *copy = (char *)malloc(len + 1);
    if (!copy) return NULL;
    memcpy(copy, s, len + 1);
    return copy;
}

char *cinc_strndup(const char *s, size_t n) {
    if (!s) return NULL;
    char *copy = (char *)malloc(n + 1);
    if (!copy) return NULL;
    memcpy(copy, s, n);
    copy[n] = '\0';
    return copy;
}
