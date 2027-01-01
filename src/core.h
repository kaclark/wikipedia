#pragma once
#include "app.h"
#include "archive.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <sqlite3.h>

extern _Thread_local FILE *out;
extern _Thread_local Request *req;
extern _Thread_local sqlite3 *db;
extern _Thread_local const char *user, *csrf;
#define put(...) fprintf(out, __VA_ARGS__)
#define raw(s) fputs(s, out)
#define same(a, b) (strcmp((a), (b)) == 0)
#define icon(k) "<svg class=icon aria-hidden=true><use href='/icons.svg#" k "'/></svg>"
#define go(k) "<a href='" k "'>"
#define col(st, i) ((const char *)sqlite3_column_text((st), (i)))
#define rows(s) while (sqlite3_step(s) == SQLITE_ROW)
#define done(s) sqlite3_finalize(s)
char *fmt(const char *, ...) __attribute__((format(printf, 1, 2)));
char *esc(const char *);
char *url(const char *);
char *decode(const char *, int);
char *param(const char *);
int page_number(void);
void redirect(const char *);
sqlite3_stmt *sql(const char *, ...);
int run(sqlite3_stmt *);
int saved(const char *);
void start(const char *, const char *);
void finish(void);
void search_box(const char *);
void save_button(const char *, int, const char *);
void notice(int, const char *, const char *);
void home(void);
void search(int);
void auth(int, const char *);
void library(int);
void article(const char *, int);
int save_article(const char *, const char **);
int reading_init(void);
int read_article(const char *, const char *);
void reading_bar(const char *);
void reading_page(const char *);
void reading_action(void);
