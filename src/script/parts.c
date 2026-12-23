/* src/script/parts.c -- what a page's elements ask for while it lives, and the events that say it came.

   The parse's parts (the sheets of its links, its images) are asked for together before any script runs
   (src/net/net.c, net_fetch_parts). A script then makes more: a bundler's loader appends a sheet's link and
   waits for its load event before it draws anything, a page sets an image's src. script_parts_look is where
   both are met: after each checkpoint it reads what the DOM's log has had since, and asks at once for what a
   link's rel, href, disabled or place in the document, or an image's src or srcset, now names. The answers'
   events are tasks of their own, load for one that came, error for one that did not (HTML 4.2.4, 4.8.4.3).

   A link that preloads (rel=preload with an as, modulepreload) is asked for only when its element has a
   listener for the answer (the sheet turned on by its preload's onload); what nobody waits for is asked for
   when it is used. A prefetch is not asked for. */
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include "../net/url.h"
#include <vector.pl>
#include <amb.pl>
#include "../js/js.h"
amb_interface(dom);
amb_interface(net);
amb_interface(script);
#include "../net/ask.h"
#include "../net/base.h"
#include "../dom/dom.h"
#include "../paint/image.h"
#include "host.h"
#include "script.h"
#include "idl.h"
#include "idl/parts.h"

int net_url_whole(const char *base, const char *ref, size_t n, int enc, vector<char> *out);
void sh_base_url_v(js_vm *vm, vector<char> *out);
int script_view_border_box(struct js_host *h, uint32_t x, double *r);
int script_view_borders(struct js_host *h, uint32_t x, double *r);
int script_view_paddings(struct js_host *h, uint32_t x, double *r);

enum { PT_NONE, PT_SHEET, PT_PRELOAD, PT_IMAGE };

/* ---- what an element asks for ---- */

/* the attribute's value of x, lower-cased, into out with a NUL after it: 0 when it has none */
static int pt_low(const dom_document *d, uint32_t x, const char *name, vector<char> *out) {
    uint32_t at = sh_attr_z(d, x, name);
    clear(*out);
    if (at) for (size_t i = 0; i < d->attr[at].value.len; i++) {
        char c = text_ptr(d, d->attr[at].value)[i];
        push(*out, c >= 'A' && c <= 'Z' ? (char)(c + 32) : c);
    }
    push(*out, 0);
    return at != 0;
}
/* whether the space-separated words of s have w */
static int pt_word(const char *s, const char *w) {
    size_t n = strlen(w);
    while (*s) {
        while (sh_ws(*s)) s++;
        size_t k = 0;
        while (s[k] && !sh_ws(s[k])) k++;
        if (k == n && memcmp(s, w, n) == 0) return 1;
        s += k;
    }
    return 0;
}
/* a listener of x for its load or its error */
static int pt_waited(js_vm *vm, uint32_t x) {
    uint32_t load = js_atom_ascii(vm, "load"), error = js_atom_ascii(vm, "error");
    for (size_t i = 0; i < len(vm->listeners); i++)
        if (vm->listeners[i].live && vm->listeners[i].target == x && (vm->listeners[i].type == load || vm->listeners[i].type == error)) return 1;
    return 0;
}
/* whether x stands in a template's contents or a further document, which ask for nothing */
static int pt_inert(const dom_document *d, uint32_t x) {
    if (!dom_of_page(d, x)) return 1;
    uint32_t r = dom_tree_root(d, x);
    for (uint32_t steps = 0; d->node[r].kind == DOM_NODE_KIND_FRAGMENT && steps < d->node_len; steps++) {
        uint32_t host = d->node[r].host;
        if (!host) return 0;
        if (d->node[host].shadow != r) return 1;
        r = dom_tree_root(d, host);
    }
    return 0;
}
/* what x asks for as it stands */
static int pt_kind(js_vm *vm, uint32_t x) {
    const dom_document *d = vm->host->d;
    if (!d->node[x].live || pt_inert(d, x)) return PT_NONE;
    if (sh_named(d, x, "img")) {
        uint32_t s = sh_attr_z(d, x, "src"), t = sh_attr_z(d, x, "srcset");
        return s || (t && d->attr[t].value.len) ? PT_IMAGE : PT_NONE;
    }
    if (!sh_named(d, x, "link") || !sh_connected(d, x)) return PT_NONE;
    uint32_t at = sh_attr_z(d, x, "href");
    if (!at || !d->attr[at].value.len) return PT_NONE;
    vector<char> rel, as;
    if (!pt_low(d, x, "rel", &rel)) return PT_NONE;
    if (pt_word(data(rel), "stylesheet")) return sh_attr_z(d, x, "disabled") ? PT_NONE : PT_SHEET;
    if (pt_word(data(rel), "modulepreload")) return pt_waited(vm, x) ? PT_PRELOAD : PT_NONE;
    if (!pt_word(data(rel), "preload")) return PT_NONE;
    /* what Chromium preloads; it asks for no film, sound or document so */
    static const char *const known[] = { "fetch", "font", "image", "script", "style", "track" };
    pt_low(d, x, "as", &as);
    for (size_t i = 0; i < sizeof known / sizeof known[0]; i++) if (strcmp(data(as), known[i]) == 0) return pt_waited(vm, x) ? PT_PRELOAD : PT_NONE;
    return PT_NONE;
}

