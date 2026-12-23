/* src/script/attrs.c -- an element's attributes as nodes (DOM 4.9.1, 4.9.2): attributes, a NamedNodeMap live over the
   store's list, and Attr, a node that is one of an element's attributes or nobody's.

   The store has no node for an attribute: an Attr is an object that names one, by its element, its namespace and its
   name (h->at_nodes), made when a script first asks for it and the same one from then on (its element's object holds
   those made, KEPT_nodes; each holds that object, KEPT_owner, so that both live while either does). Its value is the
   element's; one that is nobody's has its own, in its x slot. An attribute that goes, by whatever a script did, leaves
   its Attr with the value it had: the DOM's log says so, read (sa_sync) before any of this unit's answers. */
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
#include "idl/attrs.h"
#include "idl/nodes.h"

int sh_utf8(js_vm *vm, jv v, vector<char> *out);
void script_name_fold(const dom_document *d, uint32_t x, vector<char> *nm);
int script_ns_arg(js_vm *vm, jv v, vector<char> *out);
uint32_t script_ns_of_attr(const vector<char> *url);
int script_ns_extract(js_vm *vm, const vector<char> *url, const vector<char> *q, int attr, int words, size_t *local);
int script_attr_local_ok(js_vm *vm, const vector<char> *nm);

/* ---- the nodes made ---- */

/* a namespace in one number, as the DOM's details tell it: another's its URL's atom after the four's */
static uint32_t sa_code(uint32_t ns, uint32_t url) { return ns == DOM_ATTR_NAMESPACE_OTHER ? 4 + url : ns; }

/* the list of the nodes made of x's attributes, 0 for none; made when make is set */
static uint32_t sa_list(js_vm *vm, uint32_t x, int make) {
    const dom_document *d = vm->host->d;
    uint32_t w = x && x < len(vm->wrappers) ? vm->wrappers[x] : 0;
    if (!w || vm->objs[w].kind != JK_HOST || vm->objs[w].a != x || vm->objs[w].b != d->node[x].gen) {
        if (!make) return 0;
        w = jv_idx(sh_wrap(vm, x));
    }
    jv l = idl_field(vm, w, KEPT_nodes);
    if (l != JV_HOLE) return jv_idx(l);
    if (!make) return 0;
    uint32_t a = js_array_new(vm, 0);
    idl_set_field(vm, w, KEPT_nodes, jv_obj(a));
    return a;
}
static uint32_t sa_find(js_vm *vm, uint32_t x, uint32_t code, uint32_t name) {
    uint32_t l = sa_list(vm, x, 0), n = l ? vm->objs[l].b : 0;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t o = jv_idx(js_array_get(vm, l, i));
        sh_attr_node r = vm->host->at_nodes[vm->objs[o].a];
        if (r.name == name && sa_code(r.ns, r.url) == code) return o;
    }
    return 0;
}
static uint32_t sa_new(js_vm *vm, uint32_t ns, uint32_t url, uint32_t name) {
    struct js_host *h = vm->host;
    if (!h->at_on) {
        h->at_on = 1;
        dom_keep_details(h->d);
        h->at_pos = (uint32_t)h->d->mutation_len;
        sh_attr_node none = { 0, 0, 0, 0, 0 };
        push(h->at_nodes, none);
    }
    uint32_t o = idl_new(vm, IDL_Attr, HK_ATTR);
    sh_attr_node r = { 0, 0, ns, name, url };
    vm->objs[o].a = (uint32_t)len(h->at_nodes);
    vm->objs[o].x = jv_str(A_EMPTY);
    push(h->at_nodes, r);
    return o;
}
/* o, no element's, is the document doc's: the page's when nothing is kept */
static void sa_of(js_vm *vm, uint32_t o, uint32_t doc) {
    if (doc == 1 && idl_field(vm, o, KEPT_maker) == JV_HOLE) return;
    jv w = sh_wrap(vm, doc);
    idl_set_field(vm, o, KEPT_maker, w);
}
/* o is x's from now on */
static void sa_join(js_vm *vm, uint32_t o, uint32_t x) {
    sh_attr_node *r = data(vm->host->at_nodes) + vm->objs[o].a;
    r->elem = x;
    r->gen = vm->host->d->node[x].gen;
    uint32_t l = sa_list(vm, x, 1);
    js_array_push(vm, l, jv_obj(o));
    jv w = sh_wrap(vm, x);
    idl_set_field(vm, o, KEPT_owner, w);
}
/* o is its element's no more, and has the value it had */
static void sa_leave(js_vm *vm, uint32_t o, jv value) {
    uint32_t i = vm->objs[o].a, l = sa_list(vm, vm->host->at_nodes[i].elem, 0), n = l ? vm->objs[l].b : 0, k = 0;
    for (uint32_t j = 0; j < n; j++) {
        jv v = js_array_get(vm, l, j);
        if (v != jv_obj(o)) js_array_set(vm, l, k++, v);
    }
    if (l) js_array_set_length(vm, l, k);
    sa_of(vm, o, dom_document_of(vm->host->d, vm->host->at_nodes[i].elem));
    vm->host->at_nodes[i].elem = 0;
    vm->objs[o].x = value;
    idl_set_field(vm, o, KEPT_owner, JV_NULL);
}
/* the DOM's changes since the last look: the attributes that went */
static void sa_sync(js_vm *vm) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    if (!h->at_on) return;
    for (; h->at_pos < d->mutation_len; h->at_pos++) {
        dom_mutation e = d->mutation[h->at_pos];
        if (!dom_op_unsets(e.op) || !e.detail || e.detail >= d->detail_len || e.target >= d->node_len || !d->node[e.target].live) continue;
        dom_detail t = d->detail[e.detail];
        uint32_t o = t.had ? sa_find(vm, e.target, t.ns, t.name) : 0;
        if (o) { jv was = sh_span(vm, d, t.old); sa_leave(vm, o, was); }
    }
}
/* the node of x's attribute at of the store */
static uint32_t sa_node(js_vm *vm, uint32_t x, uint32_t at) {
    const dom_document *d = vm->host->d;
    uint32_t ns = d->attr[at].ns, url = d->attr[at].url, name = d->attr[at].name, o = sa_find(vm, x, sa_code(ns, url), name);
    if (o) return o;
    o = sa_new(vm, ns, url, name);
    sa_join(vm, o, x);
    return o;
}
static jv sa_wrap(js_vm *vm, uint32_t x, uint32_t at) { return at ? jv_obj(sa_node(vm, x, at)) : JV_NULL; }

