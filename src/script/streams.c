/* src/script/streams.c -- the Streams Standard (streams.spec.whatwg.org) as Chromium has it: ReadableStream with its
   default controller and reader, gone through by for await, tee'd, piped; WritableStream with its controller and its
   writer; TransformStream; the two queuing strategies. Its operations bear the standard's names in their comments.

   AN OBJECT's internal slots are an array's values, the array in its x (st_get, st_set; the enums below name the places),
   so that the collector marks what they hold. A list read from its front (a queue of chunks and their sizes, the requests
   of a reader) is two slots: its array, of pairs, and the place of the first (st_add, st_front, st_shift).
   WHAT WAITS is a reaction of the engine's promises whose function is a native that holds the object to go on with
   (st_then): between two steps nothing stands on the stack, so a source that gives a million chunks at once nests no
   deeper than one that gives two, and the turns of the microtasks are the standard's.
   WHAT A READ IS FOR is a pair in its reader's list: a kind (SQ_*) and who asked, the promise read() gave, a tee, a pipe
   or an iterator.
   WHO ANSWERS A CONTROLLER is one of a few by its kind (SA_*): a script's object by its methods, a tee's branch, a
   transform's two sides, nobody any more (its algorithms cleared).

   TextDecoderStream and TextEncoderStream are transforms whose transformer is the engine's decoder and an encoder here
   (tx_*). Of a stream of bytes (type: 'bytes') there is the controller alone: its chunks are read as they were given, by a
   default reader. */
#include <math.h>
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
#include "idl/streams.h"

/* a stream's state: a writable's alone is ever erroring */
enum { SS_OPEN, SS_ERRORING, SS_CLOSED, SS_ERRORED };
/* a ReadableStream: its reader (undefined: not locked), what it failed with, its controller, whether it was read or
   cancelled */
enum { RS_STATE, RS_READER, RS_ERROR, RS_CTRL, RS_DISTURBED, RS_N };
/* a reader: its stream (undefined once it is released), its closed promise, its requests */
enum { RR_STREAM, RR_CLOSED, RR_LIST, RR_HEAD, RR_N };
/* a controller: its stream; its queue and the sum of its sizes; its strategy's size (undefined: 1 each) and high-water
   mark; who answers it, the object asked and three of its functions; whether its start is over; the natives its
   promises go on with, made once. A readable's: whether its close was asked for, whether it pulls, whether it is to pull
   again, whether its chunks are bytes. A writable's: its signal, made when it is asked for */
enum { SC_STREAM, SC_LIST, SC_HEAD, SC_TOTAL, SC_SIZE, SC_HWM, SC_KIND, SC_SOURCE, SC_F1, SC_F2, SC_F3, SC_STARTED, SC_OK, SC_ERR,
       SC_ASKED, SC_PULLING, SC_AGAIN, SC_BYTES, SC_N, SC_SIGNAL = SC_ASKED };
enum { SC_PULL = SC_F1, SC_CANCEL = SC_F2, SC_WRITE = SC_F1, SC_CLOSE = SC_F2, SC_ABORT = SC_F3 };
enum { SA_NONE, SA_SCRIPT, SA_TEE1, SA_TEE2, SA_TRANSFORM };
/* a WritableStream: its writer; its writes not begun (pairs, their promises), the one under way; a close asked for, one
   under way (promises); an abort asked for (its promise), its reason, whether the stream was failing already; whether
   its writer is to wait */
enum { WS_STATE, WS_WRITER, WS_ERROR, WS_CTRL, WS_LIST, WS_HEAD, WS_WRITING, WS_CLOSE, WS_CLOSING, WS_ABORT, WS_WHY, WS_WAS, WS_FULL, WS_N };
enum { WW_STREAM, WW_CLOSED, WW_READY, WW_N };
/* a TransformStream: its two sides, its controller, whether its writes wait, the promise of the change of that */
enum { TS_READABLE, TS_WRITABLE, TS_CTRL, TS_FULL, TS_CHANGE, TS_N };
/* its controller: who transforms (SX_*), the object and its two functions; a decoder's, the engine's object; an encoder's,
   the high surrogate that waits for its low one */
enum { TC_STREAM, TC_KIND, TC_SOURCE, TC_TRANSFORM, TC_FLUSH, TC_N, TC_HIGH = TC_TRANSFORM };
enum { SX_NONE, SX_SCRIPT, SX_DECODE, SX_ENCODE };
/* a TextDecoderStream, a TextEncoderStream: its transform */
enum { TX_STREAM, TX_N };
/* a tee: the stream and its reader; whether it reads, whether it is to read again; for each branch whether it is
   cancelled and why; the branches; the promise their cancel()s gave; the chunk read last */
enum { TE_STREAM, TE_READER, TE_READING, TE_AGAIN, TE_OUT1, TE_OUT2, TE_WHY1, TE_WHY2, TE_B1, TE_B2, TE_PROMISE, TE_CHUNK, TE_N };
/* a pipe: its ends, its reader and its writer, its promise; what it leaves undone (SK_*); whether it reads, whether it
   shuts down, how (SD_*), whether with an error and which; its last write; the chunk read last; its signal */
enum { PI_SOURCE, PI_DEST, PI_READER, PI_WRITER, PI_PROMISE, PI_KEEP, PI_READING, PI_DOWN, PI_HOW, PI_FAILED, PI_ERROR, PI_LAST, PI_CHUNK, PI_SIGNAL, PI_N };
enum { SK_CLOSE = 1, SK_ABORT = 2, SK_CANCEL = 4 };
enum { SD_NOTHING, SD_CLOSE, SD_ABORT, SD_CANCEL, SD_SIGNAL };
/* an iterator (Web IDL 3.7.10.2): its reader, whether it leaves its stream open; its promise under way, whether it is
   finished; the promise of the step under way */
enum { IT_READER, IT_KEEP, IT_ONGOING, IT_OVER, IT_STEP, IT_N };
/* what a read is for */
enum { SQ_PROMISE, SQ_TEE, SQ_PIPE, SQ_ITER };

static const char *const ST_READER_LOCKED = "ReadableStreamDefaultReader constructor can only accept readable streams that are not yet locked to a reader";
static const char *const ST_SIZE = "The return value of a queuing strategy's size function must be a finite, non-NaN, non-negative number";

/* ---- slots ---- */

static jv st_get(js_vm *vm, uint32_t o, uint32_t i) { return js_array_get(vm, jv_idx(vm->objs[o].x), i); }
static void st_set(js_vm *vm, uint32_t o, uint32_t i, jv v) { js_array_set(vm, jv_idx(vm->objs[o].x), i, v); }
static uint32_t st_obj(js_vm *vm, uint32_t o, uint32_t i) { jv v = st_get(vm, o, i); return jv_is_obj(v) ? jv_idx(v) : 0; }
static uint32_t st_num(js_vm *vm, uint32_t o, uint32_t i) { return (uint32_t)jv_dbl(st_get(vm, o, i)); }
static void st_put(js_vm *vm, uint32_t o, uint32_t i, uint32_t n) { st_set(vm, o, i, jv_num(n)); }
/* o given n slots: numbers all, but those that hold something else are set by whoever makes it */
static void st_slots(js_vm *vm, uint32_t o, uint32_t n) {
    uint32_t a = js_array_new(vm, 0);
    for (uint32_t i = 0; i < n; i++) js_array_push(vm, a, jv_num(0));
    vm->objs[o].x = jv_obj(a);
}
static uint32_t st_new(js_vm *vm, uint32_t iface, uint32_t n) {
    uint32_t o = idl_new(vm, iface, 0);
    st_slots(vm, o, n);
    return o;
}
/* a record no script sees */
static uint32_t st_record(js_vm *vm, uint32_t n) {
    uint32_t o = js_obj_new(vm, JK_HOST, 0);
    vm->objs[o].c = 0;
    st_slots(vm, o, n);
    return o;
}

/* a list's pairs: how many, one added, the first (its second in *b), the first taken away */
static uint32_t st_count(js_vm *vm, uint32_t o, uint32_t at) { return (vm->objs[st_obj(vm, o, at)].b - st_num(vm, o, at + 1)) / 2; }
static void st_empty(js_vm *vm, uint32_t o, uint32_t at) {
    st_set(vm, o, at, jv_obj(js_array_new(vm, 0)));
    st_put(vm, o, at + 1, 0);
}
static void st_add(js_vm *vm, uint32_t o, uint32_t at, jv a, jv b) {
    uint32_t l = st_obj(vm, o, at);
    js_array_push(vm, l, a);
    js_array_push(vm, l, b);
}
static jv st_front(js_vm *vm, uint32_t o, uint32_t at, jv *b) {
    uint32_t l = st_obj(vm, o, at), h = st_num(vm, o, at + 1);
    *b = js_array_get(vm, l, h + 1);
    return js_array_get(vm, l, h);
}
static void st_shift(js_vm *vm, uint32_t o, uint32_t at) {
    uint32_t l = st_obj(vm, o, at), h = st_num(vm, o, at + 1) + 2, n = vm->objs[l].b;
    js_array_set(vm, l, h - 2, JV_UNDEF);
    js_array_set(vm, l, h - 1, JV_UNDEF);
    if (h >= n || (h >= 64 && h * 2 > n)) {
        /* what was read given back */
        for (uint32_t i = h; i < n; i++) js_array_set(vm, l, i - h, js_array_get(vm, l, i));
        js_array_set_length(vm, l, n - h);
        h = 0;
    }
    st_put(vm, o, at + 1, h);
}

/* ---- promises ---- */

static uint32_t st_done(js_vm *vm) {
    uint32_t p = js_promise_new(vm);
    js_promise_settle(vm, p, 0, JV_UNDEF);
    return p;
}
static uint32_t st_refused(js_vm *vm, jv e) {
    uint32_t p = js_promise_new(vm);
    js_promise_settle(vm, p, 1, e);
    return p;
}
/* a promise whose rejection is no news to the page */
static void st_quiet(js_vm *vm, uint32_t p) { vm->objs[p].c |= JPF_HANDLED; }
static int st_pending(js_vm *vm, uint32_t p) { return vm->objs[p].a == JP_PENDING; }
/* the exception in flight, taken */
static jv st_caught(js_vm *vm) {
    jv e = vm->exception;
    vm->throwing = 0;
    vm->exception = JV_UNDEF;
    return e;
}
/* p's answer goes on with a native, its object x (0: none) */
static jv st_fn(js_vm *vm, uint32_t id, uint32_t x) { return id ? jv_obj(idl_native(vm, id, jv_obj(x))) : JV_UNDEF; }
static void st_then(js_vm *vm, uint32_t p, uint32_t ok, uint32_t err, uint32_t x) {
    js_promise_react(vm, p, st_fn(vm, ok, x), st_fn(vm, err, x), JV_UNDEF, 0);
}
/* ... the promise of what the native answers */
static uint32_t st_next(js_vm *vm, uint32_t p, uint32_t ok, uint32_t err, uint32_t x) {
    uint32_t t = js_promise_new(vm);
    js_promise_react(vm, p, st_fn(vm, ok, x), st_fn(vm, err, x), jv_obj(t), 0);
    return t;
}
/* a native run in a microtask of its own */
static void st_later(js_vm *vm, uint32_t id, uint32_t x) { js_job_push(vm, JOB_REACTION, 0, st_fn(vm, id, x), JV_UNDEF, JV_UNDEF); }

/* a TypeError in Chromium's words, thrown bare; made, its message with no member's name before it */
static jv st_type_error(js_vm *vm, const char *what) { return jv_obj(js_error_new(vm, vm->type_error_proto, js_str_ascii(vm, what))); }

/* a script's function called, its answer a promise (0: the script's time is over). None: done at once */
static uint32_t st_ask(js_vm *vm, jv fn, jv self, jv a, jv b, uint32_t argc) {
    if (fn == JV_UNDEF) return st_done(vm);
    jv argv[2] = { a, b };
    jv v = js_call(vm, fn, self, argv, argc);
    if (vm->throwing == 1) return st_refused(vm, st_caught(vm));
    return vm->throwing ? 0 : js_promise_of(vm, v);
}

/* ---- strategies ---- */

