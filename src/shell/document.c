/* src/shell/document.c -- a document of a type that is not HTML's, made as Chromium makes it.

   ITS TYPE is what its server says it is; where that is nothing, or text/plain over bytes that are no text, what its first
   bytes say (MIME Sniffing 7, as Chromium has it: a file of this machine is never HTML by its bytes). Then:

     a text (any text/ type a browser shows, a script, a style sheet): one pre, its white space kept and its lines broken
     (the style attribute Chromium gives it), its line ends made one, a NUL a U+FFFD; JSON the same, without the style, and
     an empty div after it, where Chromium's viewer puts its box; an empty one: nothing;
     an image: one img on a dark ground, in the middle, no larger than the window, the document's title its name and size;
     a film or a sound: one video (which this engine draws no picture of);
     anything else -- a PDF, a font, an archive, a table of values -- is no page: a browser saves it.

   None of these has a DOCTYPE and none is in quirks mode. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "../net/url.h"
#include <vector.pl>
#include <amb.pl>

amb_interface(dom);
amb_interface(html);

#include "../html/encoding.h"
#include "../paint/image.h"
#include "document.h"

void html_text_bytes(html_parser *p, const char *src, size_t n, const char *type, size_t type_len, int file, vector<char> *out);

/* ---- its type ---- */