/* ---- one node: its names, its value ---- */

static uint32_t sa_at(js_vm *vm, uint32_t o);

/* the element it is of, 0 when it is nobody's */
static uint32_t sa_elem(js_vm *vm, uint32_t o) {
    const dom_document *d = vm->host->d;
    sh_attr_node r = vm->host->at_nodes[vm->objs[o].a];
    return r.elem && r.elem < d->node_len && d->node[r.elem].live && d->node[r.elem].gen == r.gen ? r.elem : 0;
}
uint32_t script_attr_of(js_vm *vm, uint32_t o, uint32_t *place) {
    const dom_document *d = vm->host->d;
    sa_sync(vm);
    uint32_t x = sa_elem(vm, o), at = x ? sa_at(vm, o) : 0;
    *place = 0;
    for (uint32_t a = x ? d->node[x].first_attr : 0; a && a != at; a = d->attr[a].next) (*place)++;
    return x;
}
/* its name copied out, and where its local name begins */
static size_t sa_name(js_vm *vm, uint32_t o, vector<char> *out) {
    const dom_document *d = vm->host->d;
    sh_attr_node r = vm->host->at_nodes[vm->objs[o].a];
    clear(*out);
    append_range(*out, names_ptr(d, r.name), names_len(d, r.name));
    for (size_t i = 0; r.ns != DOM_ATTR_NAMESPACE_NULL && i < len(*out); i++) if ((*out)[i] == ':') return i + 1;
    return 0;
}
static void sa_url(js_vm *vm, uint32_t o, vector<char> *out) {
    const dom_document *d = vm->host->d;
    sh_attr_node r = vm->host->at_nodes[vm->objs[o].a];
    clear(*out);
    if (r.ns == DOM_ATTR_NAMESPACE_OTHER) append_range(*out, names_ptr(d, r.url), names_len(d, r.url));
    push(*out, 0);
    pop(*out);
}
static uint32_t sa_at(js_vm *vm, uint32_t o) {
    const dom_document *d = vm->host->d;
    sh_attr_node r = vm->host->at_nodes[vm->objs[o].a];
    uint32_t x = sa_elem(vm, o), at = x ? d->node[x].first_attr : 0;
    while (at && (d->attr[at].name != r.name || sa_code(d->attr[at].ns, d->attr[at].url) != sa_code(r.ns, r.url))) at = d->attr[at].next;
    return at;
}
static jv sa_value(js_vm *vm, uint32_t o) {
    uint32_t at = sa_at(vm, o);
    return at ? sh_span(vm, vm->host->d, vm->host->d->attr[at].value) : vm->objs[o].x;
}
static void sa_set_value(js_vm *vm, uint32_t o, jv v) {
    vector<char> t, nm, url;
    uint32_t x = sa_elem(vm, o);
    if (!sh_utf8(vm, v, &t)) return;
    if (!x) { jv s = sh_str(vm, len(t) ? data(t) : "", len(t)); vm->objs[o].x = s; return; }
    sa_name(vm, o, &nm);
    sa_url(vm, o, &url);
    script_attr_put(vm, x, vm->host->at_nodes[vm->objs[o].a].ns, data(url), len(url), data(nm), len(nm), len(t) ? data(t) : "", len(t));
}
int script_attr_equal(js_vm *vm, uint32_t o, jv v) {
    uint32_t p = idl_is(vm, v, IDL_Attr);
    if (!p) return 0;
    sa_sync(vm);
    sh_attr_node r = vm->host->at_nodes[vm->objs[o].a], s = vm->host->at_nodes[vm->objs[p].a];
    vector<char> a, b;
    return r.name == s.name && sa_code(r.ns, r.url) == sa_code(s.ns, s.url) && sh_utf8(vm, sa_value(vm, o), &a) && sh_utf8(vm, sa_value(vm, p), &b) &&
           len(a) == len(b) && memcmp(data(a), data(b), len(a)) == 0;
}

