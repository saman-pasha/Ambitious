/* src/script/parse.c -- the page as far as its parser has read it, for the scripts of the parse.

   A browser's parser stops at each script it has read and runs it: the script finds the page up to its own end tag
   (document.body is null in a script of the head, document.scripts ends with the script itself), and what comes after
   goes into the page as the script has left it. Here a page is parsed whole first, so that all its parts are fetched at
   once, as a browser's preload scanner asks for them. So, before the first of the scripts that the parser stops at
   runs, the parser's later changes to the tree are taken back (script_rewind): the DOM's log says them, with their
   details from the page's first script on (src/html/tree.c). Before each script runs, and once after the last one, they
   are made again up to its end tag (script_arrive).

   MADE AGAIN, by the parser's own rules where scripts have changed the tree meanwhile (HTML 13.2.6.1): a node goes to
   the end of the element the parser had open, which may have been emptied, moved or taken out of the page; what the
   parser puts before a table goes before it where it stands now, or to the end of the element that held it when it is
   in no tree; characters join the text node just before their place, whoever made it, or make one there. The steps are
   the parser's, one node at a time: a MutationObserver gets a record of each, and an element whose name is defined is made
   by its constructor, before it has its attributes, and has its connectedCallback run before what it holds has come.

   A SHADOW ROOT ITS MARKUP DECLARES comes with its template's start tag, after its host was made: the constructor of a
   custom element finds none. When the host has a root of its own by then, the template is an element like any other, and
   what it holds its contents.

   What is taken back is the tree alone: a node still to come is a live record in no tree, that no walk of the page
   meets. A radio button that comes checked takes its group then, whatever a script made of it meanwhile. */
#include <stdio.h>
#include <string.h>
#include <vector.pl>
#include <amb.pl>
amb_interface(dom);
amb_interface(net);
amb_interface(script);
#include "../js/js.h"
#include "../html/forms.h"
#include "host.h"
#include "script.h"

void script_slots_check(js_vm *vm);
/* src/dom/dom.c's, for a declared root the parser has not come to */
uint32_t dom_hide_root(dom_document *d, uint32_t root);
void dom_show_root(dom_document *d, uint32_t s, uint32_t host);
void dom_root_contents(dom_document *d, uint32_t s, uint32_t template_);

/* a step: a node put in or taken out, characters added, an attribute an element in the tree was given, a shadow root
   declared (parent its host, node the root, name its record's place, before its template's element) */
enum { SP_IN = 1, SP_OUT, SP_TEXT, SP_ATTR, SP_ROOT };

/* the node x, of that generation, is still there */
static int sp_there(const dom_document *d, uint32_t x, uint32_t gen) { return x && x < d->node_len && d->node[x].live && d->node[x].gen == gen; }

/* a step's nodes and their generations: node, in parent, before before (0: at its end) */
static sh_pstep sp_step(const dom_document *d, uint32_t what, uint32_t parent, uint32_t node, uint32_t before) {
    sh_pstep s;
    memset(&s, 0, sizeof s);
    s.what = what;
    s.parent = parent;
    s.pgen = parent ? d->node[parent].gen : 0;
    s.node = node;
    s.ngen = d->node[node].gen;
    s.before = before;
    s.bgen = before ? d->node[before].gen : 0;
    return s;
}

/* ---- taking back ---- */

/* the element of a declared root's template, which the parser made just before the root (the log's entry i): 0 for none */
static uint32_t sp_template(const dom_document *d, size_t i) {
    uint32_t t = i ? d->mutation[i - 1].target : 0;
    while (i && d->mutation[i - 1].op == DOM_OP_SET_ATTRIBUTE && d->mutation[i - 1].target == t) i--;
    if (!i || d->mutation[i - 1].op != DOM_OP_CREATE_ELEMENT || d->mutation[i - 1].target != t) return 0;
    return t < d->node_len && d->node[t].live && !d->node[t].parent && sh_named(d, t, "template") ? t : 0;
}
/* the log's entry i, the last change of the tree there is, taken back: its step kept, to be made again. later: the
   nodes made after it, whose record another node had before them (one the parser destroyed: a selectedcontent's old copy) */
