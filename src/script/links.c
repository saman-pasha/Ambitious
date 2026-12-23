/* src/script/links.c -- the URLs of a page's document as its scripts have them.

   The document's base URL (HTML 2.4.3), against which all it names is resolved: found by
   src/net/base.c, kept here until the document or its URL changes, and told the loader's record of
   the page for what reads it there (the cascade, the layout, the page's frames). The scripts of the
   parse have the base elements that stand before them alone, as the parser has come no further; one
   that changes the base has the parts after it asked for again by the URLs they name then. And the
   base URL of each classic script, which its import()s are resolved against: an external one's own
   URL, an inline one's document's base as it began.

   The members of nodes that are URLs (script_link_get, script_link_set): the document's (URL,
   documentURI, baseURI), and the elements' attributes read resolved, as HTML reflects them (href, src,
   action, formAction, cite, poster, data, currentSrc). script.c's table of names has each of them. */
#include <stdio.h>
#include <string.h>
#include <vector.pl>
#include <amb.pl>
#include "../net/url.h"
amb_interface(dom);
amb_interface(net);
amb_interface(script);
#include "../net/base.h"
#include "../js/js.h"
#include "host.h"
#include "script.h"

int sh_utf8(js_vm *vm, jv v, vector<char> *out);

/* ---- the document's base URL ---- */

/* the fallback base URL: the document's own, or that of the document that made this frame's (an
   about:srcdoc or about:blank one) as it was then */
static void lk_fallback(js_vm *vm, char *out, size_t cap) {
    struct js_host *h = vm->host;
    if (len(h->fallback)) snprintf(out, cap, "%.*s", (int)len(h->fallback), data(h->fallback));
    else sh_page_url(vm, out, cap);
}
/* Chromium's console line for a base element's URL that no base may be, once a value */
static void lk_refused(js_vm *vm, uint32_t x) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    uint32_t at = sh_attr_z(d, x, "href");
    if (!at) return;
    amb_span v = d->attr[at].value;
    if (h->base_told == v.off + 1) return;
    h->base_told = v.off + 1;
    const char *p = text_ptr(d, v);
    size_t i = 0;
    while (i < v.len && sh_ws(p[i])) i++;
    int data_url = v.len - i >= 5 && sh_ci_eq(p + i, "data:", 5);
    char msg[120];
    snprintf(msg, sizeof msg, "'%s' URLs may not be used as base URLs for a document.", data_url ? "data" : "javascript");
    script_console_error(vm, msg, strlen(msg));
}
void sh_base_url(js_vm *vm, char *out, size_t cap) {
    struct js_host *h = vm->host;
    /* a document with no base element (nor a name `base') has its fallback */
    if (!names_find(h->d, "base", 4)) { lk_fallback(vm, out, cap); return; }
    uint64_t rev = dom_revision(h->d) + 1;
    if (h->base_rev != rev) {
        char fallback[8400], base[8400];
        lk_fallback(vm, fallback, sizeof fallback);
        uint32_t x = net_base_element(h->d, data(h->base_late), len(h->base_late));
        int from = net_document_base(h->d, x, fallback, h->charset - 1, base, sizeof base);
        clear(h->base);
        append_range(h->base, base, strlen(base));
        h->base_rev = rev;
        if (from == BASE_REFUSED) lk_refused(vm, x);
    }
    snprintf(out, cap, "%.*s", (int)len(h->base), data(h->base));
}
void sh_base_url_v(js_vm *vm, vector<char> *out);
void sh_base_url_v(js_vm *vm, vector<char> *out) {
    char u[8400];
    sh_base_url(vm, u, sizeof u);
    clear(*out);
    append_range(*out, u, strlen(u));
}

/* the loader's record told the document's base: whether it had another. Without a base element that is the URL
   the document was read from, or its parent's base, whatever history has made of its URL since: what the sheets
   name was resolved as they were read */