/* the members of a dictionary the standard reads itself (GetV): of undefined none, null refused */
static jv st_member(js_vm *vm, jv of, const char *name) {
    if (of == JV_UNDEF) return JV_UNDEF;
    if (of == JV_NULL) return idl_throw(vm, "Cannot convert undefined or null to object");
    return js_get(vm, of, js_atom_ascii(vm, name));
}
static int st_strategy(js_vm *vm, jv of, jv *size, jv *hwm) {
    *size = st_member(vm, of, "size");
    if (vm->throwing) return 0;
    *hwm = st_member(vm, of, "highWaterMark");
    return !vm->throwing;
}
/* (MakeSizeAlgorithmFromSizeFunction, ValidateAndNormalizeHighWaterMark) 0: thrown */
static int st_size_ok(js_vm *vm, jv size) {
    if (size == JV_UNDEF || js_is_callable(vm, size)) return 1;
    idl_throw(vm, "A queuing strategy's size property must be a function");
    return 0;
}
static int st_hwm(js_vm *vm, jv v, double usual, double *hwm) {
    *hwm = usual;
    if (v == JV_UNDEF) return 1;
    if (jv_is_sym(v)) { idl_throw(vm, "Cannot convert a Symbol value to a number"); return 0; }
    *hwm = js_to_number(vm, v);
    if (vm->throwing) return 0;
    if (*hwm >= 0) return 1;
    idl_throw_error(vm, vm->range_error_proto, "A queuing strategy's highWaterMark property must be a nonnegative, non-NaN number");
    return 0;
}
/* a method of a script's object: undefined, or a function */
static jv st_method(js_vm *vm, jv of, const char *whose, const char *name) {
    jv f = st_member(vm, of, name);
    if (vm->throwing || f == JV_UNDEF || js_is_callable(vm, f)) return vm->throwing ? JV_HOLE : f;
    char m[96];
    snprintf(m, sizeof m, "%s.%s must be a function or undefined", whose, name);
    return idl_throw(vm, m);
}

/* ---- controllers: what both kinds share ---- */

static uint32_t sc_new(js_vm *vm, uint32_t iface, uint32_t stream, uint32_t kind, jv source, double hwm, jv size) {
    uint32_t c = st_new(vm, iface, SC_N);
    st_set(vm, c, SC_STREAM, jv_obj(stream));
    st_empty(vm, c, SC_LIST);
    st_set(vm, c, SC_SIZE, size);
    st_set(vm, c, SC_HWM, jv_num(hwm));
    st_put(vm, c, SC_KIND, kind);
    st_set(vm, c, SC_SOURCE, source);
    for (uint32_t f = SC_F1; f <= SC_F3; f++) st_set(vm, c, f, JV_UNDEF);
    return c;
}
static double sc_room(js_vm *vm, uint32_t c) { return jv_dbl(st_get(vm, c, SC_HWM)) - jv_dbl(st_get(vm, c, SC_TOTAL)); }
/* ClearAlgorithms */
static void sc_clear(js_vm *vm, uint32_t c) {
    st_put(vm, c, SC_KIND, SA_NONE);
    st_set(vm, c, SC_SOURCE, JV_UNDEF);
    st_set(vm, c, SC_SIZE, JV_UNDEF);
    for (uint32_t f = SC_F1; f <= SC_F3; f++) st_set(vm, c, f, JV_UNDEF);
}
static void sc_empty(js_vm *vm, uint32_t c) {
    st_empty(vm, c, SC_LIST);
    st_put(vm, c, SC_TOTAL, 0);
}
/* a chunk's size: 0 when the strategy threw */
static int sc_measure(js_vm *vm, uint32_t c, jv chunk, jv *size) {
    jv fn = st_get(vm, c, SC_SIZE), argv[1] = { chunk };
    *size = jv_num(1);
    if (fn != JV_UNDEF) *size = js_call(vm, fn, JV_UNDEF, argv, 1);
    return !vm->throwing;
}
/* EnqueueValueWithSize: 0 thrown */
static int sc_enqueue(js_vm *vm, uint32_t c, jv chunk, jv size) {
    double n = js_to_number(vm, size);
    if (vm->throwing) return 0;
    if (!(n >= 0) || isinf(n)) { idl_throw_error(vm, vm->range_error_proto, ST_SIZE); return 0; }
    st_add(vm, c, SC_LIST, chunk, jv_num(n));
    st_set(vm, c, SC_TOTAL, jv_num(jv_dbl(st_get(vm, c, SC_TOTAL)) + n));
    return 1;
}
/* DequeueValue */
static jv sc_dequeue(js_vm *vm, uint32_t c) {
    jv size, chunk = st_front(vm, c, SC_LIST, &size);
    st_shift(vm, c, SC_LIST);
    double left = jv_dbl(st_get(vm, c, SC_TOTAL)) - jv_dbl(size);
    st_set(vm, c, SC_TOTAL, jv_num(left < 0 ? 0 : left));
    return chunk;
}

/* ---- what a read is answered with ---- */

static void te_ended(js_vm *vm, uint32_t t);
static void pi_ended(js_vm *vm, uint32_t p);
static void pi_failed(js_vm *vm, uint32_t p, jv e);
static void rr_release(js_vm *vm, uint32_t r);
static void rc_pull(js_vm *vm, uint32_t c);

/* a step's result, `done' its first member, as Chromium's bindings make it */
static jv sq_result(js_vm *vm, jv v, int done) {
    uint32_t r = js_obj_new(vm, JK_PLAIN, vm->object_proto);
    js_define(vm, r, A_DONE, jv_bool(done), 0);
    js_define(vm, r, A_VALUE, v, 0);
    return jv_obj(r);
}
static void sq_chunk(js_vm *vm, uint32_t kind, uint32_t who, jv chunk) {
    if (kind == SQ_PROMISE) js_promise_resolve_with(vm, who, sq_result(vm, chunk, 0));
    else if (kind == SQ_ITER) js_promise_resolve_with(vm, st_obj(vm, who, IT_STEP), chunk);
    else {
        st_set(vm, who, kind == SQ_TEE ? TE_CHUNK : PI_CHUNK, chunk);
        st_later(vm, kind == SQ_TEE ? NATIVE_te_chunk : NATIVE_pi_chunk, who);
    }
}
static void sq_ended(js_vm *vm, uint32_t kind, uint32_t who) {
    if (kind == SQ_PROMISE) js_promise_resolve_with(vm, who, sq_result(vm, JV_UNDEF, 1));
    else if (kind == SQ_TEE) te_ended(vm, who);
    else if (kind == SQ_PIPE) pi_ended(vm, who);
    else {
        rr_release(vm, st_obj(vm, who, IT_READER));
        /* (the end of the iteration: a promise fulfilled with a hole) */
        js_promise_settle(vm, st_obj(vm, who, IT_STEP), 0, JV_HOLE);
    }
}
static void sq_failed(js_vm *vm, uint32_t kind, uint32_t who, jv e) {
    if (kind == SQ_PROMISE) js_promise_settle(vm, who, 1, e);
    else if (kind == SQ_TEE) st_put(vm, who, TE_READING, 0);
    else if (kind == SQ_PIPE) { st_put(vm, who, PI_READING, 0); if (!st_num(vm, who, PI_DOWN)) pi_failed(vm, who, e); }
    else {
        rr_release(vm, st_obj(vm, who, IT_READER));
        js_promise_settle(vm, st_obj(vm, who, IT_STEP), 1, e);
    }
}

/* ---- readable streams ---- */

static uint32_t rs_ctrl(js_vm *vm, uint32_t s) { return st_obj(vm, s, RS_CTRL); }
/* every request of a reader answered: the stream's end, or its error */
static void rr_all(js_vm *vm, uint32_t r, int failed, jv e) {
    uint32_t l = st_obj(vm, r, RR_LIST), h = st_num(vm, r, RR_HEAD), n = vm->objs[l].b;
    if (h >= n) return;
    st_empty(vm, r, RR_LIST);
    for (; h + 1 < n; h += 2) {
        uint32_t kind = (uint32_t)jv_dbl(js_array_get(vm, l, h)), who = jv_idx(js_array_get(vm, l, h + 1));
        if (failed) sq_failed(vm, kind, who, e); else sq_ended(vm, kind, who);
    }
}
/* ReadableStreamClose */
static void rs_close(js_vm *vm, uint32_t s) {
    st_put(vm, s, RS_STATE, SS_CLOSED);
    uint32_t r = st_obj(vm, s, RS_READER);
    if (!r) return;
    js_promise_settle(vm, st_obj(vm, r, RR_CLOSED), 0, JV_UNDEF);
    rr_all(vm, r, 0, JV_UNDEF);
}
/* ReadableStreamError */
static void rs_error(js_vm *vm, uint32_t s, jv e) {
    st_put(vm, s, RS_STATE, SS_ERRORED);
    st_set(vm, s, RS_ERROR, e);
    uint32_t r = st_obj(vm, s, RS_READER);
    if (!r) return;
    uint32_t p = st_obj(vm, r, RR_CLOSED);
    st_quiet(vm, p);
    js_promise_settle(vm, p, 1, e);
    rr_all(vm, r, 1, e);
}

/* ReadableStreamDefaultControllerCanCloseOrEnqueue */
static int rc_open(js_vm *vm, uint32_t c) { return !st_num(vm, c, SC_ASKED) && st_num(vm, st_obj(vm, c, SC_STREAM), RS_STATE) == SS_OPEN; }
/* ReadableStreamDefaultControllerShouldCallPull */
static int rc_should_pull(js_vm *vm, uint32_t c) {
    if (!st_num(vm, c, SC_STARTED) || !rc_open(vm, c)) return 0;
    uint32_t r = st_obj(vm, st_obj(vm, c, SC_STREAM), RS_READER);
    return (r && st_count(vm, r, RR_LIST) > 0) || sc_room(vm, c) > 0;
}
static uint32_t te_pull(js_vm *vm, uint32_t t);
static uint32_t te_cancel(js_vm *vm, uint32_t t, uint32_t which, jv why);
static uint32_t ts_pull(js_vm *vm, uint32_t t);
static void ts_unblock(js_vm *vm, uint32_t t, jv e);
static void ts_error(js_vm *vm, uint32_t t, jv e);
static uint32_t ts_write(js_vm *vm, uint32_t t, jv chunk);
static uint32_t ts_close(js_vm *vm, uint32_t t);
/* its source asked for more */
static uint32_t rc_ask(js_vm *vm, uint32_t c) {
    uint32_t kind = st_num(vm, c, SC_KIND);
    jv src = st_get(vm, c, SC_SOURCE);
    if (kind == SA_SCRIPT) return st_ask(vm, st_get(vm, c, SC_PULL), src, jv_obj(c), JV_UNDEF, 1);
    if (kind == SA_TEE1 || kind == SA_TEE2) return te_pull(vm, jv_idx(src));
    return kind == SA_TRANSFORM ? ts_pull(vm, jv_idx(src)) : st_done(vm);
}
/* its source told that nobody reads on */
static uint32_t rc_leave(js_vm *vm, uint32_t c, jv why) {
    uint32_t kind = st_num(vm, c, SC_KIND);
    jv src = st_get(vm, c, SC_SOURCE);
    if (kind == SA_SCRIPT) return st_ask(vm, st_get(vm, c, SC_CANCEL), src, why, JV_UNDEF, 1);
    if (kind == SA_TEE1 || kind == SA_TEE2) return te_cancel(vm, jv_idx(src), kind - SA_TEE1, why);
    if (kind == SA_TRANSFORM) ts_unblock(vm, jv_idx(src), why);
    return st_done(vm);
}
/* ReadableStreamDefaultControllerCallPullIfNeeded */
static void rc_pull(js_vm *vm, uint32_t c) {
    if (!rc_should_pull(vm, c)) return;
    if (st_num(vm, c, SC_PULLING)) { st_put(vm, c, SC_AGAIN, 1); return; }
    st_put(vm, c, SC_PULLING, 1);
    uint32_t p = rc_ask(vm, c);
    if (!p) return;
    if (!st_obj(vm, c, SC_OK)) {
        st_set(vm, c, SC_OK, st_fn(vm, NATIVE_rc_pulled, c));
        st_set(vm, c, SC_ERR, st_fn(vm, NATIVE_rc_failed, c));
    }
    js_promise_react(vm, p, st_get(vm, c, SC_OK), st_get(vm, c, SC_ERR), JV_UNDEF, 0);
}
/* ReadableStreamDefaultControllerError */
static void rc_error(js_vm *vm, uint32_t c, jv e) {
    uint32_t s = st_obj(vm, c, SC_STREAM);
    if (st_num(vm, s, RS_STATE) != SS_OPEN) return;
    sc_empty(vm, c);
    sc_clear(vm, c);
    rs_error(vm, s, e);
}
/* ReadableStreamDefaultControllerClose */
static void rc_close(js_vm *vm, uint32_t c) {
    if (!rc_open(vm, c)) return;
    st_put(vm, c, SC_ASKED, 1);
    if (st_count(vm, c, SC_LIST)) return;
    sc_clear(vm, c);
    rs_close(vm, st_obj(vm, c, SC_STREAM));
}
/* ReadableStreamDefaultControllerEnqueue: 0 thrown, the stream failed with it */
static int rc_enqueue(js_vm *vm, uint32_t c, jv chunk) {
    if (!rc_open(vm, c)) return 1;
    uint32_t r = st_obj(vm, st_obj(vm, c, SC_STREAM), RS_READER);
    if (r && st_count(vm, r, RR_LIST)) {
        jv who, kind = st_front(vm, r, RR_LIST, &who);
        st_shift(vm, r, RR_LIST);
        sq_chunk(vm, (uint32_t)jv_dbl(kind), jv_idx(who), chunk);
    } else {
        jv size = JV_UNDEF;
        if (!sc_measure(vm, c, chunk, &size) || !sc_enqueue(vm, c, chunk, size)) {
            if (vm->throwing == 1) rc_error(vm, c, vm->exception);
            return 0;
        }
    }
    rc_pull(vm, c);
    return !vm->throwing;
}
/* a controller that takes no more, in Chromium's words (a close after a cancel() is "errored" there too) */
static jv rc_shut(js_vm *vm, uint32_t c, int closing) {
    int asked = (int)st_num(vm, c, SC_ASKED);
    if (closing) return idl_throw(vm, asked ? "Cannot close a readable stream that has already been requested to be closed" : "Cannot close an errored readable stream");
    if (asked) return idl_throw(vm, "Cannot enqueue a chunk into a readable stream that is closed or has been requested to be closed");
    return idl_throw(vm, st_num(vm, st_obj(vm, c, SC_STREAM), RS_STATE) == SS_ERRORED ? "Cannot enqueue a chunk into an errored readable stream" : "Cannot enqueue a chunk into a closed readable stream");
}
/* a start's promise awaited (SetUpReadableStreamDefaultController's end) */
static void rc_start(js_vm *vm, uint32_t c, uint32_t p) { st_then(vm, p, NATIVE_rc_started, NATIVE_rc_failed, c); }
/* a stream of the browser's own (CreateReadableStream), its start's promise given (0: over at once) */
static uint32_t rs_make(js_vm *vm, uint32_t kind, uint32_t source, double hwm, jv size, uint32_t start) {
    uint32_t s = st_new(vm, IDL_ReadableStream, RS_N), c = sc_new(vm, IDL_ReadableStreamDefaultController, s, kind, jv_obj(source), hwm, size);
    st_set(vm, s, RS_CTRL, jv_obj(c));
    rc_start(vm, c, start ? start : st_done(vm));
    return s;
}

