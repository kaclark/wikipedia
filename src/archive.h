#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    char *path, *title, *mime, *bytes;
    size_t size;
} Item;
typedef void (*hit_fn)(const char *, const char *, const char *, void *);
int archive_open(const char *file);
typedef enum { ARTICLE, MEDIA, TITLE_ONLY } FetchMode;
int article_get(const char *path, Item *out, FetchMode mode);
void article_free(Item *);
int archive_search(const char *q, int fulltext, int start, int count, hit_fn hit, void *ctx);
#ifdef __cplusplus
}
#endif
