#include "core.h"
#include <libxml/HTMLparser.h>

// Rebuild a small, inert subset of the archived markup. Never run its scripts.
static const char *prop(xmlNode *n, const char *key) {
    for (xmlAttr *a = n->properties; a; a = a->next)
        if (same((const char *)a->name, key) && a->children && a->children->content)
            return (const char *)a->children->content;
    return "";
}
static int word(const char *list, const char *s) {
    size_t k = strlen(s);
    if (!k)
        return 0;
    for (const char *p = list; (p = strstr(p, s)); p += k)
        if ((p == list || p[-1] == ' ') && (!p[k] || p[k] == ' '))
            return 1;
    return 0;
}
static xmlNode *content(xmlNode *n) {
    for (; n; n = n->next)
        if (n->type == XML_ELEMENT_NODE) {
            if (word(prop(n, "class"), "mw-parser-output"))
                return n;
            xmlNode *r = content(n->children);
            if (r)
                return r;
        }
    return NULL;
}
static xmlDoc *parse(Item i) {
    return htmlReadMemory(i.bytes, i.size, NULL, "UTF-8",
                          HTML_PARSE_NONET | HTML_PARSE_NOERROR | HTML_PARSE_NOWARNING |
                              HTML_PARSE_COMPACT);
}
static void toc(xmlNode *n) {
    for (; n; n = n->next)
        if (n->type == XML_ELEMENT_NODE) {
            if (same((const char *)n->name, "h2") && *prop(n, "id")) {
                xmlChar *t = xmlNodeGetContent(n);
                put("<a href='#%s'>%s</a>", url(prop(n, "id")), esc((char *)t));
                xmlFree(t);
            } else
                toc(n->children);
        }
}
// The ZIM stores links relative to the current article, including ../ on subpages.
static char *local(const char *src, const char *base) {
    if (!*src || *src == '#' || !strncmp(src, "//", 2) || strstr(src, "://"))
        return NULL;
    if (!strncmp(src, "/wiki/", 6)) {
        src += 6;
        base = "";
    }
    if (*src == '/') {
        src++;
        base = "";
    }
    size_t prefix = 0;
    const char *slash = strrchr(base, '/');
    if (slash)
        prefix = slash - base + 1;
    while (!strncmp(src, "../", 3)) {
        src += 3;
        if (prefix)
            prefix--;
        while (prefix && base[prefix - 1] != '/')
            prefix--;
    }
    while (!strncmp(src, "./", 2))
        src += 2;
    size_t len = strcspn(src, "#?");
    if (!len)
        return NULL;
    return fmt("%.*s%s", (int)prefix, base, decode(fmt("%.*s", (int)len, src), 0));
}
static int skip(xmlNode *n) {
    const char *style = prop(n, "style");
    if (strstr(style, "display:none") || strstr(style, "display: none"))
        return 1;
    const char *cls = prop(n, "class");
    return word(
               "style script noscript form button textarea link meta iframe object embed svg input template",
               (char *)n->name) ||
           word(cls, "mw-empty-elt") || word(cls, "mw-editsection") || word(cls, "noprint") ||
           word(cls, "navbox") || word(cls, "sidebar") || word(cls, "shortdescription") ||
           word(cls, "metadata") || word(cls, "mw-hidden-catlinks") || word(cls, "authority-control");
}
// First image and caption remain visible while the longer fact table is folded.
static xmlNode *inside(xmlNode *n, const char *tag, const char *cls) {
    for (; n; n = n->next)
        if (n->type == XML_ELEMENT_NODE && !skip(n)) {
            if ((!tag || same((char *)n->name, tag)) && (!cls || word(prop(n, "class"), cls)))
                return n;
            xmlNode *found = inside(n->children, tag, cls);
            if (found)
                return found;
        }
    return NULL;
}
static void render(xmlNode *n, const char *base);
static void open_box(xmlNode *n, const char *base) {
    xmlNode *img = inside(n->children, "img", NULL);
    xmlNode *caption = inside(n->children, NULL, "infobox-caption");
    raw("<div class=facts>");
    if (strncmp(req->path, "/copy/", 6) && img && atoi(prop(img, "width")) >= 70) {
        char *path = local(prop(img, "src"), base);
        if (path) {
            put("<div class=portrait><img src='/media/%s' width='%s' alt='%s'>", url(path),
                esc(prop(img, "width")), esc(prop(img, "alt")));
            if (caption) {
                raw("<div>");
                render(caption->children, base);
                raw("</div>");
            }
            raw("</div>");
        }
    }
    raw("<details><summary>" icon("list") "Article details" icon("chevron-down") "</summary>");
}
static void render(xmlNode *n, const char *base) {
    for (; n; n = n->next) {
        if (n->type == XML_TEXT_NODE) {
            raw(esc((char *)n->content));
            continue;
        }
        if (n->type != XML_ELEMENT_NODE || skip(n))
            continue;
        const char *tag = (char *)n->name;
        int box = same(tag, "table") && word(prop(n, "class"), "infobox") && n->parent &&
                  same((char *)n->parent->name, "section");
        if (box)
            open_box(n, base);
        int show = word(
            "math mrow mi mo mn ms mtext msup msub msubsup mfrac mroot msqrt mstyle mspace mtable mtr mtd munder mover munderover menclose mpadded mphantom mmultiscripts mprescripts none semantics a i b u p ol ul li dl dd dt em strong sup sub small s del ins mark cite q blockquote br hr wbr div span section h2 h3 h4 h5 h6 table tr th td caption thead tbody tfoot colgroup abbr pre code kbd samp var ruby rt rp figure figcaption img bdi bdo time details summary",
            tag);
        const char *src = prop(n, "src");
        if (same(tag, "img") && (!*src || !strncmp(req->path, "/copy/", 6)))
            continue;
        if (show) {

            put("<%s", tag);
            const char *attrs[] = {"class", "id",      "alt",     "lang",  "dir",
                                   "title", "colspan", "rowspan", "start", "width"};
            for (unsigned i = 0; i < sizeof(attrs) / sizeof(*attrs); i++) {
                if (i == 9 && !same(tag, "img"))
                    continue;
                const char *v = prop(n, attrs[i]);
                if (*v)
                    put(" %s='%s'", attrs[i], esc(v));
            }
            if (*tag == 'm') {
                const char *mathattrs[] = {"display",     "displaystyle", "scriptlevel", "stretchy",
                                           "mathvariant", "accent",       "fence",       "linethickness",
                                           "columnalign", "rowspacing",   "minsize",     "maxsize",
                                           "lspace",      "rspace"};
                for (unsigned k = 0; k < sizeof(mathattrs) / sizeof(*mathattrs); k++) {
                    const char *v = prop(n, mathattrs[k]);
                    if (*v)
                        put(" %s='%s'", mathattrs[k], esc(v));
                }
            }
            if (same(tag, "a")) {
                const char *h = prop(n, "href");
                if (!strncmp(h, "https://", 8) || !strncmp(h, "http://", 7) || !strncmp(h, "//", 2))
                    put(" href='%s%s' target=_blank rel='external noopener noreferrer'",
                        *h == '/' ? "https:" : "", esc(h));
                else if (*h == '#')
                    put(" href='%s'", esc(h));
                else {
                    char *p = local(h, base);
                    const char *fragment = strchr(h, '#');
                    if (p)
                        put(" href='/wiki/%s%s'", url(p), fragment ? esc(fragment) : "");
                }
            } else if (same(tag, "img")) {
                char *p = local(src, base);
                if (p)
                    put(" loading=lazy decoding=async src='/media/%s'", url(p));
            }
            raw(">");
        }
        render(n->children, base);
        if (show && !word("br hr wbr img", tag))
            put("</%s>", tag);
        if (box)
            raw("</details></div>");
    }
}
// Template styles sometimes occupy an otherwise empty paragraph.
static int has_visible_text(xmlNode *node) {
    for (; node; node = node->next) {
        if (node->type == XML_TEXT_NODE && !xmlIsBlankNode(node))
            return 1;
        if (node->type == XML_ELEMENT_NODE && !skip(node) && has_visible_text(node->children))
            return 1;
    }
    return 0;
}

