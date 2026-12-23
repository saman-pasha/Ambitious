/* src/script/cssom.c -- the CSS Object Model a page's scripts reach (W3C CSSOM 1, CSS Cascade
   5's adopted sheets), each part measured in Chromium first: document.styleSheets and a
   shadow root's, each sheet a CSSStyleSheet; its rules, CSSRuleList by CSSRuleList, as
   Chromium's classes; the changes insertRule, deleteRule, addRule, removeRule and the rules'
   own make, refused with Chromium's exceptions; constructed sheets, replace() and
   replaceSync(), adoptedStyleSheets; and CSSStyleDeclaration: a rule's style, an element's
   and a computed one. The classes and their members are src/script/idl/cssom.pl's, answered
   here. The model is src/css/cssom.h's, in the page's host (h->om); the wrappers are host
   objects, one a record, made at their first use and kept for the page's life.

   SHEETS. A style element (HTML's or SVG's, of CSS's type) and a link of rel stylesheet with
   an href, in a connected tree, have a sheet; it is made when a script first asks for it
   (its rules read from its text when they are first asked for) and kept while its owner's
   children and its place in the tree do not change: the DOM's log, read when a script next
   asks, lets go of a sheet whose owner's children changed (a new text, a text node added,
   even the same text written anew), or that came out of the tree or went into it again,
   as Chromium makes a new sheet then. Its media list is its media attribute's until a script
   changes the list; disabled, a script's to set. A file: page's own style elements are
   readable, its links' and imports' sheets not (Chromium's origin check: a SecurityError).

   THE CASCADE. A change moves the model's revision and makes the view stale (src/script/
   view.c); before the next cascade (a script's read of the rendering, and the page's own
   at rest: script_settle) the host tells the CSS module (css_om_reg_*) each sheet a script
   changed: disabled, of other media, or its rules' text as CSSOM serializes them; and each
   tree's adopted sheets in their order. src/css/css.c reads them in their places, so a page
   that touches no CSSOM is cascaded as before.

   ADOPTED SHEETS. adoptedStyleSheets is an observable array (WebIDL 3.10.3): a proxy over an
   array of the engine's whose set, deleteProperty and defineProperty traps check each sheet
   (a CSSStyleSheet, constructed, of this document) and tell the host the tree's list anew. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <vector.pl>
#include <amb.pl>
amb_interface(dom);
amb_interface(net);
amb_interface(script);
#include "../js/js.h"
#include "../net/url.h"
#include "host.h"
#include "script.h"
#include "../dom/dom.h"
#include "idl.h"
#include "idl/cssom.h"

int sh_utf8(js_vm *vm, jv v, vector<char> *out);
void sh_page_url_v(js_vm *vm, vector<char> *out);
int script_view_style(struct js_host *h, uint32_t x, const char *name, size_t n, vector<char> *out);
int script_view_prop_name(uint32_t i, vector<char> *out);
uint32_t script_view_props(void);

/* a media list's owner: a sheet's, an @media rule's, an @import rule's */
enum { CM_SHEET, CM_MEDIA_RULE, CM_IMPORT_RULE };

static uint32_t co_atom(js_vm *vm, const char *s) { return js_atom_ascii(vm, s); }
static jv co_str(js_vm *vm, const vector<char> *v) { return sh_str(vm, data(*v), len(*v)); }
static void co_cat(vector<char> *out, const char *s) { append_range(*out, s, strlen(s)); }
static jv co_span(js_vm *vm, uint32_t off, uint32_t n) {
    vector<char> v;
    css_om_span(&vm->host->om, off, n, &v);
    return co_str(vm, &v);
}

/* ---- the view and the cascade told ---- */

/* a change of the model: its revision moved, the view stale */
static void co_changed(struct js_host *h) {
    h->om.rev++;
    h->view_ok = 0;
}

/* ---- the DOM read ---- */

static int co_is_elem(const dom_document *d, uint32_t x) { return x && x < d->node_len && d->node[x].live && d->node[x].kind == DOM_NODE_KIND_ELEMENT; }
static int co_named(const dom_document *d, uint32_t x, const char *name, dom_namespace ns) {
    return co_is_elem(d, x) && d->node[x].ns == ns && names_is(d, d->node[x].name, name, strlen(name));
}
/* x is connected: in the document, its shadow roots' hosts on the way */
static int co_connected(const dom_document *d, uint32_t x) {
    for (size_t steps = 0; x && x != 1 && steps <= d->node_len; steps++) {
        uint32_t p = d->node[x].parent;
        if (!p) p = dom_shadow_root_host(d, x);
        x = p;
    }
    return x == 1;
}
/* an attribute's value of x, into out: 1 when x has it */
static int co_attr(const dom_document *d, uint32_t x, const char *name, vector<char> *out) {
    clear(*out);
    uint32_t a = sh_attr_z(d, x, name);
    if (!a) return 0;
    append_range(*out, text_ptr(d, d->attr[a].value), d->attr[a].value.len);
    return 1;
}
/* an attribute's value of x by its FNV-1a hash, its absence a value of its own: an attribute
   known again without its text kept */
static uint32_t co_attr_sig(const dom_document *d, uint32_t x, const char *name) {
    uint32_t a = sh_attr_z(d, x, name);
    if (!a) return 1;
    const char *s = text_ptr(d, d->attr[a].value);
    uint32_t hv = 2166136261u;
    for (size_t i = 0; i < d->attr[a].value.len; i++) {
        hv ^= (unsigned char)s[i];
        hv *= 16777619u;
    }
    return hv | 2;
}
/* whether a link's rel has the token stylesheet */
static int co_rel_stylesheet(const vector<char> *rel) {
    size_t i = 0, n = len(*rel);
    while (i < n) {
        while (i < n && sh_ws((*rel)[i])) i++;
        size_t b = i;
        while (i < n && !sh_ws((*rel)[i])) i++;
        if (i - b == 10 && sh_ci_eq(data(*rel) + b, "stylesheet", 10)) return 1;
    }
    return 0;
}
/* x's sheet's origin when x has a sheet now (CSS_OM_O_STYLE, CSS_OM_O_LINK), else 0 */
static uint32_t co_has_sheet(const dom_document *d, uint32_t x) {
    if (!co_is_elem(d, x) || !co_connected(d, x)) return 0;
    vector<char> v;
    if (co_named(d, x, "style", DOM_NAMESPACE_HTML) || co_named(d, x, "style", DOM_NAMESPACE_SVG)) {
        /* its type empty or text/css, ASCII case-insensitively, as it is written (HTML 4.2.6) */
        if (co_attr(d, x, "type", &v) && len(v) && !(len(v) == 8 && sh_ci_eq(data(v), "text/css", 8))) return 0;
        return CSS_OM_O_STYLE;
    }
    if (co_named(d, x, "link", DOM_NAMESPACE_HTML)) {
        if (!co_attr(d, x, "rel", &v) || !co_rel_stylesheet(&v)) return 0;
        if (!co_attr(d, x, "href", &v) || !len(v)) return 0;
        if (sh_attr_z(d, x, "disabled")) return 0;
        return CSS_OM_O_LINK;
    }
    return 0;
}
/* a style element's text: its text children's data */
static void co_style_text(const dom_document *d, uint32_t x, vector<char> *out) {
    clear(*out);
    for (uint32_t c = d->node[x].first_child; c; c = d->node[c].next_sibling)
        if (d->node[c].kind == DOM_NODE_KIND_TEXT) append_range(*out, text_ptr(d, d->node[c].data), d->node[c].data.len);
}
/* the root of x's tree (1 the document's, a shadow root) */
static uint32_t co_tree(const dom_document *d, uint32_t x) { return dom_tree_root(d, x); }
<<<<<<< HEAD
/* the document's URL; and its base, which a link's and an @import's URLs are resolved against */
static void co_doc_url(js_vm *vm, vector<char> *out) { sh_page_url_v(vm, out); }
void sh_base_url_v(js_vm *vm, vector<char> *out);
=======
>>>>>>> main
/* the loader's resource a link element fetched (its stylesheet), 0 for none */
static uint32_t co_link_resource(const net_loader *nt, uint32_t x) {
    for (uint32_t r = 1; nt && r < nt->resource_len; r++)
        if (nt->resource[r].live && nt->resource[r].elem.index == x && nt->resource[r].kind == NET_KIND_STYLESHEET) return r;
    return 0;
}
/* the loader's resource of a URL, 0 for none */
static uint32_t co_url_resource(const net_loader *nt, const char *url) {
    size_t n = strlen(url);
    for (uint32_t r = 1; nt && r < nt->resource_len; r++) {
        if (!nt->resource[r].live) continue;
        amb_span u = nt->resource[r].url, f = nt->resource[r].final_url;
        if ((u.len == n && memcmp(text_ptr(nt, u), url, n) == 0) || (f.len == n && memcmp(text_ptr(nt, f), url, n) == 0)) return r;
    }
    return 0;
}
/* whether a sheet fetched from url, the loader's resource res when it has one, is readable by a
   page of doc_url (CSSOM's origin-clean flag): the answer its server let the page read, or of the
   page's own origin; one of a file: page's files is not (Chromium gives a file an opaque origin) */
static int co_clean(const net_loader *nt, uint32_t res, const char *doc_url, const char *url) {
    if (res && nt->resource[res].tainting != NET_TAINTING_BASIC)
        return nt->resource[res].tainting == NET_TAINTING_CORS && nt->resource[res].outcome != NET_OUTCOME_CORS_REFUSED;
    if (!strncmp(doc_url, "file:", 5)) return 0;
    char a[600], b[600];
    if (!net_url_origin(doc_url, a, sizeof a) || !net_url_origin(url, b, sizeof b)) return 0;
    return !strcmp(a, b);
}

/* ---- the sheets of the DOM's elements ---- */

/* the DOM's changes since the sheets were last checked against it (its mutation log): a sheet whose
   owner's children changed, or that came out of its tree or went into one, or no longer has one,
   let go of (its owner none, its object kept) */
static void co_check(struct js_host *h) {
    css_om *m = &h->om;
    const dom_document *d = h->d;
    if (m->dom_rev == dom_revision(d) && m->log_pos == d->mutation_len) return;
    size_t from = m->log_pos, n = d->mutation_len;
    m->log_pos = (uint32_t)n;
    m->dom_rev = dom_revision(d);
    int owners = 0;
    for (size_t s = 1; s < len(m->sheets); s++) if (m->sheets[s].live && m->sheets[s].owner) owners = 1;
    if (!owners) return;
    for (size_t i = from; i < n; i++) {
        dom_mutation e = d->mutation[i];
        uint32_t t = e.target, o = e.other;
        int child = e.op == DOM_OP_APPEND_CHILD || e.op == DOM_OP_INSERT_BEFORE || e.op == DOM_OP_REMOVE_CHILD;
        for (size_t s = 1; s < len(m->sheets); s++) {
            css_om_sheet sh = m->sheets[s];
            if (!sh.live || !sh.owner) continue;
            uint32_t x = sh.owner;
            int gone = 0;
            if (child && t == x && sh.origin == CSS_OM_O_STYLE) gone = 1;
            if (e.op == DOM_OP_SET_DATA && t && t < d->node_len && d->node[t].parent == x && sh.origin == CSS_OM_O_STYLE) gone = 1;
            if (child && o) {
                /* the owner itself or a subtree it is in moved */
                for (uint32_t y = x, steps = 0; y && steps <= d->node_len && !gone; steps++) {
                    if (y == o) gone = 1;
                    uint32_t p = y < d->node_len ? d->node[y].parent : 0;
                    if (!p && y < d->node_len) p = dom_shadow_root_host(d, y);
                    y = p;
                }
            }
            if (gone) { m->sheets[s].owner = 0; m->rev++; }
        }
    }
    /* and each owner as it is now: live, connected, still of a sheet; a media list a script set
       given up for the media attribute once that changed (Chromium sets the list from it) */
    for (size_t s = 1; s < len(m->sheets); s++) {
        css_om_sheet sh = m->sheets[s];
        if (!sh.live || !sh.owner) continue;
        uint32_t x = sh.owner;
        if (x >= d->node_len || !d->node[x].live || d->node[x].gen != sh.ogen || co_has_sheet(d, x) != sh.origin) { m->sheets[s].owner = 0; m->rev++; continue; }
        if (sh.media_set && co_attr_sig(d, x, "media") != sh.spare) { m->sheets[s].media_set = 0; m->rev++; }
    }
    h->view_ok = 0;
}
/* x's sheet: its record, made when x has a sheet and none is made yet; 0 when x has none */
static uint32_t co_owned(js_vm *vm, uint32_t x) {
    struct js_host *h = vm->host;
    co_check(h);
    css_om *m = &h->om;
    const dom_document *d = h->d;
    for (size_t s = 1; s < len(m->sheets); s++)
        if (m->sheets[s].live && m->sheets[s].owner == x && x < d->node_len && m->sheets[s].ogen == d->node[x].gen) return (uint32_t)s;
    uint32_t origin = co_has_sheet(d, x);
    if (!origin) return 0;
    if (!m->log_pos && !m->dom_rev) {
        m->log_pos = (uint32_t)d->mutation_len;
        m->dom_rev = dom_revision(d);
    }
    m->on = 1;
    uint32_t s = css_om_sheet_new(m, origin);
    m->sheets[s].owner = x;
    m->sheets[s].ogen = d->node[x].gen;
    m->sheets[s].tree = co_tree(d, x);
    vector<char> v, url;
    if (co_attr(d, x, "title", &v)) {
        m->sheets[s].toff = css_om_put(m, data(v), len(v));
        m->sheets[s].tlen = (uint32_t)len(v);
        m->sheets[s].flags |= 1;
    }
    sh_page_url_v(vm, &url);
    push(url, 0);
    if (origin == CSS_OM_O_STYLE) {
        co_style_text(d, x, &v);
        m->sheets[s].soff = css_om_put(m, data(v), len(v));
        m->sheets[s].slen = (uint32_t)len(v);
    } else {
        /* a link: its URL resolved, its text the loader's */
        co_attr(d, x, "href", &v);
        push(v, 0);
        char abs[4096];
        vector<char> base;
        sh_base_url_v(vm, &base);
        push(base, 0);
        if (!net_url_resolve(data(base), data(v), abs, sizeof abs)) snprintf(abs, sizeof abs, "%s", data(v));
        m->sheets[s].hoff = css_om_put(m, abs, strlen(abs));
        m->sheets[s].hlen = (uint32_t)strlen(abs);
        uint32_t r = co_link_resource(h->nt, x);
        m->sheets[s].clean = co_clean(h->nt, r, data(url), abs);
        if (r && h->nt->resource[r].outcome == NET_OUTCOME_OK) {
            amb_span b = h->nt->resource[r].body;
            m->sheets[s].soff = css_om_put(m, bytes_ptr(h->nt, b), b.len);
            m->sheets[s].slen = b.len;
        }
    }
    return s;
}
/* a sheet's rules read from its text, the first time they are asked for */
static void co_parse(struct js_host *h, uint32_t s) {
    css_om *m = &h->om;
    if (m->sheets[s].parsed) return;
    vector<char> t;
    css_om_span(m, m->sheets[s].soff, m->sheets[s].slen, &t);
    css_om_read(m, s, data(t), len(t), 0);
}
/* the sheets of the tree whose root is root, in its order (the document's: root 1): their records */
static void co_tree_sheets(js_vm *vm, uint32_t root, vector<uint32_t> *out) {
    clear(*out);
    const dom_document *d = vm->host->d;
    for (uint32_t x = d->node[root].first_child; x;) {
        if (d->node[x].kind == DOM_NODE_KIND_ELEMENT) {
            uint32_t s = co_owned(vm, x);
            if (s) push(*out, s);
        }
        /* the tree's own nodes in order (a template's contents and other trees not) */
        if (d->node[x].first_child) { x = d->node[x].first_child; continue; }
        while (x && x != root && !d->node[x].next_sibling) x = d->node[x].parent;
        if (!x || x == root) break;
        x = d->node[x].next_sibling;
    }
}

