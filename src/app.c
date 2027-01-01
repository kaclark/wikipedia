#define _GNU_SOURCE
#include "core.h"
#include <stdarg.h>
#include <sodium.h>
#include <libxml/parser.h>

_Thread_local FILE *out;
_Thread_local Request *req;
_Thread_local sqlite3 *db;
_Thread_local const char *user, *csrf;

// Request-scoped temporaries, released together after facil.io copies the response.
typedef struct Block {
    struct Block *next;
    char bytes[];
} Block;
static _Thread_local Block *blocks;
static char *alloc_string(size_t len) {
    Block *p = malloc(sizeof(Block) + len + 1);
    p->next = blocks;
    blocks = p;
    return p->bytes;
}
void cleanup(void) {
    while (blocks) {
        Block *p = blocks;
        blocks = p->next;
        free(p);
    }
    user = csrf = NULL;
}
char *fmt(const char *format, ...) {
    va_list ap, copy;
    va_start(ap, format);
    va_copy(copy, ap);
    int n = vsnprintf(NULL, 0, format, copy);
    va_end(copy);
    char *s = alloc_string(n);
    vsnprintf(s, n + 1, format, ap);
    va_end(ap);
    return s;
}
char *esc(const char *s) {
    if (!s)
        return "";
    if (!strpbrk(s, "&<>\"'"))
        return (char *)s;
    char *p = alloc_string(strlen(s) * 6), *b = p;
    for (; *s; s++) {
        switch (*s) {
        case '&':
            p = stpcpy(p, "&amp;");
            break;
        case '<':
            p = stpcpy(p, "&lt;");
            break;
        case '>':
            p = stpcpy(p, "&gt;");
            break;
        case '"':
            p = stpcpy(p, "&quot;");
            break;
        case 39:
            p = stpcpy(p, "&#39;");
            break;
        default:
            *p++ = *s;
        }
    }
    *p = 0;
    return b;
}
char *url(const char *s) {
    const char hex[] = "0123456789ABCDEF";
    char *b = alloc_string(3 * strlen(s)), *p = b;
    for (; *s; s++) {
        unsigned char c = *s;
        if (isalnum(c) || strchr("-_.~()", c))
            *p++ = c;
        else {
            *p++ = '%';
            *p++ = hex[c >> 4];
            *p++ = hex[c & 15];
        }
    }
    *p = 0;
    return b;
}
char *decode(const char *s, int form) {
    char *p = alloc_string(strlen(s)), *b = p;
    for (; *s; s++) {
        if (*s == '%' && isxdigit((unsigned char)s[1]) && isxdigit((unsigned char)s[2])) {
            char digits[] = {s[1], s[2], 0};
            char ch = strtol(digits, NULL, 16);
            if (!ch)
                return "";
            *p++ = ch;
            s += 2;
        } else
            *p++ = form && *s == '+' ? ' ' : *s;
    }
    *p = 0;
    return b;
}
char *param(const char *key) {
    const char *p = req->post ? req->post : req->query;
    size_t n = strlen(key);
    while (*p) {
        size_t k = strcspn(p, "&");
        if (k > n && p[n] == '=' && !strncmp(p, key, n))
            return decode(fmt("%.*s", (int)(k - n - 1), p + n + 1), 1);
        p += k;
        if (*p)
            p++;
    }
    return "";
}
int page_number(void) {
    long p = strtol(param("page"), NULL, 10);
    return p > 0 && p <= 5000 ? p : 1;
}
void redirect(const char *path) {
    req->status = 303;
    req->location = path;
}

