/* for-in, as V8 has it (ECMA-262's EnumerateObjectProperties): the enumerable string keys of the object and of its
   prototypes, each once, a key of an object nearer, enumerable or not, hiding a prototype's of its name; and each key
   asked for again when its turn comes, one deleted before it passed over. A proxy says its keys (ownKeys) and its
   prototype (getPrototypeOf) first, then of each key in its turn what it is (getOwnPropertyDescriptor); above a proxy
   among the prototypes V8 looks no further for keys, above one that is the object itself it does. */
#include <stdlib.h>
#include "js.h"

#define FORIN_PROXIES 102400u       /* a chain of prototypes past more proxies than these is V8's stack overflow */

/* string s put in a set of strings (open addressing, each one's index plus one; n held): 1 when it was there */
static int js_strset_put(js_vm *vm, vector<uint32_t> *set, size_t *n, uint32_t s) {
    if ((*n + 1) * 2 > len(*set)) {
        size_t cap = len(*set) ? len(*set) * 2 : 64;
        vector<uint32_t> old;
        for (size_t i = 0; i < len(*set); i++) if ((*set)[i]) push(old, (*set)[i]);
        clear(*set);
        resize(*set, cap, 0);
        for (size_t i = 0; i < len(old); i++) {
            size_t j = js_str_hash(vm, old[i] - 1) & (cap - 1);
            while ((*set)[j]) j = (j + 1) & (cap - 1);
            (*set)[j] = old[i];
        }
    }
    size_t m = len(*set) - 1, j = js_str_hash(vm, s) & m;
    for (; (*set)[j]; j = (j + 1) & m) if (js_str_eq(vm, (*set)[j] - 1, s)) return 1;
    (*set)[j] = s + 1;
    (*n)++;
    return 0;
}

/* the proxy x's prototype in its place, np proxies passed: 0 when that threw */
static int fi_past(js_vm *vm, uint32_t *x, uint32_t *np) {
    *np += 1;
    if (*np > FORIN_PROXIES) { js_throw_msg(vm, vm->range_error_proto, "Maximum call stack size exceeded"); return 0; }
    jv p = js_proxy_get_proto(vm, *x);
    if (vm->throwing) return 0;
    *x = jv_is_obj(p) ? jv_idx(p) : 0;
    return 1;
}

/* whether ordinary object x has no enumerable key, said by its shape: a prototype, nearly always */
static int fi_none(js_vm *vm, uint32_t x) {
    uint32_t k = vm->objs[x].kind;
    if ((vm->objs[x].flags & JO_EXOTIC) || (k != JK_PLAIN && (k != JK_ARRAY || vm->objs[x].b))) return 0;
    for (uint32_t e = vm->objs[x].shape; vm->shapes[e].count; e = vm->shapes[e].parent)
        if (!(vm->shapes[e].flags & JS_SHAPE_HIDDEN)) return 0;
    return 1;
}
/* the keys of array arr from i on put in the set */
static void fi_put(js_vm *vm, uint32_t arr, uint32_t i, vector<uint32_t> *seen, size_t *n) {
    for (; i < vm->objs[arr].b; i++) js_strset_put(vm, seen, n, jv_idx(js_array_get(vm, arr, i)));
}

/* the iterator over v's keys, its array the object they are of and then the keys (none for undefined, null, a number);
   a hole when a proxy's trap threw. The first object's keys are taken as they are; a set of the names passed is made when
   a prototype has some too (below: the first object whose names are not all in it yet) */