static int lk_tell(js_vm *vm) {
    struct js_host *h = vm->host;
    char had[8400], now[8400];
    if (!h->page || h->page >= h->nt->resource_len) return 0;
    net_base_text(h->nt, h->page, had, sizeof had);
    if (names_find(h->d, "base", 4) && net_base_element(h->d, data(h->base_late), len(h->base_late))) sh_base_url(vm, now, sizeof now);
    else if (len(h->fallback)) snprintf(now, sizeof now, "%.*s", (int)len(h->fallback), data(h->fallback));
    else {
        amb_span u = h->nt->resource[h->page].final_url;
        snprintf(now, sizeof now, "%.*s", (int)u.len, text_ptr(h->nt, u));
    }
    if (strcmp(had, now) == 0) return 0;
    net_base_tell(h->nt, h->page, now);
    return 1;
}
void script_base_sync(js_vm *vm) {
    if (vm->host && vm->host->ready && vm->host->d->node_len > 1) lk_tell(vm);
}
/* the parse's base elements, each with how many of its scripts stand before it, as it begins */
void script_base_begin(js_vm *vm, uint32_t x, uint32_t before) {
    struct js_host *h = vm->host;
    if (!before) return;
    push(h->base_late, x);
    push(h->base_before, before);
    h->base_rev = 0;
}
/* the parse come to its script i (or to its end): the base elements before it are the document's */
void script_base_reach(js_vm *vm, uint32_t i) {
    struct js_host *h = vm->host;
    size_t k = 0;
    if (!len(h->base_late)) return;
    for (size_t q = 0; q < len(h->base_late); q++) {
        if (h->base_before[q] <= i) continue;
        h->base_late[k] = h->base_late[q];
        h->base_before[k++] = h->base_before[q];
    }
    if (k == len(h->base_late)) return;
    resize(h->base_late, k);
    resize(h->base_before, k);
    h->base_rev = 0;
    char u[8400];
    sh_base_url(vm, u, sizeof u);
}
/* the parse's script x has run: when it gave the document another base, the parts after it are asked
   for by the URLs they name now */
void script_base_moved(js_vm *vm, uint32_t x) {
    struct js_host *h = vm->host;
    if (len(h->base_late) || !names_find(h->d, "base", 4) || !lk_tell(vm)) return;
    if (h->d->node[x].live && sh_connected(h->d, x)) net_fetch_moved(h->nt, h->d, resource_handle(h->nt, h->page), h->denied, x);
}

/* ---- the classic scripts' base URLs, for their import()s ---- */

void script_base_keep(js_vm *vm, uint32_t script, const char *url, size_t n) {
    struct js_host *h = vm->host;
    char base[8400];
    if (!n) {
        /* an inline script's is its document's: kept when that is not simply the document's URL */
        if (!names_find(h->d, "base", 4)) return;
        sh_base_url(vm, base, sizeof base);
        url = base;
        n = strlen(base);
    }
    sh_sbase e;
    e.script = script;
    e.off = (uint32_t)len(h->sbtext);
    e.len = (uint32_t)n;
    append_range(h->sbtext, url, n);
    push(h->sbase, e);
}
uint32_t script_import_base(js_vm *vm, uint32_t script) {
    struct js_host *h = vm->host;
    if (!h) return 0;
    /* (sorted by the scripts' numbers, as they were run) */
    size_t lo = 0, hi = len(h->sbase);
    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        if (h->sbase[mid].script < script) lo = mid + 1;
        else hi = mid;
    }
    if (lo >= len(h->sbase) || h->sbase[lo].script != script) return 0;
    sh_sbase e = h->sbase[lo];
    vector<char> t;
    append_range(t, data(h->sbtext) + e.off, e.len);
    return js_str_utf8(vm, data(t), len(t));
}

/* ---- the elements' attributes that are URLs ---- */

/* a reference (n bytes) resolved, in the document's encoding, against a base, with its fragment and
   its credentials; the text itself, its white space aside, when it is no URL */
static void lk_resolve(js_vm *vm, const char *base, const char *s, size_t n, vector<char> *out) {
    while (n && sh_ws(s[0])) { s++; n--; }
    while (n && sh_ws(s[n - 1])) n--;
    url_parts p;
    size_t bn = strlen(base);
    clear(*out);
    resize(*out, (vm->host->charset > 1 ? 7 : 3) * n + bn + 64);
    int ok = bn ? url_parse_enc(n ? s : "", n, base, bn, vm->host->charset - 1, data(*out), len(*out), &p)
                : url_parse_enc(n ? s : "", n, 0, 0, vm->host->charset - 1, data(*out), len(*out), &p);
    if (ok) { resize(*out, p.len); return; }
    clear(*out);
    if (n) append_range(*out, s, n);
}
/* an attribute of x as an absolute URL: the empty string without the attribute */
static jv lk_attr(js_vm *vm, uint32_t x, const char *name) {
    const dom_document *d = vm->host->d;
    uint32_t at = sh_attr_z(d, x, name);
    if (!at) return jv_str(A_EMPTY);
    char base[8400];
    sh_base_url(vm, base, sizeof base);
    vector<char> v, out;
    append_range(v, text_ptr(d, d->attr[at].value), d->attr[at].value.len);
    lk_resolve(vm, base, data(v), len(v), &out);
    return sh_str(vm, data(out), len(out));
}
static int lk_one_of(const dom_document *d, uint32_t x, const char *const *names, size_t n) {
    for (size_t i = 0; i < n; i++) if (sh_named(d, x, names[i])) return 1;
    return 0;
}
/* an img's current source: the candidate its srcset or its picture chose, else its src */
static jv lk_current_src(js_vm *vm, uint32_t x) {
    const net_loader *l = vm->host->nt;
    const dom_document *d = vm->host->d;
    vector<char> u;
    for (uint32_t r = 1; r < l->resource_len && !len(u); r++)
        if (l->resource[r].live && l->resource[r].kind == NET_KIND_IMAGE && l->resource[r].elem.index == x && (l->resource[r].srcset || l->resource[r].picture))
            append_range(u, text_ptr(l, l->resource[r].url), l->resource[r].url.len);
    if (len(u)) return sh_str(vm, data(u), len(u));
    uint32_t at = sh_attr_z(d, x, "src");
    return at && d->attr[at].value.len ? lk_attr(vm, x, "src") : jv_str(A_EMPTY);
}

