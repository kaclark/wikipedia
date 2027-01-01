// libzim exposes a C++ API. Keep its lifetimes and exceptions behind a C ABI.
#include "archive.h"
#include <zim/archive.h>
#include <zim/item.h>
#include <zim/search.h>
#include <zim/suggestion.h>
#include <cstring>
#include <cstdio>
#include <memory>

static std::unique_ptr<zim::Archive> archive;

int archive_open(const char *file) {
    try {
        archive = std::make_unique<zim::Archive>(file);
        fprintf(stderr, "Opened %s (%u entries in title index)\n", file, archive->getArticleCount());
        return 1;
    } catch (const std::exception &e) {
        fprintf(stderr, "Cannot open archive: %s\n", e.what());
        return 0;
    }
}
int article_get(const char *path, Item *out, FetchMode mode) {
    try {
        auto entry = path ? archive->getEntryByPath(path) : archive->getRandomEntry();
        auto item = entry.getItem(true);
        auto mime = item.getMimetype();
        if (mode == MEDIA ? mime.rfind("image/", 0) != 0 : mime != "text/html")
            return 0;
        if (item.getSize() > 32 * 1024 * 1024)
            return 0;
        if (mode == TITLE_ONLY) {
            out->path = strdup(item.getPath().c_str());
            out->title = strdup(item.getTitle().c_str());
            return 1;
        }
        auto data = item.getData();
        out->path = strdup(item.getPath().c_str());
        out->title = strdup(item.getTitle().c_str());
        out->mime = strdup(mime.c_str());
        out->size = data.size();
        out->bytes = (char *)malloc(data.size() + 1);
        memcpy(out->bytes, data.data(), data.size());
        out->bytes[data.size()] = 0;
        return 1;
    } catch (const std::exception &) {
        return 0;
    }
}
void article_free(Item *i) {
    free(i->path);
    free(i->title);
    free(i->mime);
    free(i->bytes);
}
int archive_search(const char *q, int fulltext, int start, int count, hit_fn hit, void *ctx) {
    try {
        // Xapian searchers cannot be shared between facil.io workers.
        if (fulltext) {
            thread_local zim::Searcher searcher(*archive);
            auto result = searcher.search(zim::Query(q)).getResults(start, count);
            for (auto it = result.begin(); it != result.end(); ++it)
                hit(it.getPath().c_str(), it.getTitle().c_str(), it.getSnippet().c_str(), ctx);
        } else {
            thread_local zim::SuggestionSearcher searcher(*archive);
            auto result = searcher.suggest(q).getResults(start, count);
            for (auto it = result.begin(); it != result.end(); ++it)
                hit(it->getPath().c_str(), it->getTitle().c_str(), "", ctx);
        }
        return 1;
    } catch (const std::exception &e) {
        fprintf(stderr, "Search failed: %s\n", e.what());
        return 0;
    }
}