/* ---- wrappers ---- */

static jv co_host_obj(js_vm *vm, uint32_t kind, uint32_t iface, uint32_t a, uint32_t b) {
    uint32_t o = idl_new(vm, iface, kind);
    vm->objs[o].a = a;
    vm->objs[o].b = b;
    return jv_obj(o);
}
static jv co_sheet_obj(js_vm *vm, uint32_t s) {
    if (!s) return JV_NULL;
    css_om *m = &vm->host->om;
    if (!m->sheets[s].obj) {
        jv o = co_host_obj(vm, HK_SHEET, IDL_CSSStyleSheet, s, 0);
        m->sheets[s].obj = jv_idx(o);
    }
    return jv_obj(m->sheets[s].obj);
}
/* the interface of a kind of rule's objects */
static uint32_t co_rule_class(uint32_t kind) {
    switch (kind) {
    case CSS_OM_STYLE: return IDL_CSSStyleRule;
    case CSS_OM_IMPORT: return IDL_CSSImportRule;
    case CSS_OM_MEDIA: return IDL_CSSMediaRule;
    case CSS_OM_FONT_FACE: return IDL_CSSFontFaceRule;
    case CSS_OM_PAGE: return IDL_CSSPageRule;
    case CSS_OM_KEYFRAMES: return IDL_CSSKeyframesRule;
    case CSS_OM_KEYFRAME: return IDL_CSSKeyframeRule;
    case CSS_OM_MARGIN: return IDL_CSSMarginRule;
    case CSS_OM_NAMESPACE: return IDL_CSSNamespaceRule;
    case CSS_OM_COUNTER_STYLE: return IDL_CSSCounterStyleRule;
    case CSS_OM_SUPPORTS: return IDL_CSSSupportsRule;
    case CSS_OM_FONT_FEATURE_VALUES: return IDL_CSSFontFeatureValuesRule;
    case CSS_OM_CONTAINER: return IDL_CSSContainerRule;
    case CSS_OM_LAYER_BLOCK: return IDL_CSSLayerBlockRule;
    case CSS_OM_LAYER_STATEMENT: return IDL_CSSLayerStatementRule;
    case CSS_OM_PROPERTY: return IDL_CSSPropertyRule;
    case CSS_OM_SCOPE: return IDL_CSSScopeRule;
    case CSS_OM_STARTING_STYLE: return IDL_CSSStartingStyleRule;
    case CSS_OM_FONT_PALETTE_VALUES: return IDL_CSSFontPaletteValuesRule;
    case CSS_OM_VIEW_TRANSITION: return IDL_CSSViewTransitionRule;
    case CSS_OM_POSITION_TRY: return IDL_CSSPositionTryRule;
    default: return IDL_CSSNestedDeclarations;
    }
}
/* a rule's CSSRule.type (CSSOM's constants: 0 for the classes that have none) */
static uint32_t co_rule_type(uint32_t kind) {
    switch (kind) {
    case CSS_OM_STYLE: return 1;
    case CSS_OM_IMPORT: return 3;
    case CSS_OM_MEDIA: return 4;
    case CSS_OM_FONT_FACE: return 5;
    case CSS_OM_PAGE: return 6;
    case CSS_OM_KEYFRAMES: return 7;
    case CSS_OM_KEYFRAME: return 8;
    case CSS_OM_MARGIN: return 9;
    case CSS_OM_NAMESPACE: return 10;
    case CSS_OM_COUNTER_STYLE: return 11;
    case CSS_OM_SUPPORTS: return 12;
    case CSS_OM_FONT_FEATURE_VALUES: return 14;
    default: return 0;
    }
}
static jv co_rule_obj(js_vm *vm, uint32_t r) {
    if (!r) return JV_NULL;
    css_om *m = &vm->host->om;
    if (!m->rules[r].obj) {
        jv o = co_host_obj(vm, HK_RULE, co_rule_class(m->rules[r].kind), r, 0);
        m->rules[r].obj = jv_idx(o);
    }
    return jv_obj(m->rules[r].obj);
}
/* a list of rules: a sheet's (of_rule 0) or a rule's */
static jv co_rules_obj(js_vm *vm, uint32_t owner, int of_rule) {
    css_om *m = &vm->host->om;
    uint32_t have = of_rule ? m->rules[owner].rules_obj : m->sheets[owner].rules_obj;
    if (have) return jv_obj(have);
    jv o = co_host_obj(vm, HK_RULES, IDL_CSSRuleList, owner, (uint32_t)of_rule);
    if (of_rule) m->rules[owner].rules_obj = jv_idx(o);
    else m->sheets[owner].rules_obj = jv_idx(o);
    return o;
}
static jv co_media_obj(js_vm *vm, uint32_t owner, uint32_t kind) {
    css_om *m = &vm->host->om;
    uint32_t have = kind == CM_SHEET ? m->sheets[owner].media_obj : m->rules[owner].media_obj;
    if (have) return jv_obj(have);
    jv o = co_host_obj(vm, HK_MEDIA, IDL_MediaList, owner, kind);
    if (kind == CM_SHEET) m->sheets[owner].media_obj = jv_idx(o);
    else m->rules[owner].media_obj = jv_idx(o);
    return o;
}
/* a rule's style: its block's CSSStyleDeclaration (a ROOT kept by the rule) */
static jv co_style_obj(js_vm *vm, uint32_t r) {
    css_om *m = &vm->host->om;
    if (!m->rules[r].block) return JV_NULL;
    if (!m->rules[r].style_obj) {
        jv o = co_host_obj(vm, HK_DECL, IDL_CSSStyleDeclaration, m->rules[r].block, 0);
        m->rules[r].style_obj = jv_idx(o);
    }
    return jv_obj(m->rules[r].style_obj);
}
/* a tree's entry in the model's trees (five numbers: root, generation, its StyleSheetList, its
   adoptedStyleSheets proxy, the array behind it): its place, made when it has none */
static size_t co_tree_entry(js_vm *vm, uint32_t root) {
    css_om *m = &vm->host->om;
    const dom_document *d = vm->host->d;
    uint32_t gen = d->node[root].gen;
    for (size_t i = 0; i + 4 < len(m->trees); i += 5)
        if (m->trees[i] == root && m->trees[i + 1] == gen) return i;
    size_t i = len(m->trees);
    push(m->trees, root);
    push(m->trees, gen);
    push(m->trees, 0u);
    push(m->trees, 0u);
    push(m->trees, 0u);
    return i;
}

/* WebIDL's unsigned long: a number modulo 2^32 */
static uint32_t co_u32(js_vm *vm, jv v) {
    double n = js_to_number(vm, v);
    if (n != n || n == 1.0 / 0.0 || n == -1.0 / 0.0) return 0;
    double t = n < 0 ? -floor(-n) : floor(n);
    double r = fmod(t, 4294967296.0);
    if (r < 0) r += 4294967296.0;
    return (uint32_t)r;
}

/* ---- media lists ---- */

/* a media list's text, into out */
static void co_media_text(js_vm *vm, uint32_t owner, uint32_t kind, vector<char> *out) {
    clear(*out);
    css_om *m = &vm->host->om;
    if (kind == CM_SHEET) {
        css_om_sheet s = m->sheets[owner];
        if (s.media_set || !s.owner) { css_om_span(m, s.moff, s.mlen, out); return; }
        vector<char> a;
        if (co_attr(vm->host->d, s.owner, "media", &a)) css_om_media_text(data(a), len(a), out);
        return;
    }
    css_om_rule r = m->rules[owner];
    if (kind == CM_MEDIA_RULE) css_om_span(m, r.aoff, r.alen, out);
    else css_om_span(m, r.boff, r.blen, out);
}
/* a media list's text set (normalized already) */
static void co_media_set(js_vm *vm, uint32_t owner, uint32_t kind, const vector<char> *t) {
    struct js_host *h = vm->host;
    css_om *m = &h->om;
    uint32_t off = css_om_put(m, data(*t), len(*t));
    if (kind == CM_SHEET) {
        m->sheets[owner].moff = off;
        m->sheets[owner].mlen = (uint32_t)len(*t);
        m->sheets[owner].media_set = 1;
        /* the media attribute as it is now: its change later sets the list from it again */
        uint32_t x = m->sheets[owner].owner;
        m->sheets[owner].spare = x ? co_attr_sig(h->d, x, "media") : 0;
    } else {
        if (kind == CM_MEDIA_RULE) { m->rules[owner].aoff = off; m->rules[owner].alen = (uint32_t)len(*t); }
        else { m->rules[owner].boff = off; m->rules[owner].blen = (uint32_t)len(*t); }
        uint32_t s = m->rules[owner].sheet;
        if (s) m->sheets[s].changed = 1;
    }
    co_changed(h);
}

/* ---- a sheet's rules changed ---- */

/* the sheet a rule is in changed (its rules are the cascade's from now on) */
static void co_rule_changed(struct js_host *h, uint32_t r) {
    uint32_t s = r < len(h->om.rules) ? h->om.rules[r].sheet : 0;
    if (s) h->om.sheets[s].changed = 1;
    co_changed(h);
}

/* ---- what the members do ---- */

/* CSSStyleSheet's insertRule (and addRule's): the index or JV_HOLE thrown */
static jv co_insert(js_vm *vm, uint32_t s, const vector<char> *text, uint32_t index) {
    struct js_host *h = vm->host;
    css_om *m = &h->om;
    if (!m->sheets[s].clean) return idl_throw_dom(vm, "SecurityError", "Cannot access StyleSheet to insertRule");
    co_parse(h, s);
    uint32_t count = css_om_count(m, s, 0);
    if (index > count) {
        char msg[200];
        snprintf(msg, sizeof msg, "The index provided (%u) is larger than the maximum index (%u).", index, count);
        return idl_throw_dom(vm, "IndexSizeError", msg);
    }
    uint32_t made;
    uint32_t mode = m->sheets[s].origin == CSS_OM_O_CONSTRUCTED ? CSS_OM_READ_CONSTRUCTED : 0;
    int e = css_om_insert(m, s, 0, index, data(*text), len(*text), mode, &made);
    if (e == CSS_OM_E_SYNTAX) {
        vector<char> msg;
        co_cat(&msg, "Failed to parse the rule '");
        append_range(msg, data(*text), len(*text));
        co_cat(&msg, "'.");
        push(msg, 0);
        return idl_throw_dom(vm, "SyntaxError", data(msg));
    }
    if (e == CSS_OM_E_CONSTRUCTED_IMPORT) return idl_throw_dom(vm, "SyntaxError", "Can't insert @import rules into a constructed stylesheet.");
    if (e == CSS_OM_E_STATE) return idl_throw_dom(vm, "InvalidStateError", "Failed to insert the rule");
    if (e) return idl_throw_dom(vm, "HierarchyRequestError", "Failed to insert the rule.");
    m->sheets[s].changed = 1;
    co_changed(h);
    return jv_num(index);
}
static jv co_delete(js_vm *vm, uint32_t s, uint32_t index) {
    struct js_host *h = vm->host;
    css_om *m = &h->om;
    if (!m->sheets[s].clean) return idl_throw_dom(vm, "SecurityError", "Cannot access StyleSheet to deleteRule");
    co_parse(h, s);
    uint32_t count = css_om_count(m, s, 0);
    if (index >= count) {
        if (!count) return idl_throw_dom(vm, "IndexSizeError", "Rules list is empty.");
        char msg[200];
        snprintf(msg, sizeof msg, "The index provided (%u) is larger than the maximum index (%u).", index, count - 1);
        return idl_throw_dom(vm, "IndexSizeError", msg);
    }
    if (css_om_remove(m, s, 0, index)) return idl_throw_dom(vm, "InvalidStateError", "Failed to delete rule");
    m->sheets[s].changed = 1;
    co_changed(h);
    return JV_UNDEF;
}
/* a grouping rule's insertRule and deleteRule (CSSGroupingRule's; a style rule's CSSStyleRule's) */
static jv co_group_insert(js_vm *vm, uint32_t r, const vector<char> *text, uint32_t index) {
    struct js_host *h = vm->host;
    css_om *m = &h->om;
    uint32_t count = css_om_count(m, 0, r);
    if (index > count) {
        char msg[200];
        snprintf(msg, sizeof msg, "the index %u must be less than or equal to the length of the rule list.", index);
        return idl_throw_dom(vm, "IndexSizeError", msg);
    }
    uint32_t made;
    int e = css_om_insert(m, m->rules[r].sheet, r, index, data(*text), len(*text), 0, &made);
    if (e == CSS_OM_E_SYNTAX) {
        vector<char> msg;
        co_cat(&msg, "the rule '");
        append_range(msg, data(*text), len(*text));
        co_cat(&msg, "' is invalid and cannot be parsed.");
        push(msg, 0);
        return idl_throw_dom(vm, "SyntaxError", data(msg));
    }
    if (e == CSS_OM_E_NAMESPACE_GROUP) return idl_throw_dom(vm, "HierarchyRequestError", "'@namespace' rules cannot be inserted inside a group rule.");
    if (e == CSS_OM_E_IMPORT_GROUP) return idl_throw_dom(vm, "HierarchyRequestError", "'@import' rules cannot be inserted inside a group rule.");
    if (e == CSS_OM_E_NESTED)
        return idl_throw_dom(vm, "HierarchyRequestError", "Only conditional nested group rules, style rules, @scope rules,@apply rules, "
                                                          "@private rules, and nested declaration rules may be nested.");
    if (e) return idl_throw_dom(vm, "HierarchyRequestError", "Failed to insert the rule.");
    co_rule_changed(h, r);
    return jv_num(index);
}
static jv co_group_delete(js_vm *vm, uint32_t r, uint32_t index) {
    struct js_host *h = vm->host;
    css_om *m = &h->om;
    if (index >= css_om_count(m, 0, r)) {
        char msg[200];
        snprintf(msg, sizeof msg, "the index %u is greater than the length of the rule list.", index);
        return idl_throw_dom(vm, "IndexSizeError", msg);
    }
    css_om_remove(m, 0, r, index);
    co_rule_changed(h, r);
    return JV_UNDEF;
}
/* replace() and replaceSync(): a constructed sheet's rules read anew (its @import rules refused,
   with Chromium's warning once) */
