/* src/script/pairs.c -- the interfaces that are lists of pairs (Web IDL's iterable<K, V>, 3.7.10): URLSearchParams,
   FormData and Headers. Each has entries(), keys(), values() and forEach() of these (src/script/idl/pairs.pl), its
   Symbol.iterator its entries.

   An iterator is LIVE: a step asks its object for its pairs as they are then, and gives the one at its place, so a pair
   added while a page goes through them is come to, and one deleted before the place moves the next back over it. What
   an object's pairs are is its unit's to say (script_params_pairs, script_headers_pairs, script_formdata_pairs): a flat
   array of names and values. That of a Headers or a FormData is made anew only when one of them has changed (the
   host's pairs_rev). */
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
#include "idl.h"
#include "idl/pairs.h"

/* the interfaces: the kind of their objects, their name; an iterator's prototype is the host's of the same place from
   HP_ITERATORS on */
static const struct { uint32_t kind; const char *name; } sp_of[] = { { HK_PARAMS, "URLSearchParams" }, { HK_HEADERS, "Headers" }, { HK_FORMDATA, "FormData" } };
#define SP_N 3

static uint32_t sp_place(js_vm *vm, uint32_t o) {
    uint32_t i = 0;
    while (i < SP_N && sp_of[i].kind != idl_kind(vm->objs[o].c)) i++;
    return i;
}
/* an object's pairs as they are now: an array of its names and values in turn, from the member *first on */
static uint32_t sp_pairs(js_vm *vm, uint32_t o, uint32_t *first) {
    uint32_t kind = idl_kind(vm->objs[o].c);
    *first = 0;
    if (kind == HK_PARAMS) return script_params_pairs(vm, o, first);
    return kind == HK_HEADERS ? script_headers_pairs(vm, o) : script_formdata_pairs(vm, o);
}
static jv sp_illegal(js_vm *vm) { return js_throw_msg(vm, vm->type_error_proto, "Illegal invocation"); }

/* a step's result: `done' is its first member, as Chromium's bindings make it */
static jv sp_result(js_vm *vm, jv v, int done) {
    uint32_t r = js_obj_new(vm, JK_PLAIN, vm->object_proto);
    js_define(vm, r, A_DONE, jv_bool(done), 0);
    js_define(vm, r, A_VALUE, v, 0);
    return jv_obj(r);
}
/* an iterator's prototype, its next() the interface's (its place in the native's x) */
static uint32_t sp_proto(js_vm *vm, uint32_t i) {
    struct js_host *h = vm->host;
    if (h->protos[HP_ITERATORS + i]) return h->protos[HP_ITERATORS + i];
    uint32_t p = js_obj_new(vm, JK_PLAIN, vm->iterator_proto), a = js_atom_ascii(vm, "next"), f = js_native_new(vm, NATIVE_pairs_next, a, 0);
    char tag[40];
    h->protos[HP_ITERATORS + i] = p;
    vm->objs[f].x = jv_num(i);
    js_define(vm, p, a, jv_obj(f), 0);
    snprintf(tag, sizeof tag, "%s Iterator", sp_of[i].name);
    js_define(vm, p, JS_SYM_KEY | JSYM_TO_STRING_TAG, sh_cstr(vm, tag), JS_SHAPE_HIDDEN | JS_SHAPE_READONLY);
    return p;
}
/* an iterator: its object, the pairs it had when they were last asked for and the host's pairs_rev then, in the array its
   x holds; the place of its next pair in its a, what it gives in its b (Pairs_entries ...) */
