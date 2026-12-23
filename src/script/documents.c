/* src/script/documents.c -- the documents a page's scripts make beside its own (DOM 4.5.1, HTML 8.5): createHTMLDocument's,
   createDocument's, new Document()'s, DOMParser's, a document's clone, the one a template's contents belong to; and the
   members of any document that no other unit has.

   A further document is a document node of the page's own store (contracts/dom.pl, create_document), its nodes known as its:
   the operations, collections, selectors and events that serve the page serve it too. What it has not is a window. Nothing
   in it is fetched, laid out, drawn or run, and the members that tell of a window say there is none. Each of those is
   answered by its own unit as if the page's document were the only one; for another's, the table (src/script/idl.c) asks
   here first, by the member's name (script_document_get, _set, _call): what is not answered here is the same for all.

   Its content type says what it is: an HTML document (text/html), or an XML one, whose names keep their case and whose
   createElement makes elements of no namespace, but in XHTML. XML's own syntax is neither read nor written yet
   (docs/limitations.md): DOMParser refuses its types.

   document.write into one: all that was written since it was opened is kept on its wrapper and parsed anew with each
   write, as the page's is, so that a tag one write opens another may close; a node an earlier write made is another
   after the next. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <vector.pl>
#include <amb.pl>
#include "../net/url.h"
#include "../js/js.h"
amb_interface(dom);
amb_interface(html);
amb_interface(net);
amb_interface(script);
#include "../dom/dom.h"
#include "../html/encoding.h"
#include "../html/tokenizer.h"
#include "host.h"
#include "script.h"
#include "idl.h"
#include "idl/documents.h"

int sh_utf8(js_vm *vm, jv v, vector<char> *out);
int script_ns_arg(js_vm *vm, jv v, vector<char> *out);
int script_ns_extract(js_vm *vm, const vector<char> *url, const vector<char> *q, int attr, int words, size_t *local);
uint32_t script_make_named(js_vm *vm, const vector<char> *url, const vector<char> *q, size_t local);
void script_url_part(const char *u, size_t n, int part, vector<char> *out);
void sh_page_url_v(js_vm *vm, vector<char> *out);

/* ---- a node's document ---- */

uint32_t script_own(dom_document *d, uint32_t doc, uint32_t x) {
    if (x && dom_document_of(d, x) != doc) dom_adopt(d, node_handle(d, doc), node_handle(d, x));
    return x;
}
uint32_t script_root_document(const dom_document *d, uint32_t x) {
    while (x) {
        uint32_t p = d->node[x].parent ? d->node[x].parent : dom_is_shadow_root(d, x) ? d->node[x].host : 0;
        if (!p) break;
        x = p;
    }
    return x && d->node[x].kind == DOM_NODE_KIND_DOCUMENT ? x : 0;
}

/* ---- what a document has: its head and body, its title (HTML 3.1.3 to 3.1.5) ---- */

