#include "core.h"

#define SOURCES 9
#define TARGETS 12
typedef struct {
    const char *path, *title;
    int saved;
} Node;

static int count(const char *query, const char *path, const char *q) {
    sqlite3_stmt *s = sql(query, user, path, q);
    int n = sqlite3_step(s) == SQLITE_ROW ? sqlite3_column_int(s, 0) : 0;
    done(s);
    return n;
}
static void list(void) {
    put("<div class='wrap narrow'><div class=titlebar><h1>Saved articles</h1>"
        "<a class=primary href=/map>" icon("waypoints") "Article map</a></div>");
    sqlite3_stmt *s = sql("SELECT path,title,date(created,'unixepoch'),"
                          "(SELECT count(*) FROM edges WHERE owner=saved.owner AND src=saved.path)"
                          " FROM saved WHERE owner=? ORDER BY rowid DESC",
                          user);
    rows(s) {
        const char *path = col(s, 0);
        put("<div class=row><div><h3><a href='/wiki/%s'>%s</a></h3>"
            "<span>Saved %s</span></div><a class=read href='/map?focus=%s'>" icon(
                "waypoints") "%d links</a>",
            url(path), esc(col(s, 1)), col(s, 2), url(path), sqlite3_column_int(s, 3));
        save_button(path, 1, "saved");
        raw("</div>");
    }
    done(s);
    raw("</div>");
}
static char *short_name(const char *s, int len) {
    int i = 0, n = 0;
    while (s[i]) {
        if ((s[i] & 0xc0) != 0x80 && n++ == len)
            return fmt("%.*s…", i, s);
        i++;
    }
    return fmt("%s", s);
}
static void draw(Node *nodes, int total, int sources) {
    raw("<div class=canvas><div class=legend><span>Saved</span><span>Linked article</span></div>"
        "<div class=zoom><button class=round data-action=in aria-label='Zoom in'>" icon(
            "plus") "</button>"
                    "<button class=round data-action=out aria-label='Zoom out'>" icon(
                        "minus") "</button>"
                                 "<button class=round data-action=reset aria-label='Reset view'>" icon(
                                     "scan") "</button></div>");
    put("<svg id=graph viewBox='0 0 900 620' data-total=%d data-sources=%d aria-label='Directed article links'>"
        "<defs><marker id=tip markerWidth=7 markerHeight=7 refX=6 refY=3 orient=auto-start-reverse>"
        "<path d='M0 0L6 3L0 6Z'/></marker></defs>",
        total, sources);
    int e = 0;
    for (int i = 0; i < sources; i++) {
        sqlite3_stmt *s = sql("SELECT dst FROM edges WHERE owner=? AND src=?", user, nodes[i].path);
        rows(s) {
            for (int j = 0; j < total; j++)
                if (same(col(s, 0), nodes[j].path))
                    put("<line id='e%d' data-from=%d data-to=%d class='%s' marker-end='url(#tip)'/>", e++,
                        i, j, i ? "edge" : "primaryedge");
        }
        done(s);
    }
    for (int i = 0; i < total; i++) {
        Node n = nodes[i];
        put("<a id='n%d' href='%s%s' class='%s'><title>%s</title><circle r='%d'/>"
            "<text y='%d' text-anchor=middle>%s</text></a>",
            i, i && n.saved ? "/map?focus=" : "/wiki/", url(n.path),
            i ? (n.saved ? "source" : "target") : "focus", esc(n.title), i ? (n.saved ? 13 : 9) : 21,
            i ? 34 : 47, esc(short_name(n.title, i ? 17 : 24)));
    }
    raw("</svg><p class=hint>Drag to pan · Select a saved node to explore its links</p></div>");
}
#define FILTER " WHERE e.owner=? AND e.src=? AND instr(lower(e.label),lower(?))>0 "
static void map(void) {
    Node nodes[SOURCES + TARGETS] = {0};
    int sources = 0, total = 0;
    const char *focus = param("focus"), *q = param("filter");
    sqlite3_stmt *s =
        sql("SELECT path,title FROM saved WHERE owner=? ORDER BY path=? DESC,rowid DESC LIMIT 9", user,
            focus);
    rows(s) nodes[total++] = (Node){fmt("%s", col(s, 0)), fmt("%s", col(s, 1)), 1};
    done(s);
    sources = total;
    if (!sources)
        return;
    focus = nodes[0].path;
    int links = count("SELECT count(*) FROM edges e" FILTER, focus, q);
    int page = page_number();
    if ((page - 1) * TARGETS >= links)
        page = 1;
    raw("<div class='wrap map'><div class=titlebar><h1>Article map</h1>"
        "<form action=/map><select name=focus aria-label='Focus on a saved article' id=focus>");
    s = sql("SELECT path,title FROM saved WHERE owner=? ORDER BY title COLLATE NOCASE", user);
    rows(s) put("<option value='%s'%s>%s</option>", esc(col(s, 0)),
                same(focus, col(s, 0)) ? " selected" : "", esc(col(s, 1)));
    done(s);
    raw("</select><button class=primary>View</button></form></div><div class=maplayout><section class=linklist>");
    put("<h2><a href='/wiki/%s'>%s " icon(
            "arrow-up-right") "</a></h2>"
                              "<div class=titlebar><strong>Outgoing links</strong><span>%d</span></div>"
                              "<form class=filter action=/map><input type=hidden name=focus value='%s'>"
                              "<input type=search placeholder='Filter links' name=filter aria-label='Filter links' value='%s'>"
                              "<button aria-label='Apply filter'>" icon("search") "</button></form>",
        url(focus), esc(nodes[0].title), links, esc(focus), esc(q));
    s = sql(
        fmt("SELECT e.dst,e.label,s.path FROM edges e LEFT JOIN saved s ON s.owner=e.owner AND s.path=e.dst" FILTER
            " ORDER BY s.path IS NOT NULL DESC,e.rowid LIMIT %d OFFSET %d",
            TARGETS, (page - 1) * TARGETS),
        user, focus, q);
    rows(s) {
        const char *path = col(s, 0), *title = col(s, 1);
        int is_saved = col(s, 2) != NULL, found = 0;
        for (int i = 0; i < sources; i++)
            if (same(nodes[i].path, path))
                found = 1;
        if (!found)
            nodes[total++] = (Node){fmt("%s", path), fmt("%s", title), is_saved};
        put("<div class=linkitem><a href='/wiki/%s'>%s</a>", url(path), esc(title));
        if (is_saved)
            put("<a title='Focus on this article' href='/map?focus=%s'>" icon("waypoints") "</a>",
                url(path));
        else
            save_button(path, 0, "map");
        raw("</div>");
    }
    done(s);
    if (!links)
        raw("<p>No outgoing links found.</p>");
    if (links > TARGETS) {
        const char *base = fmt("/map?focus=%s&amp;filter=%s&amp;page=", url(focus), url(q));
        raw("<div class=pager>");
        if (page > 1)
            put("<a href='%s%d'>← Prev</a>", base, page - 1);
        put("%d / %d", page, (links + TARGETS - 1) / TARGETS);
        if (page * TARGETS < links)
            put("<a href='%s%d'>Next →</a>", base, page + 1);
        raw("</div>");
    }
    raw("</section>");
    draw(nodes, total, sources);
    raw("</div></div>");
}
void library(int graph) {
    start(graph ? "Article map" : "Saved articles", graph ? "map" : "saved");
    if (!count("SELECT count(*) FROM saved WHERE owner=?", "", "")) {
        put("<div class='wrap empty'>" icon(
                "bookmark") "<h1>%s</h1><p>Save an article to see it here and explore its outgoing links.</p>"
                            "<a class=primary href=/>Explore Wikipedia</a></div>",
            graph ? "Your map starts here" : "No saved articles yet");
    } else if (graph)
        map();
    else
        list();
    finish();
}