static int co_replace(js_vm *vm, uint32_t s, jv text) {
    struct js_host *h = vm->host;
    vector<char> t;
    if (!sh_utf8(vm, text, &t)) return 0;
    uint32_t warn = css_om_read(&h->om, s, data(t), len(t), CSS_OM_READ_CONSTRUCTED);
    if (warn) {
        const char *w = "@import rules are not allowed here. See https://github.com/WICG/construct-stylesheets/issues/119#issuecomment-588352418.";
        js_console(vm, 2, js_str_utf8(vm, w, strlen(w)));
    }
    h->om.sheets[s].changed = 1;
    co_changed(h);
    return 1;
}
/* a descriptor's value of a rule's block, into out: 1 when it has one */
static int co_desc(js_vm *vm, uint32_t r, uint32_t kind, const char *name, vector<char> *out) {
    clear(*out);
    css_om *m = &vm->host->om;
    css_om_dl dl;
    memset(&dl, 0, sizeof dl);
    css_om_block_load(m, m->rules[r].block, &dl);
    css_om_get(&dl, kind, name, strlen(name), out);
    int has = len(*out) > 0;
    return has;
}

/* the adopted sheets of a tree told anew from its array (each element a sheet's object) */
static void co_adopted_mirror(js_vm *vm, size_t te) {
    struct js_host *h = vm->host;
    css_om *m = &h->om;
    uint32_t root = m->trees[te], gen = m->trees[te + 1], arr = m->trees[te + 4];
    vector<uint32_t> kept;
    for (size_t i = 0; i + 2 < len(m->adopted); i += 3)
        if (!(m->adopted[i] == root && m->adopted[i + 1] == gen)) {
            push(kept, m->adopted[i]);
            push(kept, m->adopted[i + 1]);
            push(kept, m->adopted[i + 2]);
        }
    if (arr) {
        uint32_t n = vm->objs[arr].b;
        for (uint32_t i = 0; i < n; i++) {
            jv v = js_array_get(vm, arr, i);
            if (!jv_is_obj(v) || vm->objs[jv_idx(v)].kind != JK_HOST || idl_kind(vm->objs[jv_idx(v)].c) != HK_SHEET) continue;
            push(kept, root);
            push(kept, gen);
            push(kept, vm->objs[jv_idx(v)].a);
        }
    }
    clear(m->adopted);
    for (size_t i = 0; i < len(kept); i++) push(m->adopted, kept[i]);
    co_changed(h);
}
/* what a value is as a CSSStyleSheet (WebIDL's conversion): 1 a sheet of this document, 2 one of
   another frame's document (through the frames' membrane), its constructedness in *made; 0 none */
static int co_sheet_kind(js_vm *vm, jv v, int *made) {
    struct js_host *h = vm->host;
    *made = 0;
    if (!jv_is_obj(v)) return 0;
    uint32_t o = jv_idx(v);
    if (vm->objs[o].kind == JK_HOST && idl_kind(vm->objs[o].c) == HK_SHEET) {
        *made = h->om.sheets[vm->objs[o].a].origin == CSS_OM_O_CONSTRUCTED;
        return 1;
    }
    if (vm->objs[o].kind != JK_PROXY || !h->mhandler || vm->objs[o].b != h->mhandler || !h->fr) return 0;
    for (size_t i = 0; i + 2 < len(h->remotes); i += 3) {
        if (h->remotes[i + 2] != o) continue;
        uint32_t k = h->remotes[i], r = h->remotes[i + 1];
        if (k >= SCRIPT_DOCS || !h->fr->vm[k]) return 0;
        const js_vm *ov = h->fr->vm[k];
        if (r >= len(ov->objs) || ov->objs[r].kind != JK_HOST || idl_kind(ov->objs[r].c) != HK_SHEET || !ov->host) return 0;
        uint32_t s = ov->objs[r].a;
        *made = s < len(ov->host->om.sheets) && ov->host->om.sheets[s].origin == CSS_OM_O_CONSTRUCTED;
        return 2;
    }
    return 0;
}
/* a value converted to a CSSStyleSheet: 0, or 1 with the TypeError thrown */
static int co_adopt_convert(js_vm *vm, jv v) {
    int made;
    if (co_sheet_kind(vm, v, &made)) return 0;
    idl_throw(vm, "Failed to convert value to 'CSSStyleSheet'.");
    return 1;
}
/* a sheet to adopt checked (TreeScope's OnAdoptedStyleSheetSet): 0 when it is a constructed sheet
   of this document; else 1, NotAllowedError thrown */
static int co_adopt_check(js_vm *vm, jv v) {
    int made;
    int k = co_sheet_kind(vm, v, &made);
    if (!made) { idl_throw_dom(vm, "NotAllowedError", "Can't adopt non-constructed stylesheets."); return 1; }
    if (k == 2) { idl_throw_dom(vm, "NotAllowedError", "Sharing constructed stylesheets in multiple documents is not allowed"); return 1; }
    return 0;
}
/* a value to adopt, converted then checked */
static int co_adoptable(js_vm *vm, jv v) { return co_adopt_convert(vm, v) || co_adopt_check(vm, v); }
/* a sequence of sheets to adopt read from an iterable v into the array list (held among the
   roots by the caller, the iterator here): each converted as it is read, then each checked; 1,
   or 0 with the exception thrown */
static int co_adopt_list(js_vm *vm, jv v, uint32_t list) {
    struct js_host *h = vm->host;
    jv it = js_iter_of(vm, v);
    if (vm->throwing) return 0;
    push(h->om.aux, jv_idx(it));
    jv x;
    while (js_iter_step(vm, jv_idx(it), &x)) {
        if (co_adopt_convert(vm, x)) {
            js_iter_close(vm, jv_idx(it));
            return 0;
        }
        js_array_push(vm, list, x);
    }
    if (vm->throwing) return 0;
    uint32_t n = vm->objs[list].b;
    for (uint32_t i = 0; i < n; i++)
        if (co_adopt_check(vm, js_array_get(vm, list, i))) return 0;
    return 1;
}
/* the observable arrays' handler, its traps the facts' natives: made at its first use, a root (the model's protos) */
static uint32_t co_handler(js_vm *vm) {
    if (len(vm->host->om.protos)) return vm->host->om.protos[0];
    uint32_t hd = js_obj_new(vm, JK_PLAIN, vm->object_proto);
    push(vm->host->om.protos, hd);
    js_define(vm, hd, co_atom(vm, "set"), jv_obj(idl_native(vm, NATIVE_adopted_set, JV_UNDEF)), 0);
    js_define(vm, hd, co_atom(vm, "deleteProperty"), jv_obj(idl_native(vm, NATIVE_adopted_delete, JV_UNDEF)), 0);
    js_define(vm, hd, co_atom(vm, "defineProperty"), jv_obj(idl_native(vm, NATIVE_adopted_define, JV_UNDEF)), 0);
    return hd;
}
/* a tree's adoptedStyleSheets: its observable array, made at its first use */
static jv co_adopted(js_vm *vm, uint32_t root) {
    struct js_host *h = vm->host;
    size_t te = co_tree_entry(vm, root);
    if (!h->om.trees[te + 3]) {
        uint32_t arr = js_array_new(vm, 0);
        h->om.trees[te + 4] = arr;
        uint32_t px = js_obj_new(vm, JK_PROXY, vm->array_proto);
        vm->objs[px].a = arr;
        vm->objs[px].b = co_handler(vm);
        vm->objs[px].c = 0;
        h->om.trees[te + 3] = px;
    }
    return jv_obj(h->om.trees[te + 3]);
}