/* ---- their events ---- */

/* whether the answer r is what its element asked for: a sheet that came, an image that is one */
static int pt_came(const struct js_host *h, uint32_t r, int kind) {
    const net_loader *l = h->nt;
    if (!r || r >= l->resource_len || l->resource[r].outcome != NET_OUTCOME_OK) return 0;
    if (kind != PT_IMAGE) return 1;
    uint32_t w = 0, hh = 0;
    amb_span b = l->resource[r].body, t = l->resource[r].type;
    if (t.len >= 9 && memcmp(text_ptr(l, t), "image/svg", 9) == 0) return 1;
    return b.len && amb_image_size((const uint8_t *)bytes_ptr(l, b), b.len, &w, &hh) && w && hh;
}
/* the promises decode() gave for x before the place before of the DOM's log, settled: it came, or it did not. The list
   holds each with the place it was given at */
static void pt_decoded(js_vm *vm, uint32_t x, int ok, uint32_t before) {
    uint32_t w = x < len(vm->wrappers) ? vm->wrappers[x] : 0;
    if (!w || vm->objs[w].kind != JK_HOST || vm->objs[w].a != x) return;
    jv l = idl_field(vm, w, KEPT_decodes);
    if (!jv_is_obj(l)) return;
    uint32_t n = vm->objs[jv_idx(l)].b, k = 0;
    for (uint32_t i = 0; i + 1 < n; i += 2) {
        jv p = js_array_get(vm, jv_idx(l), i), at = js_array_get(vm, jv_idx(l), i + 1), v = JV_UNDEF;
        if (jv_dbl(at) >= before) {
            js_array_set(vm, jv_idx(l), k++, p);
            js_array_set(vm, jv_idx(l), k++, at);
            continue;
        }
        if (!ok) {
            sh_dom_error(vm, "EncodingError", "The source image cannot be decoded.");
            v = vm->exception;
            vm->throwing = 0;
        }
        js_promise_settle(vm, jv_idx(p), !ok, v);
    }
    js_array_set_length(vm, jv_idx(l), k);
}
static void pt_event(js_vm *vm, uint32_t x, uint32_t r, int kind, int now) {
    struct js_host *h = vm->host;
    sh_part_event e;
    e.x = x;
    e.gen = h->d->node[x].gen;
    e.ok = (uint32_t)pt_came(h, r, kind);
    e.r = kind == PT_SHEET || kind == PT_IMAGE ? r : 0;
    e.done = 0;
    push(h->pt_events, e);
    if (!now) sh_task(vm, 0, SH_TASK_PART, (uint32_t)len(h->pt_events) - 1);
}
/* the console's lines of one that did not come */
static void pt_lines(js_vm *vm, uint32_t r, int kind) {
    const net_loader *l = vm->host->nt;
    if (!r || l->resource[r].outcome == NET_OUTCOME_OK || l->resource[r].outcome == NET_OUTCOME_BAD_URL) return;
    net_kind k = l->resource[r].kind;
    script_net_lines(vm, r, k == NET_KIND_STYLESHEET ? "CSS stylesheet" : kind == PT_IMAGE || k == NET_KIND_IMAGE ? "image" :
                            k == NET_KIND_SCRIPT ? "script" : "link element resource", NL_BOTH);
}
/* the event i fired, unless its element asks for something else by now */
static void pt_fire(js_vm *vm, uint32_t i) {
    struct js_host *h = vm->host;
    if (i >= len(h->pt_events) || h->pt_events[i].done) return;
    h->pt_events[i].done = 1;
    uint32_t x = h->pt_events[i].x, r = h->pt_events[i].r, ok = h->pt_events[i].ok;
    if (!h->d->node[x].live || h->d->node[x].gen != h->pt_events[i].gen) return;
    if (r && h->nt->resource[r].elem.index != x) return;
    /* a picture is decoded once it came; one that did not is told first */
    if (!ok) { pt_decoded(vm, x, 0, ~0u); sh_checkpoint(vm); vm->throwing = 0; }
    sh_fire(vm, x, ok ? "load" : "error", 0);
    if (ok) pt_decoded(vm, x, 1, ~0u);
}
void script_part_task(js_vm *vm, uint32_t i) { pt_fire(vm, i); }

