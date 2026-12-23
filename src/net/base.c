/* src/net/base.c -- a document's base URL (HTML 2.4.3): the href of its first base element with
   one, in tree order, resolved against the document's fallback base URL; the fallback itself when
   there is none. src/net/base.h says who asks for it. */
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <vector.pl>
#include <amb.pl>
#include "url.h"
amb_interface(dom);
amb_interface(net);
#include "base.h"

static uint32_t base_attr(const dom_document *d, uint32_t x, uint32_t name) {
    for (uint32_t a = d->node[x].first_attr; a; a = d->attr[a].next) if (d->attr[a].name == name) return a;
    return 0;
}
/* the first base element of the own tree of the document root with an attribute of that name. A document with
   no name `base' costs no walk; one that has a base has it in its head, near the walk's start */
static uint32_t base_first(const dom_document *d, uint32_t root, const char *attr, size_t an, const uint32_t *late, size_t nlate) {
    uint32_t base = names_find(d, "base", 4), name = names_find(d, attr, an), templ = names_find(d, "template", 8);
    if (!base || !name || d->node_len < 2) return 0;
    uint32_t x = d->node[root].first_child;
    while (x) {
        int html = d->node[x].kind == DOM_NODE_KIND_ELEMENT && d->node[x].ns == DOM_NAMESPACE_HTML;
        if (html && d->node[x].name == base && base_attr(d, x, name)) {
            int come = 1;
            for (size_t i = 0; i < nlate; i++) if (late[i] == x) come = 0;
            if (come) return x;
        }
        if (d->node[x].first_child && !(html && templ && d->node[x].name == templ)) { x = d->node[x].first_child; continue; }
        while (x && x != root && !d->node[x].next_sibling) x = d->node[x].parent;
        x = x && x != root ? d->node[x].next_sibling : 0;
    }
    return 0;
}
uint32_t net_base_element(const dom_document *d, const uint32_t *late, size_t nlate) { return base_first(d, 1, "href", 4, late, nlate); }
uint32_t net_base_target(const dom_document *d, const uint32_t *late, size_t nlate) { return base_first(d, 1, "target", 6, late, nlate); }
uint32_t net_base_of(const dom_document *d, uint32_t root) { return base_first(d, root, "href", 4, 0, 0); }

int net_document_base(const dom_document *d, uint32_t x, const char *fallback, int enc, char *out, size_t cap) {
    int from = BASE_FALLBACK;
    uint32_t at = x ? base_attr(d, x, names_find(d, "href", 4)) : 0;
    if (at) {
        amb_span v = d->attr[at].value;
        vector<char> t;
        url_parts p;
        size_t bn = strlen(fallback);
        resize(t, 7 * (size_t)v.len + bn + 64);
        if (!url_parse_enc(v.len ? text_ptr(d, v) : "", v.len, fallback, bn, enc, data(t), len(t), &p)) {
            snprintf(out, cap, "about:blank");
            return BASE_ELEMENT;
        }
        from = strncmp(data(t), "data:", 5) == 0 || strncmp(data(t), "javascript:", 11) == 0 ? BASE_REFUSED : BASE_ELEMENT;
        if (from == BASE_ELEMENT && p.len < cap) {
            memcpy(out, data(t), p.len);
            out[p.len] = 0;
            return BASE_ELEMENT;
        }
        if (from == BASE_ELEMENT) from = BASE_FALLBACK;
    }
    if (strlen(fallback) < cap) snprintf(out, cap, "%s", fallback);
    else out[0] = 0;
    return from;
}

/* ---- what a document is served as ---- */

static int base_token(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || (c && strchr("!#$%&'*+-.^_`|~", c));
}
int net_document_type(const net_loader *l, uint32_t r, char *out, size_t cap) {
    amb_span ty = l->resource[r].type, cs = l->resource[r].charset, head = l->resource[r].head;
    if (cs.len) snprintf(out, cap, "%.*s;charset=%.*s", (int)ty.len, text_ptr(l, ty), (int)cs.len, text_ptr(l, cs));
    else snprintf(out, cap, "%.*s", (int)ty.len, text_ptr(l, ty));
    char v[64];
    if (!head.len || !net_header(text_ptr(l, head), head.len, "content-disposition", v, sizeof v)) return 1;
    /* a first word that is no token is a parameter: it says nothing of saving, as Chromium has it */
    size_t n = 0;
    while (base_token(v[n])) n++;
    size_t e = n;
    while (v[e] == ' ' || v[e] == '\t') e++;
    return !n || (v[e] && v[e] != ';') || (n == 6 && strncasecmp(v, "inline", 6) == 0);
}

void net_base_text(const net_loader *l, uint32_t page, char *out, size_t cap) {
    out[0] = 0;
    if (!page || page >= l->resource_len || !l->resource[page].live) return;
    amb_span b = l->resource[page].based ? l->resource[page].base : l->resource[page].final_url;
    if (b.len >= cap) return;
    if (b.len) memcpy(out, text_ptr(l, b), b.len);
    out[b.len] = 0;
}

void net_base_tell(net_loader *l, uint32_t page, const char *base) {
    char had[8400];
    if (!page || page >= l->resource_len) return;
    net_base_text(l, page, had, sizeof had);
    size_t n = strlen(base);
    if (strcmp(had, base) == 0) return;
    amb_span f = l->resource[page].final_url;
    int same = f.len == n && (!n || memcmp(text_ptr(l, f), base, n) == 0);
    l->resource[page].based = (uint8_t)!same;
    amb_span b = { 0, 0 };
    if (!same) b = text_add(l, base, n);
    l->resource[page].base = b;
    l->revision++;
}
/* 1 when the record r holds a document to show: an answer, an error's too when it comes with one, as Chromium shows it (a
   site's own page for what it has not; an app whose server knows no page at that address, and which draws it) */
int net_document_comes(const net_loader *l, uint32_t r) {
    net_outcome o = l->resource[r].outcome;
    return o == NET_OUTCOME_OK || (o == NET_OUTCOME_HTTP_ERROR && l->resource[r].body.len);
}