/* ---- found, given, taken ---- */

/* x's attribute by its qualified name, an HTML element's lower-cased: the store's, 0 for none */
static uint32_t sa_named(js_vm *vm, uint32_t x, vector<char> *nm) {
    script_name_fold(vm->host->d, x, nm);
    return sh_attr(vm->host->d, x, data(*nm), len(*nm));
}
/* a namespace and a local name's; JV_HOLE's 0 with vm->throwing when an argument threw */
static uint32_t sa_in(js_vm *vm, uint32_t x, jv a0, jv a1, vector<char> *url, vector<char> *nm) {
    if (!script_ns_arg(vm, a0, url) || !sh_utf8(vm, a1, nm)) return 0;
    uint32_t ns = script_ns_of_attr(url);
    return dom_attribute_in(vm->host->d, x, (dom_attr_namespace)ns, data(*url), ns == DOM_ATTR_NAMESPACE_OTHER ? len(*url) : 0, data(*nm), len(*nm));
}
/* an attribute taken from x: its node, which has the value it had */
static jv sa_take(js_vm *vm, uint32_t x, uint32_t at) {
    uint32_t o = sa_node(vm, x, at);
    jv was = sa_value(vm, o);
    vector<char> nm, url;
    size_t local = sa_name(vm, o, &nm);
    sa_url(vm, o, &url);
    script_attr_take(vm, x, vm->host->at_nodes[vm->objs[o].a].ns, data(url), len(url), data(nm) + local, len(nm) - local);
    sa_leave(vm, o, was);
    vm->host->at_pos = (uint32_t)vm->host->d->mutation_len;
    return jv_obj(o);
}
/* setAttributeNode and its kin: the node v given to x; the one it takes the place of, null for none */
static jv sa_give(js_vm *vm, uint32_t x, jv v) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    uint32_t o = idl_is(vm, v, IDL_Attr);
    if (!o) return idl_throw(vm, "parameter 1 is not of type 'Attr'.");
    uint32_t of = sa_elem(vm, o);
    if (of == x) return v;
    if (of) return idl_throw_dom(vm, "InUseAttributeError", "The node provided is an attribute node that is already an attribute of another Element; attribute nodes must be explicitly cloned.");
    vector<char> nm, url, t;
    size_t local = sa_name(vm, o, &nm);
    uint32_t ns = h->at_nodes[vm->objs[o].a].ns;
    sa_url(vm, o, &url);
    if (!sh_utf8(vm, vm->objs[o].x, &t)) return JV_HOLE;
    uint32_t at = dom_attribute_in(d, x, (dom_attr_namespace)ns, data(url), len(url), data(nm) + local, len(nm) - local);
    jv was = JV_NULL;
    if (at) {
        uint32_t p = sa_node(vm, x, at);
        jv pv = sa_value(vm, p);
        /* the store keeps the prefix an attribute has: one of another goes first */
        if (d->attr[at].name != h->at_nodes[vm->objs[o].a].name) sa_take(vm, x, at);
        else sa_leave(vm, p, pv);
        was = jv_obj(p);
    }
    if (!script_attr_put(vm, x, ns, data(url), len(url), data(nm), len(nm), len(t) ? data(t) : "", len(t))) return JV_HOLE;
    sa_join(vm, o, x);
    h->at_pos = (uint32_t)d->mutation_len;
    return was;
}
static jv sa_none(js_vm *vm, const vector<char> *url, const vector<char> *nm) {
    vector<char> m;
    append_range(m, "No item with name '", 19);
    if (url) { append_range(m, len(*url) ? data(*url) : "", len(*url)); append_range(m, "::", 2); }
    append_range(m, len(*nm) ? data(*nm) : "", len(*nm));
    append_range(m, "' was found.", 13);
    return idl_throw_dom(vm, "NotFoundError", data(m));
}