/* its html element: its root element, when it is one */
static uint32_t sd_html_of(const dom_document *d, uint32_t doc) {
    uint32_t root = sh_elem_child(d, doc, 0);
    return root && sh_named(d, root, "html") ? root : 0;
}
uint32_t script_document_part(const dom_document *d, uint32_t doc, int body) {
    uint32_t html = sd_html_of(d, doc);
    for (uint32_t c = html ? d->node[html].first_child : 0; c; c = d->node[c].next_sibling)
        if (body ? sh_named(d, c, "body") || sh_named(d, c, "frameset") : sh_named(d, c, "head")) return c;
    return 0;
}
/* the title element: the first of HTML's in tree order, 0 for none */
static uint32_t sd_title_of(const dom_document *d, uint32_t doc) {
    uint32_t nm = names_find(d, "title", 5);
    for (uint32_t x = nm ? sh_next_in(d, doc, doc) : 0; x; x = sh_next_in(d, x, doc))
        if (d->node[x].name == nm && sh_named(d, x, "title")) return x;
    return 0;
}
jv script_document_title(js_vm *vm, uint32_t doc) {
    const dom_document *d = vm->host->d;
    uint32_t t = sd_title_of(d, doc);
    vector<char> s, out;
    for (uint32_t c = t ? d->node[t].first_child : 0; c; c = d->node[c].next_sibling)
        if (d->node[c].kind == DOM_NODE_KIND_TEXT) append_range(s, text_ptr(d, d->node[c].data), d->node[c].data.len);
    /* its white space at both ends gone, any other run of it one space */
    int gap = 0;
    for (size_t i = 0; i < len(s); i++) {
        if (sh_ws(s[i])) { gap = len(out) != 0; continue; }
        if (gap) push(out, ' ');
        gap = 0;
        push(out, s[i]);
    }
    return sh_str(vm, len(out) ? data(out) : "", len(out));
}
void script_document_set_title(js_vm *vm, uint32_t doc, jv v) {
    dom_document *d = vm->host->d;
    uint32_t s = js_to_string(vm, v);
    if (!s) return;
    uint32_t t = sd_title_of(d, doc);
    if (!t) {
        uint32_t head = script_document_part(d, doc, 0);
        if (!head) return;
        dom_node_h e = dom_create_element(d, "title", 5);
        dom_append_child(d, node_handle(d, head), e);
        t = e.index;
    }
    sh_text_put(vm, t, jv_str(s), 0);
}
void script_document_set_body(js_vm *vm, uint32_t doc, jv v) {
    dom_document *d = vm->host->d;
    uint32_t x = v == JV_NULL ? 0 : idl_is(vm, v, IDL_HTMLElement) ? sh_node(vm, v, 0) : 0;
    if (vm->throwing) return;
    if (!x && !jv_is_nullish(v)) { idl_throw(vm, "Failed to convert value to 'HTMLElement'."); return; }
    if (!x) { idl_throw_dom(vm, "HierarchyRequestError", "The 1st argument provided is either null, or an invalid HTMLElement object."); return; }
    if (!sh_named(d, x, "body") && !sh_named(d, x, "frameset")) {
        char m[200];
        size_t n = names_len(d, d->node[x].name), i = 0;
        char up[80];
        for (; i < n && i + 1 < sizeof up; i++) { char c = names_ptr(d, d->node[x].name)[i]; up[i] = c >= 'a' && c <= 'z' ? (char)(c - 32) : c; }
        up[i] = 0;
        snprintf(m, sizeof m, "The new body element is of type '%s'. It must be either a 'BODY' or 'FRAMESET' element.", up);
        idl_throw_dom(vm, "HierarchyRequestError", m);
        return;
    }
    uint32_t old = script_document_part(d, doc, 1), root = sh_elem_child(d, doc, 0);
    if (old == x) return;
    if (!old && !root) { idl_throw_dom(vm, "HierarchyRequestError", "No document element exists."); return; }
    uint32_t p = old ? d->node[old].parent : root, next = old ? d->node[old].next_sibling : 0;
    if (next == x) next = d->node[x].next_sibling;
    if (old) dom_remove_child(d, node_handle(d, p), node_handle(d, old));
    script_insert(vm, p, x, next);
}

/* ---- what a document takes (DOM 4.2.3, in Chromium's order and words) ---- */

static int sd_no(js_vm *vm, const char *what) { idl_throw_dom(vm, "HierarchyRequestError", what); return 0; }
int script_document_takes(js_vm *vm, uint32_t doc, const vector<uint32_t> *ns, uint32_t before, uint32_t old) {
    const dom_document *d = vm->host->d;
    if (old && len(*ns) == 1 && d->node[old].kind == d->node[(*ns)[0]].kind) return 1;
    /* what is there already, without the one that goes, and whether it is at the place or after it: a node that is moved
       counts as it stands (Document::CanAcceptChild) */
    uint32_t place = old ? old : before;
    int elems = 0, types = 0, elem_after = 0, type_after = 0, past = 0;
    for (uint32_t c = d->node[doc].first_child; c; c = d->node[c].next_sibling) {
        if (c == place) past = 1;
        if (c == old) continue;
        if (d->node[c].kind == DOM_NODE_KIND_ELEMENT) { elems++; elem_after = past; }
        if (d->node[c].kind == DOM_NODE_KIND_DOCTYPE) { types++; type_after = past; }
    }
    for (size_t i = 0; i < len(*ns); i++) {
        dom_node_kind ck = d->node[(*ns)[i]].kind;
        if (ck == DOM_NODE_KIND_TEXT) return sd_no(vm, "Nodes of type '#text' may not be inserted inside nodes of type '#document'.");
        if (ck == DOM_NODE_KIND_DOCUMENT) return sd_no(vm, "Nodes of type '#document' may not be inserted inside nodes of type '#document'.");
        if (ck == DOM_NODE_KIND_DOCTYPE) {
            if (elems && !elem_after) return sd_no(vm, "Can't insert a doctype after the root element.");
            if (++types > 1) return sd_no(vm, "Only one doctype on document allowed.");
        }
        if (ck == DOM_NODE_KIND_ELEMENT) {
            if (type_after) return sd_no(vm, "Can't insert an element before a doctype.");
            if (++elems > 1) return sd_no(vm, "Only one element on document allowed.");
        }
    }
    return 1;
}