<<<<<<< HEAD
jv script_cssom_call(js_vm *vm, uint32_t id, jv callee, jv thisv, uint32_t args, uint32_t argc, int *handled) {
    struct js_host *h = vm->host;
    css_om *m = &h->om;
    *handled = 1;
    jv a0 = js_arg(vm, args, argc, 0), a1 = js_arg(vm, args, argc, 1), a2 = js_arg(vm, args, argc, 2);
    switch (id) {
    case CO_ILLEGAL: {
        /* an interface with no constructor: called, refused; constructed, refused by its name */
        if (thisv != JV_HOLE) return js_throw_msg(vm, vm->type_error_proto, "Illegal constructor");
        vector<char> nm;
        jv nv = js_get(vm, callee, A_NAME);
        if (vm->throwing || !sh_utf8(vm, nv, &nm)) return JV_HOLE;
        push(nm, 0);
        char msg[300];
        snprintf(msg, sizeof msg, "Failed to construct '%s': Illegal constructor", data(nm));
        return js_throw_msg(vm, vm->type_error_proto, msg);
    }
    case CO_SHEET_CTOR: {
        if (thisv != JV_HOLE)
            return js_throw_msg(vm, vm->type_error_proto, "Failed to construct 'CSSStyleSheet': Please use the 'new' operator, this DOM object constructor cannot be called as a function.");
        m->on = 1;
        uint32_t s = css_om_sheet_new(m, CSS_OM_O_CONSTRUCTED);
        m->sheets[s].parsed = 1;
        vector<char> url;
        sh_base_url_v(vm, &url);
        m->sheets[s].boff = css_om_put(m, data(url), len(url));
        m->sheets[s].blen = (uint32_t)len(url);
        if (jv_is_obj(a0)) {
            jv med = js_get(vm, a0, co_atom(vm, "media"));
            if (vm->throwing) return JV_HOLE;
            if (med != JV_UNDEF) {
                vector<char> t, n;
                if (jv_is_obj(med) && vm->objs[jv_idx(med)].kind == JK_HOST && vm->objs[jv_idx(med)].c == HK_MEDIA)
                    co_media_text(vm, vm->objs[jv_idx(med)].a, vm->objs[jv_idx(med)].b, &n);
                else {
                    if (!sh_utf8(vm, med, &t)) return JV_HOLE;
                    css_om_media_text(data(t), len(t), &n);
                }
                m->sheets[s].moff = css_om_put(m, data(n), len(n));
                m->sheets[s].mlen = (uint32_t)len(n);
            }
            jv dis = js_get(vm, a0, co_atom(vm, "disabled"));
            if (vm->throwing) return JV_HOLE;
            m->sheets[s].disabled = (uint32_t)js_truthy(vm, dis);
            jv base = js_get(vm, a0, co_atom(vm, "baseURL"));
            if (vm->throwing) return JV_HOLE;
            if (base != JV_UNDEF) {
                vector<char> b;
                if (!sh_utf8(vm, base, &b)) return JV_HOLE;
                push(b, 0);
                push(url, 0);
                char abs[4096];
                if (net_url_resolve(data(url), data(b), abs, sizeof abs)) {
                    m->sheets[s].boff = css_om_put(m, abs, strlen(abs));
                    m->sheets[s].blen = (uint32_t)strlen(abs);
                }
            }
        }
        return co_sheet_obj(vm, s);
    }
    /* ---- StyleSheet ---- */
    case CO_S_TYPE: case CO_S_HREF: case CO_S_OWNER: case CO_S_PARENT: case CO_S_TITLE: case CO_S_MEDIA: case CO_S_DISABLED:
    case CO_S_OWNER_RULE: case CO_S_RULES: {
        uint32_t s = co_this(vm, thisv, HK_SHEET);
        if (!s) return JV_HOLE;
        if (id == CO_S_OWNER || id == CO_S_RULES || id == CO_S_MEDIA) co_check(h);
        css_om_sheet x = m->sheets[s];
        switch (id) {
        case CO_S_TYPE: return sh_cstr(vm, "text/css");
        case CO_S_HREF: return x.hlen ? co_span(vm, x.hoff, x.hlen) : JV_NULL;
        case CO_S_OWNER: return x.owner ? sh_wrap(vm, x.owner) : JV_NULL;
        case CO_S_PARENT: return x.parent ? co_sheet_obj(vm, x.parent) : JV_NULL;
        case CO_S_TITLE: {
            /* its owner's title attribute as it is now; none, or empty, null */
            vector<char> tv;
            if (x.owner) {
                if (!co_attr(h->d, x.owner, "title", &tv) || !len(tv)) return JV_NULL;
                return co_str(vm, &tv);
            }
            return (x.flags & 1) && x.tlen ? co_span(vm, x.toff, x.tlen) : JV_NULL;
        }
        case CO_S_MEDIA: return co_media_obj(vm, s, CM_SHEET);
        case CO_S_DISABLED: return jv_bool(x.disabled);
        case CO_S_OWNER_RULE: return x.import_rule ? co_rule_obj(vm, x.import_rule) : JV_NULL;
        default:
            if (!x.clean) return sh_dom_error(vm, "SecurityError", "Failed to read the 'cssRules' property from 'CSSStyleSheet': Cannot access rules");
            co_parse(h, s);
            return co_rules_obj(vm, s, 0);
        }
    }
    case CO_S_DISABLED_SET: {
        uint32_t s = co_this(vm, thisv, HK_SHEET);
        if (!s) return JV_HOLE;
        uint32_t v = (uint32_t)js_truthy(vm, a0);
        if (m->sheets[s].disabled != v) { m->sheets[s].disabled = v; co_changed(h); }
        return JV_UNDEF;
    }
    case CO_S_INSERT: {
        uint32_t s = co_this(vm, thisv, HK_SHEET);
        if (!s) return JV_HOLE;
        if (argc < 1) return co_args(vm, "insertRule", "CSSStyleSheet", 1, argc);
        vector<char> t;
        if (!sh_utf8(vm, a0, &t)) return JV_HOLE;
        uint32_t index = argc >= 2 ? co_u32(vm, a1) : 0;
        if (vm->throwing) return JV_HOLE;
        return co_insert(vm, s, &t, index, "insertRule");
    }
    case CO_S_DELETE: case CO_S_REMOVE: {
        uint32_t s = co_this(vm, thisv, HK_SHEET);
        if (!s) return JV_HOLE;
        if (id == CO_S_DELETE && argc < 1) return co_args(vm, "deleteRule", "CSSStyleSheet", 1, argc);
        uint32_t index = argc >= 1 ? co_u32(vm, a0) : 0;
        if (vm->throwing) return JV_HOLE;
        jv r = co_delete(vm, s, index, id == CO_S_DELETE ? "deleteRule" : "removeRule");
        return r;
    }
    case CO_S_ADD: {
        uint32_t s = co_this(vm, thisv, HK_SHEET);
        if (!s) return JV_HOLE;
        vector<char> sel, style, t;
        if (argc >= 1 && a0 != JV_UNDEF) { if (!sh_utf8(vm, a0, &sel)) return JV_HOLE; }
        else co_cat(&sel, "undefined");
        if (argc >= 2 && a1 != JV_UNDEF) { if (!sh_utf8(vm, a1, &style)) return JV_HOLE; }
        else co_cat(&style, "undefined");
        append_range(t, data(sel), len(sel));
        co_cat(&t, " { ");
        append_range(t, data(style), len(style));
        if (len(style)) push(t, ' ');
        push(t, '}');
        uint32_t index;
        if (argc >= 3 && a2 != JV_UNDEF) { index = co_u32(vm, a2); if (vm->throwing) return JV_HOLE; }
        else { if (m->sheets[s].clean) co_parse(h, s); index = css_om_count(m, s, 0); }
        jv r = co_insert(vm, s, &t, index, "addRule");
        if (r == JV_HOLE) return r;
        return jv_num(-1);
    }
    case CO_S_REPLACE: {
        uint32_t s = co_this(vm, thisv, HK_SHEET);
        if (!s) return JV_HOLE;
        uint32_t p = js_promise_new(vm);
        if (m->sheets[s].origin != CSS_OM_O_CONSTRUCTED) {
            sh_dom_error(vm, "NotAllowedError", "Failed to execute 'replace' on 'CSSStyleSheet': Can't call replace on non-constructed CSSStyleSheets.");
            jv ex = vm->exception;
            vm->throwing = 0;
            vm->exception = JV_UNDEF;
            js_promise_settle(vm, p, 1, ex);
            return jv_obj(p);
        }
        if (!co_replace(vm, s, a0)) {
            jv ex = vm->exception;
            vm->throwing = 0;
            vm->exception = JV_UNDEF;
            js_promise_settle(vm, p, 1, ex);
            return jv_obj(p);
        }
        js_promise_settle(vm, p, 0, co_sheet_obj(vm, s));
        return jv_obj(p);
    }
    case CO_S_REPLACE_SYNC: {
        uint32_t s = co_this(vm, thisv, HK_SHEET);
        if (!s) return JV_HOLE;
        if (m->sheets[s].origin != CSS_OM_O_CONSTRUCTED)
            return sh_dom_error(vm, "NotAllowedError", "Failed to execute 'replaceSync' on 'CSSStyleSheet': Can't call replaceSync on non-constructed CSSStyleSheets.");
        if (argc < 1) return co_args(vm, "replaceSync", "CSSStyleSheet", 1, argc);
        if (!co_replace(vm, s, a0)) return JV_HOLE;
        return JV_UNDEF;
    }
    /* ---- StyleSheetList, CSSRuleList, MediaList ---- */
    case CO_L_LENGTH: case CO_L_ITEM: {
        if (!jv_is_obj(thisv) || vm->objs[jv_idx(thisv)].kind != JK_HOST) return js_throw_msg(vm, vm->type_error_proto, "Illegal invocation");
        uint32_t o = jv_idx(thisv), kind = vm->objs[o].c, a = vm->objs[o].a, b = vm->objs[o].b;
        uint32_t i = 0;
        if (id == CO_L_ITEM) {
            if (argc < 1) return co_args(vm, "item", kind == HK_SHEETS ? "StyleSheetList" : kind == HK_MEDIA ? "MediaList" : "CSSRuleList", 1, argc);
            i = co_u32(vm, a0);
            if (vm->throwing) return JV_HOLE;
        }
        if (kind == HK_SHEETS) {
            vector<uint32_t> ss;
            co_tree_sheets(vm, a, &ss);
            if (id == CO_L_LENGTH) return jv_num((double)len(ss));
            return i < len(ss) ? co_sheet_obj(vm, ss[i]) : JV_NULL;
        }
        if (kind == HK_RULES) {
            if (!b) co_parse(h, a);
            uint32_t n = b ? css_om_count(m, 0, a) : css_om_count(m, a, 0);
            if (id == CO_L_LENGTH) return jv_num(n);
            return i < n ? co_rule_obj(vm, b ? css_om_at(m, 0, a, i) : css_om_at(m, a, 0, i)) : JV_NULL;
        }
        if (kind == HK_MEDIA) {
            vector<char> t, q;
            co_media_text(vm, a, b, &t);
            uint32_t n = css_om_media_count(data(t), len(t));
            if (id == CO_L_LENGTH) return jv_num(n);
            if (i >= n) return JV_NULL;
            css_om_media_item(data(t), len(t), i, &q);
            return co_str(vm, &q);
        }
        return js_throw_msg(vm, vm->type_error_proto, "Illegal invocation");
    }
    case CO_M_TEXT: case CO_M_TOSTRING: {
        uint32_t a = co_this(vm, thisv, HK_MEDIA);
        if (!a) return JV_HOLE;
        vector<char> t;
        co_media_text(vm, a, vm->objs[jv_idx(thisv)].b, &t);
        return co_str(vm, &t);
    }
    case CO_M_TEXT_SET: {
        uint32_t a = co_this(vm, thisv, HK_MEDIA);
        if (!a) return JV_HOLE;
        vector<char> t, n;
        if (a0 != JV_NULL && !sh_utf8(vm, a0, &t)) return JV_HOLE;
        css_om_media_text(data(t), len(t), &n);
        co_media_set(vm, a, vm->objs[jv_idx(thisv)].b, &n);
        return JV_UNDEF;
    }
    case CO_M_APPEND: case CO_M_DELETE: {
        uint32_t a = co_this(vm, thisv, HK_MEDIA);
        if (!a) return JV_HOLE;
        uint32_t b = vm->objs[jv_idx(thisv)].b;
        if (argc < 1) return co_args(vm, id == CO_M_APPEND ? "appendMedium" : "deleteMedium", "MediaList", 1, argc);
        vector<char> q, t, n;
        if (!sh_utf8(vm, a0, &q)) return JV_HOLE;
        co_media_text(vm, a, b, &t);
        if (id == CO_M_APPEND) css_om_media_append(data(t), len(t), data(q), len(q), &n);
        else if (!css_om_media_delete(data(t), len(t), data(q), len(q), &n)) {
            push(q, 0);
            char msg[600];
            snprintf(msg, sizeof msg, "Failed to execute 'deleteMedium' on 'MediaList': Failed to delete '%s'.", data(q));
            return sh_dom_error(vm, "NotFoundError", msg);
        }
        co_media_set(vm, a, b, &n);
        return JV_UNDEF;
    }
    /* ---- CSSRule ---- */
    case CO_R_TYPE: case CO_R_TEXT: case CO_R_PARENT_RULE: case CO_R_PARENT_SHEET: {
        uint32_t r = co_this(vm, thisv, HK_RULE);
        if (!r) return JV_HOLE;
        css_om_rule x = m->rules[r];
        if (id == CO_R_TYPE) return jv_num(co_rule_type(x.kind));
        if (id == CO_R_PARENT_RULE) return x.parent ? co_rule_obj(vm, x.parent) : JV_NULL;
        if (id == CO_R_PARENT_SHEET) return x.sheet ? co_sheet_obj(vm, x.sheet) : JV_NULL;
        vector<char> t;
        css_om_rule_text(m, r, &t);
        return co_str(vm, &t);
    }
    case CO_R_TEXT_SET: return JV_UNDEF;
    case CO_R_RULES: {
        uint32_t r = co_this(vm, thisv, HK_RULE);
        if (!r) return JV_HOLE;
        return co_rules_obj(vm, r, 1);
    }
    case CO_R_INSERT: {
        uint32_t r = co_this(vm, thisv, HK_RULE);
        if (!r) return JV_HOLE;
        if (argc < 1) return co_args(vm, "insertRule", m->rules[r].kind == CSS_OM_STYLE ? "CSSStyleRule" : "CSSGroupingRule", 1, argc);
        vector<char> t;
        if (!sh_utf8(vm, a0, &t)) return JV_HOLE;
        uint32_t index = argc >= 2 ? co_u32(vm, a1) : 0;
        if (vm->throwing) return JV_HOLE;
        return co_group_insert(vm, r, &t, index);
    }
    case CO_R_DELETE: {
        uint32_t r = co_this(vm, thisv, HK_RULE);
        if (!r) return JV_HOLE;
        if (argc < 1) return co_args(vm, "deleteRule", m->rules[r].kind == CSS_OM_STYLE ? "CSSStyleRule" : "CSSGroupingRule", 1, argc);
        uint32_t index = co_u32(vm, a0);
        if (vm->throwing) return JV_HOLE;
        return co_group_delete(vm, r, index);
    }
    case CO_R_CONDITION: case CO_R_CNAME: case CO_R_CQUERY: case CO_R_SELECTOR: case CO_R_NAME: case CO_R_HREF: case CO_R_KEYTEXT:
    case CO_R_NSURI: case CO_R_PREFIX: case CO_R_START: case CO_R_END: case CO_R_LAYER: case CO_R_SUPPORTS: {
        uint32_t r = co_this(vm, thisv, HK_RULE);
        if (!r) return JV_HOLE;
        css_om_rule x = m->rules[r];
        switch (id) {
        case CO_R_CONDITION: case CO_R_SELECTOR: case CO_R_HREF: case CO_R_KEYTEXT: case CO_R_PREFIX: case CO_R_NAME: return co_span(vm, x.aoff, x.alen);
        case CO_R_CNAME: case CO_R_NSURI: return co_span(vm, x.boff, x.blen);
        case CO_R_CQUERY: return co_span(vm, x.coff, x.clen);
        case CO_R_START: return (x.flags & 1) ? co_span(vm, x.aoff, x.alen) : JV_NULL;
        case CO_R_END: return (x.flags & 2) ? co_span(vm, x.boff, x.blen) : JV_NULL;
        case CO_R_LAYER: return (x.flags & 1) ? co_span(vm, x.coff, x.clen) : JV_NULL;
        default: return (x.flags & 2) ? co_span(vm, x.doff, x.dlen) : JV_NULL;
        }
    }
    case CO_R_SELECTOR_SET: {
        uint32_t r = co_this(vm, thisv, HK_RULE);
        if (!r) return JV_HOLE;
        vector<char> t;
        if (!sh_utf8(vm, a0, &t)) return JV_HOLE;
        if (css_om_set_selector(m, r, data(t), len(t))) co_rule_changed(h, r);
        return JV_UNDEF;
    }
    case CO_R_NAME_SET: {
        uint32_t r = co_this(vm, thisv, HK_RULE);
        if (!r) return JV_HOLE;
        vector<char> t;
        if (!sh_utf8(vm, a0, &t)) return JV_HOLE;
        if (m->rules[r].kind == CSS_OM_KEYFRAMES) { css_om_set_name(m, r, data(t), len(t)); co_rule_changed(h, r); }
        else if (m->rules[r].kind == CSS_OM_COUNTER_STYLE && css_om_set_counter(m, r, "name", data(t), len(t))) co_rule_changed(h, r);
        return JV_UNDEF;
    }
    case CO_R_KEYTEXT_SET: {
        uint32_t r = co_this(vm, thisv, HK_RULE);
        if (!r) return JV_HOLE;
        vector<char> t;
        if (!sh_utf8(vm, a0, &t)) return JV_HOLE;
        if (!css_om_set_keys(m, r, data(t), len(t))) {
            push(t, 0);
            char msg[600];
            snprintf(msg, sizeof msg, "Failed to set the 'keyText' property on 'CSSKeyframeRule': The key '%s' is invalid and cannot be parsed", data(t));
            return sh_dom_error(vm, "SyntaxError", msg);
        }
        co_rule_changed(h, r);
        return JV_UNDEF;
    }
    case CO_R_MEDIA: {
        uint32_t r = co_this(vm, thisv, HK_RULE);
        if (!r) return JV_HOLE;
        return co_media_obj(vm, r, m->rules[r].kind == CSS_OM_IMPORT ? CM_IMPORT_RULE : CM_MEDIA_RULE);
    }
    case CO_R_STYLE: {
        uint32_t r = co_this(vm, thisv, HK_RULE);
        if (!r) return JV_HOLE;
        return co_style_obj(vm, r);
    }
    case CO_R_NAMELIST: {
        uint32_t r = co_this(vm, thisv, HK_RULE);
        if (!r) return JV_HOLE;
        css_om_rule x = m->rules[r];
        vector<char> t;
        css_om_span(m, x.aoff, x.alen, &t);
        uint32_t arr = js_array_new(vm, 0);
        size_t i = 0;
        while (i < len(t)) {
            size_t e = i;
            while (e < len(t) && t[e] != ',') e++;
            js_array_push(vm, arr, sh_str(vm, data(t) + i, e - i));
            i = e + 2;
        }
        vm->objs[arr].flags = (uint16_t)((vm->objs[arr].flags & ~(uint32_t)JO_EXTENSIBLE) | JO_FROZEN | JO_SEALED | JO_LENGTH_RO);
        return jv_obj(arr);
    }
    case CO_R_SHEET: {
        uint32_t r = co_this(vm, thisv, HK_RULE);
        if (!r) return JV_HOLE;
        if (!m->rules[r].sub) {
            /* the imported sheet: of the rule's URL resolved against its sheet's (the page's) */
            uint32_t ps = m->rules[r].sheet;
            vector<char> base, u;
            if (ps && m->sheets[ps].hlen) css_om_span(m, m->sheets[ps].hoff, m->sheets[ps].hlen, &base);
            else sh_base_url_v(vm, &base);
            push(base, 0);
            css_om_span(m, m->rules[r].aoff, m->rules[r].alen, &u);
            push(u, 0);
            char abs[4096];
            if (!net_url_resolve(data(base), data(u), abs, sizeof abs)) snprintf(abs, sizeof abs, "%s", data(u));
            uint32_t s = css_om_sheet_new(m, CSS_OM_O_IMPORT);
            m->sheets[s].parent = ps;
            m->sheets[s].import_rule = r;
            m->sheets[s].hoff = css_om_put(m, abs, strlen(abs));
            m->sheets[s].hlen = (uint32_t)strlen(abs);
            vector<char> doc;
            co_doc_url(vm, &doc);
            push(doc, 0);
            uint32_t res = co_url_resource(h->nt, abs);
            m->sheets[s].clean = co_clean(h->nt, res, data(doc), abs);
            if (res && h->nt->resource[res].outcome == NET_OUTCOME_OK) {
                amb_span b = h->nt->resource[res].body;
                m->sheets[s].soff = css_om_put(m, bytes_ptr(h->nt, b), b.len);
                m->sheets[s].slen = b.len;
            }
            /* its media list its own, empty (the rule's media are the rule's) */
            m->rules[r].sub = s;
        }
        return co_sheet_obj(vm, m->rules[r].sub);
    }
    case CO_R_LENGTH: {
        uint32_t r = co_this(vm, thisv, HK_RULE);
        if (!r) return JV_HOLE;
        return jv_num(css_om_count(m, 0, r));
    }
    case CO_R_APPEND: {
        uint32_t r = co_this(vm, thisv, HK_RULE);
        if (!r) return JV_HOLE;
        if (argc < 1) return co_args(vm, "appendRule", "CSSKeyframesRule", 1, argc);
        vector<char> t;
        if (!sh_utf8(vm, a0, &t)) return JV_HOLE;
        uint32_t made;
        if (!css_om_insert(m, m->rules[r].sheet, r, 0, data(t), len(t), 0, &made)) co_rule_changed(h, r);
        return JV_UNDEF;
    }
    case CO_R_KDELETE: case CO_R_FIND: {
        uint32_t r = co_this(vm, thisv, HK_RULE);
        if (!r) return JV_HOLE;
        if (argc < 1) return co_args(vm, id == CO_R_FIND ? "findRule" : "deleteRule", "CSSKeyframesRule", 1, argc);
        vector<char> t;
        if (!sh_utf8(vm, a0, &t)) return JV_HOLE;
        uint32_t k = css_om_find_key(m, r, data(t), len(t));
        if (id == CO_R_FIND) return k ? co_rule_obj(vm, k) : JV_NULL;
        if (k) {
            uint32_t i = 0;
            for (uint32_t c = m->rules[r].first; c && c != k; c = m->rules[c].next) i++;
            css_om_remove(m, 0, r, i);
            co_rule_changed(h, r);
        }
        return JV_UNDEF;
    }
    case CO_R_FAMILY: case CO_R_BASE_PALETTE: case CO_R_OVERRIDE: case CO_R_NAVIGATION: case CO_R_TYPES: {
        uint32_t r = co_this(vm, thisv, HK_RULE);
        if (!r) return JV_HOLE;
        vector<char> v;
        if (id == CO_R_FAMILY && m->rules[r].kind == CSS_OM_FONT_FEATURE_VALUES) return co_span(vm, m->rules[r].aoff, m->rules[r].alen);
        uint32_t bk = id == CO_R_NAVIGATION || id == CO_R_TYPES ? CSS_OM_B_VIEW : CSS_OM_B_PALETTE;
        const char *dn = id == CO_R_FAMILY ? "font-family" : id == CO_R_BASE_PALETTE ? "base-palette" : id == CO_R_OVERRIDE ? "override-colors"
                       : id == CO_R_NAVIGATION ? "navigation" : "types";
        co_desc(vm, r, bk, dn, &v);
        if (id != CO_R_TYPES) return co_str(vm, &v);
        /* the types, a frozen array of their names */
        uint32_t arr = js_array_new(vm, 0);
        size_t i = 0;
        while (i < len(v)) {
            while (i < len(v) && v[i] == ' ') i++;
            size_t e = i;
            while (e < len(v) && v[e] != ' ') e++;
            if (e > i) js_array_push(vm, arr, sh_str(vm, data(v) + i, e - i));
            i = e;
        }
        vm->objs[arr].flags = (uint16_t)((vm->objs[arr].flags & ~(uint32_t)JO_EXTENSIBLE) | JO_FROZEN | JO_SEALED | JO_LENGTH_RO);
        return jv_obj(arr);
    }
    case CO_R_SYNTAX: case CO_R_INHERITS: case CO_R_INITIAL: {
        uint32_t r = co_this(vm, thisv, HK_RULE);
        if (!r) return JV_HOLE;
        vector<char> v;
        int has = co_desc(vm, r, CSS_OM_B_PROPERTY, id == CO_R_SYNTAX ? "syntax" : id == CO_R_INHERITS ? "inherits" : "initial-value", &v);
        if (id == CO_R_INHERITS) return jv_bool(has && len(v) == 4 && !memcmp(data(v), "true", 4));
        if (id == CO_R_INITIAL) return has ? co_str(vm, &v) : JV_NULL;
        /* the syntax's string, its quotes off */
        if (len(v) >= 2 && v[0] == '"') return sh_str(vm, data(v) + 1, len(v) - 2);
        return co_str(vm, &v);
    }
    case CO_R_COUNTER: case CO_R_COUNTER_SET: {
        /* a counter style's descriptor, named by the accessor's own name ("get symbols",
           "set symbols") */
        uint32_t r = co_this(vm, thisv, HK_RULE);
        if (!r) return JV_HOLE;
        vector<char> nm;
        jv nmv = js_get(vm, callee, A_NAME);
        if (!sh_utf8(vm, nmv, &nm)) return JV_HOLE;
        static const char *const js[] = { "system", "symbols", "additiveSymbols", "negative", "prefix", "suffix", "range", "pad", "speakAs", "fallback", 0 };
        static const char *const css[] = { "system", "symbols", "additive-symbols", "negative", "prefix", "suffix", "range", "pad", "speak-as", "fallback" };
        size_t sp = 0;
        while (sp < len(nm) && nm[sp] != ' ') sp++;
        const char *want = sp < len(nm) ? data(nm) + sp + 1 : data(nm);
        size_t wn = sp < len(nm) ? len(nm) - sp - 1 : len(nm);
        int k = -1;
        for (int q = 0; js[q]; q++) if (strlen(js[q]) == wn && !memcmp(js[q], want, wn)) k = q;
        if (k < 0) return JV_UNDEF;
        if (id == CO_R_COUNTER) {
            vector<char> v;
            co_desc(vm, r, CSS_OM_B_COUNTER, css[k], &v);
            return co_str(vm, &v);
        }
        vector<char> t;
        if (!sh_utf8(vm, a0, &t)) return JV_HOLE;
        if (css_om_set_counter(m, r, css[k], data(t), len(t))) co_rule_changed(h, r);
        return JV_UNDEF;
    }
    /* ---- CSSStyleDeclaration's own ---- */
    case CO_D_PRIORITY: case CO_D_ITEM: {
        if (!jv_is_obj(thisv) || vm->objs[jv_idx(thisv)].kind != JK_HOST) return js_throw_msg(vm, vm->type_error_proto, "Illegal invocation");
        uint32_t o = jv_idx(thisv), kind = vm->objs[o].c;
        if (argc < 1) return co_args(vm, id == CO_D_ITEM ? "item" : "getPropertyPriority", "CSSStyleDeclaration", 1, argc);
        if (kind == HK_COMPUTED) {
            if (id == CO_D_PRIORITY) return jv_str(A_EMPTY);
            uint32_t i = co_u32(vm, a0);
            if (vm->throwing) return JV_HOLE;
            char key[16];
            snprintf(key, sizeof key, "%u", i);
            jv v = js_get(vm, thisv, co_atom(vm, key));
            return v == JV_UNDEF ? jv_str(A_EMPTY) : v;
        }
        if (kind != HK_STYLE && kind != HK_DECL) return js_throw_msg(vm, vm->type_error_proto, "Illegal invocation");
        return script_cssom_style(vm, id == CO_D_ITEM ? 4 : 3, thisv, args, argc);
    }
    /* ---- the trees' lists and adoptedStyleSheets ---- */
    case CO_T_SHEETS: {
        uint32_t root = co_tree_of(vm, thisv);
        if (vm->throwing) return JV_HOLE;
        if (!root) return js_throw_msg(vm, vm->type_error_proto, "Illegal invocation");
        size_t te = co_tree_entry(vm, root);
        if (!m->trees[te + 2]) {
            jv o = co_host_obj(vm, HK_SHEETS, co_proto(vm, CP_SHEETLIST), root, h->d->node[root].gen);
            m->trees[te + 2] = jv_idx(o);
        }
        return jv_obj(m->trees[te + 2]);
    }
    case CO_T_ADOPTED: {
        uint32_t root = co_tree_of(vm, thisv);
        if (vm->throwing) return JV_HOLE;
        if (!root) return js_throw_msg(vm, vm->type_error_proto, "Illegal invocation");
        return co_adopted(vm, root);
    }
    case CO_T_ADOPTED_SET: {
        uint32_t root = co_tree_of(vm, thisv);
        if (vm->throwing) return JV_HOLE;
        if (!root) return js_throw_msg(vm, vm->type_error_proto, "Illegal invocation");
        const char *pre = root == 1 ? "Failed to set the 'adoptedStyleSheets' property on 'Document': " : "Failed to set the 'adoptedStyleSheets' property on 'ShadowRoot': ";
        /* a sequence: any iterable object */
        if (!jv_is_obj(a0)) {
            char msg[300];
            snprintf(msg, sizeof msg, "%sThe provided value cannot be converted to a sequence.", pre);
            return js_throw_msg(vm, vm->type_error_proto, msg);
        }
        jv itf = js_get(vm, a0, JS_KEY_ITERATOR);
        if (vm->throwing) return JV_HOLE;
        if (!js_is_callable(vm, itf)) {
            char msg[300];
            snprintf(msg, sizeof msg, "%sThe object must have a callable @@iterator property.", pre);
            return js_throw_msg(vm, vm->type_error_proto, msg);
        }
        /* the list and the iterator held among the roots while the page's iterator runs */
        uint32_t list = js_array_new(vm, 0);
        size_t mark = len(m->aux);
        push(m->aux, list);
        int ok = co_adopt_list(vm, a0, pre, list);
        resize(h->om.aux, mark);
        if (!ok) return JV_HOLE;
        co_adopted(vm, root);
        size_t te = co_tree_entry(vm, root);
        uint32_t arr = h->om.trees[te + 4];
        js_array_set_length(vm, arr, 0);
        uint32_t n = vm->objs[list].b;
        for (uint32_t i = 0; i < n; i++) js_array_push(vm, arr, js_array_get(vm, list, i));
        co_adopted_mirror(vm, te);
        return JV_UNDEF;
    }
    case CO_A_SET: case CO_A_DELETE: case CO_A_DEFINE: {
        /* the observable array's traps: target, key, value (set) or descriptor (define) */
        jv target = a0, key = a1;
        if (!jv_is_obj(target)) return JV_FALSE;
        uint32_t arr = jv_idx(target);
        size_t te = len(m->trees);
        for (size_t i = 0; i + 4 < len(m->trees); i += 5) if (m->trees[i + 4] == arr) te = i;
        if (te >= len(m->trees)) return JV_FALSE;
        int ok;
        uint32_t k = js_prop_key(vm, key, &ok);
        if (!ok) return JV_HOLE;
        uint32_t idx;
        int is_index = !js_key_is_sym(k) && js_atom_index(vm, k, &idx);
        uint32_t n = vm->objs[arr].b;
        if (id == CO_A_DELETE) {
            if (!is_index) return jv_bool(js_delete(vm, arr, k));
            if (idx + 1 != n) return JV_FALSE;
            js_array_set_length(vm, arr, n - 1);
            co_adopted_mirror(vm, te);
            return JV_TRUE;
        }
        jv val = a2;
        if (id == CO_A_DEFINE) {
            if (!jv_is_obj(a2)) return JV_FALSE;
            val = js_get(vm, a2, A_VALUE);
            if (vm->throwing) return JV_HOLE;
        }
        if (!js_key_is_sym(k) && k == A_LENGTH) {
            /* WebIDL's set the length: a length past the list's refused */
            double num = js_to_number(vm, val);
            if (vm->throwing) return JV_HOLE;
            uint32_t nl = co_u32(vm, val);
            if (vm->throwing) return JV_HOLE;
            if ((double)nl != num) return js_throw_msg(vm, vm->range_error_proto, "Invalid array length");
            if (nl > n) return JV_FALSE;
            js_array_set_length(vm, arr, nl);
            co_adopted_mirror(vm, te);
            return JV_TRUE;
        }
        if (!is_index) {
            js_define(vm, arr, k, val, 0);
            return JV_TRUE;
        }
        /* WebIDL's set the indexed value: past the list's end refused, then the value converted */
        if (idx > n) return JV_FALSE;
        if (co_adoptable(vm, val, "")) return JV_HOLE;
        n = vm->objs[arr].b;
        if (idx > n) return JV_FALSE;
        if (idx == n) js_array_push(vm, arr, val);
        else js_array_set(vm, arr, idx, val);
        co_adopted_mirror(vm, te);
        return JV_TRUE;
    }
    case CO_E_SHEET: {
        uint32_t x = sh_node(vm, thisv, 0);
        if (vm->throwing) return JV_HOLE;
        const dom_document *d = h->d;
        if (!co_named(d, x, "style", DOM_NAMESPACE_HTML) && !co_named(d, x, "style", DOM_NAMESPACE_SVG) && !co_named(d, x, "link", DOM_NAMESPACE_HTML))
            return JV_UNDEF;
        uint32_t s = co_owned(vm, x);
        return s ? co_sheet_obj(vm, s) : JV_NULL;
    }
    default: break;
    }
    *handled = 0;
    return JV_UNDEF;
}