/* ReadableStreamReaderGenericInitialize: r reads s */
static void rr_init(js_vm *vm, uint32_t r, uint32_t s) {
    uint32_t state = st_num(vm, s, RS_STATE), p = 0;
    st_set(vm, r, RR_STREAM, jv_obj(s));
    st_empty(vm, r, RR_LIST);
    st_set(vm, s, RS_READER, jv_obj(r));
    if (state == SS_OPEN) p = js_promise_new(vm);
    else if (state == SS_CLOSED) p = st_done(vm);
    else { p = st_refused(vm, st_get(vm, s, RS_ERROR)); st_quiet(vm, p); }
    st_set(vm, r, RR_CLOSED, jv_obj(p));
}
/* AcquireReadableStreamDefaultReader: 0 thrown */
static uint32_t rr_new(js_vm *vm, uint32_t s) {
    if (st_obj(vm, s, RS_READER)) { idl_throw(vm, ST_READER_LOCKED); return 0; }
    uint32_t r = st_new(vm, IDL_ReadableStreamDefaultReader, RR_N);
    rr_init(vm, r, s);
    return r;
}
/* ReadableStreamDefaultReaderRead */
static void rr_read(js_vm *vm, uint32_t r, uint32_t kind, uint32_t who) {
    uint32_t s = st_obj(vm, r, RR_STREAM), state = st_num(vm, s, RS_STATE), c = rs_ctrl(vm, s);
    st_put(vm, s, RS_DISTURBED, 1);
    if (state == SS_CLOSED) { sq_ended(vm, kind, who); return; }
    if (state == SS_ERRORED) { sq_failed(vm, kind, who, st_get(vm, s, RS_ERROR)); return; }
    if (!st_count(vm, c, SC_LIST)) {
        st_add(vm, r, RR_LIST, jv_num(kind), jv_obj(who));
        rc_pull(vm, c);
        return;
    }
    jv chunk = sc_dequeue(vm, c);
    if (st_num(vm, c, SC_ASKED) && !st_count(vm, c, SC_LIST)) {
        sc_clear(vm, c);
        rs_close(vm, s);
    } else rc_pull(vm, c);
    if (vm->throwing != 2) sq_chunk(vm, kind, who, chunk);
}
/* ReadableStreamDefaultReaderRelease */
static void rr_release(js_vm *vm, uint32_t r) {
    uint32_t s = st_obj(vm, r, RR_STREAM);
    if (!s) return;
    jv e = st_type_error(vm, "This readable stream reader has been released and cannot be used to monitor the stream's state");
    uint32_t p = st_obj(vm, r, RR_CLOSED);
    if (st_num(vm, s, RS_STATE) == SS_OPEN) { st_quiet(vm, p); js_promise_settle(vm, p, 1, e); }
    else {
        p = st_refused(vm, e);
        st_quiet(vm, p);
        st_set(vm, r, RR_CLOSED, jv_obj(p));
    }
    st_set(vm, s, RS_READER, JV_UNDEF);
    st_set(vm, r, RR_STREAM, JV_UNDEF);
    rr_all(vm, r, 1, st_type_error(vm, "Releasing Default reader"));
}
/* ReadableStreamCancel: its promise (0: the script's time is over) */
static uint32_t rs_cancel(js_vm *vm, uint32_t s, jv why) {
    uint32_t state = st_num(vm, s, RS_STATE), c = rs_ctrl(vm, s);
    st_put(vm, s, RS_DISTURBED, 1);
    if (state == SS_CLOSED) return st_done(vm);
    if (state == SS_ERRORED) return st_refused(vm, st_get(vm, s, RS_ERROR));
    rs_close(vm, s);
    sc_empty(vm, c);
    uint32_t p = rc_leave(vm, c, why);
    sc_clear(vm, c);
    return p ? st_next(vm, p, NATIVE_forget, 0, s) : 0;
}

/* ---- two streams of one (ReadableStreamDefaultTee) ---- */

static uint32_t te_pull(js_vm *vm, uint32_t t) {
    if (st_num(vm, t, TE_READING)) { st_put(vm, t, TE_AGAIN, 1); return st_done(vm); }
    st_put(vm, t, TE_READING, 1);
    rr_read(vm, st_obj(vm, t, TE_READER), SQ_TEE, t);
    return vm->throwing == 2 ? 0 : st_done(vm);
}
static uint32_t te_branch(js_vm *vm, uint32_t t, uint32_t which) { return st_num(vm, t, TE_OUT1 + which) ? 0 : rs_ctrl(vm, st_obj(vm, t, TE_B1 + which)); }
static void te_chunk(js_vm *vm, uint32_t t) {
    jv chunk = st_get(vm, t, TE_CHUNK);
    st_set(vm, t, TE_CHUNK, JV_UNDEF);
    st_put(vm, t, TE_AGAIN, 0);
    for (uint32_t i = 0; i < 2; i++) {
        uint32_t c = te_branch(vm, t, i);
        if (c) (void)rc_enqueue(vm, c, chunk);
    }
    st_put(vm, t, TE_READING, 0);
    if (st_num(vm, t, TE_AGAIN)) te_pull(vm, t);
}
static void te_over(js_vm *vm, uint32_t t) {
    if (!st_num(vm, t, TE_OUT1) || !st_num(vm, t, TE_OUT2)) js_promise_settle(vm, st_obj(vm, t, TE_PROMISE), 0, JV_UNDEF);
}
static void te_ended(js_vm *vm, uint32_t t) {
    st_put(vm, t, TE_READING, 0);
    for (uint32_t i = 0; i < 2; i++) {
        uint32_t c = te_branch(vm, t, i);
        if (c) rc_close(vm, c);
    }
    te_over(vm, t);
}
static void te_failed(js_vm *vm, uint32_t t, jv e) {
    for (uint32_t i = 0; i < 2; i++) rc_error(vm, rs_ctrl(vm, st_obj(vm, t, TE_B1 + i)), e);
    te_over(vm, t);
}
static uint32_t te_cancel(js_vm *vm, uint32_t t, uint32_t which, jv why) {
    uint32_t p = st_obj(vm, t, TE_PROMISE);
    st_put(vm, t, TE_OUT1 + which, 1);
    st_set(vm, t, TE_WHY1 + which, why);
    if (!st_num(vm, t, TE_OUT1 + (1 - which))) return p;
    uint32_t both = js_array_new(vm, 0);
    js_array_push(vm, both, st_get(vm, t, TE_WHY1));
    js_array_push(vm, both, st_get(vm, t, TE_WHY2));
    uint32_t q = rs_cancel(vm, st_obj(vm, t, TE_STREAM), jv_obj(both));
    if (q) js_promise_resolve_with(vm, p, jv_obj(q));
    return q ? p : 0;
}
static jv te_new(js_vm *vm, uint32_t s) {
    uint32_t r = rr_new(vm, s);
    if (!r) return JV_HOLE;
    uint32_t t = st_record(vm, TE_N), out = js_array_new(vm, 0);
    st_set(vm, t, TE_STREAM, jv_obj(s));
    st_set(vm, t, TE_READER, jv_obj(r));
    st_set(vm, t, TE_PROMISE, jv_obj(js_promise_new(vm)));
    st_set(vm, t, TE_CHUNK, JV_UNDEF);
    for (uint32_t i = 0; i < 2; i++) {
        uint32_t b = rs_make(vm, SA_TEE1 + i, t, 1, JV_UNDEF, 0);
        st_set(vm, t, TE_WHY1 + i, JV_UNDEF);
        st_set(vm, t, TE_B1 + i, jv_obj(b));
        js_array_push(vm, out, jv_obj(b));
    }
    st_then(vm, st_obj(vm, r, RR_CLOSED), 0, NATIVE_te_failed, t);
    return jv_obj(out);
}

/* ---- writable streams ---- */