/* ---- asked for ---- */

/* the element x's part of a kind: its record, 0 for none */
static uint32_t pt_record(const struct js_host *h, uint32_t x, int kind) {
    const net_loader *l = h->nt;
    net_kind k = kind == PT_IMAGE ? NET_KIND_IMAGE : NET_KIND_STYLESHEET;
    for (uint32_t r = l->resource_len; r-- > 1;) if (l->resource[r].live && l->resource[r].elem.index == x && l->resource[r].kind == k) return r;
    return 0;
}
/* x's parts let go: it names another now, or nothing */
static void pt_release(struct js_host *h, uint32_t x) {
    if (sh_named(h->d, x, "link")) script_cssom_part(h, x);
    dom_node_h none = { 0, 0, 0 };
    for (uint32_t r = 1; r < h->nt->resource_len; r++)
        if (h->nt->resource[r].live && h->nt->resource[r].elem.index == x &&
            (h->nt->resource[r].kind == NET_KIND_IMAGE || h->nt->resource[r].kind == NET_KIND_STYLESHEET)) h->nt->resource[r].elem = none;
}
/* a preload's: its URL asked for as a request of its own, as what it is for (a use of it later shares the answer) */
static uint32_t pt_preload(js_vm *vm, uint32_t x) {
    struct js_host *h = vm->host;
    uint32_t at = sh_attr_z(h->d, x, "href");
    vector<char> base, ref, url, as, rel;
    pt_low(h->d, x, "as", &as);
    pt_low(h->d, x, "rel", &rel);
    int module = pt_word(data(rel), "modulepreload");
    net_kind kind = module || strcmp(data(as), "script") == 0 ? NET_KIND_SCRIPT : strcmp(data(as), "style") == 0 ? NET_KIND_STYLESHEET :
                    strcmp(data(as), "image") == 0 ? NET_KIND_IMAGE : NET_KIND_OTHER;
    amb_span v = h->d->attr[at].value;
    append_range(ref, text_ptr(h->d, v), v.len);
    sh_base_url_v(vm, &base);
    push(base, 0);
    if (!net_url_whole(data(base), data(ref), len(ref), h->charset - 1, &url)) return 0;
    net_ask ask;
    net_ask_of(h->d, x, &ask);
    if (module && ask.mode != NET_MODE_CORS) { ask.mode = NET_MODE_CORS; ask.credentials = NET_CREDENTIALS_SAME_ORIGIN; ask.flags |= ASK_ORIGIN; }
    if (strcmp(data(as), "font") == 0) ask.flags |= ASK_FONT;
    net_resource_h r = net_fetch_as(h->nt, data(url), len(url), kind, &ask, "GET", "", 0, "", 0, h->page, "");
    return r.index;
}

/* x listed once: how, whether by more than its own attributes (a link put in or taken out), and the place in the log of
   the last change of those */
static void pt_list(vector<uint32_t> *out, vector<uint32_t> *how, uint32_t x, int moved, uint32_t at) {
    size_t k = 0;
    while (k < len(*out) && (*out)[k] != x) k++;
    if (k == len(*out)) { push(*out, x); push(*how, 0u); push(*how, 0u); }
    if (moved) (*how)[2 * k] = 1;
    else (*how)[2 * k + 1] = at;
}
/* the images of a tree, its shadow trees' too: listed as moved */
static void pt_images(const dom_document *d, uint32_t top, uint32_t img, vector<uint32_t> *out, vector<uint32_t> *how) {
    for (uint32_t x = top; x; x = sh_next_in(d, x, top)) {
        if (d->node[x].kind != DOM_NODE_KIND_ELEMENT) continue;
        if (d->node[x].name == img) pt_list(out, how, x, 1, 0);
        if (d->node[x].shadow) pt_images(d, d->node[x].shadow, img, out, how);
    }
}
/* what the DOM's log has had since the last look: the links and images whose own attributes were set or taken away,
   the images that came from another document (or went to one), and the links the document has more or fewer of, in the
   log's order */
