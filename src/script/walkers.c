/* src/script/walkers.c -- walking over a tree (DOM 6): TreeWalker, NodeIterator, and NodeFilter, which is a function that
   holds constants and no interface with a prototype.

   A walker's object holds the node it stands at (KEPT_at). An iterator stands before or after one; where that node goes
   out of the tree, it moves to the one beside it: the DOM's log says so (its removals, each with the nodes that were
   beside the one that went), read when the iterator is next asked for anything (sw_sync). */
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
#include "idl/walkers.h"

enum { SW_THREW = -1, SW_ACCEPT = 1, SW_REJECT = 2, SW_SKIP = 3 };

/* ---- the filter ---- */

/* what the walker o says of the node x: whatToShow's bit first, then its filter's answer, an unsigned short; -1 when that
   threw. The filter is a function, or an object with acceptNode, looked up each time */
static int sw_filter(js_vm *vm, uint32_t o, uint32_t show_field, uint32_t filter_field, uint32_t x) {
    const dom_document *d = vm->host->d;
    static const uint8_t type[] = { 9, 10, 1, 3, 8, 11 };
    if (idl_field(vm, o, KEPT_running) == JV_TRUE) { idl_throw_dom(vm, "InvalidStateError", "Filter function can't be recursive"); return SW_THREW; }
    uint32_t kind = (uint32_t)d->node[x].kind, show = (uint32_t)jv_dbl(idl_field(vm, o, show_field));
    uint32_t t = kind == DOM_NODE_KIND_DOCUMENT ? type[0] : kind == DOM_NODE_KIND_DOCTYPE ? type[1] : kind == DOM_NODE_KIND_ELEMENT ? type[2] :
                 kind == DOM_NODE_KIND_TEXT ? type[3] : kind == DOM_NODE_KIND_COMMENT ? type[4] : type[5];
    if (!(show >> (t - 1) & 1u)) return SW_SKIP;
    jv f = idl_field(vm, o, filter_field), self = JV_UNDEF;
    if (!jv_is_obj(f)) return SW_ACCEPT;
    idl_set_field(vm, o, KEPT_running, JV_TRUE);
    if (!js_is_callable(vm, f)) {
        self = f;
        f = js_get(vm, self, js_atom_ascii(vm, "acceptNode"));
        if (!vm->throwing && !js_is_callable(vm, f)) idl_throw(vm, "Failed to execute 'acceptNode' on 'NodeFilter': The provided callback is not callable.");
    }
    double n = 0;
    if (!vm->throwing) {
        jv args[1];
        args[0] = sh_wrap(vm, x);
        jv r = js_call(vm, f, self, args, 1);
        if (!vm->throwing) n = js_to_number(vm, r);
    }
    idl_set_field(vm, o, KEPT_running, JV_FALSE);
    if (vm->throwing) return SW_THREW;
    return (int)((uint32_t)js_to_int32(n) & 0xFFFFu);
}

/* ---- TreeWalker ---- */

static int sw_walk(js_vm *vm, uint32_t o, uint32_t x) { return sw_filter(vm, o, TreeWalker_whatToShow, TreeWalker_filter, x); }
/* the walker stands at x now */
static jv sw_at(js_vm *vm, uint32_t o, uint32_t x) {
    jv v = sh_wrap(vm, x);
    idl_set_field(vm, o, KEPT_at, v);
    return v;
}
static uint32_t sw_child(const dom_document *d, uint32_t x, int last) { return last ? d->node[x].last_child : d->node[x].first_child; }
static uint32_t sw_beside(const dom_document *d, uint32_t x, int before) { return before ? d->node[x].prev_sibling : d->node[x].next_sibling; }

