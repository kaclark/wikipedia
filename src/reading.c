#include "core.h"
#include <time.h>

// Each account has one active set. Each set remembers its own selected tab.
// Tab IDs are never reused, so a late scroll update cannot reach a reopened tab.
int reading_init(void) {
    char *error = NULL;
    int rc = sqlite3_exec(
        db,
        "BEGIN IMMEDIATE;"
        "CREATE TABLE IF NOT EXISTS tab_sets("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,owner TEXT NOT NULL REFERENCES accounts(name) ON DELETE CASCADE,"
        "name TEXT NOT NULL COLLATE NOCASE,active INTEGER NOT NULL DEFAULT 0,selected INTEGER,"
        "UNIQUE(owner,name));"
        "CREATE UNIQUE INDEX IF NOT EXISTS current_set ON tab_sets(owner) WHERE active=1;"
        "CREATE TABLE IF NOT EXISTS reader_tabs("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,set_id INTEGER NOT NULL REFERENCES tab_sets(id) ON DELETE CASCADE,"
        "path TEXT NOT NULL,title TEXT NOT NULL,y INTEGER DEFAULT 0,wide INTEGER DEFAULT 0,"
        "progress INTEGER DEFAULT 0,UNIQUE(set_id,path));"
        "CREATE TABLE IF NOT EXISTS reading_history("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,owner TEXT NOT NULL REFERENCES accounts(name) ON DELETE CASCADE,"
        "path TEXT NOT NULL,title TEXT NOT NULL,visited INTEGER DEFAULT(unixepoch()),"
        "tab_id INTEGER,y INTEGER,wide INTEGER,progress INTEGER,UNIQUE(owner,path));"
        "CREATE INDEX IF NOT EXISTS recent_reads ON reading_history(owner,id DESC);"
        "CREATE TRIGGER IF NOT EXISTS first_set AFTER INSERT ON accounts BEGIN "
        "INSERT INTO tab_sets(owner,name,active) VALUES(new.name,'Main',1); END;"
        "INSERT INTO tab_sets(owner,name,active) SELECT name,'Main',1 FROM accounts a "
        "WHERE NOT EXISTS(SELECT 1 FROM tab_sets WHERE owner=a.name);"
        "COMMIT;",
        NULL, NULL, &error);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "Reading database: %s\n", error);
        sqlite3_free(error);
        return 0;
    }
    return 1;
}

static const char *one(sqlite3_stmt *s) {
    const char *value = NULL;
    if (sqlite3_step(s) == SQLITE_ROW && col(s, 0))
        value = fmt("%s", col(s, 0));
    done(s);
    return value;
}
static int finish_change(int ok) {
    if (ok && run(sql("COMMIT")))
        return 1;
    run(sql("ROLLBACK"));
    return 0;
}

int read_article(const char *path, const char *title) {
    if (!run(sql("BEGIN IMMEDIATE")))
        return 0;
    const char *set = one(sql("SELECT id FROM tab_sets WHERE owner=? AND active=1", user));
    // Opening via history can restore a closed tab. Opening the same title
    // in a different set normally starts an independent reading position.
    int ok = set &&
             run(sql("INSERT INTO reader_tabs(set_id,path,title,y,wide,progress) "
                     "SELECT ?1,?2,?3,coalesce(h.y,0),coalesce(h.wide,0),coalesce(h.progress,0) "
                     "FROM (SELECT 1) LEFT JOIN reading_history h ON h.owner=?4 AND h.path=?2 AND ?5='1' "
                     "WHERE 1 ON CONFLICT(set_id,path) DO NOTHING",
                     set, path, title, user, param("resume")));
    const char *tab =
        ok ? one(sql("SELECT id FROM reader_tabs WHERE set_id=? AND path=?", set, path)) : NULL;
    ok = tab && run(sql("UPDATE tab_sets SET selected=? WHERE id=?", tab, set)) &&
         run(sql("INSERT OR REPLACE INTO reading_history(owner,path,title,tab_id,y,wide,progress) "
                 "SELECT ?,path,title,id,y,wide,progress FROM reader_tabs WHERE id=?",
                 user, tab));
    if (!finish_change(ok))
        return 0;
    req->tab = tab;
    return 1;
}

