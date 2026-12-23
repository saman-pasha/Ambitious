/* src/script/activate.c -- what a click does at the elements it reaches (DOM 2.9's activation behaviour, HTML's of its
   elements), as Chromium has it: part of the dispatch of any mouse event of the type click, a user's, click()'s or one a
   script made.

   BEFORE the listeners a checkbox or a radio changes: the target, or, for a click that bubbles, the one a script put the
   target in, when nothing between them takes clicks. A cancelled event changes it back, one that was not is told by input
   and change. AFTER them DOMActivate is fired at the target of any other click but a link's, for those who listen for it;
   then the event's path is walked from the target up, as far as the event bubbles, to the first element that takes the
   click: a label (its control focused and clicked), a button of a form (a submission, a reset), a link (a navigation), a
   details' summary; one that does nothing with it leaves it to those above.

   A click a script or a key asks for (click(), a label's of its control, Enter, a form's submission by it) is passed over
   while one of the same element is under way; a user's is not. */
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
#include "idl.h"
#include "idl/input.h"

/* x and y have the same name attribute, or neither has one */
static int ac_same_name(const dom_document *d, uint32_t x, uint32_t y) {
    uint32_t a = sh_attr_z(d, x, "name"), b = sh_attr_z(d, y, "name");
    if (!a || !b) return !a && !b;
    amb_span p = d->attr[a].value, q = d->attr[b].value;
    return p.len == q.len && (!p.len || memcmp(text_ptr(d, p), text_ptr(d, q), p.len) == 0);
}
/* the node above x on a click's way: its parent, a shadow tree's host */
static uint32_t ac_up(const dom_document *d, uint32_t x) { uint32_t p = d->node[x].parent; return p ? p : script_shadow_host(d, x); }
/* x is a link: HTML's a or area, SVG's a, with an href */
static int ac_link(const dom_document *d, uint32_t x) {
    if (d->node[x].ns == DOM_NAMESPACE_SVG && names_is(d, d->node[x].name, "a", 1)) return sh_attr_z(d, x, "href") || sh_attr_z(d, x, "xlink:href");
    return (sh_named(d, x, "a") || sh_named(d, x, "area")) && sh_attr_z(d, x, "href");
}
/* x has activation behaviour, whatever it does with a click */
static int ac_active(const dom_document *d, uint32_t x) {
    return sh_named(d, x, "input") || sh_named(d, x, "button") || sh_named(d, x, "label") || sh_named(d, x, "summary") || ac_link(d, x);
}
/* the input a click at x is worked on by: x, or the nearest one above it when the click bubbles, nothing between them active */
static uint32_t ac_input(const dom_document *d, uint32_t x, int bubbles) {
    if (sh_named(d, x, "input")) return x;
    uint32_t in = bubbles ? names_find(d, "input", 5) : 0, y = x;
    if (!in) return 0;
    while (y && d->node[y].name != in) y = ac_up(d, y);
    if (!y || !sh_named(d, y, "input")) return 0;
    for (uint32_t z = x; z != y; z = ac_up(d, z)) if (sh_is_elem(d, z) && ac_active(d, z)) return 0;
    return y;
}
/* a checkbox's or a radio's checkedness changed before the click's listeners run (HTML's legacy-pre-activation behaviour: a
   radio checked takes its group), what it was kept */
sh_click script_click_before(js_vm *vm, uint32_t target, int bubbles) {
    sh_click c = { 0, 0, 0, 0 };
    dom_document *d = vm->host->d;
    uint32_t x = target == JS_WINDOW ? 0 : ac_input(d, target, bubbles);
    if (!x) return c;
    int ty = form_input_type(d, x);
    if (ty != FORM_CHECKBOX && ty != FORM_RADIO) return c;
    c.at = x;
    c.box = ty == FORM_CHECKBOX ? 1 : 2;
    c.was = (uint32_t)form_checked(d, x);
    /* the group's checked button before the click, x itself when it was checked (Chromium's ClickHandlingState) */
    if (c.box == 2) c.old = c.was ? x : form_group_checked(d, x);
    if (vm->host->pt_armed) script_click_keep(vm);
    form_set_checked(d, x, c.box == 1 ? !c.was : 1);
    return c;
}
/* ... and after them: back when the event was cancelled (a radio's group's old checked button, while it is a radio of x's
   name and form owner; none, x unchecked), else told */
