/* src/script/events.c -- event targets, their listeners and handlers, events and their dispatch (DOM 2), as Chromium has
   them.

   THE LISTENERS. A target is a node (its number), the window (JS_WINDOW) or any other object that is an EventTarget
   (SH_OBJECT_TARGET and its number). Its listeners of one type are a group: a list in the order they were added, found
   through a hash of the target and the type, so that a dispatch asks once a node of its path, however many listen for
   something else; a listener is found through a hash of its target, type, callback and capture, so that adding or removing
   one asks no other. A handler (el.onclick, an onclick attribute) is one of its group too: its place is the one it took when
   it was first given a function, a new function keeps it, null gives it up. The place in the store of a listener gone is the
   next one's: what names a listener over a call into a script names its number (serial) too.

   THE DISPATCH. An event's path is made first (steps: whose listeners, the target and the related target as they are seen
   there, retargeted out of the shadow trees), then walked: the capturing listeners from the window down, the target's own
   among them, then the others from the target up (DOM 2.9). An object that is no node, and the window, have no path: all
   their listeners run in the order they were added, as Chromium's do. The listeners of a step are those there when it is
   reached; one removed meanwhile is not called. What target, currentTarget, eventPhase and composedPath() say is read from
   the dispatch under way (the host's disp), so that a step without listeners costs its hash's look alone.

   THE COLLECTOR. A node's and the window's callbacks are roots; an object's live as long as it does (script_events_held),
   and go with it (script_events_dead). */
#include <stdio.h>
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
#include "idl/events.h"
#include "idl/input.h"
#include "idl/eventkinds.h"

/* a listener's options, and what it is: a handler (its content attribute's: SL_ATTR; that text not compiled yet: SL_TEXT) */
#define SL_LIVE 1u
#define SL_CAPTURE 2u
#define SL_ONCE 4u
#define SL_PASSIVE 8u
#define SL_HANDLER 16u
#define SL_ATTR 32u
#define SL_TEXT 64u
#define SL_UNSAID 128u         /* its options say nothing of passive: never a kept listener's */
#define SL_SAID 256u           /* passive by its options, not by default: what it may not do is told */
/* a step's: its target is the event's as it is seen there (the event's own, or the host of its tree); it is in a shadow
   tree; the root of a closed one; a slot of a closed one the step before is assigned to */
#define SP_TARGET 1u
#define SP_SHADOW 2u
#define SP_CLOSED_ROOT 4u
#define SP_CLOSED_SLOT 8u

/* the atoms this unit asks for at each listener or dispatch */
enum { EA_CAPTURE, EA_ONCE, EA_PASSIVE, EA_SIGNAL, EA_HANDLE, EA_LOAD, EA_BEFOREUNLOAD, EA_TOUCHSTART, EA_TOUCHMOVE, EA_WHEEL, EA_MOUSEWHEEL,
       EA_ERROR, EA_CLICK, EA_SUBMIT, EA_RESET, EA_N };
static const char *const ev_names[EA_N] = { "capture", "once", "passive", "signal", "handleEvent", "load", "beforeunload", "touchstart",
                                            "touchmove", "wheel", "mousewheel", "error", "click", "submit", "reset" };
static uint32_t ev_atom(js_vm *vm, uint32_t k) {
    uint32_t a = vm->host->ev_atoms[k];
    if (a) return a;
    a = js_atom_ascii(vm, ev_names[k]);
    vm->host->ev_atoms[k] = a;
    return a;
}

/* ---- the store ---- */

static uint32_t ev_mix(uint32_t a, uint32_t b) {
    uint32_t x = a * 0x9E3779B1u ^ b * 0x85EBCA77u;
    return x ^ x >> 15;
}
static uint32_t ev_key(const sh_lsn *l) { return ev_mix(ev_mix(l->target, l->type), l->fn * 2 + ((l->flags & SL_CAPTURE) ? 1 : 0)); }

/* the group of target's listeners of a type, 0 for none */
static uint32_t ev_group(const struct js_host *h, uint32_t target, uint32_t type) {
    if (!len(h->ghash)) return 0;
    uint32_t g = h->ghash[ev_mix(target, type) & (len(h->ghash) - 1)];
    while (g && (h->lgrp[g].target != target || h->lgrp[g].type != type)) g = h->lgrp[g].hnext;
    return g;
}
/* the hashes made, each chain's place 0 none (the stores' first records are nobody's); doubled when more are chained than
   there are chains */