static void pt_changed(js_vm *vm, vector<uint32_t> *out, vector<uint32_t> *how) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    uint32_t link = names_find(d, "link", 4), img = names_find(d, "img", 3);
    size_t from = h->pt_pos, n = d->mutation_len;
    h->pt_pos = (uint32_t)n;
    if (!link && !img) return;
    static const char *const names[] = { "rel", "href", "as", "disabled", "crossorigin", "src", "srcset", "sizes" };
    uint32_t atoms[8];
    for (int k = 0; k < 8; k++) atoms[k] = names_find(d, names[k], strlen(names[k]));
    for (size_t i = from; i < n; i++) {
        dom_mutation e = d->mutation[i];
        uint32_t x = e.target;
        int moved = 0;
        if (dom_op_sets(e.op) || dom_op_unsets(e.op)) {
            uint32_t nm = d->node[x].name;
            if (d->node[x].kind != DOM_NODE_KIND_ELEMENT || (nm != link && nm != img)) continue;
            /* the attribute's name, where it is still there: any other change of it is no matter */
            uint32_t a = e.other && e.other < d->attr_len && d->attr[e.other].live ? d->attr[e.other].name : 0;
            int mine = !a;
            for (int k = 0; k < 8 && !mine; k++) mine = atoms[k] && a == atoms[k];
            if (!mine) continue;
            if (nm == link) {
                int known = 0;
                for (size_t k = 0; k < len(h->pt_links) && !known; k++) known = h->pt_links[k] == x;
                if (!known) { push(h->pt_links, x); push(h->pt_there, 0u); }
            }
        } else if ((e.op == DOM_OP_APPEND_CHILD || e.op == DOM_OP_INSERT_BEFORE) && e.other && d->node[e.other].name == link) { x = e.other; moved = 1; }
        else if (e.op == DOM_OP_ADOPT && img && d->node[x].live) { pt_images(d, x, img, out, how); continue; }
        else continue;
        pt_list(out, how, x, moved, (uint32_t)i);
    }
    /* the links that came into the document, or left it, with what they stand in */
    for (size_t k = 0; k < len(h->pt_links); k++) {
        uint32_t x = h->pt_links[k], there = d->node[x].live && sh_connected(d, x) ? 1u : 0u;
        if (there == h->pt_there[k]) continue;
        h->pt_there[k] = there;
        pt_list(out, how, x, 1, 0);
    }
}
/* whether the link x still names the sheet it has, by the address it was asked for */
static int pt_same_sheet(js_vm *vm, uint32_t x) {
    struct js_host *h = vm->host;
    uint32_t r = pt_record(h, x, PT_SHEET), at = sh_attr_z(h->d, x, "href");
    vector<char> base, ref, url;
    if (!r || !at) return 0;
    append_range(ref, text_ptr(h->d, h->d->attr[at].value), h->d->attr[at].value.len);
    sh_base_url_v(vm, &base);
    push(base, 0);
    if (!net_url_whole(data(base), data(ref), len(ref), h->charset - 1, &url)) return 0;
    amb_span u = h->nt->resource[r].url;
    return u.len == len(url) && memcmp(text_ptr(h->nt, u), data(url), u.len) == 0;
}

/* ---- an image's members (src/script/idl/parts.pl) ---- */

/* whether what x names is still to come: a change of it not looked at yet, or its event still due; what the page's
   markup names, until the window's load */
