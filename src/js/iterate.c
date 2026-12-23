/* src/js/iterate.c -- how an iterable's values are read, by its kind or by the iteration protocol, and the built-ins that
   read them one after another as V8 does: Array.from, the collections' constructors, Object.fromEntries, the groupings.

   An array, a typed array, an arguments object, a Map, a Set or a string is iterated by its kind, with no call for a
   value, as long as no script is in the way: its Symbol.iterator is the function the engine made (vm->ways: where that is
   kept in the built-in prototype, and what it is), and so is the next of its iterators. Anything else goes by the
   protocol: its Symbol.iterator called, the next of what that gives read once. */
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <vector.pl>
#include "js.h"

/* the ways: five prototypes' Symbol.iterator, the next of the arrays', Maps', Sets' and strings' iterators, and the
   Symbol.iterator of iterators themselves */
enum { JW_ARRAY, JW_TYPED, JW_MAP, JW_SET, JW_STRING, JW_NEXT, JW_SELF = 9 };

static void way_set(js_vm *vm, uint32_t w, uint32_t proto, uint32_t key) {
    uint32_t slot = vm->shapes[js_shape_find(vm, vm->objs[proto].shape, key)].slot;
    vm->ways[w].proto = proto;
    vm->ways[w].slot = slot;
    vm->ways[w].fn = vm->slots[vm->objs[proto].slots + slot];
}
void js_ways_init(js_vm *vm) {
    way_set(vm, JW_ARRAY, vm->array_proto, JS_KEY_ITERATOR);
    way_set(vm, JW_TYPED, vm->typedarray_proto, JS_KEY_ITERATOR);
    way_set(vm, JW_MAP, vm->map_proto, JS_KEY_ITERATOR);
    way_set(vm, JW_SET, vm->set_proto, JS_KEY_ITERATOR);
    way_set(vm, JW_STRING, vm->string_proto, JS_KEY_ITERATOR);
    way_set(vm, JW_NEXT, vm->array_iter_proto, A_NEXT);
    way_set(vm, JW_NEXT + 1, vm->map_iter_proto, A_NEXT);
    way_set(vm, JW_NEXT + 2, vm->set_iter_proto, A_NEXT);
    way_set(vm, JW_NEXT + 3, vm->string_iter_proto, A_NEXT);
    way_set(vm, JW_SELF, vm->iterator_proto, JS_KEY_ITERATOR);
}
/* whether a way is still as the engine made it */
static int way_stands(js_vm *vm, uint32_t w) {
    js_way y = vm->ways[w];
    return vm->slots[vm->objs[y.proto].slots + y.slot] == y.fn;
}
/* the way of a value's kind, or none (JW_SELF) */
static uint32_t way_of(js_vm *vm, jv v) {
    if (jv_is_str(v)) return JW_STRING;
    if (!jv_is_obj(v)) return JW_SELF;
    uint32_t o = jv_idx(v);
    switch (vm->objs[o].kind) {
    case JK_ARRAY: case JK_ARGUMENTS: return JW_ARRAY;
    case JK_TYPEDARRAY: return JW_TYPED;
    case JK_MAP: return (vm->objs[o].flags & JO_WEAK) ? JW_SELF : JW_MAP;
    case JK_SET: return (vm->objs[o].flags & JO_WEAK) ? JW_SELF : JW_SET;
    case JK_STRING: return JW_STRING;
    default: return JW_SELF;
    }
}
/* ... and that of its iterators' next */
static uint32_t way_next(uint32_t w) { return w <= JW_TYPED ? JW_NEXT : JW_NEXT + w - 1; }

/* whether o has no property of its own but its kind's (its shape is its prototype's root) */
static int bare(js_vm *vm, uint32_t o) { return !vm->shapes[vm->objs[o].shape].count; }

/* a generator as its function made it: no property of its own nor of its prototype's, what those inherit the engine's */
static int gen_plain(js_vm *vm, uint32_t o) {
    uint32_t p = vm->objs[o].proto, g = vm->generator_proto;
    if (!bare(vm, o) || !p || vm->objs[p].kind != JK_PLAIN || !bare(vm, p) || vm->objs[p].proto != g || vm->objs[g].proto != vm->iterator_proto) return 0;
    uint32_t e = js_shape_find(vm, vm->objs[g].shape, A_NEXT);
    return e && vm->slots[vm->objs[g].slots + vm->shapes[e].slot] == jv_obj(vm->gen_fns[0]) &&
           !js_shape_find(vm, vm->objs[g].shape, JS_KEY_ITERATOR) && way_stands(vm, JW_SELF);
}

/* whether v is iterated by its kind, said without a property's reading: a string, a generator, or an object as its
   constructor makes it, nothing changed. Other objects' Symbol.iterator tells (js_iter_with) */