=======
>>>>>>> main
/* a text's FNV-1a hash: an inline style's attribute text known again without keeping it */
static uint64_t co_fnv(const char *s, size_t n) {
    uint64_t hv = 1469598103934665603ull;
    for (size_t i = 0; i < n; i++) {
        hv ^= (unsigned char)s[i];
        hv *= 1099511628211ull;
    }
    return hv;
}
/* element x's inline style record: its place in the model's inl plus one, made when make is
   set and it has none (0 then for none); a record of a node an earlier element had let go */
static uint32_t co_inline(js_vm *vm, uint32_t x, int make) {
    css_om *m = &vm->host->om;
    const dom_document *d = vm->host->d;
    if (!x || x >= d->node_len) return 0;
    if (x < len(m->inl_at) && m->inl_at[x]) {
        uint32_t i = m->inl_at[x] - 1;
        if (i < len(m->inl) && m->inl[i].node == x && m->inl[i].gen == d->node[x].gen) return i + 1;
        if (i < len(m->inl) && m->inl[i].node == x) {
            m->inl[i].node = 0;
            m->inl[i].obj = 0;
            m->inl[i].block = 0;
        }
        m->inl_at[x] = 0;
    }
    if (!make) return 0;
    if (len(m->inl_at) < d->node_len) resize(m->inl_at, d->node_len, 0u);
    css_om_inline e;
    memset(&e, 0, sizeof e);
    e.node = x;
    e.gen = d->node[x].gen;
    push(m->inl, e);
    m->inl_at[x] = (uint32_t)len(m->inl);
    return (uint32_t)len(m->inl);
}
/* a style element's disabled (HTML's HTMLStyleElement.disabled, no attribute's): its sheet's
   flag, false when it has none; set (set 0 or 1) only when it has one. The flag after it */
int script_cssom_sheet_disabled(js_vm *vm, uint32_t x, int set) {
    struct js_host *h = vm->host;
    uint32_t s = co_owned(vm, x);
    if (!s) return 0;
    if (set >= 0 && h->om.sheets[s].disabled != (uint32_t)set) {
        h->om.sheets[s].disabled = (uint32_t)set;
        co_changed(h);
    }
    return h->om.sheets[s].disabled != 0;
}
/* element x's style: its CSSStyleDeclaration, the same one each read ([SameObject]) */
jv script_cssom_inline_style(js_vm *vm, uint32_t x) {
    struct js_host *h = vm->host;
    uint32_t k = co_inline(vm, x, 1);
    if (!k) return JV_UNDEF;
    if (!h->om.inl[k - 1].obj) {
        jv o = co_host_obj(vm, HK_STYLE, IDL_CSSStyleDeclaration, x, h->d->node[x].gen);
        h->om.inl[k - 1].obj = jv_idx(o);
    }
    return jv_obj(h->om.inl[k - 1].obj);
}

/* ---- CSSStyleDeclaration: a rule's style and an element's ---- */

/* a style's declarations into dl: a rule's block; an element's inline style, its declarations
   as they were made while its style attribute is the text they were last read from or written
   as, else that attribute read anew (Chromium's inline style keeps its declarations' order, an
   important one where it was set; a text read files the important ones last) */
static int co_decl_load(js_vm *vm, uint32_t o, css_om_dl *dl, uint32_t *kind) {
    struct js_host *h = vm->host;
    if (idl_kind(vm->objs[o].c) == HK_DECL) {
        uint32_t b = vm->objs[o].a;
        css_om_block_load(&h->om, b, dl);
        *kind = h->om.blocks[b].kind;
        return 1;
    }
    const dom_document *d = h->d;
    uint32_t x = vm->objs[o].a;
    if (x >= d->node_len || !d->node[x].live || d->node[x].gen != vm->objs[o].b) {
        js_throw_msg(vm, vm->type_error_proto, "the node is gone: the page destroyed it (a stale handle)");
        return 0;
    }
    *kind = CSS_OM_B_STYLE;
    /* the attribute's text known again by its hash, read from the DOM's own text */
    uint32_t sa = sh_attr_z(d, x, "style");
    size_t tn = sa ? d->attr[sa].value.len : 0;
    uint64_t sig = co_fnv(sa ? text_ptr(d, d->attr[sa].value) : "", tn);
    uint32_t k = co_inline(vm, x, 1);
    css_om *m = &h->om;
    css_om_inline e = m->inl[k - 1];
    if (e.block && e.tlen == tn && e.sig == sig) {
        css_om_block_load(m, e.block, dl);
        return 1;
    }
    vector<char> v;
    co_attr(d, x, "style", &v);
    css_om_parse_decls(dl, data(v), len(v), CSS_OM_B_STYLE);
    if (e.block) css_om_block_store(m, e.block, dl);
    else {
        uint32_t b = css_om_block_new(m, CSS_OM_B_STYLE, 0, dl);
        m->inl[k - 1].block = b;
    }
    m->inl[k - 1].tlen = (uint32_t)len(v);
    m->inl[k - 1].sig = sig;
    return 1;
}
/* a style's declarations written back: a rule's block (its sheet changed); an element's kept as
   its inline style's and its style attribute set to their text, as Chromium writes it */
