/* tests/exec/dom_slots.c -- the nodes of slots, kept as a document changes (src/dom/dom.c, the flat tree). A fixed seed
   drives 12000 changes of a document of shadow trees within each other, their slots named or manually assigned: elements
   put in, moved about and taken out, slots among them, their names and the children's slot attributes set and removed,
   assign_slot and its undoing, subtrees destroyed. After each, the links that the operations kept are compared with those
   that flatten finds in a copy that knows none, and a slot whose nodes are others now must have been told of it
   (DOM_OP_SIGNAL_SLOT in the log). Prints the counts, which the seed makes the same on every run. */
#include <stdio.h>
#include <string.h>
#include <vector.pl>
#include <amb.pl>

amb_interface(dom);
#include "../../src/dom/dom.h"

static uint64_t rng_state = 0x9E3779B97F4A7C15u;

static uint32_t rnd(uint32_t n) {
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 7;
    rng_state ^= rng_state << 17;
    return (uint32_t)(rng_state % n);
}

/* the nodes of the slot x the same in both */
static int same_nodes(const dom_document *a, const dom_document *b, uint32_t x) {
    uint32_t p = a->node[x].assigned_first, q = b->node[x].assigned_first;
    while (p && p == q) { p = a->node[p].assigned_next; q = b->node[q].assigned_next; }
    return p == q;
}
static int is_slot(const dom_document *d, uint32_t x) {
    return d->node[x].live && d->node[x].kind == DOM_NODE_KIND_ELEMENT && d->node[x].name && d->node[x].name == names_find(d, "slot", 4);
}
/* x is in a shadow tree whose slots scripts assign: assign() tells those (src/script/custom.c), not the operations */
static int by_script(const dom_document *d, uint32_t x) {
    while (d->node[x].parent) x = d->node[x].parent;
    uint32_t s = dom_shadow_of(d, x);
    return s && d->shadow[s].assignment == DOM_SLOT_ASSIGNMENT_MANUAL;
}

/* the document walked over: its nodes at hand, its hosts, and what stands in their shadow trees */
static void grow(dom_document *d, vector<dom_node_h> *hs, vector<dom_node_h> *hosts, vector<dom_node_h> *in, dom_node_h host, dom_slot_assignment how) {
    dom_node_h r = dom_attach_shadow(d, host, DOM_SHADOW_MODE_OPEN, how, 0, 0, 0, 0);
    if (!r.index) return;
    dom_node_h box = dom_create_element(d, "div", 3);
    dom_append_child(d, r, box);
    push(*hs, box);
    push(*hosts, host);
    push(*in, r);
    push(*in, box);
}
static dom_node_h one_of(const vector<dom_node_h> *v) { return at(*v, rnd((uint32_t)len(*v))); }
static void live_only(const dom_document *d, vector<dom_node_h> *v) {
    size_t k = 0;
    for (size_t i = 0; i < len(*v); i++) { dom_node_h h = at(*v, i); if (node_live(*d, h)) (*v)[k++] = h; }
    resize(*v, k);
}

