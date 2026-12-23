/* src/dom/dom.c -- the DOM's operations, over the interface contracts/dom.pl
   generates (amb_implementation below: its types, its store, its checks, its
   lists, its invariants, its exporter and its request dispatcher).

   Each operation is the same three steps: the generated check of the contract's
   preconditions, which refuses with their status and changes nothing; the
   change, through the store's generated functions (children_append,
   attributes_unlink, names_intern, text_add ...); and one logged event, which
   bumps the revision. Nothing here holds a pointer into the store across a
   call that may grow it: the safe part refuses such a borrow at compile time.

   An element has a namespace (HTML's, SVG's or MathML's) and an attribute one
   of its own (none, or XLink's, XML's or XMLNS's); an attribute's name is its
   qualified name. An HTML template is made with its contents: a fragment node,
   the root of a tree of its own, whose host is the template (HTML 4.12.3). The
   template holds its contents as it holds its children: destroying it destroys
   them, a node may not be inserted under its own template's contents, and the
   serialization of a template is that of its contents. The document node keeps the
   document's mode (DOM 4.5: no-quirks, quirks or limited-quirks), which the HTML parser
   sets from the DOCTYPE.

   An input's checkedness and dirty checkedness flag are its node's (the checked field,
   set_checked's), which HTML's form controls set (src/html/forms.c) and the cascade,
   layout and accessibility read (src/dom/dom.h's dom_checkedness).

   A shadow root (DOM 4.8) is a fragment too, its host's (the host's shadow link names it),
   with its options. The flat tree (src/dom/dom.h) is the DOM's: dom_flatten finds each slot's
   assigned nodes when the document changed since they were last found -- a host's element
   and text children by name, or those a script assigned the slot (assign_slot), in that
   order -- and keeps them as lists on the nodes (slot, assigned_first, assigned_next); a
   node freed leaves them, so no link names a freed node.

   dom_copy (src/dom/dom.h) copies a document's tables and pools as they are, a buffer at a
   time: the copy is the document, each record at its index, for a reader of the document as
   it was. */
#include <string.h>
#include <vector.pl>
#include <amb.pl>

amb_implementation(dom);
#include "dom.h"

static int dom_name_is(const dom_document *d, uint32_t name, const char *w) {
    return names_is(d, name, w, strlen(w));
}

void dom_copy(dom_document *to, const dom_document *from) {
    /* each table and pool at once at the document's room, when the copy's has less (the
       store's own growth doubles, copying as it goes) */
    if (to->node_cap < from->node_len) {
        to->node = (dom_node *)realloc(to->node, from->node_cap * sizeof(dom_node));
        if (!to->node) abort();
        to->node_cap = from->node_cap;
    }
    if (from->node_len) memcpy(&to->node[0], &from->node[0], from->node_len * sizeof(dom_node));
    to->node_len = from->node_len;
    to->node_free = from->node_free;
    if (to->attr_cap < from->attr_len) {
        to->attr = (dom_attr *)realloc(to->attr, from->attr_cap * sizeof(dom_attr));
        if (!to->attr) abort();
        to->attr_cap = from->attr_cap;
    }
    if (from->attr_len) memcpy(&to->attr[0], &from->attr[0], from->attr_len * sizeof(dom_attr));
    to->attr_len = from->attr_len;
    to->attr_free = from->attr_free;
    if (to->shadow_cap < from->shadow_len) {
        to->shadow = (dom_shadow *)realloc(to->shadow, from->shadow_cap * sizeof(dom_shadow));
        if (!to->shadow) abort();
        to->shadow_cap = from->shadow_cap;
    }
    if (from->shadow_len) memcpy(&to->shadow[0], &from->shadow[0], from->shadow_len * sizeof(dom_shadow));
    to->shadow_len = from->shadow_len;
    to->shadow_free = from->shadow_free;
    if (to->text_cap < from->text_len) {
        to->text = (char *)realloc(to->text, from->text_cap);
        if (!to->text) abort();
        to->text_cap = from->text_cap;
    }
    if (from->text_len) memcpy(&to->text[0], &from->text[0], from->text_len);
    to->text_len = from->text_len;
    /* the names: their text, their spans and their hash table's slots as they are */
    to->names_len = 0;
    to->names_n = 0;
    to->names_scap = 0;
    if (from->names_n) {
        to->names = (char *)realloc(to->names, from->names_cap);
        if (!to->names) abort();
        to->names_cap = from->names_cap;
        to->names_at = (amb_span *)realloc(to->names_at, from->names_ncap * sizeof(amb_span));
        if (!to->names_at) abort();
        to->names_ncap = from->names_ncap;
        to->names_slots = (uint32_t *)realloc(to->names_slots, from->names_scap * sizeof(uint32_t));
        if (!to->names_slots) abort();
        memcpy(&to->names[0], &from->names[0], from->names_len);
        memcpy(&to->names_at[0], &from->names_at[0], from->names_n * sizeof(amb_span));
        memcpy(&to->names_slots[0], &from->names_slots[0], from->names_scap * sizeof(uint32_t));
        to->names_len = from->names_len;
        to->names_n = from->names_n;
        to->names_scap = from->names_scap;
    }
    to->mutation_len = 0;
    to->detail_len = 0;
    to->detail_free = 0;
    to->id = from->id;
    to->revision = from->revision;
}

/* the details of the changes kept from now on: the details' table begun (its first record
   says so; a change's record follows its own) */
dom_status dom_keep_details(dom_document *d) {
    if (d->detail_len <= 1) detail_new(d);
    return DOM_OK;
}
/* a change's details' record (they are kept): its index. DOM_DETAIL asks only while they
   are, so a change costs a comparison until then */
static uint32_t dom_detail_add(dom_document *d, uint32_t prev, uint32_t next, uint32_t name, uint32_t ns, amb_span old, int had) {
    dom_detail_h h = detail_new(d);
    d->detail[h.index].prev = prev;
    d->detail[h.index].next = next;
    d->detail[h.index].name = name;
    d->detail[h.index].ns = ns;
    d->detail[h.index].old = old;
    d->detail[h.index].had = (uint8_t)had;
    return h.index;
}
#define DOM_DETAIL(d, prev, next, name, ns, old, had) ((d)->detail_len > 1 ? dom_detail_add((d), (prev), (next), (name), (ns), (old), (had)) : 0u)
/* a mutation logged. The slots' nodes, found before (dom_flatten), are still what the document gives them: the operations
   that change them see to it (the flat tree, below) */
