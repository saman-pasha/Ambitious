/* src/js/fromasync.c -- Array.fromAsync (ES2026), as V8 has it (its array-from-async.tq).

   A call makes a promise and a run kept in an array of values: what it reads, what it makes, the mapper, how far it is
   and what it waits for. Each await is a reaction that goes on with the run (js_from_async_go), so a value takes the
   turns of the microtasks V8's takes: a source iterable (async, or sync seen as async) one for each step's promise and
   one for the mapper's; an array-like one for each element. No call of a script's stays on the stack between them.

   V8's own ways, held to node: the error of a step ends the run once the iterator is closed (its return called and
   awaited), whatever step it was, a next that threw included; an element's result that is no object is named by the
   function ("Iterator result Array.fromAsync is not an object"). Where V8 never settles the promise, or calls return for
   ever (a return that throws or rejects), the run ends as the standard has it: with the error that closed it. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <vector.pl>
#include "js.h"

/* a run's values */
enum { FA_PROMISE, FA_OUT, FA_ITER, FA_LIKE, FA_MAP, FA_THIS, FA_INDEX, FA_LEN, FA_WAIT, FA_ERROR, FA_OK, FA_ERR, FA_N };
/* what it waits for (FA_WAIT): a step's result, a value to map, a value to keep, its iterator closed */
enum { FW_RESULT, FW_VALUE, FW_KEEP, FW_CLOSED };

static uint32_t fa_num(js_vm *vm, uint32_t r, uint32_t i) { return (uint32_t)jv_dbl(js_array_get(vm, r, i)); }

static void fa_settle(js_vm *vm, uint32_t r, int rejected, jv v) {
    uint32_t p = jv_idx(js_array_get(vm, r, FA_PROMISE));
    if (rejected) js_promise_settle(vm, p, 1, v);
    else js_promise_resolve_with(vm, p, v);
}

/* the exception in flight, taken */
static jv fa_caught(js_vm *vm) {
    jv e = vm->exception;
    vm->throwing = 0;
    vm->exception = JV_UNDEF;
    return e;
}

static void fa_await(js_vm *vm, uint32_t r, uint32_t what, jv v) {
    js_array_set(vm, r, FA_WAIT, jv_num(what));
    uint32_t p = js_promise_of(vm, v);
    if (vm->throwing) return;
    js_promise_react(vm, p, js_array_get(vm, r, FA_OK), js_array_get(vm, r, FA_ERR), JV_UNDEF, 0);
}

/* the run ended by an error: its iterator closed first, its return's result awaited */
static void fa_fail(js_vm *vm, uint32_t r, jv e) {
    jv it = js_array_get(vm, r, FA_ITER), res = JV_UNDEF;
    if (jv_is_obj(it)) {
        js_array_set(vm, r, FA_ERROR, e);
        int k = js_aiter_call(vm, jv_idx(it), 4, JV_UNDEF, &res);
        if (vm->throwing == 1) (void)fa_caught(vm);
        else if (k > 0) {
            fa_await(vm, r, FW_CLOSED, res);
            if (vm->throwing != 1) return;
            (void)fa_caught(vm);
        }
    }
    if (vm->throwing != 2) fa_settle(vm, r, 1, e);
}

static void fa_throw(js_vm *vm, const char *before, jv v, const char *after) {
    vector<char> m;
    append_range(m, before, strlen(before));
    if (v != JV_HOLE) js_value_text(vm, v, &m);
    append_range(m, after, strlen(after));
    push(m, 0);
    js_throw_msg(vm, vm->type_error_proto, data(m));
}

/* a step's result (awaited): 1 with its value in *v, 0 done, -1 thrown */
static int fa_result(js_vm *vm, jv res, jv *v) {
    if (!jv_is_obj(res)) { fa_throw(vm, "Iterator result Array.fromAsync is not an object", JV_HOLE, ""); return -1; }
    jv d = js_get(vm, res, A_DONE);
    if (vm->throwing) return -1;
    if (js_truthy(vm, d)) return 0;
    *v = js_get(vm, res, A_VALUE);
    return vm->throwing ? -1 : 1;
}