/* ---- documents made ---- */

/* a new one of a content type, in a mode, at a URL: its node */
static uint32_t sd_new(js_vm *vm, const char *type, dom_document_mode mode, const char *url, size_t un) {
    dom_node_h h = dom_create_document(vm->host->d, mode, type, strlen(type), url, un);
    return h.index;
}
/* an HTML element of a name made the last child of parent */
static uint32_t sd_element(dom_document *d, uint32_t parent, const char *name) {
    dom_node_h e = dom_create_element(d, name, strlen(name));
    dom_append_child(d, node_handle(d, parent), e);
    return e.index;
}
/* a document's text made its nodes, in place of those it has, its mode the text's doctype's: none of its scripts ever runs,
   what a page without scripts shows (noscript) is there, a template that says it is a shadow root is a template */
static void sd_fill(js_vm *vm, uint32_t doc, const char *html, size_t n) {
    struct js_host *h = vm->host;
    dom_document *d = h->d;
    dom_document f;
    html_parser hp;
    dom_init(&f, 2);
    html_init(&hp, 2);
    int scripting = html_scripting_flag;
    html_set_scripting(0);
    html_set_shadows(0);
    html_parse(&hp, &f, html, n);
    html_set_shadows(1);
    html_set_scripting(scripting);
    script_empty(d, doc);
    dom_set_document_mode(d, node_handle(d, doc), f.node[1].mode);
    for (uint32_t c = f.node[1].first_child; c; c = f.node[c].next_sibling) {
        uint32_t y = script_import(d, &f, c, 1);
        if (!y) continue;
        script_never(h, y);
        dom_append_child(d, node_handle(d, doc), node_handle(d, y));
    }
}
/* createHTMLDocument(title): a doctype, html, its head with the title when it was given, its body */
static jv sd_html(js_vm *vm, jv title) {
    dom_document *d = vm->host->d;
    vector<char> t;
    if (title != JV_UNDEF && !sh_utf8(vm, title, &t)) return JV_HOLE;
    uint32_t doc = sd_new(vm, "text/html", DOM_DOCUMENT_MODE_NO_QUIRKS, "about:blank", 11);
    dom_node_h dt = dom_create_doctype(d, "html", 4, "", 0, "", 0, 0);
    dom_append_child(d, node_handle(d, doc), dt);
    uint32_t html = sd_element(d, doc, "html"), head = sd_element(d, html, "head");
    if (title != JV_UNDEF) {
        uint32_t e = sd_element(d, head, "title");
        if (len(t)) { dom_node_h x = dom_create_text(d, data(t), len(t)); dom_append_child(d, node_handle(d, e), x); }
    }
    sd_element(d, html, "body");
    return sh_wrap(vm, doc);
}
/* createDocumentType(name, publicId, systemId), the document doc's */
static jv sd_doctype(js_vm *vm, uint32_t doc, jv a0, jv a1, jv a2) {
    dom_document *d = vm->host->d;
    vector<char> n, p, s;
    if (!sh_utf8(vm, a0, &n) || !sh_utf8(vm, a1, &p) || !sh_utf8(vm, a2, &s)) return JV_HOLE;
    for (size_t i = 0; i < len(n); i++) {
        if (n[i] && n[i] != '>' && !sh_ws(n[i])) continue;
        vector<char> m;
        append_range(m, "The provided doctype name ('", 28);
        append_range(m, data(n), len(n));
        append_range(m, "') contains an invalid character.", 34);
        return idl_throw_dom(vm, "InvalidCharacterError", data(m));
    }
    dom_node_h h = dom_create_doctype(d, len(n) ? data(n) : "", len(n), len(p) ? data(p) : "", len(p), len(s) ? data(s) : "", len(s),
                                      (uint8_t)((len(p) ? 1 : 0) | (len(s) ? 2 : 0)));
    return sh_wrap(vm, script_own(d, doc, h.index));
}
/* createDocument(namespace, qualifiedName, doctype): an XML document, of XHTML's or SVG's type by its element's namespace */
static jv sd_xml(js_vm *vm, jv a0, jv a1, jv a2) {
    dom_document *d = vm->host->d;
    vector<char> url, q;
    size_t local = 0;
    if (!script_ns_arg(vm, a0, &url) || (a1 != JV_NULL && !sh_utf8(vm, a1, &q))) return JV_HOLE;
    uint32_t t = jv_is_nullish(a2) ? 0 : idl_is(vm, a2, IDL_DocumentType) ? sh_node(vm, a2, 0) : 0;
    if (vm->throwing) return JV_HOLE;
    if (!t && !jv_is_nullish(a2)) return idl_throw(vm, "parameter 3 is not of type 'DocumentType'.");
    if (len(q) && !script_ns_extract(vm, &url, &q, 0, 0, &local)) return JV_HOLE;
    static const char xhtml[] = "http://www.w3.org/1999/xhtml", svg[] = "http://www.w3.org/2000/svg";
    const char *type = "application/xml";
    if (len(url) == sizeof xhtml - 1 && memcmp(data(url), xhtml, sizeof xhtml - 1) == 0) type = "application/xhtml+xml";
    if (len(url) == sizeof svg - 1 && memcmp(data(url), svg, sizeof svg - 1) == 0) type = "image/svg+xml";
    uint32_t doc = sd_new(vm, type, DOM_DOCUMENT_MODE_NO_QUIRKS, "about:blank", 11);
    if (t) {
        sh_detach(d, t);
        dom_append_child(d, node_handle(d, doc), node_handle(d, t));
    }
    uint32_t e = len(q) ? script_make_named(vm, &url, &q, local) : 0;
    if (e) dom_append_child(d, node_handle(d, doc), node_handle(d, e));
    return sh_wrap(vm, doc);
}
/* parseFromString(text, type): the document at the page's URL */
static jv sd_parse(js_vm *vm, jv a0, jv a1) {
    static const char *const types[] = { "text/html", "text/xml", "application/xml", "application/xhtml+xml", "image/svg+xml" };
    vector<char> text, type, url;
    if (!sh_utf8(vm, a0, &text) || !sh_utf8(vm, a1, &type)) return JV_HOLE;
    size_t k = 0;
    while (k < 5 && !(len(type) == strlen(types[k]) && memcmp(data(type), types[k], len(type)) == 0)) k++;
    if (k == 5) {
        vector<char> m;
        append_range(m, "The provided value '", 20);
        append_range(m, len(type) ? data(type) : "", len(type));
        append_range(m, "' is not a valid enum value of type SupportedType.", 51);
        return idl_throw(vm, data(m));
    }
    if (k) return idl_throw_dom(vm, "NotSupportedError", "XML is not parsed yet.");
    sh_page_url_v(vm, &url);
    uint32_t doc = sd_new(vm, "text/html", DOM_DOCUMENT_MODE_NO_QUIRKS, len(url) ? data(url) : "", len(url));
    sd_fill(vm, doc, len(text) ? data(text) : "", len(text));
    return sh_wrap(vm, doc);
}

