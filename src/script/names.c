/* src/script/names.c -- names and namespaces as the DOM has them for scripts (DOM 4.5, 4.9): an element
   made by createElementNS in any namespace, its namespaceURI, prefix and qualified name; its attributes
   by namespace and local name; what is a name, and Chromium's words for what is none.

   The store knows HTML's, SVG's and MathML's namespaces, and XLink's, XML's and XMLNS's for attributes;
   any other, and none, is DOM_NAMESPACE_OTHER with its URL beside it (contracts/dom.pl). What a page
   draws is by those three: an SVG element made here is what the parser would have made of it.

   An element of HTML's namespace in an HTML document has its attributes by their names lower-cased, any other
   by the names as given (viewBox): script_name_fold is what every method that takes a name begins with. */
#include <stdio.h>
#include <string.h>
#include <vector.pl>
#include <amb.pl>
#include "../js/js.h"
amb_interface(dom);
amb_interface(net);
amb_interface(script);
#include "../dom/dom.h"
#include "../html/forms.h"
#include "host.h"
#include "script.h"
#include "idl.h"
#include "idl/names.h"

int sh_utf8(js_vm *vm, jv v, vector<char> *out);
void script_qname(const dom_document *d, uint32_t x, vector<char> *out);
void script_name_fold(const dom_document *d, uint32_t x, vector<char> *nm);
int script_attr_name_ok(js_vm *vm, const vector<char> *nm);
int script_tag_name_ok(js_vm *vm, const vector<char> *nm);
int script_attr_local_ok(js_vm *vm, const vector<char> *nm);
int script_ns_arg(js_vm *vm, jv v, vector<char> *out);
uint32_t script_ns_of_attr(const vector<char> *url);
int script_ns_extract(js_vm *vm, const vector<char> *url, const vector<char> *q, int attr, int words, size_t *local);
uint32_t script_make_named(js_vm *vm, const vector<char> *url, const vector<char> *q, size_t local);

static const char *const sn_elem_urls[] = { "http://www.w3.org/1999/xhtml", "http://www.w3.org/2000/svg", "http://www.w3.org/1998/Math/MathML" };
static const char *const sn_attr_urls[] = { "", "http://www.w3.org/1999/xlink", "http://www.w3.org/XML/1998/namespace", "http://www.w3.org/2000/xmlns/" };

static int sn_eq(const char *p, size_t n, const char *z) { return n == strlen(z) && memcmp(p, z, n) == 0; }

/* ---- an element's names ---- */

/* its qualified name: the prefix createElementNS gave it, a colon and its local name; else its local name */
void script_qname(const dom_document *d, uint32_t x, vector<char> *out) {
    amb_span p = d->node[x].public_id;
    if (d->node[x].kind == DOM_NODE_KIND_ELEMENT && p.len) {
        append_range(*out, text_ptr(d, p), p.len);
        push(*out, ':');
    }
    append_range(*out, names_ptr(d, d->node[x].name), names_len(d, d->node[x].name));
}
/* its namespace's URL, null for none */
static jv sn_ns_url(js_vm *vm, const dom_document *d, uint32_t x) {
    if (d->node[x].ns != DOM_NAMESPACE_OTHER) return sh_cstr(vm, sn_elem_urls[d->node[x].ns]);
    return d->node[x].system_id.len ? sh_span(vm, d, d->node[x].system_id) : JV_NULL;
}
static jv sn_prefix(js_vm *vm, const dom_document *d, uint32_t x) {
    return d->node[x].public_id.len ? sh_span(vm, d, d->node[x].public_id) : JV_NULL;
}

/* ---- what is a name (DOM 1.4) ---- */

/* the first byte of a name that may not be in it (len when there is none): white space, NUL, / and >, and = in an
   attribute's; an element's local name whose first letter is none of ASCII's has letters, digits, - . : _ and what
   is beyond ASCII alone, and begins with : or _ or that */