int js_iter_plain(js_vm *vm, jv v) {
    uint32_t w = way_of(vm, v);
    if (w == JW_SELF) return jv_is_obj(v) && vm->objs[jv_idx(v)].kind == JK_GENERATOR && gen_plain(vm, jv_idx(v));
    if (jv_is_obj(v) && (vm->objs[jv_idx(v)].proto != vm->ways[w].proto || !bare(vm, jv_idx(v)))) return 0;
    return way_stands(vm, w) && way_stands(vm, way_next(w));
}
/* the iterator over v's own values, as its kind has them */
jv js_iter_by_kind(js_vm *vm, jv v) {
    if (jv_is_str(v)) return jv_obj(js_iter_new(vm, jv_idx(v), JI_STRING));
    uint32_t o = jv_idx(v), k = vm->objs[o].kind;
    if (k == JK_MAP) return jv_obj(js_iter_new(vm, o, JI_MAP));
    if (k == JK_SET) return jv_obj(js_iter_new(vm, o, JI_SET));
    if (k == JK_STRING) return jv_obj(js_iter_new(vm, jv_idx(vm->objs[o].x), JI_STRING));
    if (k == JK_GENERATOR) return jv_obj(js_iter_new(vm, o, JI_GEN));
    return jv_obj(js_iter_new(vm, o, JI_ARRAY));
}
/* v's iterator, its Symbol.iterator f read, a function */
jv js_iter_with(js_vm *vm, jv v, jv f) {
    uint32_t w = way_of(vm, v);
    if (w != JW_SELF && f == vm->ways[w].fn && way_stands(vm, way_next(w))) return js_iter_by_kind(vm, v);
    jv it = f == vm->ways[JW_SELF].fn ? v : js_call(vm, f, v, 0, 0);
    if (vm->throwing) return JV_HOLE;
    if (!jv_is_obj(it)) return js_throw_msg(vm, vm->type_error_proto, "Result of the Symbol.iterator method is not an object");
    jv next = js_get(vm, it, A_NEXT);
    if (vm->throwing) return JV_HOLE;
    uint32_t io = jv_idx(it), k = vm->objs[io].kind;
    /* the engine's own iterators, stepped with no call */
    if (bare(vm, io) && jv_is_obj(next) && vm->objs[jv_idx(next)].kind == JK_NATIVE) {
        if (k == JK_ITER) return it;
        if (k == JK_GENERATOR && next == jv_obj(vm->gen_fns[0])) return jv_obj(js_iter_new(vm, io, JI_GEN));
    }
    uint32_t r = js_iter_new(vm, io, JI_PROTOCOL);
    vm->objs[r].x = next;
    return jv_obj(r);
}

/* an iterator over array arr's values as an interface's entries(), keys() and values() give a script one (Web IDL's default
   iterator objects): its prototype, one for each name ("Headers Iterator"), has the arrays' next and the name */
jv js_iter_object(js_vm *vm, uint32_t arr, const char *name) {
    uint32_t key = js_atom_ascii(vm, name), fl = 0;
    jv p = JV_UNDEF;
    if (!vm->iter_protos) vm->iter_protos = js_obj_new(vm, JK_PLAIN, 0);
    if (!js_get_own(vm, vm->iter_protos, key, &p, &fl)) {
        p = jv_obj(js_obj_new(vm, JK_PLAIN, vm->iterator_proto));
        js_define(vm, jv_idx(p), A_NEXT, vm->ways[JW_NEXT].fn, 0);
        js_define(vm, jv_idx(p), JS_SYM_KEY | JSYM_TO_STRING_TAG, jv_str(key), JS_SHAPE_HIDDEN | JS_SHAPE_READONLY);
        js_define(vm, vm->iter_protos, key, p, 0);
    }
    uint32_t it = js_iter_new(vm, arr, JI_ARRAY);
    js_set_proto(vm, it, jv_idx(p));
    vm->objs[it].x = JV_TRUE;            /* (its results' done before their value) */
    return jv_obj(it);
}

/* ---- the built-ins that read an iterable, each value used as it comes ---- */

/* what was thrown while a value was used: the iterator closed, the error kept */
static jv it_shut(js_vm *vm, jv it) {
    if (vm->throwing == 1) js_iter_close(vm, jv_idx(it));
    return JV_HOLE;
}
/* an entry's key and value: 0 when x is no object, or its reading threw */
static int it_entry(js_vm *vm, jv x, jv *k, jv *v) {
    if (!jv_is_obj(x)) { js_value_error(vm, "Iterator value ", x, " is not an entry object"); return 0; }
    uint32_t o = jv_idx(x), a = vm->objs[o].a;
    if (vm->objs[o].kind == JK_ARRAY && vm->objs[o].b >= 2 && vm->slots[a] != JV_HOLE && vm->slots[a + 1] != JV_HOLE) {
        *k = vm->slots[a];
        *v = vm->slots[a + 1];
        return 1;
    }
    *k = js_get_value(vm, x, jv_num(0));
    if (vm->throwing) return 0;
    *v = js_get_value(vm, x, jv_num(1));
    return !vm->throwing;
}