static void co_decl_store(js_vm *vm, uint32_t o, const css_om_dl *dl) {
    struct js_host *h = vm->host;
    if (idl_kind(vm->objs[o].c) == HK_DECL) {
        uint32_t b = vm->objs[o].a;
        css_om_block_store(&h->om, b, dl);
        co_rule_changed(h, h->om.blocks[b].rule);
        return;
    }
    vector<char> t;
    css_om_decls_text(dl, CSS_OM_B_STYLE, &t);
    dom_document *d = h->d;
    uint32_t x = vm->objs[o].a;
    uint32_t k = co_inline(vm, x, 1);
    css_om *m = &h->om;
    if (k) {
        if (m->inl[k - 1].block) css_om_block_store(m, m->inl[k - 1].block, dl);
        else {
            uint32_t b = css_om_block_new(m, CSS_OM_B_STYLE, 0, dl);
            m->inl[k - 1].block = b;
        }
        m->inl[k - 1].tlen = (uint32_t)len(t);
        m->inl[k - 1].sig = co_fnv(data(t), len(t));
    }
    dom_set_attribute(d, node_handle(d, x), "style", 5, data(t), len(t));
}
/* a style's name as CSS writes it: camelCase to kebab-case, webkitX and webkit-x to -webkit-x; a name of dashes and
   capitals both is none (Chromium's ParseCSSPropertyID) */
static void co_css_name(const vector<char> *js, vector<char> *css) {
    clear(*css);
    int dash = 0, upper = 0;
    if (len(*js) > 6 && memcmp(data(*js), "webkit", 6) == 0 && (((*js)[6] >= 'A' && (*js)[6] <= 'Z') || (*js)[6] == '-')) push(*css, '-');
    for (size_t i = 0; i < len(*js); i++) {
        char c = (*js)[i];
        if (c >= 'A' && c <= 'Z') { upper = 1; push(*css, '-'); push(*css, (char)(c + 32)); }
        else { dash |= c == '-'; push(*css, c); }
    }
    if (dash && upper) clear(*css);
}

/* the property of CSS's a script's name on a style is (color, backgroundColor, background-color, webkitTransform), into
   css as CSS writes it: 0 for none */
static int co_prop_name(js_vm *vm, uint32_t key, vector<char> *css) {
    vector<char> name;
    js_str_to_utf8(vm, key, &name);
    co_css_name(&name, css);
    int p = css_om_prop(data(*css), len(*css));
    return p >= 0 && p != CSS_OM_CUSTOM;
}
/* a property's value of a style, by its name in CSS: an element's inline style's, a rule's, a computed style's (the
   element's resolved value); 0 when it threw */
static int co_decl_value(js_vm *vm, uint32_t o, const vector<char> *prop, vector<char> *out) {
    if (idl_kind(vm->objs[o].c) == HK_COMPUTED) {
        uint32_t x = sh_owner(vm, o);
        if (!x) return 0;
        sh_view(vm);
        script_view_style(vm->host, x, data(*prop), len(*prop), out);
        return 1;
    }
    css_om_dl dl;
    memset(&dl, 0, sizeof dl);
    uint32_t kind;
    if (!co_decl_load(vm, o, &dl, &kind)) return 0;
    css_om_get(&dl, kind, data(*prop), len(*prop), out);
    return 1;
}
/* how many properties a style has; the name of the i-th in CSS's writing (a computed style's all the cascade computes) */
static uint32_t co_decl_length(js_vm *vm, uint32_t o) {
    if (idl_kind(vm->objs[o].c) == HK_COMPUTED) return script_view_props();
    css_om_dl dl;
    memset(&dl, 0, sizeof dl);
    uint32_t kind;
    return co_decl_load(vm, o, &dl, &kind) ? css_om_decl_count(&dl) : 0;
}
static jv co_decl_item(js_vm *vm, uint32_t o, uint32_t i) {
    vector<char> name;
    if (idl_kind(vm->objs[o].c) == HK_COMPUTED) return script_view_prop_name(i, &name) ? co_str(vm, &name) : JV_UNDEF;
    css_om_dl dl;
    memset(&dl, 0, sizeof dl);
    uint32_t kind;
    if (!co_decl_load(vm, o, &dl, &kind) || i >= css_om_decl_count(&dl)) return JV_UNDEF;
    css_om_decl_name(&dl, i, &name);
    return co_str(vm, &name);
}
/* a computed style changed: refused, the property named (prop empty: its text) */
static jv co_read_only(js_vm *vm, const vector<char> *prop) {
    char m[300];
    if (len(*prop)) snprintf(m, sizeof m, "These styles are computed, and therefore the '%.*s' property is read-only.", (int)len(*prop) < 160 ? (int)len(*prop) : 160, data(*prop));
    else snprintf(m, sizeof m, "These styles are computed, and therefore read-only.");
    return idl_throw_dom(vm, "NoModificationAllowedError", m);
}
static jv co_decl_get(js_vm *vm, uint32_t k, uint32_t o) {
    uint32_t kind = idl_kind(vm->objs[o].c);
    vector<char> v, prop;
    switch (k) {
    case CSSStyleDeclaration_parentRule: return kind == HK_DECL ? co_rule_obj(vm, vm->host->om.blocks[vm->objs[o].a].rule) : JV_NULL;
    case CSSStyleDeclaration_length: {
        uint32_t n = co_decl_length(vm, o);
        return vm->throwing ? JV_HOLE : jv_num(n);
    }
    case CSSStyleDeclaration_cssFloat:
        append_range(prop, "float", 5);
        return co_decl_value(vm, o, &prop, &v) ? co_str(vm, &v) : JV_HOLE;
    default: break;
    }
    if (kind == HK_COMPUTED) return jv_str(A_EMPTY);
    css_om_dl dl;
    memset(&dl, 0, sizeof dl);
    uint32_t bk;
    if (!co_decl_load(vm, o, &dl, &bk)) return JV_HOLE;
    css_om_decls_text(&dl, bk, &v);
    return co_str(vm, &v);
}
/* a property given a value, null the empty one; prop empty: the whole text; 0 when it threw */
static int co_decl_set(js_vm *vm, uint32_t o, const vector<char> *prop, jv v) {
    if (idl_kind(vm->objs[o].c) == HK_COMPUTED) { co_read_only(vm, prop); return 0; }
    vector<char> t;
    if (v != JV_NULL && !sh_utf8(vm, v, &t)) return 0;
    css_om_dl dl;
    memset(&dl, 0, sizeof dl);
    uint32_t bk;
    if (!co_decl_load(vm, o, &dl, &bk)) return 0;
    if (!len(*prop)) css_om_parse_decls(&dl, data(t), len(t), bk);
    else if (!css_om_set(&dl, bk, data(*prop), len(*prop), data(t), len(t), 0)) return 1;
    co_decl_store(vm, o, &dl);
    return 1;
}
/* getPropertyValue, setProperty, removeProperty, getPropertyPriority, item: the arguments converted first, in their order
   (a conversion may run the page's code), then the declarations read */
static jv co_decl_call(js_vm *vm, uint32_t k, uint32_t o, uint32_t args, uint32_t argc) {
    jv a0 = js_arg(vm, args, argc, 0), a1 = js_arg(vm, args, argc, 1), a2 = js_arg(vm, args, argc, 2);
    vector<char> name, v, pri;
    if (k == CSSStyleDeclaration_item) {
        uint32_t i = co_u32(vm, a0);
        jv it = vm->throwing ? JV_HOLE : co_decl_item(vm, o, i);
        return vm->throwing ? JV_HOLE : it == JV_UNDEF ? jv_str(A_EMPTY) : it;
    }
    if (!sh_utf8(vm, a0, &name)) return JV_HOLE;
    if (k == CSSStyleDeclaration_setProperty) {
        /* a null value and priority empty */
        if (a1 != JV_NULL && !sh_utf8(vm, a1, &v)) return JV_HOLE;
        if (argc >= 3 && a2 != JV_UNDEF && a2 != JV_NULL && !sh_utf8(vm, a2, &pri)) return JV_HOLE;
    }
    if (idl_kind(vm->objs[o].c) == HK_COMPUTED) {
        if (k == CSSStyleDeclaration_getPropertyPriority) return jv_str(A_EMPTY);
        if (k != CSSStyleDeclaration_getPropertyValue) return co_read_only(vm, &name);
        int custom = len(name) > 1 && name[0] == '-' && name[1] == '-';
        for (size_t i = 0; i < len(name) && !custom; i++) if (name[i] >= 'A' && name[i] <= 'Z') name[i] = (char)(name[i] + 32);
        return co_decl_value(vm, o, &name, &v) ? co_str(vm, &v) : JV_HOLE;
    }
    css_om_dl dl;
    memset(&dl, 0, sizeof dl);
    uint32_t kind;
    if (!co_decl_load(vm, o, &dl, &kind)) return JV_HOLE;
    if (k == CSSStyleDeclaration_getPropertyValue) { css_om_get(&dl, kind, data(name), len(name), &v); return co_str(vm, &v); }
    if (k == CSSStyleDeclaration_getPropertyPriority) return css_om_important(&dl, kind, data(name), len(name)) ? sh_cstr(vm, "important") : jv_str(A_EMPTY);
    if (k == CSSStyleDeclaration_removeProperty) {
        if (css_om_unset(&dl, kind, data(name), len(name), &v)) co_decl_store(vm, o, &dl);
        return co_str(vm, &v);
    }
    /* a priority but important (ASCII case-insensitively) refused */
    int important = len(pri) == 9 && sh_ci_eq(data(pri), "important", 9);
    if (len(pri) && !important) return JV_UNDEF;
    if (css_om_set(&dl, kind, data(name), len(name), data(v), len(v), important)) co_decl_store(vm, o, &dl);
    return JV_UNDEF;
}


/* ---- the members (src/script/idl/cssom.pl) ---- */

/* a new CSSStyleSheet: its options its media, its disabled flag, its base URL */
jv script_cssom_new(js_vm *vm, uint32_t k, uint32_t iface, uint32_t args, uint32_t argc, jv newt) {
    (void)k;
    (void)newt;
    css_om *m = &vm->host->om;
    jv init = js_arg(vm, args, argc, 0);
    if (!idl_is_init(vm, iface, init)) return JV_HOLE;
    m->on = 1;
    uint32_t s = css_om_sheet_new(m, CSS_OM_O_CONSTRUCTED);
    m->sheets[s].parsed = 1;
    vector<char> url;
    sh_page_url_v(vm, &url);
    m->sheets[s].boff = css_om_put(m, data(url), len(url));
    m->sheets[s].blen = (uint32_t)len(url);
    if (!jv_is_obj(init)) return co_sheet_obj(vm, s);
    jv med = js_get(vm, init, co_atom(vm, "media"));
    if (vm->throwing) return JV_HOLE;
    if (med != JV_UNDEF) {
        vector<char> t, n;
        uint32_t mo = idl_is(vm, med, IDL_MediaList);
        if (mo) co_media_text(vm, vm->objs[mo].a, vm->objs[mo].b, &n);
        else {
            if (!sh_utf8(vm, med, &t)) return JV_HOLE;
            css_om_media_text(data(t), len(t), &n);
        }
        m->sheets[s].moff = css_om_put(m, data(n), len(n));
        m->sheets[s].mlen = (uint32_t)len(n);
    }
    jv dis = js_get(vm, init, co_atom(vm, "disabled"));
    if (vm->throwing) return JV_HOLE;
    m->sheets[s].disabled = (uint32_t)js_truthy(vm, dis);
    jv base = js_get(vm, init, co_atom(vm, "baseURL"));
    if (vm->throwing) return JV_HOLE;
    if (base != JV_UNDEF) {
        vector<char> b;
        if (!sh_utf8(vm, base, &b)) return JV_HOLE;
        push(b, 0);
        push(url, 0);
        char abs[4096];
        if (net_url_resolve(data(url), data(b), abs, sizeof abs)) {
            m->sheets[s].boff = css_om_put(m, abs, strlen(abs));
            m->sheets[s].blen = (uint32_t)strlen(abs);
        }
    }
    return co_sheet_obj(vm, s);
}