static uint32_t ws_ctrl(js_vm *vm, uint32_t s) { return st_obj(vm, s, WS_CTRL); }
static uint32_t ws_state(js_vm *vm, uint32_t s) { return st_num(vm, s, WS_STATE); }
/* WritableStreamCloseQueuedOrInFlight */
static int ws_closing(js_vm *vm, uint32_t s) { return st_obj(vm, s, WS_CLOSE) || st_obj(vm, s, WS_CLOSING); }
/* the promise at the place i refused with e (Ensure...PromiseRejected): the one there while it is pending, else another */
static void ww_refuse(js_vm *vm, uint32_t w, uint32_t i, jv e) {
    uint32_t p = st_obj(vm, w, i);
    if (!st_pending(vm, p)) { p = js_promise_new(vm); st_set(vm, w, i, jv_obj(p)); }
    st_quiet(vm, p);
    js_promise_settle(vm, p, 1, e);
}
/* WritableStreamRejectCloseAndClosedPromiseIfNeeded */
static void ws_refuse_close(js_vm *vm, uint32_t s) {
    jv e = st_get(vm, s, WS_ERROR);
    uint32_t p = st_obj(vm, s, WS_CLOSE), w = st_obj(vm, s, WS_WRITER);
    if (p) {
        st_set(vm, s, WS_CLOSE, JV_UNDEF);
        js_promise_settle(vm, p, 1, e);
    }
    if (!w) return;
    uint32_t q = st_obj(vm, w, WW_CLOSED);
    st_quiet(vm, q);
    js_promise_settle(vm, q, 1, e);
}
/* WritableStreamFinishErroring */
static void ws_finish(js_vm *vm, uint32_t s) {
    uint32_t c = ws_ctrl(vm, s), l = st_obj(vm, s, WS_LIST), h = st_num(vm, s, WS_HEAD), n = vm->objs[l].b;
    jv e = st_get(vm, s, WS_ERROR);
    st_put(vm, s, WS_STATE, SS_ERRORED);
    sc_empty(vm, c);
    st_empty(vm, s, WS_LIST);
    for (; h < n; h += 2) js_promise_settle(vm, jv_idx(js_array_get(vm, l, h)), 1, e);
    uint32_t p = st_obj(vm, s, WS_ABORT);
    if (!p) { ws_refuse_close(vm, s); return; }
    if (st_num(vm, s, WS_WAS)) {
        st_set(vm, s, WS_ABORT, JV_UNDEF);
        js_promise_settle(vm, p, 1, e);
        ws_refuse_close(vm, s);
        return;
    }
    /* the sink's abort; its answer ends what abort() promised (NATIVE_ws_aborted) */
    jv why = st_get(vm, s, WS_WHY);
    uint32_t kind = st_num(vm, c, SC_KIND), q = 0;
    st_set(vm, s, WS_ABORT, JV_UNDEF);
    st_set(vm, s, WS_WHY, jv_obj(p));
    if (kind == SA_SCRIPT) q = st_ask(vm, st_get(vm, c, SC_ABORT), st_get(vm, c, SC_SOURCE), why, JV_UNDEF, 1);
    else {
        if (kind == SA_TRANSFORM) ts_error(vm, st_obj(vm, c, SC_SOURCE), why);
        q = st_done(vm);
    }
    sc_clear(vm, c);
    if (q) st_then(vm, q, NATIVE_ws_aborted, NATIVE_ws_abort_failed, s);
}
/* WritableStreamStartErroring */
static void ws_fail(js_vm *vm, uint32_t s, jv e) {
    uint32_t w = st_obj(vm, s, WS_WRITER), c = ws_ctrl(vm, s);
    st_put(vm, s, WS_STATE, SS_ERRORING);
    st_set(vm, s, WS_ERROR, e);
    if (w) ww_refuse(vm, w, WW_READY, e);
    if (!st_obj(vm, s, WS_WRITING) && !st_obj(vm, s, WS_CLOSING) && st_num(vm, c, SC_STARTED)) ws_finish(vm, s);
}
/* WritableStreamDealWithRejection */
static void ws_rejected(js_vm *vm, uint32_t s, jv e) {
    if (ws_state(vm, s) == SS_OPEN) ws_fail(vm, s, e);
    else if (ws_state(vm, s) == SS_ERRORING) ws_finish(vm, s);
}
/* WritableStreamDefaultControllerErrorIfNeeded */
static void wc_error(js_vm *vm, uint32_t c, jv e) {
    uint32_t s = st_obj(vm, c, SC_STREAM);
    if (ws_state(vm, s) != SS_OPEN) return;
    sc_clear(vm, c);
    ws_fail(vm, s, e);
}
/* WritableStreamUpdateBackpressure */
static void ws_full(js_vm *vm, uint32_t s) {
    uint32_t full = sc_room(vm, ws_ctrl(vm, s)) <= 0, w = st_obj(vm, s, WS_WRITER);
    if (w && full != st_num(vm, s, WS_FULL)) {
        if (full) st_set(vm, w, WW_READY, jv_obj(js_promise_new(vm)));
        else js_promise_settle(vm, st_obj(vm, w, WW_READY), 0, JV_UNDEF);
    }
    st_put(vm, s, WS_FULL, full);
}
/* WritableStreamDefaultControllerAdvanceQueueIfNeeded: the next chunk (or the close, a hole) given to the sink */
static void wc_advance(js_vm *vm, uint32_t c) {
    uint32_t s = st_obj(vm, c, SC_STREAM), state = ws_state(vm, s), kind = st_num(vm, c, SC_KIND), p = 0;
    if (!st_num(vm, c, SC_STARTED) || st_obj(vm, s, WS_WRITING)) return;
    if (state == SS_ERRORING) { ws_finish(vm, s); return; }
    if (state != SS_OPEN || !st_count(vm, c, SC_LIST)) return;
    jv size, chunk = st_front(vm, c, SC_LIST, &size), src = st_get(vm, c, SC_SOURCE);
    if (chunk == JV_HOLE) {
        st_set(vm, s, WS_CLOSING, st_get(vm, s, WS_CLOSE));
        st_set(vm, s, WS_CLOSE, JV_UNDEF);
        (void)sc_dequeue(vm, c);
        p = kind == SA_SCRIPT ? st_ask(vm, st_get(vm, c, SC_CLOSE), src, JV_UNDEF, JV_UNDEF, 0) : kind == SA_TRANSFORM ? ts_close(vm, jv_idx(src)) : st_done(vm);
        sc_clear(vm, c);
        if (p) st_then(vm, p, NATIVE_wc_closed, NATIVE_wc_close_failed, c);
        return;
    }
    jv none, q = st_front(vm, s, WS_LIST, &none);
    st_shift(vm, s, WS_LIST);
    st_set(vm, s, WS_WRITING, q);
    p = kind == SA_SCRIPT ? st_ask(vm, st_get(vm, c, SC_WRITE), src, chunk, jv_obj(c), 2) : kind == SA_TRANSFORM ? ts_write(vm, jv_idx(src), chunk) : st_done(vm);
    if (!p) return;
    if (!st_obj(vm, c, SC_OK)) {
        st_set(vm, c, SC_OK, st_fn(vm, NATIVE_wc_written, c));
        st_set(vm, c, SC_ERR, st_fn(vm, NATIVE_wc_write_failed, c));
    }
    js_promise_react(vm, p, st_get(vm, c, SC_OK), st_get(vm, c, SC_ERR), JV_UNDEF, 0);
}
/* the sink has taken a chunk */
static void wc_written(js_vm *vm, uint32_t c) {
    uint32_t s = st_obj(vm, c, SC_STREAM), p = st_obj(vm, s, WS_WRITING);
    st_set(vm, s, WS_WRITING, JV_UNDEF);
    js_promise_settle(vm, p, 0, JV_UNDEF);
    if (st_count(vm, c, SC_LIST)) (void)sc_dequeue(vm, c);
    if (ws_state(vm, s) == SS_OPEN && !ws_closing(vm, s)) ws_full(vm, s);
    wc_advance(vm, c);
}
static void wc_write_failed(js_vm *vm, uint32_t c, jv e) {
    uint32_t s = st_obj(vm, c, SC_STREAM), p = st_obj(vm, s, WS_WRITING);
    if (ws_state(vm, s) == SS_OPEN) sc_clear(vm, c);
    st_set(vm, s, WS_WRITING, JV_UNDEF);
    js_promise_settle(vm, p, 1, e);
    ws_rejected(vm, s, e);
}
/* WritableStreamFinishInFlightClose, and with an error */
static void wc_closed(js_vm *vm, uint32_t c) {
    uint32_t s = st_obj(vm, c, SC_STREAM), p = st_obj(vm, s, WS_CLOSING), a = st_obj(vm, s, WS_ABORT), w = st_obj(vm, s, WS_WRITER);
    st_set(vm, s, WS_CLOSING, JV_UNDEF);
    js_promise_settle(vm, p, 0, JV_UNDEF);
    if (ws_state(vm, s) == SS_ERRORING) {
        st_set(vm, s, WS_ERROR, JV_UNDEF);
        if (a) { st_set(vm, s, WS_ABORT, JV_UNDEF); js_promise_settle(vm, a, 0, JV_UNDEF); }
    }
    st_put(vm, s, WS_STATE, SS_CLOSED);
    if (w) js_promise_settle(vm, st_obj(vm, w, WW_CLOSED), 0, JV_UNDEF);
}
static void wc_close_failed(js_vm *vm, uint32_t c, jv e) {
    uint32_t s = st_obj(vm, c, SC_STREAM), p = st_obj(vm, s, WS_CLOSING), a = st_obj(vm, s, WS_ABORT);
    st_set(vm, s, WS_CLOSING, JV_UNDEF);
    js_promise_settle(vm, p, 1, e);
    if (a) { st_set(vm, s, WS_ABORT, JV_UNDEF); js_promise_settle(vm, a, 1, e); }
    ws_rejected(vm, s, e);
}
/* what an abort's answer ends */
static void ws_aborted(js_vm *vm, uint32_t s, int failed, jv e) {
    uint32_t p = st_obj(vm, s, WS_WHY);
    st_set(vm, s, WS_WHY, JV_UNDEF);
    js_promise_settle(vm, p, failed, failed ? e : JV_UNDEF);
    ws_refuse_close(vm, s);
}
static uint32_t wc_signal(js_vm *vm, uint32_t c) {
    uint32_t g = st_obj(vm, c, SC_SIGNAL);
    if (!g) { g = script_signal_new(vm); st_set(vm, c, SC_SIGNAL, jv_obj(g)); }
    return g;
}
/* WritableStreamAbort: its promise (0: the script's time is over) */
static uint32_t ws_abort(js_vm *vm, uint32_t s, jv why) {
    uint32_t state = ws_state(vm, s);
    if (state == SS_CLOSED || state == SS_ERRORED) return st_done(vm);
    script_signal_abort(vm, wc_signal(vm, ws_ctrl(vm, s)), why);
    if (vm->throwing) return 0;
    state = ws_state(vm, s);
    if (state == SS_CLOSED || state == SS_ERRORED) return st_done(vm);
    uint32_t p = st_obj(vm, s, WS_ABORT);
    if (p) return p;
    p = js_promise_new(vm);
    st_set(vm, s, WS_ABORT, jv_obj(p));
    st_put(vm, s, WS_WAS, state == SS_ERRORING);
    st_set(vm, s, WS_WHY, state == SS_ERRORING ? JV_UNDEF : why);
    if (state != SS_ERRORING) ws_fail(vm, s, why);
    return vm->throwing == 2 ? 0 : p;
}
static uint32_t ws_not_open(js_vm *vm, uint32_t s, const char *what) {
    char m[80];
    snprintf(m, sizeof m, "Cannot %s a %s writable stream", what, ws_state(vm, s) == SS_CLOSED ? "CLOSED" : "ERRORED");
    return st_refused(vm, st_type_error(vm, m));
}
/* WritableStreamClose */
static uint32_t ws_close(js_vm *vm, uint32_t s) {
    uint32_t state = ws_state(vm, s), w = st_obj(vm, s, WS_WRITER), c = ws_ctrl(vm, s);
    if (state == SS_CLOSED || state == SS_ERRORED) return ws_not_open(vm, s, "close");
    uint32_t p = js_promise_new(vm);
    st_set(vm, s, WS_CLOSE, jv_obj(p));
    if (w && st_num(vm, s, WS_FULL) && state == SS_OPEN) js_promise_settle(vm, st_obj(vm, w, WW_READY), 0, JV_UNDEF);
    st_add(vm, c, SC_LIST, JV_HOLE, jv_num(0));
    wc_advance(vm, c);
    return vm->throwing == 2 ? 0 : p;
}
/* WritableStreamDefaultWriterWrite: its promise (0: the script's time is over) */
static uint32_t ww_write(js_vm *vm, uint32_t w, jv chunk) {
    uint32_t s = st_obj(vm, w, WW_STREAM), c = ws_ctrl(vm, s);
    jv size = jv_num(1);
    if (!sc_measure(vm, c, chunk, &size)) {
        if (vm->throwing != 1) return 0;
        wc_error(vm, c, st_caught(vm));
        size = jv_num(1);
    }
    if (st_obj(vm, w, WW_STREAM) != s) return st_refused(vm, st_type_error(vm, "Writer's stream unexpectedly changed"));
    uint32_t state = ws_state(vm, s);
    if (state == SS_ERRORED) return st_refused(vm, st_get(vm, s, WS_ERROR));
    if (ws_closing(vm, s)) return st_refused(vm, st_type_error(vm, "Cannot write to a closing writable stream"));
    if (state == SS_CLOSED) return ws_not_open(vm, s, "write to");
    if (state == SS_ERRORING) return st_refused(vm, st_get(vm, s, WS_ERROR));
    uint32_t p = js_promise_new(vm);
    st_add(vm, s, WS_LIST, jv_obj(p), JV_UNDEF);
    if (!sc_enqueue(vm, c, chunk, size)) {
        if (vm->throwing != 1) return 0;
        wc_error(vm, c, st_caught(vm));
        return p;
    }
    if (!ws_closing(vm, s) && ws_state(vm, s) == SS_OPEN) ws_full(vm, s);
    wc_advance(vm, c);
    return vm->throwing == 2 ? 0 : p;
}
/* SetUpWritableStreamDefaultWriter */
static void ww_init(js_vm *vm, uint32_t w, uint32_t s) {
    uint32_t state = ws_state(vm, s), ready = 0, closed = 0;
    jv e = st_get(vm, s, WS_ERROR);
    st_set(vm, w, WW_STREAM, jv_obj(s));
    st_set(vm, s, WS_WRITER, jv_obj(w));
    if (state == SS_OPEN) ready = !ws_closing(vm, s) && st_num(vm, s, WS_FULL) ? js_promise_new(vm) : st_done(vm);
    else if (state == SS_CLOSED) ready = st_done(vm);
    else { ready = st_refused(vm, e); st_quiet(vm, ready); }
    if (state == SS_OPEN || state == SS_ERRORING) closed = js_promise_new(vm);
    else if (state == SS_CLOSED) closed = st_done(vm);
    else { closed = st_refused(vm, e); st_quiet(vm, closed); }
    st_set(vm, w, WW_READY, jv_obj(ready));
    st_set(vm, w, WW_CLOSED, jv_obj(closed));
}
static uint32_t ww_new(js_vm *vm, uint32_t s) {
    if (st_obj(vm, s, WS_WRITER)) { idl_throw(vm, "Cannot create writer when WritableStream is locked"); return 0; }
    uint32_t w = st_new(vm, IDL_WritableStreamDefaultWriter, WW_N);
    ww_init(vm, w, s);
    return w;
}
/* WritableStreamDefaultWriterRelease */
static void ww_release(js_vm *vm, uint32_t w) {
    uint32_t s = st_obj(vm, w, WW_STREAM);
    if (!s) return;
    jv e = st_type_error(vm, "This writable stream writer has been released and cannot be used to monitor the stream's state");
    ww_refuse(vm, w, WW_READY, e);
    ww_refuse(vm, w, WW_CLOSED, e);
    st_set(vm, s, WS_WRITER, JV_UNDEF);
    st_set(vm, w, WW_STREAM, JV_UNDEF);
}
static uint32_t ws_new(js_vm *vm) {
    uint32_t s = st_new(vm, IDL_WritableStream, WS_N);
    st_empty(vm, s, WS_LIST);
    return s;
}
/* its controller made and its start's promise awaited (SetUpWritableStreamDefaultController) */
static uint32_t wc_new(js_vm *vm, uint32_t s, uint32_t kind, jv source, double hwm, jv size) {
    uint32_t c = sc_new(vm, IDL_WritableStreamDefaultController, s, kind, source, hwm, size);
    st_set(vm, s, WS_CTRL, jv_obj(c));
    ws_full(vm, s);
    return c;
}
static void wc_start(js_vm *vm, uint32_t c, uint32_t p) { st_then(vm, p, NATIVE_wc_started, NATIVE_wc_not_started, c); }