int main(void) {
    static const char *names[] = { "div", "p", "span", "slot" };
    static const char *values[] = { "", "a", "b", "c" };
    dom_document d, was, found;
    dom_init(&d, 1);
    dom_init(&was, 1);
    dom_init(&found, 1);
    vector<dom_node_h> hs, hosts, in;
    dom_node_h html = dom_create_element(&d, "html", 4);
    dom_append_child(&d, dom_root(&d), html);
    dom_flatten(&d);
    int counts[16], steps = 12000, told = 0, assigned = 0, bad_now = 0, bad_link = 0, untold = 0, bad_inv = 0;
    memset(counts, 0, sizeof counts);
    for (int step = 0; step < steps; step++) {
        live_only(&d, &hs);
        live_only(&d, &hosts);
        live_only(&d, &in);
        while (len(hosts) < 5) {
            /* (the first two in the document, the others in those shadow trees) */
            dom_node_h h = dom_create_element(&d, "div", 3);
            dom_append_child(&d, len(hosts) < 2 ? html : one_of(&in), h);
            push(hs, h);
            grow(&d, &hs, &hosts, &in, h, len(hosts) % 2 ? DOM_SLOT_ASSIGNMENT_MANUAL : DOM_SLOT_ASSIGNMENT_NAMED);
        }
        dom_copy(&was, &d);
        size_t from = mutation_len(d);
        dom_node_h a = one_of(&hs), b = one_of(&hs), c = one_of(&hs), n = b;
        const char *v = values[rnd(4)];
        dom_status st = DOM_OK;
        uint32_t op = node_count(d) > 260 ? 13 + rnd(4) : rnd(17);
        if (op < 6) {
            /* a node made and given a place: a host's child, or a slot of a shadow tree */
            int slot = op > 3;
            n = slot ? dom_create_element(&d, "slot", 4) : rnd(4) ? dom_create_element(&d, names[rnd(4)], strlen(names[rnd(4)])) : rnd(3) ? dom_create_text(&d, "t", 1) : dom_create_comment(&d, "c", 1);
            if (!n.index) n = dom_create_text(&d, "t", 1);
            push(hs, n);
            if (d.node[n.index].kind == DOM_NODE_KIND_ELEMENT && v[0]) dom_set_attribute(&d, n, slot ? "name" : "slot", 4, v, strlen(v));
            a = slot ? one_of(&in) : one_of(&hosts);
        } else if (op < 10) a = rnd(2) ? one_of(&hosts) : one_of(&in);
        if (op < 10) {
            /* put where a says: at its end, or before one of its children */
            dom_node_h k = { 0, 0, 0 };
            uint32_t x = d.node[a.index].first_child;
            for (uint32_t i = rnd(6); i && x; i--) x = d.node[x].next_sibling;
            if (d.node[n.index].parent) dom_remove_child(&d, dom_children_up(&d, n), n);
            if (x && x != n.index && rnd(2)) { k = node_handle(&d, x); st = dom_insert_before(&d, a, n, k); }
            else st = dom_append_child(&d, a, n);
        } else if (op == 10) st = dom_set_attribute(&d, a, rnd(2) ? "slot" : "name", 4, v, strlen(v));
        else if (op == 11) st = dom_remove_attribute(&d, a, rnd(2) ? "slot" : "name", 4);
        else if (op == 12) st = rnd(4) ? dom_assign_slot(&d, a, b) : dom_clear_slot(&d, a);
        else if (op == 13) { if (!rnd(8)) grow(&d, &hs, &hosts, &in, c, rnd(3) ? DOM_SLOT_ASSIGNMENT_NAMED : DOM_SLOT_ASSIGNMENT_MANUAL); }
        else if (op < 16) st = dom_remove_child(&d, dom_children_up(&d, b), b);
        else {
            if (d.node[a.index].parent) dom_remove_child(&d, dom_children_up(&d, a), a);
            st = dom_destroy(&d, a);
        }
        counts[st]++;
        if (d.node[1].flat != d.revision + 1) bad_now++;
        dom_copy(&found, &d);
        found.node[1].flat = 0;
        dom_flatten(&found);
        for (uint32_t x = 1; x < d.node_len; x++) {
            if (!d.node[x].live) continue;
            if (d.node[x].slot != found.node[x].slot || d.node[x].assigned_first != found.node[x].assigned_first ||
                d.node[x].assigned_next != found.node[x].assigned_next) { bad_link++; break; }
        }
        for (uint32_t x = 1; x < d.node_len; x++) {
            if (d.node[x].live && d.node[x].slot) assigned++;
            if (!is_slot(&d, x) || x >= was.node_len || !was.node[x].live || was.node[x].gen != d.node[x].gen || same_nodes(&was, &d, x)) continue;
            int said = 0;
            for (size_t i = from; i < mutation_len(d); i++) if (d.mutation[i].op == DOM_OP_SIGNAL_SLOT && d.mutation[i].target == x) said = 1;
            if (!said && !by_script(&d, x) && !by_script(&was, x)) untold++;
        }
        for (size_t i = from; i < mutation_len(d); i++) if (d.mutation[i].op == DOM_OP_SIGNAL_SLOT) told++;
        if (dom_check_invariants(&d, NULL) != 0) bad_inv++;
    }
    printf("steps: %d, slots told: %d, nodes in slots over all steps: %d, nodes at the end: %zu\n", steps, told, assigned, node_count(d));
    for (int s = 0; s < 16; s++) if (counts[s]) printf("  %-16s %d\n", dom_status_name((dom_status)s), counts[s]);
    printf("links left behind after %d steps, other than flatten's after %d; slots changed and not told: %d; invariants broken after %d\n",
           bad_now, bad_link, untold, bad_inv);
    int ok = !bad_now && !bad_link && !untold && !bad_inv && told > 0 && assigned > 0;
    printf("%s: the nodes of slots\n", ok ? "GREEN" : "RED");
    return ok ? 0 : 1;
}