static void ev_room(struct js_host *h) {
    if (!len(h->ghash)) {
        sh_lsn l;
        sh_lgroup g;
        memset(&l, 0, sizeof l);
        memset(&g, 0, sizeof g);
        push(h->lsn, l);
        push(h->lgrp, g);
        resize(h->ghash, (size_t)64, 0u);
        resize(h->lhash, (size_t)64, 0u);
    }
    if (h->lgrp_n >= len(h->ghash)) {
        size_t n = len(h->ghash) * 2;
        clear(h->ghash);
        resize(h->ghash, n, 0u);
        for (uint32_t g = 1; g < len(h->lgrp); g++) {
            if (!h->lgrp[g].first) continue;
            size_t b = ev_mix(h->lgrp[g].target, h->lgrp[g].type) & (n - 1);
            h->lgrp[g].hnext = h->ghash[b];
            h->ghash[b] = g;
        }
    }
    if (h->lsn_n >= len(h->lhash)) {
        size_t n = len(h->lhash) * 2;
        clear(h->lhash);
        resize(h->lhash, n, 0u);
        for (uint32_t i = 1; i < len(h->lsn); i++) {
            sh_lsn l = h->lsn[i];
            if (!(l.flags & SL_LIVE) || (l.flags & SL_HANDLER)) continue;
            size_t b = ev_key(&l) & (n - 1);
            h->lsn[i].hnext = h->lhash[b];
            h->lhash[b] = i;
        }
    }
}
/* target's group for a type, made when there is none: its first listener follows */
static uint32_t ev_group_made(struct js_host *h, uint32_t target, uint32_t type) {
    uint32_t g = ev_group(h, target, type);
    if (g) return g;
    sh_lgroup r;
    memset(&r, 0, sizeof r);
    g = h->lgrp_free;
    if (g) h->lgrp_free = h->lgrp[g].hnext;
    else { g = (uint32_t)len(h->lgrp); push(h->lgrp, r); }
    size_t b = ev_mix(target, type) & (len(h->ghash) - 1);
    r.target = target;
    r.type = type;
    r.hnext = h->ghash[b];
    h->lgrp[g] = r;
    h->ghash[b] = g;
    h->lgrp_n++;
    return g;
}
/* l, its target, type, callback and flags given, put in the store: at its group's end, or before the others (head) */
static uint32_t ev_put(struct js_host *h, sh_lsn l, int head) {
    ev_room(h);
    uint32_t g = ev_group_made(h, l.target, l.type), i = h->lsn_free;
    l.group = g;
    l.flags |= SL_LIVE;
    l.serial = ++h->lsn_serial;
    l.prev = head ? 0 : h->lgrp[g].last;
    l.next = head ? h->lgrp[g].first : 0;
    size_t b = ev_key(&l) & (len(h->lhash) - 1);
    if (!(l.flags & SL_HANDLER)) l.hnext = h->lhash[b];
    if (i) { h->lsn_free = h->lsn[i].hnext; h->lsn[i] = l; }
    else { i = (uint32_t)len(h->lsn); push(h->lsn, l); }
    if (l.flags & SL_HANDLER) h->lgrp[g].handler = i;
    else h->lhash[b] = i;
    if (l.prev) h->lsn[l.prev].next = i; else h->lgrp[g].first = i;
    if (l.next) h->lsn[l.next].prev = i; else h->lgrp[g].last = i;
    h->lsn_n++;
    return i;
}
/* listener i out of the store, and its group with the last of it; its record of the page's facts, its signal's step */
static void ev_take(js_vm *vm, uint32_t i) {
    struct js_host *h = vm->host;
    sh_lsn l = h->lsn[i], none;
    if (!(l.flags & SL_LIVE)) return;
    if (!(l.flags & SL_HANDLER)) {
        size_t b = ev_key(&l) & (len(h->lhash) - 1);
        uint32_t p = h->lhash[b];
        if (p == i) h->lhash[b] = l.hnext;
        else {
            while (h->lsn[p].hnext != i) p = h->lsn[p].hnext;
            h->lsn[p].hnext = l.hnext;
        }
    } else h->lgrp[l.group].handler = 0;
    if (l.prev) h->lsn[l.prev].next = l.next; else h->lgrp[l.group].first = l.next;
    if (l.next) h->lsn[l.next].prev = l.prev; else h->lgrp[l.group].last = l.prev;
    if (!h->lgrp[l.group].first) {
        size_t b = ev_mix(l.target, l.type) & (len(h->ghash) - 1);
        uint32_t g = h->ghash[b];
        if (g == l.group) h->ghash[b] = h->lgrp[g].hnext;
        else {
            while (h->lgrp[g].hnext != l.group) g = h->lgrp[g].hnext;
            h->lgrp[g].hnext = h->lgrp[l.group].hnext;
        }
        h->lgrp[l.group].hnext = h->lgrp_free;
        h->lgrp_free = l.group;
        h->lgrp_n--;
    }
    if (l.rec && h->rt->listener[l.rec].live) listener_free(h->rt, listener_handle(h->rt, l.rec));
    memset(&none, 0, sizeof none);
    none.hnext = h->lsn_free;
    h->lsn[i] = none;
    h->lsn_free = i;
    h->lsn_n--;
}
/* the listener of that callback and capture, 0 for none */
static uint32_t ev_find(const struct js_host *h, uint32_t target, uint32_t type, uint32_t fn, uint32_t capture) {
    if (!len(h->lhash)) return 0;
    uint32_t i = h->lhash[ev_mix(ev_mix(target, type), fn * 2 + (capture ? 1 : 0)) & (len(h->lhash) - 1)];
    while (i) {
        sh_lsn l = h->lsn[i];
        if (l.fn == fn && l.type == type && l.target == target && (l.flags & SL_CAPTURE) == capture) return i;
        i = l.hnext;
    }
    return 0;
}
/* the record of a listener added, by the script running now: a fact of the page. An object's (an XMLHttpRequest's) is no
   node's, and none */
static uint32_t ev_record(js_vm *vm, uint32_t target, uint32_t type, int capture) {
    struct js_host *h = vm->host;
    if (target != JS_WINDOW && (target & SH_OBJECT_TARGET)) return 0;
    if (h->ev_type != type) {
        vector<char> t;
        js_str_to_utf8(vm, type, &t);
        amb_span tx = text_add(h->rt, data(t), len(t));
        h->ev_text = tx;
        h->ev_type = type;
    }
    amb_span sp = h->ev_text;
    script_listener_h l = listener_new(h->rt);
    h->rt->listener[l.index].on = target == JS_WINDOW ? SCRIPT_LISTEN_ON_WINDOW : SCRIPT_LISTEN_ON_NODE;
    h->rt->listener[l.index].target = node_handle(h->d, target == JS_WINDOW ? 1 : target);
    h->rt->listener[l.index].type = sp;
    h->rt->listener[l.index].run = vm->cur_run;
    h->rt->listener[l.index].capture = (uint8_t)(capture ? 1 : 0);
    return l.index;
}

/* ---- addEventListener, removeEventListener ---- */

