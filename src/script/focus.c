/* src/script/focus.c -- the element that has focus (HTML 6.6), as Chromium has it.

   WHAT TAKES IT. An element of the document that is rendered, visible and in nothing inert, and that is a control not
   disabled, a link (in an editing host only by a tabindex), a details' summary, an editing host, a frame, a media element
   with controls, an open dialog, or anything with a valid tabindex; an image map's area while an image shows the map. A
   shadow host that delegates its focus gives it to the first element of its tree that takes it, one with autofocus before
   the others; a label to its control.

   HOW IT MOVES. Nothing has it while the element that had it hears so: change (what the user typed into it: input.c), blur,
   focusout, DOMFocusOut. A listener that gives it to another has the last word. The one it goes to is asked again then, has
   it, and hears focus, focusin, DOMFocusIn, as long as it still has it.

   HOW IT IS LOST. A node about to leave its place takes it away before the tree changes, so that its listeners see it where
   it was (the script_focus_leaves of who takes it out). The element's own hidden, tabindex and contenteditable end it with
   the call that changed them, read from the DOM's log at the call's end (script_focus_changed). Whatever else makes it one
   that takes none (disabled, inert, not shown any more, a link without href) ends it with the next frame, after its
   animation callbacks: the clock's next step past it asks (script_focus_frame), and only when the log had a change of the
   element, of what holds it, or of a style element. The first frame gives it to the first element with autofocus. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <vector.pl>
#include <amb.pl>
amb_interface(dom);
amb_interface(net);
amb_interface(script);
#include "../js/js.h"
#include "../dom/dom.h"
#include "../html/forms.h"
#include "host.h"
#include "script.h"
#include "idl.h"
#include "idl/input.h"

int script_view_rendered(struct js_host *h, uint32_t x);
int script_view_visible(struct js_host *h, uint32_t x);
int script_view_style(struct js_host *h, uint32_t x, const char *name, size_t n, vector<char> *out);

/* ---- what takes focus ---- */

