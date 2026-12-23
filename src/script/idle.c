/* src/script/idle.c -- requestIdleCallback (W3C requestidlecallback; Phase 12at, item 3): callbacks run when the page has
   nothing else to do, each told how long it may take.

   IN VIRTUAL TIME a page is idle between two of its tasks. The first callback asked for plans a period, a task of the
   timers' queue one step past the next frame's (so that a timeout of 0 and an animation frame asked for in the same turn
   come first, as in Chromium); a period runs the callbacks asked for before it began, in their order, a microtask
   checkpoint after each, until its end: 50 ms, or the moment the next timer is due. Those left, and those asked for in
   a callback, are the next period's. While a timer is due already the page is busy, and no period begins but behind it.
   A callback asked for with a timeout is late when that has passed: it is called on a busy page too, didTimeout true and
   no time left to it.

   timeRemaining() reads the page's clock (js_clock), which each reading and the work done since the last move on, so that a
   loop that works while time remains comes to its end. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <vector.pl>
#include <amb.pl>
amb_interface(dom);
amb_interface(net);
amb_interface(script);
#include "../js/js.h"
#include "host.h"
#include "script.h"
#include "idl.h"
#include "idl/idle.h"

/* a waiting callback's four places in the array; how far off a period is planned, how long one lasts (ms) */
enum { ID_ID, ID_FN, ID_LATE, ID_RUN, ID_N };
#define ID_OFF 17
#define ID_PERIOD 50

static double id_num(js_vm *vm, uint32_t field) {
    jv v = idl_field(vm, vm->global, field);
    return jv_is_num(v) ? jv_dbl(v) : 0;
}
static uint32_t id_list(js_vm *vm) {
    jv v = idl_field(vm, vm->global, KEPT_idle);
    if (jv_is_obj(v)) return jv_idx(v);
    uint32_t a = js_array_new(vm, 0);
    idl_set_field(vm, vm->global, KEPT_idle, jv_obj(a));
    return a;
}
static void id_plan(js_vm *vm) {
    if (id_num(vm, KEPT_idle_on)) return;
    idl_set_field(vm, vm->global, KEPT_idle_on, jv_num(1));
    sh_task_call(vm, ID_OFF, jv_obj(idl_native(vm, NATIVE_idle, JV_UNDEF)), JV_UNDEF);
}

static jv id_request(js_vm *vm, jv fn, jv options) {
    double late = 0;
    if (!js_is_callable(vm, fn)) return idl_throw(vm, "parameter 1 is not of type 'Function'.");
    if (!jv_is_nullish(options) && !jv_is_obj(options)) return idl_throw(vm, "The provided value is not of type 'IdleRequestOptions'.");
    if (jv_is_obj(options)) {
        jv t = js_get(vm, options, js_atom_ascii(vm, "timeout"));
        if (!vm->throwing && t != JV_UNDEF) late = (double)(uint32_t)js_to_int32(js_to_number(vm, t));
        if (vm->throwing) return JV_HOLE;
    }
    double id = id_num(vm, KEPT_idle_id) + 1;
    idl_set_field(vm, vm->global, KEPT_idle_id, jv_num(id));
    uint32_t a = id_list(vm);
    js_array_push(vm, a, jv_num(id));
    js_array_push(vm, a, fn);
    if (late) {
        double due = vm->now + (late > ID_OFF ? late : ID_OFF), first = id_num(vm, KEPT_idle_due);
        if (!first || due < first) idl_set_field(vm, vm->global, KEPT_idle_due, jv_num(due));
        late = due;
    } else late = -1;
    js_array_push(vm, a, jv_num(late));
    js_array_push(vm, a, jv_num(vm->cur_run));
    id_plan(vm);
    return jv_num(id);
}
/* the callback of an id let go: the ids ascend */
static jv id_cancel(js_vm *vm, jv v) {
    double id = (double)(uint32_t)js_to_int32(js_to_number(vm, v));
    if (vm->throwing) return JV_HOLE;
    uint32_t a = id_list(vm), lo = (uint32_t)id_num(vm, KEPT_idle_first) / ID_N, hi = vm->objs[a].b / ID_N;
    while (lo < hi) {
        uint32_t m = (lo + hi) / 2;
        double x = jv_dbl(js_array_get(vm, a, m * ID_N + ID_ID));
        if (x == id) { js_array_set(vm, a, m * ID_N + ID_FN, JV_UNDEF); break; }
        if (x < id) lo = m + 1;
        else hi = m;
    }
    return JV_UNDEF;
}

