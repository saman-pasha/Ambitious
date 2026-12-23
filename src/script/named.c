/* src/script/named.c -- elements found by their id and by their name: getElementById, the elements that are names of the
   window (HTML 7.2.2.3, named access on the Window object) and of the document (HTML 3.1.5), as Chromium has them.

   THE INDEX. A table of chains holds an entry for every value an element's id or name has had, by the value's hash, made at
   the first question and kept by the DOM's log, read on at each. An entry says no more than that: whoever asks looks at the
   element as it is now (that it lives, has the value, stands in the tree asked about) and takes out one that is no longer
   true, so that a change of an attribute costs its entry alone and a node moved or destroyed nothing. Of a value many
   elements have, the tree is walked instead.

   THE WINDOW. An element of the document's own tree (not of a shadow tree) with an id, or an image, a form, an embed or an
   object with a name, is a property of WindowProperties, the object between Window.prototype and EventTarget.prototype,
   which src/script/frames.c answers for, the frames' names before these: one element is the value itself, of several a live
   collection. What the prototypes have hides them, and so does a variable of the page's.

   THE DOCUMENT. A form, an image, an embed, an iframe or an object with a name (an object by its id too, an image with a
   name by its id too) makes a property of the document itself, as Chromium does (LocalWindowProxy::NamedItemAdded): it is
   listed with the page's own and hides what the prototypes have (a form named body); it takes no value (JS_SHAPE_KEEP), its
   own is found anew at each read (script_named_value: the element, an iframe's window, of several a live collection);
   whenever an element of the name comes in it is made again, whatever the page has made of it; and it goes with the last.
   The elements that may do so are kept in a list. What became of them is read from the DOM's log at the end of each
   member's call, and where the page's code starts: a script, an event, a custom element of the parser's (script_named_now),
   so that none of it sees them late. */
#include <stdio.h>
#include <string.h>
#include <vector.pl>
#include <amb.pl>
amb_interface(dom);
amb_interface(net);
amb_interface(script);
#include "../js/js.h"
#include "../dom/dom.h"
#include "host.h"
#include "script.h"
#include "idl.h"

/* how many elements of a value are compared, and how many entries looked at, before the tree is walked instead; how many
   nodes of a subtree moved are looked at before the elements are asked instead whether they stand in it */
#define NM_FEW 8u
#define NM_STEPS 64u
#define NM_WALK 256u

/* the document's names the unit asks for: two attributes, then the elements that name the document */
enum { NM_ID, NM_NAME, NM_FORM, NM_IMG, NM_EMBED, NM_IFRAME, NM_OBJECT, NM_NAMES };
static const char *const nm_names[NM_NAMES] = { "id", "name", "form", "img", "embed", "iframe", "object" };

static void nm_atoms(struct js_host *h) {
    const dom_document *d = h->d;
    if (h->nm_seen == d->names_n) return;
    h->nm_seen = d->names_n;
    for (int k = 0; k < NM_NAMES; k++) if (!h->nm_atom[k]) h->nm_atom[k] = names_find(d, nm_names[k], strlen(nm_names[k]));
}
static uint32_t nm_hash(const char *s, size_t n) {
    uint32_t v = 2166136261u;
    for (size_t i = 0; i < n; i++) v = (v ^ (uint8_t)s[i]) * 16777619u;
    return v;
}

/* ---- the index ---- */

/* twice the chains */
static void nm_grow(struct js_host *h) {
    size_t n = len(h->nm_head) * 2;
    vector<uint32_t> all;
    for (size_t k = 0; k < len(h->nm_head); k++) for (uint32_t e = h->nm_head[k]; e; e = h->nments[e].next) push(all, e);
    clear(h->nm_head);
    resize(h->nm_head, n, 0u);
    for (size_t i = len(all); i > 0; i--) {
        uint32_t e = all[i - 1];
        size_t k = h->nments[e].hash & (n - 1);
        h->nments[e].next = h->nm_head[k];
        h->nm_head[k] = e;
    }
}
/* the value of x's attribute a, its id or its name, has an entry: one more, unless one of the first in its chain is it */
static void nm_add(struct js_host *h, uint32_t x, uint32_t a) {
    const dom_document *d = h->d;
    amb_span v = d->attr[a].value;
    if (!v.len) return;
    uint32_t hs = nm_hash(text_ptr(d, v), v.len), gen = d->node[x].gen, turns = 0;
    size_t k = hs & (len(h->nm_head) - 1);
    for (uint32_t e = h->nm_head[k]; e && turns < NM_FEW; e = h->nments[e].next, turns++)
        if (h->nments[e].hash == hs && h->nments[e].node == x && h->nments[e].gen == gen) return;
    sh_nment m = { hs, x, gen, h->nm_head[k] };
    uint32_t at = h->nm_free;
    if (at) { h->nm_free = h->nments[at].next; h->nments[at] = m; }
    else { at = (uint32_t)len(h->nments); push(h->nments, m); }
    h->nm_head[k] = at;
    if (++h->nm_n > len(h->nm_head)) nm_grow(h);
}
/* x's id and name, as they are now: an element the parser took from a constructor of the page's has its attributes
   without a word in the log (src/script/custom.c) */