/* a new collection's adder (its set or add) that is no function: V8's words */
static void coll_no_adder(js_vm *vm, jv f, const char *name, jv c) {
    const char *mid = "' returned for property '", *mid2 = "' of object '", *end = "' is not a function";
    vector<char> m;
    push(m, '\'');
    js_value_text(vm, f, &m);
    append_range(m, mid, strlen(mid));
    append_range(m, name, strlen(name));
    append_range(m, mid2, strlen(mid2));
    js_value_text(vm, c, &m);
    append_range(m, end, strlen(end));
    push(m, 0);
    js_throw_msg(vm, vm->type_error_proto, data(m));
}
/* a new Map's, Set's, WeakMap's or WeakSet's iterable (ECMA-262 24.1.1.2): each entry or value given to its adder, read
   first; adder: the native whose work js_coll_op does here (0: none). 0 when it threw */
int js_coll_fill(js_vm *vm, uint32_t c, jv items, uint32_t adder) {
    int map = vm->objs[c].kind == JK_MAP;
    jv f = js_get(vm, jv_obj(c), map ? A_SET : A_ADD);
    if (vm->throwing) return 0;
    if (!js_is_callable(vm, f)) { coll_no_adder(vm, f, map ? "set" : "add", jv_obj(c)); return 0; }
    int direct = adder && vm->objs[jv_idx(f)].kind == JK_NATIVE && vm->objs[jv_idx(f)].a == adder;
    jv it = js_iter_of(vm, items), x;
    if (vm->throwing) return 0;
    while (js_iter_step(vm, jv_idx(it), &x)) {
        jv k = x, v = JV_UNDEF;
        if (map && !it_entry(vm, x, &k, &v)) { it_shut(vm, it); return 0; }
        if (direct) { js_coll_op(vm, map ? JCOLL_SET : JCOLL_ADD, c, k, v); continue; }
        jv av[2] = { k, v };
        js_call(vm, f, jv_obj(c), av, map ? 2 : 1);
        if (vm->throwing) { it_shut(vm, it); return 0; }
    }
    return !vm->throwing;
}

/* Object.fromEntries(items) */
jv js_from_entries(js_vm *vm, jv items) {
    if (items == JV_NULL && vm->host) return js_throw_msg(vm, vm->type_error_proto, "null is not iterable");
    if (jv_is_nullish(items)) return js_throw_msg(vm, vm->type_error_proto, "undefined is not iterable");
    jv it = js_iter_of(vm, items), x;
    if (vm->throwing) return JV_HOLE;
    uint32_t o = js_obj_new(vm, JK_PLAIN, vm->object_proto);
    while (js_iter_step(vm, jv_idx(it), &x)) {
        jv k = JV_UNDEF, v = JV_UNDEF;
        int ok = it_entry(vm, x, &k, &v);
        uint32_t key = ok ? js_prop_key(vm, k, &ok) : 0;
        if (!ok) return it_shut(vm, it);
        js_define(vm, o, key, v, 0);
    }
    if (!vm->throwing) return jv_obj(o);
    /* (V8 closes the iterator whose step threw, too) */
    if (vm->objs[jv_idx(it)].c == JI_PROTOCOL) vm->objs[jv_idx(it)].b = 0;
    return it_shut(vm, it);
}

/* Object.groupBy(items, f), and Map.groupBy (map) */
jv js_group_by(js_vm *vm, jv items, jv f, int map) {
    if (jv_is_nullish(items) && map) return js_throw_msg(vm, vm->type_error_proto, "Map.groupBy called on null or undefined");
    if (jv_is_nullish(items)) return js_throw_msg(vm, vm->type_error_proto, "Object.groupBy called on null or undefined");
    if (!js_is_callable(vm, f)) return js_value_error(vm, "", f, " is not a function");
    jv it = js_iter_of(vm, items), x;
    if (vm->throwing) return JV_HOLE;
    uint32_t out = map ? js_coll_new(vm, JK_MAP, vm->map_proto) : js_obj_new(vm, JK_PLAIN, 0);
    for (double i = 0; js_iter_step(vm, jv_idx(it), &x); i++) {
        jv av[2] = { x, jv_num(i) };
        jv k = js_call(vm, f, JV_UNDEF, av, 2), g = JV_UNDEF;
        int ok = !vm->throwing;
        uint32_t key = ok && !map ? js_prop_key(vm, k, &ok) : 0, fl = 0;
        if (!ok) return it_shut(vm, it);
        if (map) g = js_coll_op(vm, JCOLL_GET, out, k, JV_UNDEF);
        else if (!js_get_own(vm, out, key, &g, &fl)) g = JV_UNDEF;
        if (g == JV_UNDEF) {
            g = jv_obj(js_array_new(vm, 0));
            if (map) js_coll_op(vm, JCOLL_SET, out, k, g);
            else js_define(vm, out, key, g, 0);
        }
        js_array_push(vm, jv_idx(g), x);
    }
    return vm->throwing ? JV_HOLE : jv_obj(out);
}