static int decimal(const char *s, size_t max) {
    return *s && strlen(s) <= max && strspn(s, "0123456789") == strlen(s);
}
static void position(const char *tab) {
    const char *y = param("y"), *wide = param("wide"), *progress = param("progress");
    req->type = "text/plain";
    if (!decimal(tab, 19) || !decimal(y, 9) || !decimal(wide, 6) || !decimal(progress, 5) ||
        atoi(progress) > 10000) {
        req->status = 400;
        return;
    }
    int ok = run(sql("BEGIN IMMEDIATE")) &&
             finish_change(
                 run(sql("UPDATE reader_tabs SET y=?,wide=?,progress=? WHERE id=? AND "
                         "set_id IN(SELECT id FROM tab_sets WHERE owner=?)",
                         y, wide, progress, tab, user)) &&
                 sqlite3_changes(db) == 1 &&
                 run(sql("UPDATE reading_history SET y=?,wide=?,progress=? WHERE tab_id=? AND owner=?", y,
                         wide, progress, tab, user)));
    if (!ok)
        req->status = 409;
    raw(ok ? "ok" : "closed");
}

static const char *resume_set(void) {
    const char *path = one(sql("SELECT t.path FROM tab_sets s JOIN reader_tabs t ON t.set_id=s.id "
                               "AND t.id=s.selected WHERE s.owner=? AND s.active=1",
                               user));
    return path ? fmt("/wiki/%s", url(path)) : "/new";
}
static int activate(const char *set, const char *tab) {
    if (tab && !one(sql("SELECT id FROM reader_tabs WHERE set_id=? AND id=?", set, tab)))
        return 0;
    return run(sql("UPDATE tab_sets SET active=0 WHERE owner=? AND active=1", user)) &&
           run(sql("UPDATE tab_sets SET active=1,selected=coalesce(?,selected) WHERE id=? AND owner=?",
                   tab, set, user)) &&
           sqlite3_changes(db) == 1;
}
static int close_or_move(const char *tab, const char *target) {
    const char *from = one(sql("SELECT s.id FROM tab_sets s JOIN reader_tabs t ON t.set_id=s.id "
                               "WHERE s.owner=? AND t.id=?",
                               user, tab));
    if (!from)
        return 0;
    if (target) {
        if (same(target, from) ||
            !one(sql("SELECT id FROM tab_sets WHERE owner=? AND id=?", user, target)) ||
            !run(sql("UPDATE reader_tabs SET set_id=? WHERE id=?", target, tab)))
            return 0;
    } else if (!run(sql("DELETE FROM reader_tabs WHERE id=?", tab)))
        return 0;
    // Prefer the next tab to the right, then the nearest tab to the left.
    return run(sql("UPDATE tab_sets SET selected=coalesce("
                   "(SELECT min(id) FROM reader_tabs WHERE set_id=?1 AND id>?2),"
                   "(SELECT max(id) FROM reader_tabs WHERE set_id=?1)) "
                   "WHERE id=?1 AND selected=?2",
                   from, tab)) &&
           (!target || activate(target, tab));
}
static char *set_name(void) {
    char *name = param("name");
    while (*name && isspace((unsigned char)*name))
        ++name;
    size_t n = strlen(name);
    while (n && isspace((unsigned char)name[n - 1]))
        name[--n] = 0;
    int length = 0;
    for (unsigned char *p = (unsigned char *)name; *p; p++) {
        if (*p < 32 || *p == 127)
            return NULL;
        if ((*p & 0xc0) != 0x80)
            length++;
    }
    return length && length <= 40 ? name : NULL;
}
// All routes here are authenticated POSTs checked against the session form token.
void reading_action(void) {
    const char *op = param("op"), *set = param("set"), *tab = param("tab"), *back = param("back");
    if (same(op, "position"))
        return position(tab);
    if (!run(sql("BEGIN IMMEDIATE")))
        return notice(503, "Library busy", "Try again in a moment.");
    const char *to = NULL,
               *msg = "The tab or set may have changed. Open Tab sets to see your current library.";
    int ok = 0;
    if (same(op, "forget") || same(op, "clear")) {
        ok = same(op, "forget")
                 ? run(sql("DELETE FROM reading_history WHERE id=? AND owner=?", param("entry"), user))
                 : run(sql("DELETE FROM reading_history WHERE owner=?", user));
        to = "/history";
    } else if (same(op, "create") || same(op, "rename")) {
        char *name = set_name();
        msg = "Choose a unique name of 1–40 characters.";
        if (name && same(op, "create")) {
            ok = run(sql("INSERT INTO tab_sets(owner,name) VALUES(?,?) ON CONFLICT DO NOTHING", user,
                         name)) &&
                 sqlite3_changes(db) == 1 && activate(fmt("%lld", sqlite3_last_insert_rowid(db)), NULL);
        } else if (name) {
            ok = run(sql("UPDATE OR IGNORE tab_sets SET name=? WHERE owner=? AND id=?", name, user,
                         set)) &&
                 sqlite3_changes(db) == 1;
            to = "/sets";
        }
    } else if (same(op, "switch")) {
        ok = activate(set, *tab ? tab : NULL);
    } else if (same(op, "delete")) {
        ok =
            run(sql("DELETE FROM tab_sets WHERE owner=?1 AND id=?2 AND "
                    "(SELECT count(*) FROM tab_sets WHERE owner=?1)>1",
                    user, set)) &&
            sqlite3_changes(db) == 1 &&
            run(sql("UPDATE tab_sets SET active=1 WHERE id=(SELECT min(id) FROM tab_sets WHERE owner=?1) "
                    "AND NOT EXISTS(SELECT 1 FROM tab_sets WHERE owner=?1 AND active=1)",
                    user));
        to = "/sets";
    } else if (same(op, "close") || same(op, "move")) {
        int move = same(op, "move");
        ok = close_or_move(tab, move ? set : NULL);
        if (move)
            msg = "Choose another set that doesn’t already contain this article.";
        else if (same(back, "sets") || same(back, "history") || same(back, "new") || same(back, "map") ||
                 same(back, "saved"))
            to = fmt("/%s", back);
        else if (same(back, "explore"))
            to = "/";
    }
    if (ok && !to)
        to = resume_set();
    if (!finish_change(ok))
        return notice(409, "Couldn’t update your reading list", msg);
    redirect(to);
}