static void sp_undo(struct js_host *h, size_t i, vector<uint8_t> *later) {
    dom_document *d = h->d;
    dom_mutation e = d->mutation[i];
    uint32_t x = e.target, c = e.other;
    if (x >= d->node_len || !d->node[x].live || (*later)[x]) return;
    if (e.op == DOM_OP_CREATE_ELEMENT || e.op == DOM_OP_CREATE_ELEMENT_NS || e.op == DOM_OP_CREATE_TEXT || e.op == DOM_OP_CREATE_COMMENT) {
        (*later)[x] = 1;
        return;
    }
    if (e.op == DOM_OP_SET_CHECKED) { dom_set_checked(d, node_handle(d, x), 0); return; }     /* (form_parsed's) */
    int node = e.op == DOM_OP_APPEND_CHILD || e.op == DOM_OP_INSERT_BEFORE || e.op == DOM_OP_REMOVE_CHILD;
    if (node && (c >= d->node_len || !d->node[c].live || (*later)[c])) return;
    if (e.op == DOM_OP_APPEND_CHILD || e.op == DOM_OP_INSERT_BEFORE) {
        if (d->node[c].parent != x) return;
        push(h->psteps, sp_step(d, SP_IN, x, c, d->node[c].next_sibling));
        dom_remove_child(d, node_handle(d, x), node_handle(d, c));
    } else if (e.op == DOM_OP_REMOVE_CHILD) {
        if (d->node[c].parent) return;
        uint32_t next = e.detail && e.detail < d->detail_len ? d->detail[e.detail].next : 0;
        if (next && (next >= d->node_len || !d->node[next].live || d->node[next].parent != x)) next = 0;
        push(h->psteps, sp_step(d, SP_OUT, x, c, 0));
        if (next) dom_insert_before(d, node_handle(d, x), node_handle(d, c), node_handle(d, next));
        else dom_append_child(d, node_handle(d, x), node_handle(d, c));
    } else if (e.op == DOM_OP_ATTACH_SHADOW) {
        uint32_t t = sp_template(d, i);
        if (!t || c >= d->node_len || !d->node[c].live || (*later)[c] || d->node[x].shadow != c) return;
        sh_pstep s = sp_step(d, SP_ROOT, x, c, t);
        s.name = dom_hide_root(d, c);
        push(h->psteps, s);
    } else if (e.op == DOM_OP_SET_DATA) {
        /* characters joined to a text node: the ones added */
        if (!d->node[x].parent || !e.detail || e.detail >= d->detail_len) return;
        amb_span old = d->detail[e.detail].old, now = d->node[x].data;
        if (now.len < old.len) return;
        sh_pstep s = sp_step(d, SP_TEXT, d->node[x].parent, x, d->node[x].next_sibling);
        s.text.off = now.off + old.len;
        s.text.len = now.len - old.len;
        push(h->psteps, s);
        vector<char> t;
        append_range(t, text_ptr(d, old), old.len);
        dom_set_data(d, node_handle(d, x), data(t), len(t));
    } else if (e.op == DOM_OP_SET_ATTRIBUTE && d->node[x].parent && c < d->attr_len && d->attr[c].live && d->attr[c].owner == x) {
        /* a second html or body tag's attributes, given to the element there is */
        sh_pstep s = sp_step(d, SP_ATTR, 0, x, 0);
        s.name = d->attr[c].name;
        s.text = d->attr[c].value;
        push(h->psteps, s);
        vector<char> n;
        append_range(n, names_ptr(d, s.name), names_len(d, s.name));
        dom_remove_attribute(d, node_handle(d, x), data(n), len(n));
    }
}

/* the parser stops at the script x and runs it: a classic script that is neither async nor put off to the parse's end,
   or an import map (kind: src/script/script.c's) */
static int sp_stops(const dom_document *d, uint32_t x, int kind) {
    if (kind == 3) return 1;
    return kind == 1 && !(sh_attr_z(d, x, "src") && (sh_attr_z(d, x, "async") || sh_attr_z(d, x, "defer")));
}

static void sp_refused(js_vm *vm, uint32_t p, uint32_t t);

/* The page taken back to the end tag of the first of its scripts that the parser stops at. xs: the scripts' elements,
   put into the order the parser ended them in; kinds: what each is; rest: how many steps are to come when each one
   runs; par: the element the parser had open at each one, which it goes on in. */