/* firstChild() and lastChild(): one skipped is gone through for its own */
static jv sw_children(js_vm *vm, uint32_t o, uint32_t root, uint32_t at, int last) {
    const dom_document *d = vm->host->d;
    uint32_t x = sw_child(d, at, last);
    while (x) {
        int r = sw_walk(vm, o, x);
        if (r == SW_THREW) return JV_HOLE;
        if (r == SW_ACCEPT) return sw_at(vm, o, x);
        if (r == SW_SKIP && sw_child(d, x, last)) { x = sw_child(d, x, last); continue; }
        while (x && !sw_beside(d, x, last)) {
            uint32_t p = d->node[x].parent;
            if (!p || p == root || p == at) return JV_NULL;
            x = p;
        }
        x = x ? sw_beside(d, x, last) : 0;
    }
    return JV_NULL;
}
/* nextSibling() and previousSibling(): beside the node, and beside what it stands in while that is skipped */
static jv sw_siblings(js_vm *vm, uint32_t o, uint32_t root, uint32_t at, int before) {
    const dom_document *d = vm->host->d;
    uint32_t x = at;
    if (x == root) return JV_NULL;
    for (;;) {
        uint32_t s = sw_beside(d, x, before);
        while (s) {
            x = s;
            int r = sw_walk(vm, o, x);
            if (r == SW_THREW) return JV_HOLE;
            if (r == SW_ACCEPT) return sw_at(vm, o, x);
            s = sw_child(d, x, before);
            if (r == SW_REJECT || !s) s = sw_beside(d, x, before);
        }
        x = d->node[x].parent;
        if (!x || x == root) return JV_NULL;
        int r = sw_walk(vm, o, x);
        if (r == SW_THREW) return JV_HOLE;
        if (r == SW_ACCEPT) return JV_NULL;
    }
}
static jv sw_previous(js_vm *vm, uint32_t o, uint32_t root, uint32_t at) {
    const dom_document *d = vm->host->d;
    uint32_t x = at;
    while (x && x != root) {
        uint32_t s = d->node[x].prev_sibling;
        while (s) {
            x = s;
            int r = sw_walk(vm, o, x);
            while (r != SW_THREW && r != SW_REJECT && d->node[x].last_child) {
                x = d->node[x].last_child;
                r = sw_walk(vm, o, x);
            }
            if (r == SW_THREW) return JV_HOLE;
            if (r == SW_ACCEPT) return sw_at(vm, o, x);
            s = d->node[x].prev_sibling;
        }
        if (x == root || !d->node[x].parent) return JV_NULL;
        x = d->node[x].parent;
        int r = sw_walk(vm, o, x);
        if (r == SW_THREW) return JV_HOLE;
        if (r == SW_ACCEPT) return sw_at(vm, o, x);
    }
    return JV_NULL;
}
static jv sw_next(js_vm *vm, uint32_t o, uint32_t root, uint32_t at) {
    const dom_document *d = vm->host->d;
    uint32_t x = at;
    int r = SW_ACCEPT;
    for (;;) {
        while (r != SW_REJECT && d->node[x].first_child) {
            x = d->node[x].first_child;
            r = sw_walk(vm, o, x);
            if (r == SW_THREW) return JV_HOLE;
            if (r == SW_ACCEPT) return sw_at(vm, o, x);
        }
        while (x && x != root && !d->node[x].next_sibling) x = d->node[x].parent;
        if (!x || x == root) return JV_NULL;
        x = d->node[x].next_sibling;
        r = sw_walk(vm, o, x);
        if (r == SW_THREW) return JV_HOLE;
        if (r == SW_ACCEPT) return sw_at(vm, o, x);
    }
}
static jv sw_parent(js_vm *vm, uint32_t o, uint32_t root, uint32_t at) {
    const dom_document *d = vm->host->d;
    uint32_t x = at;
    while (x && x != root) {
        x = d->node[x].parent;
        if (!x) break;
        int r = sw_walk(vm, o, x);
        if (r == SW_THREW) return JV_HOLE;
        if (r == SW_ACCEPT) return sw_at(vm, o, x);
    }
    return JV_NULL;
}

/* ---- NodeIterator ---- */

/* whether x is a or stands in it */
static int sw_within(const dom_document *d, uint32_t x, uint32_t a) {
    while (x && x != a) x = d->node[x].parent;
    return x != 0;
}
/* the node after x in root's tree, before it: 0 for none */
static uint32_t sw_following(const dom_document *d, uint32_t root, uint32_t x) {
    if (d->node[x].first_child) return d->node[x].first_child;
    while (x && x != root && !d->node[x].next_sibling) x = d->node[x].parent;
    return !x || x == root ? 0 : d->node[x].next_sibling;
}
static uint32_t sw_last_in(const dom_document *d, uint32_t x) {
    while (d->node[x].last_child) x = d->node[x].last_child;
    return x;
}
static uint32_t sw_preceding(const dom_document *d, uint32_t root, uint32_t x) {
    if (x == root) return 0;
    return d->node[x].prev_sibling ? sw_last_in(d, d->node[x].prev_sibling) : d->node[x].parent;
}
/* where an iterator over root's tree stands, before or after a node */
typedef struct sw_place { uint32_t root, x, before, seen; } sw_place;