/* ---- the members (src/script/idl/attrs.pl) ---- */

/* the element an attributes object is of, the nodes that went told first */
static uint32_t sa_map(js_vm *vm, uint32_t o) { sa_sync(vm); return sh_owner(vm, o); }
static uint32_t sa_count(const dom_document *d, uint32_t x) {
    uint32_t n = 0;
    for (uint32_t at = d->node[x].first_attr; at; at = d->attr[at].next) n++;
    return n;
}
static uint32_t sa_nth(const dom_document *d, uint32_t x, double i) {
    uint32_t at = d->node[x].first_attr;
    for (; at && i >= 1; i--) at = d->attr[at].next;
    return at;
}

jv script_attrs_get(js_vm *vm, uint32_t m, uint32_t o) {
    if (m == Element_attributes) {
        jv e = jv_obj(o);
        uint32_t x = sh_node(vm, e, 1);
        if (!x) return JV_HOLE;
        uint32_t a = idl_new(vm, IDL_NamedNodeMap, HK_ATTRS);
        vm->objs[a].a = x;
        vm->objs[a].b = vm->host->d->node[x].gen;
        vm->objs[a].x = e;      /* the element's object lives while this one does */
        return jv_obj(a);
    }
    if (m == NamedNodeMap_length) {
        uint32_t x = sa_map(vm, o);
        return x ? jv_num(sa_count(vm->host->d, x)) : JV_HOLE;
    }
    sa_sync(vm);
    vector<char> nm;
    size_t local = sa_name(vm, o, &nm);
    uint32_t x = sa_elem(vm, o);
    sh_attr_node r = vm->host->at_nodes[vm->objs[o].a];
    switch (m) {
    case Attr_name: return sh_str(vm, data(nm), len(nm));
    case Attr_localName: return sh_str(vm, data(nm) + local, len(nm) - local);
    case Attr_prefix: return local ? sh_str(vm, data(nm), local - 1) : JV_NULL;
    case Attr_namespaceURI: return script_attr_ns_url(vm, r.ns, r.url);
    case Attr_ownerElement: return x ? sh_wrap(vm, x) : JV_NULL;
    case Attr_specified: return JV_TRUE;
    default: return sa_value(vm, o);
    }
}
void script_attrs_set(js_vm *vm, uint32_t m, uint32_t o, jv v) {
    (void)m;
    sa_sync(vm);
    sa_set_value(vm, o, v);
}
static jv sa_create(js_vm *vm, uint32_t m, uint32_t doc, jv a0, jv a1) {
    struct js_host *h = vm->host;
    uint32_t o;
    vector<char> url, q;
    if (m == Document_createAttribute) {
        if (!sh_utf8(vm, a0, &q) || !script_attr_local_ok(vm, &q)) return JV_HOLE;
        for (size_t i = 0; i < len(q) && !dom_xml(h->d, doc); i++) if (q[i] >= 'A' && q[i] <= 'Z') q[i] = (char)(q[i] + 32);
        uint32_t name = names_intern(h->d, data(q), len(q));
        o = sa_new(vm, DOM_ATTR_NAMESPACE_NULL, 0, name);
        sa_of(vm, o, doc);
        return jv_obj(o);
    }
    size_t local;
    if (!script_ns_arg(vm, a0, &url) || !sh_utf8(vm, a1, &q) || !script_ns_extract(vm, &url, &q, 1, 0, &local)) return JV_HOLE;
    uint32_t ns = script_ns_of_attr(&url), name = names_intern(h->d, data(q), len(q));
    uint32_t u = ns == DOM_ATTR_NAMESPACE_OTHER ? names_intern(h->d, data(url), len(url)) : 0;
    o = sa_new(vm, ns, u, name);
    sa_of(vm, o, doc);
    return jv_obj(o);
}
jv script_attrs_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    const dom_document *d = vm->host->d;
    jv a0 = js_arg(vm, args, argc, 0), a1 = js_arg(vm, args, argc, 1);
    if (m == Document_createAttribute || m == Document_createAttributeNS) {
        uint32_t doc = sh_node(vm, jv_obj(o), 1);
        return doc ? sa_create(vm, m, doc, a0, a1) : JV_HOLE;
    }
    uint32_t x = sa_map(vm, o), at;
    vector<char> url, nm;
    if (!x) return JV_HOLE;
    switch (m) {
    case Element_hasAttributes: return jv_bool(d->node[x].first_attr != 0);
    case Element_setAttributeNode: case Element_setAttributeNodeNS: case NamedNodeMap_setNamedItem: case NamedNodeMap_setNamedItemNS: return sa_give(vm, x, a0);
    case Element_removeAttributeNode: {
        uint32_t p = idl_is(vm, a0, IDL_Attr);
        if (!p) return idl_throw(vm, "parameter 1 is not of type 'Attr'.");
        at = sa_elem(vm, p) == x ? sa_at(vm, p) : 0;
        return at ? sa_take(vm, x, at) : idl_throw_dom(vm, "NotFoundError", "The node provided is owned by another element.");
    }
    case NamedNodeMap_item: {
        uint32_t i;
        return sh_index_arg(vm, a0, &i) ? sa_wrap(vm, x, sa_nth(d, x, (double)i)) : JV_HOLE;
    }
    case Element_getAttributeNode: case NamedNodeMap_getNamedItem: case NamedNodeMap_removeNamedItem:
        if (!sh_utf8(vm, a0, &nm)) return JV_HOLE;
        at = sa_named(vm, x, &nm);
        if (m != NamedNodeMap_removeNamedItem) return sa_wrap(vm, x, at);
        return at ? sa_take(vm, x, at) : sa_none(vm, 0, &nm);
    default:
        at = sa_in(vm, x, a0, a1, &url, &nm);
        if (vm->throwing) return JV_HOLE;
        if (m != NamedNodeMap_removeNamedItemNS) return sa_wrap(vm, x, at);
        return at ? sa_take(vm, x, at) : sa_none(vm, &url, &nm);
    }
}