static jv sp_iterator(js_vm *vm, uint32_t o, uint32_t what) {
    uint32_t held = js_array_new(vm, 0), it = js_obj_new(vm, JK_HOST, sp_proto(vm, sp_place(vm, o)));
    js_array_push(vm, held, jv_obj(o));
    js_array_push(vm, held, JV_UNDEF);
    js_array_push(vm, held, jv_num(0));
    vm->objs[it].c = HK_PAIRITER;
    vm->objs[it].b = what;
    vm->objs[it].x = jv_obj(held);
    return jv_obj(it);
}
static jv sp_next(js_vm *vm, uint32_t it) {
    uint32_t held = jv_idx(vm->objs[it].x), o = jv_idx(js_array_get(vm, held, 0)), first = 0, pairs = 0, rev = vm->host->pairs_rev;
    jv had = js_array_get(vm, held, 1);
    if (jv_is_obj(had) && jv_dbl(js_array_get(vm, held, 2)) == (double)rev) pairs = jv_idx(had);
    else {
        pairs = sp_pairs(vm, o, &first);
        if (idl_kind(vm->objs[o].c) != HK_PARAMS) {
            js_array_set(vm, held, 1, jv_obj(pairs));
            js_array_set(vm, held, 2, jv_num(rev));
        }
    }
    uint32_t at = first + 2 * vm->objs[it].a, what = vm->objs[it].b;
    if (at + 1 >= vm->objs[pairs].b) return sp_result(vm, JV_UNDEF, 1);
    vm->objs[it].a++;
    jv k = js_array_get(vm, pairs, at), v = js_array_get(vm, pairs, at + 1);
    if (what == Pairs_keys) return sp_result(vm, k, 0);
    if (what == Pairs_values) return sp_result(vm, v, 0);
    uint32_t pair = js_array_new(vm, 0);
    js_array_push(vm, pair, k);
    js_array_push(vm, pair, v);
    return sp_result(vm, jv_obj(pair), 0);
}
static jv sp_each(js_vm *vm, uint32_t o, jv fn, jv self) {
    uint32_t first = 0, pairs = 0, rev = 0;
    for (uint32_t k = 0;; k++) {
        if (!pairs || rev != vm->host->pairs_rev || idl_kind(vm->objs[o].c) == HK_PARAMS) pairs = sp_pairs(vm, o, &first);
        rev = vm->host->pairs_rev;
        uint32_t at = first + 2 * k;
        if (at + 1 >= vm->objs[pairs].b) return JV_UNDEF;
        jv cargs[3] = { js_array_get(vm, pairs, at + 1), js_array_get(vm, pairs, at), jv_obj(o) };
        js_call(vm, fn, self, cargs, 3);
        if (vm->throwing) return JV_HOLE;
    }
}

jv script_pairs_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    jv fn = js_arg(vm, args, argc, 0);
    if (m != Pairs_forEach) return sp_iterator(vm, o, m);
    if (!js_is_callable(vm, fn)) return idl_throw(vm, "parameter 1 is not of type 'Function'.");
    return sp_each(vm, o, fn, js_arg(vm, args, argc, 1));
}
/* an iterator's next(), and the members of a Headers */
jv script_pairs_native(js_vm *vm, uint32_t id, jv callee, jv thisv, uint32_t args, uint32_t argc) {
    uint32_t o = jv_is_obj(thisv) && vm->objs[jv_idx(thisv)].kind == JK_HOST ? jv_idx(thisv) : 0;
    if (!o) return sp_illegal(vm);
    if (id == NATIVE_pairs_next) {
        uint32_t i = (uint32_t)jv_dbl(vm->objs[jv_idx(callee)].x);
        if (idl_kind(vm->objs[o].c) != HK_PAIRITER || sp_place(vm, jv_idx(js_array_get(vm, jv_idx(vm->objs[o].x), 0))) != i) return sp_illegal(vm);
        return sp_next(vm, o);
    }
    if (idl_kind(vm->objs[o].c) != HK_HEADERS) return sp_illegal(vm);
    if (id != NATIVE_headers_forEach) return sp_iterator(vm, o, id == NATIVE_headers_keys ? Pairs_keys : id == NATIVE_headers_values ? Pairs_values : Pairs_entries);
    jv fn = js_arg(vm, args, argc, 0);
    if (!argc) return js_throw_msg(vm, vm->type_error_proto, "Failed to execute 'forEach' on 'Headers': 1 argument required, but only 0 present.");
    if (!js_is_callable(vm, fn)) return js_throw_msg(vm, vm->type_error_proto, "Failed to execute 'forEach' on 'Headers': parameter 1 is not of type 'Function'.");
    return sp_each(vm, o, fn, js_arg(vm, args, argc, 1));
}
void script_pairs_headers(js_vm *vm, uint32_t p) {
    static const struct { const char *name; uint32_t id, arity; } of[] = {
        { "entries", NATIVE_headers_entries, 0 }, { "forEach", NATIVE_headers_forEach, 1 }, { "keys", NATIVE_headers_keys, 0 }, { "values", NATIVE_headers_values, 0 } };
    for (size_t i = 0; i < sizeof of / sizeof of[0]; i++) {
        uint32_t a = js_atom_ascii(vm, of[i].name);
        js_define(vm, p, a, jv_obj(js_native_new(vm, of[i].id, a, of[i].arity)), 0);
    }
    js_define(vm, p, JS_KEY_ITERATOR, js_get(vm, jv_obj(p), js_atom_ascii(vm, "entries")), JS_SHAPE_HIDDEN);
}
