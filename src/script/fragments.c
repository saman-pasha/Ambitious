/* src/script/fragments.c -- fragments (DOM 4.7) and a template's contents (HTML 4.12.3), nodes copied and brought from
   elsewhere (importNode, adoptNode), a node's root and its place beside another's (DOM 4.4).

   The contents of a document's templates belong to one further document, without a window (contracts/dom.pl,
   contents_document), made when a script first asks for any of them: nothing in them is fetched, runs or is made a custom
   element while it is there, nor is a clone of it until it comes into the page; importNode's copy is the page's, and is
   made one at once. */
#include <string.h>
#include <vector.pl>
#include <amb.pl>
#include "../js/js.h"
amb_interface(dom);
amb_interface(net);
amb_interface(script);
#include "../dom/dom.h"
#include "host.h"
#include "script.h"
#include "idl.h"
#include "idl/fragments.h"

int sh_utf8(js_vm *vm, jv v, vector<char> *out);

/* x's root: its last ancestor, or itself */
static uint32_t fg_root(const dom_document *d, uint32_t x) {
    while (d->node[x].parent) x = d->node[x].parent;
    return x;
}
int script_in_template(const dom_document *d, uint32_t x) {
    uint32_t r = fg_root(d, x);
    return d->node[r].kind == DOM_NODE_KIND_FRAGMENT && d->node[r].host && !script_shadow_host(d, r);
}
/* the node an argument is, "parameter N is not of type 'Node'" thrown for another value */
static uint32_t fg_arg(js_vm *vm, jv v, const char *what) {
    uint32_t x = sh_node(vm, v, 0);
    if (!x && !vm->throwing) idl_throw(vm, what);
    return x;
}

/* ---- a node's place ---- */