int script_tabindex(const dom_document *d, uint32_t x, int *ok) {
    uint32_t at = sh_attr_z(d, x, "tabindex");
    *ok = 0;
    if (!at) return 0;
    const char *p = text_ptr(d, d->attr[at].value);
    size_t n = d->attr[at].value.len, i = 0;
    while (i < n && sh_ws(p[i])) i++;
    int neg = i < n && p[i] == '-';
    if (i < n && (p[i] == '-' || p[i] == '+')) i++;
    if (i >= n || p[i] < '0' || p[i] > '9') return 0;
    long v = 0;
    while (i < n && p[i] >= '0' && p[i] <= '9' && v < 100000000) v = v * 10 + (p[i++] - '0');
    *ok = 1;
    return (int)(neg ? -v : v);
}
/* what x's contenteditable says: 1 editable ("", true, plaintext-only), -1 not (false), 0 nothing */
static int fo_edit(const dom_document *d, uint32_t x) {
    uint32_t at = sh_is_elem(d, x) && d->node[x].ns == DOM_NAMESPACE_HTML ? sh_attr_z(d, x, "contenteditable") : 0;
    if (!at) return 0;
    amb_span v = d->attr[at].value;
    const char *p = text_ptr(d, v);
    if (!v.len || (v.len == 4 && sh_ci_eq(p, "true", 4)) || (v.len == 14 && sh_ci_eq(p, "plaintext-only", 14))) return 1;
    return v.len == 5 && sh_ci_eq(p, "false", 5) ? -1 : 0;
}
static int fo_editable(const dom_document *d, uint32_t x) {
    int e = 0;
    for (uint32_t y = x; y && !e; y = d->node[y].parent) e = fo_edit(d, y);
    return e > 0;
}
static int fo_delegates(const dom_document *d, uint32_t x) {
    uint32_t r = d->node[x].shadow;
    for (uint32_t s = 1; r && s < d->shadow_len; s++) if (d->shadow[s].live && d->shadow[s].root == r) return d->shadow[s].delegates_focus != 0;
    return 0;
}
/* x takes none, whatever its tabindex: a disabled control, a hidden input, an option of a menu, a host that delegates */
static int fo_off(const struct js_host *h, uint32_t x) {
    const dom_document *d = h->d;
    if (d->node[x].ns != DOM_NAMESPACE_HTML) return 0;
    if (sh_named(d, x, "input") && form_input_type(d, x) == FORM_HIDDEN) return 1;
    if (sh_named(d, x, "input") || sh_named(d, x, "button") || sh_named(d, x, "select") || sh_named(d, x, "textarea")) return form_disabled(d, x);
    if (sh_named(d, x, "option") || sh_named(d, x, "optgroup")) {
        uint32_t s = d->node[x].parent, size;
        while (s && !sh_named(d, s, "select")) s = d->node[s].parent;
        size = s ? sh_attr_z(d, s, "size") : 0;
        if (s && !sh_attr_z(d, s, "multiple") && (!size || d->attr[size].value.len < 1 || (d->attr[size].value.len == 1 && *text_ptr(d, d->attr[size].value) < '2'))) return 1;
        return sh_attr_z(d, x, "disabled") != 0;
    }
    return fo_delegates(d, x) || (script_custom_face(h, x) && form_disabled(d, x));
}
/* x takes it by what it is */
static int fo_native(const dom_document *d, uint32_t x) {
    if (d->node[x].ns == DOM_NAMESPACE_SVG) return names_is(d, d->node[x].name, "a", 1) && (sh_attr_z(d, x, "href") || sh_attr_z(d, x, "xlink:href"));
    if (d->node[x].ns != DOM_NAMESPACE_HTML) return 0;
    if (sh_named(d, x, "a")) return sh_attr_z(d, x, "href") && !fo_editable(d, x);
    if (sh_named(d, x, "area")) return sh_attr_z(d, x, "href") != 0;
    if (sh_named(d, x, "input") || sh_named(d, x, "button") || sh_named(d, x, "select") || sh_named(d, x, "textarea") || sh_named(d, x, "iframe")) return 1;
    if (sh_named(d, x, "summary")) {
        uint32_t p = d->node[x].parent, y = d->node[x].prev_sibling;
        while (y && !sh_named(d, y, "summary")) y = d->node[y].prev_sibling;
        return p && !y && sh_named(d, p, "details");
    }
    if (sh_named(d, x, "audio") || sh_named(d, x, "video")) return sh_attr_z(d, x, "controls") != 0;
    if (sh_named(d, x, "dialog")) return sh_attr_z(d, x, "open") != 0;
    if (sh_named(d, x, "embed")) return sh_attr_z(d, x, "src") != 0;
    uint32_t ty = sh_named(d, x, "object") ? sh_attr_z(d, x, "type") : 0;
    if (sh_named(d, x, "object")) return !ty || (d->attr[ty].value.len > 5 && sh_ci_eq(text_ptr(d, d->attr[ty].value), "text/", 5));
    return fo_edit(d, x) > 0 && !fo_editable(d, d->node[x].parent);
}
static int fo_takes(const struct js_host *h, uint32_t x) {
    int ok = 0;
    script_tabindex(h->d, x, &ok);
    return (ok || fo_native(h->d, x)) && !fo_off(h, x);
}
/* a usemap attribute's value is # and that of attribute at */
static int fo_uses(const dom_document *d, uint32_t u, uint32_t at) {
    if (!at) return 0;
    amb_span a = d->attr[u].value, b = d->attr[at].value;
    return b.len && a.len == b.len + 1 && text_ptr(d, a)[0] == '#' && memcmp(text_ptr(d, a) + 1, text_ptr(d, b), b.len) == 0;
}
/* an image of the document shows the map that x, an area, is of (by its name, by its id too) */
static int fo_mapped(struct js_host *h, uint32_t x) {
    const dom_document *d = h->d;
    uint32_t m = d->node[x].parent, top = dom_tree_root(d, x);
    while (m && !sh_named(d, m, "map")) m = d->node[m].parent;
    if (!m) return 0;
    uint32_t name = sh_attr_z(d, m, "name"), id = sh_attr_z(d, m, "id");
    for (uint32_t c = sh_next_in(d, top, top); c; c = sh_next_in(d, c, top)) {
        uint32_t u = sh_named(d, c, "img") ? sh_attr_z(d, c, "usemap") : 0;
        if (u && (fo_uses(d, u, name) || fo_uses(d, u, id)) && script_view_rendered(h, c) && script_view_visible(h, c)) return 1;
    }
    return 0;
}
/* x is in something inert, or in what a media element shows where there is none */
static int fo_barred(const dom_document *d, uint32_t x) {
    uint32_t inert = names_find(d, "inert", 5) ? sh_attr_z(d, x, "inert") : 0;
    if (inert && d->node[x].ns == DOM_NAMESPACE_HTML) return 1;
    for (uint32_t y = dom_flat_parent(d, x); y && y != 1; y = dom_flat_parent(d, y)) {
        if (sh_named(d, y, "video") || sh_named(d, y, "audio")) return 1;
        if (d->node[y].ns == DOM_NAMESPACE_HTML && sh_attr_z(d, y, "inert")) return 1;
    }
    return 0;
}
int script_focusable(js_vm *vm, uint32_t x) {
    struct js_host *h = vm->host;
    if (!sh_is_elem(h->d, x) || !sh_connected(h->d, x) || !fo_takes(h, x)) return 0;
    dom_flatten(h->d);
    if (fo_barred(h->d, x)) return 0;
    /* the element a user clicks, and what holds it, are rendered */
    for (uint32_t y = h->pt_lazy; y; y = h->d->node[y].parent) if (y == x) return 1;
    sh_view(vm);
    if (sh_named(h->d, x, "area")) return fo_mapped(h, x);
    if (!script_view_rendered(h, x) || !script_view_visible(h, x)) return 0;
    vector<char> disp;
    script_view_style(h, x, "display", 7, &disp);
    return !(len(disp) == 8 && memcmp(data(disp), "contents", 8) == 0);
}