static int dom_flat_now(const dom_document *d) { return d->node_len > 1 && d->node[1].flat == d->revision + 1; }
static void dom_logged(dom_document *d, dom_op op, uint32_t target, uint32_t other, uint32_t detail) {
    int now = dom_flat_now(d);
    dom_log_mutation(d, op, target, other, detail);
    if (now) d->node[1].flat = d->revision + 1;
}
/* ... with no more than its target and other node: a node made, a subtree freed */
static void dom_log(dom_document *d, dom_op op, uint32_t target, uint32_t other) { dom_logged(d, op, target, other, 0); }

/* the document's mode (DOM 4.5), the HTML parser's from the DOCTYPE: kept on the document
   node; a change logged, none when the mode is already that */
dom_status dom_set_mode(dom_document *d, dom_document_mode mode) {
    dom_status st = dom_check_set_mode(d, mode);
    if (st != DOM_OK) return st;
    if (d->node[1].mode == mode) return DOM_OK;
    d->node[1].mode = mode;
    dom_log(d, DOM_OP_SET_MODE, 1, 0);
    return DOM_OK;
}

/* an input's checkedness and dirty checkedness flag, as HTML's form controls set them
   (src/html/forms.c): kept on its node; a change logged, none when it is already that */
dom_status dom_set_checked(dom_document *d, dom_node_h element, uint8_t state) {
    dom_status st = dom_check_set_checked(d, element, state);
    if (st != DOM_OK) return st;
    if (d->node[element.index].checked == state) return DOM_OK;
    d->node[element.index].checked = state;
    dom_log(d, DOM_OP_SET_CHECKED, element.index, 0);
    return DOM_OK;
}

/* an element of a namespace; an HTML template, with its contents */
static dom_node_h dom_new_element(dom_document *d, dom_namespace ns, dom_op op, const char *name, size_t name_len) {
    uint32_t a = names_intern(d, name, name_len);
    dom_node_h h = node_new(d);
    d->node[h.index].kind = DOM_NODE_KIND_ELEMENT;
    d->node[h.index].name = a;
    d->node[h.index].ns = ns;
    if (ns == DOM_NAMESPACE_HTML && dom_name_is(d, a, "template")) {
        dom_node_h f = node_new(d);
        d->node[f.index].kind = DOM_NODE_KIND_FRAGMENT;
        d->node[f.index].host = h.index;
        d->node[h.index].content = f.index;
    }
    dom_log(d, op, h.index, 0);
    return h;
}

dom_node_h dom_create_element(dom_document *d, const char *name, size_t name_len) {
    dom_node_h none = { 0, 0, 0 };
    if (dom_check_create_element(d, name, name_len) != DOM_OK) return none;
    return dom_new_element(d, DOM_NAMESPACE_HTML, DOM_OP_CREATE_ELEMENT, name, name_len);
}

dom_node_h dom_create_element_ns(dom_document *d, dom_namespace ns, const char *name, size_t name_len) {
    dom_node_h none = { 0, 0, 0 };
    if (dom_check_create_element_ns(d, ns, name, name_len) != DOM_OK) return none;
    return dom_new_element(d, ns, DOM_OP_CREATE_ELEMENT_NS, name, name_len);
}

/* a node of a kind that holds data: text or comment */
static dom_node_h dom_new_data_node(dom_document *d, dom_node_kind kind, dom_op op, const char *data, size_t data_len) {
    amb_span sp = text_add(d, data, data_len);
    dom_node_h h = node_new(d);
    d->node[h.index].kind = kind;
    d->node[h.index].data = sp;
    dom_log(d, op, h.index, 0);
    return h;
}

dom_node_h dom_create_text(dom_document *d, const char *data, size_t data_len) {
    return dom_new_data_node(d, DOM_NODE_KIND_TEXT, DOM_OP_CREATE_TEXT, data, data_len);
}

dom_node_h dom_create_comment(dom_document *d, const char *data, size_t data_len) {
    return dom_new_data_node(d, DOM_NODE_KIND_COMMENT, DOM_OP_CREATE_COMMENT, data, data_len);
}

dom_node_h dom_create_doctype(dom_document *d, const char *name, size_t name_len, const char *public_id,
                              size_t public_id_len, const char *system_id, size_t system_id_len, uint8_t ids) {
    dom_node_h none = { 0, 0, 0 };
    if (dom_check_create_doctype(d, name, name_len, public_id, public_id_len, system_id, system_id_len, ids) != DOM_OK)
        return none;
    uint32_t a = names_intern(d, name, name_len);
    amb_span pub = text_add(d, public_id, public_id_len);
    amb_span sys = text_add(d, system_id, system_id_len);
    dom_node_h h = node_new(d);
    d->node[h.index].kind = DOM_NODE_KIND_DOCTYPE;
    d->node[h.index].name = a;
    d->node[h.index].public_id = pub;
    d->node[h.index].system_id = sys;
    d->node[h.index].doctype_ids = ids;
    dom_log(d, DOM_OP_CREATE_DOCTYPE, h.index, 0);
    return h;
}

/* child is an inclusive ancestor of parent through a template: the DOM's
   host-including inclusive ancestor, whose chain goes on from a template's
   contents to the template. The generated check has walked the parent links
   alone; a child with no children and no contents is no one's ancestor. */
static int dom_holds_through_template(const dom_document *d, uint32_t child, uint32_t parent) {
    if (!d->node[child].first_child && !d->node[child].content) return 0;
    size_t steps = 0;
    for (uint32_t x = parent; x;) {
        if (x == child || ++steps > d->node_len) return 1;
        uint32_t up = d->node[x].parent;
        if (!up) up = d->node[x].host;
        x = up;
    }
    return 0;
}

/* the slots' part in a change of the tree and of an attribute (the flat tree, below), asked for only while their nodes are
   current and there is a shadow root */
static int dom_slots_kept(const dom_document *d) { return d->shadow_len > 1 && dom_flat_now(d); }
static void dom_slots_came(dom_document *d, uint32_t p, uint32_t c);
static void dom_slots_leave(dom_document *d, uint32_t p, uint32_t c);
static void dom_slots_left(dom_document *d, uint32_t p, uint32_t c);
static void dom_slots_attr(dom_document *d, uint32_t x, uint32_t name, amb_span old);