/* v as a string in the words of the member that runs: 0 when it threw */
uint32_t sh_to_string(js_vm *vm, jv v) {
    if (jv_is_sym(v)) { idl_throw(vm, "Cannot convert a Symbol value to a string"); return 0; }
    return js_to_string(vm, v);
}
/* a listener's default for passive: a touch's or a wheel's on the window, the document, its element and its body */
static int ev_passive(js_vm *vm, uint32_t target, uint32_t type) {
    if (type != ev_atom(vm, EA_TOUCHSTART) && type != ev_atom(vm, EA_TOUCHMOVE) && type != ev_atom(vm, EA_WHEEL) && type != ev_atom(vm, EA_MOUSEWHEEL)) return 0;
    const dom_document *d = vm->host->d;
    if (target == JS_WINDOW || target == 1) return 1;
    if (target & SH_OBJECT_TARGET) return 0;
    uint32_t p = d->node[target].parent;
    return p == 1 || (p && d->node[p].parent == 1 && sh_named(d, target, "body"));
}
/* the options of addEventListener, read in Web IDL's order, its signal too (0: none): 0 when one threw */
static int ev_options(js_vm *vm, jv opt, uint32_t *flags, uint32_t *signal) {
    *signal = 0;
    if (!jv_is_obj(opt)) {
        *flags = (js_truthy(vm, opt) ? SL_CAPTURE : 0) | SL_UNSAID;
        return 1;
    }
    static const uint32_t which[] = { EA_CAPTURE, EA_ONCE, EA_PASSIVE }, bits[] = { SL_CAPTURE, SL_ONCE, SL_PASSIVE };
    uint32_t f = 0;
    for (size_t k = 0; k < 3; k++) {
        jv v = js_get(vm, opt, ev_atom(vm, which[k]));
        if (vm->throwing) return 0;
        if (js_truthy(vm, v)) f |= bits[k];
        else if (k == 2 && v == JV_UNDEF) f |= SL_UNSAID;
    }
    *flags = f;
    jv s = js_get(vm, opt, ev_atom(vm, EA_SIGNAL));
    if (vm->throwing) return 0;
    if (s == JV_UNDEF) return 1;
    *signal = script_signal(vm, s);
    if (!*signal) idl_throw(vm, "Failed to read the 'signal' property from 'AddEventListenerOptions': Failed to convert value to 'AbortSignal'.");
    return *signal != 0;
}
jv sh_add_listener(js_vm *vm, uint32_t target, uint32_t args, uint32_t argc) {
    script_handlers_sync(vm);
    jv fn = js_arg(vm, args, argc, 1);
    uint32_t ts = sh_to_string(vm, js_arg(vm, args, argc, 0)), f = 0, signal = 0;
    if (!ts) return JV_HOLE;
    if (!jv_is_obj(fn) && !jv_is_nullish(fn)) return idl_throw(vm, "parameter 2 is not of type 'Object'.");
    uint32_t type = js_atom(vm, ts);
    if (!ev_options(vm, js_arg(vm, args, argc, 2), &f, &signal)) return JV_HOLE;
    struct js_host *h = vm->host;
    if (signal && script_signal_reason(vm, signal) != JV_UNDEF) return JV_UNDEF;
    if (!jv_is_obj(fn) || ev_find(h, target, type, jv_idx(fn), f & SL_CAPTURE)) return JV_UNDEF;
    if (f & SL_UNSAID) f = (f ^ SL_UNSAID) | (ev_passive(vm, target, type) ? SL_PASSIVE : 0);
    else if (f & SL_PASSIVE) f |= SL_SAID;
    sh_lsn l;
    memset(&l, 0, sizeof l);
    l.target = target;
    l.type = type;
    l.fn = jv_idx(fn);
    l.flags = f;
    l.run = vm->cur_run;
    l.rec = ev_record(vm, target, type, (f & SL_CAPTURE) != 0);
    uint32_t place = ev_put(h, l, 0);
    if (signal) script_signal_listener(vm, signal, place);
    return JV_UNDEF;
}
void script_listener_off(js_vm *vm, uint32_t place, uint32_t serial, uint32_t target, uint32_t type, uint32_t fn, uint32_t flags) {
    uint32_t i = vm->host->lsn[place].serial == serial ? place : ev_find(vm->host, target, type, fn, flags & SL_CAPTURE);
    if (i) ev_take(vm, i);
}
jv sh_remove_listener(js_vm *vm, uint32_t target, uint32_t args, uint32_t argc) {
    jv fn = js_arg(vm, args, argc, 1), opt = js_arg(vm, args, argc, 2);
    uint32_t ts = sh_to_string(vm, js_arg(vm, args, argc, 0));
    if (!ts) return JV_HOLE;
    if (!jv_is_obj(fn) && !jv_is_nullish(fn)) return idl_throw(vm, "parameter 2 is not of type 'Object'.");
    int capture = js_truthy(vm, jv_is_obj(opt) ? js_get(vm, opt, ev_atom(vm, EA_CAPTURE)) : opt);
    if (vm->throwing) return JV_HOLE;
    uint32_t i = jv_is_obj(fn) ? ev_find(vm->host, target, js_atom(vm, ts), jv_idx(fn), capture ? SL_CAPTURE : 0) : 0;
    if (i) ev_take(vm, i);
    return JV_UNDEF;
}

/* whether something listens for events of a type: anywhere in the page (a node, the window), or at one target for any */
int script_heard(js_vm *vm, const char *type) {
    struct js_host *h = vm->host;
    script_handlers_sync(vm);
    uint32_t t = js_atom_ascii(vm, type);
    for (size_t g = 1; g < len(h->lgrp); g++)
        if (h->lgrp[g].first && h->lgrp[g].type == t && (h->lgrp[g].target == JS_WINDOW || !(h->lgrp[g].target & SH_OBJECT_TARGET))) return 1;
    return 0;
}
int script_listens(js_vm *vm, uint32_t target, uint32_t type) {
    script_handlers_sync(vm);
    return ev_group(vm->host, target, type) != 0;
}
int script_listened(js_vm *vm, uint32_t target) {
    struct js_host *h = vm->host;
    for (size_t g = 1; g < len(h->lgrp); g++) if (h->lgrp[g].first && h->lgrp[g].target == target) return 1;
    return 0;
}

/* ---- event handlers: on<type> ---- */

static uint32_t ev_handler(const struct js_host *h, uint32_t target, uint32_t type) {
    uint32_t g = ev_group(h, target, type);
    return g ? h->lgrp[g].handler : 0;
}
/* handler i's function; an attribute's text compiled now that it is needed: 0 when there is none, and the handler gone */
static uint32_t ev_function(js_vm *vm, uint32_t i) {
    struct js_host *h = vm->host;
    sh_lsn l = h->lsn[i];
    if (!(l.flags & SL_TEXT)) return l.fn;
    uint32_t fn = script_handler_compile(vm, l.target, l.attr, l.run);
    /* (what does not compile is told to the window: a listener there may have changed this one) */
    if (h->lsn[i].serial != l.serial || !(h->lsn[i].flags & SL_TEXT) || h->lsn[i].attr != l.attr) return h->lsn[i].serial == l.serial ? h->lsn[i].fn : 0;
    if (!fn) { ev_take(vm, i); return 0; }
    h->lsn[i].fn = fn;
    h->lsn[i].flags &= ~SL_TEXT;
    return fn;
}
jv script_handler_get(js_vm *vm, uint32_t o, uint32_t type) {
    script_handlers_sync(vm);
    uint32_t i = ev_handler(vm->host, sh_target_of(vm, o), type), fn = i ? ev_function(vm, i) : 0;
    return fn ? jv_obj(fn) : JV_NULL;
}
/* ... given a function (or an object that is none), or null for none: a node's function a fact of the page. A new one is
   passive as a listener added then is by default; it stays what it was made as */