/* y is x or in what x holds, its shadow trees too */
static int fo_holds(const dom_document *d, uint32_t x, uint32_t y) {
    while (y && y != x) y = d->node[y].parent ? d->node[y].parent : dom_shadow_root_host(d, y);
    return y != 0;
}
/* the element that has it, 0 for none: one destroyed or out of the document has it no longer */
static uint32_t fo_now(struct js_host *h) {
    const dom_document *d = h->d;
    uint32_t x = h->focus;
    if (x && (x >= d->node_len || !d->node[x].live || d->node[x].gen != h->focus_gen || !sh_connected(d, x))) h->focus = 0;
    return h->focus;
}
static uint32_t fo_area(js_vm *vm, uint32_t x, int depth);
/* the first element of the tree of root that takes it, one with autofocus first */
static uint32_t fo_delegate(js_vm *vm, uint32_t root, int depth) {
    const dom_document *d = vm->host->d;
    for (int all = 0; all < 2; all++)
        for (uint32_t c = sh_next_in(d, root, root); c; c = sh_next_in(d, c, root)) {
            if (!sh_is_elem(d, c) || (!all && !sh_attr_z(d, c, "autofocus")) || (!fo_takes(vm->host, c) && !fo_delegates(d, c))) continue;
            uint32_t y = fo_area(vm, c, depth + 1);
            if (y) return y;
        }
    return 0;
}
/* the element that has focus when x is given it, x itself or what x delegates it to: 0 for none */
static uint32_t fo_area(js_vm *vm, uint32_t x, int depth) {
    struct js_host *h = vm->host;
    if (script_focusable(vm, x)) return x;
    if (depth > 32 || !sh_is_elem(h->d, x) || !sh_connected(h->d, x) || !fo_delegates(h->d, x)) return 0;
    uint32_t now = fo_now(h);
    return now && fo_holds(h->d, x, now) ? now : fo_delegate(vm, h->d->node[x].shadow, depth);
}