dom_status dom_append_child(dom_document *d, dom_node_h parent, dom_node_h child) {
    dom_status st = dom_check_append_child(d, parent, child);
    if (st != DOM_OK) return st;
    if (dom_holds_through_template(d, child.index, parent.index)) return DOM_WOULD_CYCLE;
    children_append(d, parent.index, child.index);
    amb_span none = { 0, 0 };
    dom_logged(d, DOM_OP_APPEND_CHILD, parent.index, child.index, DOM_DETAIL(d, d->node[child.index].prev_sibling, 0, 0, 0, none, 0));
    if (dom_slots_kept(d)) dom_slots_came(d, parent.index, child.index);
    return DOM_OK;
}

dom_status dom_insert_before(dom_document *d, dom_node_h parent, dom_node_h child, dom_node_h before) {
    dom_status st = dom_check_insert_before(d, parent, child, before);
    if (st != DOM_OK) return st;
    if (dom_holds_through_template(d, child.index, parent.index)) return DOM_WOULD_CYCLE;
    children_insert_before(d, parent.index, child.index, before.index);
    amb_span none = { 0, 0 };
    dom_logged(d, DOM_OP_INSERT_BEFORE, parent.index, child.index,
                     DOM_DETAIL(d, d->node[child.index].prev_sibling, d->node[child.index].next_sibling, 0, 0, none, 0));
    if (dom_slots_kept(d)) dom_slots_came(d, parent.index, child.index);
    return DOM_OK;
}

dom_status dom_remove_child(dom_document *d, dom_node_h parent, dom_node_h child) {
    dom_status st = dom_check_remove_child(d, parent, child);
    if (st != DOM_OK) return st;
    int slots = dom_slots_kept(d);
    if (slots) dom_slots_leave(d, parent.index, child.index);
    uint32_t prev = d->node[child.index].prev_sibling, next = d->node[child.index].next_sibling;
    children_unlink(d, child.index);
    amb_span none = { 0, 0 };
    dom_logged(d, DOM_OP_REMOVE_CHILD, parent.index, child.index, DOM_DETAIL(d, prev, next, 0, 0, none, 0));
    if (slots) dom_slots_left(d, parent.index, child.index);
    return DOM_OK;
}

/* every attribute of the node n, freed */
static void dom_free_attrs(dom_document *d, uint32_t n) {
    uint32_t a = d->node[n].first_attr;
    while (a) {
        uint32_t next = d->attr[a].next;
        attributes_unlink(d, a);
        attr_free(d, attr_handle(d, a));
        a = next;
    }
}

/* a template's contents, and a host's shadow root, taken in as its last children, for
   the walk that frees them with it */
static void dom_take_contents(dom_document *d, uint32_t x) {
    uint32_t c = d->node[x].content;
    if (c) {
        d->node[x].content = 0;
        d->node[c].host = 0;
        children_append(d, x, c);
    }
    if (!d->node[x].shadow) return;
    uint32_t r = d->node[x].shadow, s = dom_shadow_of(d, r);
    d->node[x].shadow = 0;
    if (s) shadow_free(d, shadow_handle(d, s));
    d->node[r].host = 0;
    children_append(d, x, r);
}
/* a node about to be freed taken out of the flat tree's lists: the slot it is assigned to
   (by the flat tree or by a script) and the nodes assigned to it, so that no live node's
   link names it */
static void dom_flat_forget(dom_document *d, uint32_t x) {
    if (d->node[x].slot) assigned_unlink(d, x);
    while (d->node[x].assigned_first) assigned_unlink(d, d->node[x].assigned_first);
    if (d->node[x].manual) manual_unlink(d, x);
    while (d->node[x].manual_first) manual_unlink(d, d->node[x].manual_first);
}

dom_node_h dom_attach_shadow(dom_document *d, dom_node_h host, dom_shadow_mode mode, dom_slot_assignment assignment, uint8_t delegates_focus,
                             uint8_t clonable, uint8_t serializable, uint8_t declarative) {
    dom_node_h none = { 0, 0, 0 };
    if (dom_check_attach_shadow(d, host, mode, assignment, delegates_focus, clonable, serializable, declarative) != DOM_OK) return none;
    dom_node_h r = node_new(d);
    d->node[r.index].kind = DOM_NODE_KIND_FRAGMENT;
    d->node[r.index].host = host.index;
    d->node[host.index].shadow = r.index;
    dom_shadow_h s = shadow_new(d);
    d->shadow[s.index].host = host.index;
    d->shadow[s.index].root = r.index;
    d->node[r.index].flat = s.index;
    d->shadow[s.index].mode = mode;
    d->shadow[s.index].assignment = assignment;
    d->shadow[s.index].delegates_focus = delegates_focus != 0;
    d->shadow[s.index].clonable = clonable != 0;
    d->shadow[s.index].serializable = serializable != 0;
    d->shadow[s.index].declarative = declarative != 0;
    dom_log(d, DOM_OP_ATTACH_SHADOW, host.index, r.index);
    return r;
}

/* ---- the flat tree (DOM 4.2.2; CSS Scoping 1, 2.2; src/dom/dom.h) ---- */

/* an HTML slot element */
static int dom_is_slot(const dom_document *d, uint32_t x) {
    return d->node[x].kind == DOM_NODE_KIND_ELEMENT && d->node[x].ns == DOM_NAMESPACE_HTML && dom_name_is(d, d->node[x].name, "slot");
}
/* the value of x's attribute of that name (an empty span for none) */
static amb_span dom_attr_value(const dom_document *d, uint32_t x, uint32_t name) {
    amb_span none = { 0, 0 };
    if (!name || d->node[x].kind != DOM_NODE_KIND_ELEMENT) return none;
    for (uint32_t a = d->node[x].first_attr; a; a = d->attr[a].next) if (d->attr[a].name == name && d->attr[a].ns == DOM_ATTR_NAMESPACE_NULL) return d->attr[a].value;
    return none;
}
/* the node after y in tree order within top's subtree (top not counted), 0 at its end */
static uint32_t dom_next_under(const dom_document *d, uint32_t y, uint32_t top) {
    if (d->node[y].first_child) return d->node[y].first_child;
    while (y != top && !d->node[y].next_sibling) y = d->node[y].parent;
    return y == top || !y ? 0 : d->node[y].next_sibling;
}
/* a node a slot can be given: an element or a text */
static int dom_slottable(const dom_document *d, uint32_t x) { return d->node[x].kind == DOM_NODE_KIND_ELEMENT || d->node[x].kind == DOM_NODE_KIND_TEXT; }
static int dom_same_text(const dom_document *d, amb_span a, amb_span b) { return a.len == b.len && (!a.len || memcmp(text_ptr(d, a), text_ptr(d, b), a.len) == 0); }
/* the record of the shadow root of x's tree, 0 when that is no shadow tree */
static uint32_t dom_shadow_about(const dom_document *d, uint32_t x) {
    while (d->node[x].parent) x = d->node[x].parent;
    return dom_shadow_of(d, x);
}
static void dom_tell_slot(dom_document *d, uint32_t sl) { dom_log(d, DOM_OP_SIGNAL_SLOT, sl, 0); }
/* a slot's nodes taken from it */
static void dom_slot_empty(dom_document *d, uint32_t sl) {
    for (uint32_t c = d->node[sl].assigned_first, next = 0; c; c = next) {
        next = d->node[c].assigned_next;
        d->node[c].slot = 0;
        d->node[c].assigned_next = 0;
    }
    d->node[sl].assigned_first = 0;
}