static jv co_sheet_get(js_vm *vm, uint32_t k, uint32_t s) {
    struct js_host *h = vm->host;
    if (k == StyleSheet_ownerNode || k == CSSStyleSheet_cssRules || k == StyleSheet_media) co_check(h);
    css_om_sheet x = h->om.sheets[s];
    switch (k) {
    case StyleSheet_type: return sh_cstr(vm, "text/css");
    case StyleSheet_href: return x.hlen ? co_span(vm, x.hoff, x.hlen) : JV_NULL;
    case StyleSheet_ownerNode: return x.owner ? sh_wrap(vm, x.owner) : JV_NULL;
    case StyleSheet_parentStyleSheet: return x.parent ? co_sheet_obj(vm, x.parent) : JV_NULL;
    case StyleSheet_title: {
        /* its owner's title attribute as it is now; none, or empty, null */
        vector<char> tv;
        if (x.owner) {
            if (!co_attr(h->d, x.owner, "title", &tv) || !len(tv)) return JV_NULL;
            return co_str(vm, &tv);
        }
        return (x.flags & 1) && x.tlen ? co_span(vm, x.toff, x.tlen) : JV_NULL;
    }
    case StyleSheet_media: return co_media_obj(vm, s, CM_SHEET);
    case StyleSheet_disabled: return jv_bool(x.disabled);
    case CSSStyleSheet_ownerRule: return x.import_rule ? co_rule_obj(vm, x.import_rule) : JV_NULL;
    default:
        if (!x.clean) return idl_throw_dom(vm, "SecurityError", "Cannot access rules");
        co_parse(h, s);
        return co_rules_obj(vm, s, 0);
    }
}
/* the sheet an @import rule imported: of the rule's URL resolved against its sheet's (the page's) */
static jv co_imported(js_vm *vm, uint32_t r) {
    struct js_host *h = vm->host;
    css_om *m = &h->om;
    if (m->rules[r].sub) return co_sheet_obj(vm, m->rules[r].sub);
    uint32_t ps = m->rules[r].sheet;
    vector<char> base, u, doc;
    if (ps && m->sheets[ps].hlen) css_om_span(m, m->sheets[ps].hoff, m->sheets[ps].hlen, &base);
    else sh_page_url_v(vm, &base);
    push(base, 0);
    css_om_span(m, m->rules[r].aoff, m->rules[r].alen, &u);
    push(u, 0);
    char abs[4096];
    if (!net_url_resolve(data(base), data(u), abs, sizeof abs)) snprintf(abs, sizeof abs, "%s", data(u));
    uint32_t s = css_om_sheet_new(m, CSS_OM_O_IMPORT);
    m->sheets[s].parent = ps;
    m->sheets[s].import_rule = r;
    m->sheets[s].hoff = css_om_put(m, abs, strlen(abs));
    m->sheets[s].hlen = (uint32_t)strlen(abs);
    sh_page_url_v(vm, &doc);
    push(doc, 0);
    uint32_t res = co_url_resource(h->nt, abs);
    m->sheets[s].clean = co_clean(h->nt, res, data(doc), abs);
    if (res && h->nt->resource[res].outcome == NET_OUTCOME_OK) {
        amb_span b = h->nt->resource[res].body;
        m->sheets[s].soff = css_om_put(m, bytes_ptr(h->nt, b), b.len);
        m->sheets[s].slen = b.len;
    }
    /* its media list its own, empty (the rule's media are the rule's) */
    m->rules[r].sub = s;
    return co_sheet_obj(vm, s);
}
/* a frozen array of the words of a text that sep divides (its spaces passed over) */
static jv co_words(js_vm *vm, const vector<char> *t, char sep) {
    uint32_t arr = js_array_new(vm, 0);
    size_t i = 0;
    while (i < len(*t)) {
        while (i < len(*t) && ((*t)[i] == ' ' || (*t)[i] == sep)) i++;
        size_t e = i;
        while (e < len(*t) && (*t)[e] != sep) e++;
        if (e > i) js_array_push(vm, arr, sh_str(vm, data(*t) + i, e - i));
        i = e;
    }
    return idl_frozen(vm, arr);
}
/* a counter style's descriptor of a member: its name in CSS, 0 for none */
static const char *co_counter_name(uint32_t k) {
    switch (k) {
    case CSSCounterStyleRule_system: return "system";
    case CSSCounterStyleRule_symbols: return "symbols";
    case CSSCounterStyleRule_additiveSymbols: return "additive-symbols";
    case CSSCounterStyleRule_negative: return "negative";
    case CSSCounterStyleRule_prefix: return "prefix";
    case CSSCounterStyleRule_suffix: return "suffix";
    case CSSCounterStyleRule_range: return "range";
    case CSSCounterStyleRule_pad: return "pad";
    case CSSCounterStyleRule_speakAs: return "speak-as";
    case CSSCounterStyleRule_fallback: return "fallback";
    default: return 0;
    }
}
/* a member that is a descriptor of its rule's block */
static jv co_rule_desc(js_vm *vm, uint32_t k, uint32_t r) {
    vector<char> v;
    const char *counter = co_counter_name(k);
    if (counter) { co_desc(vm, r, CSS_OM_B_COUNTER, counter, &v); return co_str(vm, &v); }
    switch (k) {
    case CSSFontFeatureValuesRule_fontFamily: co_desc(vm, r, CSS_OM_B_PALETTE, "font-family", &v); return co_str(vm, &v);
    case CSSFontPaletteValuesRule_basePalette: co_desc(vm, r, CSS_OM_B_PALETTE, "base-palette", &v); return co_str(vm, &v);
    case CSSFontPaletteValuesRule_overrideColors: co_desc(vm, r, CSS_OM_B_PALETTE, "override-colors", &v); return co_str(vm, &v);
    case CSSViewTransitionRule_navigation: co_desc(vm, r, CSS_OM_B_VIEW, "navigation", &v); return co_str(vm, &v);
    case CSSViewTransitionRule_types: co_desc(vm, r, CSS_OM_B_VIEW, "types", &v); return co_words(vm, &v, ' ');
    case CSSPropertyRule_syntax:
        /* the syntax's string, its quotes off */
        co_desc(vm, r, CSS_OM_B_PROPERTY, "syntax", &v);
        return len(v) >= 2 && v[0] == '"' ? sh_str(vm, data(v) + 1, len(v) - 2) : co_str(vm, &v);
    case CSSPropertyRule_inherits: return jv_bool(co_desc(vm, r, CSS_OM_B_PROPERTY, "inherits", &v) && len(v) == 4 && !memcmp(data(v), "true", 4));
    default: return co_desc(vm, r, CSS_OM_B_PROPERTY, "initial-value", &v) ? co_str(vm, &v) : JV_NULL;
    }
}
static jv co_rule_get(js_vm *vm, uint32_t k, uint32_t r) {
    css_om *m = &vm->host->om;
    css_om_rule x = m->rules[r];
    vector<char> t;
    switch (k) {
    case CSSRule_type: return jv_num(co_rule_type(x.kind));
    case CSSRule_cssText: css_om_rule_text(m, r, &t); return co_str(vm, &t);
    case CSSRule_parentRule: return x.parent ? co_rule_obj(vm, x.parent) : JV_NULL;
    case CSSRule_parentStyleSheet: return x.sheet ? co_sheet_obj(vm, x.sheet) : JV_NULL;
    case RuleGroup_cssRules: return co_rules_obj(vm, r, 1);
    case RuleStyle_style: return co_style_obj(vm, r);
    case CSSMediaRule_media: return co_media_obj(vm, r, x.kind == CSS_OM_IMPORT ? CM_IMPORT_RULE : CM_MEDIA_RULE);
    case RuleName_name: case CSSConditionRule_conditionText: case CSSStyleRule_selectorText: case CSSImportRule_href: case CSSKeyframeRule_keyText:
    case CSSNamespaceRule_prefix: return co_span(vm, x.aoff, x.alen);
    case CSSContainerRule_containerName: case CSSNamespaceRule_namespaceURI: return co_span(vm, x.boff, x.blen);
    case CSSContainerRule_containerQuery: return co_span(vm, x.coff, x.clen);
    case CSSScopeRule_start: return (x.flags & 1) ? co_span(vm, x.aoff, x.alen) : JV_NULL;
    case CSSScopeRule_end: return (x.flags & 2) ? co_span(vm, x.boff, x.blen) : JV_NULL;
    case CSSImportRule_layerName: return (x.flags & 1) ? co_span(vm, x.coff, x.clen) : JV_NULL;
    case CSSImportRule_supportsText: return (x.flags & 2) ? co_span(vm, x.doff, x.dlen) : JV_NULL;
    case CSSImportRule_styleSheet: return co_imported(vm, r);
    case CSSLayerStatementRule_nameList: css_om_span(m, x.aoff, x.alen, &t); return co_words(vm, &t, ',');
    case CSSKeyframesRule_length: return jv_num(css_om_count(m, 0, r));
    case CSSFontFeatureValuesRule_fontFamily: if (x.kind == CSS_OM_FONT_FEATURE_VALUES) return co_span(vm, x.aoff, x.alen); break;
    default: break;
    }
    return co_rule_desc(vm, k, r);
}
static jv co_media_get(js_vm *vm, uint32_t o) {
    vector<char> t;
    co_media_text(vm, vm->objs[o].a, vm->objs[o].b, &t);
    return co_str(vm, &t);
}
/* a list's length; its item at i, JV_UNDEF past its end (a keyframes rule's its rules) */
static uint32_t co_list_length(js_vm *vm, uint32_t o) {
    struct js_host *h = vm->host;
    css_om *m = &h->om;
    uint32_t kind = idl_kind(vm->objs[o].c), a = vm->objs[o].a, b = vm->objs[o].b;
    if (kind == HK_SHEETS) {
        vector<uint32_t> ss;
        co_tree_sheets(vm, a, &ss);
        return (uint32_t)len(ss);
    }
    if (kind == HK_RULE) return css_om_count(m, 0, a);
    if (kind == HK_RULES) {
        if (!b) co_parse(h, a);
        return b ? css_om_count(m, 0, a) : css_om_count(m, a, 0);
    }
    vector<char> t;
    co_media_text(vm, a, b, &t);
    return css_om_media_count(data(t), len(t));
}
static jv co_list_item(js_vm *vm, uint32_t o, uint32_t i) {
    css_om *m = &vm->host->om;
    uint32_t kind = idl_kind(vm->objs[o].c), a = vm->objs[o].a, b = vm->objs[o].b;
    if (kind == HK_SHEETS) {
        vector<uint32_t> ss;
        co_tree_sheets(vm, a, &ss);
        return i < len(ss) ? co_sheet_obj(vm, ss[i]) : JV_UNDEF;
    }
    if (kind == HK_RULE || kind == HK_RULES) {
        if (i >= co_list_length(vm, o)) return JV_UNDEF;
        return co_rule_obj(vm, kind == HK_RULE || b ? css_om_at(m, 0, a, i) : css_om_at(m, a, 0, i));
    }
    vector<char> t, q;
    co_media_text(vm, a, b, &t);
    if (i >= css_om_media_count(data(t), len(t))) return JV_UNDEF;
    css_om_media_item(data(t), len(t), i, &q);
    return co_str(vm, &q);
}
/* a tree's lists, an element's sheet: x the document, a shadow root, an element */
static jv co_node_get(js_vm *vm, uint32_t k, uint32_t x) {
    if (k == StyleTree_styleSheets) return co_host_obj(vm, HK_SHEETS, IDL_StyleSheetList, x, vm->host->d->node[x].gen);
    if (k == StyleTree_adoptedStyleSheets) return co_adopted(vm, x);
    uint32_t s = co_owned(vm, x);
    return s ? co_sheet_obj(vm, s) : JV_NULL;
}
jv script_cssom_get(js_vm *vm, uint32_t k, uint32_t o) {
    uint32_t a = vm->objs[o].a;
    switch (idl_kind(vm->objs[o].c)) {
    case HK_NODE: return co_node_get(vm, k, a);
    case HK_SHEET: return co_sheet_get(vm, k, a);
    case HK_RULE: return co_rule_get(vm, k, a);
    case HK_STYLE: case HK_DECL: case HK_COMPUTED: return co_decl_get(vm, k, o);
    case HK_MEDIA: if (k == MediaList_mediaText) return co_media_get(vm, o); break;
    default: break;
    }
    return jv_num(co_list_length(vm, o));
}

/* adoptedStyleSheets given a sequence: any iterable object */
static void co_adopt(js_vm *vm, uint32_t root, jv v) {
    struct js_host *h = vm->host;
    if (!jv_is_obj(v)) { idl_throw(vm, "The provided value cannot be converted to a sequence."); return; }
    jv itf = js_get(vm, v, JS_KEY_ITERATOR);
    if (vm->throwing) return;
    if (!js_is_callable(vm, itf)) { idl_throw(vm, "The object must have a callable @@iterator property."); return; }
    /* the list and the iterator held among the roots while the page's iterator runs */
    uint32_t list = js_array_new(vm, 0);
    size_t mark = len(h->om.aux);
    push(h->om.aux, list);
    int ok = co_adopt_list(vm, v, list);
    resize(h->om.aux, mark);
    if (!ok) return;
    co_adopted(vm, root);
    size_t te = co_tree_entry(vm, root);
    uint32_t arr = h->om.trees[te + 4];
    js_array_set_length(vm, arr, 0);
    uint32_t n = vm->objs[list].b;
    for (uint32_t i = 0; i < n; i++) js_array_push(vm, arr, js_array_get(vm, list, i));
    co_adopted_mirror(vm, te);
}
static void co_rule_set(js_vm *vm, uint32_t k, uint32_t r, const vector<char> *t) {
    struct js_host *h = vm->host;
    css_om *m = &h->om;
    const char *counter = co_counter_name(k);
    int done = 0;
    if (counter) done = css_om_set_counter(m, r, counter, data(*t), len(*t));
    else if (k == CSSStyleRule_selectorText) done = css_om_set_selector(m, r, data(*t), len(*t));
    else if (k == RuleName_name && m->rules[r].kind == CSS_OM_KEYFRAMES) { css_om_set_name(m, r, data(*t), len(*t)); done = 1; }
    else if (k == RuleName_name && m->rules[r].kind == CSS_OM_COUNTER_STYLE) done = css_om_set_counter(m, r, "name", data(*t), len(*t));
    else if (k == CSSFontFeatureValuesRule_fontFamily) {
        m->rules[r].aoff = css_om_put(m, data(*t), len(*t));
        m->rules[r].alen = (uint32_t)len(*t);
        done = 1;
    } else if (k == CSSKeyframeRule_keyText) {
        done = css_om_set_keys(m, r, data(*t), len(*t));
        if (!done) {
            char msg[600];
            snprintf(msg, sizeof msg, "The key '%.*s' is invalid and cannot be parsed", (int)len(*t), data(*t));
            idl_throw_dom(vm, "SyntaxError", msg);
            return;
        }
    }
    if (done) co_rule_changed(h, r);
}
void script_cssom_set(js_vm *vm, uint32_t k, uint32_t o, jv v) {
    struct js_host *h = vm->host;
    uint32_t kind = idl_kind(vm->objs[o].c), a = vm->objs[o].a;
    vector<char> t, n;
    if (k == StyleTree_adoptedStyleSheets) { co_adopt(vm, a, v); return; }
    if (k == StyleSheet_disabled) {
        uint32_t f = (uint32_t)js_truthy(vm, v);
        if (h->om.sheets[a].disabled != f) { h->om.sheets[a].disabled = f; co_changed(h); }
        return;
    }
    if (k == CSSRule_cssText) return;
    /* a media list's text: media itself given a value too (PutForwards); a style's its text */
    if (k == StyleSheet_media || k == CSSMediaRule_media || k == MediaList_mediaText) {
        if (v != JV_NULL && !sh_utf8(vm, v, &t)) return;
        css_om_media_text(data(t), len(t), &n);
        uint32_t of = kind == HK_SHEET ? CM_SHEET : kind == HK_MEDIA ? vm->objs[o].b : h->om.rules[a].kind == CSS_OM_IMPORT ? CM_IMPORT_RULE : CM_MEDIA_RULE;
        co_media_set(vm, a, of, &n);
        return;
    }
    if (k == RuleStyle_style || k == CSSStyleDeclaration_cssText || k == CSSStyleDeclaration_cssFloat) {
        jv st = k == RuleStyle_style ? co_style_obj(vm, a) : jv_obj(o);
        if (k == CSSStyleDeclaration_cssFloat) append_range(n, "float", 5);
        if (jv_is_obj(st)) co_decl_set(vm, jv_idx(st), &n, v);
        return;
    }
    if (sh_utf8(vm, v, &t)) co_rule_set(vm, k, a, &t);
}