void script_handler_set(js_vm *vm, uint32_t o, uint32_t type, jv v) {
    struct js_host *h = vm->host;
    script_handlers_sync(vm);
    uint32_t target = sh_target_of(vm, o), i = ev_handler(h, target, type);
    if (!jv_is_obj(v)) { if (i) ev_take(vm, i); return; }
    int fact = target != JS_WINDOW && js_is_callable(vm, v);
    if (!i) {
        sh_lsn l;
        memset(&l, 0, sizeof l);
        l.target = target;
        l.type = type;
        l.flags = SL_HANDLER | (ev_passive(vm, target, type) ? SL_PASSIVE : 0);
        i = ev_put(h, l, 0);
    }
    h->lsn[i].fn = jv_idx(v);
    h->lsn[i].flags &= ~(SL_ATTR | SL_TEXT);
    h->lsn[i].run = vm->cur_run;
    uint32_t r = h->lsn[i].rec;
    if (fact && !r) {
        r = ev_record(vm, target, type, 0);
        h->lsn[i].rec = r;
    }
    if (!fact && r) {
        listener_free(h->rt, listener_handle(h->rt, r));
        h->lsn[i].rec = 0;
    }
}
void script_handler_attr(js_vm *vm, uint32_t target, uint32_t type, uint32_t attr, uint32_t run, int how) {
    struct js_host *h = vm->host;
    uint32_t i = ev_handler(h, target, type);
    if (!i) {
        sh_lsn l;
        memset(&l, 0, sizeof l);
        l.target = target;
        l.type = type;
        l.flags = SL_HANDLER | (!(how & HA_PARSED) && ev_passive(vm, target, type) ? SL_PASSIVE : 0);
        i = ev_put(h, l, 0);
    }
    h->lsn[i].fn = 0;
    h->lsn[i].attr = attr;
    h->lsn[i].flags |= SL_ATTR | SL_TEXT;
    h->lsn[i].run = run;
    if (!(how & HA_SEEN) || h->lsn[i].rec) return;
    uint32_t was = vm->cur_run;
    vm->cur_run = run;
    uint32_t r = ev_record(vm, target, type, 0);
    h->lsn[i].rec = r;
    vm->cur_run = was;
}
void script_handler_gone(js_vm *vm, uint32_t target, uint32_t type) {
    uint32_t i = ev_handler(vm->host, target, type);
    if (i) ev_take(vm, i);
}

/* ---- events ---- */

/* a new event object: its type, its flags; its target set at dispatch */
jv sh_event_of(js_vm *vm, uint32_t iface, uint32_t type, uint32_t flags) {
    uint32_t e = idl_new(vm, iface, HK_EVENT);
    vm->objs[e].a = flags;
    vm->objs[e].b = type;
    vm->objs[e].x = JV_UNDEF;
    idl_set_field(vm, e, Event_timeStamp, jv_num(js_told(vm, vm->now)));
    return jv_obj(e);
}
jv sh_event_new(js_vm *vm, uint32_t type, uint32_t flags) { return sh_event_of(vm, IDL_Event, type, flags); }
/* what an event's target is of an object that is one: a node's number, JS_WINDOW, or the object's own mark */
uint32_t sh_target_of(js_vm *vm, uint32_t o) {
    if (o == vm->global) return JS_WINDOW;
    if (vm->objs[o].kind == JK_HOST && idl_kind(vm->objs[o].c) == HK_NODE) return vm->objs[o].a;
    return SH_OBJECT_TARGET | o;
}
/* ... and the object of a target: null for none */
static jv ev_value(js_vm *vm, uint32_t t) {
    if (!t) return JV_NULL;
    if (t == JS_WINDOW) return jv_obj(vm->global);
    return (t & SH_OBJECT_TARGET) ? jv_obj(t & ~SH_OBJECT_TARGET) : sh_wrap(vm, t);
}
/* the dispatch under way of event o, its place plus one, the innermost; 0 for none */
static uint32_t ev_under_way(js_vm *vm, uint32_t o) {
    if (!(vm->objs[o].a & EV_DISPATCH)) return 0;
    uint32_t k = (uint32_t)len(vm->host->disp);
    while (k && vm->host->disp[k - 1].ev != o) k--;
    return k;
}
static sh_step ev_step(const struct js_host *h, uint32_t k) { return h->steps[h->disp[k].base + h->disp[k].at]; }
jv script_event_target(js_vm *vm, uint32_t o) {
    uint32_t k = ev_under_way(vm, o);
    if (k) return ev_value(vm, ev_step(vm->host, k - 1).target);
    return jv_is_obj(vm->objs[o].x) ? vm->objs[o].x : JV_NULL;
}

/* ---- an event's path (DOM 2.9) ---- */

static uint32_t ev_root(const dom_document *d, uint32_t x) {
    while (d->node[x].parent) x = d->node[x].parent;
    return x;
}
static int ev_shadowed(const dom_document *d, uint32_t t) { return t && !(t & SH_OBJECT_TARGET) && script_shadow_host(d, ev_root(d, t)) != 0; }
static void ev_push(struct js_host *h, uint32_t at, uint32_t target, uint32_t related, uint32_t flags) {
    sh_step s = { at, target, related, flags };
    push(h->steps, s);
}
/* the path through shadow trees: a slotted node's slot, a root's host; its target, and the related one, retargeted at each
   host. It ends where both are the same */