static int connect_db(void) {
    if (db)
        return 1;
    if (sqlite3_open("/data/library.db", &db) != SQLITE_OK)
        return 0;
    sqlite3_busy_timeout(db, 5000);
    return sqlite3_exec(db, "PRAGMA foreign_keys=ON;", NULL, NULL, NULL) == SQLITE_OK;
}
sqlite3_stmt *sql(const char *query, ...) {
    sqlite3_stmt *s = NULL;
    if (sqlite3_prepare_v2(db, query, -1, &s, NULL) != SQLITE_OK) {
        fprintf(stderr, "Query error: %s\n", sqlite3_errmsg(db));
        return NULL;
    }
    va_list ap;
    va_start(ap, query);
    for (int i = 1; i <= sqlite3_bind_parameter_count(s); i++)
        sqlite3_bind_text(s, i, va_arg(ap, const char *), -1, SQLITE_TRANSIENT);
    va_end(ap);
    return s;
}
int run(sqlite3_stmt *s) {
    int ok = sqlite3_step(s) == SQLITE_DONE;
    done(s);
    return ok;
}
int initialize(void) {
    xmlInitParser();
    if (sodium_init() < 0 || !connect_db())
        return 0;
    char *error = NULL;
    if (sqlite3_exec(
            db,
            "PRAGMA journal_mode=WAL;"
            "CREATE TABLE IF NOT EXISTS accounts(name TEXT PRIMARY KEY COLLATE NOCASE, hash TEXT NOT NULL);"
            "CREATE TABLE IF NOT EXISTS sessions(id TEXT PRIMARY KEY, owner TEXT REFERENCES accounts(name), expires INTEGER);"
            "CREATE TABLE IF NOT EXISTS saved(owner TEXT REFERENCES accounts(name),path TEXT,title TEXT,created INTEGER DEFAULT(unixepoch()),PRIMARY KEY(owner,path));"
            "CREATE TABLE IF NOT EXISTS edges(owner TEXT,src TEXT,dst TEXT,label TEXT,"
            "PRIMARY KEY(owner,src,dst),FOREIGN KEY(owner,src) REFERENCES saved(owner,path) ON DELETE CASCADE);"
            "CREATE INDEX IF NOT EXISTS targets ON edges(owner,dst);",
            NULL, NULL, &error) != SQLITE_OK) {
        fprintf(stderr, "Database error: %s\n", error);
        return 0;
    }
    return reading_init() && archive_open("/archive.zim");
}
static char *digest(const char *s) {
    unsigned char h[32];
    crypto_generichash(h, 32, (const unsigned char *)s, strlen(s), NULL, 0);
    return sodium_bin2hex(alloc_string(64), 65, h, 32);
}
static void cookie(const char *token) {
    const char *secure = getenv("SECURE_COOKIE");
    req->new_cookie = fmt("wreader=%s; HttpOnly; SameSite=Lax; Path=/; Max-Age=%d%s", token,
                          *token ? 2592000 : 0, secure && same(secure, "1") ? "; Secure" : "");
}
static void identify(void) {
    if (strlen(req->cookie) != 64)
        return;
    const char *id = digest(req->cookie);
    sqlite3_stmt *s = sql("SELECT owner FROM sessions WHERE id=? AND expires>unixepoch()", id);
    if (sqlite3_step(s) == SQLITE_ROW) {
        user = fmt("%s", col(s, 0));
        csrf = digest(fmt("form%s", req->cookie));
    }
    done(s);
}
static const char *login(int signup) {
    char *name = param("username"), *pw = param("password");
    if (strlen(name) < 3 || strlen(name) > 32 ||
        strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") != strlen(name))
        return "Use 3–32 letters, numbers, underscores or hyphens for your username.";
    if (strlen(pw) < 8 || strlen(pw) > 256)
        return "Use a password of 8–256 characters.";
    if (signup) {
        char hash[crypto_pwhash_STRBYTES];
        if (crypto_pwhash_str(hash, pw, strlen(pw), crypto_pwhash_OPSLIMIT_INTERACTIVE,
                              crypto_pwhash_MEMLIMIT_INTERACTIVE))
            return "Could not secure your password. Try again later.";
        if (!run(sql("INSERT INTO accounts VALUES(?,?)", name, hash)))
            return "That username is unavailable. Try a different name.";
    } else {
        sqlite3_stmt *s = sql("SELECT name,hash FROM accounts WHERE name=?", name);
        if (sqlite3_step(s) != SQLITE_ROW || crypto_pwhash_str_verify(col(s, 1), pw, strlen(pw))) {
            done(s);
            return "The username or password didn’t match.";
        }
        name = fmt("%s", col(s, 0));
        done(s);
    }
    unsigned char bytes[32];
    char token[65];
    randombytes_buf(bytes, sizeof(bytes));
    sodium_bin2hex(token, sizeof(token), bytes, sizeof(bytes));
    run(sql("DELETE FROM sessions WHERE expires<=unixepoch() OR id=?", digest(req->cookie)));
    if (!run(sql("INSERT INTO sessions VALUES(?,?,unixepoch()+2592000)", digest(token), name)))
        return "Could not open a session. Please try signing in again.";
    cookie(token);
    user = name;
    csrf = digest(fmt("form%s", token));
    return NULL;
}
int saved(const char *path) {
    if (!user)
        return 0;
    sqlite3_stmt *s = sql("SELECT 1 FROM saved WHERE owner=? AND path=?", user, path);
    int yes = sqlite3_step(s) == SQLITE_ROW;
    done(s);
    return yes;
}
static void route(void) {
    const char *p = req->path;
    // Without the browser bridge the theme form posts to the current page.
    if (req->post && (same(req->post, "reader_theme=1") || same(req->post, "reader_theme=0"))) {
        const char *secure = getenv("SECURE_COOKIE");
        req->new_cookie = fmt("wreader_theme=%s; Path=/; Max-Age=31536000; SameSite=Lax%s",
                              param("reader_theme"), secure && same(secure, "1") ? "; Secure" : "");
        if (p[0] != '/' || p[1] == '/' || strpbrk(p, "\\\r\n\t") || strpbrk(req->query, "\r\n"))
            return redirect("/");
        return redirect(*req->query ? fmt("%s?%s", p, req->query) : p);
    }
    if (same(p, "/health")) {
        req->type = "text/plain";
        raw("ok");
        return;
    }
    if (!connect_db())
        return notice(503, "Storage unavailable", "Try again in a moment.");
    int offline = !strncmp(p, "/copy/", 6);
    if (!offline)
        identify();
    if (same(p, "/login") || same(p, "/register")) {
        int reg = same(p, "/register");
        if (!req->post)
            return auth(reg, NULL);
        const char *err = login(reg);
        if (err) {
            req->status = 400;
            return auth(reg, err);
        }
        const char *path = param("save"), *target = param("to");
        if (*path) {
            if (!save_article(path, &path))
                return notice(404, "Couldn’t save article", "Check that the article is in this archive.");
            return redirect(fmt("/wiki/%s", url(path)));
        }
        if (same(target, "history") || same(target, "sets") || same(target, "new"))
            return redirect(fmt("/%s", target));
        return redirect(same(target, "map") ? "/map" : same(target, "saved") ? "/saved" : "/");
    }
    if (req->post) {
        if (!user || !same(param("csrf"), csrf))
            return notice(403, "Session expired", "Sign in again before changing your library.");
        if (same(p, "/reading"))
            return reading_action();
        if (same(p, "/logout")) {
            run(sql("DELETE FROM sessions WHERE id=?", digest(req->cookie)));
            cookie("");
            return redirect("/");
        }
        int remove = same(p, "/remove");
        if (remove || same(p, "/save")) {
            const char *path = param("path"), *back = param("back");
            if (remove) {
                if (!run(sql("DELETE FROM saved WHERE owner=? AND path=?", user, path)))
                    return notice(503, "Couldn’t remove article", "Please try again.");
            } else if (!save_article(path, &path))
                return notice(404, "Couldn’t save article", "Check that the article is in this archive.");
            return redirect(same(back, "saved")  ? "/saved"
                            : same(back, "home") ? "/"
                            : same(back, "map")  ? fmt("/map?focus=%s", url(path))
                                                 : fmt("/wiki/%s", url(path)));
        }
    } else {
        if (same(p, "/"))
            return home();
        if (same(p, "/search") || same(p, "/suggest"))
            return search(same(p, "/suggest"));
        if (same(p, "/sets") || same(p, "/history") || same(p, "/new")) {
            if (!user)
                return redirect(fmt("/login?to=%s", p + 1));
            return reading_page(p + 1);
        }
        if (same(p, "/saved") || same(p, "/map")) {
            if (!user)
                return redirect(fmt("/login?to=%s", p + 1));
            return library(same(p, "/map"));
        }
        if (same(p, "/random")) {
            Item i = {0};
            for (int n = 0; n < 12; n++)
                if (article_get(NULL, &i, TITLE_ONLY)) {
                    if (!strchr(i.path, ':'))
                        redirect(fmt("/wiki/%s", url(i.path)));
                    article_free(&i);
                    if (req->location)
                        return;
                }
            return notice(503, "No article found", "Please try again.");
        }
        if (!strncmp(p, "/wiki/", 6) || offline)
            return article(decode(p + 6, 0), offline);
    }
    notice(404, "Page not found", "This page isn’t in the archive.");
}
void serve(Request *r) {
    req = r;
    if (!strncmp(r->path, "/media/", 7)) {
        Item i = {0};
        if (article_get(decode(r->path + 7, 0), &i, MEDIA)) {
            r->type = fmt("%s", i.mime);
            r->body = i.bytes;
            i.bytes = NULL;
            r->size = i.size;
            article_free(&i);
        } else {
            r->status = 404;
            r->body = strdup("Missing image");
            r->size = strlen(r->body);
        }
        return;
    }
    out = open_memstream(&r->body, &r->size);
    route();
    if (ftell(out) == 0)
        raw(" ");
    fclose(out);
}
