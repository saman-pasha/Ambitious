/* src/script/pairs.c -- the interfaces that are lists of pairs (Web IDL's iterable<K, V>, 3.7.10):
   URLSearchParams, Headers and FormData. Each has entries(), keys(), values() and forEach() of these,
   its Symbol.iterator its entries.

   An iterator is LIVE: a step asks its object for its pairs as they are then, and gives the one at its
   place, so a pair added while a page goes through them is come to, and one deleted before the place
   moves the next back over it. What an object's pairs are is its unit's to say (script_params_pairs,
   script_headers_pairs, script_formdata_pairs): a flat array of names and values. That of a Headers or
   a FormData is made anew only when one of them has changed (the host's pairs_rev). */
#include <stdio.h>
#include <string.h>
#include <vector.pl>
#include <amb.pl>
#include "../js/js.h"
amb_interface(dom);
amb_interface(net);
amb_interface(script);
#include "host.h"
#include "script.h"

enum { SP_ENTRIES = SH_PAIRS_FIRST, SP_KEYS, SP_VALUES, SP_FOREACH, SP_NEXT };
/* the interfaces: the kind of their objects, their name, the slot of their iterators' prototype (vm->web_protos) */
static const struct { uint32_t kind; const char *name; uint32_t proto; } sp_of[] = {
    { HK_PARAMS, "URLSearchParams", JW_PARAMS_ITER }, { HK_HEADERS, "Headers", JW_HEADERS_ITER }, { HK_FORMDATA, "FormData", JW_FORMDATA_ITER } };

/* an object's pairs as they are now: an array of its names and values in turn, from the member *first on */
static uint32_t sp_pairs(js_vm *vm, uint32_t o, uint32_t *first) {
    uint32_t kind = vm->objs[o].c;
    *first = 0;
    if (kind == HK_PARAMS) return script_params_pairs(vm, o, first);
    return kind == HK_HEADERS ? script_headers_pairs(vm, o) : script_formdata_pairs(vm, o);
}
static uint32_t sp_rev(const js_vm *vm) { return vm->host ? vm->host->pairs_rev : 0; }
static uint32_t sp_length(const js_vm *vm, uint32_t a) { return vm->objs[a].b; }
static jv sp_illegal(js_vm *vm) { return js_throw_msg(vm, vm->type_error_proto, "Illegal invocation"); }

/* a step's result: in a page `done' is its first member, as Chromium's bindings make it */
static jv sp_result(js_vm *vm, jv v, int done) {
    if (!vm->host) return js_iter_result(vm, v, done);
    uint32_t r = js_obj_new(vm, JK_PLAIN, vm->object_proto);
    js_define(vm, r, A_DONE, jv_bool(done), 0);
    js_define(vm, r, A_VALUE, v, 0);
    return jv_obj(r);
}
/* an iterator: its object, the pairs it had when they were last asked for and the host's pairs_rev then, in the
   array its x holds; the place of its next pair in its a, what it gives in its b */
static jv sp_next(js_vm *vm, uint32_t it) {
    uint32_t held = jv_idx(vm->objs[it].x), o = jv_idx(js_array_get(vm, held, 0)), first = 0, pairs = 0, rev = sp_rev(vm);
    jv had = js_array_get(vm, held, 1);
    if (jv_is_obj(had) && jv_dbl(js_array_get(vm, held, 2)) == (double)rev) pairs = jv_idx(had);
    else {
        pairs = sp_pairs(vm, o, &first);
        if (vm->objs[o].c != HK_PARAMS) {
            js_array_set(vm, held, 1, jv_obj(pairs));
            js_array_set(vm, held, 2, jv_num(rev));
        }
    }
    uint32_t at = first + 2 * vm->objs[it].a, what = vm->objs[it].b;
    if (at + 1 >= sp_length(vm, pairs)) return sp_result(vm, JV_UNDEF, 1);
    vm->objs[it].a++;
    jv k = js_array_get(vm, pairs, at), v = js_array_get(vm, pairs, at + 1);
    if (what == SP_KEYS) return sp_result(vm, k, 0);
    if (what == SP_VALUES) return sp_result(vm, v, 0);
    uint32_t pair = js_array_new(vm, 0);
    js_array_push(vm, pair, k);
    js_array_push(vm, pair, v);
    return sp_result(vm, jv_obj(pair), 0);
}