static void ev_path_shadows(struct js_host *h, uint32_t target, uint32_t related, int composed) {
    const dom_document *d = h->d;
    size_t from = len(h->steps);
    uint32_t t = target, r = script_retarget(d, related, target);
    if (r == t && related != target) return;
    ev_push(h, target, t, r, SP_TARGET);
    for (uint32_t x = target, p; (p = script_event_parent(d, x, target, composed)) != 0; x = p) {
        uint32_t f = 0;
        r = script_retarget(d, related, p);
        if (script_retarget(d, t, p) != t) {
            if (p == r) break;
            t = p;
            f = SP_TARGET;
        }
        /* x assigned to p, a slot of a closed tree */
        if (d->node[x].parent != p && !script_shadow_host(d, x)) {
            uint32_t s = script_closed_root(d, ev_root(d, p));
            if (s) f |= SP_CLOSED_SLOT;
        }
        ev_push(h, p, t, r, f);
    }
    /* which steps are in a shadow tree, the closed trees' roots: a step's tree is its parent's */
    for (size_t i = len(h->steps); i-- > from;) {
        uint32_t x = h->steps[i].at;
        int in = i + 1 < len(h->steps) && d->node[x].parent == h->steps[i + 1].at ? (h->steps[i + 1].flags & SP_SHADOW) != 0 : ev_shadowed(d, x);
        if (in) h->steps[i].flags |= SP_SHADOW;
        if (script_closed_root(d, x)) h->steps[i].flags |= SP_CLOSED_ROOT;
    }
}
static void ev_path(js_vm *vm, uint32_t e, uint32_t target, uint32_t related) {
    struct js_host *h = vm->host;
    dom_document *d = h->d;
    uint32_t f = vm->objs[e].a;
    if (target == JS_WINDOW || (target & SH_OBJECT_TARGET) || (f & EV_NOPATH)) { ev_push(h, target, (f & EV_OF_DOC) ? 1 : target, related, SP_TARGET); return; }
    if (d->shadow_len > 1) {
        dom_flatten(d);
        ev_path_shadows(h, target, related, (f & EV_COMPOSED) != 0);
    } else {
        ev_push(h, target, target, related, SP_TARGET);
        for (uint32_t p = d->node[target].parent; p; p = d->node[p].parent) ev_push(h, p, target, related, 0);
    }
    /* the window is on the path of an event at a node of the document, load aside */
    if (!len(h->steps)) return;
    sh_step last = h->steps[len(h->steps) - 1];
    if (last.at == 1 && vm->objs[e].b != ev_atom(vm, EA_LOAD)) ev_push(h, JS_WINDOW, last.target, last.related, 0);
}

/* ---- the dispatch ---- */

/* whether the window's onerror is told of event e, an ErrorEvent, by its five arguments (HTML 8.1.8.1), put in args: how many
   arguments the handler gets */
static uint32_t ev_five(js_vm *vm, uint32_t at, uint32_t e, jv *args) {
    static const uint32_t fields[] = { ErrorEvent_message, ErrorEvent_filename, ErrorEvent_lineno, ErrorEvent_colno, ErrorEvent_error };
    if (at != JS_WINDOW || idl_iface_of(vm->objs[e].c) != IDL_ErrorEvent || vm->objs[e].b != ev_atom(vm, EA_ERROR)) return 1;
    for (uint32_t i = 0; i < 5; i++) {
        jv v = idl_field(vm, e, fields[i]);
        args[i] = v != JV_HOLE ? v : i < 2 ? jv_str(A_EMPTY) : i < 4 ? jv_num(0) : JV_UNDEF;
    }
    return 5;
}
/* listener l called for event e at the target at: 0 when the step budget is spent */
static int ev_call(js_vm *vm, sh_lsn l, uint32_t at, uint32_t e) {
    /* the changes made before the listener runs, recorded as they were made */
    if (vm->host->mreg_live) script_observe_flush(vm);
    if (l.flags & SL_PASSIVE) vm->objs[e].a |= EV_PASSIVE | (l.flags & SL_SAID ? EV_SAID : 0);
    uint32_t saved = vm->cur_run;
    vm->cur_run = l.run;
    jv args[5] = { jv_obj(e) }, self = ev_value(vm, at), f = jv_obj(l.fn), r = JV_UNDEF;
    uint32_t argc = (l.flags & SL_HANDLER) ? ev_five(vm, at, e, args) : 1;
    /* an object that handles events: its handleEvent, looked for now, called on it; one without is passed over */
    if (!(l.flags & SL_HANDLER) && !js_is_callable(vm, f)) {
        self = f;
        f = js_get(vm, f, ev_atom(vm, EA_HANDLE));
    }
    if (!vm->throwing && js_is_callable(vm, f)) r = js_call(vm, f, self, args, argc);
    vm->cur_run = saved;
    vm->objs[e].a &= ~(EV_PASSIVE | EV_SAID);
    if (vm->throwing && sh_uncaught(vm, l.run, SCRIPT_PHASE_EVENT) == 2) return 0;
    /* a handler's return value (HTML 8.1.8.1): false cancels the event, true what onerror's five arguments told; a
       beforeunload handler's any but null or undefined, its returnValue then too (src/script/input.c). A listener's is
       nothing */
    if ((l.flags & SL_HANDLER) && r != JV_HOLE) {
        if (vm->objs[e].b == ev_atom(vm, EA_BEFOREUNLOAD)) script_unload_returned(vm, jv_obj(e), r);
        else if (r == (argc == 5 ? JV_TRUE : JV_FALSE) && (vm->objs[e].a & EV_CANCELABLE) && !(l.flags & SL_PASSIVE)) vm->objs[e].a |= EV_PREVENTED;
    }
    sh_checkpoint(vm);
    return vm->throwing != 2;
}
/* the listeners of dispatch k's step i, in the order they were added: the capturing ones (which 1), the others (2), all (3).
   0 when the step budget is spent */
