#include "core.h"

void search_box(const char *q) {
    put("<form class=search action=/search role=search>" icon(
            "search") "<input type=search id=query name=q aria-label='Search Wikipedia' autocomplete=off placeholder='Search Wikipedia' required maxlength=160 value='%s'>"
                      "<kbd>/</kbd><button class=primary>Search</button><div id=suggestions hidden></div></form>",
        esc(q));
}
void start(const char *title, const char *active) {
    int copy = same(active, "copy");
    int dark = req->dark && !copy;
    put("<!doctype html><html lang=en%s><head><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
        "<title>%s · Wikipedia Reader</title><meta name=theme-color content='#881f2b'>"
        "<link rel=icon href='/mark.svg?v=" ASSET_VERSION "'><link rel=apple-touch-icon href='/icon-192.png?v=" ASSET_VERSION "'>"
        "<link rel=manifest href=/manifest.json>"
        "<script src='/host.js?v=" ASSET_VERSION "'></script>"
        "<link rel=stylesheet href='/style.css?v=" ASSET_VERSION "'>"
        "<link rel=preload href=/serif.woff2 as=font type=font/woff2 crossorigin>"
        "</head><body><header class=mast><div class='wrap bar'>"
        "<a href=/ class=brand><img src='/mark.svg?v=" ASSET_VERSION "' width=45 height=45 alt=''>Wikipedia</a>",
        dark ? " data-theme=dark" : "", esc(title));
    if (same(active, "article"))
        search_box("");
    raw("<nav>");
    const char *links[] = {"explore", "saved", "map"};
    const char *labels[] = {icon("compass") "Explore", icon("bookmark") "Saved",
                            icon("waypoints") "Article map"};
    for (int i = 0; i < 3; i++)
        put("<a href='/%s'%s>%s</a>", i ? links[i] : "",
            same(active, links[i]) ? " aria-current=page" : "", labels[i]);
    raw("</nav><div class=account>");
    if (copy)
        raw("<label class=round title='Toggle dark mode'>"
            "<input class=theme-switch type=checkbox role=switch autocomplete=off "
            "data-action=theme aria-label='Toggle dark mode'>");
    else
        put("<form method=post><button class=round type=submit name=reader_theme value=%d "
            "role=switch aria-checked=%s data-action=theme aria-label='Toggle dark mode' "
            "title='Toggle dark mode'>", !dark, dark ? "true" : "false");
    raw(icon("moon") icon("sun"));
    raw(copy ? "</label>" : "</button></form>");
    if (user)
        put("<details class=profile><summary>" icon("user-round") "%s" icon(
                "chevron-down") "</summary>"
                                "<div><a href=/history>Reading history</a><a href=/sets>Tab sets</a>"
                                "<a href=/saved>Saved articles</a><a href=/map>Article map</a><a href=/offline.html>Offline articles</a><form method=post action=/logout>"
                                "<input type=hidden name=csrf value='%s'><button>" icon(
                                    "log-out") "Sign out</button></form></div></details>",
            esc(user), csrf);
    else
        raw("<a href=/login>Sign in</a><a class=primary href=/register>Create account</a>");
    raw("</div></div></header>");
    if (user && !copy && !same(active, "auth"))
        reading_bar(active);
    if (!same(active, "article") && !same(active, "explore") && !same(active, "auth") &&
        !same(active, "copy") && !same(active, "new") && !same(active, "history") && !same(active, "sets")) {
        raw("<div class=strip><div class=wrap>");
        search_box(param("q"));
        raw("<a href=/random>" icon("shuffle") "Random article</a></div></div>");
    }
    raw("<main>");
}
void finish(void) {
    raw("</main><footer><div class=wrap><span>Wikipedia Reader &nbsp;·&nbsp; English edition, December 2026</span>"
        "<a href=/history>Reading history</a><a href=/sets>Tab sets</a>"
        "<a href=/offline.html>Offline articles</a><a href='https://creativecommons.org/licenses/by-sa/4.0/'>CC BY-SA 4.0</a>"
        "</div></footer></body></html>");
}
void notice(int status, const char *heading, const char *message) {
    req->status = status;
    start(heading, "");
    put("<div class='wrap empty'><h1>%s</h1><p>%s</p><a class=primary href=/>Explore Wikipedia</a></div>",
        esc(heading), esc(message));
    finish();
}
void save_button(const char *path, int is_saved, const char *back) {
    const char *label = is_saved ? "Remove from saved" : "Save article";
    const char *text = same(back, "article") ? (is_saved ? "Saved" : "Save article") : "";
    if (!user)
        put("<a class='save action' title='%s' aria-label='%s' href='/login?save=%s'>" icon(
                "bookmark") "%s</a>",
            label, label, url(path), text);
    else
        put("<form action='/%s' method=post><input type=hidden name=csrf value='%s'><input type=hidden name=back value='%s'>"
            "<input type=hidden name=path value='%s'><button aria-label='%s' title='%s' class='save action %s'>" icon(
                "bookmark") "%s</button></form>",
            is_saved ? "remove" : "save", csrf, back, esc(path), label, label, is_saved ? "filled" : "",
            text);
}

