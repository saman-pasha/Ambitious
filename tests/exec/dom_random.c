/* tests/exec/dom_random.c -- the DOM's invariants under a random walk of
   operations (the architecture's §6.3, criterion 5). A fixed seed drives 20000
   operations over a pool of handles that includes stale ones and nodes of every
   kind: shadow roots, templates' contents and further documents too; after each,
   every invariant of the contract is checked, that every node belongs to the
   document its tree does, that each further document counts its nodes rightly,
   and the revision accounted for: an operation that succeeds moves it by one (an
   insertion that takes the child from another document by two: that is logged
   too; one that finds nothing to do leaves it), a refused one leaves it, and the
   log holds one event a revision. Prints the counts, which the seed makes the
   same on every run. */
#include <stdio.h>
#include <string.h>
#include <vector.pl>
#include <amb.pl>

amb_interface(dom);

static uint64_t rng_state = 0x9E3779B97F4A7C15u;

static uint32_t rnd(uint32_t n) {
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 7;
    rng_state ^= rng_state << 17;
    return (uint32_t)(rng_state % n);
}

/* the document x's tree makes it one of (0 the page's): the tree's root, a shadow tree its host's, a template's contents
   the one that document's templates' contents belong to; without a document the one its root names */
static uint32_t belongs(const dom_document *d, uint32_t x) {
    while (d->node[x].parent) x = d->node[x].parent;
    if (d->node[x].kind == DOM_NODE_KIND_DOCUMENT) return x == 1 ? 0 : x;
    uint32_t h = d->node[x].host;
    if (!h) return d->node[x].doc;
    uint32_t to = belongs(d, h);
    if (d->node[h].shadow == x) return to;
    uint32_t c = d->node[to ? to : 1].content;
    return c ? c : to;
}
/* the nodes that name another document than their tree's, and the documents that count their nodes wrongly */
static int strays(const dom_document *d) {
    int bad = 0;
    for (uint32_t x = 1; x < d->node_len; x++) {
        if (!d->node[x].live) continue;
        if (d->node[x].doc != belongs(d, x)) bad++;
        if (x == 1 || d->node[x].kind != DOM_NODE_KIND_DOCUMENT) continue;
        uint64_t n = 0;
        for (uint32_t y = 1; y < d->node_len; y++) if (y != x && d->node[y].live && d->node[y].doc == x) n++;
        if (d->node[x].flat != n) bad++;
    }
    return bad;
}