static int ev_listeners(js_vm *vm, uint32_t k, uint32_t i, uint32_t phase, uint32_t which) {
    struct js_host *h = vm->host;
    uint32_t e = h->disp[k].ev;
    sh_step s = h->steps[h->disp[k].base + i];
    uint32_t g = ev_group(h, s.at, vm->objs[e].b);
    if (!g) return 1;
    h->disp[k].at = i;
    h->disp[k].phase = phase;
    if (h->disp[k].related) idl_set_field(vm, e, h->disp[k].related, ev_value(vm, s.related));
    size_t from = len(h->calls);
    for (uint32_t l = h->lgrp[g].first; l; l = h->lsn[l].next) {
        if (!(which & ((h->lsn[l].flags & SL_CAPTURE) ? 1u : 2u))) continue;
        push(h->calls, l);
        push(h->calls, h->lsn[l].serial);
    }
    /* the window's event, which a listener in a shadow tree does not see */
    uint32_t was = h->ev_now;
    if (!(s.flags & SP_SHADOW)) h->ev_now = e;
    int ok = 1;
    for (size_t c = from; c + 1 < len(h->calls) && ok; c += 2) {
        uint32_t l = h->calls[c];
        sh_lsn r = h->lsn[l];
        if (r.serial != h->calls[c + 1]) continue;
        if (r.flags & SL_TEXT) {
            if (!ev_function(vm, l)) continue;
            r = h->lsn[l];
        }
        if (r.flags & SL_ONCE) ev_take(vm, l);
        ok = ev_call(vm, r, s.at, e);
        if (vm->objs[e].a & EV_STOP_NOW) break;
    }
    h->ev_now = was;
    resize(h->calls, from);
    return ok;
}
/* the event's related target (a submission's submitter is one), a node retargeted at each step while there are shadow trees:
   the field that keeps it, 0 none. An event of the type load loses it with its target */
static uint32_t ev_related(js_vm *vm, uint32_t e, uint32_t *t) {
    if (vm->host->d->shadow_len <= 1 && vm->objs[e].b != ev_atom(vm, EA_LOAD)) return 0;
    uint32_t i = idl_iface_of(vm->objs[e].c);
    uint32_t f = i >= IDL_MouseEvent && i <= IDL_IFACES[IDL_MouseEvent].last ? MouseEvent_relatedTarget : i == IDL_FocusEvent ? FocusEvent_relatedTarget :
                 i == IDL_SubmitEvent ? SubmitEvent_submitter : 0;
    jv v = f ? idl_field(vm, e, f) : JV_HOLE;
    if (!jv_is_obj(v)) return 0;
    *t = sh_target_of(vm, jv_idx(v));
    return f;
}
/* the event after its dispatch k: the target the outermost tree sees, or none where that is in a shadow tree yet, or the
   event a load at a node (Chromium's: the window's part of the path has the last word, and such a path has none) */
static void ev_done(js_vm *vm, uint32_t k, uint32_t target) {
    struct js_host *h = vm->host;
    sh_disp r = h->disp[k];
    uint32_t t = target, rel = 0, e = r.ev;
    vm->objs[e].a &= ~(EV_DISPATCH | EV_STOP | EV_STOP_NOW);
    /* the target and the related target the same where it began: dispatched nowhere, its target what it was */
    if (!r.n) return;
    for (uint32_t i = r.n; i > 0; i--) {
        sh_step s = h->steps[r.base + i - 1];
        if (!(s.flags & SP_TARGET)) continue;
        t = s.target;
        rel = s.related;
        break;
    }
    int out = target != JS_WINDOW && !(target & SH_OBJECT_TARGET) &&
              (vm->objs[e].b == ev_atom(vm, EA_LOAD) || (h->d->shadow_len > 1 && (ev_shadowed(h->d, t) || ev_shadowed(h->d, rel))));
    jv v = out ? JV_NULL : ev_value(vm, t);
    vm->objs[e].x = v;
    if (r.related) idl_set_field(vm, e, r.related, out ? JV_NULL : ev_value(vm, rel));
}
int sh_dispatch(js_vm *vm, uint32_t target, jv ev) {
    struct js_host *h = vm->host;
    script_handlers_sync(vm);
    uint32_t e = jv_idx(ev), base = (uint32_t)len(h->steps), k = (uint32_t)len(h->disp), related = 0;
    uint32_t field = ev_related(vm, e, &related), iface = idl_iface_of(vm->objs[e].c);
    /* a mouse's click activates what it reaches (src/script/activate.c) */
    int click = vm->objs[e].b == ev_atom(vm, EA_CLICK) && iface >= IDL_MouseEvent && iface <= IDL_IFACES[IDL_MouseEvent].last && !(target & SH_OBJECT_TARGET);
    sh_click box = { 0, 0, 0, 0 };
    if (click) box = script_click_before(vm, target, (vm->objs[e].a & EV_BUBBLES) != 0);
    ev_path(vm, e, target, related);
    sh_disp r = { e, base, (uint32_t)len(h->steps) - base, 0, 0, field };
    push(h->disp, r);
    vm->objs[e].a |= EV_DISPATCH;
    int ok = 1;
    if (target == JS_WINDOW || (target & SH_OBJECT_TARGET)) {
        if (!(vm->objs[e].a & EV_STOP)) ok = ev_listeners(vm, k, 0, 2, 3);
    } else {
        for (uint32_t i = r.n; ok && i > 0 && !(vm->objs[e].a & EV_STOP); i--)
            ok = ev_listeners(vm, k, i - 1, (h->steps[base + i - 1].flags & SP_TARGET) ? 2 : 1, 1);
        int up = (vm->objs[e].a & EV_BUBBLES) != 0, sent = up && (vm->objs[e].b == ev_atom(vm, EA_SUBMIT) || vm->objs[e].b == ev_atom(vm, EA_RESET));
        for (uint32_t i = 0; ok && i < r.n && !(vm->objs[e].a & EV_STOP); i++) {
            int at = (h->steps[base + i].flags & SP_TARGET) != 0;
            /* a form does not let the submission or the reset of something in it (another form's) go up, nor hears it */
            if (sent && !at && !(h->steps[base + i].at & SH_OBJECT_TARGET) && sh_named(h->d, h->steps[base + i].at, "form")) break;
            if (at || up) ok = ev_listeners(vm, k, i, at ? 2 : 3, 2);
        }
    }
    ev_done(vm, k, target);
    if (click && ok) script_click_after(vm, target, ev, box, base, r.n);
    resize(h->disp, (size_t)k);
    resize(h->steps, (size_t)base);
    return !(vm->objs[e].a & EV_PREVENTED);
}
int sh_fire(js_vm *vm, uint32_t target, const char *type, uint32_t flags) {
    jv ev = sh_event_new(vm, js_atom_ascii(vm, type), flags | EV_TRUSTED);
    return sh_dispatch(vm, target, ev);
}