jv js_forin(js_vm *vm, jv v) {
    uint32_t keys = js_array_new(vm, 0), it = js_iter_new(vm, keys, JI_KEYS);
    js_array_push(vm, keys, JV_UNDEF);
    vm->objs[it].b = 1;
    if (!jv_is_obj(v) && !jv_is_str(v)) return jv_obj(it);
    uint32_t o = jv_idx(js_to_object(vm, v)), all = keys, below = 0, np = 0;
    int from_proxy = vm->objs[o].kind == JK_PROXY;
    vector<uint32_t> seen;
    size_t nseen = 0;
    vm->slots[vm->objs[keys].a] = jv_obj(o);
    for (uint32_t x = o; x;) {
        int px = vm->objs[x].kind == JK_PROXY;
        if (!px && x != o && fi_none(vm, x)) { if (!below) below = x; x = vm->objs[x].proto; continue; }
        if (x != o && all == keys) { all = js_array_new(vm, 0); fi_put(vm, keys, 1, &seen, &nseen); }
        uint32_t from = vm->objs[all].b;
        if (px) js_proxy_forin_keys(vm, x, all);
        else js_own_keys(vm, x, 1, all);
        if (vm->throwing) return JV_HOLE;
        /* (a proxy is no way through to the objects before it: their names are taken before it is passed) */
        if (below && (vm->objs[all].b > from || px)) {
            uint32_t hidden = js_array_new(vm, 0);
            for (; below != x; below = vm->objs[below].proto) js_own_keys(vm, below, 0, hidden);
            fi_put(vm, hidden, 0, &seen, &nseen);
            below = 0;
        }
        for (uint32_t i = from; all != keys && i < vm->objs[all].b; i++) {
            jv k = js_array_get(vm, all, i);
            if (!js_strset_put(vm, &seen, &nseen, jv_idx(k))) js_array_push(vm, keys, k);
        }
        if (!px) { if (!below) below = x; x = vm->objs[x].proto; }
        else if (!fi_past(vm, &x, &np)) return JV_HOLE;
        else if (!from_proxy) break;
    }
    return jv_obj(it);
}

/* whether x has an element i of its kind's own: an array's, an arguments object's, a typed array's, a string's character */
static int fi_elem(js_vm *vm, uint32_t x, uint32_t i) {
    uint32_t k = vm->objs[x].kind;
    if (k == JK_STRING) return i < vm->strs[jv_idx(vm->objs[x].x)].len;
    if (k == JK_TYPEDARRAY) return i < vm->objs[x].b;
    if (k == JK_ARGUMENTS) x = vm->objs[x].a;
    else if (k != JK_ARRAY) return 0;
    return i < vm->objs[x].b && vm->slots[vm->objs[x].a + i] != JV_HOLE;
}
/* whether o has the key still, by itself or its prototypes, a proxy's enumerable: 0 too when that threw */
static int fi_there(js_vm *vm, uint32_t o, uint32_t key) {
    uint32_t np = 0, i = 0;
    int index = js_atom_index(vm, key, &i);
    if (index && fi_elem(vm, o, i)) return 1;      /* (no atom made of an index) */
    uint32_t atom = js_atom(vm, key);
    for (uint32_t x = o; x;) {
        if (index && fi_elem(vm, x, i)) return 1;
        uint32_t k = vm->objs[x].kind;
        jv v = JV_UNDEF;
        uint32_t fl = 0;
        if (k == JK_PROXY) {
            int h = js_proxy_get_own(vm, x, atom, &v, &fl);
            if (vm->throwing) return 0;
            if (h) return !(fl & JS_SHAPE_HIDDEN);
            if (!fi_past(vm, &x, &np)) return 0;
            continue;
        }
        uint32_t e = js_shape_find(vm, vm->objs[x].shape, atom);
        if (e && vm->slots[vm->objs[x].slots + vm->shapes[e].slot] != JV_HOLE) return 1;
        if ((k != JK_PLAIN || (vm->objs[x].flags & JO_EXOTIC)) && js_get_own(vm, x, atom, &v, &fl)) return 1;
        x = vm->objs[x].proto;
    }
    return 0;
}

/* the next key into *out: 0 past the last, or when a trap threw */
int js_forin_step(js_vm *vm, uint32_t it, jv *out) {
    uint32_t keys = vm->objs[it].a;
    while (vm->objs[it].b < vm->objs[keys].b) {
        uint32_t a = vm->objs[keys].a, i = vm->objs[it].b++;
        jv k = vm->slots[a + i], o = vm->slots[a];
        if (fi_there(vm, jv_idx(o), jv_idx(k))) { *out = k; return 1; }
        if (vm->throwing) return 0;
    }
    return 0;
}