static void nm_add_all(struct js_host *h, uint32_t x) {
    const dom_document *d = h->d;
    for (uint32_t a = d->node[x].first_attr; a; a = d->attr[a].next) {
        uint32_t nm = d->attr[a].name;
        if ((nm == h->nm_atom[NM_ID] || nm == h->nm_atom[NM_NAME]) && d->attr[a].ns == DOM_ATTR_NAMESPACE_NULL) nm_add(h, x, a);
    }
}
static void nm_sync(struct js_host *h) {
    const dom_document *d = h->d;
    size_t n = d->mutation_len, i = h->nm_pos;
    nm_atoms(h);
    h->nm_pos = (uint32_t)n;
    if (!len(h->nm_head)) {
        sh_nment none = { 0, 0, 0, 0 };
        push(h->nments, none);
        resize(h->nm_head, (size_t)256, 0u);
        for (uint32_t x = 1; x < d->node_len; x++) if (d->node[x].live && d->node[x].kind == DOM_NODE_KIND_ELEMENT) nm_add_all(h, x);
        return;
    }
    for (; i < n; i++) {
        dom_mutation e = d->mutation[i];
        if (e.op != DOM_OP_SET_ATTRIBUTE && e.op != DOM_OP_SET_ATTRIBUTE_NS) continue;
        uint32_t a = e.other, x = e.target;
        /* (one taken off since is no more; its place another's, whose own change comes later in the log) */
        if (a >= d->attr_len || !d->attr[a].live || d->attr[a].owner != x || !d->node[x].live) continue;
        uint32_t nm = d->attr[a].name;
        if ((nm == h->nm_atom[NM_ID] || nm == h->nm_atom[NM_NAME]) && d->attr[a].ns == DOM_ATTR_NAMESPACE_NULL) nm_add(h, x, a);
    }
}
void script_named_element(js_vm *vm, uint32_t x) {
    if (len(vm->host->nm_head)) nm_add_all(vm->host, x);
}

/* whether the entry is still true: its element lives, and has a value of its hash */
static int nm_true(const struct js_host *h, sh_nment m) {
    const dom_document *d = h->d;
    if (m.node >= d->node_len || !d->node[m.node].live || d->node[m.node].gen != m.gen) return 0;
    for (uint32_t a = d->node[m.node].first_attr; a; a = d->attr[a].next) {
        uint32_t nm = d->attr[a].name;
        if ((nm != h->nm_atom[NM_ID] && nm != h->nm_atom[NM_NAME]) || d->attr[a].ns != DOM_ATTR_NAMESPACE_NULL) continue;
        amb_span v = d->attr[a].value;
        if (nm_hash(text_ptr(d, v), v.len) == m.hash) return 1;
    }
    return 0;
}
/* the value of x's attribute without a namespace, "" for none */
static amb_span nm_value(const dom_document *d, uint32_t x, const char *name) {
    amb_span none = { 0, 0 };
    uint32_t a = sh_attr_z(d, x, name);
    return a ? d->attr[a].value : none;
}
static int nm_same(const dom_document *d, amb_span v, const char *s, size_t n) { return n && v.len == n && memcmp(text_ptr(d, v), s, n) == 0; }

/* whether the element x goes by the name (s, n): LC_BY_ID as its id; LC_WINDOW_NAMED as a name of the window's;
   LC_DOCUMENT_NAMED as one of the document's */