/* a document's content type: a further one's own; the page's as its server gave it, without its parameters */
static void sd_type(js_vm *vm, uint32_t x, vector<char> *out) {
    const struct js_host *h = vm->host;
    clear(*out);
    if (x != 1) append_range(*out, text_ptr(h->d, h->d->node[x].public_id), h->d->node[x].public_id.len);
    else if (h->page && h->page < h->nt->resource_len) {
        amb_span t = h->nt->resource[h->page].type;
        const char *p = text_ptr(h->nt, t);
        for (size_t i = 0; i < t.len && p[i] != ';' && !sh_ws(p[i]); i++) push(*out, p[i] >= 'A' && p[i] <= 'Z' ? (char)(p[i] + 32) : p[i]);
    }
    if (!len(*out)) append_range(*out, "text/html", 9);
}
uint32_t script_document_copy(js_vm *vm, uint32_t x, int deep) {
    dom_document *d = vm->host->d;
    vector<char> type, url;
    sd_type(vm, x, &type);
    if (x == 1) sh_page_url_v(vm, &url);
    else append_range(url, text_ptr(d, d->node[x].system_id), d->node[x].system_id.len);
    dom_node_h c = dom_create_document(d, d->node[x].mode, data(type), len(type), len(url) ? data(url) : "", len(url));
    if (!deep) return c.index;
    vector<uint32_t> ns;
    for (uint32_t y = d->node[x].first_child; y; y = d->node[y].next_sibling) push(ns, y);
    for (size_t i = 0; i < len(ns); i++) {
        uint32_t y = script_copy(vm, ns[i], 1, 0);
        if (!y) continue;
        script_never(vm->host, y);
        dom_append_child(d, c, node_handle(d, y));
    }
    return c.index;
}