static const char *const lk_href[] = { "a", "area", "link" };
static const char *const lk_src[] = { "img", "script", "iframe", "frame", "embed", "input", "video", "audio", "source", "track" };
static const char *const lk_cite[] = { "blockquote", "q", "ins", "del" };
/* the attribute a member of x reflects, 0 for none */
static const char *lk_reflects(const dom_document *d, uint32_t x, uint32_t ln) {
    if (ln == LN_HREF) return lk_one_of(d, x, lk_href, 3) || sh_named(d, x, "base") ? "href" : 0;
    if (ln == LN_SRC) return lk_one_of(d, x, lk_src, 10) ? "src" : 0;
    if (ln == LN_ACTION) return sh_named(d, x, "form") ? "action" : 0;
    if (ln == LN_FORMACTION) return sh_named(d, x, "button") || sh_named(d, x, "input") ? "formaction" : 0;
    if (ln == LN_CITE) return lk_one_of(d, x, lk_cite, 4) ? "cite" : 0;
    if (ln == LN_POSTER) return sh_named(d, x, "video") ? "poster" : 0;
    if (ln == LN_DATA) return sh_named(d, x, "object") ? "data" : 0;
    return 0;
}

jv script_link_get(js_vm *vm, uint32_t x, uint32_t ln, int *handled) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    char u[8400];
    *handled = 1;
    if (ln == LN_BASEURI) { sh_base_url(vm, u, sizeof u); return sh_cstr(vm, u); }
    if (d->node[x].kind == DOM_NODE_KIND_DOCUMENT) {
        if (ln == LN_URL || ln == LN_DOCUMENTURI) { sh_page_url(vm, u, sizeof u); return sh_cstr(vm, u); }
        *handled = 0;
        return JV_UNDEF;
    }
    if (ln == LN_CURRENTSRC && (sh_named(d, x, "img") || sh_named(d, x, "video") || sh_named(d, x, "audio"))) return lk_current_src(vm, x);
    const char *name = lk_reflects(d, x, ln);
    if (!name) { *handled = 0; return JV_UNDEF; }
    uint32_t at = sh_attr_z(d, x, name);
    /* a form's action, a button's: the document's URL without one, or with an empty one */
    if ((ln == LN_ACTION || ln == LN_FORMACTION) && (!at || !d->attr[at].value.len)) { sh_page_url(vm, u, sizeof u); return sh_cstr(vm, u); }
    if (sh_named(d, x, "base")) {
        /* a base element's own: against the fallback base, that URL itself without one */
        vector<char> v, out;
        if (at) append_range(v, text_ptr(d, d->attr[at].value), d->attr[at].value.len);
        lk_fallback(vm, u, sizeof u);
        lk_resolve(vm, u, data(v), len(v), &out);
        return sh_str(vm, data(out), len(out));
    }
    return lk_attr(vm, x, name);
}

int script_link_set(js_vm *vm, uint32_t x, uint32_t ln, jv v, int *handled) {
    dom_document *d = vm->host->d;
    *handled = 1;
    /* those that have no setter */
    if (ln == LN_BASEURI || ln == LN_URL || ln == LN_DOCUMENTURI || ln == LN_CURRENTSRC) return 1;
    const char *name = d->node[x].kind == DOM_NODE_KIND_ELEMENT ? lk_reflects(d, x, ln) : 0;
    if (!name) { *handled = 0; return 1; }
    vector<char> t;
    if (!sh_utf8(vm, v, &t)) return 0;
    dom_set_attribute(d, node_handle(d, x), name, strlen(name), data(t), len(t));
    return 1;
}