/* ---- it moves ---- */

/* one of its events at target, the other element its related target; those of old names (DOMFocusIn, DOMFocusOut) only when
   something listens */
static void fo_fire(js_vm *vm, uint32_t target, const char *type, uint32_t bubbles, uint32_t other) {
    if (vm->throwing || (type[0] == 'D' && !script_heard(vm, type))) return;
    jv ev = sh_event_of(vm, IDL_FocusEvent, js_atom_ascii(vm, type), EV_TRUSTED | EV_COMPOSED | bubbles);
    idl_set_field(vm, jv_idx(ev), UIEvent_view, jv_obj(vm->global));
    if (other) idl_set_field(vm, jv_idx(ev), FocusEvent_relatedTarget, sh_wrap(vm, other));
    sh_dispatch(vm, target, ev);
}
/* what of x's attributes makes it take focus, or did not stop it: compared when they change */
static uint32_t fo_marks(const dom_document *d, uint32_t x) {
    int tab = 0;
    script_tabindex(d, x, &tab);
    return (tab ? 1u : 0) | (fo_edit(d, x) > 0 ? 2u : 0);
}
/* focus from the element that has it to another (0: to none) */
static void fo_move(js_vm *vm, uint32_t to) {
    struct js_host *h = vm->host;
    uint32_t from = fo_now(h);
    h->focus = 0;
    if (from) {
        script_field_changed(vm, from);
        fo_fire(vm, from, "blur", 0, to);
        if (h->focus) to = 0;
        fo_fire(vm, from, "focusout", EV_BUBBLES, to);
        if (h->focus) to = 0;
        fo_fire(vm, from, "DOMFocusOut", EV_BUBBLES, to);
    }
    if (h->focus || !to || vm->throwing || !script_focusable(vm, to)) return;
    h->focus = to;
    h->focus_gen = h->d->node[to].gen;
    h->focus_pos = (uint32_t)h->d->mutation_len;
    h->focus_by = fo_marks(h->d, to);
    h->focus_at = 0;
    h->fedit = 0;
    fo_fire(vm, to, "focus", 0, from);
    if (h->focus == to) fo_fire(vm, to, "focusin", EV_BUBBLES, from);
    if (h->focus == to) fo_fire(vm, to, "DOMFocusIn", EV_BUBBLES, from);
}
int script_focus(js_vm *vm, uint32_t x) {
    struct js_host *h = vm->host;
    uint32_t to = fo_area(vm, x, 0), ctl = to || !sh_named(h->d, x, "label") ? 0 : sh_labeled(h->d, x);
    if (ctl) to = fo_area(vm, ctl, 0);
    if (!to || to == fo_now(h)) return 0;
    fo_move(vm, to);
    return 1;
}
void script_blur(js_vm *vm, uint32_t x) {
    uint32_t now = fo_now(vm->host);
    if (now && script_retarget(vm->host->d, now, x) == x) fo_move(vm, 0);
}
uint32_t script_active(js_vm *vm) {
    const dom_document *d = vm->host->d;
    uint32_t now = fo_now(vm->host), html = now ? 0 : sh_elem_child(d, 1, 0), body = 0;
    for (uint32_t c = html ? d->node[html].first_child : 0; c && !body; c = d->node[c].next_sibling) if (sh_named(d, c, "body")) body = c;
    return now ? now : body;
}

/* ---- it is lost ---- */

