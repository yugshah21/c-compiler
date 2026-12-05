#ifndef COMMON_H
#define COMMON_H

#include <stddef.h>

typedef enum {
    DIAG_ERROR = 0,
    DIAG_WARNING = 1
} DiagSeverity;

typedef struct {
    DiagSeverity severity;
    char phase[32];
    int line;
    int col;
    char message[256];
    char hint[256];
} Diagnostic;

typedef struct {
    Diagnostic *items;
    size_t count;
    size_t capacity;
    int error_count;
    int warning_count;
} DiagList;

void diag_list_init(DiagList *list);
void diag_list_free(DiagList *list);
void diag_add(DiagList *list, DiagSeverity severity, const char *phase,
              int line, int col, const char *message, const char *hint);

char *cinc_strdup(const char *s);
char *cinc_strndup(const char *s, size_t n);

#endif