/* ---- transforms ---- */

static uint32_t ts_rc(js_vm *vm, uint32_t t) { return rs_ctrl(vm, st_obj(vm, t, TS_READABLE)); }
static uint32_t ts_wc(js_vm *vm, uint32_t t) { return ws_ctrl(vm, st_obj(vm, t, TS_WRITABLE)); }
/* TransformStreamSetBackpressure */
static void ts_full(js_vm *vm, uint32_t t, uint32_t full) {
    uint32_t p = st_obj(vm, t, TS_CHANGE);
    if (p) js_promise_settle(vm, p, 0, JV_UNDEF);
    st_set(vm, t, TS_CHANGE, jv_obj(js_promise_new(vm)));
    st_put(vm, t, TS_FULL, full);
}
static void tc_clear(js_vm *vm, uint32_t c) {
    st_put(vm, c, TC_KIND, SX_NONE);
    for (uint32_t i = TC_SOURCE; i <= TC_FLUSH; i++) st_set(vm, c, i, JV_UNDEF);
}
/* TransformStreamErrorWritableAndUnblockWrite */
static void ts_unblock(js_vm *vm, uint32_t t, jv e) {
    tc_clear(vm, st_obj(vm, t, TS_CTRL));
    wc_error(vm, ts_wc(vm, t), e);
    if (st_num(vm, t, TS_FULL)) ts_full(vm, t, 0);
}
/* TransformStreamError */
static void ts_error(js_vm *vm, uint32_t t, jv e) {
    rc_error(vm, ts_rc(vm, t), e);
    ts_unblock(vm, t, e);
}
/* TransformStreamDefaultSourcePullAlgorithm */
static uint32_t ts_pull(js_vm *vm, uint32_t t) {
    ts_full(vm, t, 0);
    return st_obj(vm, t, TS_CHANGE);
}
/* TransformStreamDefaultControllerEnqueue: 0 thrown */
static int tc_enqueue(js_vm *vm, uint32_t c, jv chunk) {
    uint32_t t = st_obj(vm, c, TC_STREAM), rc = ts_rc(vm, t);
    if (!rc_open(vm, rc)) { rc_shut(vm, rc, 0); return 0; }
    if (!rc_enqueue(vm, rc, chunk)) {
        if (vm->throwing != 1) return 0;
        ts_unblock(vm, t, st_caught(vm));
        js_throw(vm, st_get(vm, st_obj(vm, t, TS_READABLE), RS_ERROR));
        return 0;
    }
    if (!rc_should_pull(vm, rc) && !st_num(vm, t, TS_FULL)) ts_full(vm, t, 1);
    return 1;
}
/* ... its answer a promise */
static uint32_t tc_give(js_vm *vm, uint32_t c, jv chunk) {
    if (tc_enqueue(vm, c, chunk)) return st_done(vm);
    return vm->throwing == 1 ? st_refused(vm, st_caught(vm)) : 0;
}

/* a text's chunk decoded by the engine's decoder (none: the last of it, chunk undefined), and given on unless it is empty */
static uint32_t tx_decode(js_vm *vm, uint32_t c, jv chunk, int more) {
    jv s = js_decoder_text(vm, st_obj(vm, c, TC_SOURCE), chunk, more);
    if (vm->throwing == 1) { (void)st_caught(vm); return st_refused(vm, st_type_error(vm, "The encoded data is not valid.")); }
    if (vm->throwing) return 0;
    if (s == JV_UNDEF) return st_refused(vm, st_type_error(vm, "The provided value is not of type '(ArrayBuffer or ArrayBufferView)'."));
    return !vm->strs[jv_idx(s)].len ? st_done(vm) : tc_give(vm, c, s);
}
static void tx_utf8(vector<uint8_t> *b, uint32_t u) {
    if (u < 0x80) push(*b, (uint8_t)u);
    else {
        if (u < 0x800) push(*b, (uint8_t)(0xC0 | u >> 6));
        else {
            if (u < 0x10000) push(*b, (uint8_t)(0xE0 | u >> 12));
            else { push(*b, (uint8_t)(0xF0 | u >> 18)); push(*b, (uint8_t)(0x80 | (u >> 12 & 63))); }
            push(*b, (uint8_t)(0x80 | (u >> 6 & 63)));
        }
        push(*b, (uint8_t)(0x80 | (u & 63)));
    }
}
/* a chunk as UTF-8 (Encoding 7.3.2, "encode and enqueue a chunk"): a high surrogate at its end waits for the next one */
static uint32_t tx_encode(js_vm *vm, uint32_t c, jv chunk, int more) {
    uint32_t s = 0, high = st_num(vm, c, TC_HIGH), n = 0;
    vector<uint8_t> b;
    if (more) {
        if (jv_is_sym(chunk)) return st_refused(vm, st_type_error(vm, "Cannot convert a Symbol value to a string"));
        s = js_to_string(vm, chunk);
        if (!s) return vm->throwing == 1 ? st_refused(vm, st_caught(vm)) : 0;
        n = vm->strs[s].len;
    }
    for (uint32_t i = 0; i < n; i++) {
        uint32_t u = js_str_at(vm, s, i);
        if (high) {
            uint32_t h = high;
            high = 0;
            if (u >= 0xDC00 && u <= 0xDFFF) { tx_utf8(&b, 0x10000 + ((h - 0xD800) << 10) + (u - 0xDC00)); continue; }
            tx_utf8(&b, 0xFFFD);
        }
        if (u >= 0xD800 && u <= 0xDBFF) high = u;
        else tx_utf8(&b, u >= 0xDC00 && u <= 0xDFFF ? 0xFFFD : u);
    }
    if (!more && high) tx_utf8(&b, 0xFFFD);
    st_put(vm, c, TC_HIGH, high);
    return len(b) ? tc_give(vm, c, jv_obj(js_bytes_new(vm, data(b), len(b)))) : st_done(vm);
}

/* TransformStreamDefaultControllerPerformTransform */
static uint32_t ts_transform(js_vm *vm, uint32_t t, jv chunk) {
    uint32_t c = st_obj(vm, t, TS_CTRL), kind = st_num(vm, c, TC_KIND), p = 0;
    jv fn = st_get(vm, c, TC_TRANSFORM);
    if (kind == SX_SCRIPT && fn != JV_UNDEF) p = st_ask(vm, fn, st_get(vm, c, TC_SOURCE), chunk, jv_obj(c), 2);
    else if (kind == SX_SCRIPT) p = tc_give(vm, c, chunk);
    else p = kind == SX_DECODE ? tx_decode(vm, c, chunk, 1) : kind == SX_ENCODE ? tx_encode(vm, c, chunk, 1) : st_done(vm);
    return p ? st_next(vm, p, 0, NATIVE_ts_failed, t) : 0;
}
/* TransformStreamDefaultSinkWriteAlgorithm */
static uint32_t ts_write(js_vm *vm, uint32_t t, jv chunk) {
    if (!st_num(vm, t, TS_FULL)) return ts_transform(vm, t, chunk);
    /* once its reader is ready for more; the chunk waits at the front of the writable side's queue */
    return st_next(vm, st_obj(vm, t, TS_CHANGE), NATIVE_ts_ready, 0, t);
}
static jv ts_ready(js_vm *vm, uint32_t t) {
    uint32_t w = st_obj(vm, t, TS_WRITABLE);
    if (ws_state(vm, w) == SS_ERRORING) return js_throw(vm, st_get(vm, w, WS_ERROR));
    jv size, chunk = st_front(vm, ts_wc(vm, t), SC_LIST, &size);
    uint32_t p = ts_transform(vm, t, chunk);
    return p ? jv_obj(p) : JV_HOLE;
}
/* TransformStreamDefaultSinkCloseAlgorithm */
static uint32_t ts_close(js_vm *vm, uint32_t t) {
    uint32_t c = st_obj(vm, t, TS_CTRL), kind = st_num(vm, c, TC_KIND);
    uint32_t p = kind == SX_DECODE ? tx_decode(vm, c, JV_UNDEF, 0) : kind == SX_ENCODE ? tx_encode(vm, c, JV_UNDEF, 0) : st_ask(vm, st_get(vm, c, TC_FLUSH), st_get(vm, c, TC_SOURCE), jv_obj(c), JV_UNDEF, 1);
    tc_clear(vm, c);
    return p ? st_next(vm, p, NATIVE_ts_flushed, NATIVE_ts_flush_failed, t) : 0;
}
static jv ts_flushed(js_vm *vm, uint32_t t, int failed, jv e) {
    uint32_t r = st_obj(vm, t, TS_READABLE);
    if (failed) ts_error(vm, t, e);
    if (failed || st_num(vm, r, RS_STATE) == SS_ERRORED) return js_throw(vm, st_get(vm, r, RS_ERROR));
    rc_close(vm, rs_ctrl(vm, r));
    return JV_UNDEF;
}
/* InitializeTransformStream over t, and its controller: start is the promise both sides begin after */
static uint32_t ts_init(js_vm *vm, uint32_t t, uint32_t kind, uint32_t start, double whwm, jv wsize, double rhwm, jv rsize) {
    uint32_t w = ws_new(vm), wc = wc_new(vm, w, SA_TRANSFORM, jv_obj(t), whwm, wsize), c = st_new(vm, IDL_TransformStreamDefaultController, TC_N);
    wc_start(vm, wc, start);
    st_set(vm, t, TS_WRITABLE, jv_obj(w));
    st_set(vm, t, TS_READABLE, jv_obj(rs_make(vm, SA_TRANSFORM, t, rhwm, rsize, start)));
    ts_full(vm, t, 1);
    st_set(vm, t, TS_CTRL, jv_obj(c));
    tc_clear(vm, c);
    st_put(vm, c, TC_KIND, kind);
    st_set(vm, c, TC_STREAM, jv_obj(t));
    return c;
}

/* ---- pipes (ReadableStreamPipeTo) ---- */