static void field(const char *key, const char *value) {
    put("<input type=hidden name='%s' value='%s'>", key, esc(value));
}
static void form(const char *action, const char *set, const char *tab) {
    raw("<form method=post action=/reading>");
    field("csrf", csrf);
    field("op", action);
    if (set)
        field("set", set);
    if (tab)
        field("tab", tab);
}
static void create_form(void) {
    form("create", NULL, NULL);
    raw("<div class=set-create><input name=name required maxlength=40 pattern='.*[^ ].*' "
        "aria-label='New tab set name' placeholder='New set name' autocomplete=off>"
        "<button class=primary>" icon("plus") "Create set</button></div></form>");
}
static const char *plural(int count) {
    return fmt("%d %s", count, count == 1 ? "tab" : "tabs");
}
static void picker(const char *name) {
    put("<details class=set-picker><summary title='Switch tab set' aria-label='Tab sets, %s'>" icon(
            "layout-grid") "<span>%s</span>" icon("chevron-down") "</summary>"
                                                                  "<div class=set-menu><strong>Tab sets</strong>",
        esc(name), esc(name));
    sqlite3_stmt *s =
        sql("SELECT s.id,s.name,s.active,count(t.id) FROM tab_sets s "
            "LEFT JOIN reader_tabs t ON t.set_id=s.id WHERE s.owner=? GROUP BY s.id ORDER BY s.id",
            user);
    int count = 0;
    rows(s) {
        count++;
        form("switch", col(s, 0), NULL);
        put("<button class='set-choice%s'><span>%s</span><span>%s</span>%s</button></form>",
            sqlite3_column_int(s, 2) ? " chosen" : "", esc(col(s, 1)), plural(sqlite3_column_int(s, 3)),
            sqlite3_column_int(s, 2) ? icon("check") : "");
    }
    done(s);
    create_form();
    if (req->tab && count > 1) {
        s = sql(
            "SELECT id,name FROM tab_sets WHERE owner=? AND active=0 AND id NOT IN "
            "(SELECT set_id FROM reader_tabs WHERE path=(SELECT path FROM reader_tabs WHERE id=?)) ORDER BY id",
            user, req->tab);
        int choices = 0;
        rows(s) {
            if (!choices++) {
                form("move", NULL, req->tab);
                raw("<div class=set-create><select name=set required aria-label='Move this tab to'>"
                    "<option value=''>Move this tab to…</option>");
            }
            put("<option value='%s'>%s</option>", col(s, 0), esc(col(s, 1)));
        }
        done(s);
        if (choices)
            raw("</select><button class=action>Move</button></div></form>");
    }
    raw("<a class=read href=/sets>" icon("grid-2x2") "Manage tab sets</a></div></details>");
}
void reading_bar(const char *active) {
    sqlite3_stmt *s =
        sql("SELECT s.id,s.name,t.y,t.wide,t.progress,s.selected FROM tab_sets s LEFT JOIN reader_tabs t "
            "ON t.set_id=s.id AND t.id=? WHERE s.owner=? AND s.active=1",
            req->tab, user);
    if (sqlite3_step(s) != SQLITE_ROW) {
        done(s);
        return;
    }
    const char *id = fmt("%s", col(s, 0)), *name = fmt("%s", col(s, 1));
    const char *selected = col(s, 5) ? fmt("%s", col(s, 5)) : NULL;
    raw("<div class=shelf><div class='wrap desk' id=reading-tabs");
    if (req->tab)
        put(" data-tab='%s' data-y='%d' data-wide='%d' data-progress='%d' data-token='%s'", req->tab,
            sqlite3_column_int(s, 2), sqlite3_column_int(s, 3), sqlite3_column_int(s, 4), csrf);
    raw(">");
    done(s);
    picker(name);
    raw("<div class=tab-rail role=group aria-label='Open articles'>");
    s = sql("SELECT id,path,title FROM reader_tabs WHERE set_id=? ORDER BY id", id);
    int n = 0;
    rows(s) {
        n++;
        int current = selected && same(col(s, 0), selected);
        const char *label = esc(col(s, 2));
        put("<div class=reader-tab><a href='/wiki/%s' title='%s'%s>%s</a>", url(col(s, 1)), label,
            !current ? "" : req->tab ? " aria-current=page" : " class=last-selected", label);
        form("close", NULL, col(s, 0));
        field("back", active);
        put("<button title='Close tab' aria-label='Close %s'>" icon("x") "</button></form></div>", label);
    }
    done(s);
    if (!n)
        raw("<a class=first-tab href=/new>Open an article</a>");
    raw("</div>");
    put("<a class=add-tab href=/new aria-label='New tab' title='New tab'%s>" icon(
            "plus") "</a>"
                    "<a class=history-link href=/history aria-label='Reading history' title='Reading history'%s>" icon(
                        "history") "<span>History</span></a></div></div>",
        same(active, "new") ? " aria-current=page" : "",
        same(active, "history") ? " aria-current=page" : "");
}