int script_named_holds(const dom_document *d, uint32_t kind, uint32_t x, const char *s, size_t n) {
    if (d->node[x].kind != DOM_NODE_KIND_ELEMENT) return 0;
    int id = nm_same(d, nm_value(d, x, "id"), s, n);
    if (kind == LC_BY_ID || (id && kind == LC_WINDOW_NAMED)) return id;
    amb_span v = nm_value(d, x, "name");
    int named = nm_same(d, v, s, n);
    if (!named && !id) return 0;
    if (sh_named(d, x, "object")) return 1;
    if (sh_named(d, x, "img")) return named || (id && v.len);
    if (sh_named(d, x, "form") || sh_named(d, x, "embed")) return named;
    return named && kind == LC_DOCUMENT_NAMED && sh_named(d, x, "iframe");
}

/* whether a comes before b in the order of the tree both are in */
static int nm_before(const dom_document *d, uint32_t a, uint32_t b) {
    uint32_t da = 0, db = 0, x = a, y = b;
    for (uint32_t p = d->node[a].parent; p; p = d->node[p].parent) da++;
    for (uint32_t p = d->node[b].parent; p; p = d->node[p].parent) db++;
    uint32_t down = da, over = db;
    while (down > over) { x = d->node[x].parent; down--; }
    while (over > down) { y = d->node[y].parent; over--; }
    if (x == y) return da < db;
    while (d->node[x].parent != d->node[y].parent) { x = d->node[x].parent; y = d->node[y].parent; }
    /* of two siblings the one that comes to the other: asked from both, so that the nearer decides */
    uint32_t f = d->node[x].next_sibling, g = d->node[y].next_sibling;
    while (f || g) {
        if (f == y) return 1;
        if (g == x) return 0;
        if (f) f = d->node[f].next_sibling;
        if (g) g = d->node[g].next_sibling;
    }
    return 0;
}
/* the first element of root's tree that goes by the name, in its order (0 for none), and whether there is another */
static uint32_t nm_walk(const dom_document *d, uint32_t root, uint32_t kind, const char *s, size_t n, int *more) {
    uint32_t first = 0;
    for (uint32_t c = sh_next_in(d, root, root); c; c = sh_next_in(d, c, root)) {
        if (!script_named_holds(d, kind, c, s, n)) continue;
        if (first) { *more = 1; return first; }
        first = c;
        if (kind == LC_BY_ID) return first;
    }
    return first;
}
static uint32_t nm_find(struct js_host *h, uint32_t root, uint32_t kind, const char *s, size_t n, int *more) {
    const dom_document *d = h->d;
    uint32_t got[NM_FEW], count = 0, turns = 0, prev = 0, next = 0;
    *more = 0;
    if (!n) return 0;
    nm_sync(h);
    uint32_t hs = nm_hash(s, n);
    size_t k = hs & (len(h->nm_head) - 1);
    for (uint32_t e = h->nm_head[k]; e; e = next) {
        sh_nment m = h->nments[e];
        next = m.next;
        if (m.hash != hs) { prev = e; continue; }
        if (++turns > NM_STEPS) return nm_walk(d, root, kind, s, n, more);
        if (!nm_true(h, m)) {
            if (prev) h->nments[prev].next = next; else h->nm_head[k] = next;
            h->nments[e].next = h->nm_free;
            h->nments[e].node = 0;
            h->nm_free = e;
            h->nm_n--;
            continue;
        }
        prev = e;
        if (!script_named_holds(d, kind, m.node, s, n) || dom_tree_root(d, m.node) != root) continue;
        int had = 0;
        for (uint32_t i = 0; i < count; i++) if (got[i] == m.node) had = 1;
        if (had) continue;
        if (count == NM_FEW) return nm_walk(d, root, kind, s, n, more);
        got[count++] = m.node;
    }
    uint32_t first = count ? got[0] : 0;
    for (uint32_t i = 1; i < count; i++) if (nm_before(d, got[i], first)) first = got[i];
    *more = count > 1;
    return first;
}

uint32_t script_by_id(js_vm *vm, uint32_t root, const char *s, size_t n) {
    int more = 0;
    return nm_find(vm->host, root, LC_BY_ID, s, n, &more);
}

/* ---- the window ---- */

int script_named_window(js_vm *vm, const char *s, size_t n, jv *v) {
    int more = 0;
    uint32_t x = nm_find(vm->host, 1, LC_WINDOW_NAMED, s, n, &more);
    if (!x) return 0;
    *v = more ? sh_keyed_list(vm, 1, LC_WINDOW_NAMED, sh_str(vm, s, n)) : sh_wrap(vm, x);
    return 1;
}