/* the removals since it last looked: one that took its node away moves it to the node after what went (DOM 6.1's
   pre-removing steps), or, there being none, behind the one before it */
static void sw_sync(const dom_document *d, sw_place *p) {
    for (size_t i = p->seen; i < d->mutation_len; i++) {
        dom_mutation e = d->mutation[i];
        if (e.op != DOM_OP_REMOVE_CHILD || !e.detail || e.detail >= d->detail_len) continue;
        if (!sw_within(d, p->x, e.other) || sw_within(d, p->root, e.other)) continue;
        dom_detail t = d->detail[e.detail];
        if (p->before) {
            uint32_t next = t.next, up = e.target;
            while (!next && up && up != p->root) { next = d->node[up].next_sibling; up = d->node[up].parent; }
            if (next) { p->x = next; continue; }
            p->before = 0;
        }
        p->x = t.prev ? sw_last_in(d, t.prev) : e.target;
    }
    p->seen = (uint32_t)d->mutation_len;
}
static int sw_place_of(js_vm *vm, uint32_t o, sw_place *p) {
    p->root = sh_node(vm, idl_field(vm, o, NodeIterator_root), 0);
    p->x = sh_node(vm, idl_field(vm, o, KEPT_at), 0);
    p->before = idl_field(vm, o, KEPT_before) == JV_TRUE ? 1u : 0u;
    p->seen = (uint32_t)jv_dbl(idl_field(vm, o, KEPT_seen));
    if (!p->root || !p->x) return 0;
    sw_sync(vm->host->d, p);
    return 1;
}
static void sw_place_put(js_vm *vm, uint32_t o, const sw_place *p) {
    idl_set_field(vm, o, KEPT_at, sh_wrap(vm, p->x));
    idl_set_field(vm, o, KEPT_before, p->before ? JV_TRUE : JV_FALSE);
    idl_set_field(vm, o, KEPT_seen, jv_num(p->seen));
}
static jv sw_iterate(js_vm *vm, uint32_t o, int back) {
    const dom_document *d = vm->host->d;
    sw_place p;
    if (!sw_place_of(vm, o, &p)) return JV_NULL;
    sw_place_put(vm, o, &p);
    for (;;) {
        if (back ? !p.before : p.before) p.before = back ? 1u : 0u;
        else {
            uint32_t y = back ? sw_preceding(d, p.root, p.x) : sw_following(d, p.root, p.x);
            if (!y) return JV_NULL;
            p.x = y;
        }
        uint32_t x = p.x;
        int r = sw_filter(vm, o, NodeIterator_whatToShow, NodeIterator_filter, x);
        if (r == SW_THREW) return JV_HOLE;
        sw_sync(d, &p);
        if (r != SW_ACCEPT) continue;
        sw_place_put(vm, o, &p);
        return sh_wrap(vm, x);
    }
}

/* ---- the members (src/script/idl/walkers.pl) ---- */