static void pi_end(js_vm *vm, uint32_t p, int failed, jv e) {
    uint32_t g = st_obj(vm, p, PI_SIGNAL);
    ww_release(vm, st_obj(vm, p, PI_WRITER));
    rr_release(vm, st_obj(vm, p, PI_READER));
    if (g) script_signal_unpipe(vm, g, p);
    js_promise_settle(vm, st_obj(vm, p, PI_PROMISE), failed, failed ? e : JV_UNDEF);
}
/* a promise fulfilled once two are, refused as soon as one is (Promise.all): either may be 0, none */
static uint32_t pi_both(js_vm *vm, uint32_t a, uint32_t b) {
    uint32_t r = st_record(vm, 2), p = js_promise_new(vm), n = (a != 0) + (b != 0);
    st_put(vm, r, 0, n);
    st_set(vm, r, 1, jv_obj(p));
    if (a) st_then(vm, a, NATIVE_both_one, NATIVE_both_failed, r);
    if (b) st_then(vm, b, NATIVE_both_one, NATIVE_both_failed, r);
    if (!n) js_promise_settle(vm, p, 0, JV_UNDEF);
    return p;
}
/* what the pipe shuts down with, done */
static void pi_act(js_vm *vm, uint32_t p) {
    uint32_t how = st_num(vm, p, PI_HOW), keep = st_num(vm, p, PI_KEEP), src = st_obj(vm, p, PI_SOURCE), dst = st_obj(vm, p, PI_DEST), q = 0;
    jv e = st_get(vm, p, PI_ERROR);
    if (how == SD_NOTHING) { pi_end(vm, p, (int)st_num(vm, p, PI_FAILED), e); return; }
    if (how == SD_CLOSE) {
        /* WritableStreamDefaultWriterCloseWithErrorPropagation */
        uint32_t state = ws_state(vm, dst);
        q = ws_closing(vm, dst) || state == SS_CLOSED ? st_done(vm) : state == SS_ERRORED ? st_refused(vm, st_get(vm, dst, WS_ERROR)) : ws_close(vm, dst);
    } else if (how == SD_ABORT) q = ws_abort(vm, dst, e);
    else if (how == SD_CANCEL) q = rs_cancel(vm, src, e);
    else {
        uint32_t a = !(keep & SK_ABORT) && ws_state(vm, dst) == SS_OPEN ? ws_abort(vm, dst, e) : 0;
        if (vm->throwing) return;
        uint32_t b = !(keep & SK_CANCEL) && st_num(vm, src, RS_STATE) == SS_OPEN ? rs_cancel(vm, src, e) : 0;
        if (vm->throwing) return;
        q = pi_both(vm, a, b);
    }
    if (q) st_then(vm, q, NATIVE_pi_done, NATIVE_pi_undone, p);
}
/* "shutdown with an action": once every chunk read is written */
static void pi_down(js_vm *vm, uint32_t p, uint32_t how, int failed, jv e) {
    uint32_t dst = st_obj(vm, p, PI_DEST), last = st_obj(vm, p, PI_LAST);
    if (st_num(vm, p, PI_DOWN)) return;
    st_put(vm, p, PI_DOWN, 1);
    st_put(vm, p, PI_HOW, how);
    st_put(vm, p, PI_FAILED, (uint32_t)failed);
    st_set(vm, p, PI_ERROR, e);
    if (ws_state(vm, dst) != SS_OPEN || ws_closing(vm, dst)) { pi_act(vm, p); return; }
    st_then(vm, last ? st_next(vm, last, 0, NATIVE_forget, p) : st_done(vm), NATIVE_pi_act, 0, p);
}
static void pi_failed(js_vm *vm, uint32_t p, jv e) { pi_down(vm, p, st_num(vm, p, PI_KEEP) & SK_ABORT ? SD_NOTHING : SD_ABORT, 1, e); }
static void pi_ended(js_vm *vm, uint32_t p) { pi_down(vm, p, st_num(vm, p, PI_KEEP) & SK_CLOSE ? SD_NOTHING : SD_CLOSE, 0, JV_UNDEF); }
static void pi_sink_failed(js_vm *vm, uint32_t p, jv e) { pi_down(vm, p, st_num(vm, p, PI_KEEP) & SK_CANCEL ? SD_NOTHING : SD_CANCEL, 1, e); }
/* the next chunk asked for, when the sink has room */
static void pi_next(js_vm *vm, uint32_t p) {
    uint32_t dst = st_obj(vm, p, PI_DEST), state = ws_state(vm, dst), w = st_obj(vm, p, PI_WRITER);
    if (st_num(vm, p, PI_DOWN) || state == SS_ERRORING || state == SS_ERRORED) return;
    if (state == SS_CLOSED || sc_room(vm, ws_ctrl(vm, dst)) <= 0) { st_then(vm, st_obj(vm, w, WW_READY), NATIVE_pi_next, NATIVE_pi_sink_failed, p); return; }
    st_put(vm, p, PI_READING, 1);
    rr_read(vm, st_obj(vm, p, PI_READER), SQ_PIPE, p);
}
static void pi_chunk(js_vm *vm, uint32_t p) {
    jv chunk = st_get(vm, p, PI_CHUNK);
    st_put(vm, p, PI_READING, 0);
    st_set(vm, p, PI_CHUNK, JV_UNDEF);
    uint32_t w = st_obj(vm, p, PI_WRITER);
    if (!st_obj(vm, w, WW_STREAM)) return;
    uint32_t q = ww_write(vm, w, chunk);
    if (!q) return;
    st_quiet(vm, q);
    st_set(vm, p, PI_LAST, jv_obj(q));
    pi_next(vm, p);
}
/* the pipe's signal is aborted (src/script/abort.c) */
void script_pipe_abort(js_vm *vm, uint32_t p, jv why) { pi_down(vm, p, SD_SIGNAL, 1, why); }
/* its promise (0: the script's time is over) */
static uint32_t pi_new(js_vm *vm, uint32_t src, uint32_t dst, uint32_t keep, uint32_t sig) {
    uint32_t p = st_record(vm, PI_N), done = js_promise_new(vm), r = rr_new(vm, src), w = ww_new(vm, dst);
    st_set(vm, p, PI_SOURCE, jv_obj(src));
    st_set(vm, p, PI_DEST, jv_obj(dst));
    st_set(vm, p, PI_READER, jv_obj(r));
    st_set(vm, p, PI_WRITER, jv_obj(w));
    st_set(vm, p, PI_PROMISE, jv_obj(done));
    st_put(vm, p, PI_KEEP, keep);
    st_set(vm, p, PI_CHUNK, JV_UNDEF);
    st_put(vm, src, RS_DISTURBED, 1);
    if (sig) {
        st_set(vm, p, PI_SIGNAL, jv_obj(sig));
        if (script_signal_reason(vm, sig) != JV_UNDEF) { pi_down(vm, p, SD_SIGNAL, 1, script_signal_reason(vm, sig)); return done; }
        script_signal_pipe(vm, sig, p);
    }
    uint32_t from = st_num(vm, src, RS_STATE), to = ws_state(vm, dst);
    if (from == SS_ERRORED) pi_failed(vm, p, st_get(vm, src, RS_ERROR));
    else if (to == SS_ERRORED) pi_sink_failed(vm, p, st_get(vm, dst, WS_ERROR));
    else if (from == SS_CLOSED) pi_ended(vm, p);
    else if (to == SS_CLOSED || ws_closing(vm, dst)) pi_sink_failed(vm, p, st_type_error(vm, "Destination stream closed"));
    else {
        st_then(vm, st_obj(vm, r, RR_CLOSED), NATIVE_pi_ended, NATIVE_pi_failed, p);
        st_then(vm, st_obj(vm, w, WW_CLOSED), 0, NATIVE_pi_sink_failed, p);
        pi_next(vm, p);
    }
    return done;
}

/* ---- for await (Web IDL 3.7.10.2) ---- */

/* the next step of an iterator begun: the promise of its result */
static uint32_t it_step(js_vm *vm, uint32_t it) {
    if (st_num(vm, it, IT_OVER)) {
        uint32_t p = js_promise_new(vm);
        js_promise_settle(vm, p, 0, sq_result(vm, JV_UNDEF, 1));
        return p;
    }
    uint32_t step = js_promise_new(vm), r = st_obj(vm, it, IT_READER);
    st_set(vm, it, IT_STEP, jv_obj(step));
    uint32_t p = st_next(vm, step, NATIVE_it_got, NATIVE_it_failed, it);
    if (st_obj(vm, r, RR_STREAM)) rr_read(vm, r, SQ_ITER, it);
    return p;
}
/* its return(): the reader let go, the stream cancelled unless it is to be left open */
static uint32_t it_return(js_vm *vm, uint32_t it, jv v) {
    if (st_num(vm, it, IT_OVER)) {
        uint32_t p = js_promise_new(vm);
        js_promise_settle(vm, p, 0, sq_result(vm, v, 1));
        return p;
    }
    st_put(vm, it, IT_OVER, 1);
    uint32_t r = st_obj(vm, it, IT_READER), s = st_obj(vm, r, RR_STREAM), p = 0;
    p = s && !st_num(vm, it, IT_KEEP) ? rs_cancel(vm, s, v) : st_done(vm);
    if (!p) return 0;
    rr_release(vm, r);
    uint32_t box = st_record(vm, 1);
    st_set(vm, box, 0, v);
    return st_next(vm, p, NATIVE_it_returned, 0, box);
}
/* next() and return(), one after another: v for return() */
static jv it_ask(js_vm *vm, uint32_t it, int last, jv v) {
    uint32_t was = st_obj(vm, it, IT_ONGOING), p;
    if (was) {
        uint32_t box = st_record(vm, 3);
        st_set(vm, box, 0, jv_obj(it));
        st_put(vm, box, 1, (uint32_t)last);
        st_set(vm, box, 2, v);
        p = st_next(vm, was, NATIVE_it_after, NATIVE_it_after, box);
    } else p = last ? it_return(vm, it, v) : it_step(vm, it);
    if (!p) return JV_HOLE;
    st_set(vm, it, IT_ONGOING, jv_obj(p));
    return jv_obj(p);
}
static uint32_t it_proto(js_vm *vm) {
    struct js_host *h = vm->host;
    if (h->streams[0]) return h->streams[0];
    uint32_t p = js_obj_new(vm, JK_PLAIN, vm->async_iterator_proto), a = js_atom_ascii(vm, "next");
    h->streams[0] = p;
    js_define(vm, p, a, jv_obj(js_native_new(vm, NATIVE_it_next, a, 0)), 0);
    js_define(vm, p, A_RETURN, jv_obj(js_native_new(vm, NATIVE_it_return, A_RETURN, 0)), 0);
    js_define(vm, p, JS_SYM_KEY | JSYM_TO_STRING_TAG, sh_cstr(vm, "ReadableStream AsyncIterator"), JS_SHAPE_HIDDEN | JS_SHAPE_READONLY);
    return p;
}
static jv it_new(js_vm *vm, uint32_t s, int keep) {
    uint32_t r = rr_new(vm, s);
    if (!r) return JV_HOLE;
    uint32_t it = js_obj_new(vm, JK_HOST, it_proto(vm));
    vm->objs[it].c = HK_STREAMITER;
    st_slots(vm, it, IT_N);
    st_set(vm, it, IT_READER, jv_obj(r));
    st_put(vm, it, IT_KEEP, (uint32_t)keep);
    return jv_obj(it);
}

/* ---- dictionaries ---- */

/* an options dictionary: 1 with members to read, 0 none, -1 refused */
static int st_dict(js_vm *vm, jv v, const char *type) {
    if (v == JV_UNDEF || v == JV_NULL) return 0;
    if (jv_is_obj(v)) return 1;
    char m[96];
    snprintf(m, sizeof m, "The provided value is not of type '%s'.", type);
    idl_throw(vm, m);
    return -1;
}
/* a dictionary's member refused: "Failed to read the 'X' property from 'Y': " what */
static jv st_bad(js_vm *vm, const char *name, const char *type, const char *what) {
    char m[240];
    snprintf(m, sizeof m, "Failed to read the '%s' property from '%s': %s", name, type, what);
    return idl_throw(vm, m);
}
/* a required member that is an object of an interface: 0 refused */
static uint32_t st_part(js_vm *vm, jv of, const char *name, uint32_t iface, const char *type) {
    jv v = js_get(vm, of, js_atom_ascii(vm, name));
    if (vm->throwing) return 0;
    uint32_t o = idl_is(vm, v, iface);
    if (o) return o;
    char m[80];
    snprintf(m, sizeof m, "Failed to convert value to '%s'.", type);
    st_bad(vm, name, "ReadableWritablePair", v == JV_UNDEF ? "Required member is undefined." : m);
    return 0;
}
/* StreamPipeOptions: what is to be left undone, the signal; 0 refused */
static int st_pipe_options(js_vm *vm, jv v, uint32_t *keep, uint32_t *sig) {
    static const char *const names[] = { "preventAbort", "preventCancel", "preventClose" };
    static const uint32_t bits[] = { SK_ABORT, SK_CANCEL, SK_CLOSE };
    int k = st_dict(vm, v, "StreamPipeOptions");
    *keep = *sig = 0;
    if (k <= 0) return !k;
    for (int i = 0; i < 3; i++) {
        jv x = js_get(vm, v, js_atom_ascii(vm, names[i]));
        if (vm->throwing) return 0;
        if (js_truthy(vm, x)) *keep |= bits[i];
    }
    jv g = js_get(vm, v, js_atom_ascii(vm, "signal"));
    if (vm->throwing) return 0;
    if (g == JV_UNDEF) return 1;
    *sig = script_signal(vm, g);
    if (!*sig) st_bad(vm, "signal", "StreamPipeOptions", "Failed to convert value to 'AbortSignal'.");
    return *sig != 0;
}

/* ---- constructors ---- */