/* a callback called with its deadline, its error reported; 0 when the page is to stop */
static int id_call(js_vm *vm, jv fn, uint32_t run, int late, double end) {
    uint32_t dl = idl_new(vm, IDL_IdleDeadline, 0), saved = vm->cur_run;
    idl_set_field(vm, dl, IdleDeadline_didTimeout, jv_bool(late));
    idl_set_field(vm, dl, KEPT_idle_end, jv_num(late ? vm->now : end));
    jv arg = jv_obj(dl);
    vm->cur_run = run;
    js_call(vm, fn, JV_UNDEF, &arg, 1);
    if (vm->throwing == 1) {
        jv e = vm->exception;
        vm->throwing = 0;
        vm->exception = JV_UNDEF;
        js_report_error(vm, e, SCRIPT_PHASE_TIMER);
    }
    vm->cur_run = saved;
    if (vm->throwing) return 0;
    sh_checkpoint(vm);
    return !vm->throwing;
}
/* the callback at a place of the list, taken off it: 0 when there is none there any more */
static int id_take(js_vm *vm, uint32_t at, jv *fn, uint32_t *run) {
    uint32_t a = id_list(vm);
    *fn = js_array_get(vm, a, at + ID_FN);
    *run = (uint32_t)jv_dbl(js_array_get(vm, a, at + ID_RUN));
    js_array_set(vm, a, at + ID_FN, JV_UNDEF);
    return *fn != JV_UNDEF;
}
/* whether the callback at a place was asked for with a timeout that has passed */
static int id_late(js_vm *vm, uint32_t at) {
    double due = jv_dbl(js_array_get(vm, id_list(vm), at + ID_LATE));
    return due >= 0 && vm->now > due;
}
/* on a busy page: those whose timeout has passed, from the place at to last; 0 when the page is to stop */
static int id_overdue(js_vm *vm, uint32_t at, uint32_t last) {
    double first = id_num(vm, KEPT_idle_due), next = 0;
    if (!first || vm->now <= first) return 1;
    for (uint32_t i = at; i < last; i += ID_N) {
        jv fn;
        uint32_t run;
        double due = jv_dbl(js_array_get(vm, id_list(vm), i + ID_LATE));
        if (due >= 0 && !id_late(vm, i) && (!next || due < next)) next = due;
        if (id_late(vm, i) && id_take(vm, i, &fn, &run) && !id_call(vm, fn, run, 1, 0)) return 0;
    }
    idl_set_field(vm, vm->global, KEPT_idle_due, jv_num(next));
    return 1;
}
static void id_period(js_vm *vm) {
    uint32_t at = (uint32_t)id_num(vm, KEPT_idle_first), last = vm->objs[id_list(vm)].b, ran = 0;
    double end = vm->now + ID_PERIOD;
    for (size_t i = 0; i < len(vm->timers); i++) if (vm->timers[i].live && vm->timers[i].due < end) end = vm->timers[i].due;
    if (end <= vm->now) {
        if (!id_overdue(vm, at, last)) return;
        sh_task_call(vm, 0, jv_obj(idl_native(vm, NATIVE_idle, JV_UNDEF)), JV_UNDEF);
        return;
    }
    idl_set_field(vm, vm->global, KEPT_idle_on, jv_num(0));
    while (at < last) {
        jv fn;
        uint32_t run;
        int late = id_late(vm, at);
        if (ran && !late && vm->now >= end) break;
        int there = id_take(vm, at, &fn, &run);
        at += ID_N;
        idl_set_field(vm, vm->global, KEPT_idle_first, jv_num(at));
        if (!there) continue;
        ran++;
        if (!id_call(vm, fn, run, late, end)) return;
    }
    /* what is left waits for the next period; a list all called, or most of it, begins anew */
    uint32_t a = id_list(vm), n = vm->objs[a].b;
    if (at == n || (at >= 4096 && at * 2 >= n)) {
        uint32_t b = js_array_new(vm, 0);
        for (uint32_t i = at; i < n; i++) js_array_push(vm, b, js_array_get(vm, a, i));
        idl_set_field(vm, vm->global, KEPT_idle, jv_obj(b));
        idl_set_field(vm, vm->global, KEPT_idle_first, jv_num(0));
    }
    if (at < n) id_plan(vm);
}

jv script_idle_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    if (m == window_requestIdleCallback) return id_request(vm, js_arg(vm, args, argc, 0), js_arg(vm, args, argc, 1));
    if (m == window_cancelIdleCallback) return id_cancel(vm, js_arg(vm, args, argc, 0));
    /* IdleDeadline.timeRemaining() */
    jv end = idl_field(vm, o, KEPT_idle_end);
    double left = jv_is_num(end) ? jv_dbl(end) - js_clock(vm) : 0;
    return jv_num(left > 0 ? floor(left * 10) / 10 : 0);
}
jv script_idle_native(js_vm *vm, uint32_t id, jv callee, jv thisv, uint32_t args, uint32_t argc) {
    (void)id; (void)callee; (void)thisv; (void)args; (void)argc;
    id_period(vm);
    return JV_UNDEF;
}