/* the slots of the shadow root of the record s given their nodes (assign slottables for a tree, DOM 4.2.2.4): named, a
   host's element and text children each to the first slot in its tree, in tree order, of the name its slot attribute gives
   (none and the text's: the slot of no name, or an empty one); manual, each slot its manually assigned nodes that are its
   host's children, in the order assign() gave. again: they had nodes before (1), and each whose nodes are others now is
   told (2) */
static void dom_flat_root(dom_document *d, uint32_t s, int again) {
    uint32_t host = d->shadow[s].host, root = d->shadow[s].root;
    if (!d->shadow[s].live || !host || !root || host >= d->node_len || root >= d->node_len || !d->node[host].live || !d->node[root].live) return;
    vector<uint32_t> slots, tails, was;
    for (uint32_t c = d->node[root].first_child; c; c = dom_next_under(d, c, root)) if (dom_is_slot(d, c)) push(slots, c);
    if (!len(slots)) return;
    for (size_t k = 0; again && k < len(slots); k++) {
        for (uint32_t c = d->node[at(slots, k)].assigned_first; c; c = d->node[c].assigned_next) push(was, c);
        push(was, 0u);
        dom_slot_empty(d, at(slots, k));
    }
    resize(tails, len(slots), 0u);
    uint32_t name_atom = names_find(d, "name", 4), slot_atom = names_find(d, "slot", 4);
    int manual = d->shadow[s].assignment == DOM_SLOT_ASSIGNMENT_MANUAL;
    for (uint32_t c = manual ? 0 : d->node[host].first_child; c; c = d->node[c].next_sibling) {
        if (!dom_slottable(d, c)) continue;
        amb_span want = dom_attr_value(d, c, slot_atom);
        size_t k = 0;
        while (k < len(slots) && !dom_same_text(d, dom_attr_value(d, at(slots, k), name_atom), want)) k++;
        if (k == len(slots)) continue;
        uint32_t sl = at(slots, k), t = at(tails, k);
        d->node[c].slot = sl;
        if (t) d->node[t].assigned_next = c;
        else d->node[sl].assigned_first = c;
        tails[k] = c;
    }
    for (size_t k = 0; manual && k < len(slots); k++) {
        uint32_t sl = at(slots, k), t = 0;
        for (uint32_t m = d->node[sl].manual_first; m; m = d->node[m].manual_next) {
            if (d->node[m].parent != host || d->node[m].slot) continue;
            d->node[m].slot = sl;
            if (t) d->node[t].assigned_next = m;
            else d->node[sl].assigned_first = m;
            t = m;
        }
    }
    size_t w = 0;
    for (size_t k = 0; again == 2 && k < len(slots); k++) {
        uint32_t c = d->node[at(slots, k)].assigned_first;
        while (c && at(was, w) == c) { c = d->node[c].assigned_next; w++; }
        if (c || at(was, w)) dom_tell_slot(d, at(slots, k));
        while (at(was, w)) w++;
        w++;
    }
}
/* every shadow root's, when they are not known, or were left as they are by a change of the document since */
dom_status dom_flatten(dom_document *d) {
    dom_status st = dom_check_flatten(d);
    if (st != DOM_OK || d->node_len < 2 || dom_flat_now(d)) return st;
    if (d->shadow_len > 1) {
        for (uint32_t x = 1; x < d->node_len; x++) {
            d->node[x].slot = 0;
            d->node[x].assigned_first = 0;
            d->node[x].assigned_next = 0;
        }
        for (uint32_t s = 1; s < d->shadow_len; s++) dom_flat_root(d, s, 0);
    }
    d->node[1].flat = d->revision + 1;
    return DOM_OK;
}

/* ---- and kept as the document changes (DOM 4.2.3 and 4.9, the steps for slots) ----
   While the slots' nodes are current each change gives the slots it reaches theirs, and tells them of it, as Chromium does
   (its SlotAssignment): a host's child its slot, after the slots that came with it theirs; a slot that comes before the
   one of its name what that had, itself told first; the next of its name what a slot had that goes, or takes another name,
   the one that goes told first. A move is the two, so its slots are told though they end with what they had. In a tree
   whose slots scripts assign, a slot is told of a node of its list that comes to the host or leaves it, and when it goes
   itself with such a list; of the list's own change by assign() (src/script/custom.c). (Chromium goes on counting names
   there: a slot renamed to a name one of the host's children asks for is told too. That is not done.) It costs what it changes: the children of a host up to the nearest of the
   name, a shadow tree for a name's first slot, or for a change in one that scripts assign */

