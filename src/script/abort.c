/* src/script/abort.c -- AbortController and AbortSignal (DOM 3) as Chromium has them.

   A signal is a host object: its reason in x (undefined while it is not aborted: a script's undefined is the default
   reason), its records' list in a and b, the first and the last. A record (script.h's sh_algo) is one of
     AB_LISTENER    a listener added with the signal, which its abort takes away: its place and its number, and its target,
                    type, callback and capture, for one removed and added again since is taken away too, as in Chromium;
     AB_REQUEST     a request of src/script/fetch.c, or a body's read: its record, which the abort ends;
     AB_DEPENDENT   a signal made of this one (AbortSignal.any's, a Request's), aborted with it, its reason the same;
     AB_SOURCE      on a signal made of others: one of those; none of them is made of others itself;
     AB_PIPE        a pipe between two streams (src/script/streams.c), which the abort shuts down.
   An abort gives every signal its reason first; then each one's records run and its event is fired: its own, then those
   made of it, in the order they were made.

   THE COLLECTOR. A signal made of others lives as long as one of them does while it has a listener or a request to end
   (script_abort_held); the records of the signals that died go, those of listeners gone and of requests done too
   (script_abort_dead). */
#include <math.h>
#include <string.h>
#include <vector.pl>
#include <amb.pl>
amb_interface(dom);
amb_interface(net);
amb_interface(script);
#include "../js/js.h"
#include "host.h"
#include "script.h"
#include "idl.h"
#include "idl/abort.h"

enum { AB_LISTENER = 1, AB_REQUEST, AB_DEPENDENT, AB_SOURCE, AB_PIPE };

/* ---- a signal's records ---- */

static uint32_t ab_add(js_vm *vm, uint32_t s, uint32_t kind, uint32_t a) {
    struct js_host *h = vm->host;
    sh_algo r;
    memset(&r, 0, sizeof r);
    if (!len(h->algos)) push(h->algos, r);      /* the first, nobody's */
    r.sig = s;
    r.kind = kind;
    r.a = a;
    r.prev = vm->objs[s].b;
    uint32_t i = h->algo_free;
    if (i) { h->algo_free = h->algos[i].next; h->algos[i] = r; }
    else { i = (uint32_t)len(h->algos); push(h->algos, r); }
    if (r.prev) h->algos[r.prev].next = i; else vm->objs[s].a = i;
    vm->objs[s].b = i;
    return i;
}
static void ab_take(js_vm *vm, uint32_t i) {
    struct js_host *h = vm->host;
    sh_algo r = h->algos[i], none;
    if (r.prev) h->algos[r.prev].next = r.next; else vm->objs[r.sig].a = r.next;
    if (r.next) h->algos[r.next].prev = r.prev; else vm->objs[r.sig].b = r.prev;
    memset(&none, 0, sizeof none);
    none.next = h->algo_free;
    h->algos[i] = none;
    h->algo_free = i;
}

/* ---- signals ---- */

uint32_t script_signal_new(js_vm *vm) {
    uint32_t s = idl_new(vm, IDL_AbortSignal, 0);
    vm->objs[s].a = vm->objs[s].b = 0;
    vm->objs[s].x = JV_UNDEF;
    return s;
}
uint32_t script_signal(js_vm *vm, jv v) { return idl_is(vm, v, IDL_AbortSignal); }
jv script_signal_reason(js_vm *vm, uint32_t s) { return s ? vm->objs[s].x : JV_UNDEF; }

void script_signal_listener(js_vm *vm, uint32_t s, uint32_t l) {
    struct js_host *h = vm->host;
    sh_lsn r = h->lsn[l];
    uint32_t i = ab_add(vm, s, AB_LISTENER, l);
    h->algos[i].b = r.serial;
    h->algos[i].target = r.target;
    h->algos[i].type = r.type;
    h->algos[i].fn = r.fn;
    h->algos[i].flags = r.flags;
}
void script_signal_request(js_vm *vm, uint32_t s, uint32_t id) { ab_add(vm, s, AB_REQUEST, id); }
void script_signal_pipe(js_vm *vm, uint32_t s, uint32_t p) { ab_add(vm, s, AB_PIPE, p); }
void script_signal_unpipe(js_vm *vm, uint32_t s, uint32_t p) {
    struct js_host *h = vm->host;
    for (uint32_t i = vm->objs[s].a; i; i = h->algos[i].next)
        if (h->algos[i].kind == AB_PIPE && h->algos[i].a == p) { ab_take(vm, i); return; }
}