/* the run gone on with from what it waited for, till it waits again (1), ends (0) or throws (-1) */
static int fa_run(js_vm *vm, uint32_t r, uint32_t what, jv v) {
    jv it = js_array_get(vm, r, FA_ITER), out = js_array_get(vm, r, FA_OUT), map = js_array_get(vm, r, FA_MAP);
    for (;;) {
        uint32_t i = fa_num(vm, r, FA_INDEX);
        if (what == FW_RESULT) {
            int k = fa_result(vm, v, &v);
            if (k < 0) return -1;
            if (!k) return js_set_throw(vm, out, jv_str(A_LENGTH), jv_num(i)) ? 0 : -1;
            what = FW_VALUE;
        }
        if (what == FW_VALUE && map != JV_UNDEF) {
            jv av[2] = { v, jv_num(i) };
            v = js_call(vm, map, js_array_get(vm, r, FA_THIS), av, 2);
            if (vm->throwing) return -1;
            fa_await(vm, r, FW_KEEP, v);
            return vm->throwing ? -1 : 1;
        }
        if (what != FW_CLOSED) {
            if (!js_create_data_throw(vm, out, jv_num(i), v)) return -1;
            i++;
            js_array_set(vm, r, FA_INDEX, jv_num(i));
        }
        /* the next value asked for (FW_CLOSED: the first) */
        if (jv_is_obj(it)) {
            jv res = JV_UNDEF;
            if (js_aiter_call(vm, jv_idx(it), 3, JV_UNDEF, &res) < 0) return -1;
            fa_await(vm, r, FW_RESULT, res);
            return vm->throwing ? -1 : 1;
        }
        double n = jv_dbl(js_array_get(vm, r, FA_LEN));
        if ((double)i >= n) return js_set_throw(vm, out, jv_str(A_LENGTH), jv_num(n)) ? 0 : -1;
        v = js_get_value(vm, js_array_get(vm, r, FA_LIKE), jv_num(i));
        if (vm->throwing) return -1;
        fa_await(vm, r, FW_VALUE, v);
        return vm->throwing ? -1 : 1;
    }
}

static void fa_go(js_vm *vm, uint32_t r, uint32_t what, jv v) {
    int k = fa_run(vm, r, what, v);
    if (vm->throwing == 1) fa_fail(vm, r, fa_caught(vm));
    else if (!k && !vm->throwing) fa_settle(vm, r, 0, js_array_get(vm, r, FA_OUT));
}

/* a run's await answered (its reaction's function f, whose x is the run) */
jv js_from_async_go(js_vm *vm, uint32_t f, int rejected, jv v) {
    uint32_t r = jv_idx(vm->objs[f].x), what = fa_num(vm, r, FA_WAIT);
    if (what == FW_CLOSED) fa_settle(vm, r, 1, js_array_get(vm, r, FA_ERROR));
    else if (rejected) fa_fail(vm, r, v);
    else fa_go(vm, r, what, v);
    return JV_UNDEF;
}

/* items' iterator (its Symbol.asyncIterator's, else its Symbol.iterator's seen as an async one) in *it; none: undefined */
static int fa_open(js_vm *vm, jv items, jv *it) {
    int async = 1;
    jv f = js_get(vm, items, JS_KEY_ASYNC_ITERATOR);
    if (vm->throwing) return 0;
    if (jv_is_nullish(f)) {
        async = 0;
        f = js_get(vm, items, JS_KEY_ITERATOR);
        if (vm->throwing) return 0;
        if (jv_is_nullish(f)) return 1;
    }
    if (!js_is_callable(vm, f)) {
        fa_throw(vm, "Array.fromAsync requires that the property of the first argument, items[Symbol.", JV_HOLE,
                 async ? "asyncIterator], when exists, be a function" : "iterator], when exists, be a function");
        return 0;
    }
    jv o = js_call(vm, f, items, 0, 0);
    if (vm->throwing) return 0;
    if (!jv_is_obj(o)) { fa_throw(vm, "Result of the Symbol.iterator method is not an object", JV_HOLE, ""); return 0; }
    uint32_t oi = jv_idx(o), k = vm->objs[oi].kind, rec;
    if (!async && k == JK_ITER) rec = oi;
    else if (!async && k == JK_GENERATOR) rec = js_iter_new(vm, oi, JI_GEN);
    else {
        /* (a sync iterator's next is read again for the async one V8 makes of it, which calls that) */
        jv next = js_get(vm, o, A_NEXT);
        if (!async && !vm->throwing) next = js_get(vm, o, A_NEXT);
        if (vm->throwing) return 0;
        rec = js_iter_new(vm, oi, async ? JI_ASYNC : JI_PROTOCOL);
        vm->objs[rec].x = next;
    }
    *it = jv_obj(async ? rec : js_iter_new(vm, rec, JI_FROM_SYNC));
    return 1;
}