static int dt_is(const char *t, const char *const *all, size_t n) {
    for (size_t i = 0; i < n; i++) if (strcmp(t, all[i]) == 0) return 1;
    return 0;
}
/* a script's type (MIME Sniffing 4.6) */
static int dt_script(const char *t) {
    static const char *const js[] = { "application/ecmascript", "application/javascript", "application/x-ecmascript", "application/x-javascript" };
    return dt_is(t, js, sizeof js / sizeof js[0]);      /* the text/ ones are texts already */
}
/* the types of text a browser saves (Chromium's kUnsupportedTextTypes) */
static int dt_saved(const char *t) {
    static const char *const no[] = { "text/calendar", "text/x-calendar", "text/x-vcalendar", "text/vcalendar", "text/vcard", "text/x-vcard", "text/directory",
                                      "text/ldif", "text/qif", "text/x-qif", "text/x-csv", "text/x-vcf", "text/rtf", "text/comma-separated-values", "text/csv",
                                      "text/tab-separated-values", "text/tsv", "text/ofx", "text/vnd.sun.j2me.app-descriptor", "text/x-ms-iqy", "text/x-ms-odc" };
    return dt_is(t, no, sizeof no / sizeof no[0]);
}
static int dt_ends(const char *t, const char *z) {
    size_t n = strlen(t), k = strlen(z);
    return n > k && strcmp(t + n - k, z) == 0;
}
static int dt_of(const char *t) {
    static const char *const markup[] = { "text/html", "text/xml", "application/xml", "application/xhtml+xml", "image/svg+xml" };
    if (dt_is(t, markup, sizeof markup / sizeof markup[0]) || dt_ends(t, "+xml")) return AMB_DOC_HTML;
    if (strcmp(t, "application/json") == 0 || strcmp(t, "text/json") == 0 || dt_ends(t, "+json")) return AMB_DOC_JSON;
    if (strncmp(t, "image/", 6) == 0) return AMB_DOC_IMAGE;
    if (strncmp(t, "video/", 6) == 0 || strncmp(t, "audio/", 6) == 0) return AMB_DOC_MEDIA;
    if ((strncmp(t, "text/", 5) == 0 && !dt_saved(t)) || dt_script(t)) return AMB_DOC_TEXT;
    return AMB_DOC_NONE;
}
/* bytes no text has among the first 1,445 (a resource's header, MIME Sniffing 5.1), a text's byte order mark not first */
static int dt_binary(const unsigned char *s, size_t n) {
    if (n >= 2 && ((s[0] == 0xFE && s[1] == 0xFF) || (s[0] == 0xFF && s[1] == 0xFE))) return 0;
    for (size_t i = 0; i < n && i < 1445; i++) if (s[i] <= 8 || s[i] == 0xB || (s[i] >= 0xE && s[i] <= 0x1A) || (s[i] >= 0x1C && s[i] <= 0x1F)) return 1;
    return 0;
}
/* the type a file's first bytes give away, or 0 */
static const char *dt_magic(const unsigned char *s, size_t n) {
    static const struct { const char *bytes; size_t n; const char *type; } all[] = {
        { "\x89PNG\r\n\x1a\n", 8, "image/png" }, { "GIF87a", 6, "image/gif" }, { "GIF89a", 6, "image/gif" }, { "\xff\xd8\xff", 3, "image/jpeg" },
        { "BM", 2, "image/bmp" }, { "\0\0\1\0", 4, "image/x-icon" }, { "\0\0\2\0", 4, "image/x-icon" }, { "%PDF-", 5, "application/pdf" },
        { "OggS\0", 5, "application/ogg" }, { "ID3", 3, "audio/mpeg" }, { "\x1a\x45\xdf\xa3", 4, "video/webm" }, { "wOFF", 4, "font/woff" },
        { "wOF2", 4, "font/woff2" }, { "\x1f\x8b\x08", 3, "application/gzip" }, { "PK\3\4", 4, "application/zip" } };
    if (n >= 14 && memcmp(s, "RIFF", 4) == 0 && memcmp(s + 8, "WEBPVP", 6) == 0) return "image/webp";
    if (n >= 12 && memcmp(s, "RIFF", 4) == 0 && memcmp(s + 8, "WAVE", 4) == 0) return "audio/wave";
    if (n >= 12 && memcmp(s + 4, "ftyp", 4) == 0) return "video/mp4";
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) if (n >= all[i].n && memcmp(s, all[i].bytes, all[i].n) == 0) return all[i].type;
    return 0;
}
/* HTML by its first tag (MIME Sniffing 7.1), or XML by its declaration: the type, or 0 */
static const char *dt_markup(const char *s, size_t n) {
    static const char *const tags[] = { "<!doctype html", "<html", "<head", "<script", "<iframe", "<h1", "<div", "<font", "<table", "<a", "<style", "<title", "<b", "<body",
                                        "<br", "<p" };
    size_t i = 0;
    while (i < n && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r' || s[i] == '\f')) i++;
    if (n - i >= 5 && memcmp(s + i, "<?xml", 5) == 0) return "text/xml";
    if (n - i >= 4 && memcmp(s + i, "<!--", 4) == 0) return "text/html";
    for (size_t k = 0; k < sizeof tags / sizeof tags[0]; k++) {
        size_t m = strlen(tags[k]), j = 0;
        if (n - i <= m || (s[i + m] != ' ' && s[i + m] != '>')) continue;
        while (j < m && (s[i + j] >= 'A' && s[i + j] <= 'Z' ? s[i + j] + 32 : s[i + j]) == tags[k][j]) j++;
        if (j == m) return "text/html";
    }
    return 0;
}
/* the type of the bytes s, served as type, into out */
static void dt_find(const char *type, const char *s, size_t n, int file, char *out, size_t cap) {
    size_t a = 0, e, k = 0;
    while (type[a] == ' ' || type[a] == '\t') a++;
    e = a;
    while (type[e] && type[e] != ';' && type[e] != ',') e++;
    while (e > a && (type[e - 1] == ' ' || type[e - 1] == '\t')) e--;
    for (size_t i = a; i < e && k + 1 < cap; i++) out[k++] = type[i] >= 'A' && type[i] <= 'Z' ? (char)(type[i] + 32) : type[i];
    out[k] = 0;
    /* a file whose name says nothing has the loader's type for one */
    int unknown = !strchr(out, '/') || strcmp(out, "unknown/unknown") == 0 || strcmp(out, "application/unknown") == 0 || strcmp(out, "*/*") == 0 ||
                  (file && strcmp(out, "application/octet-stream") == 0);
    const unsigned char *b = (const unsigned char *)s;
    if (!unknown && (strcmp(out, "text/plain") != 0 || !dt_binary(b, n))) return;
    const char *t = dt_magic(b, n);
    if (!t && unknown && !file) t = dt_markup(s, n);
    snprintf(out, cap, "%s", t ? t : dt_binary(b, n) ? "application/octet-stream" : "text/plain");
}

/* ---- the documents ---- */

static dom_node_h dt_elem(dom_document *d, dom_node_h in, const char *name) {
    dom_node_h x = dom_create_element(d, name, strlen(name));
    dom_append_child(d, in, x);
    return x;
}
static void dt_set(dom_document *d, dom_node_h x, const char *name, const char *v) { dom_set_attribute(d, x, name, strlen(name), v, strlen(v)); }
static void dt_begin(dom_document *d, dom_node_h *html, dom_node_h *head, dom_node_h *body) {
    *html = dt_elem(d, dom_root(d), "html");
    *head = dt_elem(d, *html, "head");
    *body = dt_elem(d, *html, "body");
}
/* a text's: t its text decoded */
static void dt_text(dom_document *d, const char *t, size_t n, int json) {
    dom_node_h html, head, body;
    dt_begin(d, &html, &head, &body);
    if (!n) return;
    dom_node_h meta = dt_elem(d, head, "meta");
    dt_set(d, meta, "name", "color-scheme");
    dt_set(d, meta, "content", "light dark");
    if (json) dt_set(d, dt_elem(d, head, "meta"), "charset", "utf-8");
    dom_node_h pre = dt_elem(d, body, "pre");
    if (!json) dt_set(d, pre, "style", "word-wrap: break-word; white-space: pre-wrap;");
    /* its line ends one, as the input stream of HTML has them, and no NUL */
    vector<char> v;
    size_t from = 0;
    reserve(v, n);
    for (size_t i = 0; i < n; i++) {
        if (t[i] != '\r' && t[i] != 0) continue;
        append_range(v, t + from, i - from);
        if (t[i] == 0) append_range(v, "\xef\xbf\xbd", 3);
        else push(v, '\n');
        if (t[i] == '\r' && i + 1 < n && t[i + 1] == '\n') i++;
        from = i + 1;
    }
    append_range(v, t + from, n - from);
    dom_append_child(d, pre, dom_create_text(d, data(v), len(v)));
    if (json) dt_set(d, dt_elem(d, body, "div"), "class", "json-formatter-container");
}
/* a file's name in a URL: its last path segment, unescaped */
static void dt_name(const char *url, vector<char> *out) {
    size_t e = strcspn(url, "?#"), b = e;
    while (b > 0 && url[b - 1] != '/') b--;
    for (size_t i = b; i < e; i++) {
        int v = 0, k = 1;
        for (; url[i] == '%' && k < 3 && i + (size_t)k < e; k++) {
            char c = url[i + (size_t)k];
            int h = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            if (h < 0) break;
            v = v * 16 + h;
        }
        if (k == 3 && v) { push(out, (char)v); i += 2; }
        else push(out, url[i]);
    }
}
/* an image's, w x h (0: not read), in a window of vw x vh */
static void dt_image(dom_document *d, const char *url, uint32_t w, uint32_t h, double vw, double vh) {
    dom_node_h html, head, body;
    char b[64];
    dt_begin(d, &html, &head, &body);
    dt_set(d, html, "style", "height: 100%;");
    dom_node_h meta = dt_elem(d, head, "meta");
    dt_set(d, meta, "name", "viewport");
    dt_set(d, meta, "content", "width=device-width, minimum-scale=0.1");
    if (w && h) {
        vector<char> t;
        dt_name(url, &t);
        int n = snprintf(b, sizeof b, "%s(%u\xc3\x97%u)", len(t) ? " " : "", w, h);
        append_range(t, b, (size_t)n);
        dom_append_child(d, dt_elem(d, head, "title"), dom_create_text(d, data(t), len(t)));
    }
    dt_set(d, body, "style", "margin: 0px; height: 100%; background-color: rgb(14, 14, 14);");
    dom_node_h img = dt_elem(d, body, "img");
    double k = w && h ? fmin(vw / w, vh / h) : 1;
    dt_set(d, img, "style", k < 1 ? "display: block;-webkit-user-select: none;margin: auto;cursor: zoom-in;background-color: hsl(0, 0%, 90%);transition: background-color 300ms;" :
                                    "display: block;-webkit-user-select: none;margin: auto;background-color: hsl(0, 0%, 90%);transition: background-color 300ms;");
    dt_set(d, img, "src", url);
    if (k < 1) {
        snprintf(b, sizeof b, "%d", (int)(w * k));
        dt_set(d, img, "width", b);
        snprintf(b, sizeof b, "%d", (int)(h * k));
        dt_set(d, img, "height", b);
    }
}
static void dt_media(dom_document *d, const char *url, const char *type) {
    dom_node_h html, head, body;
    dt_begin(d, &html, &head, &body);
    dom_node_h meta = dt_elem(d, head, "meta");
    dt_set(d, meta, "name", "viewport");
    dt_set(d, meta, "content", "width=device-width");
    dom_node_h video = dt_elem(d, body, "video");
    dt_set(d, video, "controls", "");
    dt_set(d, video, "autoplay", "");
    dt_set(d, video, "name", "media");
    dt_set(d, video, "crossorigin", "anonymous");
    dom_node_h source = dt_elem(d, video, "source");
    dt_set(d, source, "src", url);
    dt_set(d, source, "type", type);
}

int amb_document_shown(const char *src, size_t n, const char *type, const char *url) {
    char found[200];
    dt_find(type, src, n, strncmp(url, "file:", 5) == 0, found, sizeof found);
    return dt_of(found) != AMB_DOC_NONE;
}

/* ---- a page's refresh ---- */

static int dt_ci(const dom_document *d, amb_span v, const char *w) {
    size_t n = strlen(w);
    if (v.len != n) return 0;
    for (size_t i = 0; i < n; i++) {
        char c = text_ptr(d, v)[i];
        if ((c >= 'A' && c <= 'Z' ? c + 32 : c) != w[i]) return 0;
    }
    return 1;
}
static amb_span dt_attr(const dom_document *d, uint32_t x, const char *name) {
    amb_span none = { 0, 0 };
    for (uint32_t a = d->node[x].first_attr; a; a = d->attr[a].next) if (names_is(d, d->attr[a].name, name, strlen(name))) return d->attr[a].value;
    return none;
}
static int dt_space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\f' || c == '\r'; }
/* a refresh's value (the shared declarative refresh steps): its seconds, then the address after it */
static int dt_refresh(const dom_document *d, amb_span v, double *after, amb_span *to) {
    const char *s = text_ptr(d, v);
    size_t n = v.len, i = 0, b;
    double t = 0;
    amb_span own_url = { 0, 0 };
    *to = own_url;
    while (i < n && dt_space(s[i])) i++;
    b = i;
    while (i < n && s[i] >= '0' && s[i] <= '9') { t = t < 1e9 ? t * 10 + (s[i] - '0') : t; i++; }
    if (i == b && !(i < n && s[i] == '.')) return 0;
    while (i < n && ((s[i] >= '0' && s[i] <= '9') || s[i] == '.')) i++;
    *after = t;
    if (i >= n) return 1;
    if (s[i] != ';' && s[i] != ',' && !dt_space(s[i])) return 0;
    while (i < n && dt_space(s[i])) i++;
    if (i < n && (s[i] == ';' || s[i] == ',')) i++;
    while (i < n && dt_space(s[i])) i++;
    b = i;
    size_t e = n;
    if (i + 2 < n && (s[i] | 32) == 'u' && (s[i + 1] | 32) == 'r' && (s[i + 2] | 32) == 'l') {
        size_t k = i + 3;
        while (k < n && dt_space(s[k])) k++;
        if (k < n && s[k] == '=') {
            k++;
            while (k < n && dt_space(s[k])) k++;
            b = k;
        }
    }
    if (b < n && (s[b] == '"' || s[b] == '\'')) {
        char q = s[b++];
        for (e = b; e < n && s[e] != q;) e++;
    }
    to->off = v.off + (uint32_t)b;
    to->len = (uint32_t)(e - b);
    return 1;
}
int amb_document_refresh(const dom_document *d, double *after, amb_span *to) {
    uint32_t meta = names_find(d, "meta", 4), x = d->node_len > 1 ? 1 : 0;
    if (!meta) return 0;
    while (x) {
        if (d->node[x].kind == DOM_NODE_KIND_ELEMENT && d->node[x].name == meta && d->node[x].ns == DOM_NAMESPACE_HTML &&
            dt_ci(d, dt_attr(d, x, "http-equiv"), "refresh") && dt_refresh(d, dt_attr(d, x, "content"), after, to)) return 1;
        if (d->node[x].first_child) { x = d->node[x].first_child; continue; }
        while (x && !d->node[x].next_sibling) x = d->node[x].parent;
        if (x) x = d->node[x].next_sibling;
    }
    return 0;
}

int amb_document_make(html_parser *p, dom_document *d, const char *src, size_t n, const char *type, const char *url, double vw, double vh,
                      char *found, size_t cap) {
    int file = strncmp(url, "file:", 5) == 0;
    dt_find(type, src, n, file, found, cap);
    int kind = dt_of(found);
    if (kind == AMB_DOC_HTML) html_parse_bytes(p, d, src, n, type, strlen(type), file);
    else if (kind == AMB_DOC_TEXT || kind == AMB_DOC_JSON) {
        /* the type found, with the charset its server named */
        vector<char> t, text;
        const char *q = strchr(type, ';');
        append_range(t, found, strlen(found));
        if (q) append_range(t, q, strlen(q));
        html_text_bytes(p, src, n, data(t), len(t), file, &text);
        dt_text(d, len(text) ? data(text) : "", len(text), kind == AMB_DOC_JSON);
    } else if (kind == AMB_DOC_IMAGE) {
        uint32_t w = 0, h = 0;
        if (!amb_image_size((const uint8_t *)src, n, &w, &h)) w = h = 0;
        dt_image(d, url, w, h, vw, vh);
    } else if (kind == AMB_DOC_MEDIA) dt_media(d, url, found);
    return kind;
}