/* r made of s, once: the last of s's records says whether it is already */
static void ab_link(js_vm *vm, uint32_t r, uint32_t s) {
    struct js_host *h = vm->host;
    uint32_t last = vm->objs[s].b;
    if (last && h->algos[last].kind == AB_DEPENDENT && h->algos[last].a == r) return;
    ab_add(vm, s, AB_DEPENDENT, r);
    ab_add(vm, r, AB_SOURCE, s);
}
/* a signal that follows those of the array (DOM 3.2.2): aborted as the first of them that is; one made of others gives its
   sources */
static uint32_t ab_made_of(js_vm *vm, uint32_t arr) {
    struct js_host *h = vm->host;
    uint32_t r = script_signal_new(vm), n = vm->objs[arr].b;
    for (uint32_t i = 0; i < n; i++) {
        jv why = vm->objs[jv_idx(js_array_get(vm, arr, i))].x;
        if (why == JV_UNDEF) continue;
        vm->objs[r].x = why;
        return r;
    }
    for (uint32_t i = 0; i < n; i++) {
        uint32_t s = jv_idx(js_array_get(vm, arr, i)), sources = 0;
        for (uint32_t k = vm->objs[s].a; k; k = h->algos[k].next) {
            if (h->algos[k].kind != AB_SOURCE) continue;
            sources++;
            ab_link(vm, r, h->algos[k].a);
        }
        if (!sources) ab_link(vm, r, s);
    }
    return r;
}
uint32_t script_signal_follow(js_vm *vm, uint32_t s) {
    uint32_t a = js_array_new(vm, 0);
    js_array_push(vm, a, jv_obj(s));
    return ab_made_of(vm, a);
}

/* an aborted signal's records run, then its event */
static void ab_run(js_vm *vm, uint32_t s) {
    struct js_host *h = vm->host;
    for (uint32_t i = vm->objs[s].a, next; i; i = next) {
        sh_algo r = h->algos[i];
        next = r.next;
        if (r.kind == AB_DEPENDENT || r.kind == AB_SOURCE) continue;
        ab_take(vm, i);
        if (r.kind == AB_LISTENER) script_listener_off(vm, r.a, r.b, r.target, r.type, r.fn, r.flags);
        else if (r.kind == AB_PIPE) script_pipe_abort(vm, r.a, vm->objs[s].x);
        else script_fetch_abort(vm, r.a, vm->objs[s].x);
    }
    jv ev = sh_event_new(vm, js_atom_ascii(vm, "abort"), EV_TRUSTED);
    sh_dispatch(vm, SH_OBJECT_TARGET | s, ev);
}
static void ab_abort(js_vm *vm, uint32_t s, jv reason) {
    struct js_host *h = vm->host;
    if (vm->objs[s].x != JV_UNDEF) return;
    if (reason == JV_UNDEF) reason = jv_obj(script_dom_exception(vm, "AbortError", "signal is aborted without reason", 32));
    vm->objs[s].x = reason;
    size_t from = len(h->aborting);
    push(h->aborting, s);
    for (uint32_t i = vm->objs[s].a; i; i = h->algos[i].next) {
        sh_algo r = h->algos[i];
        if (r.kind != AB_DEPENDENT || vm->objs[r.a].x != JV_UNDEF) continue;
        vm->objs[r.a].x = reason;
        push(h->aborting, r.a);
    }
    size_t to = len(h->aborting);
    for (size_t k = from; k < to && vm->throwing != 2; k++) ab_run(vm, h->aborting[k]);
    resize(h->aborting, from);
}
void script_signal_abort(js_vm *vm, uint32_t s, jv reason) { ab_abort(vm, s, reason); }
/* AbortSignal.timeout()'s moment come */
void script_abort_task(js_vm *vm, uint32_t s) {
    if (vm->objs[s].x == JV_UNDEF) ab_abort(vm, s, jv_obj(script_dom_exception(vm, "TimeoutError", "signal timed out", 16)));
}

/* ---- the members (src/script/idl/abort.pl) ---- */