void script_rewind(js_vm *vm, vector<uint32_t> *xs, vector<uint32_t> *kinds, vector<uint32_t> *rest, vector<uint32_t> *par) {
    struct js_host *h = vm->host;
    dom_document *d = h->d;
    size_t m = len(*xs), n = d->mutation_len;
    clear(h->psteps);
    resize(*rest, m, 0u);
    resize(*par, m, 0u);
    /* where the log is at each one's end tag: after what put it, or its text, into the tree */
    vector<uint32_t> of, end;
    resize(of, d->node_len, 0u);
    resize(end, m, 0u);
    for (size_t k = 0; k < m; k++) of[(*xs)[k]] = (uint32_t)k + 1;
    for (size_t i = 0; i < n; i++) {
        dom_mutation e = d->mutation[i];
        uint32_t k = 0;
        if (e.op == DOM_OP_APPEND_CHILD || e.op == DOM_OP_INSERT_BEFORE) {
            if (e.other < len(of) && of[e.other]) { k = of[e.other]; (*par)[k - 1] = e.target; }
            else if (e.target < len(of)) k = of[e.target];
        } else if (e.op == DOM_OP_SET_DATA && e.target < d->node_len && d->node[e.target].parent) k = of[d->node[e.target].parent];
        if (k) end[k - 1] = (uint32_t)i + 1;
    }
    for (size_t j = 0; j < m; j++) if (!end[j]) end[j] = (uint32_t)n;     /* (one the log does not tell of) */
    /* in that order (theirs in the tree, but for one a table sent before it) */
    for (size_t a = 1; a < m; a++)
        for (size_t b = a; b > 0 && end[b - 1] > end[b]; b--) {
            uint32_t t = end[b]; end[b] = end[b - 1]; end[b - 1] = t;
            t = (*xs)[b]; (*xs)[b] = (*xs)[b - 1]; (*xs)[b - 1] = t;
            t = (*kinds)[b]; (*kinds)[b] = (*kinds)[b - 1]; (*kinds)[b - 1] = t;
            t = (*par)[b]; (*par)[b] = (*par)[b - 1]; (*par)[b - 1] = t;
        }
    vector<uint8_t> later;
    resize(later, d->node_len, (uint8_t)0);
    size_t first = n, k = m;
    for (size_t j = m; j > 0; j--) if (sp_stops(d, (*xs)[j - 1], (int)(*kinds)[j - 1])) first = end[j - 1];
    for (size_t i = n; ; i--) {
        while (k > 0 && end[k - 1] >= i) { (*rest)[k - 1] = (uint32_t)len(h->psteps); k--; }
        if (i <= first) break;
        sp_undo(h, i - 1, &later);
    }
    for (; k > 0; k--) (*rest)[k - 1] = (uint32_t)len(h->psteps);
    if (len(h->psteps)) form_parsed(d);
    /* what the parser said of the templates it has read by then */
    if (names_find(d, "shadowrootmode", 14))
        for (uint32_t t = script_next_deep(d, 1, 1); t; t = script_next_deep(d, t, 1)) if (d->node[t].kind == DOM_NODE_KIND_ELEMENT) sp_refused(vm, d->node[t].parent, t);
}

/* ---- made again ---- */

/* characters at the parser's place in p before before: joined to the text node just before it, or a node of their own
   (c, when it is not 0) */
static void sp_text(dom_document *d, uint32_t p, uint32_t before, uint32_t c, const char *s, size_t n) {
    uint32_t prev = before ? d->node[before].prev_sibling : d->node[p].last_child;
    if (prev && d->node[prev].kind == DOM_NODE_KIND_TEXT) {
        vector<char> t;
        append_range(t, text_ptr(d, d->node[prev].data), d->node[prev].data.len);
        append_range(t, s, n);
        dom_set_data(d, node_handle(d, prev), data(t), len(t));
        return;
    }
    dom_node_h x = c ? node_handle(d, c) : dom_create_text(d, s, n);
    if (before) dom_insert_before(d, node_handle(d, p), x, node_handle(d, before));
    else dom_append_child(d, node_handle(d, p), x);
}