/* CSSStyleSheet's legacy addRule(selector, style, index) */
static jv co_add_rule(js_vm *vm, uint32_t s, uint32_t args, uint32_t argc) {
    struct js_host *h = vm->host;
    jv a0 = js_arg(vm, args, argc, 0), a1 = js_arg(vm, args, argc, 1), a2 = js_arg(vm, args, argc, 2);
    vector<char> sel, style, t;
    if (a0 == JV_UNDEF) co_cat(&sel, "undefined");
    else if (!sh_utf8(vm, a0, &sel)) return JV_HOLE;
    if (a1 == JV_UNDEF) co_cat(&style, "undefined");
    else if (!sh_utf8(vm, a1, &style)) return JV_HOLE;
    append_range(t, data(sel), len(sel));
    co_cat(&t, " { ");
    append_range(t, data(style), len(style));
    if (len(style)) push(t, ' ');
    push(t, '}');
    uint32_t index = 0;
    if (a2 != JV_UNDEF) index = co_u32(vm, a2);
    else {
        if (h->om.sheets[s].clean) co_parse(h, s);
        index = css_om_count(&h->om, s, 0);
    }
    if (vm->throwing) return JV_HOLE;
    return co_insert(vm, s, &t, index) == JV_HOLE ? JV_HOLE : jv_num(-1);
}
static jv co_sheet_call(js_vm *vm, uint32_t k, uint32_t s, uint32_t args, uint32_t argc) {
    css_om *m = &vm->host->om;
    jv a0 = js_arg(vm, args, argc, 0);
    vector<char> t;
    switch (k) {
    case CSSStyleSheet_insertRule: {
        if (!sh_utf8(vm, a0, &t)) return JV_HOLE;
        uint32_t index = argc >= 2 ? co_u32(vm, js_arg(vm, args, argc, 1)) : 0;
        return vm->throwing ? JV_HOLE : co_insert(vm, s, &t, index);
    }
    case CSSStyleSheet_deleteRule: case CSSStyleSheet_removeRule: {
        uint32_t index = argc >= 1 ? co_u32(vm, a0) : 0;
        return vm->throwing ? JV_HOLE : co_delete(vm, s, index);
    }
    case CSSStyleSheet_addRule: return co_add_rule(vm, s, args, argc);
    default: break;
    }
    if (m->sheets[s].origin != CSS_OM_O_CONSTRUCTED)
        return idl_throw_dom(vm, "NotAllowedError", k == CSSStyleSheet_replace ? "Can't call replace on non-constructed CSSStyleSheets." : "Can't call replaceSync on non-constructed CSSStyleSheets.");
    if (!co_replace(vm, s, a0)) return JV_HOLE;
    if (k == CSSStyleSheet_replaceSync) return JV_UNDEF;
    uint32_t p = js_promise_new(vm);
    js_promise_settle(vm, p, 0, co_sheet_obj(vm, s));
    return jv_obj(p);
}
static jv co_rule_call(js_vm *vm, uint32_t k, uint32_t r, uint32_t args, uint32_t argc) {
    struct js_host *h = vm->host;
    css_om *m = &h->om;
    jv a0 = js_arg(vm, args, argc, 0);
    vector<char> t;
    if (k == RuleGroup_deleteRule) {
        uint32_t index = co_u32(vm, a0);
        return vm->throwing ? JV_HOLE : co_group_delete(vm, r, index);
    }
    if (!sh_utf8(vm, a0, &t)) return JV_HOLE;
    if (k == RuleGroup_insertRule) {
        uint32_t index = argc >= 2 ? co_u32(vm, js_arg(vm, args, argc, 1)) : 0;
        return vm->throwing ? JV_HOLE : co_group_insert(vm, r, &t, index);
    }
    if (k == CSSKeyframesRule_appendRule) {
        uint32_t made;
        if (!css_om_insert(m, m->rules[r].sheet, r, 0, data(t), len(t), 0, &made)) co_rule_changed(h, r);
        return JV_UNDEF;
    }
    uint32_t key = css_om_find_key(m, r, data(t), len(t));
    if (k == CSSKeyframesRule_findRule) return key ? co_rule_obj(vm, key) : JV_NULL;
    if (key) {
        uint32_t i = 0;
        for (uint32_t c = m->rules[r].first; c && c != key; c = m->rules[c].next) i++;
        css_om_remove(m, 0, r, i);
        co_rule_changed(h, r);
    }
    return JV_UNDEF;
}
static jv co_media_call(js_vm *vm, uint32_t k, uint32_t o, jv a0) {
    if (k == MediaList_toString) return co_media_get(vm, o);
    vector<char> q, t, n;
    if (!sh_utf8(vm, a0, &q)) return JV_HOLE;
    co_media_text(vm, vm->objs[o].a, vm->objs[o].b, &t);
    if (k == MediaList_appendMedium) css_om_media_append(data(t), len(t), data(q), len(q), &n);
    else if (!css_om_media_delete(data(t), len(t), data(q), len(q), &n)) {
        char msg[600];
        snprintf(msg, sizeof msg, "Failed to delete '%.*s'.", (int)len(q), data(q));
        return idl_throw_dom(vm, "NotFoundError", msg);
    }
    co_media_set(vm, vm->objs[o].a, vm->objs[o].b, &n);
    return JV_UNDEF;
}
jv script_cssom_call(js_vm *vm, uint32_t k, uint32_t o, uint32_t args, uint32_t argc) {
    uint32_t kind = idl_kind(vm->objs[o].c);
    if (kind == HK_SHEET) return co_sheet_call(vm, k, vm->objs[o].a, args, argc);
    if (kind == HK_RULE) return co_rule_call(vm, k, vm->objs[o].a, args, argc);
    if (kind == HK_STYLE || kind == HK_DECL || kind == HK_COMPUTED) return co_decl_call(vm, k, o, args, argc);
    if (k != StyleSheetList_item) return co_media_call(vm, k, o, js_arg(vm, args, argc, 0));
    uint32_t i = co_u32(vm, js_arg(vm, args, argc, 0));
    if (vm->throwing) return JV_HOLE;
    jv v = co_list_item(vm, o, i);
    return v == JV_UNDEF ? JV_NULL : v;
}

/* the observable array's traps: target, key, value (set) or descriptor (define) */
jv script_cssom_native(js_vm *vm, uint32_t id, jv callee, jv thisv, uint32_t args, uint32_t argc) {
    (void)callee;
    (void)thisv;
    css_om *m = &vm->host->om;
    jv target = js_arg(vm, args, argc, 0), val = js_arg(vm, args, argc, 2);
    if (!jv_is_obj(target)) return JV_FALSE;
    uint32_t arr = jv_idx(target);
    size_t te = len(m->trees);
    for (size_t i = 0; i + 4 < len(m->trees); i += 5) if (m->trees[i + 4] == arr) te = i;
    if (te >= len(m->trees)) return JV_FALSE;
    int ok;
    uint32_t key = js_prop_key(vm, js_arg(vm, args, argc, 1), &ok), idx = 0;
    if (!ok) return JV_HOLE;
    int is_index = !js_key_is_sym(key) && js_atom_index(vm, key, &idx);
    uint32_t n = vm->objs[arr].b;
    if (id == NATIVE_adopted_delete) {
        if (!is_index) return jv_bool(js_delete(vm, arr, key));
        if (idx + 1 != n) return JV_FALSE;
        js_array_set_length(vm, arr, n - 1);
        co_adopted_mirror(vm, te);
        return JV_TRUE;
    }
    if (id == NATIVE_adopted_define) {
        if (!jv_is_obj(val)) return JV_FALSE;
        val = js_get(vm, val, A_VALUE);
        if (vm->throwing) return JV_HOLE;
    }
    if (!js_key_is_sym(key) && key == A_LENGTH) {
        /* WebIDL's set the length: a length past the list's refused */
        double num = js_to_number(vm, val);
        if (vm->throwing) return JV_HOLE;
        uint32_t nl = co_u32(vm, val);
        if (vm->throwing) return JV_HOLE;
        if ((double)nl != num) return js_throw_msg(vm, vm->range_error_proto, "Invalid array length");
        if (nl > n) return JV_FALSE;
        js_array_set_length(vm, arr, nl);
        co_adopted_mirror(vm, te);
        return JV_TRUE;
    }
    if (!is_index) {
        js_define(vm, arr, key, val, 0);
        return JV_TRUE;
    }
    /* WebIDL's set the indexed value: past the list's end refused, then the value converted */
    if (idx > n) return JV_FALSE;
    if (co_adoptable(vm, val)) return JV_HOLE;
    n = vm->objs[arr].b;
    if (idx > n) return JV_FALSE;
    if (idx == n) js_array_push(vm, arr, val);
    else js_array_set(vm, arr, idx, val);
    co_adopted_mirror(vm, te);
    return JV_TRUE;
}

/* ---- named and indexed properties (the facts' properties) ---- */

static int co_is_style(uint32_t kind) { return kind == HK_STYLE || kind == HK_DECL || kind == HK_COMPUTED; }
int script_cssom_own(js_vm *vm, uint32_t o, uint32_t key, uint32_t i, jv *v, uint32_t *flags) {
    int style = co_is_style(idl_kind(vm->objs[o].c));
    if (i != IDL_NAME) {
        jv r = style ? co_decl_item(vm, o, i) : co_list_item(vm, o, i);
        if (r == JV_UNDEF || vm->throwing) return 0;
        *v = r;
        *flags = JS_SHAPE_READONLY;
        return 1;
    }
    vector<char> prop, t;
    if (!style || !co_prop_name(vm, key, &prop) || !co_decl_value(vm, o, &prop, &t)) return 0;
    *v = co_str(vm, &t);
    *flags = 0;
    return 1;
}
/* the i-th name of a style's properties as a script writes it, into out: css_om_pdefs' names camel-cased, a prefixed
   one's first dash gone (webkitBoxFlex) */
static void co_js_name(uint32_t p, vector<char> *out) {
    char s[96];
    clear(*out);
    snprintf(s, sizeof s, "%s", css_om_prop_name(p));
    for (size_t i = s[0] == '-'; s[i]; i++) {
        int up = i > 1 && s[i - 1] == '-' && s[i] >= 'a' && s[i] <= 'z';
        if (s[i] != '-') push(*out, up ? (char)(s[i] - 32) : s[i]);
    }
}
/* a list's indexes; a style's too, then every property's name, in the names' order: the prefixed ones (first in
   css_om_prop's order) put among the others */
void script_cssom_names(js_vm *vm, uint32_t o, int enumerable, uint32_t arr) {
    (void)enumerable;
    int style = co_is_style(idl_kind(vm->objs[o].c));
    uint32_t n = style ? co_decl_length(vm, o) : co_list_length(vm, o);
    for (uint32_t i = 0; i < n; i++) js_array_push(vm, arr, jv_str(js_num_to_str(vm, (double)i)));
    if (!style) return;
    uint32_t a = 0, b = 0, end = 0;
    while (*css_om_prop_name(end)) end++;
    while (b < end && *css_om_prop_name(b) == '-') b++;
    uint32_t mid = b;
    vector<char> pa, pb;
    while (a < mid || b < end) {
        int first = b >= end;
        if (!first && a < mid) {
            co_js_name(a, &pa);
            co_js_name(b, &pb);
            size_t m = len(pa) < len(pb) ? len(pa) : len(pb);
            int c = memcmp(data(pa), data(pb), m);
            first = c < 0 || (c == 0 && len(pa) < len(pb));
        }
        co_js_name(first ? a++ : b++, &pa);
        js_array_push(vm, arr, jv_str(js_atom(vm, js_str_utf8(vm, data(pa), len(pa)))));
    }
}
int script_cssom_put(js_vm *vm, uint32_t o, uint32_t key, uint32_t i, jv v, int *handled) {
    vector<char> prop;
    if (i != IDL_NAME) { *handled = 1; return 2; }
    if (!co_is_style(idl_kind(vm->objs[o].c)) || !co_prop_name(vm, key, &prop)) return 1;
    *handled = 1;
    return co_decl_set(vm, o, &prop, v);
}
/* a property's name deleted does nothing; an index there is refused */
int script_cssom_delete(js_vm *vm, uint32_t o, uint32_t key, uint32_t i) {
    vector<char> prop;
    int style = co_is_style(idl_kind(vm->objs[o].c));
    if (i != IDL_NAME) return i >= (style ? co_decl_length(vm, o) : co_list_length(vm, o));
    return style && co_prop_name(vm, key, &prop) ? 1 : -1;
}

/* ---- the cascade told ---- */

void script_cssom_sync(struct js_host *h) {
    css_om *m = &h->om;
    if (!m->on) return;
    co_check(h);
    if (m->told == m->rev) return;
    m->told = m->rev;
    const dom_document *d = h->d;
    css_om_reg_clear(d);
    for (size_t s = 1; s < len(m->sheets); s++) {
        css_om_sheet x = m->sheets[s];
        if (!x.live || !x.owner || !(x.changed || x.disabled || x.media_set)) continue;
        uint32_t flags = (x.disabled ? CSS_OMR_DISABLED : 0) | (x.media_set ? CSS_OMR_MEDIA : 0) | (x.changed ? CSS_OMR_TEXT : 0);
        vector<char> med, t;
        css_om_span(m, x.moff, x.mlen, &med);
        if (x.changed) css_om_sheet_text(m, (uint32_t)s, &t);
        css_om_reg_owned(d, x.owner, x.ogen, flags, data(med), len(med), data(t), len(t));
    }
    for (size_t i = 0; i + 2 < len(m->adopted); i += 3) {
        uint32_t root = m->adopted[i], gen = m->adopted[i + 1], s = m->adopted[i + 2];
        if (root >= d->node_len || !d->node[root].live || d->node[root].gen != gen || s >= len(m->sheets)) continue;
        css_om_sheet x = m->sheets[s];
        vector<char> med, base, t;
        css_om_span(m, x.moff, x.mlen, &med);
        css_om_span(m, x.boff, x.blen, &base);
        css_om_sheet_text(m, s, &t);
        uint32_t flags = (x.disabled ? CSS_OMR_DISABLED : 0) | CSS_OMR_MEDIA | CSS_OMR_TEXT;
        css_om_reg_adopted(d, root, flags, data(med), len(med), data(base), len(base), data(t), len(t));
    }
}

/* ---- the collector's roots ---- */

void script_cssom_roots(js_vm *vm, vector<jv> *out) {
    struct js_host *h = vm->host;
    css_om *m = &h->om;
    for (size_t i = 0; i < len(m->protos); i++) push(*out, jv_obj(m->protos[i]));
    for (size_t i = 1; i < len(m->sheets); i++) {
        css_om_sheet s = m->sheets[i];
        if (s.obj) push(*out, jv_obj(s.obj));
        if (s.rules_obj) push(*out, jv_obj(s.rules_obj));
        if (s.media_obj) push(*out, jv_obj(s.media_obj));
    }
    for (size_t i = 1; i < len(m->rules); i++) {
        css_om_rule r = m->rules[i];
        if (r.obj) push(*out, jv_obj(r.obj));
        if (r.rules_obj) push(*out, jv_obj(r.rules_obj));
        if (r.media_obj) push(*out, jv_obj(r.media_obj));
        if (r.style_obj) push(*out, jv_obj(r.style_obj));
    }
    for (size_t i = 0; i + 4 < len(m->trees); i += 5)
        for (int k = 2; k < 5; k++) if (m->trees[i + (size_t)k]) push(*out, jv_obj(m->trees[i + (size_t)k]));
    /* what a native holds while the page's code runs (an adopted list being read) */
    for (size_t i = 0; i < len(m->aux); i++) if (m->aux[i]) push(*out, jv_obj(m->aux[i]));
    /* each living element's inline style; a destroyed element's record let go */
    const dom_document *d = h->d;
    for (size_t i = 0; i < len(m->inl); i++) {
        css_om_inline e = m->inl[i];
        if (!e.node) continue;
        if (e.node < d->node_len && d->node[e.node].live && d->node[e.node].gen == e.gen) {
            if (e.obj) push(*out, jv_obj(e.obj));
            continue;
        }
        m->inl[i].node = 0;
        m->inl[i].obj = 0;
        m->inl[i].block = 0;
        if (e.node < len(m->inl_at) && m->inl_at[e.node] == i + 1) m->inl_at[e.node] = 0;
    }
}