/* the bits compareDocumentPosition gives of b as seen from a (DOM 4.4) */
static uint32_t fg_place(const dom_document *d, uint32_t a, uint32_t b) {
    enum { DISCONNECTED = 1, PRECEDING = 2, FOLLOWING = 4, CONTAINS = 8, CONTAINED_BY = 16, SPECIFIC = 32 };
    if (a == b) return 0;
    vector<uint32_t> up, vp;
    for (uint32_t x = a; x; x = d->node[x].parent) push(up, x);
    for (uint32_t x = b; x; x = d->node[x].parent) push(vp, x);
    size_t i = len(up), j = len(vp);
    if (up[i - 1] != vp[j - 1]) return DISCONNECTED | SPECIFIC | (vp[j - 1] < up[i - 1] ? PRECEDING : FOLLOWING);
    while (i && j && up[i - 1] == vp[j - 1]) { i--; j--; }
    if (!i) return CONTAINED_BY | FOLLOWING;
    if (!j) return CONTAINS | PRECEDING;
    for (uint32_t x = up[i - 1]; x; x = d->node[x].next_sibling) if (x == vp[j - 1]) return FOLLOWING;
    return PRECEDING;
}
/* the same node but for what is in it, as isEqualNode has it */
static int fg_like(const dom_document *d, uint32_t a, uint32_t b) {
    if (a == b) return 1;
    if (d->node[a].kind != d->node[b].kind) return 0;
    dom_node_kind k = d->node[a].kind;
    if (k == DOM_NODE_KIND_TEXT || k == DOM_NODE_KIND_COMMENT) {
        amb_span s = d->node[a].data, t = d->node[b].data;
        return s.len == t.len && memcmp(text_ptr(d, s), text_ptr(d, t), s.len) == 0;
    }
    if (k != DOM_NODE_KIND_ELEMENT && k != DOM_NODE_KIND_DOCTYPE) return 1;
    amb_span p = d->node[a].public_id, q = d->node[b].public_id, u = d->node[a].system_id, v = d->node[b].system_id;
    if (d->node[a].name != d->node[b].name || d->node[a].ns != d->node[b].ns || p.len != q.len || u.len != v.len ||
        memcmp(text_ptr(d, p), text_ptr(d, q), p.len) || memcmp(text_ptr(d, u), text_ptr(d, v), u.len)) return 0;
    uint32_t n = 0, m = 0;
    for (uint32_t y = d->node[b].first_attr; y; y = d->attr[y].next) m++;
    for (uint32_t x = d->node[a].first_attr; x; x = d->attr[x].next, n++) {
        uint32_t y = d->node[b].first_attr;
        while (y && (d->attr[y].name != d->attr[x].name || d->attr[y].ns != d->attr[x].ns || d->attr[y].url != d->attr[x].url)) y = d->attr[y].next;
        if (!y || d->attr[y].value.len != d->attr[x].value.len ||
            memcmp(text_ptr(d, d->attr[y].value), text_ptr(d, d->attr[x].value), d->attr[x].value.len)) return 0;
    }
    return n == m;
}
/* the two trees walked together: the same node at each step, and as many children */
static int fg_equal(const dom_document *d, uint32_t a, uint32_t b) {
    uint32_t x = a, y = b;
    while (x && y) {
        if (!fg_like(d, x, y) || !d->node[x].first_child != !d->node[y].first_child) return 0;
        if (d->node[x].first_child) { x = d->node[x].first_child; y = d->node[y].first_child; continue; }
        while (x != a && y != b && !d->node[x].next_sibling && !d->node[y].next_sibling) { x = d->node[x].parent; y = d->node[y].parent; }
        if (x == a || y == b) return x == a && y == b;
        x = d->node[x].next_sibling;
        y = d->node[y].next_sibling;
    }
    return !x && !y;
}
/* the texts under x: an empty one goes, those beside each other become the first */
static void fg_normalize(dom_document *d, uint32_t x) {
    uint32_t c = sh_next_in(d, x, x);
    while (c) {
        if (d->node[c].kind != DOM_NODE_KIND_TEXT) { c = sh_next_in(d, c, x); continue; }
        uint32_t p = d->node[c].parent, n = d->node[c].next_sibling;
        if (!d->node[c].data.len) {
            uint32_t gone = c;
            c = sh_next_in(d, c, x);
            dom_remove_child(d, node_handle(d, p), node_handle(d, gone));
            continue;
        }
        vector<char> t;
        int more = 0;
        while (n && d->node[n].kind == DOM_NODE_KIND_TEXT) {
            uint32_t after = d->node[n].next_sibling;
            if (d->node[n].data.len) {
                if (!more) append_range(t, text_ptr(d, d->node[c].data), d->node[c].data.len);
                append_range(t, text_ptr(d, d->node[n].data), d->node[n].data.len);
                more = 1;
            }
            dom_remove_child(d, node_handle(d, p), node_handle(d, n));
            n = after;
        }
        if (more) dom_set_data(d, node_handle(d, c), data(t), len(t));
        c = sh_next_in(d, c, x);
    }
}

/* ---- the members (src/script/idl/fragments.pl) ---- */