void script_svg_loaded(js_vm *vm) {
    const dom_document *d = vm->host->d;
    uint32_t svg = names_find(d, "svg", 3), load = ev_atom(vm, EA_LOAD);
    for (uint32_t x = svg ? sh_next_in(d, 1, 1) : 0; x; x = sh_next_in(d, x, 1))
        if (d->node[x].name == svg && d->node[x].ns == DOM_NAMESPACE_SVG && d->node[d->node[x].parent].ns != DOM_NAMESPACE_SVG && script_listens(vm, x, load))
            sh_fire(vm, x, "load", 0);
}

/* the window's own event whose target is the document (load, pageshow): Chromium leaves it as its last listener had it, at
   the window and not to be dispatched again */
static int ev_left(js_vm *vm, uint32_t o) { return (vm->objs[o].a & EV_OF_DOC) && jv_is_obj(vm->objs[o].x); }
/* composedPath(): the steps a listener at the event's current one may see: those of closed trees it is not in left out */
static jv ev_composed_path(js_vm *vm, uint32_t o) {
    struct js_host *h = vm->host;
    uint32_t a = js_array_new(vm, 0), k = ev_under_way(vm, o);
    if (!k && ev_left(vm, o)) js_array_push(vm, a, jv_obj(vm->global));
    if (!k) return jv_obj(a);
    sh_disp r = h->disp[k - 1];
    int level = 0, most, now = (int)r.at;
    for (int i = (int)r.n - 1; i >= now; i--) {
        uint32_t f = h->steps[r.base + (uint32_t)i].flags;
        if (f & SP_CLOSED_ROOT) level++;
        if (i > now && (f & SP_CLOSED_SLOT)) level--;
    }
    vector<uint32_t> before;
    int lv = level;
    most = level;
    for (int i = now - 1; i >= 0; i--) {
        sh_step s = h->steps[r.base + (uint32_t)i];
        if (s.flags & SP_CLOSED_ROOT) lv++;
        if (lv <= most) push(before, s.at);
        if (s.flags & SP_CLOSED_SLOT) { lv--; if (lv < most) most = lv; }
    }
    for (size_t i = len(before); i > 0; i--) js_array_push(vm, a, ev_value(vm, before[i - 1]));
    js_array_push(vm, a, ev_value(vm, h->steps[r.base + r.at].at));
    lv = level;
    most = level;
    for (uint32_t i = r.at + 1; i < r.n; i++) {
        sh_step s = h->steps[r.base + i];
        if (s.flags & SP_CLOSED_SLOT) lv++;
        if (lv <= most) js_array_push(vm, a, ev_value(vm, s.at));
        if (s.flags & SP_CLOSED_ROOT) { lv--; if (lv < most) most = lv; }
    }
    return jv_obj(a);
}

/* ---- the members (src/script/idl/events.pl) ---- */

jv script_events_get(js_vm *vm, uint32_t m, uint32_t o) {
    uint32_t f = vm->objs[o].a, k;
    switch (m) {
    case Event_type: return jv_str(vm->objs[o].b);
    case Event_target: return script_event_target(vm, o);
    case Event_currentTarget: k = ev_under_way(vm, o); return k ? ev_value(vm, ev_step(vm->host, k - 1).at) : ev_left(vm, o) ? jv_obj(vm->global) : JV_NULL;
    case Event_eventPhase: k = ev_under_way(vm, o); return jv_num(k ? vm->host->disp[k - 1].phase : ev_left(vm, o) ? 2 : 0);
    case Event_bubbles: return jv_bool((f & EV_BUBBLES) != 0);
    case Event_cancelable: return jv_bool((f & EV_CANCELABLE) != 0);
    case Event_composed: return jv_bool((f & EV_COMPOSED) != 0);
    case Event_isTrusted: return jv_bool((f & EV_TRUSTED) != 0);
    case Event_defaultPrevented: return jv_bool((f & EV_PREVENTED) != 0);
    case Event_returnValue: return jv_bool(!(f & EV_PREVENTED));
    case Event_cancelBubble: return jv_bool((f & EV_STOP) != 0);
    case window_event: return vm->host->ev_now ? jv_obj(vm->host->ev_now) : JV_UNDEF;
    default: return JV_UNDEF;
    }
}
/* the event cancelled: a passive listener may not, and is told so when it asked to be one and the event's way ends at the
   window */
static void ev_prevent(js_vm *vm, uint32_t o) {
    uint32_t f = vm->objs[o].a, k = f & EV_SAID ? ev_under_way(vm, o) : 0;
    if ((f & EV_CANCELABLE) && !(f & EV_PASSIVE)) vm->objs[o].a |= EV_PREVENTED;
    if (!k) return;
    sh_disp r = vm->host->disp[k - 1];
    if (r.n > 1 && vm->host->steps[r.base + r.n - 1].at == JS_WINDOW)
        script_console_error(vm, "Unable to preventDefault inside passive event listener invocation.", 66);
}
void script_events_set(js_vm *vm, uint32_t m, uint32_t o, jv v) {
    int is = js_truthy(vm, v);
    if (m == Event_cancelBubble && is) vm->objs[o].a |= EV_STOP;
    if (m == Event_returnValue && !is) ev_prevent(vm, o);
}
int script_event_init(js_vm *vm, uint32_t o, uint32_t args, uint32_t argc) {
    uint32_t ts = sh_to_string(vm, js_arg(vm, args, argc, 0));
    if (!ts || (vm->objs[o].a & EV_DISPATCH) || ev_left(vm, o)) return 0;
    uint32_t type = js_atom(vm, ts);
    vm->objs[o].a &= ~(EV_BLANK | EV_STOP | EV_STOP_NOW | EV_PREVENTED | EV_TRUSTED | EV_BUBBLES | EV_CANCELABLE);
    if (js_truthy(vm, js_arg(vm, args, argc, 1))) vm->objs[o].a |= EV_BUBBLES;
    if (js_truthy(vm, js_arg(vm, args, argc, 2))) vm->objs[o].a |= EV_CANCELABLE;
    vm->objs[o].b = type;
    return 1;
}
static jv ev_dispatched(js_vm *vm, uint32_t o, jv v) {
    uint32_t e = idl_is(vm, v, IDL_Event);
    if (!e) return idl_throw(vm, "parameter 1 is not of type 'Event'.");
    if (vm->objs[e].a & EV_BLANK) return idl_throw_dom(vm, "InvalidStateError", "The event provided is uninitialized.");
    if ((vm->objs[e].a & EV_DISPATCH) || ev_left(vm, e)) return idl_throw_dom(vm, "InvalidStateError", "The event is already being dispatched.");
    vm->objs[e].a &= ~EV_TRUSTED;
    return jv_bool(sh_dispatch(vm, sh_target_of(vm, o), v));
}
jv script_events_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    switch (m) {
    case EventTarget_addEventListener: return sh_add_listener(vm, sh_target_of(vm, o), args, argc);
    case EventTarget_removeEventListener: return sh_remove_listener(vm, sh_target_of(vm, o), args, argc);
    case EventTarget_dispatchEvent: return ev_dispatched(vm, o, js_arg(vm, args, argc, 0));
    case window_reportError: return script_report_error(vm, js_arg(vm, args, argc, 0));
    case Event_preventDefault: ev_prevent(vm, o); return JV_UNDEF;
    case Event_stopPropagation: vm->objs[o].a |= EV_STOP; return JV_UNDEF;
    case Event_stopImmediatePropagation: vm->objs[o].a |= EV_STOP | EV_STOP_NOW; return JV_UNDEF;
    case Event_composedPath: return ev_composed_path(vm, o);
    case Event_initEvent: script_event_init(vm, o, args, argc); return vm->throwing ? JV_HOLE : JV_UNDEF;
    case CustomEvent_initCustomEvent:
        if (script_event_init(vm, o, args, argc)) {
            jv v = js_arg(vm, args, argc, 3);
            idl_set_field(vm, o, CustomEvent_detail, v == JV_UNDEF ? JV_NULL : v);
        }
        return vm->throwing ? JV_HOLE : JV_UNDEF;
    default: return JV_UNDEF;
    }
}