jv script_abort_get(js_vm *vm, uint32_t m, uint32_t o) {
    if (m == AbortController_signal) return jv_obj(script_signal_new(vm));
    return m == AbortSignal_aborted ? jv_bool(vm->objs[o].x != JV_UNDEF) : vm->objs[o].x;
}
jv script_abort_new(js_vm *vm, uint32_t m, uint32_t iface, uint32_t args, uint32_t argc, jv newt) {
    (void)m; (void)args; (void)argc; (void)newt;
    return jv_obj(idl_new(vm, iface, 0));
}
/* AbortSignal.timeout(ms): Web IDL's [EnforceRange] unsigned long long. After ms, the page's timers of that moment first */
static jv ab_timeout(js_vm *vm, jv v) {
    if (jv_is_sym(v)) return idl_throw(vm, "Cannot convert a Symbol value to a number");
    double d = js_to_number(vm, v);
    if (vm->throwing) return JV_HOLE;
    if (d != d) return idl_throw(vm, "Value is not of type 'unsigned long long'.");
    if (d - d != 0) return idl_throw(vm, "Value is infinite and not of type 'unsigned long long'.");
    d = trunc(d);
    if (d < 0 || d > 9007199254740991.0) return idl_throw(vm, "Value is outside the 'unsigned long long' value range.");
    uint32_t s = script_signal_new(vm);
    sh_task_obj(vm, d, SH_TASK_ABORT, s);
    if (d > 0) vm->timers[len(vm->timers) - 1].seq |= 0x80000000u;
    return jv_obj(s);
}
static jv ab_any(js_vm *vm, jv v) {
    if (!jv_is_obj(v)) return idl_throw(vm, "The provided value cannot be converted to a sequence.");
    jv it = js_get(vm, v, JS_KEY_ITERATOR);
    if (vm->throwing) return JV_HOLE;
    if (!js_is_callable(vm, it)) return idl_throw(vm, "The object must have a callable @@iterator property.");
    uint32_t all = js_array_new(vm, 0);
    jv rec = js_iter_of(vm, v), x;
    if (vm->throwing) return JV_HOLE;
    while (js_iter_step(vm, jv_idx(rec), &x)) {
        if (!script_signal(vm, x)) return idl_throw(vm, "Failed to convert value to 'AbortSignal'.");
        js_array_push(vm, all, x);
    }
    return vm->throwing ? JV_HOLE : jv_obj(ab_made_of(vm, all));
}
jv script_abort_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    jv a0 = js_arg(vm, args, argc, 0);
    switch (m) {
    case AbortController_abort: {
        jv s = idl_same(vm, o, AREA_abort, AbortController_signal);
        ab_abort(vm, jv_idx(s), a0);
        return JV_UNDEF;
    }
    case AbortSignal_throwIfAborted: return vm->objs[o].x == JV_UNDEF ? JV_UNDEF : js_throw(vm, vm->objs[o].x);
    case AbortSignal_static_abort: {
        uint32_t s = script_signal_new(vm);
        vm->objs[s].x = a0 == JV_UNDEF ? jv_obj(script_dom_exception(vm, "AbortError", "signal is aborted without reason", 32)) : a0;
        return jv_obj(s);
    }
    case AbortSignal_static_timeout: return ab_timeout(vm, a0);
    default: return ab_any(vm, a0);
    }
}

/* ---- the collector ---- */

void script_abort_roots(js_vm *vm, vector<jv> *out) {
    struct js_host *h = vm->host;
    for (size_t i = 0; i < len(h->aborting); i++) push(*out, jv_obj(h->aborting[i]));
}
/* whether the abort of s does something: a listener's removal and a request's end, or its event heard */
static int ab_heard(js_vm *vm, uint32_t s) {
    struct js_host *h = vm->host;
    if (script_listens(vm, SH_OBJECT_TARGET | s, js_atom_ascii(vm, "abort"))) return 1;
    for (uint32_t i = vm->objs[s].a; i; i = h->algos[i].next) if (h->algos[i].kind != AB_DEPENDENT && h->algos[i].kind != AB_SOURCE) return 1;
    return 0;
}
void script_abort_held(js_vm *vm, const uint8_t *live, vector<jv> *out) {
    struct js_host *h = vm->host;
    for (size_t i = 1; i < len(h->algos); i++) {
        sh_algo r = h->algos[i];
        if (r.kind == AB_DEPENDENT && live[r.sig] && !live[r.a] && vm->objs[r.a].x == JV_UNDEF && ab_heard(vm, r.a)) push(*out, jv_obj(r.a));
        if (r.kind == AB_PIPE && live[r.sig] && !live[r.a]) push(*out, jv_obj(r.a));
    }
}
void script_abort_dead(js_vm *vm, const uint8_t *live) {
    struct js_host *h = vm->host;
    for (uint32_t i = 1; i < len(h->algos); i++) {
        sh_algo r = h->algos[i];
        if (!r.kind) continue;
        int gone = !live[r.sig] || (r.kind >= AB_DEPENDENT && !live[r.a]) || (r.kind == AB_LISTENER && h->lsn[r.a].serial != r.b) ||
                   (r.kind == AB_REQUEST && !script_fetch_waits(vm, r.a));
        if (gone) ab_take(vm, i);
    }
}