void article(const char *path, int offline) {
    Item i = {0};
    if (!article_get(path, &i, ARTICLE))
        return notice(404, "Article not found", "Try searching for another title in this edition.");
    if (!offline && !same(i.path, path)) {
        redirect(fmt("/wiki/%s", url(i.path)));
        article_free(&i);
        return;
    }
    xmlDoc *doc = parse(i);
    xmlNode *root = content(xmlDocGetRootElement(doc));
    if (!root) {
        xmlFreeDoc(doc);
        article_free(&i);
        return notice(422, "Unable to display article", "The archived content couldn’t be read.");
    }
    if (user && !offline && !req->skip_read && !read_article(i.path, i.title))
        fprintf(stderr, "Could not record reading state: %s\n", sqlite3_errmsg(db));
    start(i.title, offline ? "copy" : "article");
    raw("<progress id=progress aria-label=Reading max=100 value=0></progress><div class='wrap reader'><aside><details id=contents><summary>" icon(
        "list") "Contents" icon("chevron-down") "</summary><div><a href='#top'>Introduction</a>");
    toc(root->children);
    raw("</div></details>");
    xmlNode *lead = inside(root->children, "section", NULL);
    // Page templates can leave blank paragraphs ahead of the actual introduction.
    int found_intro = 0;
    int notes = 0;
    for (xmlNode *n = lead ? lead->children : NULL; n; n = n->next) {
        if (!found_intro && n->type == XML_ELEMENT_NODE && same((char *)n->name, "p") && !skip(n)) {
            if (has_visible_text(n->children)) {
                xmlSetProp(n, (xmlChar *)"class", (xmlChar *)"introduction");
                found_intro = 1;
            } else if (!inside(n->children, "img", NULL)) {
                xmlSetProp(n, (xmlChar *)"class", (xmlChar *)"metadata");
            }
        }
        if (n->type != XML_ELEMENT_NODE || !word(prop(n, "class"), "hatnote"))
            continue;
        if (!notes++)
            raw("<details class=other><summary>Related titles" icon("chevron-down") "</summary>");
        raw("<p>");
        render(n->children, i.path);
        raw("</p>");
        xmlSetProp(n, (xmlChar *)"class", (xmlChar *)"metadata");
    }
    if (notes)
        raw("</details>");
    raw("</aside><article id=top><div class=articleHead>");
    put("<h1>%s</h1><div class=tools>", esc(i.title));
    raw("<div class=typeSize><button data-action=smaller aria-label='Smaller text'>A−</button><button data-action=larger aria-label='Larger text'>A+</button></div>");
    if (offline)
        raw("<a href=/offline.html>Offline articles</a>");
    else {
        put("<button class=action id=download data-action=download data-path='%s'>" icon(
                "download") "<span>Read offline</span></button>",
            url(i.path));
        save_button(i.path, saved(i.path), "article");
    }
    raw("</div></div><div class=prose>");
    render(root->children, i.path);
    put("</div><div class=credit>Text by <a href='https://en.wikipedia.org/wiki/%s?action=history'>Wikipedia contributors</a>, "
        "adapted for this reader under <a href='https://creativecommons.org/licenses/by-sa/4.0/'>CC BY-SA 4.0</a>. "
        "Media may have separate licenses. <a href='https://en.wikipedia.org/wiki/%s'>Original article</a></div></article></div>",
        url(i.path), url(i.path));
    finish();
    xmlFreeDoc(doc);
    article_free(&i);
}
static int extract(xmlNode *n, const char *src, sqlite3_stmt *insert) {
    for (; n; n = n->next) {
        if (n->type != XML_ELEMENT_NODE || skip(n))
            continue;
        if (same((char *)n->name, "a")) {
            char *p = local(prop(n, "href"), src);
            if (!p || same(p, src) || !strncmp(p, "Category:", 9) || !strncmp(p, "File:", 5) ||
                !strncmp(p, "Help:", 5) || !strncmp(p, "Wikipedia:", 10) || !strncmp(p, "Special:", 8))
                continue;
            const char *title = prop(n, "title");
            if (!*title) {
                char *s = fmt("%s", p);
                for (char *t = s; *t; t++)
                    if (*t == '_')
                        *t = ' ';
                title = s;
            }
            sqlite3_bind_text(insert, 3, p, -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(insert, 4, title, -1, SQLITE_TRANSIENT);
            if (sqlite3_step(insert) != SQLITE_DONE)
                return 0;
            sqlite3_reset(insert);
        } else if (!extract(n->children, src, insert))
            return 0;
    }
    return 1;
}
int save_article(const char *path, const char **canonical) {
    Item i = {0};
    if (!article_get(path, &i, ARTICLE))
        return 0;
    *canonical = fmt("%s", i.path);
    xmlDoc *doc = parse(i);
    xmlNode *root = content(xmlDocGetRootElement(doc));
    int ok = root && run(sql("BEGIN IMMEDIATE"));
    if (ok) {
        ok = run(
            sql("INSERT OR IGNORE INTO saved(owner,path,title) VALUES(?,?,?)", user, i.path, i.title));
        if (ok && sqlite3_changes(db)) {
            sqlite3_stmt *s = sql("INSERT OR IGNORE INTO edges VALUES(?,?,?,?)", user, i.path, "", "");
            ok = extract(root->children, i.path, s);
            done(s);
        }
        // A link followed through an archive redirect should meet its saved node.
        if (ok && !same(path, i.path)) {
            ok = run(sql("UPDATE OR IGNORE edges SET dst=?,label=? WHERE owner=? AND dst=? AND src<>?",
                         i.path, i.title, user, path, i.path)) &&
                 run(sql("DELETE FROM edges WHERE owner=? AND dst=?", user, path));
        }
        if (ok)
            ok = run(sql("COMMIT"));
        if (!ok)
            run(sql("ROLLBACK"));
    }
    xmlFreeDoc(doc);
    article_free(&i);
    return ok;
}