/* ---- document.open, write and close into a further one ---- */

static jv sd_written(js_vm *vm, uint32_t o) { jv v = idl_field(vm, o, KEPT_written); return v == JV_HOLE ? JV_UNDEF : v; }
static int sd_only_html(js_vm *vm, uint32_t x, const char *name) {
    if (!dom_xml(vm->host->d, x)) return 1;
    char m[80];
    snprintf(m, sizeof m, "Only HTML documents support %s().", name);
    idl_throw_dom(vm, "InvalidStateError", m);
    return 0;
}
static void sd_open(js_vm *vm, uint32_t o, uint32_t x) {
    dom_document *d = vm->host->d;
    script_empty(d, x);
    dom_set_document_mode(d, node_handle(d, x), DOM_DOCUMENT_MODE_NO_QUIRKS);
    idl_set_field(vm, o, KEPT_written, jv_str(A_EMPTY));
}
static jv sd_write(js_vm *vm, uint32_t o, uint32_t x, uint32_t args, uint32_t argc, int line) {
    vector<char> text, t;
    if (sd_written(vm, o) == JV_UNDEF) sd_open(vm, o, x);
    js_str_to_utf8(vm, jv_idx(sd_written(vm, o)), &text);
    for (uint32_t i = 0; i < argc; i++) {
        if (!sh_utf8(vm, js_arg(vm, args, argc, i), &t)) return JV_HOLE;
        append_range(text, len(t) ? data(t) : "", len(t));
    }
    if (line) push(text, '\n');
    idl_set_field(vm, o, KEPT_written, sh_str(vm, len(text) ? data(text) : "", len(text)));
    sd_fill(vm, x, len(text) ? data(text) : "", len(text));
    return JV_UNDEF;
}

/* ---- the members that differ in a further document, by their names ---- */