static jv fg_root_of(js_vm *vm, uint32_t x, jv options) {
    const dom_document *d = vm->host->d;
    int composed = 0;
    if (!jv_is_nullish(options)) {
        if (!jv_is_obj(options)) return idl_throw(vm, "The provided value is not of type 'GetRootNodeOptions'.");
        jv c = js_get(vm, options, js_atom_ascii(vm, "composed"));
        if (vm->throwing) return JV_HOLE;
        composed = js_truthy(vm, c);
    }
    x = fg_root(d, x);
    while (composed && script_shadow_host(d, x)) x = fg_root(d, script_shadow_host(d, x));
    return sh_wrap(vm, x);
}
/* insertAdjacentElement and insertAdjacentText: where, of x, y goes; null, or nothing, where there is no parent for it */
static jv fg_adjacent(js_vm *vm, uint32_t m, uint32_t x, jv where, jv what) {
    dom_document *d = vm->host->d;
    static const char *const places[] = { "beforebegin", "afterbegin", "beforeend", "afterend" };
    vector<char> w, t;
    uint32_t y = 0;
    int text = m == Element_insertAdjacentText;
    if (!sh_utf8(vm, where, &w)) return JV_HOLE;
    if (text) { if (!sh_utf8(vm, what, &t)) return JV_HOLE; }
    else {
        y = sh_node(vm, what, 0);
        if (vm->throwing) return JV_HOLE;
        if (!y || !sh_is_elem(d, y)) return idl_throw(vm, "parameter 2 is not of type 'Element'.");
    }
    int k = 0;
    for (; k < 4; k++) {
        size_t n = strlen(places[k]), i = 0;
        if (len(w) != n) continue;
        while (i < n && (w[i] >= 'A' && w[i] <= 'Z' ? w[i] + 32 : w[i]) == places[k][i]) i++;
        if (i == n) break;
    }
    if (k == 4) {
        vector<char> e;
        append_range(e, "The value provided ('", 21);
        append_range(e, len(w) ? data(w) : "", len(w));
        append_range(e, "') is not one of 'beforeBegin', 'afterBegin', 'beforeEnd', or 'afterEnd'.", 74);
        return idl_throw_dom(vm, "SyntaxError", data(e));
    }
    uint32_t p = k == 0 || k == 3 ? d->node[x].parent : x;
    if (!p) return text ? JV_UNDEF : JV_NULL;
    if (text) { dom_node_h h = dom_create_text(d, len(t) ? data(t) : "", len(t)); y = h.index; }
    uint32_t at = k == 0 ? x : k == 1 ? d->node[x].first_child : k == 2 ? 0 : d->node[x].next_sibling;
    if (!script_insert(vm, p, y, at == y ? d->node[y].next_sibling : at)) return JV_HOLE;
    return text ? JV_UNDEF : sh_wrap(vm, y);
}
/* importNode's second argument: whether what is in the node comes too, true or { selfOnly: false } (an object says so unless
   it says otherwise) */
static int fg_deep(js_vm *vm, jv v) {
    if (!jv_is_obj(v)) return js_truthy(vm, v);
    jv s = js_get(vm, v, js_atom_ascii(vm, "selfOnly"));
    return !vm->throwing && !js_truthy(vm, s);
}
/* importNode and adoptNode of the document doc */
static jv fg_bring(js_vm *vm, uint32_t m, uint32_t doc, jv v, jv deep) {
    dom_document *d = vm->host->d;
    uint32_t x = fg_arg(vm, v, "parameter 1 is not of type 'Node'.");
    if (!x) return JV_HOLE;
    int in = m == Document_importNode;
    if (d->node[x].kind == DOM_NODE_KIND_DOCUMENT)
        return idl_throw_dom(vm, "NotSupportedError", in ? "The node provided is a document, which may not be imported." :
                                                           "The node provided is of type '#document', which may not be adopted.");
    if (script_shadow_host(d, x))
        return idl_throw_dom(vm, in ? "NotSupportedError" : "HierarchyRequestError",
                             in ? "The node provided is a shadow root, which may not be imported." : "The node provided is a shadow root, which may not be adopted.");
    if (in) {
        int all = fg_deep(vm, deep);
        return vm->throwing ? JV_HOLE : sh_wrap(vm, script_copy(vm, x, all, doc));
    }
    sh_detach(d, x);
    script_own(d, doc, x);
    return v;
}
/* the bits compareDocumentPosition gives of b as seen from a, one of them an Attr at least: it stands in its element
   before what is in it, one attribute after another in their list's order */