static size_t sn_bad(const char *p, size_t n, int attr, int elem) {
    int strict = elem && n && !((p[0] >= 'a' && p[0] <= 'z') || (p[0] >= 'A' && p[0] <= 'Z'));
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)p[i];
        if (c == 0 || c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '/' || c == '>' || (attr && c == '=')) return i;
        if (!strict || c >= 0x80 || c == ':' || c == '_') continue;
        if (i == 0) return 0;
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.')) return i;
    }
    return n;
}
void script_name_fold(const dom_document *d, uint32_t x, vector<char> *nm) {
    if (d->node[x].ns != DOM_NAMESPACE_HTML || dom_xml(d, x)) return;
    for (size_t i = 0; i < len(*nm); i++) if ((*nm)[i] >= 'A' && (*nm)[i] <= 'Z') (*nm)[i] = (char)((*nm)[i] + 32);
}
/* a name refused: what comes before it, it, what comes after, as an InvalidCharacterError of the member that runs */
static int sn_no_name(js_vm *vm, const char *before, const vector<char> *nm, const char *after) {
    vector<char> m;
    append_range(m, before, strlen(before));
    append_range(m, data(*nm), len(*nm));
    append_range(m, after, strlen(after) + 1);
    idl_throw_dom(vm, "InvalidCharacterError", data(m));
    return 0;
}
/* an attribute's name as setAttribute and toggleAttribute take it, an element's as createElement does: 0 with the error
   thrown when it is none */
int script_attr_name_ok(js_vm *vm, const vector<char> *nm) {
    if (len(*nm) && sn_bad(data(*nm), len(*nm), 1, 0) == len(*nm)) return 1;
    return sn_no_name(vm, "'", nm, "' is not a valid attribute name.");
}
int script_tag_name_ok(js_vm *vm, const vector<char> *nm) {
    if (len(*nm) && sn_bad(data(*nm), len(*nm), 0, 1) == len(*nm)) return 1;
    return sn_no_name(vm, "The tag name provided ('", nm, "') is not a valid name.");
}

int script_attr_local_ok(js_vm *vm, const vector<char> *nm) {
    if (len(*nm) && sn_bad(data(*nm), len(*nm), 1, 0) == len(*nm)) return 1;
    return sn_no_name(vm, "The localName provided ('", nm, "') contains an invalid character.");
}

/* ---- a namespace and a qualified name, validated and taken apart (DOM 4.9, "validate and extract") ---- */

static int sn_refuse(js_vm *vm, const vector<char> *q, const char *what, const char *bad, size_t bn) {
    vector<char> m;
    append_range(m, "The qualified name provided ('", 30);
    append_range(m, data(*q), len(*q));
    append_range(m, "') ", 3);
    append_range(m, what, strlen(what));
    if (bn) { append_range(m, bad, bn); append_range(m, "'.", 2); }
    push(m, 0);
    idl_throw_dom(vm, "InvalidCharacterError", data(m));
    return 0;
}
/* 1 with where the local name begins (0: no prefix); 0 with the error thrown. attr: an attribute's name, words: Chromium's
   words for an attribute's namespace that is wrong */