static int pt_pending(js_vm *vm, uint32_t x) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    if (pt_kind(vm, x) != PT_IMAGE) return 0;
    for (size_t i = h->pt_on ? h->pt_pos : d->mutation_len; i < d->mutation_len; i++) {
        dom_mutation e = d->mutation[i];
        if (e.op == DOM_OP_ADOPT && e.target < d->node_len && d->node[e.target].live && dom_of_page(d, x)) {
            uint32_t y = x;
            while (y && y != e.target) y = d->node[y].parent;
            if (y) return 1;
        }
        if (e.target != x || !(dom_op_sets(e.op) || dom_op_unsets(e.op))) continue;
        uint32_t a = e.other && e.other < d->attr_len && d->attr[e.other].live ? d->attr[e.other].name : 0;
        if (!a || names_is(d, a, "src", 3) || names_is(d, a, "srcset", 6)) return 1;
    }
    for (size_t i = len(h->pt_events); i-- > 0;) if (h->pt_events[i].x == x) return !h->pt_events[i].done;
    return h->ready < 3;
}
/* its picture's size, in CSS pixels: none (0, 0) until it came, or when it did not */
static uint32_t pt_natural(js_vm *vm, uint32_t x, int tall) {
    struct js_host *h = vm->host;
    if (pt_kind(vm, x) != PT_IMAGE || pt_pending(vm, x)) return 0;
    uint32_t r = pt_record(h, x, PT_IMAGE);
    return pt_came(h, r, PT_IMAGE) ? tall ? h->nt->resource[r].height : h->nt->resource[r].width : 0;
}
/* width and height: as it is laid out; else the attribute's number, else its picture's */
static double pt_side(js_vm *vm, uint32_t x, int tall) {
    struct js_host *h = vm->host;
    double r[4], b[4], p[4];
    if (script_view_border_box(h, x, r) && script_view_borders(h, x, b) && script_view_paddings(h, x, p))
        return tall ? r[3] - b[0] - b[2] - p[0] - p[2] : r[2] - b[1] - b[3] - p[1] - p[3];
    uint32_t at = sh_attr_z(h->d, x, tall ? "height" : "width"), v = 0, some = 0;
    amb_span t = { 0, 0 };
    if (at) t = h->d->attr[at].value;
    for (uint32_t i = 0; i < t.len; i++) {
        char c = text_ptr(h->d, t)[i];
        if (c < '0' || c > '9') { if (some || !sh_ws(c)) break; continue; }
        v = v < 100000000 ? v * 10 + (uint32_t)(c - '0') : v;
        some = 1;
    }
    return some ? v : pt_natural(vm, x, tall);
}
jv script_parts_get(js_vm *vm, uint32_t m, uint32_t o) {
    uint32_t x = sh_node(vm, jv_obj(o), 1);
    if (!x) return JV_HOLE;
    if (m == HTMLImageElement_complete) return jv_bool(!pt_pending(vm, x));
    if (m == HTMLImageElement_naturalWidth || m == HTMLImageElement_naturalHeight) return jv_num(pt_natural(vm, x, m == HTMLImageElement_naturalHeight));
    return jv_num((double)(int64_t)(pt_side(vm, x, m == HTMLImageElement_height) + 0.5));
}
/* an unsigned long given to an attribute: one past 2^31 - 1 is 0 (HTML 2.6.1) */
static int pt_set_side(js_vm *vm, uint32_t x, const char *name, jv v) {
    uint32_t n;
    char t[16];
    if (!sh_index_arg(vm, v, &n)) return 0;
    snprintf(t, sizeof t, "%u", n > 0x7FFFFFFFu ? 0u : n);
    return script_attr_put(vm, x, 0, "", 0, name, strlen(name), t, strlen(t));
}
void script_parts_set(js_vm *vm, uint32_t m, uint32_t o, jv v) {
    uint32_t x = sh_node(vm, jv_obj(o), 1);
    if (x) pt_set_side(vm, x, m == HTMLImageElement_height ? "height" : "width", v);
}
/* decode(): settled by whether the image came, once it has */
jv script_parts_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    (void)m; (void)args; (void)argc;
    uint32_t x = sh_node(vm, jv_obj(o), 1);
    if (!x) return JV_HOLE;
    struct js_host *h = vm->host;
    uint32_t p = js_promise_new(vm);
    jv l = idl_field(vm, o, KEPT_decodes);
    if (!jv_is_obj(l)) { l = jv_obj(js_array_new(vm, 0)); idl_set_field(vm, o, KEPT_decodes, l); }
    js_array_push(vm, jv_idx(l), jv_obj(p));
    js_array_push(vm, jv_idx(l), jv_num((double)h->d->mutation_len));
    if (!pt_pending(vm, x)) pt_decoded(vm, x, pt_kind(vm, x) == PT_IMAGE && pt_came(h, pt_record(h, x, PT_IMAGE), PT_IMAGE), ~0u);
    return jv_obj(p);
}
/* new Image(width, height) */
jv script_parts_new(js_vm *vm, uint32_t m, uint32_t iface, uint32_t args, uint32_t argc, jv newt) {
    (void)m; (void)iface; (void)newt;
    dom_node_h i = dom_create_element(vm->host->d, "img", 3);
    if (argc > 0 && !pt_set_side(vm, i.index, "width", js_arg(vm, args, argc, 0))) return JV_HOLE;
    if (argc > 1 && !pt_set_side(vm, i.index, "height", js_arg(vm, args, argc, 1))) return JV_HOLE;
    return sh_wrap(vm, i.index);
}