int script_focus_leaves(js_vm *vm, uint32_t x) {
    struct js_host *h = vm->host;
    uint32_t p = h->d->node[x].parent, now = h->focus && p ? fo_now(h) : 0;
    if (!now || !fo_holds(h->d, x, now)) return 1;
    fo_move(vm, 0);
    if (vm->throwing) return 0;
    if (h->d->node[x].parent == p) return 1;
    idl_throw_dom(vm, "NotFoundError", "The node to be removed is no longer a child of this node. Perhaps it was moved in a 'blur' event handler?");
    return 0;
}
void script_focus_emptied(js_vm *vm, uint32_t x) {
    struct js_host *h = vm->host;
    uint32_t now = h->focus && h->d->node[x].first_child ? fo_now(h) : 0;
    if (now && now != x && fo_holds(h->d, x, now)) fo_move(vm, 0);
}
/* whether the change e of the DOM may take focus from x, which has it, by the next frame */
static int fo_concerns(const dom_document *d, const dom_mutation *e, uint32_t x) {
    if (e->op == DOM_OP_SET_ATTRIBUTE || e->op == DOM_OP_SET_ATTRIBUTE_NS || e->op == DOM_OP_REMOVE_ATTRIBUTE) return fo_holds(d, e->target, x);
    if (e->op == DOM_OP_SET_DATA) return d->node[e->target].parent && sh_named(d, d->node[e->target].parent, "style");
    if (e->op != DOM_OP_APPEND_CHILD && e->op != DOM_OP_INSERT_BEFORE && e->op != DOM_OP_REMOVE_CHILD) return 0;
    if (e->other >= d->node_len || !d->node[e->other].live) return 0;
    return sh_named(d, e->other, "style") || sh_named(d, e->other, "link") || (e->target == d->node[x].parent && sh_named(d, x, "summary")) ||
           sh_named(d, e->target, "style");
}
void script_focus_changed(js_vm *vm) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    uint32_t x = fo_now(h);
    int lost = 0, look = 0;
    if (!x) h->focus_pos = (uint32_t)d->mutation_len;
    while (h->focus_pos < d->mutation_len) {
        dom_mutation e = d->mutation[h->focus_pos++];
        if (!look) look = fo_concerns(d, &e, x);
        if (e.target != x || d->node[x].ns != DOM_NAMESPACE_HTML || (e.op != DOM_OP_SET_ATTRIBUTE && e.op != DOM_OP_SET_ATTRIBUTE_NS)) continue;
        if (e.other < d->attr_len && d->attr[e.other].live && d->attr[e.other].owner == x && names_is(d, d->attr[e.other].name, "hidden", 6)) lost = 1;
    }
    if (!look) return;
    uint32_t marks = fo_marks(d, x);
    if ((h->focus_by & ~marks) && !fo_takes(h, x)) lost = 1;
    h->focus_by = marks;
    if (lost) { fo_move(vm, 0); return; }
    if (!h->focus_at) h->focus_at = floor(vm->now) + 16;
}
/* the first element with autofocus that takes focus given it, in the page's first frame: 1 when one was */
static int fo_auto(js_vm *vm) {
    struct js_host *h = vm->host;
    h->focus_auto = 1;
    if (fo_now(h)) return 0;
    uint32_t name = names_find(h->d, "autofocus", 9);
    for (uint32_t c = sh_next_in(h->d, 1, 1); c; c = sh_next_in(h->d, c, 1)) {
        uint32_t at = sh_is_elem(h->d, c) ? h->d->node[c].first_attr : 0;
        while (at && h->d->attr[at].name != name) at = h->d->attr[at].next;
        uint32_t to = at ? fo_area(vm, c, 0) : 0;
        if (!to) continue;
        fo_move(vm, to);
        return 1;
    }
    return 0;
}
int script_focus_frame(js_vm *vm, double to, int frame) {
    struct js_host *h = vm->host;
    if (h->focus) script_focus_changed(vm);
    int want = !h->focus_auto && names_find(h->d, "autofocus", 9) != 0;
    if (want && !h->focus_at) h->focus_at = floor(vm->now) + 16;
    if (!h->focus_at || (to <= h->focus_at && !(want && frame))) return 0;
    double at = h->focus_at;
    uint32_t x = h->focus;
    h->focus_at = 0;
    if (want ? 0 : !x || script_focusable(vm, x)) return 0;
    if (!frame && vm->now < at) vm->now = at;
    vm->task = vm->now;
    vm->read_steps = vm->steps;
    h->phase = SCRIPT_PHASE_EVENT;
    if (want) return fo_auto(vm);
    fo_move(vm, 0);
    return 1;
}