/* a template that asks for a shadow root and is an element of p's like any other: why, for the console */
static void sp_refused(js_vm *vm, uint32_t p, uint32_t t) {
    const dom_document *d = vm->host->d;
    uint32_t mode = sh_named(d, t, "template") ? sh_attr_z(d, t, "shadowrootmode") : 0;
    if (!mode) return;
    const char *w = "Invalid declarative shadowrootmode attribute value. Valid values are \"open\" and \"closed\".";
    amb_span v = d->attr[mode].value;
    if ((v.len == 4 && sh_ci_eq(text_ptr(d, v), "open", 4)) || (v.len == 6 && sh_ci_eq(text_ptr(d, v), "closed", 6))) {
        if (d->node[p].kind != DOM_NODE_KIND_ELEMENT || d->node[d->node[p].parent].kind == DOM_NODE_KIND_DOCUMENT) return;
        w = d->node[p].shadow ? "A second declarative shadow root cannot be created on a host." : "This element does not support attachShadow";
    }
    script_console_error(vm, w, strlen(w));
}
/* a root declared: its host's, unless that has one of its own by now */
static void sp_root(js_vm *vm, sh_pstep s) {
    dom_document *d = vm->host->d;
    uint32_t p = s.parent, t = s.before;
    if (!sp_there(d, p, s.pgen) || !sp_there(d, t, s.bgen)) return;
    if (!d->node[p].shadow) {
        dom_show_root(d, s.name, p);
        dom_destroy(d, node_handle(d, t));
        return;
    }
    dom_root_contents(d, s.name, t);
    dom_append_child(d, node_handle(d, p), node_handle(d, t));
    sp_refused(vm, p, t);
}

static void sp_redo(js_vm *vm, sh_pstep s) {
    dom_document *d = vm->host->d;
    uint32_t p = s.parent, c = s.node, b = s.before;
    if (!sp_there(d, c, s.ngen)) return;
    if (s.what == SP_ROOT) { sp_root(vm, s); return; }
    if (s.what == SP_OUT) { sh_detach(d, c); return; }
    if (s.what == SP_ATTR) {
        for (uint32_t a = d->node[c].first_attr; a; a = d->attr[a].next) if (d->attr[a].name == s.name) return;
        vector<char> name, value;
        append_range(name, names_ptr(d, s.name), names_len(d, s.name));
        append_range(value, text_ptr(d, s.text), s.text.len);
        dom_set_attribute(d, node_handle(d, c), data(name), len(name), data(value), len(value));
        return;
    }
    /* before a table: in the element that holds it now; when none does, at the end of the one that held it */
    if (b) {
        if (sp_there(d, b, s.bgen) && d->node[b].parent) p = d->node[b].parent;
        else b = 0;
    }
    if (!b && !sp_there(d, p, s.pgen)) return;
    if (s.what == SP_TEXT) {
        vector<char> t;
        append_range(t, text_ptr(d, s.text), s.text.len);
        sp_text(d, p, b, 0, data(t), len(t));
        return;
    }
    if (d->node[c].parent) sh_detach(d, c);
    if (d->node[c].kind == DOM_NODE_KIND_TEXT) {
        vector<char> t;
        append_range(t, text_ptr(d, d->node[c].data), d->node[c].data.len);
        sp_text(d, p, b, c, data(t), len(t));
        return;
    }
    if (b) dom_insert_before(d, node_handle(d, p), node_handle(d, c), node_handle(d, b));
    else dom_append_child(d, node_handle(d, p), node_handle(d, c));
    if (sh_named(d, c, "input")) form_inserted(d, c);
    sp_refused(vm, p, c);
}

/* the parser's steps made again until rest of them are left, each one's reactions run; then the microtasks, as before a
   script the parser runs. Once the page's document has been opened anew, the parser's steps are no more */
void script_arrive(js_vm *vm, uint32_t rest) {
    struct js_host *h = vm->host;
    if (len(h->psteps) <= rest) return;
    while (len(h->psteps) > rest) {
        if (h->opened) { clear(h->psteps); return; }
        sh_pstep s = back(h->psteps);
        pop(h->psteps);
        const dom_document *d = h->d;
        int made = len(h->cdefs) && s.what == SP_IN && sp_there(d, s.node, s.ngen) && d->node[s.node].kind == DOM_NODE_KIND_ELEMENT;
        if (made && !vm->throwing) script_custom_parsed(vm, s.node, s.parent);
        sp_redo(vm, s);
        if (vm->throwing) continue;     /* the page's time is spent: what is left comes in as it is */
        if (h->mreg_live) script_observe_flush(vm);
        if (made) {
            uint32_t ran = h->ce_ran;
            script_named_now(vm);
            script_custom_flush(vm);
            if (h->ce_ran != ran) sh_checkpoint(vm);
        }
    }
    if (vm->throwing) return;
    if (h->sl_on) script_slots_check(vm);
    if (h->mreg_live || len(h->cdefs)) sh_checkpoint(vm);
}