typedef struct {
    const char *path, *title, *image, *intro;
} Feature;
static const Feature features[] = {
    {"The_Great_Wave_off_Kanagawa", "The Great Wave off Kanagawa", "wave",
     "In Hokusai’s woodblock print, a towering wave curls over three boats off the coast of Japan. In the distance, Mount Fuji looks almost small enough to fit beneath it."},
    {"The_Starry_Night", "The Starry Night", "night",
     "Vincent van Gogh painted this night sky in 1889. He combined the view from his window in Saint-Rémy-de-Provence with an imagined village beneath the stars."},
    {"Wanderer_Above_the_Sea_of_Fog", "Wanderer above the Sea of Fog", "fog",
     "A solitary figure stands above a valley filled with mist. Painted around 1818 by Caspar David Friedrich, the scene became an emblem of German Romanticism."}};
void home(void) {
    start("Explore", "explore");
    raw("<div class=hero><div class=wrap><div class=heroContent>"
        "<div class=eyebrow>" icon("globe") "English edition</div>"
                                            "<h1>The Free Encyclopedia</h1>");
    search_box("");
    raw("<div class=shortcuts><a href=/random>" icon("shuffle") "Random article</a><a href='#topics'>" icon(
        "layout-grid") "Browse topics</a></div></div></div></div>"
                       "<div class='wrap home'><div class=columns><section><div class=rule><h2>" icon(
                           "star") "Featured article</h2>"
                                   "<div class=controls><button class=round aria-label='Previous article' data-action=previous>" icon(
                                       "chevron-left") "</button>"
                                                       "<button class=round aria-label='Next article' data-action=next>" icon(
                                                           "chevron-right") "</button></div></div>"
                                                                            "<div aria-live=polite>");
    for (int i = 0; i < 3; i++) {
        const Feature *f = &features[i];
        put("<div class=feature id=slide%d%s><a href='/wiki/%s'><img width=350 height=235 src='/%s.webp' alt='%s'></a>"
            "<div><h3><a href='/wiki/%s'>%s</a></h3><p>%s</p>"
            "<a class=read href='/wiki/%s'>Read article" icon("arrow-right") "</a></div></div>",
            i, i ? " hidden" : "", f->path, f->image, f->title, f->path, f->title, f->intro, f->path);
    }
    raw("</div></section><section id=topics><div class=rule><h2>" icon(
        "layout-grid") "Browse by topic</h2></div><div class=topics>");
    const char *topics[][3] = {
        {"Science", "atom", "Science"},        {"History", "landmark", "History"},
        {"The_arts", "palette", "Arts"},       {"Geography", "earth", "Geography"},
        {"Philosophy", "brain", "Philosophy"}, {"Technology", "cpu", "Technology"},
        {"Nature", "leaf", "Nature"},          {"Society", "users-round", "Society"}};
    for (int i = 0; i < 8; i++)
        put("<a href='/wiki/%s'><svg class=icon aria-hidden=true><use href='/icons.svg#%s'/></svg>%s</a>",
            topics[i][0], topics[i][1], topics[i][2]);
    raw("</div></section></div><section class=discover><div class=rule><h2>" icon(
        "compass") "Discover more</h2>"
                   "<a class=read href=/random>Surprise me" icon(
                       "shuffle") "</a></div><div class=cards>");
    const char *cards[][4] = {
        {"Machu_Picchu", "Machu Picchu", "History", "Machu_Picchu%252C_2023_(012).jpg"},
        {"Andromeda_Galaxy", "Andromeda Galaxy", "Astronomy", "M31-Andromede-16-09-2023-Hamois.jpg"},
        {"Neuschwanstein_Castle", "Neuschwanstein Castle", "Architecture",
         "Schloss_Neuschwanstein_(45_mm).jpg"},
        {"Aurora", "Aurora", "Nature", "Aurora_borealis_over_Eielson_Air_Force_Base%252C_Alaska.jpg"}};
    for (int i = 0; i < 4; i++) {
        const char **a = cards[i];
        put("<div><a href='/wiki/%s'><img loading=lazy alt='' src='/media/_assets_/d1f33b1cb42dc60ec0e42c6954875701/%s'></a>"
            "<div class=cardtext><div><small>%s</small><h3><a href='/wiki/%s'>%s</a></h3></div>",
            a[0], a[3], a[2], a[0], a[1]);
        save_button(a[0], saved(a[0]), "home");
        raw("</div></div>");
    }
    raw("</div></section></div>");
    finish();
}
void auth(int signup, const char *error) {
    char *path = param("save"), *to = param("to");
    const char *title = signup ? "Create account" : "Sign in";
    start(title, "auth");
    put("<div class=paper><div class=auth><img src='/mark.svg?v=" ASSET_VERSION "' width=52 alt=''><h1>%s</h1>"
        "<p>%s</p>",
        title,
        *path             ? "Save this article to your personal library."
        : same(to, "map") ? "Explore the connections between your saved articles."
        : same(to, "history") ? "Sign in to keep a private history of the articles you read."
        : same(to, "sets") || same(to, "new") ? "Organize articles into tab sets and pick up where you left off."
                          : "Keep your reading history, tab sets and saved articles together.");
    if (error)
        put("<p role=alert>%s</p>", esc(error));
    put("<form method=post action='/%s'><input type=hidden name=save value='%s'><input type=hidden name=to value='%s'>"
        "<label>Username<input name=username required minlength=3 maxlength=32 autocomplete=username value='%s'></label>"
        "<label>Password<input type=password name=password required autocomplete='%s-password' minlength=8 maxlength=256></label>"
        "%s<button class=primary>%s</button></form><p>%s <a href='/%s?to=%s&amp;save=%s'>%s</a></p></div></div>",
        signup ? "register" : "login", esc(path), esc(to), esc(param("username")),
        signup ? "new" : "current", signup ? "<span>Use at least 8 characters.</span>" : "", title,
        signup ? "Already have an account?" : "New here?", signup ? "login" : "register", url(to),
        url(path), signup ? "Sign in" : "Create account");
    finish();
}
typedef struct {
    int compact, n, limit;
    const char *first;
} Results;
static void hit(const char *path, const char *title, const char *snippet, void *data) {
    Results *r = data;
    // Count the underlying index rows even when an exact match was pinned above them.
    if (++r->n > r->limit || (r->first && same(path, r->first)))
        return;
    if (r->compact)
        put("<a href='/wiki/%s'>" icon("search") "%s</a>", url(path), esc(title));
    else {
        put("<div class=row><div><h3><a href='/wiki/%s'>%s</a></h3>", url(path), esc(title));
        if (*snippet) {
            char *plain = fmt("%s", snippet), *d = plain;
            for (char *p = plain; *p; p++) {
                if (!strncmp(p, "<b>", 3))
                    p += 2;
                else if (!strncmp(p, "</b>", 4))
                    p += 3;
                else
                    *d++ = *p;
            }
            *d = 0;
            put("<p>%s</p>", esc(plain));
        }
        raw("</div>");
        save_button(path, saved(path), "search");
        raw("</div>");
    }
}
void search(int compact) {
    char *q = param("q");
    while (isspace((unsigned char)*q))
        q++;
    size_t n = strlen(q);
    while (n && isspace((unsigned char)q[n - 1]))
        q[--n] = 0;
    if (n > 160 || !n) {
        if (compact)
            return;
        return notice(400, "Search Wikipedia", "Enter a title or phrase of up to 160 characters.");
    }
    int full = same(param("mode"), "text"), page = page_number();
    Results r = {.compact = compact, .limit = compact ? 6 : 20};
    if (!compact) {
        start("Search", "");
        put("<div class='wrap narrow'><h1>Results for “%s”</h1><div class=tabs>"
            "<a class='%s' href='/search?q=%s'>Article titles</a><a class='%s' href='/search?q=%s&amp;mode=text'>Full text</a></div>",
            esc(q), full ? "" : "current", url(q), full ? "current" : "", url(q));
    }
    if (!full && page == 1) {
        char *path = fmt("%s", q);
        for (char *s = path; *s; s++)
            if (*s == ' ')
                *s = '_';
        path[0] = toupper((unsigned char)path[0]);
        Item item = {0};
        if (article_get(path, &item, TITLE_ONLY)) {
            hit(item.path, item.title, "", &r);
            if (!compact)
                r.n = 0;
            r.first = fmt("%s", item.path);
            article_free(&item);
        }
    }
    int ok = archive_search(q, full, (page - 1) * r.limit, r.limit + 1, hit, &r);
    if (compact) {
        put("<a class=read href='/search?q=%s'>See all results" icon("arrow-right") "</a>", url(q));
        return;
    }
    if (!r.n && !r.first)
        raw(ok ? "<p>No matching articles. Try a different spelling or search mode.</p>"
               : "<p>Search is currently unavailable.</p>");
    raw("<div class=pager>");
    const char *base = fmt("/search?q=%s&amp;mode=%s&amp;page=", url(q), full ? "text" : "titles");
    if (page > 1)
        put("<a href='%s%d'>← Previous</a>", base, page - 1);
    if (r.n > r.limit)
        put("<a href='%s%d'>Next →</a>", base, page + 1);
    raw("</div></div>");
    finish();
}
