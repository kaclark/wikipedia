#include "app.h"
#define FIO_LOG
#define FIO_SERVER
#define FIO_HTTP
#include "fio-stl.h"

static char *copy_str(fio_str_info_s s) {
    return strndup(s.buf ? s.buf : "", s.len);
}
static void header(fio_http_s *h, char *key, const char *value) {
    fio_http_response_header_set(h, FIO_STR_INFO1(key), FIO_STR_INFO1((char *)value));
}
static int same_origin(fio_http_s *h) {
    fio_str_info_s site = fio_http_request_header(h, FIO_STR_INFO1("sec-fetch-site"), 0);
    if (site.len && (site.len != 11 || memcmp(site.buf, "same-origin", 11)))
        return 0;
    fio_str_info_s origin = fio_http_request_header(h, FIO_STR_INFO1("origin"), 0);
    fio_str_info_s host = fio_http_request_header(h, FIO_STR_INFO1("host"), 0);
    if (!origin.len)
        return 1;
    size_t prefix = origin.len >= 8 && !memcmp(origin.buf, "https://", 8)  ? 8
                    : origin.len >= 7 && !memcmp(origin.buf, "http://", 7) ? 7
                                                                           : 0;
    return prefix && host.len && origin.len == prefix + host.len &&
           !strncasecmp(origin.buf + prefix, host.buf, host.len);
}
static void respond(fio_http_s *h) {
    int post = fio_http_method_is_post(h);
    if ((!post && !fio_http_method_is_get(h) && !fio_http_method_is_head(h)) ||
        (post && !same_origin(h))) {
        fio_http_status_set(h, post ? 403 : 405);
        fio_http_write(h, .buf = "Request refused", .len = 15, .finish = 1);
        return;
    }
    fio_str_info_s theme = fio_http_cookie(h, "wreader_theme", 13);
    Request r = {.path = copy_str(fio_http_path(h)),
                 .skip_read = fio_http_method_is_head(h) ||
                              fio_http_request_header(h, FIO_STR_INFO1("sec-purpose"), 0).len ||
                              fio_http_request_header(h, FIO_STR_INFO1("purpose"), 0).len,
                 .dark = theme.len == 1 && theme.buf[0] == '1',
                 .query = copy_str(fio_http_query(h)),
                 .cookie = copy_str(fio_http_cookie(h, "wreader", 7)),
                 .post = post ? copy_str(fio_http_body_read(h, fio_http_body_length(h))) : NULL,
                 .type = "text/html; charset=utf-8",
                 .status = 200};
    serve(&r);
    fio_http_status_set(h, r.status);
    header(h, "content-type", r.type);
    header(h, "x-content-type-options", "nosniff");
    header(h, "referrer-policy", "same-origin");
    header(h, "cache-control",
           !strncmp(r.type, "image/", 6) ? "public, max-age=86400" : "private, no-store");
    header(
        h, "content-security-policy",
        "default-src 'self'; script-src 'self' 'wasm-unsafe-eval'; object-src 'none'; base-uri 'none'; frame-ancestors 'none'; form-action 'self'");
    if (!strncmp(r.path, "/copy/", 6) && r.status == 200)
        header(h, "x-reader-copy", "1");
    if (r.location)
        header(h, "location", r.location);
    if (r.new_cookie)
        header(h, "set-cookie", r.new_cookie);
    fio_http_write(h, .buf = r.body ? r.body : "", .len = r.size, .copy = (r.size != 0), .finish = 1);
    free((void *)r.path);
    free((void *)r.query);
    free((void *)r.post);
    free((void *)r.cookie);
    free(r.body);
    cleanup();
}
int main(void) {
    static fio_io_async_s queue;
    if (!initialize())
        return 1;
    fio_http_mimetype_register("wasm", 4, FIO_STR_INFO1("application/wasm"));
    fio_io_async_attach(&queue, 4);
    if (!fio_http_listen("tcp://0.0.0.0:9332", .on_http = respond, .queue = &queue,
                         .public_folder = FIO_STR_INFO1("./public"), .max_body_size = 16384))
        return 1;
    fio_io_start(0);
    return 0;
}
