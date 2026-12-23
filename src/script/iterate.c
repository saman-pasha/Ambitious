/* src/script/iterate.c -- the iterators of Web IDL's iterable and setlike interfaces (Web IDL 3.7.9; Phase 12at, item 3):
   entries(), keys(), values() and forEach() over an object's pairs, live: next() asks the object for its pair of a number,
   so that a pair added while it is iterated comes, and one taken out before it moves those after it up (as Chromium's do).
   Each interface's iterators have a prototype of their own, named after it ("Headers Iterator"), below the engine's
   %IteratorPrototype% (a setlike one's below %SetIteratorPrototype%), its next() for these iterators alone. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <vector.pl>
#include <amb.pl>
amb_interface(dom);
amb_interface(net);
amb_interface(script);
#include "../js/js.h"
#include "host.h"
#include "script.h"
#include "idl.h"
#include "idl/iterate.h"

/* the i-th pair of an object of the interface: 1 and its key and value, 0 past the last */
static int it_pair(js_vm *vm, uint32_t iface, uint32_t o, uint32_t i, jv *k, jv *v) {
    if (iface == IDL_FontFaceSet) return script_fonts_pair(vm, o, i, k, v);
    return 0;
}
static uint32_t it_proto(js_vm *vm, uint32_t iface) {
    uint32_t ip = idl_proto(vm, iface);
    jv kept = idl_field(vm, ip, KEPT_iterate_proto);
    char name[80];
    if (jv_is_obj(kept)) return jv_idx(kept);
    /* a setlike interface's are a Set's too */
    uint32_t p = js_obj_new(vm, JK_PLAIN, iface == IDL_FontFaceSet ? vm->set_iter_proto : vm->iterator_proto);
    snprintf(name, sizeof name, "%s Iterator", IDL_NAMES + IDL_NAME_AT[IDL_IFACES[iface].name]);
    js_define(vm, p, js_atom_ascii(vm, "next"), jv_obj(js_native_new(vm, NATIVE_iterate_next, js_atom_ascii(vm, "next"), 0)), 0);
    js_define(vm, p, JS_SYM_KEY | JSYM_TO_STRING_TAG, sh_cstr(vm, name), JS_SHAPE_HIDDEN | JS_SHAPE_READONLY);
    idl_set_field(vm, p, KEPT_iterate_of, jv_num(iface));
    idl_set_field(vm, ip, KEPT_iterate_proto, jv_obj(p));
    return p;
}
jv sh_iterator(js_vm *vm, uint32_t iface, uint32_t o, uint32_t what) {
    uint32_t it = js_obj_new(vm, JK_PLAIN, it_proto(vm, iface));
    idl_set_field(vm, it, KEPT_iterate_over, jv_obj(o));
    idl_set_field(vm, it, KEPT_iterate_at, jv_num(0));
    idl_set_field(vm, it, KEPT_iterate_what, jv_num(what));
    idl_set_field(vm, it, KEPT_iterate_of, jv_num(iface));
    return jv_obj(it);
}
/* { done, value }, in Web IDL's order */
static jv it_result(js_vm *vm, jv v, int done) {
    uint32_t r = js_obj_new(vm, JK_PLAIN, vm->object_proto);
    js_set(vm, jv_obj(r), js_atom_ascii(vm, "done"), jv_bool(done));
    js_set(vm, jv_obj(r), js_atom_ascii(vm, "value"), v);
    return jv_obj(r);
}
jv script_iterate_native(js_vm *vm, uint32_t id, jv callee, jv thisv, uint32_t args, uint32_t argc) {
    (void)id; (void)callee; (void)args; (void)argc;
    jv over = jv_is_obj(thisv) ? idl_field(vm, jv_idx(thisv), KEPT_iterate_over) : JV_HOLE, k = JV_UNDEF, v = JV_UNDEF;
    if (!jv_is_obj(over)) return js_throw_msg(vm, vm->type_error_proto, "Illegal invocation");
    uint32_t it = jv_idx(thisv), i = (uint32_t)jv_dbl(idl_field(vm, it, KEPT_iterate_at)), what = (uint32_t)jv_dbl(idl_field(vm, it, KEPT_iterate_what));
    if (i == ~0u || !it_pair(vm, (uint32_t)jv_dbl(idl_field(vm, it, KEPT_iterate_of)), jv_idx(over), i, &k, &v)) {
        /* past the end once, for good */
        idl_set_field(vm, it, KEPT_iterate_at, jv_num(~0u));
        return vm->throwing ? JV_HOLE : it_result(vm, JV_UNDEF, 1);
    }
    idl_set_field(vm, it, KEPT_iterate_at, jv_num(i + 1.0));
    if (what == SH_KEYS) return it_result(vm, k, 0);
    if (what == SH_VALUES) return it_result(vm, v, 0);
    uint32_t pair = js_array_new(vm, 0);
    js_array_push(vm, pair, k);
    js_array_push(vm, pair, v);
    return it_result(vm, jv_obj(pair), 0);
}
/* forEach(callback, thisArg): callback(value, key, object) */
jv sh_for_each(js_vm *vm, uint32_t iface, uint32_t o, jv fn, jv self) {
    if (!js_is_callable(vm, fn)) return idl_throw(vm, "parameter 1 is not of type 'Function'.");
    for (uint32_t i = 0;; i++) {
        jv a[3] = { JV_UNDEF, JV_UNDEF, jv_obj(o) };
        if (!it_pair(vm, iface, o, i, &a[1], &a[0])) break;
        js_call(vm, fn, self, a, 3);
        if (vm->throwing) return JV_HOLE;
    }
    return vm->throwing ? JV_HOLE : JV_UNDEF;
}