/* the run set up: its source, what it makes (this's own, when it is a constructor) */
static int fa_start(js_vm *vm, uint32_t r, jv c, jv items) {
    jv map = js_array_get(vm, r, FA_MAP), it = JV_UNDEF, like = JV_UNDEF, out;
    double n = 0;
    if (map != JV_UNDEF && !js_is_callable(vm, map)) { fa_throw(vm, "", map, " is not a function"); return 0; }
    if (!fa_open(vm, items, &it)) return 0;
    if (!jv_is_obj(it)) {
        like = js_to_object(vm, items);
        if (vm->throwing) return 0;
        jv nv = js_get(vm, like, A_LENGTH);
        n = vm->throwing ? 0 : js_to_number(vm, nv);
        if (vm->throwing) return 0;
        n = n >= 1 ? (n > 9007199254740991.0 ? 9007199254740991.0 : floor(n)) : 0;
    }
    if (js_is_constructor(vm, c)) {
        jv av[1] = { jv_num(n) };
        out = js_construct(vm, c, av, jv_is_obj(it) ? 0 : 1, c);
        if (vm->throwing) return 0;
    } else {
        out = jv_obj(js_array_new(vm, 0));
        if (n > 4294967295.0) { js_throw_msg(vm, vm->range_error_proto, "Invalid array length"); return 0; }
        if (!js_array_set_length_checked(vm, jv_idx(out), n)) return 0;
    }
    js_array_set(vm, r, FA_ITER, it);
    js_array_set(vm, r, FA_LIKE, like);
    js_array_set(vm, r, FA_LEN, jv_num(n));
    js_array_set(vm, r, FA_OUT, out);
    return 1;
}

/* Array.fromAsync(items, mapper, thisArg): ok and err the natives its awaits are answered with (js_from_async_go) */
jv js_from_async(js_vm *vm, jv thisv, uint32_t args, uint32_t argc, uint32_t ok, uint32_t err) {
    uint32_t p = js_promise_new(vm), r = js_array_new(vm, 0);
    for (uint32_t i = 0; i < FA_N; i++) js_array_push(vm, r, i == FA_INDEX || i == FA_WAIT ? jv_num(0) : JV_UNDEF);
    uint32_t f = js_native_new(vm, ok, A_EMPTY, 1), g = js_native_new(vm, err, A_EMPTY, 1);
    vm->objs[f].x = jv_obj(r);
    vm->objs[g].x = jv_obj(r);
    js_array_set(vm, r, FA_PROMISE, jv_obj(p));
    js_array_set(vm, r, FA_OK, jv_obj(f));
    js_array_set(vm, r, FA_ERR, jv_obj(g));
    js_array_set(vm, r, FA_MAP, js_arg(vm, args, argc, 1));
    js_array_set(vm, r, FA_THIS, js_arg(vm, args, argc, 2));
    if (fa_start(vm, r, thisv, js_arg(vm, args, argc, 0))) fa_go(vm, r, FW_CLOSED, JV_UNDEF);
    else if (vm->throwing == 1) js_promise_settle(vm, p, 1, fa_caught(vm));
    return vm->throwing ? JV_HOLE : jv_obj(p);
}