static const char *sd_name(uint32_t row) { return IDL_NAMES + IDL_NAME_AT[IDL_ROWS[row].name]; }
enum { SD_NONE, SD_NULL, SD_FALSE, SD_TRUE, SD_EMPTY, SD_UTF8, SD_HIDDEN, SD_URL, SD_MODE, SD_READY, SD_ACTIVE, SD_LIST, SD_OPEN, SD_WRITE, SD_LINE, SD_CLOSE };
typedef struct sd_word { const char *name; int what; } sd_word;
static int sd_find(const sd_word *w, size_t n, const char *name) {
    for (size_t i = 0; i < n; i++) if (w[i].name[0] == name[0] && strcmp(w[i].name, name) == 0) return w[i].what;
    return SD_NONE;
}
static jv sd_plain(js_vm *vm, int what) {
    switch (what) {
    case SD_NULL: return JV_NULL;
    case SD_FALSE: return JV_FALSE;
    case SD_TRUE: return JV_TRUE;
    case SD_UTF8: return sh_cstr(vm, "UTF-8");
    case SD_HIDDEN: return sh_cstr(vm, "hidden");
    case SD_LIST: return jv_obj(js_array_new(vm, 0));
    default: return jv_str(A_EMPTY);
    }
}
int script_document_get(js_vm *vm, uint32_t row, uint32_t o, jv *v) {
    static const sd_word words[] = {
        { "defaultView", SD_NULL }, { "location", SD_NULL }, { "currentScript", SD_NULL }, { "readyState", SD_READY }, { "URL", SD_URL },
        { "documentURI", SD_URL }, { "compatMode", SD_MODE }, { "characterSet", SD_UTF8 }, { "charset", SD_UTF8 }, { "inputEncoding", SD_UTF8 },
        { "activeElement", SD_ACTIVE }, { "cookie", SD_EMPTY }, { "hidden", SD_TRUE }, { "webkitHidden", SD_TRUE }, { "visibilityState", SD_HIDDEN },
        { "webkitVisibilityState", SD_HIDDEN }, { "wasDiscarded", SD_FALSE }, { "prerendering", SD_FALSE }, { "fullscreenEnabled", SD_FALSE },
        { "webkitFullscreenEnabled", SD_FALSE }, { "pictureInPictureEnabled", SD_FALSE } };
    int what = sd_find(words, sizeof words / sizeof words[0], sd_name(row));
    if (what == SD_NONE) return 0;
    const dom_document *d = vm->host->d;
    uint32_t x = sh_node(vm, jv_obj(o), 1);
    if (!x) *v = JV_HOLE;
    else if (what == SD_READY) *v = sh_cstr(vm, sd_written(vm, o) == JV_UNDEF ? "complete" : "loading");
    else if (what == SD_URL) *v = sh_span(vm, d, d->node[x].system_id);
    else if (what == SD_MODE) *v = sh_cstr(vm, d->node[x].mode == DOM_DOCUMENT_MODE_QUIRKS ? "BackCompat" : "CSS1Compat");
    else if (what == SD_ACTIVE) *v = sh_wrap(vm, script_document_part(d, x, 1));
    else *v = sd_plain(vm, what);
    return 1;
}
int script_document_set(js_vm *vm, uint32_t row, uint32_t o, jv v) {
    const char *name = sd_name(row);
    (void)v;
    if (strcmp(name, "cookie") == 0) return 1;
    if (strcmp(name, "location") != 0) return 0;
    if (!sh_node(vm, jv_obj(o), 1)) return 1;
    js_throw_msg(vm, vm->type_error_proto, idl_iface_of(vm->objs[o].c) == IDL_HTMLDocument ?
                 "Failed to set the 'location' property on 'HTMLDocument': The attribute value is not an object" :
                 "Failed to set the 'location' property on 'Document': The attribute value is not an object");
    return 1;
}
int script_document_call(js_vm *vm, uint32_t row, uint32_t o, uint32_t args, uint32_t argc, jv *v) {
    static const sd_word words[] = {
        { "hasFocus", SD_FALSE }, { "open", SD_OPEN }, { "write", SD_WRITE }, { "writeln", SD_LINE }, { "close", SD_CLOSE }, { "getSelection", SD_NULL },
        { "elementFromPoint", SD_NULL }, { "elementsFromPoint", SD_LIST }, { "caretRangeFromPoint", SD_NULL }, { "caretPositionFromPoint", SD_NULL },
        { "execCommand", SD_FALSE }, { "queryCommandEnabled", SD_FALSE }, { "queryCommandIndeterm", SD_FALSE }, { "queryCommandState", SD_FALSE },
        { "queryCommandSupported", SD_FALSE }, { "queryCommandValue", SD_EMPTY }, { "getAnimations", SD_LIST } };
    int what = sd_find(words, sizeof words / sizeof words[0], sd_name(row));
    if (what == SD_NONE) return 0;
    uint32_t x = sh_node(vm, jv_obj(o), 1);
    if (!x || (what >= SD_OPEN && !sd_only_html(vm, x, what == SD_LINE ? "write" : sd_name(row)))) *v = JV_HOLE;
    else if (what == SD_OPEN) { sd_open(vm, o, x); *v = jv_obj(o); }
    else if (what == SD_WRITE || what == SD_LINE) *v = sd_write(vm, o, x, args, argc, what == SD_LINE);
    else if (what == SD_CLOSE) { if (sd_written(vm, o) != JV_UNDEF) idl_set_field(vm, o, KEPT_written, JV_UNDEF); *v = JV_UNDEF; }
    else *v = sd_plain(vm, what);
    return 1;
}

/* ---- the members (src/script/idl/documents.pl) ---- */