/* the first slot of that name in the tree of root, 0 for none */
static uint32_t dom_slot_named(const dom_document *d, uint32_t root, amb_span want) {
    uint32_t name = names_find(d, "name", 4), slot = names_find(d, "slot", 4);
    for (uint32_t c = d->node[root].first_child; c; c = dom_next_under(d, c, root))
        if (d->node[c].name == slot && dom_is_slot(d, c) && dom_same_text(d, dom_attr_value(d, c, name), want)) return c;
    return 0;
}
/* a before b in tree order: both are in one tree */
int dom_before(const dom_document *d, uint32_t a, uint32_t b) {
    uint32_t na = 0, nb = 0;
    for (uint32_t x = a; x; x = d->node[x].parent) na++;
    for (uint32_t x = b; x; x = d->node[x].parent) nb++;
    uint32_t x = a, y = b;
    for (uint32_t k = na; k > nb; k--) x = d->node[x].parent;
    for (uint32_t k = nb; k > na; k--) y = d->node[y].parent;
    if (x == y) return na < nb;      /* the one that holds the other comes first */
    while (d->node[x].parent != d->node[y].parent) { x = d->node[x].parent; y = d->node[y].parent; }
    /* out from x both ways, so that near ones cost little */
    for (uint32_t n = d->node[x].next_sibling, p = d->node[x].prev_sibling; n || p;) {
        if (n == y) return 1;
        if (p == y) return 0;
        n = n ? d->node[n].next_sibling : 0;
        p = p ? d->node[p].prev_sibling : 0;
    }
    return 0;
}
/* the nodes the slot from has given to the slot to, which has none (0: to none) */
static void dom_slot_give(dom_document *d, uint32_t from, uint32_t to) {
    if (!to) { dom_slot_empty(d, from); return; }
    for (uint32_t c = d->node[from].assigned_first; c; c = d->node[c].assigned_next) d->node[c].slot = to;
    d->node[to].assigned_first = d->node[from].assigned_first;
    d->node[from].assigned_first = 0;
}
/* c, a child of the host of the record s, which has no slot, given to the slot of its name, which is told */
static void dom_slot_take(dom_document *d, uint32_t s, uint32_t c) {
    uint32_t slot_atom = names_find(d, "slot", 4), sl = 0, after = 0;
    amb_span want = dom_attr_value(d, c, slot_atom);
    /* the nearest of the host's children of the same name before it, or the first after it, tells which: none has it when
       that has none */
    uint32_t k = d->node[c].prev_sibling;
    while (k && !(dom_slottable(d, k) && dom_same_text(d, dom_attr_value(d, k, slot_atom), want))) k = d->node[k].prev_sibling;
    if (k) after = k;
    else {
        k = d->node[c].next_sibling;
        while (k && !(dom_slottable(d, k) && dom_same_text(d, dom_attr_value(d, k, slot_atom), want))) k = d->node[k].next_sibling;
    }
    sl = k ? d->node[k].slot : dom_slot_named(d, d->shadow[s].root, want);
    if (!sl) return;
    d->node[c].slot = sl;
    d->node[c].assigned_next = after ? d->node[after].assigned_next : d->node[sl].assigned_first;
    if (after) d->node[after].assigned_next = c;
    else d->node[sl].assigned_first = c;
    dom_tell_slot(d, sl);
}
/* c, a host's child, taken from its slot, which is told */
static void dom_slot_drop(dom_document *d, uint32_t c) {
    uint32_t sl = d->node[c].slot, k = d->node[c].prev_sibling;
    if (d->node[sl].assigned_first == c) d->node[sl].assigned_first = d->node[c].assigned_next;
    else {
        /* the one before it in the slot's list: named, the nearest child before it there */
        while (k && d->node[k].slot != sl) k = d->node[k].prev_sibling;
        if (!k || d->node[k].assigned_next != c)
            for (k = d->node[sl].assigned_first; k && d->node[k].assigned_next != c;) k = d->node[k].assigned_next;
        if (k) d->node[k].assigned_next = d->node[c].assigned_next;
    }
    d->node[c].slot = 0;
    d->node[c].assigned_next = 0;
    dom_tell_slot(d, sl);
}
/* the slot sl in the tree of the record s by a name it had not before: come into the tree, or named anew */
static void dom_slot_added(dom_document *d, uint32_t s, uint32_t sl) {
    uint32_t slot_atom = names_find(d, "slot", 4), host = d->shadow[s].host;
    amb_span want = dom_attr_value(d, sl, names_find(d, "name", 4));
    /* the first of the host's children of the name tells who has them */
    uint32_t c = d->node[host].first_child, t = 0;
    while (c && !(dom_slottable(d, c) && dom_same_text(d, dom_attr_value(d, c, slot_atom), want))) c = d->node[c].next_sibling;
    if (!c) return;
    uint32_t old = d->node[c].slot;
    if (old && !dom_before(d, sl, old)) return;
    if (old) dom_slot_give(d, old, sl);
    else
        for (; c; c = d->node[c].next_sibling) {
            if (!dom_slottable(d, c) || !dom_same_text(d, dom_attr_value(d, c, slot_atom), want)) continue;
            d->node[c].slot = sl;
            if (t) d->node[t].assigned_next = c;
            else d->node[sl].assigned_first = c;
            t = c;
        }
    dom_tell_slot(d, sl);
    if (old) dom_tell_slot(d, old);
}
/* the slot sl no more in the tree of the record s by the name it had there */
static void dom_slot_gone(dom_document *d, uint32_t s, uint32_t sl, amb_span name) {
    if (!d->node[sl].assigned_first) return;
    dom_tell_slot(d, sl);
    uint32_t to = dom_slot_named(d, d->shadow[s].root, name);
    dom_slot_give(d, sl, to);
    if (to) dom_tell_slot(d, to);
}
/* a slot p of a shadow tree whose own children (its fallback) change by c: told while no node is assigned to it, in a tree
   whose slots scripts assign always */