/* createTreeWalker(root, whatToShow, filter), createNodeIterator(the same) */
static jv sw_make(js_vm *vm, int iterator, jv root, jv show, jv filter) {
    uint32_t x = sh_node(vm, root, 0), bits = 0xFFFFFFFFu;
    if (!x) return vm->throwing ? JV_HOLE : idl_throw(vm, "parameter 1 is not of type 'Node'.");
    if (show != JV_UNDEF && !sh_index_arg(vm, show, &bits)) return JV_HOLE;
    if (!jv_is_nullish(filter) && !jv_is_obj(filter)) return idl_throw(vm, "parameter 3 is not of type 'Object'.");
    jv f = jv_is_obj(filter) ? filter : JV_NULL;
    if (iterator) dom_keep_details(vm->host->d);
    uint32_t o = idl_new(vm, iterator ? IDL_NodeIterator : IDL_TreeWalker, 0);
    idl_set_field(vm, o, iterator ? NodeIterator_root : TreeWalker_root, root);
    idl_set_field(vm, o, iterator ? NodeIterator_whatToShow : TreeWalker_whatToShow, jv_num(bits));
    idl_set_field(vm, o, iterator ? NodeIterator_filter : TreeWalker_filter, f);
    idl_set_field(vm, o, KEPT_at, root);
    if (iterator) {
        idl_set_field(vm, o, KEPT_before, JV_TRUE);
        idl_set_field(vm, o, KEPT_seen, jv_num((double)vm->host->d->mutation_len));
    }
    return jv_obj(o);
}
jv script_walkers_get(js_vm *vm, uint32_t m, uint32_t o) {
    if (m == TreeWalker_currentNode) return idl_field(vm, o, KEPT_at);
    sw_place p;
    if (!sw_place_of(vm, o, &p)) return JV_NULL;
    sw_place_put(vm, o, &p);
    return m == NodeIterator_referenceNode ? sh_wrap(vm, p.x) : jv_bool(p.before);
}
void script_walkers_set(js_vm *vm, uint32_t m, uint32_t o, jv v) {
    (void)m;
    if (sh_node(vm, v, 0)) idl_set_field(vm, o, KEPT_at, v);
    else if (!vm->throwing) idl_throw(vm, "Failed to convert value to 'Node'.");
}
jv script_walkers_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    if (m == Document_createTreeWalker || m == Document_createNodeIterator)
        return sw_make(vm, m == Document_createNodeIterator, js_arg(vm, args, argc, 0), js_arg(vm, args, argc, 1), js_arg(vm, args, argc, 2));
    if (m == NodeIterator_detach) return JV_UNDEF;
    if (m == NodeIterator_nextNode || m == NodeIterator_previousNode) return sw_iterate(vm, o, m == NodeIterator_previousNode);
    uint32_t root = sh_node(vm, idl_field(vm, o, TreeWalker_root), 0), at = sh_node(vm, idl_field(vm, o, KEPT_at), 0);
    if (!root || !at) return JV_NULL;
    switch (m) {
    case TreeWalker_firstChild: case TreeWalker_lastChild: return sw_children(vm, o, root, at, m == TreeWalker_lastChild);
    case TreeWalker_nextSibling: case TreeWalker_previousSibling: return sw_siblings(vm, o, root, at, m == TreeWalker_previousSibling);
    case TreeWalker_nextNode: return sw_next(vm, o, root, at);
    case TreeWalker_previousNode: return sw_previous(vm, o, root, at);
    default: return sw_parent(vm, o, root, at);
    }
}
/* NodeFilter() is refused, and new NodeFilter() by the engine: it has no prototype */
jv script_walkers_native(js_vm *vm, uint32_t id, jv callee, jv thisv, uint32_t args, uint32_t argc) {
    (void)id; (void)callee; (void)thisv; (void)args; (void)argc;
    return js_throw_msg(vm, vm->type_error_proto, "Illegal constructor");
}
/* NodeFilter and its constants, on the window */
void script_walkers_setup(js_vm *vm) {
    static const char *const names[] = { "FILTER_ACCEPT", "FILTER_REJECT", "FILTER_SKIP", "SHOW_ALL", "SHOW_ELEMENT", "SHOW_ATTRIBUTE", "SHOW_TEXT",
        "SHOW_CDATA_SECTION", "SHOW_ENTITY_REFERENCE", "SHOW_ENTITY", "SHOW_PROCESSING_INSTRUCTION", "SHOW_COMMENT", "SHOW_DOCUMENT", "SHOW_DOCUMENT_TYPE",
        "SHOW_DOCUMENT_FRAGMENT", "SHOW_NOTATION" };
    uint32_t a = js_atom_ascii(vm, "NodeFilter"), f = js_native_new(vm, NATIVE_filter, a, 0);
    for (uint32_t i = 0; i < 16; i++)
        js_define(vm, f, js_atom_ascii(vm, names[i]), jv_num(i < 3 ? i + 1 : i == 3 ? 4294967295.0 : (double)(1u << (i - 4))), JS_SHAPE_READONLY | JS_SHAPE_FIXED);
    js_define(vm, vm->global, a, jv_obj(f), JS_SHAPE_HIDDEN);
}