int script_ns_extract(js_vm *vm, const vector<char> *url, const vector<char> *q, int attr, int words, size_t *local) {
    size_t n = len(*q), c = 0;
    const char *p = n ? data(*q) : "";
    *local = 0;
    if (!n) {
        idl_throw_dom(vm, "InvalidCharacterError", "The qualified name provided is empty.");
        return 0;
    }
    while (c < n && p[c] != ':') c++;
    if (c < n) {
        if (c == 0) return sn_refuse(vm, q, "has an empty namespace prefix.", "", 0);
        if (c + 1 == n) return sn_refuse(vm, q, "has an empty local name.", "", 0);
        *local = c + 1;
    }
    size_t bad = *local ? sn_bad(p, c, 0, 0) : 0, at = *local;
    if (!*local || bad == c) { bad = *local + sn_bad(p + *local, n - *local, attr, !attr); at = n; }
    else at = c;
    if (bad < at) {
        size_t bn = 1;
        while (bad + bn < n && ((unsigned char)p[bad + bn] & 0xC0) == 0x80) bn++;
        return sn_refuse(vm, q, "contains the invalid character '", p + bad, bn);
    }
    int xmlns = sn_eq(p, *local ? c : n, "xmlns"), xml = *local && sn_eq(p, c, "xml");
    int of_xmlns = sn_eq(data(*url), len(*url), sn_attr_urls[3]);
    if ((*local && !len(*url)) || (xml && !sn_eq(data(*url), len(*url), sn_attr_urls[2])) || xmlns != of_xmlns) {
        vector<char> m;
        if (!words) append_range(m, "The namespace URI provided (", 28);
        push(m, '\'');
        append_range(m, data(*url), len(*url));
        push(m, '\'');
        if (words) append_range(m, " is an invalid namespace for attributes.", 40);
        else {
            append_range(m, ") is not valid for the qualified name provided ('", 49);
            append_range(m, p, n);
            append_range(m, "').", 3);
        }
        push(m, 0);
        idl_throw_dom(vm, "NamespaceError", data(m));
        return 0;
    }
    return 1;
}
/* a namespace argument: null and undefined the empty text, as "" is */
int script_ns_arg(js_vm *vm, jv v, vector<char> *out) {
    clear(*out);
    push(*out, 0);
    pop(*out);
    return jv_is_nullish(v) || sh_utf8(vm, v, out);
}
uint32_t script_ns_of_attr(const vector<char> *url) {
    for (uint32_t k = 1; k < 4; k++) if (sn_eq(data(*url), len(*url), sn_attr_urls[k])) return k;
    return len(*url) ? DOM_ATTR_NAMESPACE_OTHER : DOM_ATTR_NAMESPACE_NULL;
}
/* an attribute's namespace's URL: null for none */
jv script_attr_ns_url(js_vm *vm, uint32_t ns, uint32_t url) {
    if (ns == DOM_ATTR_NAMESPACE_OTHER) return sh_name(vm, vm->host->d, url);
    return ns ? sh_cstr(vm, sn_attr_urls[ns]) : JV_NULL;
}

/* ---- an attribute set and taken away, with what follows from it: a form's state, a script that may run ---- */

/* by its namespace (another's by its URL) and its qualified name: 0 with the error thrown */
int script_attr_put(js_vm *vm, uint32_t x, uint32_t ns, const char *url, size_t un, const char *q, size_t qn, const char *v, size_t vn) {
    dom_document *d = vm->host->d;
    int kept = !ns && form_attr_matters(q, qn), had = 0;
    if (kept) had = dom_attribute_in(d, x, DOM_ATTR_NAMESPACE_NULL, "", 0, q, qn) != 0;
    dom_status st = dom_set_attribute_in(d, node_handle(d, x), (dom_attr_namespace)ns, url, ns == DOM_ATTR_NAMESPACE_OTHER ? un : 0, q, qn, v, vn);
    if (st != DOM_OK) { sh_status(vm, st); return 0; }
    if (kept) form_attr_changed(d, x, q, qn, had);
    if (!ns && qn == 3 && memcmp(q, "src", 3) == 0) sh_script_changed(vm, x);
    return 1;
}
/* by its namespace and its local name, one x has */
void script_attr_take(js_vm *vm, uint32_t x, uint32_t ns, const char *url, size_t un, const char *local, size_t ln) {
    dom_document *d = vm->host->d;
    int kept = !ns && form_attr_matters(local, ln);
    dom_remove_attribute_in(d, node_handle(d, x), (dom_attr_namespace)ns, url, ns == DOM_ATTR_NAMESPACE_OTHER ? un : 0, local, ln);
    if (kept) form_attr_changed(d, x, local, ln, 1);
}

/* ---- the members (src/script/idl/names.pl) ---- */