static void ac_box(js_vm *vm, uint32_t x, sh_click c, int cancelled) {
    dom_document *d = vm->host->d;
    if (cancelled && c.box == 1) form_set_checked(d, x, (int)c.was);
    else if (cancelled && !c.old) form_set_checked(d, x, 0);
    else if (cancelled) {
        if (d->node[c.old].live && sh_named(d, c.old, "input") && form_input_type(d, c.old) == FORM_RADIO && form_owner(d, c.old) == form_owner(d, x) &&
            ac_same_name(d, c.old, x))
            form_set_checked(d, c.old, 1);
    } else if ((c.box == 1 || !c.was) && sh_connected(d, x)) {
        sh_fire(vm, x, "input", EV_BUBBLES | EV_COMPOSED);
        sh_fire(vm, x, "change", EV_BUBBLES);
    }
}
/* interactive content (HTML 3.2.5.2.7), which takes a click inside a label or a summary for itself */
static int ac_interactive(const dom_document *d, uint32_t x) {
    static const char *const names[] = { "button", "details", "embed", "iframe", "label", "select", "textarea" };
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) if (sh_named(d, x, names[i])) return 1;
    if (sh_named(d, x, "input")) return form_input_type(d, x) != FORM_HIDDEN;
    if (sh_named(d, x, "a")) return sh_attr_z(d, x, "href") != 0;
    if (sh_named(d, x, "img") || sh_named(d, x, "object")) return sh_attr_z(d, x, "usemap") != 0;
    return (sh_named(d, x, "video") || sh_named(d, x, "audio")) && sh_attr_z(d, x, "controls");
}
/* whether from is, or is in, x (its shadow trees' nodes too); interactive: one between them, from among them, takes clicks */
static int ac_in(const dom_document *d, uint32_t from, uint32_t x, int *interactive) {
    int inter = 0;
    for (uint32_t y = from; y;) {
        if (y == x) { if (interactive) *interactive = inter; return 1; }
        if (sh_is_elem(d, y) && ac_interactive(d, y)) inter = 1;
        uint32_t host = script_shadow_host(d, y);
        y = host ? host : d->node[y].parent;
    }
    return 0;
}
/* a label's control focused, then clicked with the click's own point and keys, unless the click was at the control or at
   interactive content in the label: 1 when it took the click, which it does for a disabled control too */
static int ac_label(js_vm *vm, uint32_t label, uint32_t from, jv ev) {
    const dom_document *d = vm->host->d;
    uint32_t ctl = sh_labeled(d, label);
    int inter = 0;
    if (!ctl || ac_in(d, from, ctl, 0)) return 0;
    if (ac_in(d, from, label, &inter) && inter) return 0;
    if (form_disabled(d, ctl)) return 1;
    script_focus(vm, ctl);
    vm->host->click_ev = script_click_copy(vm, ev);
    sh_click_at(vm, ctl, vm->objs[jv_idx(ev)].a & EV_TRUSTED);
    return 1;
}
/* a details' first summary: its details opened or closed, unless the click was at interactive content in it */
static int ac_summary(js_vm *vm, uint32_t s, uint32_t from) {
    dom_document *d = vm->host->d;
    uint32_t det = d->node[s].parent;
    if (!det || !sh_named(d, det, "details")) return 0;
    for (uint32_t y = d->node[s].prev_sibling; y; y = d->node[y].prev_sibling) if (sh_named(d, y, "summary")) return 0;
    int inter = 0;
    if (ac_in(d, from, s, &inter) && inter) return 0;
    if (vm->host->pt_armed) script_click_keep(vm);
    if (sh_attr_z(d, det, "open")) dom_remove_attribute(d, node_handle(d, det), "open", 4);
    else dom_set_attribute(d, node_handle(d, det), "open", 4, "", 0);
    return 1;
}
/* DOMActivate (UI Events 3.2) at a click's target when something on its way listens for it, unless the nearest active element
   there is a link: 0 when it was cancelled, which leaves nothing to do but a label's work */