/* a time of day as lastModified writes it: MM/DD/YYYY hh:mm:ss, of ms since 1970 */
static jv sd_stamp(js_vm *vm, double ms) {
    double day = floor(ms / 86400000);
    long s = (long)floor((ms - day * 86400000) / 1000), z = (long)day + 719468;
    long era = (z >= 0 ? z : z - 146096) / 146097, doe = z - era * 146097;
    long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    long mo = mp < 10 ? mp + 3 : mp - 9, y = yoe + era * 400 + (mo <= 2);
    char t[64];
    snprintf(t, sizeof t, "%02ld/%02ld/%04ld %02ld:%02ld:%02ld", mo, doy - (153 * mp + 2) / 5 + 1, y, s / 3600, s / 60 % 60, s % 60);
    return sh_cstr(vm, t);
}
/* when the page changed last, as its server says (Last-Modified: Tue, 22 Dec 2026 10:20:30 GMT); else now */
static jv sd_modified(js_vm *vm, uint32_t x) {
    const struct js_host *h = vm->host;
    static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    amb_span hd = { 0, 0 };
    if (x == 1 && h->page && h->page < h->nt->resource_len) hd = h->nt->resource[h->page].head;
    const char *p = text_ptr(h->nt, hd);
    size_t at = 0, name, nn, value, vn;
    while (hd.len && script_line_next(p, hd.len, &at, &name, &nn, &value, &vn)) {
        if (nn != 13 || !sh_ci_eq(p + name, "last-modified", 13)) continue;
        char t[40], mon[4], out[64];
        int da = 0, y = 0, hh = 0, mi = 0, ss = 0;
        snprintf(t, sizeof t, "%.*s", (int)(vn < 39 ? vn : 39), p + value);
        const char *c = strchr(t, ',');
        if (!c || sscanf(c + 1, " %2d %3s %4d %2d:%2d:%2d", &da, mon, &y, &hh, &mi, &ss) != 6) continue;
        const char *m = strstr(months, mon);
        if (!m || (m - months) % 3) continue;
        snprintf(out, sizeof out, "%02d/%02d/%04d %02d:%02d:%02d", (int)(m - months) / 3 + 1, da, y, hh, mi, ss);
        return sh_cstr(vm, out);
    }
    return sd_stamp(vm, js_wall(vm));
}
/* the host of the page's URL */
static void sd_host(js_vm *vm, vector<char> *out) {
    vector<char> u;
    sh_page_url_v(vm, &u);
    script_url_part(len(u) ? data(u) : "", len(u), URL_HOSTNAME, out);
}
/* the html element's dir attribute, limited to its keywords */
static jv sd_dir(js_vm *vm, uint32_t x) {
    static const char *const known[] = { "ltr", "rtl", "auto" };
    const dom_document *d = vm->host->d;
    uint32_t html = sd_html_of(d, x), at = html ? sh_attr_z(d, html, "dir") : 0;
    amb_span v = { 0, 0 };
    if (at) v = d->attr[at].value;
    for (size_t i = 0; i < 3; i++) if (v.len == strlen(known[i]) && sh_ci_eq(text_ptr(d, v), known[i], v.len)) return sh_cstr(vm, known[i]);
    return jv_str(A_EMPTY);
}
/* a doctype's name and ids; what the implementation of a document gives is that document's */
static uint32_t sd_child(const dom_document *d, uint32_t x, dom_node_kind k) {
    uint32_t c = d->node[x].first_child;
    while (c && d->node[c].kind != k) c = d->node[c].next_sibling;
    return c;
}
jv script_documents_get(js_vm *vm, uint32_t m, uint32_t o) {
    const dom_document *d = vm->host->d;
    uint32_t x = sh_node(vm, jv_obj(o), 1);
    vector<char> t;
    if (!x) return JV_HOLE;
    switch (m) {
    case Document_implementation: {
        uint32_t i = idl_new(vm, IDL_DOMImplementation, 0);
        vm->objs[i].a = x;
        vm->objs[i].b = d->node[x].gen;
        return jv_obj(i);
    }
    case Document_doctype: return sh_wrap(vm, sd_child(d, x, DOM_NODE_KIND_DOCTYPE));
    case Document_contentType: sd_type(vm, x, &t); return sh_str(vm, data(t), len(t));
    case Document_lastModified: return sd_modified(vm, x);
    case Document_domain:
        if (x == 1) sd_host(vm, &t);
        return sh_str(vm, len(t) ? data(t) : "", len(t));
    case Document_dir: return sd_dir(vm, x);
    case Document_designMode: return sh_cstr(vm, idl_field(vm, o, KEPT_design) == JV_TRUE ? "on" : "off");
    case Document_scrollingElement: return sh_wrap(vm, dom_quirks(d, x) ? script_document_part(d, x, 1) : sh_elem_child(d, x, 0));
    case Document_xmlEncoding: return JV_NULL;
    case Document_xmlVersion: return dom_xml(d, x) ? sh_cstr(vm, "1.0") : JV_NULL;
    case Document_xmlStandalone: return jv_bool(idl_field(vm, o, KEPT_standalone) == JV_TRUE);
    case DocumentType_name: return sh_name(vm, d, d->node[x].name);
    case DocumentType_publicId: return sh_span(vm, d, d->node[x].public_id);
    case DocumentType_systemId: return sh_span(vm, d, d->node[x].system_id);
    default: return jv_str(A_EMPTY);      /* referrer: what the page came from is not kept yet */
    }
}
/* document.domain = v: what is no suffix of the page's host is refused; what is one changes nothing, as the origin it would
   change is its own agent's in Chromium */