int main(void) {
    static const char *names[] = { "div", "p", "span", "a", "template", "i", "ul", "li" };
    dom_document d;
    dom_init(&d, 1);
    vector<dom_node_h> hs;
    push(hs, dom_root(&d));
    int counts[16];
    memset(counts, 0, sizeof counts);
    int creates = 0, documents = 0, moves = 0, bad_inv = 0, bad_rev = 0, bad_doc = 0, steps = 20000;
    for (int step = 0; step < steps; step++) {
        uint64_t before = dom_revision(&d);
        dom_node_h a = at(hs, rnd((uint32_t)len(hs)));
        dom_node_h b = at(hs, rnd((uint32_t)len(hs)));
        dom_node_h c = at(hs, rnd((uint32_t)len(hs)));
        dom_status st = DOM_OK;
        /* what the operation does to the revision, should it succeed */
        uint64_t adds = 1;
        dom_node_h new = { 0, 0, 0 };
        int made = 0;
        /* every hundred steps the pool keeps its live handles and one stale in eight */
        if (step % 100 == 99) {
            size_t k = 0;
            for (size_t i = 0; i < len(hs); i++) {
                dom_node_h h = at(hs, i);
                if (node_live(d, h) || rnd(8) == 0) hs[k++] = h;
            }
            resize(hs, k);
        }
        uint32_t op = node_count(d) > 400 ? 4 + rnd(2) : rnd(20);
        if (op == 11) {
            /* a cycle tried on purpose: b's topmost ancestor below the document,
               detached, then appended under b -- which is inside it */
            dom_node_h top = b;
            while (node_live(d, top) && dom_children_up(&d, top).index > 1) top = dom_children_up(&d, top);
            if (node_live(d, top) && top.index != 1 && !d.node[top.index].host && d.node[top.index].kind != DOM_NODE_KIND_DOCUMENT) {
                if (dom_children_up(&d, top).index == 1) {
                    dom_remove_child(&d, dom_root(&d), top);
                    before = dom_revision(&d);
                }
                st = dom_append_child(&d, b, top);
                counts[st]++;
                if (dom_revision(&d) != before + (st == DOM_OK ? 1 : 0)) bad_rev++;
                if (dom_check_invariants(&d, NULL) != 0) bad_inv++;
                bad_doc += strays(&d);
            }
            continue;
        }
        int alive = node_live(d, a), both = alive && node_live(d, b);
        int moved = both && d.node[a.index].doc != d.node[b.index].doc;
        if (op == 0) {
            uint32_t k = rnd(8);
            new = dom_create_element(&d, names[k], strlen(names[k]));
            made = 1;
        } else if (op == 1) {
            new = dom_create_text(&d, "t", 1);
            made = 1;
        } else if (op == 2) {
            new = dom_create_comment(&d, "c", 1);
            made = 1;
        } else if (op == 3 || op == 18) { st = dom_append_child(&d, a, b); adds += moved; }
        else if (op == 4) st = dom_remove_child(&d, dom_children_up(&d, b), b);
        else if (op == 5) st = dom_destroy(&d, a);
        else if (op == 6) { st = dom_insert_before(&d, a, b, c); adds += moved; }
        else if (op == 7) st = dom_set_attribute(&d, a, "k", 1, rnd(2) ? "v" : "w", 1);
        else if (op == 8) st = dom_remove_attribute(&d, a, "k", 1);
        else if (op == 9) st = dom_set_data(&d, a, "x", 1);
        else if (op == 12) {
            new = dom_create_fragment(&d);
            made = 1;
        } else if (op == 13 && rnd(3) == 0) {
            int xml = rnd(4) == 0;
            new = dom_create_document(&d, DOM_DOCUMENT_MODE_NO_QUIRKS, xml ? "text/xml" : "text/html", xml ? 8 : 9, "about:blank", 11);
            made = 1;
            documents++;
        } else if (op == 13) {
            dom_document_mode m = rnd(2) ? DOM_DOCUMENT_MODE_QUIRKS : DOM_DOCUMENT_MODE_LIMITED_QUIRKS;
            if (alive && d.node[a.index].mode == m) adds = 0;
            st = dom_set_document_mode(&d, a, m);
        } else if (op == 14) {
            /* the document templates' contents belong to, once made that one */
            if (alive && (d.node[a.index].host || d.node[a.index].content)) adds = 0;
            new = dom_contents_document(&d, a);
            st = new.index ? DOM_OK : alive ? DOM_WRONG_KIND : DOM_STALE_HANDLE;
        } else if (op == 15 || op == 16) {
            /* (a template's contents may be adopted alone, as a script's adoptNode does: not here, where they are to be their document's) */
            if (both && d.node[b.index].host && d.node[d.node[b.index].host].shadow != b.index) continue;
            st = dom_adopt(&d, a, b);
            adds = moved;
        } else if (op == 17) {
            new = dom_attach_shadow(&d, a, DOM_SHADOW_MODE_OPEN, DOM_SLOT_ASSIGNMENT_NAMED, 0, 0, 0, 0);
            st = new.index ? DOM_OK : !alive ? DOM_STALE_HANDLE : d.node[a.index].kind != DOM_NODE_KIND_ELEMENT ? DOM_WRONG_KIND : DOM_HAS_SHADOW;
        } else if (op == 19) {
            /* a template's contents, for the operations to come */
            if (!alive || d.node[a.index].kind != DOM_NODE_KIND_ELEMENT || !d.node[a.index].content) continue;
            push(hs, node_handle(&d, d.node[a.index].content));
            continue;
        } else {
            dom_node_h up = dom_children_up(&d, a);
            moved = up.index && node_live(d, b) && d.node[up.index].doc != d.node[b.index].doc;
            st = dom_append_child(&d, up, b);
            adds += moved;
        }
        if (new.index) push(hs, new);
        if (made) creates++;
        else counts[st]++;
        if (st == DOM_OK && moved && (op == 3 || op == 6 || op == 10 || op == 15 || op == 16 || op == 18)) moves++;
        uint64_t want = before + ((made || st == DOM_OK) ? adds : 0);
        if (dom_revision(&d) != want) bad_rev++;
        if (dom_check_invariants(&d, NULL) != 0) bad_inv++;
        bad_doc += strays(&d);
    }
    printf("steps: %d, creates: %d (%d of them documents), nodes taken to another document: %d\n", steps, creates, documents, moves);
    for (int s = 0; s < 16; s++)
        if (counts[s]) printf("  %-16s %d\n", dom_status_name((dom_status)s), counts[s]);
    printf("live nodes at the end: %zu of %zu slots; revision %llu; events logged %zu\n",
           node_count(d), node_len(d) - 1, (unsigned long long)dom_revision(&d), mutation_len(d));
    int ok = bad_inv == 0 && bad_rev == 0 && bad_doc == 0 && mutation_len(d) == dom_revision(&d);
    printf("invariants broken after %d steps; revisions mis-counted after %d; nodes of another document than their tree's: %d\n", bad_inv, bad_rev, bad_doc);
    printf("%s: the random walk\n", ok ? "GREEN" : "RED");
    return ok ? 0 : 1;
}