static int ac_activate(js_vm *vm, uint32_t x, jv ev, uint32_t base, uint32_t n) {
    struct js_host *h = vm->host;
    uint32_t type = js_atom_ascii(vm, "DOMActivate"), heard = 0, f = vm->objs[jv_idx(ev)].a;
    for (uint32_t i = 0; i < n && !heard; i++) heard = script_listens(vm, h->steps[base + i].at, type) != 0;
    if (!heard) return 1;
    for (uint32_t y = x; y && (y == x || (f & EV_BUBBLES)); y = ac_up(h->d, y)) {
        if (!sh_is_elem(h->d, y) || !ac_active(h->d, y)) continue;
        if (ac_link(h->d, y)) return 1;
        break;
    }
    jv a = sh_event_of(vm, IDL_UIEvent, type, EV_TRUSTED | EV_BUBBLES | EV_CANCELABLE | (f & EV_COMPOSED)), detail = idl_field(vm, jv_idx(ev), UIEvent_detail);
    idl_set_field(vm, jv_idx(a), UIEvent_view, jv_obj(vm->global));
    if (detail != JV_HOLE) idl_set_field(vm, jv_idx(a), UIEvent_detail, detail);
    return sh_dispatch(vm, x, a);
}
void script_click_after(js_vm *vm, uint32_t x, jv ev, sh_click c, uint32_t base, uint32_t n) {
    struct js_host *h = vm->host;
    uint32_t f = vm->objs[jv_idx(ev)].a, done = f & (EV_PREVENTED | EV_HANDLED);
    if (c.box) vm->objs[jv_idx(ev)].a |= EV_HANDLED;
    if (c.box) ac_box(vm, c.at, c, done != 0);
    if (done || c.box || x == JS_WINDOW) return;
    int go = ac_activate(vm, x, ev, base, n);
    for (uint32_t i = 0; i < n && (i == 0 || (f & EV_BUBBLES)) && vm->throwing != 2 && !h->navigated; i++) {
        uint32_t y = h->steps[base + i].at;
        if ((y & SH_OBJECT_TARGET) || y >= h->d->node_len || !h->d->node[y].live || !sh_is_elem(h->d, y)) continue;
        if (sh_named(h->d, y, "label") ? ac_label(vm, y, x, ev) : !go ? 0 : sh_named(h->d, y, "summary") ? ac_summary(vm, y, x) : script_click_act(vm, y)) {
            vm->objs[jv_idx(ev)].a |= EV_HANDLED;
            return;
        }
    }
}
/* a control that a click passes over, a user's or click()'s: disabled, by its fieldset too; an option by its group */
static int ac_off(const struct js_host *h, uint32_t x) {
    const dom_document *d = h->d;
    uint32_t p = d->node[x].parent;
    if (sh_named(d, x, "button") || sh_named(d, x, "input") || sh_named(d, x, "select") || sh_named(d, x, "textarea")) return form_disabled(d, x);
    if (sh_named(d, x, "option") && p && sh_named(d, p, "optgroup") && sh_attr_z(d, p, "disabled")) return 1;
    if (sh_named(d, x, "option") || sh_named(d, x, "optgroup")) return sh_attr_z(d, x, "disabled") != 0;
    return script_custom_face(h, x) && form_disabled(d, x);
}
int sh_click_at(js_vm *vm, uint32_t x, uint32_t trusted) {
    struct js_host *h = vm->host;
    jv ev = h->click_ev;
    h->click_ev = JV_UNDEF;
    if (ac_off(h, x)) return 0;
    for (size_t i = 0; i < len(h->clicking); i++) if (h->clicking[i] == x) return 0;
    if (!jv_is_obj(ev)) ev = script_click_event(vm, trusted);
    push(h->clicking, x);
    int go = sh_dispatch(vm, x, ev);
    resize(h->clicking, len(h->clicking) - 1, 0u);
    return go;
}
int script_click_user(js_vm *vm, uint32_t x, jv ev) { return ac_off(vm->host, x) ? 0 : sh_dispatch(vm, x, ev); }