static void sd_set_domain(js_vm *vm, uint32_t x, const vector<char> *v) {
    vector<char> host, m;
    if (x != 1) { idl_throw_dom(vm, "SecurityError", "A browsing context is required to set a domain."); return; }
    if (!len(*v)) { idl_throw_dom(vm, "SecurityError", "'' is an empty domain."); return; }
    sd_host(vm, &host);
    size_t n = len(*v), k = len(host);
    if (n <= k && sh_ci_eq(data(host) + (k - n), data(*v), n) && (n == k || host[k - n - 1] == '.')) return;
    push(m, '\'');
    append_range(m, data(*v), n);
    append_range(m, "' is not a suffix of '", 22);
    append_range(m, k ? data(host) : "", k);
    append_range(m, "'.", 3);
    idl_throw_dom(vm, "SecurityError", data(m));
}
void script_documents_set(js_vm *vm, uint32_t m, uint32_t o, jv v) {
    dom_document *d = vm->host->d;
    uint32_t x = sh_node(vm, jv_obj(o), 1);
    vector<char> t;
    if (!x) return;
    if (m == Document_xmlStandalone) { if (dom_xml(d, x)) idl_set_field(vm, o, KEPT_standalone, jv_bool(js_truthy(vm, v))); return; }
    if (!sh_utf8(vm, v, &t)) return;
    if (m == Document_domain) sd_set_domain(vm, x, &t);
    else if (m == Document_dir) {
        uint32_t html = sd_html_of(d, x);
        if (html) dom_set_attribute(d, node_handle(d, html), "dir", 3, len(t) ? data(t) : "", len(t));
    } else if (m == Document_designMode) {
        int on = len(t) == 2 && sh_ci_eq(data(t), "on", 2), off = len(t) == 3 && sh_ci_eq(data(t), "off", 3);
        if (on || off) idl_set_field(vm, o, KEPT_design, jv_bool(on));
    } else if (m == Document_xmlVersion && dom_xml(d, x) && !(len(t) == 3 && memcmp(data(t), "1.0", 3) == 0)) {
        vector<char> e;
        append_range(e, "This document does not support the XML version '", 48);
        append_range(e, len(t) ? data(t) : "", len(t));
        append_range(e, "'.", 3);
        idl_throw_dom(vm, "NotSupportedError", data(e));
    }
}
jv script_documents_new(js_vm *vm, uint32_t m, uint32_t iface, uint32_t args, uint32_t argc, jv newt) {
    (void)iface; (void)newt;
    dom_document *d = vm->host->d;
    if (m == DOMParser_new) return jv_obj(idl_new(vm, IDL_DOMParser, 0));
    if (m == Text_new || m == Comment_new) {
        vector<char> t;
        if (js_arg(vm, args, argc, 0) != JV_UNDEF && !sh_utf8(vm, js_arg(vm, args, argc, 0), &t)) return JV_HOLE;
        const char *s = len(t) ? data(t) : "";
        dom_node_h n = m == Text_new ? dom_create_text(d, s, len(t)) : dom_create_comment(d, s, len(t));
        return sh_wrap(vm, n.index);
    }
    /* new Document(): of XML, and of no kind of its own: its wrapper is made here, as the store does not tell it from createDocument's */
    uint32_t x = sd_new(vm, "application/xml", DOM_DOCUMENT_MODE_NO_QUIRKS, "about:blank", 11), o = idl_new(vm, IDL_Document, HK_NODE);
    vm->objs[o].a = x;
    vm->objs[o].b = d->node[x].gen;
    if (x >= len(vm->wrappers)) resize(vm->wrappers, (size_t)d->node_len + 64, 0u);
    vm->wrappers[x] = o;
    return jv_obj(o);
}
jv script_documents_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    const dom_document *d = vm->host->d;
    jv a0 = js_arg(vm, args, argc, 0), a1 = js_arg(vm, args, argc, 1), a2 = js_arg(vm, args, argc, 2);
    if (m == DOMParser_parseFromString) return sd_parse(vm, a0, a1);
    if (m == DOMImplementation_hasFeature) return JV_TRUE;
    if (m == DOMImplementation_createHTMLDocument) return sd_html(vm, a0);
    if (m == DOMImplementation_createDocument) return sd_xml(vm, a0, a1, a2);
    /* the implementation's document, the page's when it is gone */
    uint32_t x = vm->objs[o].a;
    if (x >= d->node_len || !d->node[x].live || d->node[x].gen != vm->objs[o].b) x = 1;
    return sd_doctype(vm, x, a0, a1, a2);
}
