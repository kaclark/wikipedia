#pragma once
#include <stddef.h>

typedef struct {
    const char *path, *query, *post, *cookie;
    int dark, skip_read;
    const char *tab;
    int status;
    const char *type, *location, *new_cookie;
    char *body;
    size_t size;
} Request;

int initialize(void);
void serve(Request *);
void cleanup(void);