/* a script's object's start called, the promise of its answer; 0 thrown */
static uint32_t st_begin(js_vm *vm, jv start, jv self, uint32_t c) {
    if (start == JV_UNDEF) return st_done(vm);
    jv argv[1] = { jv_obj(c) };
    jv v = js_call(vm, start, self, argv, 1);
    return vm->throwing ? 0 : js_promise_of(vm, v);
}
static jv rs_construct(js_vm *vm, jv src, jv strategy) {
    jv size, high;
    double hwm = 1;
    if (!st_strategy(vm, strategy, &size, &high)) return JV_HOLE;
    jv type = st_member(vm, src, "type");
    if (vm->throwing) return JV_HOLE;
    int bytes = 0;
    if (type != JV_UNDEF) {
        uint32_t t = js_to_string(vm, type);
        if (!t) return JV_HOLE;
        bytes = js_str_eq(vm, t, js_str_ascii(vm, "bytes"));
        if (!bytes) return idl_throw_error(vm, vm->range_error_proto, "Invalid type is specified");
        if (size != JV_UNDEF) return idl_throw_error(vm, vm->range_error_proto, "Cannot create byte stream with size() defined on the strategy");
    }
    if (!st_size_ok(vm, size) || !st_hwm(vm, high, bytes ? 0 : 1, &hwm)) return JV_HOLE;
    uint32_t s = st_new(vm, IDL_ReadableStream, RS_N), c = sc_new(vm, bytes ? IDL_ReadableByteStreamController : IDL_ReadableStreamDefaultController, s, SA_SCRIPT, src, hwm, size);
    st_put(vm, c, SC_BYTES, (uint32_t)bytes);
    st_set(vm, s, RS_CTRL, jv_obj(c));
    st_set(vm, c, SC_PULL, st_method(vm, src, "underlyingSource", "pull"));
    if (vm->throwing) return JV_HOLE;
    st_set(vm, c, SC_CANCEL, st_method(vm, src, "underlyingSource", "cancel"));
    if (vm->throwing) return JV_HOLE;
    jv start = st_method(vm, src, "underlyingSource", "start");
    if (vm->throwing) return JV_HOLE;
    if (bytes) {
        jv n = st_member(vm, src, "autoAllocateChunkSize");
        if (!vm->throwing && n != JV_UNDEF && js_to_number(vm, n) == 0 && !vm->throwing) return idl_throw(vm, "autoAllocateChunkSize cannot be 0");
        if (vm->throwing) return JV_HOLE;
    }
    uint32_t p = st_begin(vm, start, src, c);
    if (!p) return JV_HOLE;
    rc_start(vm, c, p);
    return jv_obj(s);
}
static jv ws_construct(js_vm *vm, jv sink, jv strategy) {
    static const char *const names[] = { "write", "close", "abort" };
    jv size, high;
    double hwm = 1;
    if (!st_strategy(vm, strategy, &size, &high)) return JV_HOLE;
    jv type = st_member(vm, sink, "type");
    if (vm->throwing) return JV_HOLE;
    if (type != JV_UNDEF) return idl_throw_error(vm, vm->range_error_proto, "Invalid type is specified");
    if (!st_size_ok(vm, size) || !st_hwm(vm, high, 1, &hwm)) return JV_HOLE;
    jv fs[3];
    for (int i = 0; i < 3; i++) {
        fs[i] = st_method(vm, sink, "underlyingSink", names[i]);
        if (vm->throwing) return JV_HOLE;
    }
    jv start = st_method(vm, sink, "underlyingSink", "start");
    if (vm->throwing) return JV_HOLE;
    uint32_t s = ws_new(vm), c = wc_new(vm, s, SA_SCRIPT, sink, hwm, size);
    for (int i = 0; i < 3; i++) st_set(vm, c, SC_F1 + (uint32_t)i, fs[i]);
    uint32_t p = st_begin(vm, start, sink, c);
    if (!p) return JV_HOLE;
    wc_start(vm, c, p);
    return jv_obj(s);
}
static jv ts_construct(js_vm *vm, jv by, jv writable, jv readable) {
    jv wsize, whigh, rsize, rhigh;
    double whwm = 1, rhwm = 0;
    if (!st_strategy(vm, writable, &wsize, &whigh) || !st_strategy(vm, readable, &rsize, &rhigh)) return JV_HOLE;
    static const char *const types[] = { "writableType", "readableType" };
    for (int i = 0; i < 2; i++) {
        jv v = st_member(vm, by, types[i]);
        if (vm->throwing) return JV_HOLE;
        if (v != JV_UNDEF) return idl_throw_error(vm, vm->range_error_proto, i ? "Invalid readableType was specified" : "Invalid writableType was specified");
    }
    if (!st_size_ok(vm, wsize) || !st_hwm(vm, whigh, 1, &whwm) || !st_size_ok(vm, rsize) || !st_hwm(vm, rhigh, 0, &rhwm)) return JV_HOLE;
    uint32_t start = js_promise_new(vm), t = st_new(vm, IDL_TransformStream, TS_N), c = ts_init(vm, t, SX_SCRIPT, start, whwm, wsize, rhwm, rsize);
    st_set(vm, c, TC_SOURCE, by);
    st_set(vm, c, TC_TRANSFORM, st_method(vm, by, "transformer", "transform"));
    if (vm->throwing) return JV_HOLE;
    st_set(vm, c, TC_FLUSH, st_method(vm, by, "transformer", "flush"));
    if (vm->throwing) return JV_HOLE;
    jv f = st_method(vm, by, "transformer", "start");
    if (vm->throwing) return JV_HOLE;
    jv argv[1] = { jv_obj(c) }, v = JV_UNDEF;
    if (f != JV_UNDEF) v = js_call(vm, f, by, argv, 1);
    if (vm->throwing) return JV_HOLE;
    js_promise_resolve_with(vm, start, v);
    return jv_obj(t);
}
static jv sy_construct(js_vm *vm, uint32_t iface, uint32_t field, jv v) {
    if (st_dict(vm, v, "QueuingStrategyInit") < 0) return JV_HOLE;
    jv n = jv_is_obj(v) ? js_get(vm, v, js_atom_ascii(vm, "highWaterMark")) : JV_UNDEF;
    if (vm->throwing) return JV_HOLE;
    if (n == JV_UNDEF) return st_bad(vm, "highWaterMark", "QueuingStrategyInit", "Required member is undefined.");
    if (jv_is_sym(n)) return st_bad(vm, "highWaterMark", "QueuingStrategyInit", "Cannot convert a Symbol value to a number");
    double d = js_to_number(vm, n);
    if (vm->throwing) return JV_HOLE;
    uint32_t o = idl_new(vm, iface, 0);
    idl_set_field(vm, o, field, jv_num(d));
    return jv_obj(o);
}
/* new TextDecoderStream(label, { fatal, ignoreBOM }), new TextEncoderStream(): the state of its transform's start is over */
static jv tx_construct(js_vm *vm, uint32_t iface, jv label, jv options) {
    static const char *const names[] = { "fatal", "ignoreBOM" };
    uint32_t o = st_new(vm, iface, TX_N), t = 0, dec = 0;
    int flags[2] = { 0, 0 };
    if (iface == IDL_TextDecoderStream) {
        vector<char> b;
        uint32_t s = label == JV_UNDEF ? 0 : js_to_string(vm, label);
        if (vm->throwing) return JV_HOLE;
        if (s) js_str_to_utf8(vm, s, &b); else append_range(b, "utf-8", 5);
        int k = st_dict(vm, options, "TextDecoderOptions");
        for (int i = 0; k > 0 && i < 2; i++) {
            jv v = js_get(vm, options, js_atom_ascii(vm, names[i]));
            if (vm->throwing) return JV_HOLE;
            flags[i] = js_truthy(vm, v);
        }
        if (k < 0) return JV_HOLE;
        dec = js_decoder_new(vm, data(b), len(b), flags[0], flags[1]);
        if (!dec) {
            char m[160];
            push(b, 0);
            snprintf(m, sizeof m, "The encoding label provided ('%.80s') is invalid.", data(b));
            return idl_throw_error(vm, vm->range_error_proto, m);
        }
    }
    t = st_new(vm, IDL_TransformStream, TS_N);
    uint32_t c = ts_init(vm, t, dec ? SX_DECODE : SX_ENCODE, st_done(vm), 1, JV_UNDEF, 0, JV_UNDEF);
    if (dec) st_set(vm, c, TC_SOURCE, jv_obj(dec));
    st_put(vm, c, TC_HIGH, 0);
    st_set(vm, o, TX_STREAM, jv_obj(t));
    idl_set_field(vm, o, dec ? TextDecoderStream_encoding : TextEncoderStream_encoding, jv_str(dec ? js_decoder_name(vm, dec) : js_atom_ascii(vm, "utf-8")));
    if (dec) {
        idl_set_field(vm, o, TextDecoderStream_fatal, jv_bool(flags[0]));
        idl_set_field(vm, o, TextDecoderStream_ignoreBOM, jv_bool(flags[1]));
    }
    return jv_obj(o);
}
/* what a member's argument must be: 0 refused */
static uint32_t st_arg(js_vm *vm, jv v, uint32_t iface, const char *type) {
    uint32_t o = idl_is(vm, v, iface);
    if (o) return o;
    char m[80];
    snprintf(m, sizeof m, "parameter 1 is not of type '%s'.", type);
    idl_throw(vm, m);
    return 0;
}
jv script_streams_new(js_vm *vm, uint32_t m, uint32_t iface, uint32_t args, uint32_t argc, jv newt) {
    (void)newt;
    jv a0 = js_arg(vm, args, argc, 0), a1 = js_arg(vm, args, argc, 1), a2 = js_arg(vm, args, argc, 2);
    switch (m) {
    case ReadableStream_new: return rs_construct(vm, a0, a1);
    case WritableStream_new: return ws_construct(vm, a0, a1);
    case TransformStream_new: return ts_construct(vm, a0, a1, a2);
    case ReadableStreamDefaultReader_new: {
        uint32_t s = st_arg(vm, a0, IDL_ReadableStream, "ReadableStream"), r = s ? rr_new(vm, s) : 0;
        return r ? jv_obj(r) : JV_HOLE;
    }
    case WritableStreamDefaultWriter_new: {
        uint32_t s = st_arg(vm, a0, IDL_WritableStream, "WritableStream"), w = s ? ww_new(vm, s) : 0;
        return w ? jv_obj(w) : JV_HOLE;
    }
    case TextDecoderStream_new: case TextEncoderStream_new: return tx_construct(vm, iface, a0, a1);
    default: return sy_construct(vm, iface, iface == IDL_CountQueuingStrategy ? CountQueuingStrategy_highWaterMark : ByteLengthQueuingStrategy_highWaterMark, a0);
    }
}

/* ---- the members (src/script/idl/streams.pl) ---- */