static void dom_slot_fallback(dom_document *d, uint32_t p, uint32_t c) {
    uint32_t s = dom_is_slot(d, p) && dom_slottable(d, c) ? dom_shadow_about(d, p) : 0;
    if (s && (!d->node[p].assigned_first || d->shadow[s].assignment == DOM_SLOT_ASSIGNMENT_MANUAL)) dom_tell_slot(d, p);
}
/* the child c came to p: the slots that came with it, in tree order, to their nodes; then it to its slot, when p is a host */
static void dom_slots_came(dom_document *d, uint32_t p, uint32_t c) {
    uint32_t s = d->node[c].first_child || dom_is_slot(d, c) ? dom_shadow_about(d, p) : 0;
    uint32_t slot = s ? names_find(d, "slot", 4) : 0, manual = 0;
    for (uint32_t x = s ? c : 0; x; x = dom_next_under(d, x, c)) {
        if (d->node[x].name != slot || !dom_is_slot(d, x)) continue;
        if (d->shadow[s].assignment != DOM_SLOT_ASSIGNMENT_MANUAL) dom_slot_added(d, s, x);
        else if (d->node[x].manual_first) manual = 1;
    }
    if (manual) dom_flat_root(d, s, 1);
    s = dom_shadow_of(d, d->node[p].shadow);
    if (!s) dom_slot_fallback(d, p, c);
    else if (d->shadow[s].assignment != DOM_SLOT_ASSIGNMENT_MANUAL) { if (dom_slottable(d, c)) dom_slot_take(d, s, c); }
    else if (d->node[c].manual) {
        dom_flat_root(d, s, 1);
        if (d->node[c].slot) dom_tell_slot(d, d->node[c].slot);
    }
}
/* the child c is about to leave p, a host: its slot is told */
static void dom_slots_leave(dom_document *d, uint32_t p, uint32_t c) {
    if (!d->node[p].shadow) dom_slot_fallback(d, p, c);
    else if (d->node[c].slot) dom_slot_drop(d, c);
}
/* ... and has left it: the slots that went with it, in tree order */
static void dom_slots_left(dom_document *d, uint32_t p, uint32_t c) {
    if (!d->node[c].first_child && !dom_is_slot(d, c)) return;
    uint32_t slot = names_find(d, "slot", 4), s = dom_shadow_about(d, p);
    /* (one of a shadow tree whose host is in the subtree is not reached here: that tree is as it was) */
    for (uint32_t x = s ? c : 0; x; x = dom_next_under(d, x, c)) {
        if (d->node[x].name != slot || !dom_is_slot(d, x)) continue;
        if (d->shadow[s].assignment != DOM_SLOT_ASSIGNMENT_MANUAL) dom_slot_gone(d, s, x, dom_attr_value(d, x, names_find(d, "name", 4)));
        else if (d->node[x].manual_first) { dom_slot_empty(d, x); dom_tell_slot(d, x); }
    }
}
/* the attribute of that name changed (in no namespace; its value was old's text): a host's child's slot, a slot's name */
static void dom_slots_attr(dom_document *d, uint32_t x, uint32_t name, amb_span old) {
    uint32_t p = d->node[x].parent, s = p ? dom_shadow_of(d, d->node[p].shadow) : 0;
    if (s && d->shadow[s].assignment != DOM_SLOT_ASSIGNMENT_MANUAL && dom_name_is(d, name, "slot")) {
        if (d->node[x].slot) dom_slot_drop(d, x);
        dom_slot_take(d, s, x);
    }
    if (!dom_name_is(d, name, "name") || !dom_is_slot(d, x)) return;
    s = dom_shadow_about(d, x);
    if (!s || d->shadow[s].assignment == DOM_SLOT_ASSIGNMENT_MANUAL) return;
    if (dom_same_text(d, dom_attr_value(d, x, name), old)) { if (d->node[x].assigned_first) dom_tell_slot(d, x); return; }
    dom_slot_gone(d, s, x, old);
    dom_slot_added(d, s, x);
}
dom_status dom_signal_slot(dom_document *d, dom_node_h slot) {
    dom_status st = dom_check_signal_slot(d, slot);
    if (st == DOM_OK) dom_tell_slot(d, slot.index);
    return st;
}

/* the slot's list changed: the nodes of its tree's slots again, when these are assigned by such lists */
static void dom_slots_listed(dom_document *d, uint32_t sl) {
    uint32_t s = dom_slots_kept(d) ? dom_shadow_about(d, sl) : 0;
    if (s && d->shadow[s].assignment == DOM_SLOT_ASSIGNMENT_MANUAL) dom_flat_root(d, s, 1);
}
/* assign() (HTMLSlotElement, DOM 4.2.2.6): the node appended to the slot's manually
   assigned nodes, taken from those of the slot it had; clear_slot empties a slot's */
dom_status dom_assign_slot(dom_document *d, dom_node_h slot, dom_node_h node) {
    dom_status st = dom_check_assign_slot(d, slot, node);
    if (st != DOM_OK) return st;
    uint32_t from = d->node[node.index].manual;
    if (from) manual_unlink(d, node.index);
    manual_append(d, slot.index, node.index);
    dom_log(d, DOM_OP_ASSIGN_SLOT, slot.index, node.index);
    if (from && from != slot.index) dom_slots_listed(d, from);
    dom_slots_listed(d, slot.index);
    return DOM_OK;
}
dom_status dom_clear_slot(dom_document *d, dom_node_h slot) {
    dom_status st = dom_check_clear_slot(d, slot);
    if (st != DOM_OK) return st;
    while (d->node[slot.index].manual_first) manual_unlink(d, d->node[slot.index].manual_first);
    dom_log(d, DOM_OP_CLEAR_SLOT, slot.index, 0);
    dom_slots_listed(d, slot.index);
    return DOM_OK;
}

/* a detached subtree freed, children before their parent, a template's
   contents with it: each slot's generation moves on, so every handle to the
   subtree is stale from here */
dom_status dom_destroy(dom_document *d, dom_node_h node) {
    dom_status st = dom_check_destroy(d, node);
    if (st != DOM_OK) return st;
    uint32_t root = node.index;
    uint32_t x = root;
    for (;;) {
        dom_take_contents(d, x);
        while (d->node[x].first_child) { x = d->node[x].first_child; dom_take_contents(d, x); }
        uint32_t up = d->node[x].parent;
        uint32_t next = d->node[x].next_sibling;
        if (x != root) children_unlink(d, x);
        dom_free_attrs(d, x);
        dom_flat_forget(d, x);
        node_free(d, node_handle(d, x));
        if (x == root) break;
        x = next ? next : up;
    }
    dom_log(d, DOM_OP_DESTROY, root, 0);
    return DOM_OK;
}

dom_status dom_set_attribute(dom_document *d, dom_node_h element, const char *name, size_t name_len,
                             const char *value, size_t value_len) {
    dom_status st = dom_check_set_attribute(d, element, name, name_len, value, value_len);
    if (st != DOM_OK) return st;
    uint32_t a = names_intern(d, name, name_len);
    amb_span v = text_add(d, value, value_len);
    for (uint32_t x = d->node[element.index].first_attr; x; x = d->attr[x].next) {
        if (d->attr[x].name == a) {
            amb_span old = d->attr[x].value;
            d->attr[x].value = v;
            dom_logged(d, DOM_OP_SET_ATTRIBUTE, element.index, x, DOM_DETAIL(d, 0, 0, a, (uint32_t)d->attr[x].ns, old, 1));
            if (dom_slots_kept(d) && d->attr[x].ns == DOM_ATTR_NAMESPACE_NULL && !dom_same_text(d, old, v)) dom_slots_attr(d, element.index, a, old);
            return DOM_OK;
        }
    }
    dom_attr_h h = attr_new(d);
    d->attr[h.index].name = a;
    d->attr[h.index].value = v;
    attributes_append(d, element.index, h.index);
    amb_span none = { 0, 0 };
    dom_logged(d, DOM_OP_SET_ATTRIBUTE, element.index, h.index, DOM_DETAIL(d, 0, 0, a, 0, none, 0));
    if (dom_slots_kept(d)) dom_slots_attr(d, element.index, a, none);
    return DOM_OK;
}