/* the element of a namespace's URL and a qualified name whose local name begins at local (0: no prefix): 0 for none */
uint32_t script_make_named(js_vm *vm, const vector<char> *url, const vector<char> *q, size_t local) {
    dom_document *d = vm->host->d;
    uint32_t ns = DOM_NAMESPACE_OTHER;
    for (uint32_t k = 0; k < 3; k++) if (sn_eq(data(*url), len(*url), sn_elem_urls[k])) ns = k;
    dom_node_h h;
    if (ns != DOM_NAMESPACE_OTHER && !local) h = dom_create_element_ns(d, (dom_namespace)ns, data(*q), len(*q));
    else h = dom_create_element_named(d, (dom_namespace)ns, data(*url), ns == DOM_NAMESPACE_OTHER ? len(*url) : 0,
                                      data(*q), local ? local - 1 : 0, data(*q) + local, len(*q) - local);
    return h.index;
}
/* createElementNS of the document doc */
static jv sn_create(js_vm *vm, uint32_t doc, uint32_t args, uint32_t argc) {
    vector<char> url, q;
    size_t local;
    if (!script_ns_arg(vm, js_arg(vm, args, argc, 0), &url) || !sh_utf8(vm, js_arg(vm, args, argc, 1), &q)) return JV_HOLE;
    if (!script_ns_extract(vm, &url, &q, 0, 0, &local)) return JV_HOLE;
    if (doc == 1 && !local && sn_eq(data(url), len(url), sn_elem_urls[DOM_NAMESPACE_HTML])) {
        /* as createElement, the name's case kept: a custom element made by its constructor, an is value */
        uint32_t def = len(vm->host->cdefs) ? script_custom_def(vm, data(q), len(q)) : 0;
        if (def) return script_custom_create(vm, def);
        jv o = js_arg(vm, args, argc, 2);
        if (jv_is_obj(o)) {
            vector<char> is;
            jv v = js_get(vm, o, js_atom_ascii(vm, "is"));
            if (vm->throwing) return JV_HOLE;
            if (v != JV_UNDEF) {
                if (!sh_utf8(vm, v, &is)) return JV_HOLE;
                return script_custom_create_is(vm, data(q), len(q), data(is), len(is));
            }
        }
    }
    uint32_t x = script_make_named(vm, &url, &q, local);
    return x ? sh_wrap(vm, script_own(vm->host->d, doc, x)) : sh_status(vm, DOM_INVALID_NAME);
}
/* getAttributeNS, hasAttributeNS, removeAttributeNS and setAttributeNS of the element x */
static jv sn_attr(js_vm *vm, uint32_t m, uint32_t x, uint32_t args, uint32_t argc) {
    const dom_document *d = vm->host->d;
    vector<char> url, q, v;
    if (!script_ns_arg(vm, js_arg(vm, args, argc, 0), &url) || !sh_utf8(vm, js_arg(vm, args, argc, 1), &q)) return JV_HOLE;
    uint32_t ns = script_ns_of_attr(&url);
    if (m == Element_setAttributeNS) {
        size_t local;
        if (!sh_utf8(vm, js_arg(vm, args, argc, 2), &v)) return JV_HOLE;
        if (!script_ns_extract(vm, &url, &q, 1, 1, &local)) return JV_HOLE;
        return script_attr_put(vm, x, ns, data(url), len(url), data(q), len(q), len(v) ? data(v) : "", len(v)) ? JV_UNDEF : JV_HOLE;
    }
    const char *ln = len(q) ? data(q) : "";
    uint32_t at = dom_attribute_in(d, x, (dom_attr_namespace)ns, data(url), ns == DOM_ATTR_NAMESPACE_OTHER ? len(url) : 0, ln, len(q));
    if (m == Element_hasAttributeNS) return jv_bool(at != 0);
    if (m == Element_getAttributeNS) {
        return at ? sh_span(vm, d, d->attr[at].value) : JV_NULL;
    }
    if (at) script_attr_take(vm, x, ns, data(url), len(url), ln, len(q));
    return JV_UNDEF;
}

jv script_names_get(js_vm *vm, uint32_t m, uint32_t o) {
    uint32_t x = sh_node(vm, jv_obj(o), 1);
    if (!x) return JV_HOLE;
    return m == Element_prefix ? sn_prefix(vm, vm->host->d, x) : sn_ns_url(vm, vm->host->d, x);
}
jv script_names_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    uint32_t x = sh_node(vm, jv_obj(o), 1);
    if (!x) return JV_HOLE;
    return m == Document_createElementNS ? sn_create(vm, x, args, argc) : sn_attr(vm, m, x, args, argc);
}