/* ---- the looks: after a checkpoint, as the parse's scripts begin, before the window's load ---- */

void script_parts_look(js_vm *vm) {
    struct js_host *h = vm->host;
    if (!h->pt_on || h->pt_pos == h->d->mutation_len || !h->page || h->navigated) return;
    vector<uint32_t> xs, how, want;
    vector<int> kinds;
    pt_changed(vm, &xs, &how);
    if (!len(xs)) return;
    for (size_t i = 0; i < len(xs); i++) {
        int k = pt_kind(vm, xs[i]);
        if (k == PT_SHEET && !how[2 * i] && pt_same_sheet(vm, xs[i])) continue;
        if (sh_named(h->d, xs[i], "img")) pt_decoded(vm, xs[i], 0, how[2 * i + 1] + 1);
        if (k != PT_PRELOAD) pt_release(h, xs[i]);
        if (k == PT_NONE) continue;
        push(kinds, k);
        push(want, xs[i]);
    }
    if (!len(want)) return;
    script_base_sync(vm);
    net_fetch_late(h->nt, h->d, resource_handle(h->nt, h->page), h->denied, data(want), len(want));
    for (size_t i = 0; i < len(want); i++) {
        uint32_t r = kinds[i] == PT_PRELOAD ? pt_preload(vm, want[i]) : pt_record(h, want[i], kinds[i]);
        /* (an address that is none has no sheet, and no event) */
        if (kinds[i] == PT_SHEET && (!r || h->nt->resource[r].outcome == NET_OUTCOME_BAD_URL)) continue;
        pt_lines(vm, r, kinds[i]);
        pt_event(vm, want[i], r, kinds[i], 0);
    }
}

/* the parse's parts, as its scripts begin: its links known; from here on the log is looked at */
void script_parts_begin(js_vm *vm) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    if (h->pt_on) return;
    h->pt_on = 1;
    h->pt_pos = (uint32_t)d->mutation_len;
    if (!names_find(d, "link", 4)) return;
    for (uint32_t x = 1; x < d->node_len; x++)
        if (d->node[x].live && sh_named(d, x, "link")) { push(h->pt_links, x); push(h->pt_there, sh_connected(d, x) ? 1u : 0u); }
}
/* the events the window's load waits for: of the parse's sheets, preloads and images, in the document's order, then of
   what its scripts asked for since */
void script_parts_load(js_vm *vm) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    if (!h->pt_on || !h->page) return;
    vector<uint32_t> xs;
    if (names_find(d, "link", 4) || names_find(d, "img", 3))
        for (uint32_t x = sh_next_in(d, 1, 1); x; x = sh_next_in(d, x, 1)) if (sh_named(d, x, "link") || sh_named(d, x, "img")) push(xs, x);
    for (size_t i = 0; i < len(xs); i++) {
        uint32_t x = xs[i];
        if (!d->node[x].live) continue;
        /* one a script had asked for anew has its own event waiting */
        int asked = 0;
        for (size_t k = 0; k < len(h->pt_events) && !asked; k++) asked = h->pt_events[k].x == x;
        int kind = asked ? PT_NONE : pt_kind(vm, x);
        if (kind == PT_NONE) continue;
        uint32_t r = kind == PT_PRELOAD ? pt_preload(vm, x) : pt_record(h, x, kind);
        if (kind == PT_SHEET && (!r || h->nt->resource[r].outcome == NET_OUTCOME_BAD_URL)) continue;
        /* (the sheets' were told where the parser met them) */
        if (kind != PT_SHEET) pt_lines(vm, r, kind);
        pt_event(vm, x, r, kind, 1);
        pt_fire(vm, (uint32_t)len(h->pt_events) - 1);
        vm->throwing = 0;
        sh_checkpoint(vm);
        vm->throwing = 0;
    }
    /* and those the scripts, or these events' listeners, asked for: each may ask for more, but not without end */
    for (size_t i = 0; i < len(h->pt_events) && i < 100000 && vm->throwing != 2; i++) {
        if (h->pt_events[i].done) continue;
        pt_fire(vm, (uint32_t)i);
        vm->throwing = 0;
        sh_checkpoint(vm);
        vm->throwing = 0;
    }
}