/* the attribute of that namespace and qualified name set, or added */
dom_status dom_set_attribute_ns(dom_document *d, dom_node_h element, dom_attr_namespace ns, const char *name, size_t name_len,
                                const char *value, size_t value_len) {
    dom_status st = dom_check_set_attribute_ns(d, element, ns, name, name_len, value, value_len);
    if (st != DOM_OK) return st;
    uint32_t a = names_intern(d, name, name_len);
    amb_span v = text_add(d, value, value_len);
    for (uint32_t x = d->node[element.index].first_attr; x; x = d->attr[x].next) {
        if (d->attr[x].name == a && d->attr[x].ns == ns) {
            amb_span old = d->attr[x].value;
            d->attr[x].value = v;
            dom_logged(d, DOM_OP_SET_ATTRIBUTE_NS, element.index, x, DOM_DETAIL(d, 0, 0, a, (uint32_t)ns, old, 1));
            if (dom_slots_kept(d) && ns == DOM_ATTR_NAMESPACE_NULL && !dom_same_text(d, old, v)) dom_slots_attr(d, element.index, a, old);
            return DOM_OK;
        }
    }
    dom_attr_h h = attr_new(d);
    d->attr[h.index].name = a;
    d->attr[h.index].ns = ns;
    d->attr[h.index].value = v;
    attributes_append(d, element.index, h.index);
    amb_span none = { 0, 0 };
    dom_logged(d, DOM_OP_SET_ATTRIBUTE_NS, element.index, h.index, DOM_DETAIL(d, 0, 0, a, (uint32_t)ns, none, 0));
    if (dom_slots_kept(d) && ns == DOM_ATTR_NAMESPACE_NULL) dom_slots_attr(d, element.index, a, none);
    return DOM_OK;
}

dom_status dom_remove_attribute(dom_document *d, dom_node_h element, const char *name, size_t name_len) {
    dom_status st = dom_check_remove_attribute(d, element, name, name_len);
    if (st != DOM_OK) return st;
    uint32_t a = names_find(d, name, name_len);
    if (a == 0) return DOM_NOT_FOUND;
    for (uint32_t x = d->node[element.index].first_attr; x; x = d->attr[x].next) {
        if (d->attr[x].name == a) {
            amb_span old = d->attr[x].value;
            uint32_t ns = (uint32_t)d->attr[x].ns;
            attributes_unlink(d, x);
            attr_free(d, attr_handle(d, x));
            dom_logged(d, DOM_OP_REMOVE_ATTRIBUTE, element.index, x, DOM_DETAIL(d, 0, 0, a, ns, old, 1));
            if (dom_slots_kept(d) && ns == (uint32_t)DOM_ATTR_NAMESPACE_NULL) dom_slots_attr(d, element.index, a, old);
            return DOM_OK;
        }
    }
    return DOM_NOT_FOUND;
}

/* ---- an element whose object a script's constructor makes for the parser (src/script/custom.c, which declares these) ----
   Nothing of them is in the log: the element is in no tree yet, and none of the page has met it. */

/* the list of x's attributes taken off it: its first (0 for none) */
uint32_t dom_take_attributes(dom_document *d, uint32_t x) {
    uint32_t a = d->node[x].first_attr;
    d->node[x].first_attr = 0;
    return a;
}
/* a list of attributes taken given to x, after those it has: of a name and a namespace it has already, the value alone */
void dom_give_attributes(dom_document *d, uint32_t x, uint32_t first) {
    if (!d->node[x].first_attr) d->node[x].first_attr = first;
    for (uint32_t a = d->node[x].first_attr == first ? 0 : first; a;) {
        uint32_t next = d->attr[a].next, has = 0;
        for (uint32_t b = d->node[x].first_attr; b && !has; b = d->attr[b].next) if (d->attr[b].name == d->attr[a].name && d->attr[b].ns == d->attr[a].ns) has = b;
        d->attr[a].next = 0;
        if (has) {
            d->attr[has].value = d->attr[a].value;
            d->attr[a].owner = 0;
            attr_free(d, attr_handle(d, a));
        } else attributes_append(d, x, a);
        a = next;
    }
    for (uint32_t a = d->node[x].first_attr; a; a = d->attr[a].next) d->attr[a].owner = x;
}
/* the shadow root x hosts, hosted by y, which has none */
void dom_move_shadow(dom_document *d, uint32_t x, uint32_t y) {
    uint32_t r = d->node[x].shadow, s = dom_shadow_of(d, r);
    if (!r || d->node[y].shadow) return;
    if (s) d->shadow[s].host = y;
    d->node[r].host = y;
    d->node[y].shadow = r;
    d->node[x].shadow = 0;
}

/* A shadow root its markup declares, while the page's scripts run up to where the parser comes to it (src/script/parse.c):
   its host has none, the record waits (its place the answer, 0 for none) */
uint32_t dom_hide_root(dom_document *d, uint32_t root) {
    uint32_t s = dom_shadow_of(d, root);
    if (!s) return 0;
    d->node[d->shadow[s].host].shadow = 0;
    d->node[root].host = 0;
    d->shadow[s].live = 0;
    dom_log(d, DOM_OP_ATTACH_SHADOW, d->shadow[s].host, root);
    return s;
}
/* the root of the record s its host's again */
void dom_show_root(dom_document *d, uint32_t s, uint32_t host) {
    uint32_t root = d->shadow[s].root;
    d->shadow[s].live = 1;
    d->shadow[s].host = host;
    d->node[host].shadow = root;
    d->node[root].host = host;
    dom_log(d, DOM_OP_ATTACH_SHADOW, host, root);
    if (dom_slots_kept(d)) dom_flat_root(d, s, 2);
}
/* or, its host having one of its own by then, the contents of the element of its template: the record is no more */
void dom_root_contents(dom_document *d, uint32_t s, uint32_t template_) {
    uint32_t root = d->shadow[s].root, had = d->node[template_].content;
    d->shadow[s].live = 1;
    shadow_free(d, shadow_handle(d, s));
    d->node[template_].content = root;
    d->node[root].host = template_;
    if (had) {
        d->node[had].host = 0;
        dom_destroy(d, node_handle(d, had));
    }
}
/* a declared root a script's attachShadow took: declared no more */
void dom_root_taken(dom_document *d, uint32_t root) {
    uint32_t s = dom_shadow_of(d, root);
    if (s) d->shadow[s].declarative = 0;
    dom_log(d, DOM_OP_ATTACH_SHADOW, d->node[root].host, root);
}