jv script_pairs_call(js_vm *vm, uint32_t id, jv callee, jv thisv, uint32_t args, uint32_t argc, int *handled) {
    *handled = 1;
    /* which interface's native this is, in its x */
    uint32_t i = jv_is_obj(callee) ? (uint32_t)jv_dbl(vm->objs[jv_idx(callee)].x) : 0;
    uint32_t o = jv_is_obj(thisv) && vm->objs[jv_idx(thisv)].kind == JK_HOST ? jv_idx(thisv) : 0;
    if (i >= sizeof sp_of / sizeof sp_of[0] || !o) return sp_illegal(vm);
    if (id == SP_NEXT) {
        if (vm->objs[o].c != HK_PAIRITER || vm->objs[jv_idx(js_array_get(vm, jv_idx(vm->objs[o].x), 0))].c != sp_of[i].kind) return sp_illegal(vm);
        return sp_next(vm, o);
    }
    if (vm->objs[o].c != sp_of[i].kind) return sp_illegal(vm);
    if (id != SP_FOREACH) {
        uint32_t held = js_array_new(vm, 0);
        js_array_push(vm, held, thisv);
        js_array_push(vm, held, JV_UNDEF);
        js_array_push(vm, held, jv_num(0));
        uint32_t it = js_obj_new(vm, JK_HOST, vm->web_protos[sp_of[i].proto]);
        vm->objs[it].c = HK_PAIRITER;
        vm->objs[it].b = id;
        vm->objs[it].x = jv_obj(held);
        return jv_obj(it);
    }
    jv fn = js_arg(vm, args, argc, 0), self = js_arg(vm, args, argc, 1);
    char msg[160];
    if (!argc || !js_is_callable(vm, fn)) {
        snprintf(msg, sizeof msg, "Failed to execute 'forEach' on '%s': %s", sp_of[i].name,
                 argc ? "parameter 1 is not of type 'Function'." : "1 argument required, but only 0 present.");
        return js_throw_msg(vm, vm->type_error_proto, msg);
    }
    uint32_t first = 0, pairs = 0, rev = 0;
    for (uint32_t k = 0;; k++) {
        if (!pairs || rev != sp_rev(vm) || vm->objs[o].c == HK_PARAMS) pairs = sp_pairs(vm, o, &first);
        rev = sp_rev(vm);
        uint32_t at = first + 2 * k;
        if (at + 1 >= sp_length(vm, pairs)) return JV_UNDEF;
        jv cargs[3] = { js_array_get(vm, pairs, at + 1), js_array_get(vm, pairs, at), thisv };
        js_call(vm, fn, self, cargs, 3);
        if (vm->throwing) return JV_HOLE;
    }
}

/* a native of an interface's (its place in sp_of), a member of p that is enumerated as Web IDL has it */
static void sp_method(js_vm *vm, uint32_t p, const char *name, uint32_t id, uint32_t arity, uint32_t i) {
    uint32_t a = js_atom_ascii(vm, name), f = js_native_new(vm, id, a, arity);
    vm->objs[f].x = jv_num(i);
    js_define(vm, p, a, jv_obj(f), 0);
}
void script_pairs_setup(js_vm *vm, uint32_t kind, uint32_t p) {
    uint32_t i = 0;
    char tag[40];
    while (i + 1 < sizeof sp_of / sizeof sp_of[0] && sp_of[i].kind != kind) i++;
    sp_method(vm, p, "entries", SP_ENTRIES, 0, i);
    sp_method(vm, p, "forEach", SP_FOREACH, 1, i);
    sp_method(vm, p, "keys", SP_KEYS, 0, i);
    sp_method(vm, p, "values", SP_VALUES, 0, i);
    js_define(vm, p, JS_KEY_ITERATOR, js_get(vm, jv_obj(p), js_atom_ascii(vm, "entries")), JS_SHAPE_HIDDEN);
    uint32_t ip = js_obj_new(vm, JK_PLAIN, vm->iterator_proto);
    vm->web_protos[sp_of[i].proto] = ip;
    sp_method(vm, ip, "next", SP_NEXT, 0, i);
    snprintf(tag, sizeof tag, "%s Iterator", sp_of[i].name);
    js_define(vm, ip, JS_SYM_KEY | JSYM_TO_STRING_TAG, sh_cstr(vm, tag), JS_SHAPE_HIDDEN | JS_SHAPE_READONLY);
}
