/* src/script/keep.c -- the nodes that are in no document when the page comes to rest (script_settle).

   A command that shows a page once destroys them all: no script of the page runs again. In a session the page lives on,
   and the listener of a later click may use what a script has kept in a variable, a map, an expando: there a tree stays
   whole while a script has had one of its nodes in its hands (the node's object is there: vm->wrappers; or a record names
   it that its observer has not been told of yet). A template's contents and a shadow tree are one with what they are of,
   and a further document stays with the nodes that are its own. The other trees go, no script can reach them. (One that a
   script has let go of again stays too, until the page is left: only the collector could tell.)

   None of those that stay is a fact of the page. The records of their listeners go, and are made again when their nodes are
   back in the page; a snapshot is written from a copy without them (dom_page_only). */
#include <vector.pl>
#include <amb.pl>
amb_interface(dom);
amb_interface(net);
amb_interface(script);
#include "../js/js.h"
#include "host.h"
#include "../dom/dom.h"
#include "script.h"

/* the top of all that holds x: its parents, from a template's contents and a shadow root on what they are of, from the
   document that a document's templates' contents are in the document */
static uint32_t kp_up(const dom_document *d, uint32_t x) { return d->node[x].parent ? d->node[x].parent : d->node[x].host; }
static uint32_t kp_top(const dom_document *d, vector<uint32_t> *tops, uint32_t x) {
    uint32_t t = x;
    while (!(*tops)[t] && kp_up(d, t)) t = kp_up(d, t);
    if ((*tops)[t]) t = (*tops)[t];
    for (uint32_t y = x; y && !(*tops)[y]; y = kp_up(d, y)) (*tops)[y] = t;
    return t;
}

/* the trees that stay marked at their tops */
static void kp_mark(js_vm *vm, vector<uint32_t> *tops, vector<uint8_t> *stays) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    uint32_t n = (uint32_t)d->node_len;
    for (uint32_t x = 1; x < len(vm->wrappers) && x < n; x++) {
        uint32_t w = vm->wrappers[x];
        if (w && d->node[x].live && vm->objs[w].a == x && vm->objs[w].b == d->node[x].gen) (*stays)[kp_top(d, tops, x)] = 1;
    }
    for (size_t i = 0; i + 1 < len(h->mnodes); i += 2) {
        uint32_t x = h->mnodes[i] & 0x7FFFFFFFu;
        if (x < n && d->node[x].live && d->node[x].gen == h->mnodes[i + 1]) (*stays)[kp_top(d, tops, x)] = 1;
    }
    /* the documents of the nodes that stay, and theirs */
    for (int more = 1; more;) {
        more = 0;
        for (uint32_t x = 2; x < n; x++) {
            uint32_t doc = d->node[x].live ? d->node[x].doc : 0;
            if (doc < 2 || !(*stays)[kp_top(d, tops, x)] || (*stays)[kp_top(d, tops, doc)]) continue;
            (*stays)[kp_top(d, tops, doc)] = 1;
            more = 1;
        }
    }
}

void script_keep(js_vm *vm) {
    struct js_host *h = vm->host;
    dom_document *d = h->d;
    uint32_t n = (uint32_t)d->node_len;
    vector<uint32_t> tops;
    vector<uint8_t> stays;
    if (h->stays) {
        resize(tops, n, 0u);
        resize(stays, n, 0);
        stays[1] = 1;
        kp_mark(vm, &tops, &stays);
        /* the listeners' records: those of the page's nodes alone */
        for (uint32_t i = 1; i < len(h->lsn); i++) {
            uint32_t t = h->lsn[i].target;
            if (!h->lsn[i].serial || t == JS_WINDOW || (t & SH_OBJECT_TARGET) || !d->node[t].live) continue;
            script_listener_fact(vm, i, kp_top(d, &tops, t) == 1);
        }
    }
    for (uint32_t x = 2; x < n; x++) {
        if (!d->node[x].live || d->node[x].parent || (h->stays && stays[kp_top(d, &tops, x)])) continue;
        dom_destroy(d, node_handle(d, x));
    }
}