/* an event's constructor's flags, of its init dictionary: 0 when it threw */
static int ev_init_flags(js_vm *vm, jv init, uint32_t *flags) {
    static const char *const names[] = { "bubbles", "cancelable", "composed" };
    static const uint32_t bits[] = { EV_BUBBLES, EV_CANCELABLE, EV_COMPOSED };
    *flags = 0;
    for (size_t i = 0; i < 3 && jv_is_obj(init); i++) {
        jv v = js_get(vm, init, js_atom_ascii(vm, names[i]));
        if (vm->throwing) return 0;
        if (js_truthy(vm, v)) *flags |= bits[i];
    }
    return 1;
}
jv script_event_made(js_vm *vm, uint32_t iface, uint32_t type, uint32_t flags, jv init) {
    uint32_t f;
    if (!idl_is_init(vm, iface, init) || !ev_init_flags(vm, init, &f)) return JV_HOLE;
    jv ev = sh_event_of(vm, iface, type, f | flags);
    return idl_init(vm, jv_idx(ev), init) ? ev : JV_HOLE;
}
jv script_event_new(js_vm *vm, uint32_t iface, uint32_t args, uint32_t argc) {
    uint32_t ts = sh_to_string(vm, js_arg(vm, args, argc, 0));
    return ts ? script_event_made(vm, iface, js_atom(vm, ts), 0, js_arg(vm, args, argc, 1)) : JV_HOLE;
}
/* new EventTarget(); new of any event's interface that is what its dictionary gives (constructor = case('Event_new')) */
jv script_events_new(js_vm *vm, uint32_t m, uint32_t iface, uint32_t args, uint32_t argc, jv newt) {
    (void)newt;
    return m == EventTarget_new ? jv_obj(idl_new(vm, iface, 0)) : script_event_new(vm, iface, args, argc);
}

/* ---- the document's end, the collector ---- */

/* document.open(): the document's and the window's listeners gone; the page at rest: those of nodes destroyed */
void script_events_clear(js_vm *vm, int all) {
    struct js_host *h = vm->host;
    for (uint32_t i = 1; i < len(h->lsn); i++) {
        sh_lsn l = h->lsn[i];
        if (!(l.flags & SL_LIVE) || (l.target != JS_WINDOW && (l.target & SH_OBJECT_TARGET))) continue;
        if (all || (l.target != JS_WINDOW && !h->d->node[l.target].live)) ev_take(vm, i);
    }
}
void script_events_roots(js_vm *vm, vector<jv> *out) {
    struct js_host *h = vm->host;
    for (size_t i = 1; i < len(h->lsn); i++) {
        sh_lsn l = h->lsn[i];
        if ((l.flags & SL_LIVE) && l.fn && (l.target == JS_WINDOW || !(l.target & SH_OBJECT_TARGET))) push(*out, jv_obj(l.fn));
    }
    for (size_t k = 0; k < len(h->disp); k++) push(*out, jv_obj(h->disp[k].ev));
    for (size_t i = 0; i < len(h->steps); i++) {
        uint32_t ts[] = { h->steps[i].at, h->steps[i].target, h->steps[i].related };
        for (int j = 0; j < 3; j++) if (ts[j] != JS_WINDOW && (ts[j] & SH_OBJECT_TARGET)) push(*out, jv_obj(ts[j] & ~SH_OBJECT_TARGET));
    }
}
/* the callbacks of the objects marked so far (live, a byte an object) */
void script_events_held(js_vm *vm, const uint8_t *live, vector<jv> *out) {
    struct js_host *h = vm->host;
    for (size_t g = 1; g < len(h->lgrp); g++) {
        uint32_t t = h->lgrp[g].target;
        if (!h->lgrp[g].first || t == JS_WINDOW || !(t & SH_OBJECT_TARGET) || !live[t & ~SH_OBJECT_TARGET]) continue;
        for (uint32_t i = h->lgrp[g].first; i; i = h->lsn[i].next) if (h->lsn[i].fn && !live[h->lsn[i].fn]) push(*out, jv_obj(h->lsn[i].fn));
    }
}
/* ... and the listeners of those that died, whose numbers other objects take */
void script_events_dead(js_vm *vm, const uint8_t *live) {
    struct js_host *h = vm->host;
    for (uint32_t i = 1; i < len(h->lsn); i++) {
        sh_lsn l = h->lsn[i];
        if ((l.flags & SL_LIVE) && l.target != JS_WINDOW && (l.target & SH_OBJECT_TARGET) && !live[l.target & ~SH_OBJECT_TARGET]) ev_take(vm, i);
    }
}