/* a readable controller's room for its page: null once it failed, 0 once it is closed */
static jv rc_desired(js_vm *vm, uint32_t c) {
    uint32_t state = st_num(vm, st_obj(vm, c, SC_STREAM), RS_STATE);
    return state == SS_ERRORED ? JV_NULL : jv_num(state == SS_CLOSED ? 0 : sc_room(vm, c));
}
static jv ww_desired(js_vm *vm, uint32_t w) {
    uint32_t s = st_obj(vm, w, WW_STREAM), state = s ? ws_state(vm, s) : 0;
    if (!s) return idl_throw(vm, "This writable stream writer has been released and cannot be used to get the desiredSize");
    if (state == SS_ERRORING || state == SS_ERRORED) return JV_NULL;
    return jv_num(state == SS_CLOSED ? 0 : sc_room(vm, ws_ctrl(vm, s)));
}
/* a strategy's size, one function for them all */
static jv sy_size(js_vm *vm, int bytes) {
    struct js_host *h = vm->host;
    uint32_t at = bytes ? 2 : 1;
    if (!h->streams[at]) h->streams[at] = js_native_new(vm, bytes ? NATIVE_sy_bytes : NATIVE_sy_count, js_atom_ascii(vm, "size"), (uint32_t)bytes);
    return jv_obj(h->streams[at]);
}
jv script_streams_get(js_vm *vm, uint32_t m, uint32_t o) {
    switch (m) {
    case ReadableStream_locked: return jv_bool(st_obj(vm, o, RS_READER) != 0);
    case WritableStream_locked: return jv_bool(st_obj(vm, o, WS_WRITER) != 0);
    case ReadableStreamDefaultReader_closed: return st_get(vm, o, RR_CLOSED);
    case WritableStreamDefaultWriter_closed: return st_get(vm, o, WW_CLOSED);
    case WritableStreamDefaultWriter_ready: return st_get(vm, o, WW_READY);
    case WritableStreamDefaultWriter_desiredSize: return ww_desired(vm, o);
    case ReadableStreamDefaultController_desiredSize: return rc_desired(vm, o);
    case ReadableByteStreamController_byobRequest: return JV_NULL;
    case WritableStreamDefaultController_signal: return jv_obj(wc_signal(vm, o));
    case TransformStreamDefaultController_desiredSize: return rc_desired(vm, ts_rc(vm, st_obj(vm, o, TC_STREAM)));
    case TransformStream_readable: return st_get(vm, o, TS_READABLE);
    case TransformStream_writable: return st_get(vm, o, TS_WRITABLE);
    case TextDecoderStream_readable: case TextEncoderStream_readable: return st_get(vm, st_obj(vm, o, TX_STREAM), TS_READABLE);
    case TextDecoderStream_writable: case TextEncoderStream_writable: return st_get(vm, st_obj(vm, o, TX_STREAM), TS_WRITABLE);
    case CountQueuingStrategy_size: return sy_size(vm, 0);
    default: return sy_size(vm, 1);
    }
}
static jv st_promise(uint32_t p) { return p ? jv_obj(p) : JV_HOLE; }
static jv rs_pipe(js_vm *vm, uint32_t s, uint32_t dst, jv options, const char *locked) {
    uint32_t keep, sig;
    if (!st_pipe_options(vm, options, &keep, &sig)) return JV_HOLE;
    if (st_obj(vm, s, RS_READER)) return idl_throw(vm, "Cannot pipe a locked stream");
    if (st_obj(vm, dst, WS_WRITER)) return idl_throw(vm, locked);
    uint32_t p = pi_new(vm, s, dst, keep, sig);
    return vm->throwing == 2 ? JV_HOLE : jv_obj(p);
}
static jv rs_through(js_vm *vm, uint32_t s, jv pair, jv options) {
    if (!jv_is_obj(pair)) return idl_throw(vm, "The provided value is not of type 'ReadableWritablePair'.");
    uint32_t r = st_part(vm, pair, "readable", IDL_ReadableStream, "ReadableStream");
    if (!r) return JV_HOLE;
    uint32_t w = st_part(vm, pair, "writable", IDL_WritableStream, "WritableStream");
    if (!w) return JV_HOLE;
    jv p = rs_pipe(vm, s, w, options, "parameter 1's 'writable' is locked");
    if (vm->throwing) return JV_HOLE;
    st_quiet(vm, jv_idx(p));
    return jv_obj(r);
}
static jv rs_reader(js_vm *vm, uint32_t s, jv options) {
    int k = st_dict(vm, options, "ReadableStreamGetReaderOptions");
    if (k < 0) return JV_HOLE;
    jv mode = k ? js_get(vm, options, js_atom_ascii(vm, "mode")) : JV_UNDEF;
    if (vm->throwing) return JV_HOLE;
    if (mode != JV_UNDEF) {
        uint32_t t = js_to_string(vm, mode);
        if (!t) return JV_HOLE;
        vector<char> b;
        js_str_to_utf8(vm, t, &b);
        push(b, 0);
        if (strcmp(data(b), "byob") != 0) {
            char m[200];
            snprintf(m, sizeof m, "The provided value '%.80s' is not a valid enum value of type ReadableStreamReaderMode.", data(b));
            return st_bad(vm, "mode", "ReadableStreamGetReaderOptions", m);
        }
        return idl_throw(vm, "Cannot use a BYOB reader with a non-byte stream");
    }
    uint32_t r = rr_new(vm, s);
    return r ? jv_obj(r) : JV_HOLE;
}
static jv rs_call(js_vm *vm, uint32_t m, uint32_t o, jv a0, jv a1) {
    switch (m) {
    case ReadableStream_cancel: return st_obj(vm, o, RS_READER) ? idl_throw(vm, "Cannot cancel a locked stream") : st_promise(rs_cancel(vm, o, a0));
    case ReadableStream_getReader: return rs_reader(vm, o, a0);
    case ReadableStream_pipeThrough: return rs_through(vm, o, a0, a1);
    case ReadableStream_pipeTo: {
        uint32_t w = st_arg(vm, a0, IDL_WritableStream, "WritableStream");
        return w ? rs_pipe(vm, o, w, a1, "Cannot pipe to a locked stream") : JV_HOLE;
    }
    case ReadableStream_tee: return te_new(vm, o);
    case ReadableStream_values: {
        int k = st_dict(vm, a0, "ReadableStreamIteratorOptions");
        jv keep = k > 0 ? js_get(vm, a0, js_atom_ascii(vm, "preventCancel")) : JV_UNDEF;
        return k < 0 || vm->throwing ? JV_HOLE : it_new(vm, o, js_truthy(vm, keep));
    }
    case ReadableStreamDefaultReader_cancel: {
        uint32_t s = st_obj(vm, o, RR_STREAM);
        return s ? st_promise(rs_cancel(vm, s, a0)) : idl_throw(vm, "This readable stream reader has been released and cannot be used to cancel its previous owner stream");
    }
    case ReadableStreamDefaultReader_read: {
        if (!st_obj(vm, o, RR_STREAM)) return idl_throw(vm, "This readable stream reader has been released and cannot be used to read from its previous owner stream");
        uint32_t p = js_promise_new(vm);
        rr_read(vm, o, SQ_PROMISE, p);
        return vm->throwing == 2 ? JV_HOLE : jv_obj(p);
    }
    default: rr_release(vm, o); return JV_UNDEF;
    }
}
static jv ws_call(js_vm *vm, uint32_t m, uint32_t o, int writer, jv a0) {
    uint32_t s = writer ? st_obj(vm, o, WW_STREAM) : o;
    switch (m) {
    case WritableStream_abort: return st_obj(vm, o, WS_WRITER) ? idl_throw(vm, "Cannot abort a locked stream") : st_promise(ws_abort(vm, o, a0));
    case WritableStream_close: case WritableStreamDefaultWriter_close:
        if (!writer && st_obj(vm, o, WS_WRITER)) return idl_throw(vm, "Cannot close a locked stream");
        if (!s) return idl_throw(vm, "This writable stream writer has been released and cannot be closed");
        if (ws_closing(vm, s)) return idl_throw(vm, "Cannot close a writable stream that has already been requested to be closed");
        return st_promise(ws_close(vm, s));
    case WritableStream_getWriter: { uint32_t w = ww_new(vm, o); return w ? jv_obj(w) : JV_HOLE; }
    case WritableStreamDefaultWriter_abort: return s ? st_promise(ws_abort(vm, s, a0)) : idl_throw(vm, "This writable stream writer has been released and cannot be aborted");
    case WritableStreamDefaultWriter_write: return s ? st_promise(ww_write(vm, o, a0)) : idl_throw(vm, "This writable stream writer has been released and cannot be written to");
    default: ww_release(vm, o); return JV_UNDEF;
    }
}
jv script_streams_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    jv a0 = js_arg(vm, args, argc, 0), a1 = js_arg(vm, args, argc, 1);
    switch (m) {
    case ReadableStreamDefaultController_close:
        if (!rc_open(vm, o)) return rc_shut(vm, o, 1);
        rc_close(vm, o);
        return JV_UNDEF;
    case ReadableStreamDefaultController_enqueue:
        if (st_num(vm, o, SC_BYTES)) {
            uint32_t k = jv_is_obj(a0) ? vm->objs[jv_idx(a0)].kind : 0;
            if (k != JK_TYPEDARRAY && k != JK_DATAVIEW) return idl_throw(vm, "parameter 1 is not of type 'ArrayBufferView'.");
        }
        if (!rc_open(vm, o)) return rc_shut(vm, o, 0);
        return rc_enqueue(vm, o, a0) ? JV_UNDEF : JV_HOLE;
    case ReadableStreamDefaultController_error: rc_error(vm, o, a0); return JV_UNDEF;
    case WritableStreamDefaultController_error: wc_error(vm, o, a0); return JV_UNDEF;
    case TransformStreamDefaultController_enqueue: return tc_enqueue(vm, o, a0) ? JV_UNDEF : JV_HOLE;
    case TransformStreamDefaultController_error: ts_error(vm, st_obj(vm, o, TC_STREAM), a0); return JV_UNDEF;
    case TransformStreamDefaultController_terminate: {
        uint32_t t = st_obj(vm, o, TC_STREAM);
        rc_close(vm, ts_rc(vm, t));
        ts_unblock(vm, t, st_type_error(vm, "The transform stream has been terminated"));
        return JV_UNDEF;
    }
    case WritableStream_abort: case WritableStream_close: case WritableStream_getWriter: return ws_call(vm, m, o, 0, a0);
    case WritableStreamDefaultWriter_abort: case WritableStreamDefaultWriter_close: case WritableStreamDefaultWriter_releaseLock: case WritableStreamDefaultWriter_write:
        return ws_call(vm, m, o, 1, a0);
    default: return rs_call(vm, m, o, a0, a1);
    }
}

/* ---- what goes on ---- */

/* an iterator's step or its wait for the step before */
static jv it_go(js_vm *vm, uint32_t id, uint32_t x, jv v) {
    if (id == NATIVE_it_returned) return sq_result(vm, st_get(vm, x, 0), 1);
    if (id == NATIVE_it_after) {
        uint32_t it = st_obj(vm, x, 0), p = st_num(vm, x, 1) ? it_return(vm, it, st_get(vm, x, 2)) : it_step(vm, it);
        return p ? jv_obj(p) : JV_HOLE;
    }
    int over = id == NATIVE_it_failed || v == JV_HOLE;
    st_set(vm, x, IT_ONGOING, JV_UNDEF);
    if (over) st_put(vm, x, IT_OVER, 1);
    if (id == NATIVE_it_failed) return js_throw(vm, v);
    return sq_result(vm, over ? JV_UNDEF : v, over);
}
static void st_step(js_vm *vm, uint32_t id, uint32_t x, jv v) {
    switch (id) {
    case NATIVE_rc_started: st_put(vm, x, SC_STARTED, 1); rc_pull(vm, x); return;
    case NATIVE_rc_pulled: {
        uint32_t again = st_num(vm, x, SC_AGAIN);
        st_put(vm, x, SC_PULLING, 0);
        st_put(vm, x, SC_AGAIN, 0);
        if (again) rc_pull(vm, x);
        return;
    }
    case NATIVE_rc_failed: rc_error(vm, x, v); return;
    case NATIVE_te_chunk: te_chunk(vm, x); return;
    case NATIVE_te_failed: te_failed(vm, x, v); return;
    case NATIVE_wc_started: st_put(vm, x, SC_STARTED, 1); wc_advance(vm, x); return;
    case NATIVE_wc_not_started: st_put(vm, x, SC_STARTED, 1); ws_rejected(vm, st_obj(vm, x, SC_STREAM), v); return;
    case NATIVE_wc_written: wc_written(vm, x); return;
    case NATIVE_wc_write_failed: wc_write_failed(vm, x, v); return;
    case NATIVE_wc_closed: wc_closed(vm, x); return;
    case NATIVE_wc_close_failed: wc_close_failed(vm, x, v); return;
    case NATIVE_ws_aborted: ws_aborted(vm, x, 0, v); return;
    case NATIVE_ws_abort_failed: ws_aborted(vm, x, 1, v); return;
    case NATIVE_pi_next: pi_next(vm, x); return;
    case NATIVE_pi_chunk: pi_chunk(vm, x); return;
    case NATIVE_pi_act: pi_act(vm, x); return;
    case NATIVE_pi_ended: pi_ended(vm, x); return;
    case NATIVE_pi_failed: pi_failed(vm, x, v); return;
    case NATIVE_pi_sink_failed: pi_sink_failed(vm, x, v); return;
    case NATIVE_pi_done: pi_end(vm, x, (int)st_num(vm, x, PI_FAILED), st_get(vm, x, PI_ERROR)); return;
    case NATIVE_pi_undone: pi_end(vm, x, 1, v); return;
    case NATIVE_both_one: {
        uint32_t left = st_num(vm, x, 0) - 1;
        st_put(vm, x, 0, left);
        if (!left) js_promise_settle(vm, st_obj(vm, x, 1), 0, JV_UNDEF);
        return;
    }
    case NATIVE_both_failed: js_promise_settle(vm, st_obj(vm, x, 1), 1, v); return;
    default: return;
    }
}
jv script_streams_native(js_vm *vm, uint32_t id, jv callee, jv thisv, uint32_t args, uint32_t argc) {
    jv v = js_arg(vm, args, argc, 0), held = vm->objs[jv_idx(callee)].x;
    uint32_t x = jv_is_obj(held) ? jv_idx(held) : 0;
    switch (id) {
    case NATIVE_it_next: case NATIVE_it_return: {
        uint32_t it = jv_is_obj(thisv) && vm->objs[jv_idx(thisv)].kind == JK_HOST && idl_kind(vm->objs[jv_idx(thisv)].c) == HK_STREAMITER ? jv_idx(thisv) : 0;
        if (it) return it_ask(vm, it, id == NATIVE_it_return, v);
        char m[120];
        snprintf(m, sizeof m, "Failed to execute '%s' on 'AsyncIterator_ReadableStream': Illegal invocation", id == NATIVE_it_next ? "next" : "return");
        return jv_obj(st_refused(vm, st_type_error(vm, m)));
    }
    case NATIVE_sy_count: return jv_num(1);
    case NATIVE_sy_bytes:
        if (v == JV_UNDEF || v == JV_NULL) return js_throw_msg(vm, vm->type_error_proto, "Cannot convert undefined or null to object");
        return js_get(vm, v, js_atom_ascii(vm, "byteLength"));
    case NATIVE_forget: return JV_UNDEF;
    case NATIVE_it_got: case NATIVE_it_failed: case NATIVE_it_after: case NATIVE_it_returned: return it_go(vm, id, x, v);
    /* a transform's turns, whose answers their promises take */
    case NATIVE_ts_failed: ts_error(vm, x, v); return js_throw(vm, v);
    case NATIVE_ts_ready: return ts_ready(vm, x);
    case NATIVE_ts_flushed: return ts_flushed(vm, x, 0, v);
    case NATIVE_ts_flush_failed: return ts_flushed(vm, x, 1, v);
    default: st_step(vm, id, x, v); return vm->throwing ? JV_HOLE : JV_UNDEF;
    }
}