/* ---- the document ---- */

jv script_named_value(js_vm *vm, uint32_t key) {
    vector<char> t;
    js_str_to_utf8(vm, key, &t);
    int more = 0;
    uint32_t x = nm_find(vm->host, 1, LC_DOCUMENT_NAMED, data(t), len(t), &more);
    if (!x) return JV_UNDEF;
    if (more) return sh_keyed_list(vm, 1, LC_DOCUMENT_NAMED, jv_str(key));
    jv w = sh_named(vm->host->d, x, "iframe") ? script_frame_window(vm, x) : JV_NULL;
    return w == JV_NULL ? sh_wrap(vm, x) : w;
}
/* the document's property of the name key made: as it stands when it is one already; not where the page has made the
   document inextensible, nor over a property that is no one's to change (location) */
static void nm_come(js_vm *vm, uint32_t key) {
    jv w = sh_wrap(vm, 1);
    if (!jv_is_obj(w)) return;
    uint32_t o = jv_idx(w), f = 0;
    int live = 0;
    if (!js_shape_entry(vm, o, key, &f, &live)) live = 0;
    if (live && (f & (JS_SHAPE_KEEP | JS_SHAPE_FIXED))) return;
    if (live) js_redefine(vm, o, key, jv_lazy(JS_LAZY_NAMED), JS_SHAPE_KEEP);
    else if (vm->objs[o].flags & JO_EXTENSIBLE) js_define(vm, o, key, jv_lazy(JS_LAZY_NAMED), JS_SHAPE_KEEP);
}
/* an element no longer gives the document the name key: the property goes, unless another does (x itself, come in again
   since, is none) */
static void nm_gone(js_vm *vm, uint32_t key, uint32_t x) {
    vector<char> t;
    js_str_to_utf8(vm, key, &t);
    int more = 0;
    uint32_t y = nm_find(vm->host, 1, LC_DOCUMENT_NAMED, data(t), len(t), &more);
    if (y && (more || y != x)) return;
    jv w = sh_wrap(vm, 1);
    if (!jv_is_obj(w)) return;
    uint32_t o = jv_idx(w), f = 0;
    int live = 0;
    if (js_shape_entry(vm, o, key, &f, &live) && live && !(f & JS_SHAPE_FIXED)) js_delete(vm, o, key);
}

/* which of the elements that name the document x is: NM_FORM to NM_OBJECT, 0 for none of them */
static int nm_kind(const struct js_host *h, uint32_t x) {
    const dom_document *d = h->d;
    if (d->node[x].kind != DOM_NODE_KIND_ELEMENT || d->node[x].ns != DOM_NAMESPACE_HTML) return 0;
    for (int k = NM_FORM; k < NM_NAMES; k++) if (d->node[x].name == h->nm_atom[k]) return k;
    return 0;
}
/* the element's place e in the list given up, its names with it */
static void nm_drop(js_vm *vm, uint32_t e, uint32_t x) {
    struct js_host *h = vm->host;
    sh_nmel was = h->nmels[e];
    memset(&h->nmels[e], 0, sizeof was);
    if (was.node < len(h->nm_of) && h->nm_of[was.node] == e) h->nm_of[was.node] = 0;
    h->nmels[e].gen = h->nmel_free;
    h->nmel_free = e;
    h->nmel_n--;
    if (was.id) nm_gone(vm, was.id, x);
    if (was.name && was.name != was.id) nm_gone(vm, was.name, x);
}
/* the element x looked at again: what it names the document by now, and no longer (an image's and an object's id before
   its name). moved: it has left its place since, so that its names went, and come again; once in one reading of the log,
   whose first look sees the tree as its last entry left it (a name the page has set itself keeps its place when an
   element takes it, as it does in Chromium) */