static void sets_page(void) {
    raw("<div class='wrap set-page'><div class=desk-title><h1>Tab sets</h1>");
    create_form();
    raw("</div><p>Each set keeps its own open articles and reading positions. Switch sets to return to the last active tab.</p>"
        "<div class=set-grid>");
    sqlite3_stmt *s =
        sql("SELECT s.id,s.name,s.active,s.selected,count(t.id),count(*) OVER() FROM tab_sets s "
            "LEFT JOIN reader_tabs t ON t.set_id=s.id WHERE s.owner=? GROUP BY s.id ORDER BY s.id",
            user);
    rows(s) {
        const char *id = col(s, 0), *label = esc(col(s, 1));
        int current = sqlite3_column_int(s, 2), n = sqlite3_column_int(s, 4);
        put("<section class='set-card%s'><div class=set-meta><span>" icon(
                "layout-grid") "%s</span>%s</div>"
                               "<h2>%s</h2><div class=set-list>",
            current ? " active-set" : "", plural(n), current ? "<b>Current set</b>" : "", label);
        sqlite3_stmt *t = sql("SELECT id,title,progress FROM reader_tabs WHERE set_id=? ORDER BY id", id);
        rows(t) {
            int selected = col(s, 3) && same(col(s, 3), col(t, 0));
            form("switch", id, col(t, 0));
            put("<button%s>%s<span>%s</span>", selected ? " class=chosen" : "",
                selected ? icon("book-open") : icon("scroll-text"), esc(col(t, 1)));
            if (sqlite3_column_int(t, 2) >= 100)
                put("<small>%d%%</small>", sqlite3_column_int(t, 2) / 100);
            raw("</button></form>");
        }
        done(t);
        if (!n)
            raw("<p>No open tabs yet.</p>");
        raw("</div><div class=set-actions>");
        form("switch", id, NULL);
        put("<button class=read>%s" icon("arrow-right") "</button></form>",
            current ? (n ? "Resume reading" : "Open an article") : "Switch to set");
        raw("<details><summary>Edit</summary><div class=edit-set>");
        form("rename", id, NULL);
        put("<div class=set-create><input required name=name aria-label='Rename tab set' maxlength=40 value='%s'>"
            "<button class=action>Rename</button></div></form>",
            label);
        if (sqlite3_column_int(s, 5) > 1) {
            raw("<details class=erase><summary>Delete set</summary><p>This will close its tabs. Your history and saved articles will stay.</p>");
            form("delete", id, NULL);
            raw("<button class=primary>Delete this set</button></form></details>");
        }
        raw("</div></details></div></section>");
    }
    done(s);
    raw("</div></div>");
}