/* ---- Array.from (ECMA-262 23.1.2.1), V8's array-from.tq ----
   c: its receiver, when that is a constructor other than Array; else undefined, an array made. The receiver is constructed
   once the source's Symbol.iterator is read and before that is called */
static int from_put(js_vm *vm, jv c, jv out, double k, jv x) {
    if (vm->throwing) return 0;
    if (c == JV_UNDEF) { js_array_push(vm, jv_idx(out), x); return 1; }
    return js_create_data_throw(vm, out, jv_num(k), x);
}
static jv from_end(js_vm *vm, jv c, jv out, double k) {
    if (vm->throwing) return JV_HOLE;
    if (c != JV_UNDEF && !js_set_throw(vm, out, jv_str(A_LENGTH), jv_num(k))) return JV_HOLE;
    return out;
}
static jv from_mapped(js_vm *vm, jv map, jv thisa, jv x, double k) {
    if (map == JV_UNDEF || vm->throwing) return x;
    jv av[2] = { x, jv_num(k) };
    return js_call(vm, map, thisa, av, 2);
}
/* a source with no iterator: by its length */
static jv from_like(js_vm *vm, jv c, jv items, jv map, jv thisa) {
    jv o = js_to_object(vm, items);
    if (vm->throwing) return JV_HOLE;
    jv nv = js_get(vm, o, A_LENGTH);
    double n = vm->throwing ? 0 : js_to_number(vm, nv);
    if (vm->throwing) return JV_HOLE;
    n = n >= 1 ? (n > 9007199254740991.0 ? 9007199254740991.0 : floor(n)) : 0;
    jv av[1] = { jv_num(n) }, out;
    if (c == JV_UNDEF && n > 4294967295.0) return js_throw_msg(vm, vm->range_error_proto, "Invalid array length");
    if (c == JV_UNDEF) out = jv_obj(js_array_new(vm, 0));
    else out = js_construct(vm, c, av, 1, c);
    if (vm->throwing) return JV_HOLE;
    for (double k = 0; k < n; k++) {
        jv x = js_get_value(vm, o, jv_num(k));
        x = from_mapped(vm, map, thisa, x, k);
        if (!from_put(vm, c, out, k, x)) return JV_HOLE;
    }
    return from_end(vm, c, out, n);
}
jv js_array_from(js_vm *vm, jv c, jv items, jv map, jv thisa) {
    if (map != JV_UNDEF && !js_is_callable(vm, map)) return js_not_function(vm, map);
    if (jv_is_nullish(items)) { js_iter_of(vm, items); return JV_HOLE; }      /* (V8's words: an iteration's) */
    int plain = js_iter_plain(vm, items);
    jv f = plain ? JV_UNDEF : js_get(vm, items, JS_KEY_ITERATOR), out, it, x;
    if (vm->throwing) return JV_HOLE;
    if (!plain && jv_is_nullish(f)) return from_like(vm, c, items, map, thisa);
    if (!plain && !js_is_callable(vm, f))
        return js_throw_msg(vm, vm->type_error_proto, "%Array%.from requires that the property of the first argument, items[Symbol.iterator], when exists, be a function");
    if (c == JV_UNDEF) out = jv_obj(js_array_new(vm, 0));
    else out = js_construct(vm, c, 0, 0, c);
    if (vm->throwing) return JV_HOLE;
    if (plain && c == JV_UNDEF && map == JV_UNDEF) { js_spread(vm, jv_idx(out), items, 0); return vm->throwing ? JV_HOLE : out; }
    if (plain) it = js_iter_by_kind(vm, items);
    else it = js_iter_with(vm, items, f);
    if (vm->throwing) return JV_HOLE;
    double k = 0;
    for (; js_iter_step(vm, jv_idx(it), &x); k++) {
        jv y = from_mapped(vm, map, thisa, x, k);
        if (!from_put(vm, c, out, k, y)) return it_shut(vm, it);
    }
    return from_end(vm, c, out, k);
}