/* ---- the attributes object's properties: each by its place and by its name ---- */

int script_attrs_own(js_vm *vm, uint32_t o, uint32_t key, uint32_t i, jv *v, uint32_t *flags) {
    uint32_t x = sa_map(vm, o), at;
    if (!x) return 0;
    if (i != IDL_NAME) at = sa_nth(vm->host->d, x, (double)i);
    else {
        vector<char> nm;
        js_str_to_utf8(vm, key, &nm);
        at = sa_named(vm, x, &nm);
    }
    if (!at) return 0;
    *v = jv_obj(sa_node(vm, x, at));
    *flags = i != IDL_NAME ? JS_SHAPE_READONLY : JS_SHAPE_READONLY | JS_SHAPE_HIDDEN;
    return 1;
}
void script_attrs_names(js_vm *vm, uint32_t o, int enumerable, uint32_t arr) {
    const dom_document *d = vm->host->d;
    uint32_t x = sa_map(vm, o), n = x ? sa_count(d, x) : 0;
    for (uint32_t i = 0; i < n; i++) js_array_push(vm, arr, jv_str(js_num_to_str(vm, (double)i)));
    if (enumerable || !x) return;
    for (uint32_t at = d->node[x].first_attr; at; at = d->attr[at].next) {
        /* each name once; an HTML element's of capitals none */
        uint32_t name = d->attr[at].name, y = d->node[x].first_attr;
        while (y != at && d->attr[y].name != name) y = d->attr[y].next;
        int no = y != at;
        for (size_t k = 0; !no && d->node[x].ns == DOM_NAMESPACE_HTML && !dom_xml(d, x) && k < names_len(d, name); k++) no = names_ptr(d, name)[k] >= 'A' && names_ptr(d, name)[k] <= 'Z';
        if (!no) { jv s = sh_name(vm, d, name); js_array_push(vm, arr, s); }
    }
}
int script_attrs_put(js_vm *vm, uint32_t o, uint32_t key, uint32_t i, jv v, int *handled) {
    (void)v;
    jv cur;
    uint32_t f;
    *handled = i != IDL_NAME || script_attrs_own(vm, o, key, i, &cur, &f);
    return *handled ? 2 : 1;
}
int script_attrs_delete(js_vm *vm, uint32_t o, uint32_t key, uint32_t i) {
    jv cur;
    uint32_t f;
    return script_attrs_own(vm, o, key, i, &cur, &f) ? 0 : i == IDL_NAME ? -1 : 1;
}