dom_status dom_set_data(dom_document *d, dom_node_h node, const char *data, size_t data_len) {
    dom_status st = dom_check_set_data(d, node, data, data_len);
    if (st != DOM_OK) return st;
    amb_span sp = text_add(d, data, data_len);
    amb_span old = d->node[node.index].data;
    d->node[node.index].data = sp;
    dom_logged(d, DOM_OP_SET_DATA, node.index, 0, DOM_DETAIL(d, 0, 0, 0, 0, old, 1));
    return DOM_OK;
}

/* ---- serialization (the HTML fragment serialization algorithm, WHATWG 13.3) ----
   An element of any of the three namespaces is written by its local name and
   its attributes by their qualified names, so a foreign element keeps its
   adjusted case (foreignObject, viewBox) and an attribute in a namespace its
   prefix (xlink:href). Only HTML elements are void or hold raw text. */

/* an HTML element that serializes as void */
static int dom_is_void(const dom_document *d, uint32_t x) {
    static const char *voids[] = { "area", "base", "br", "col", "embed", "hr", "img", "input",
                                   "link", "meta", "source", "track", "wbr", "basefont", "bgsound",
                                   "frame", "keygen", "param" };
    if (d->node[x].kind != DOM_NODE_KIND_ELEMENT || d->node[x].ns != DOM_NAMESPACE_HTML) return 0;
    for (size_t i = 0; i < sizeof voids / sizeof voids[0]; i++) if (dom_name_is(d, d->node[x].name, voids[i])) return 1;
    return 0;
}

/* text whose parent is one of these HTML elements is written as it is */
static int dom_is_raw_parent(const dom_document *d, uint32_t parent) {
    if (parent == 0 || d->node[parent].kind != DOM_NODE_KIND_ELEMENT || d->node[parent].ns != DOM_NAMESPACE_HTML) return 0;
    static const char *raws[] = { "style", "script", "xmp", "iframe", "noembed", "noframes", "plaintext" };
    for (size_t i = 0; i < sizeof raws / sizeof raws[0]; i++) if (dom_name_is(d, d->node[parent].name, raws[i])) return 1;
    return 0;
}

/* & and U+00A0, < and > escaped; in an attribute's value " too */
static void dom_escape(FILE *out, const char *p, size_t n, int in_attr) {
    for (size_t i = 0; i < n; i++) {
        char c = p[i];
        if (c == '&') fputs("&amp;", out);
        else if ((unsigned char)c == 0xC2 && i + 1 < n && (unsigned char)p[i + 1] == 0xA0) { fputs("&nbsp;", out); i++; }
        else if (in_attr && c == '"') fputs("&quot;", out);
        else if (c == '<') fputs("&lt;", out);
        else if (c == '>') fputs("&gt;", out);
        else fputc(c, out);
    }
}

static void dom_open(const dom_document *d, uint32_t x, FILE *out) {
    dom_node r = d->node[x];
    if (r.kind == DOM_NODE_KIND_ELEMENT) {
        fputc('<', out);
        fputs(names_ptr(d, r.name), out);
        for (uint32_t a = r.first_attr; a; a = d->attr[a].next) {
            fputc(' ', out);
            fputs(names_ptr(d, d->attr[a].name), out);
            fputs("=\"", out);
            dom_escape(out, text_ptr(d, d->attr[a].value), d->attr[a].value.len, 1);
            fputc('"', out);
        }
        fputc('>', out);
    } else if (r.kind == DOM_NODE_KIND_TEXT) {
        if (dom_is_raw_parent(d, r.parent)) fwrite(text_ptr(d, r.data), 1, r.data.len, out);
        else dom_escape(out, text_ptr(d, r.data), r.data.len, 0);
    } else if (r.kind == DOM_NODE_KIND_COMMENT) {
        fputs("<!--", out);
        fwrite(text_ptr(d, r.data), 1, r.data.len, out);
        fputs("-->", out);
    } else if (r.kind == DOM_NODE_KIND_DOCTYPE) {
        fputs("<!DOCTYPE ", out);
        fputs(names_ptr(d, r.name), out);
        fputc('>', out);
    }
}

static void dom_close(const dom_document *d, uint32_t x, FILE *out) {
    dom_node r = d->node[x];
    if (r.kind == DOM_NODE_KIND_ELEMENT && !dom_is_void(d, x)) {
        fputs("</", out);
        fputs(names_ptr(d, r.name), out);
        fputc('>', out);
    }
}

/* what is written under x: nothing for a void element, a template's contents'
   children, or its own */
static uint32_t dom_first_written(const dom_document *d, uint32_t x) {
    if (dom_is_void(d, x)) return 0;
    uint32_t c = d->node[x].content;
    return c ? d->node[c].first_child : d->node[x].first_child;
}

/* the subtree in document order, with no stack: down by first_child, across by
   next_sibling, up by parent -- and from a template's contents back to the
   template, by the fragment's host */
dom_status dom_serialize(const dom_document *d, dom_node_h node, FILE *out) {
    dom_status st = dom_check_serialize(d, node, out);
    if (st != DOM_OK) return st;
    uint32_t root = node.index;
    uint32_t x = root;
    for (;;) {
        dom_open(d, x, out);
        uint32_t first = dom_first_written(d, x);
        if (first) { x = first; continue; }
        for (;;) {
            dom_close(d, x, out);
            if (x == root) return DOM_OK;
            if (d->node[x].next_sibling) { x = d->node[x].next_sibling; break; }
            uint32_t up = d->node[x].parent;
            if (up != root && d->node[up].kind == DOM_NODE_KIND_FRAGMENT && d->node[up].host) up = d->node[up].host;
            x = up;
        }
    }
}