static const char *ago(time_t t) {
    long long secs = (long long)time(NULL) - t;
    if (secs < 60)
        return "Just now";
    if (secs < 3600)
        return fmt("%lld min ago", secs / 60);
    if (secs < 86400)
        return fmt("%lld hr ago", secs / 3600);
    struct tm tm;
    gmtime_r(&t, &tm);
    char day[40];
    strftime(day, sizeof day, "%b %e, %Y", &tm);
    return fmt("%s", day);
}

static void recent(int preview) {
    const char *q = preview ? "" : param("q");
    int page = preview ? 1 : page_number(), size = preview ? 6 : 40;
    sqlite3_stmt *s =
        sql("SELECT id,path,title,visited,progress FROM reading_history "
            "WHERE owner=? AND instr(lower(title),lower(?))>0 ORDER BY id DESC LIMIT ? OFFSET ?",
            user, q, fmt("%d", size + 1), fmt("%d", (page - 1) * size));
    int n = 0;
    rows(s) {
        if (++n > size)
            break;
        if (n == 1 && preview)
            raw("<div class=desk-title><h2>Recently read</h2><a class=read href=/history>All history" icon(
                "arrow-right") "</a></div>");
        const char *title = esc(col(s, 2));
        int percent = sqlite3_column_int(s, 4) / 100;
        put("<div class=visit><a href='/wiki/%s?resume=1'>" icon("book-open") "<span>%s</span></a>"
                                                                              "<div class=visit-meta>",
            url(col(s, 1)), title);
        if (percent > 0)
            put("<span>%d%% read</span>", percent);
        put("<span>%s</span></div>", ago(sqlite3_column_int64(s, 3)));
        if (!preview) {
            form("forget", NULL, NULL);
            field("entry", col(s, 0));
            put("<button title='Remove from history' aria-label='Remove %s from history'>" icon(
                    "x") "</button></form>",
                title);
        }
        raw("</div>");
    }
    done(s);
    if (preview)
        return;
    if (!n)
        put("<div class=empty>" icon(
                "history") "<h2>%s</h2><p>%s</p><a class=read href='%s'>%s</a></div>",
            *q ? "No results" : "No reading history yet",
            *q ? "Try another title." : "Articles you read while signed in will appear here.",
            *q ? "/history" : "/", *q ? "All history" : "Explore Wikipedia");
    raw("<div class=pager>");
    if (page > 1)
        put("<a href='/history?q=%s&amp;page=%d'>Newer articles</a>", url(q), page - 1);
    if (n > size)
        put("<a href='/history?q=%s&amp;page=%d'>Older articles</a>", url(q), page + 1);
    raw("</div>");
}

void reading_page(const char *page) {
    int sets = same(page, "sets"), history = same(page, "history");
    start(sets ? "Tab sets" : history ? "Reading history" : "New tab", page);
    if (sets)
        sets_page();
    else if (history) {
        raw("<div class='wrap narrow reading-page'><div class=desk-title><h1>Reading history</h1>"
            "<details class=erase><summary>" icon(
                "trash-2") "Clear history</summary><div>"
                           "<p>Remove all reading history? Open tabs and saved articles will stay.</p>");
        form("clear", NULL, NULL);
        raw("<button class=primary>Clear all history</button></form></div></details></div>"
            "<p>Only you can see this list. Each article appears once, ordered by your last visit across all sets.</p>");
        put("<form class=history-search role=search action=/history>" icon(
                "search") "<input type=search name=q value='%s' placeholder='Search reading history' aria-label='Search reading history' maxlength=160>"
                          "<button class=read>Search</button></form>",
            esc(param("q")));
        recent(0);
        raw("</div>");
    } else {
        const char *name = one(sql("SELECT name FROM tab_sets WHERE owner=? AND active=1", user));
        put("<div class='wrap narrow new-page'><div class=eyebrow>" icon(
                "layout-grid") "%s</div>"
                               "<h1>New tab</h1><p>Choose an article to open it in this set. Your other tabs will stay open.</p>",
            esc(name));
        search_box("");
        raw("<div class=shortcuts><a href=/random>" icon(
            "shuffle") "Random article</a>"
                       "<a href=/saved>" icon("bookmark") "Saved articles</a></div>");
        recent(1);
        raw("</div>");
    }
    finish();
}