/* ---- what an Attr has as a node (the nodes' own cases: src/script/idl/nodes.pl) ---- */

jv script_attr_node_get(js_vm *vm, uint32_t m, uint32_t o) {
    sa_sync(vm);
    if (m == Node_nodeType) return jv_num(2);
    if (m == Node_nodeValue || m == Node_textContent) return sa_value(vm, o);
    if (m == Node_isConnected) return JV_FALSE;
    if (m == Node_ownerDocument) {
        uint32_t x = sa_elem(vm, o);
        jv w = x ? sh_wrap(vm, dom_document_of(vm->host->d, x)) : idl_field(vm, o, KEPT_maker);
        return w == JV_HOLE ? sh_wrap(vm, 1) : w;
    }
    if (m == Node_childNodes) return sh_fixed_list(vm, IDL_NodeList, js_array_new(vm, 0));
    if (m != Node_nodeName) return JV_NULL;
    vector<char> nm;
    sa_name(vm, o, &nm);
    return sh_str(vm, data(nm), len(nm));
}
void script_attr_node_set(js_vm *vm, uint32_t m, uint32_t o, jv v) {
    (void)m;
    sa_sync(vm);
    sa_set_value(vm, o, jv_is_nullish(v) ? jv_str(A_EMPTY) : v);
}
jv script_attr_node_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    jv a0 = js_arg(vm, args, argc, 0);
    sa_sync(vm);
    if (m == Node_hasChildNodes) return JV_FALSE;
    if (m == Node_contains) return a0 == JV_NULL || a0 == JV_UNDEF || idl_is(vm, a0, IDL_Node) ? jv_bool(a0 == jv_obj(o)) : idl_throw(vm, "parameter 1 is not of type 'Node'.");
    if (m == Node_cloneNode) {
        sh_attr_node r = vm->host->at_nodes[vm->objs[o].a];
        jv v = sa_value(vm, o);
        uint32_t c = sa_new(vm, r.ns, r.url, r.name);
        vm->objs[c].x = v;
        return jv_obj(c);
    }
    return idl_throw_dom(vm, m == Node_removeChild ? "NotFoundError" : "HierarchyRequestError",
                         "This node type does not support this method.");
}