static uint32_t fg_place_attr(js_vm *vm, jv a, jv b) {
    enum { DISCONNECTED = 1, PRECEDING = 2, FOLLOWING = 4, CONTAINS = 8, CONTAINED_BY = 16, SPECIFIC = 32 };
    uint32_t i = 0, j = 0, p = idl_is(vm, a, IDL_Attr), q = idl_is(vm, b, IDL_Attr);
    if (a == b) return 0;
    uint32_t x = p ? script_attr_of(vm, p, &i) : sh_node(vm, a, 0), y = q ? script_attr_of(vm, q, &j) : sh_node(vm, b, 0);
    if (!x || !y) return DISCONNECTED | SPECIFIC | (jv_idx(b) < jv_idx(a) ? PRECEDING : FOLLOWING);
    if (x == y) return p && q ? SPECIFIC | (j < i ? PRECEDING : FOLLOWING) : p ? CONTAINS | PRECEDING : CONTAINED_BY | FOLLOWING;
    uint32_t at = fg_place(vm->host->d, x, y);
    /* what is in the one's element is not in its attribute, nor in what the other's is of */
    if (p && (at & CONTAINED_BY)) return FOLLOWING;
    return q && (at & CONTAINS) ? PRECEDING : at;
}
/* an Attr's (src/script/attrs.c): a node with no tree */
static jv fg_attr_call(js_vm *vm, uint32_t m, uint32_t o, jv a0) {
    if (m == Node_getRootNode) return jv_obj(o);
    if (m == Node_normalize) return JV_UNDEF;
    if (m != Node_compareDocumentPosition && jv_is_nullish(a0)) return JV_FALSE;
    if (!idl_is(vm, a0, IDL_Node)) return idl_throw(vm, "parameter 1 is not of type 'Node'.");
    if (m == Node_isSameNode) return jv_bool(a0 == jv_obj(o));
    if (m == Node_isEqualNode) return jv_bool(script_attr_equal(vm, o, a0));
    return jv_num(fg_place_attr(vm, jv_obj(o), a0));
}
jv script_fragments_get(js_vm *vm, uint32_t m, uint32_t o) {
    (void)m;
    dom_document *d = vm->host->d;
    uint32_t x = sh_node(vm, jv_obj(o), 1);
    if (!x) return JV_HOLE;
    dom_contents_document(d, node_handle(d, dom_document_of(d, x)));
    return sh_wrap(vm, d->node[x].content);
}
jv script_fragments_new(js_vm *vm, uint32_t m, uint32_t iface, uint32_t args, uint32_t argc, jv newt) {
    (void)m; (void)iface; (void)args; (void)argc; (void)newt;
    dom_node_h h = dom_create_fragment(vm->host->d);
    return sh_wrap(vm, h.index);
}
jv script_fragments_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    dom_document *d = vm->host->d;
    jv a0 = js_arg(vm, args, argc, 0), a1 = js_arg(vm, args, argc, 1);
    if (idl_kind(vm->objs[o].c) == HK_ATTR) return fg_attr_call(vm, m, o, a0);
    uint32_t x = sh_node(vm, jv_obj(o), 1), y;
    if (!x) return JV_HOLE;
    switch (m) {
    case Document_createDocumentFragment: { dom_node_h f = dom_create_fragment(d); return sh_wrap(vm, script_own(d, x, f.index)); }
    case Document_importNode: case Document_adoptNode: return fg_bring(vm, m, x, a0, a1);
    case Element_insertAdjacentElement: case Element_insertAdjacentText: return fg_adjacent(vm, m, x, a0, a1);
    case Node_getRootNode: return fg_root_of(vm, x, a0);
    case Node_normalize: fg_normalize(d, x); return JV_UNDEF;
    default: break;
    }
    if (m != Node_compareDocumentPosition && jv_is_nullish(a0)) return JV_FALSE;
    if (idl_is(vm, a0, IDL_Attr)) return m == Node_compareDocumentPosition ? jv_num(fg_place_attr(vm, jv_obj(o), a0)) : JV_FALSE;
    y = fg_arg(vm, a0, "parameter 1 is not of type 'Node'.");
    if (!y) return JV_HOLE;
    if (m == Node_isSameNode) return jv_bool(x == y);
    if (m == Node_isEqualNode) return jv_bool(fg_equal(d, x, y));
    return jv_num(fg_place(d, x, y));
}