static void nm_look(js_vm *vm, uint32_t x, int moved) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    uint32_t e = x < len(h->nm_of) ? h->nm_of[x] : 0, gen = d->node[x].gen;
    if (e && h->nmels[e].gen != gen) { nm_drop(vm, e, 0); e = 0; }
    int k = nm_kind(h, x);
    if (!k) return;
    amb_span nv = nm_value(d, x, "name"), iv = nm_value(d, x, "id");
    int has = nv.len || (k == NM_OBJECT && iv.len);
    if (!e && !has) return;
    if (!e) {
        sh_nmel z = { x, gen, 0, 0, 0 };
        if (!len(h->nmels)) { sh_nmel none = { 0, 0, 0, 0, 0 }; push(h->nmels, none); }
        e = h->nmel_free;
        if (e) { h->nmel_free = h->nmels[e].gen; h->nmels[e] = z; }
        else { e = (uint32_t)len(h->nmels); push(h->nmels, z); }
        if (x >= len(h->nm_of)) resize(h->nm_of, (size_t)d->node_len + 64, 0u);
        h->nm_of[x] = e;
        h->nmel_n++;
    }
    uint32_t name = 0, id = 0, was_name = h->nmels[e].name, was_id = h->nmels[e].id;
    if (h->nmels[e].read == h->nm_read) moved = 0;
    if (has && dom_tree_root(d, x) == 1) {
        jv s = sh_span(vm, d, nv), t = sh_span(vm, d, iv);
        if (nv.len) name = js_atom(vm, jv_idx(s));
        if (iv.len && (k == NM_OBJECT || (k == NM_IMG && nv.len))) id = js_atom(vm, jv_idx(t));
    }
    h->nmels[e].name = name;
    h->nmels[e].id = id;
    if (moved || (name && !was_name) || (id && !was_id)) h->nmels[e].read = h->nm_read;
    if (was_id && (moved || was_id != id)) nm_gone(vm, was_id, x);
    if (was_name && was_name != was_id && (moved || was_name != name)) nm_gone(vm, was_name, x);
    if (id && (moved || was_id != id)) nm_come(vm, id);
    if (name && (moved || was_name != name)) nm_come(vm, name);
    if (!has) nm_drop(vm, e, x);
}
/* the node c put into a tree or taken out of one: the elements of its subtree */
static void nm_moved(js_vm *vm, uint32_t c) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    if (!h->nmel_n || c >= d->node_len || !d->node[c].live) return;
    if (!d->node[c].first_child || h->nmel_n > NM_FEW) {
        uint32_t x = c, turns = 0;
        for (; x && turns < NM_WALK; turns++) {
            if (x < len(h->nm_of) && h->nm_of[x]) nm_look(vm, x, 1);
            x = d->node[c].first_child ? sh_next_in(d, x, c) : 0;
        }
        if (!x) return;
    }
    for (uint32_t e = 1; e < len(h->nmels); e++) {
        uint32_t x = h->nmels[e].node, y = x;
        while (y && y != c) y = d->node[y].parent;
        if (x && y == c) nm_look(vm, x, 1);
    }
}
void script_named_sync(js_vm *vm) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    size_t n = d->mutation_len, i = h->nm_dpos;
    nm_atoms(h);
    h->nm_dpos = (uint32_t)n;
    h->nm_read++;
    if (!h->nm_on) {
        /* the document as it is when the page's code first comes: in its tree's order, then what is in none */
        h->nm_on = 1;
        for (uint32_t x = sh_next_in(d, 1, 1); x; x = sh_next_in(d, x, 1)) if (nm_kind(h, x)) nm_look(vm, x, 0);
        for (uint32_t x = 2; x < d->node_len; x++) if (d->node[x].live && nm_kind(h, x) && (x >= len(h->nm_of) || !h->nm_of[x])) nm_look(vm, x, 0);
        return;
    }
    int dead = 0;
    for (; i < n; i++) {
        dom_mutation e = d->mutation[i];
        switch (e.op) {
        case DOM_OP_SET_ATTRIBUTE: case DOM_OP_SET_ATTRIBUTE_NS: case DOM_OP_REMOVE_ATTRIBUTE:
            if (e.target < d->node_len && d->node[e.target].live && nm_kind(h, e.target)) nm_look(vm, e.target, 0);
            break;
        case DOM_OP_APPEND_CHILD: case DOM_OP_INSERT_BEFORE: case DOM_OP_REMOVE_CHILD: nm_moved(vm, e.other); break;
        case DOM_OP_DESTROY: dead = 1; break;
        default: break;
        }
    }
    for (uint32_t e = 1; dead && e < len(h->nmels); e++) {
        uint32_t x = h->nmels[e].node;
        if (x && (!d->node[x].live || d->node[x].gen != h->nmels[e].gen)) nm_drop(vm, e, 0);
    }
}
void script_named_now(js_vm *vm) {
    if (!vm->host->nm_on || vm->host->d->mutation_len != vm->host->nm_dpos) script_named_sync(vm);
}
