/* src/js/stack.c -- errors' stacks as V8 has them: Error.prototype.stack's text and its accessor, Error.captureStackTrace,
   Error.stackTraceLimit, Error.prepareStackTrace and the CallSite objects it is given (V8's messages.cc, isolate.cc and
   call-site-info.cc say what each is; node 22 and Chromium 159 were measured).

   An error keeps the calls running when it was made, four values each: the receiver, the function's object, its code with
   what kind of call it was (STF_*), and its instruction. They are found by walking the interpreter's frames, the natives
   the frames' instructions called (js_frame.nsp) and the natives C code called (vm->ncalls), from the last one made, and
   then the async runs waiting for the job running, through their promises' reactions. Nothing else is done until a stack
   is read: an instruction's place in its source is then looked for in its function's table (js_func.pos, written by
   src/js/compile.c), the line in the source's lines' starts, the names by V8's rules.

   A page (vm->host) answers as Chromium 159, ambitious js as node 22, where the two differ: whose stack an inheriting
   object reads, which message the header has, what a function's receiver is called. */
#include <stdlib.h>
#include <math.h>
#include "js.h"
#include "../net/dict.h"

#define STF_CTOR 1        /* constructed */
#define STF_ASYNC 2       /* an async run waiting, or a promise combinator's */
#define STF_ALL 4         /* Promise.all's, its element's place the pc */
#define STF_SETTLED 8     /* Promise.allSettled's */
#define STF_ANY 16        /* Promise.any's */
#define STF_COMB (STF_ALL | STF_SETTLED | STF_ANY)
/* a call's values in an error's array */
#define ST_CALL 4u

typedef struct st_call { jv recv; uint32_t callee, func, fl, pc; } st_call;

/* ---- the sources ---- */

void js_source_is(js_vm *vm, const char *name, size_t n, uint32_t line, uint32_t col) {
    js_script s;
    memset(&s, 0, sizeof s);
    s.nname = (uint32_t)n;
    s.line = line;
    s.col = col;
    /* one of the last sources' names again (a page's own scripts, one after the other): kept once */
    int found = n == 0;
    size_t ns = len(vm->scripts);
    for (size_t k = 1; k <= 4 && k <= ns && !found; k++) {
        js_script l = vm->scripts[ns - k];
        if (l.nname != n) continue;
        found = 1;
        for (size_t i = 0; i < n && found; i++) if (vm->names[l.name + i] != name[i]) found = 0;
        if (found) s.name = l.name;
    }
    if (!found) {
        s.name = (uint32_t)len(vm->names);
        append_range(vm->names, name, n);
    }
    vm->script_next = s;
}

void js_source_eval(js_vm *vm) {
    js_script s;
    memset(&s, 0, sizeof s);
    s.flags = JSC_EVAL;
    if (vm->nframes) {
        s.efunc = vm->frames[vm->nframes - 1].func + 1;
        s.epc = vm->frames[vm->nframes - 1].pc & ~JS_PC_NATIVE;
    }
    vm->script_next = s;
}

void js_source_add(js_vm *vm, uint32_t src, uint32_t n) {
    js_script s = vm->script_next;
    s.src = src;
    s.len = n;
    push(vm->scripts, s);
    memset(&vm->script_next, 0, sizeof vm->script_next);
}

/* the source an offset of vm->src is in: its index plus one, 0 for none */
static uint32_t st_script(js_vm *vm, uint32_t at) {
    size_t lo = 0, hi = len(vm->scripts);
    while (lo < hi) {
        size_t m = (lo + hi) / 2;
        if (vm->scripts[m].src <= at) lo = m + 1;
        else hi = m;
    }
    return (uint32_t)lo;
}

/* where the line after the one a text of n bytes has at i starts (V8's line ends: LF, CR, CR LF, U+2028, U+2029), past n
   when it is the last; *wide set by a character beyond ASCII */
static uint32_t st_line_end(const char *t, uint32_t i, uint32_t n, uint32_t *wide) {
    for (; i < n; i++) {
        uint8_t c = (uint8_t)t[i];
        if (c > '\r' && c < 0x80) continue;
        if (c == '\n') return i + 1;
        if (c == '\r') return i + 1 < n && t[i + 1] == '\n' ? i + 2 : i + 1;
        if (c < 0x80) continue;
        *wide = 1;
        if (c == 0xE2 && i + 2 < n && (uint8_t)t[i + 1] == 0x80 && ((uint8_t)t[i + 2] | 1) == 0xA9) return i + 3;
    }
    return n + 1;
}
/* the UTF-16 units of n bytes of text */
static uint32_t st_text_units(const char *t, uint32_t n) {
    uint32_t u = 0;
    for (uint32_t i = 0; i < n; i++) {
        uint8_t c = (uint8_t)t[i];
        u += (c & 0xC0) == 0x80 ? 0 : c >= 0xF0 ? 2 : 1;
    }
    return u;
}

/* a source's lines' starts, found at the first place asked for in it; after them in vm->lines, when it is not all ASCII,
   the units before each ST_STEP bytes of it (a library's one line may be megabytes) */
#define ST_STEP 1024u
static void st_lines(js_vm *vm, uint32_t si) {
    js_script s = vm->scripts[si];
    if (s.nlines) return;
    uint32_t wide = 0, u = 0;
    s.lines = (uint32_t)len(vm->lines);
    for (uint32_t i = 0; i <= s.len;) {
        push(vm->lines, i);
        i = st_line_end(data(vm->src) + s.src, i, s.len, &wide);
    }
    s.nlines = (uint32_t)len(vm->lines) - s.lines;
    if (wide) s.flags |= JSC_WIDE;
    for (uint32_t i = 0; wide && i <= s.len; i += ST_STEP) {
        push(vm->lines, u);
        u += st_text_units(data(vm->src) + s.src + i, s.len - i < ST_STEP ? s.len - i : ST_STEP);
    }
    vm->scripts[si] = s;
}
/* the units of a source before its byte i */
static uint32_t st_units(js_vm *vm, js_script s, uint32_t i) {
    if (!(s.flags & JSC_WIDE)) return i;
    uint32_t k = i / ST_STEP;
    return vm->lines[s.lines + s.nlines + k] + st_text_units(data(vm->src) + s.src + k * ST_STEP, i - k * ST_STEP);
}

/* a place in vm->src: its source (its index plus one; 0: none), its line and column from 1, its offset in UTF-16 units */
typedef struct st_place { uint32_t script, line, col, unit; } st_place;

/* offsets: with the lines and the columns before the source in its document (a source with a sourceURL comment is counted
   from its own start) */
static st_place st_place_at(js_vm *vm, uint32_t at, int offsets) {
    st_place p = { 0, 0, 0, 0 };
    uint32_t si = st_script(vm, at);
    if (!si) return p;
    st_lines(vm, si - 1);
    js_script s = vm->scripts[si - 1];
    uint32_t i = at - s.src;
    if (i > s.len) i = s.len;
    uint32_t lo = 0, hi = s.nlines;
    while (lo < hi) {
        uint32_t m = (lo + hi) / 2;
        if (vm->lines[s.lines + m] <= i) lo = m + 1;
        else hi = m;
    }
    p.script = si;
    p.line = lo;
    p.unit = st_units(vm, s, i);
    p.col = p.unit - st_units(vm, s, vm->lines[s.lines + lo - 1]) + 1;
    if ((s.flags & JSC_WRAPPED) && p.line > 1) p.line--;
    if (offsets && !s.nurl) {
        if (p.line == 1) p.col += s.col;
        p.line += s.line;
    }
    return p;
}

/* a varint of vm->pos at *i, *i then past it */
static uint32_t st_varint(js_vm *vm, uint32_t *i) {
    uint32_t v = 0, sh = 0;
    for (;;) {
        uint8_t b = vm->pos[(*i)++];
        v |= (uint32_t)(b & 127) << sh;
        if (b < 128) return v;
        sh += 7;
    }
}

/* the place in vm->src of a function's instruction, pc within it: its table's last entry before (none: where it starts) */
static uint32_t st_pc_place(js_vm *vm, uint32_t func, uint32_t pc) {
    uint32_t at = vm->funcs[func].start, ip = vm->funcs[func].code, i = vm->funcs[func].pos;
    if (!i || pc <= ip) return at;
    i--;
    for (;;) {
        uint32_t d = st_varint(vm, &i);
        if (!d) break;
        ip += d - 1;
        if (ip >= pc) break;
        uint32_t z = st_varint(vm, &i);
        at += z >> 1 ^ (0u - (z & 1));
    }
    return at;
}

/* ---- text ---- */

static void st_put(vector<uint16_t> *out, const char *s) { for (size_t i = 0; s[i]; i++) push(*out, (uint16_t)(uint8_t)s[i]); }
static uint32_t st_len(js_vm *vm, uint32_t s) { return s ? vm->strs[s].len : 0; }
static void st_put_str(js_vm *vm, uint32_t s, vector<uint16_t> *out) {
    if (!st_len(vm, s)) return;
    js_str_flatten(vm, s);
    uint32_t off = vm->strs[s].off, n = vm->strs[s].len;
    for (uint32_t i = 0; i < n; i++) push(*out, vm->units[off + i]);
}
static void st_put_num(uint32_t n, vector<uint16_t> *out) {
    char b[16];
    snprintf(b, sizeof b, "%u", n);
    st_put(out, b);
}
/* a span of the sources' names */
static void st_put_name(js_vm *vm, uint32_t at, uint32_t n, vector<uint16_t> *out) {
    vector<char> t;
    append_range(t, data(vm->names) + at, n);
    st_put_str(vm, js_str_utf8(vm, data(t), len(t)), out);
}
static uint32_t st_string(js_vm *vm, vector<uint16_t> *t) { return js_str_new(vm, data(*t), len(*t)); }
static uint16_t st_unit(js_vm *vm, uint32_t s, uint32_t i) { return i < st_len(vm, s) ? js_str_at(vm, s, i) : 0; }

/* ---- the calls ---- */

/* where a walk stands: the places left, the calls to pass over (1: the next one; 2: those down to until's), whether the
   next frame is a static block's class's (V8 has a block within its initializer) */
typedef struct st_walk { uint32_t left, skip, until, block; } st_walk;

/* Error.stackTraceLimit, read without a getter run: 0 when it is no number (then no stack is taken) */
static int st_limit(js_vm *vm, uint32_t *n) {
    jv v = vm->error_ctor ? js_data_prop(vm, vm->error_ctor, A_STACKTRACELIMIT) : JV_UNDEF;
    if (!jv_is_num(v)) return 0;
    double d = jv_dbl(v);
    *n = d != d || d < 1 ? 0 : d > 1000000 ? 1000000 : (uint32_t)d;
    return 1;
}

/* a call met: kept, unless passed over */
static void st_meet(js_vm *vm, st_walk *w, jv recv, uint32_t callee, uint32_t func, uint32_t fl, uint32_t pc) {
    if (w->skip == 1) { w->skip = 0; return; }
    if (w->skip == 2) { if (callee == w->until) w->skip = 0; return; }
    if (!w->left) return;
    w->left--;
    push(vm->calls, recv == JV_HOLE ? JV_UNDEF : recv);
    push(vm->calls, callee ? jv_obj(callee) : JV_UNDEF);
    push(vm->calls, jv_num((double)func + 4294967296.0 * fl));
    push(vm->calls, jv_num((double)pc));
}

/* a native's call, its callee on the stack at at, its receiver below it: a bound function's, a proxy's and those V8
   leaves out are none */
static void st_meet_native(js_vm *vm, st_walk *w, uint32_t at, int construct) {
    jv cv = vm->stack[at];
    if (!jv_is_obj(cv) || vm->objs[jv_idx(cv)].kind != JK_NATIVE) return;
    if (w->skip != 1 && js_native_hidden(vm, jv_idx(cv))) return;
    st_meet(vm, w, construct || !at ? JV_UNDEF : vm->stack[at - 1], jv_idx(cv), 0, construct ? STF_CTOR : 0, 0);
}

static void st_meet_frame(js_vm *vm, st_walk *w, uint32_t f) {
    js_frame fr = vm->frames[f];
    uint32_t ff = vm->funcs[fr.func].flags;
    uint32_t inner = w->block;
    w->block = (ff & JF_BLOCK) != 0;
    if (inner && (ff & JF_STATICS)) return;
    /* an arrow function's receiver is its call's, whatever this it closes over; a direct eval's (a module's) none */
    jv recv = fr.thisv;
    if (ff & JF_ARROW) recv = !(ff & JF_TOPLEVEL) && fr.base - fr.sp0 == 2 ? vm->stack[fr.sp0] : JV_UNDEF;
    st_meet(vm, w, recv, fr.callee, fr.func, (fr.flags & JFR_CONSTRUCT) ? STF_CTOR : 0, fr.pc & ~JS_PC_NATIVE);
}

/* the interpreter's frames and the natives between them, from the last call made */
static void st_sync(js_vm *vm, st_walk *w) {
    size_t nc = len(vm->ncalls);
    if (vm->over_fn) {
        uint32_t c = vm->over_fn;
        st_meet(vm, w, vm->over_this, c, vm->objs[c].a, 0, vm->funcs[vm->objs[c].a].code);
    }
    for (uint32_t f = vm->nframes;; f--) {
        while (nc && (vm->ncalls[nc - 1].frames & ~JS_PC_NATIVE) >= f) {
            js_ncall c = vm->ncalls[--nc];
            st_meet_native(vm, w, c.sp0 + 1, (c.frames & JS_PC_NATIVE) != 0);
        }
        if (!f || (!w->left && !w->skip)) break;
        uint32_t pc = vm->frames[f - 1].pc, at = vm->frames[f - 1].nsp;
        if (pc & JS_PC_NATIVE) st_meet_native(vm, w, at & ~JS_PC_NATIVE, (at & JS_PC_NATIVE) != 0);
        st_meet_frame(vm, w, f - 1);
    }
}

/* the promise an async run settles: an async function's own, the first request's of an async generator (0: none) */
static uint32_t st_run_promise(js_vm *vm, uint32_t g) {
    if (vm->objs[g].kind == JK_ASYNC) return vm->objs[g].c;
    uint32_t q = vm->objs[g].kind == JK_ASYNCGEN ? vm->objs[g].c : 0;
    if (!q || vm->objs[q].b < 3) return 0;
    jv p = js_array_get(vm, q, 2);
    return jv_is_obj(p) ? jv_idx(p) : 0;
}

/* a suspended run's frame, from the array it is saved in */
static void st_meet_run(js_vm *vm, st_walk *w, uint32_t g) {
    uint32_t arr = vm->objs[g].b;
    if (!arr || vm->objs[arr].b < JS_GEN_HEAD) return;
    uint32_t at = vm->objs[arr].a;
    uint32_t func = (uint32_t)jv_dbl(vm->slots[at + 4]);
    jv recv = vm->slots[at + ((vm->funcs[func].flags & JF_ARROW) ? 10 : 6)];
    jv fn = vm->slots[at + 2];
    st_meet(vm, w, recv, jv_is_obj(fn) ? jv_idx(fn) : 0, func, STF_ASYNC, (uint32_t)jv_dbl(vm->slots[at]));
}

/* the async calls the code running is awaited by, as V8 follows them (its CaptureAsyncStackTrace): from the promise the
   job running settles, each promise's one reaction to the next promise -- an async run's awaiting it, a combinator's
   element, a resolving function, a handler's derived promise */
static void st_async(js_vm *vm, st_walk *w) {
    js_job j = vm->job_running;
    if (!jv_is_obj(j.target)) return;
    uint32_t t = jv_idx(j.target), p = 0;
    if (j.kind == JOB_RESUME) { if (vm->objs[t].a == JG_RUNNING) p = st_run_promise(vm, t); }
    else if (j.kind == JOB_REACTION || (j.kind == JOB_THENABLE && vm->host)) p = t;
    for (uint32_t turns = 0; p && w->left && turns < 1000000; turns++) {
        if (vm->objs[p].kind != JK_PROMISE || vm->objs[p].a != JP_PENDING) return;
        uint32_t ra = vm->objs[p].b;
        if (!ra || vm->objs[ra].b != 4) return;
        jv on_ok = js_array_get(vm, ra, 0), on_err = js_array_get(vm, ra, 1), target = js_array_get(vm, ra, 2);
        if (jv_dbl(js_array_get(vm, ra, 3)) != 0) {
            if (!jv_is_obj(target)) return;
            st_meet_run(vm, w, jv_idx(target));
            p = st_run_promise(vm, jv_idx(target));
            continue;
        }
        uint32_t which = 0, index = 0, next = 0;
        if (jv_is_obj(on_ok)) next = js_promise_next(vm, jv_idx(on_ok), &which, &index);
        if (which == 3) which = 0;
        if (!which && jv_is_obj(on_err)) {
            /* Promise.any's elements are its rejections' */
            uint32_t w2 = 0, i2 = 0, n2 = js_promise_next(vm, jv_idx(on_err), &w2, &i2);
            if (w2 == 3) { which = w2; index = i2; next = n2; }
        }
        if (which) st_meet(vm, w, vm->promise_ctor ? jv_obj(vm->promise_ctor) : JV_UNDEF, 0, 0,
                           STF_ASYNC | (which == 1 ? STF_ALL : which == 2 ? STF_SETTLED : STF_ANY), index);
        else if (!next && jv_is_obj(target)) {
            next = jv_idx(target);
            if (vm->objs[next].kind == JK_ARRAY) {
                /* a capability of a promise's of another constructor: its promise the first */
                jv c = js_array_get(vm, next, 0);
                next = jv_is_obj(c) ? jv_idx(c) : 0;
            }
        }
        p = next;
    }
}

/* the calls running, as an error keeps them: its record, or undefined with no limit set */
static jv st_calls(js_vm *vm, jv upto) {
    uint32_t n = 0;
    if (!st_limit(vm, &n)) return JV_UNDEF;
    st_walk w = { n, 0, 0, 0 };
    if (upto == JV_HOLE) w.skip = 1;
    else if (jv_is_obj(upto)) { w.skip = 2; w.until = jv_idx(upto); }
    clear(vm->calls);
    st_sync(vm, &w);
    if (w.left && w.skip != 2) st_async(vm, &w);
    uint32_t count = (uint32_t)len(vm->calls), arr = js_array_new(vm, count);
    for (uint32_t i = 0; i < count; i++) vm->slots[vm->objs[arr].a + i] = vm->calls[i];
    uint32_t rec = js_obj_new(vm, JK_RECORD, 0);
    vm->objs[rec].a = arr;
    vm->objs[rec].x = JV_UNDEF;
    return jv_obj(rec);
}

void js_stack_capture(js_vm *vm, uint32_t o, jv upto) {
    jv st = st_calls(vm, upto);
    if (vm->objs[o].kind == JK_ERROR) vm->objs[o].x = st;
    else js_define(vm, o, vm->stack_key, st, JS_SHAPE_HIDDEN);
}

static uint32_t st_count(js_vm *vm, uint32_t arr) { return vm->objs[arr].b / ST_CALL; }
static st_call st_at(js_vm *vm, uint32_t arr, uint32_t i) {
    st_call c;
    uint32_t at = vm->objs[arr].a + ST_CALL * i;
    jv f = vm->slots[at + 1];
    uint64_t u = (uint64_t)jv_dbl(vm->slots[at + 2]);
    c.recv = vm->slots[at];
    c.callee = jv_is_obj(f) ? jv_idx(f) : 0;
    c.func = (uint32_t)u;
    c.fl = (uint32_t)(u >> 32);
    c.pc = (uint32_t)jv_dbl(vm->slots[at + 3]);
    return c;
}

/* ---- the names ---- */

/* a function's shared name, V8's: the one its code was made with (a native's its own) */
static uint32_t st_shared(js_vm *vm, uint32_t callee, uint32_t func) {
    if (!func) return callee && vm->objs[callee].kind == JK_NATIVE ? vm->objs[callee].c : 0;
    uint32_t fl = vm->funcs[func].flags;
    if (fl & (JF_STATICS | JF_BLOCK)) return js_str_ascii(vm, "<static_initializer>");
    if (fl & JF_FIELDS) return js_str_ascii(vm, "<instance_members_initializer>");
    return vm->funcs[func].name;
}

/* the name V8 infers for a function that has none: what is assigned, by its names, joined with dots (within a function
   whose name begins with a capital, a constructor's, after it) */
static uint32_t st_inferred(js_vm *vm, uint32_t func) {
    uint32_t at = func ? vm->funcs[func].infer : 0;
    if (!at) return 0;
    uint32_t n = vm->infer[at - 1], in = vm->infer[at], parts = 0;
    vector<uint16_t> t;
    if (in) {
        uint32_t nm = vm->funcs[in].name;
        uint16_t c = st_unit(vm, nm, 0);
        if (c && js_uni_lower(c) != c) { st_put_str(vm, nm, &t); parts++; }
    }
    for (uint32_t i = 0; i < n; i++) {
        if (parts++) push(t, (uint16_t)'.');
        st_put_str(vm, vm->infer[at + 1 + i], &t);
    }
    return st_string(vm, &t);
}

/* SharedFunctionInfo::DebugName: its name, else the one inferred */
static uint32_t st_shared_debug(js_vm *vm, uint32_t callee, uint32_t func) {
    uint32_t s = st_shared(vm, callee, func);
    return st_len(vm, s) ? s : st_inferred(vm, func);
}

/* JSFunction::GetDebugName: an own name that is a string (given it after, or a class's static name), else its code's */
static uint32_t st_debug_name(js_vm *vm, uint32_t callee, uint32_t func) {
    if (callee) {
        uint32_t e = js_shape_find(vm, vm->objs[callee].shape, A_NAME);
        if (e && !(vm->shapes[e].flags & JS_SHAPE_ACCESSOR)) {
            jv v = vm->slots[vm->objs[callee].slots + vm->shapes[e].slot];
            if (jv_is_str(v)) return jv_idx(v);
        }
        if (vm->host && (vm->objs[callee].flags & JO_FN_NONAME)) return 0;
    }
    return st_shared_debug(vm, callee, func);
}

/* the source of a call's code: its index plus one (0: a native's) */
static uint32_t st_script_of(js_vm *vm, st_call c) { return c.func ? st_script(vm, vm->funcs[c.func].start) : 0; }
static int st_is_eval(js_vm *vm, st_call c) {
    uint32_t si = st_script_of(vm, c);
    return si && (vm->scripts[si - 1].flags & JSC_EVAL) != 0;
}

/* a call's function's name (0: none) */
static uint32_t st_fn_name(js_vm *vm, st_call c) {
    if (c.fl & STF_COMB) return js_str_ascii(vm, (c.fl & STF_ALL) ? "all" : (c.fl & STF_SETTLED) ? "allSettled" : "any");
    uint32_t s = st_debug_name(vm, c.callee, c.func);
    if (!c.func && c.callee && vm->objs[c.callee].kind == JK_NATIVE && js_native_prefix(vm, c.callee)[0]) {
        /* a native V8 keeps a name for: "String.indexOf", "get DataView.prototype.byteLength" */
        vector<uint16_t> t;
        st_put(&t, js_native_prefix(vm, c.callee));
        for (uint32_t i = st_unit(vm, s, 3) == ' ' ? 4 : 0; i < st_len(vm, s); i++) push(t, st_unit(vm, s, i));
        return st_string(vm, &t);
    }
    if (st_len(vm, s)) return s;
    return st_is_eval(vm, c) ? js_str_ascii(vm, "eval") : 0;
}

/* a call with no receiver, or the global object's: V8's top level */
static int st_toplevel(js_vm *vm, st_call c) { return jv_is_nullish(c.recv) || c.recv == jv_obj(vm->global); }

/* a value's object, as ToObject's: a primitive's wrapper has nothing of its own, so its prototype (0: none) */
static uint32_t st_object(js_vm *vm, jv v) {
    if (jv_is_obj(v)) return jv_idx(v);
    if (jv_is_str(v)) return vm->string_proto;
    if (jv_is_sym(v)) return vm->symbol_proto;
    if (jv_is_big(v)) return vm->bigint_proto;
    if (jv_is_bool(v)) return vm->boolean_proto;
    return jv_is_num(v) ? vm->number_proto : 0;
}

/* whether o's property of the shape's entry e is the function, or an accessor of it */
static int st_holds(js_vm *vm, uint32_t o, uint32_t e, uint32_t fn) {
    jv v = vm->slots[vm->objs[o].slots + vm->shapes[e].slot];
    if (jv_is_lazy(v)) return 0;                /* (a member of the host's no one has read yet) */
    if (!(vm->shapes[e].flags & JS_SHAPE_ACCESSOR)) return v == jv_obj(fn);
    if (!jv_is_obj(v)) return 0;
    return vm->objs[jv_idx(v)].x == jv_obj(fn) || vm->objs[jv_idx(v)].a == fn;
}

/* the one enumerable name the receiver's objects have the function under (V8's InferMethodName): 0 for none, or two */
static uint32_t st_infer_method(js_vm *vm, uint32_t o, uint32_t fn) {
    uint32_t found = 0, ix = 0;
    for (uint32_t x = o, d = 0; x && d < JS_PROTO_MAX; x = vm->objs[x].proto, d++) {
        if (vm->objs[x].kind == JK_PROXY) break;
        for (uint32_t s = vm->objs[x].shape; s && vm->shapes[s].count; s = vm->shapes[s].parent) {
            uint32_t key = vm->shapes[s].atom;
            if ((vm->shapes[s].flags & JS_SHAPE_HIDDEN) || js_key_is_sym(key) || !st_holds(vm, x, s, fn) || js_atom_index(vm, key, &ix)) continue;
            if (found && found != key) return 0;
            found = key;
        }
    }
    return found;
}

/* V8's GetMethodName: the name the function was called by, a string (0: none) */
static uint32_t st_method(js_vm *vm, st_call c) {
    if (c.fl & STF_COMB) return st_fn_name(vm, c);
    if ((c.fl & STF_CTOR) || jv_is_nullish(c.recv)) return 0;
    uint32_t name = st_shared(vm, c.callee, c.func), o = st_object(vm, c.recv);
    if (c.func && (vm->funcs[c.func].flags & (JF_STATICS | JF_BLOCK))) return name;
    if (!c.callee) return 0;
    uint32_t n = st_len(vm, name);
    uint16_t c0 = st_unit(vm, name, 0);
    if (n >= 4 && (c0 == 'g' || c0 == 's') && st_unit(vm, name, 1) == 'e' && st_unit(vm, name, 2) == 't' && st_unit(vm, name, 3) == ' ')
        name = js_str_sub(vm, name, 4, n);
    else if (!n) {
        name = st_inferred(vm, c.func);
        n = st_len(vm, name);
        uint32_t i = n;
        while (i && st_unit(vm, name, i - 1) != '.') i--;
        name = i ? js_str_sub(vm, name, i, n) : name;
    }
    if (st_len(vm, name)) {
        uint32_t key = js_atom(vm, name);
        for (uint32_t x = o, d = 0; x && d < JS_PROTO_MAX; x = vm->objs[x].proto, d++) {
            if (vm->objs[x].kind == JK_PROXY) break;
            uint32_t e = js_shape_find(vm, vm->objs[x].shape, key);
            if (!e || vm->slots[vm->objs[x].slots + vm->shapes[e].slot] == JV_HOLE) continue;
            if (st_holds(vm, x, e, c.callee)) return name;
            break;
        }
    }
    return st_infer_method(vm, o, c.callee);
}

/* a constructor's name that says what it makes: neither empty nor Object (0 else) */
static uint32_t st_ctor_name(js_vm *vm, uint32_t callee, uint32_t func) {
    uint32_t s = st_shared_debug(vm, callee, func), n = st_len(vm, s);
    if (!n || (n == 6 && js_str_eq(vm, s, js_atom_ascii(vm, "Object")))) return 0;
    return s;
}
static uint32_t st_ctor_of(js_vm *vm, uint32_t proto) {
    uint32_t e = js_shape_find(vm, vm->objs[proto].shape, A_CONSTRUCTOR);
    if (!e || (vm->shapes[e].flags & JS_SHAPE_ACCESSOR)) return 0;
    jv v = vm->slots[vm->objs[proto].slots + vm->shapes[e].slot];
    if (jv_is_lazy(v)) v = js_host_make(vm, proto, e);
    if (!jv_is_obj(v)) return 0;
    uint32_t c = jv_idx(v);
    if (vm->objs[c].kind != JK_CLOSURE && vm->objs[c].kind != JK_NATIVE) return 0;
    return st_ctor_name(vm, c, vm->objs[c].kind == JK_CLOSURE ? vm->objs[c].a : 0);
}

/* the name of a built-in object's class by its kind: V8's class_name */
static const char *st_class(js_vm *vm, uint32_t o) {
    static const char *const typed[JTA_N] = { "Int8Array", "Uint8Array", "Uint8ClampedArray", "Int16Array", "Uint16Array",
        "Int32Array", "Uint32Array", "Float32Array", "Float64Array", "BigInt64Array", "BigUint64Array" };
    uint32_t weak = vm->objs[o].flags & JO_WEAK;
    switch (vm->objs[o].kind) {
    case JK_ARGUMENTS: return "Arguments";
    case JK_CLOSURE: case JK_NATIVE: case JK_BOUND: return "Function";
    case JK_ERROR: return "Error";
    case JK_ARRAY: return "Array";
    case JK_BOOLEAN: return "Boolean";
    case JK_NUMBER: return "Number";
    case JK_STRING: return "String";
    case JK_SYMBOL: return "Symbol";
    case JK_BIGINT: return "BigInt";
    case JK_DATE: return "Date";
    case JK_REGEXP: return "RegExp";
    case JK_MAP: if (weak) return "WeakMap"; return "Map";
    case JK_SET: if (weak) return "WeakSet"; return "Set";
    case JK_PROMISE: return "Promise";
    case JK_ARRAYBUFFER: return "ArrayBuffer";
    case JK_DATAVIEW: return "DataView";
    case JK_TYPEDARRAY: return typed[(((uint32_t)vm->objs[o].flags >> JO_TA_SHIFT) & 15u) % JTA_N];
    case JK_ITER: return "Array Iterator";
    }
    return "Object";
}
/* an iterator's constructor's (0: an array's, which goes by its prototype's Symbol.toStringTag) */
static const char *st_iter_class(uint32_t mode) {
    switch (mode) {
    case JI_HELPER: case JI_PROTOCOL: return "Iterator";
    case JI_STRING: return "StringIterator";
    case JI_REGEXP: return "RegExpStringIterator";
    case JI_MAP: case JI_MAP_KEYS: case JI_MAP_VALUES: return "MapIterator";
    case JI_SET: case JI_SET_ENTRIES: return "SetIterator";
    }
    return 0;
}

/* whether a built-in object (a function, a collection, a wrapper, a date, a promise, a buffer) was made by its kind's own
   constructor, as far as its prototypes tell: the nearest constructor up them is the engine's, or a class's that extends
   none, which Object.setPrototypeOf gave it (a function's: the last alone, an async one's constructor being another) */
static int st_own_made(js_vm *vm, uint32_t o, uint32_t k) {
    int fn = k == JK_CLOSURE || k == JK_NATIVE || k == JK_BOUND;
    if (!fn && k != JK_ARRAY && k != JK_BOOLEAN && k != JK_NUMBER && k != JK_STRING && k != JK_SYMBOL && k != JK_BIGINT && k != JK_DATE &&
        k != JK_REGEXP && k != JK_MAP && k != JK_SET && k != JK_PROMISE && k != JK_ARRAYBUFFER && k != JK_DATAVIEW && k != JK_TYPEDARRAY) return 0;
    if (js_is_prototype(vm, o) || !vm->objs[o].proto) return 0;
    jv c = js_data_prop(vm, vm->objs[o].proto, A_CONSTRUCTOR);
    if (!jv_is_obj(c)) return 0;
    if (vm->objs[jv_idx(c)].kind == JK_NATIVE) return !fn;
    return vm->objs[jv_idx(c)].kind == JK_CLOSURE && (vm->objs[jv_idx(c)].flags & (JO_CLASS_CTOR | JO_DERIVED)) == JO_CLASS_CTOR;
}

/* V8's GetConstructorName of an object: its constructor's, when new made it by that very one; else, up its prototypes,
   an own Symbol.toStringTag or (past the object) an own constructor; else its class */
uint32_t js_constructor_name(js_vm *vm, jv recv) {
    uint32_t o = jv_is_obj(recv) ? jv_idx(recv) : 0, first = o ? o : st_object(vm, recv);
    uint32_t k = o ? vm->objs[o].kind : JK_FREE, s = 0;
    if (o && !js_is_prototype(vm, o)) {
        if (k == JK_PLAIN && vm->objs[o].b) s = st_ctor_name(vm, 0, vm->objs[o].b - 1);
        else if ((k == JK_GENERATOR || k == JK_ASYNCGEN) && jv_is_obj(vm->objs[o].x)) s = st_ctor_name(vm, 0, vm->objs[jv_idx(vm->objs[o].x)].a);
        else if (k == JK_INTL && vm->objs[o].proto && vm->objs[o].proto == vm->intl_protos[vm->objs[o].a & 15]) s = st_ctor_of(vm, vm->objs[o].proto);
        if (s) return s;
    }
    if (k == JK_HOST) {
        /* a host's object: its interface */
        jv t = js_get(vm, recv, JS_SYM_KEY | JSYM_TO_STRING_TAG);
        if (vm->throwing) { vm->throwing = 0; vm->exception = JV_UNDEF; t = JV_UNDEF; }
        if (jv_is_str(t) && st_len(vm, jv_idx(t))) return jv_idx(t);
    }
    if (k == JK_ITER) {
        uint32_t mode = vm->objs[o].c;
        if (mode == JI_ENTRIES && vm->objs[vm->objs[o].a].kind == JK_MAP) mode = JI_MAP;
        const char *itn = st_iter_class(mode);
        if (itn) return js_str_ascii(vm, itn);
    }
    /* a built-in object its own constructor made: that one's name, whatever its toStringTag and the prototype it has now */
    if (k == JK_ERROR && !vm->objs[o].c) {
        uint32_t p = vm->objs[o].b;
        if (p == vm->error_proto || p == vm->type_error_proto || p == vm->range_error_proto || p == vm->syntax_error_proto ||
            p == vm->reference_error_proto || p == vm->eval_error_proto || p == vm->uri_error_proto || p == vm->aggregate_error_proto) {
            s = st_ctor_of(vm, p);
            if (s) return s;
        }
    } else if (o && st_own_made(vm, o, k)) return js_str_ascii(vm, st_class(vm, o));
    if (o && (o == vm->number_proto || o == vm->string_proto || o == vm->boolean_proto))
        return js_str_ascii(vm, o == vm->number_proto ? "Number" : o == vm->string_proto ? "String" : "Boolean");
    for (uint32_t x = first, d = 0; x && d < JS_PROTO_MAX; x = vm->objs[x].proto, d++) {
        if (vm->objs[x].kind == JK_PROXY) break;
        uint32_t e = js_shape_find(vm, vm->objs[x].shape, JS_SYM_KEY | JSYM_TO_STRING_TAG);
        if (e && !(vm->shapes[e].flags & JS_SHAPE_ACCESSOR)) {
            jv t = vm->slots[vm->objs[x].slots + vm->shapes[e].slot];
            if (jv_is_lazy(t)) t = js_host_make(vm, x, e);
            if (jv_is_str(t)) return jv_idx(t);
        }
        if (x == o) continue;
        s = st_ctor_of(vm, x);
        if (s) return s;
    }
    if (!o) return js_str_ascii(vm, "Object");
    return js_str_ascii(vm, st_class(vm, o));
}

/* V8's GetTypeName: what the receiver is called (0: a top-level call's, a constructor's) */
static uint32_t st_type(js_vm *vm, st_call c) {
    if ((c.fl & STF_CTOR) || st_toplevel(vm, c)) return 0;
    if (c.fl & STF_COMB) return js_str_ascii(vm, "Promise");
    if (jv_is_obj(c.recv)) {
        uint32_t o = jv_idx(c.recv), k = vm->objs[o].kind;
        if (k == JK_PROXY) return js_str_ascii(vm, "Proxy");
        if (vm->host && (k == JK_CLOSURE || k == JK_NATIVE)) {
            uint32_t s = st_debug_name(vm, o, k == JK_CLOSURE ? vm->objs[o].a : 0);
            if (st_len(vm, s)) return s;
        }
    }
    return js_constructor_name(vm, c.recv);
}

/* ---- a call written ---- */

/* a \\uXXXX or \\u{X} written in a name at i: its character, *i past it (0: none) */
static uint32_t st_escape(js_vm *vm, uint32_t s, uint32_t *i) {
    uint32_t n = st_len(vm, s), k = *i + 2, cp = 0, d = 0;
    if (k >= n || st_unit(vm, s, *i + 1) != 'u') return 0;
    int brace = st_unit(vm, s, k) == '{';
    for (k += (uint32_t)brace; k < n && (brace || d < 4); k++, d++) {
        uint16_t c = st_unit(vm, s, k);
        if (brace && c == '}') break;
        uint32_t h = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10u : c >= 'A' && c <= 'F' ? c - 'A' + 10u : 99;
        if (h > 15 || cp > 0x10FFFF) return 0;
        cp = cp << 4 | h;
    }
    if (d < (brace ? 1u : 4u) || (brace && k >= n)) return 0;
    *i = brace ? k : k - 1;
    return cp;
}
/* String::IsIdentifier: by its UTF-16 units, ASCII's and Unicode's of the first plane, and the escapes written in it */
static int st_identifier(js_vm *vm, uint32_t s) {
    uint32_t n = st_len(vm, s);
    for (uint32_t at = 0; at < n; at++) {
        uint32_t c = st_unit(vm, s, at), i = at;
        if (c == '\\') { c = st_escape(vm, s, &at); if (!c) return 0; }
        int alpha = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '$' || c == '_';
        if (c < 128) { if (!alpha && !(i && c >= '0' && c <= '9')) return 0; }
        else if (i ? !js_uni_id_part(c) : !js_uni_id_start(c)) return 0;
    }
    return n > 0;
}

/* whether a function's name ends with its method's, all of it or after a dot or a space ("get x") */
static int st_ends_with(js_vm *vm, uint32_t name, uint32_t method) {
    uint32_t n = st_len(vm, name), m = st_len(vm, method);
    if (m > n) return 0;
    for (uint32_t i = 0; i < m; i++) if (st_unit(vm, name, n - m + i) != st_unit(vm, method, i)) return 0;
    uint16_t before = m < n ? st_unit(vm, name, n - m - 1) : '.';
    return before == '.' || before == ' ';
}

static void st_put_method(js_vm *vm, st_call c, vector<uint16_t> *out) {
    uint32_t type = st_type(vm, c), method = st_method(vm, c), name = st_fn_name(vm, c);
    if (!vm->host && jv_is_obj(c.recv) && (vm->objs[jv_idx(c.recv)].flags & JO_CLASS_CTOR)) {
        /* node 22 writes a class by its name, though its getTypeName is Function */
        uint32_t s = st_debug_name(vm, jv_idx(c.recv), vm->objs[jv_idx(c.recv)].a);
        if (st_len(vm, s)) type = s;
    }
    if (st_len(vm, name)) {
        if (st_len(vm, type) && st_identifier(vm, name) && !js_str_eq(vm, name, type)) { st_put_str(vm, type, out); st_put(out, "."); }
        st_put_str(vm, name, out);
        if (st_len(vm, method) && !st_ends_with(vm, name, method)) { st_put(out, " [as "); st_put_str(vm, method, out); st_put(out, "]"); }
        return;
    }
    if (st_len(vm, type)) { st_put_str(vm, type, out); st_put(out, "."); }
    if (st_len(vm, method)) st_put_str(vm, method, out);
    else st_put(out, "<anonymous>");
}

/* an eval's origin: its sourceURL comment's name, else "eval at", the function that called it and that one's place (an
   eval's within an eval's) */
static void st_put_origin(js_vm *vm, uint32_t si, int depth, vector<uint16_t> *out) {
    js_script s = vm->scripts[si - 1];
    if (s.nurl) { st_put_name(vm, s.url, s.nurl, out); return; }
    st_put(out, "eval at ");
    if (!s.efunc) { st_put(out, "<anonymous>"); return; }
    uint32_t name = st_shared_debug(vm, 0, s.efunc - 1);
    if (st_len(vm, name)) st_put_str(vm, name, out);
    else st_put(out, "<anonymous>");
    st_place p = st_place_at(vm, st_pc_place(vm, s.efunc - 1, s.epc), 0);
    if (!p.script) return;
    js_script e = vm->scripts[p.script - 1];
    st_put(out, " (");
    if ((e.flags & JSC_EVAL) && depth < 200) st_put_origin(vm, p.script, depth + 1, out);
    else if (e.nname) {
        st_put_name(vm, e.name, e.nname, out);
        st_put(out, ":");
        st_put_num(p.line, out);
        st_put(out, ":");
        st_put_num(p.col, out);
    } else st_put(out, "unknown source");
    st_put(out, ")");
}

static st_place st_call_place(js_vm *vm, st_call c) {
    st_place none = { 0, 0, 0, 0 };
    if (!c.func) return none;
    return st_place_at(vm, st_pc_place(vm, c.func, c.pc), 1);
}

static void st_put_location(js_vm *vm, st_call c, vector<uint16_t> *out) {
    st_place p = st_call_place(vm, c);
    if (!p.script) { st_put(out, "<anonymous>"); return; }
    js_script s = vm->scripts[p.script - 1];
    if (s.nurl) st_put_name(vm, s.url, s.nurl, out);
    else if (s.flags & JSC_EVAL) { st_put_origin(vm, p.script, 0, out); st_put(out, ", <anonymous>"); }
    else if (s.nname) st_put_name(vm, s.name, s.nname, out);
    else st_put(out, "<anonymous>");
    st_put(out, ":");
    st_put_num(p.line, out);
    st_put(out, ":");
    st_put_num(p.col, out);
}

/* V8's SerializeJSStackFrame: "Foo.bar [as baz] (url:line:col)" */
static void st_put_call(js_vm *vm, st_call c, vector<uint16_t> *out) {
    if (c.fl & STF_ASYNC) st_put(out, "async ");
    if (c.fl & STF_COMB) {
        st_put(out, "Promise.");
        st_put_str(vm, st_fn_name(vm, c), out);
        st_put(out, " (index ");
        st_put_num(c.pc, out);
        st_put(out, ")");
        return;
    }
    if (!(c.fl & STF_CTOR) && !st_toplevel(vm, c)) st_put_method(vm, c, out);
    else {
        uint32_t name = st_fn_name(vm, c);
        if (c.fl & STF_CTOR) st_put(out, "new ");
        if (st_len(vm, name)) st_put_str(vm, name, out);
        else if (c.fl & STF_CTOR) st_put(out, "<anonymous>");
        else { st_put_location(vm, c, out); return; }
    }
    st_put(out, " (");
    st_put_location(vm, c, out);
    st_put(out, ")");
}

/* ---- a stack written ---- */

/* a property as the header has it: its string, fallback when undefined; 0 thrown */
static uint32_t st_header_part(js_vm *vm, uint32_t o, uint32_t key, const char *fallback) {
    jv v = js_get(vm, jv_obj(o), key);
    if (vm->throwing) return 0;
    if (v == JV_UNDEF) return js_str_ascii(vm, fallback);
    return js_to_string(vm, v);
}

/* the header, Error.prototype.toString's text ("TypeError: x is not a function"): an error's message in a page the one it
   was made with. 0 when reading it threw */
static int st_header(js_vm *vm, uint32_t o, vector<uint16_t> *out) {
    uint32_t name = st_header_part(vm, o, A_NAME, "Error");
    if (vm->throwing) return 0;
    uint32_t msg = vm->host && vm->objs[o].kind == JK_ERROR ? vm->objs[o].a : st_header_part(vm, o, A_MESSAGE, "");
    if (vm->throwing) return 0;
    st_put_str(vm, name, out);
    if (st_len(vm, name) && st_len(vm, msg)) st_put(out, ": ");
    st_put_str(vm, msg, out);
    return 1;
}

/* the whole text: a header that throws passed on as node does (its own prepareStackTrace writes it), written
   "<error: ...>" as V8 does (inner: within Error.prepareStackTrace, V8's own writer in node too) */
static jv st_default_text(js_vm *vm, uint32_t o, uint32_t arr, int inner) {
    vector<uint16_t> t;
    if (!st_header(vm, o, &t)) {
        if (!vm->host && !inner) return JV_HOLE;
        jv e = vm->exception;
        vm->throwing = 0;
        vm->exception = JV_UNDEF;
        clear(t);
        st_put(&t, "<error");
        uint32_t s = jv_is_obj(e) ? 0 : js_to_string(vm, e);
        if (jv_is_obj(e)) {
            vector<uint16_t> et;
            if (st_header(vm, jv_idx(e), &et)) s = st_string(vm, &et);
        }
        if (vm->throwing) { vm->throwing = 0; vm->exception = JV_UNDEF; s = 0; }
        if (s) { st_put(&t, ": "); st_put_str(vm, s, &t); }
        st_put(&t, ">");
    }
    uint32_t n = st_count(vm, arr);
    for (uint32_t i = 0; i < n; i++) {
        st_put(&t, "\n    at ");
        st_put_call(vm, st_at(vm, arr, i), &t);
    }
    return jv_str(st_string(vm, &t));
}

/* the stack read for the first time: Error.prepareStackTrace's answer when it is a function, else V8's text. JV_HOLE
   when it threw */
static jv st_format(js_vm *vm, uint32_t o, uint32_t arr) {
    if (vm->stack_busy || !vm->error_ctor) return st_default_text(vm, o, arr, 1);
    jv f = js_get(vm, jv_obj(vm->error_ctor), A_PREPARESTACKTRACE);
    /* (node reads it once more, when a getter's) */
    uint32_t fl = 0;
    jv pv = JV_UNDEF;
    if (!vm->throwing && !vm->host && js_get_own(vm, vm->error_ctor, A_PREPARESTACKTRACE, &pv, &fl) && (fl & JS_SHAPE_ACCESSOR))
        f = js_get(vm, jv_obj(vm->error_ctor), A_PREPARESTACKTRACE);
    if (vm->throwing) return JV_HOLE;
    if (!js_is_callable(vm, f) || f == jv_obj(vm->stack_prepare)) return st_default_text(vm, o, arr, 0);
    uint32_t n = st_count(vm, arr), sites = js_array_new(vm, n);
    for (uint32_t i = 0; i < n; i++) {
        uint32_t c = js_obj_new(vm, JK_CALLSITE, vm->callsite_proto);
        vm->objs[c].a = arr;
        vm->objs[c].b = i;
        vm->slots[vm->objs[sites].a + i] = jv_obj(c);
    }
    jv av[2] = { jv_obj(o), jv_obj(sites) };
    vm->stack_busy++;
    jv r = js_call(vm, f, jv_obj(vm->error_ctor), av, 2);
    vm->stack_busy--;
    return vm->throwing ? JV_HOLE : r;
}

/* the object whose stack a receiver's is, and what it holds of it: the receiver itself, or in node the first of its
   prototypes to have one (0: none) */
static uint32_t st_holder(js_vm *vm, jv v, jv *st) {
    *st = JV_UNDEF;
    for (uint32_t o = jv_is_obj(v) ? jv_idx(v) : 0, d = 0; o && d < JS_PROTO_MAX; o = vm->objs[o].proto, d++) {
        if (vm->objs[o].kind == JK_PROXY) return 0;
        if (vm->objs[o].kind == JK_ERROR) { *st = vm->objs[o].x; return o; }
        uint32_t fl = 0;
        if (js_get_own(vm, o, vm->stack_key, st, &fl)) return o;
        if (vm->host) return 0;
    }
    return 0;
}
/* the record a stack is: its calls, and in x what it was read as or set to, once it was (the first bit of b); its other
   bits and c the place of a text's own error (js_error_at). 0: none */
static uint32_t st_record(js_vm *vm, jv st) { return jv_is_obj(st) && vm->objs[jv_idx(st)].kind == JK_RECORD ? jv_idx(st) : 0; }
static void st_hold(js_vm *vm, uint32_t o, jv v) {
    jv st = vm->objs[o].x;
    uint32_t fl = 0;
    if (vm->objs[o].kind != JK_ERROR && !js_get_own(vm, o, vm->stack_key, &st, &fl)) st = JV_UNDEF;
    uint32_t r = st_record(vm, st);
    if (r) { vm->objs[r].x = v; vm->objs[r].b |= 1; }
    else if (vm->objs[o].kind == JK_ERROR) vm->objs[o].x = v;
    else js_define(vm, o, vm->stack_key, v, JS_SHAPE_HIDDEN);
}

static jv st_get(js_vm *vm, jv thisv) {
    jv st;
    uint32_t o = st_holder(vm, thisv, &st), rec = o ? st_record(vm, st) : 0;
    if (!rec) return o ? st : JV_UNDEF;
    if (vm->objs[rec].b & 1) return vm->objs[rec].x;
    jv r = st_format(vm, o, vm->objs[rec].a);
    if (vm->throwing) return JV_HOLE;
    st_hold(vm, o, r);
    return r;
}

/* an error's calls written, without Error.prepareStackTrace: what the console of a page shows (src/script/) */
int js_stack_text(js_vm *vm, jv e, vector<char> *out) {
    jv st;
    uint32_t o = st_holder(vm, e, &st);
    if (!o) return 0;
    uint32_t rec = st_record(vm, st);
    if (rec) st = vm->objs[rec].b & 1 ? vm->objs[rec].x : st_default_text(vm, o, vm->objs[rec].a, 1);
    if (!jv_is_str(st)) return 0;
    js_str_to_utf8(vm, jv_idx(st), out);
    return 1;
}

/* ---- the places a page is told ---- (src/script/errors.c) */

static void st_source(js_vm *vm, js_script s, vector<char> *name) {
    clear(*name);
    if (s.nurl) append_range(*name, data(vm->names) + s.url, s.nurl);
    else if (!(s.flags & JSC_EVAL) && s.nname) append_range(*name, data(vm->names) + s.name, s.nname);
}
static int st_told(js_vm *vm, st_place p, vector<char> *name, uint32_t *line, uint32_t *col) {
    if (!p.script) return 0;
    st_source(vm, vm->scripts[p.script - 1], name);
    *line = p.line;
    *col = p.col;
    return 1;
}
/* a place of an error's own: in its record, the name (none: not there) a property of it */
void js_error_at(js_vm *vm, uint32_t e, uint32_t name, uint32_t line, uint32_t col) {
    uint32_t rec = st_record(vm, vm->objs[e].x);
    if (!rec) return;
    vm->objs[rec].c = line;
    vm->objs[rec].b |= col << 1;
    if (name) js_define(vm, rec, A_NAME, jv_str(name), 0);
}
void js_error_in(js_vm *vm, uint32_t e, uint32_t at) {
    vector<char> name;
    uint32_t line, col;
    if (st_told(vm, st_place_at(vm, at, 1), &name, &line, &col)) js_error_at(vm, e, js_str_utf8(vm, data(name), len(name)), line, col);
}
int js_error_place(js_vm *vm, jv e, int how, vector<char> *name, uint32_t *line, uint32_t *col) {
    jv st;
    uint32_t o = st_holder(vm, e, &st), rec = o ? st_record(vm, st) : 0;
    if (rec && vm->objs[rec].c) {
        jv nv;
        uint32_t fl = 0;
        clear(*name);
        if (js_get_own(vm, rec, A_NAME, &nv, &fl)) js_str_to_utf8(vm, jv_idx(nv), name);
        *line = vm->objs[rec].c;
        *col = vm->objs[rec].b >> 1;
        return JS_AT_TEXT;
    }
    uint32_t arr = rec ? vm->objs[rec].a : 0, n = arr ? st_count(vm, arr) : 0;
    for (uint32_t i = 0; i < n; i++) if (st_told(vm, st_call_place(vm, st_at(vm, arr, i)), name, line, col)) return JS_AT_CALL;
    uint32_t func = how == 2 ? 0 : vm->threw_func, pc = vm->threw_pc;
    if (how == 1) {
        func = vm->nframes ? vm->frames[vm->nframes - 1].func + 1 : 0;
        if (func) pc = vm->frames[vm->nframes - 1].pc;
    }
    return func && st_told(vm, st_place_at(vm, st_pc_place(vm, func - 1, pc & ~JS_PC_NATIVE), 1), name, line, col) ? JS_AT_THROW : JS_NOWHERE;
}
void js_syntax_place(js_vm *vm, vector<char> *name, uint32_t *line, uint32_t *col) {
    js_script s = vm->err_src;
    st_source(vm, s, name);
    *line = vm->err_line + s.line;
    *col = vm->err_col + (vm->err_line == 1 ? s.col : 0);
}

/* ---- Error's functions and CallSite's ---- */

/* a string property of an error as the console reads it: 0 for any other value, or a getter that throws */
static uint32_t st_plain(js_vm *vm, jv e, uint32_t key) {
    jv v = js_get(vm, e, key);
    if (vm->throwing == 1) { vm->throwing = 0; vm->exception = JV_UNDEF; v = JV_UNDEF; }
    return jv_is_str(v) && vm->strs[jv_idx(v)].len ? jv_idx(v) : 0;
}

/* V8's inspector (its value-mirror.cc, descriptionForError, as Chromium 159 answers): the error's name, or its class's when
   it has none of its own ("Error"), its message as it is now, then its stack from the first line of a call on */
int js_error_describe(js_vm *vm, jv e, vector<char> *out) {
    if (!jv_is_obj(e) || vm->objs[jv_idx(e)].kind != JK_ERROR) return 0;
    int was = vm->throwing;
    jv saved = vm->exception;
    vm->throwing = 0;
    uint32_t name = st_plain(vm, e, A_NAME);
    if (!name || js_str_eq(vm, name, js_str_ascii(vm, "Error"))) name = js_constructor_name(vm, e);
    js_str_to_utf8(vm, name, out);
    uint32_t msg = st_plain(vm, e, A_MESSAGE);
    if (msg) { append_range(*out, ": ", 2); js_str_to_utf8(vm, msg, out); }
    uint32_t st = st_plain(vm, e, js_atom_ascii(vm, "stack"));
    if (st) {
        vector<char> t;
        js_str_to_utf8(vm, st, &t);
        size_t i = 0;
        while (i + 8 <= len(t) && memcmp(data(t) + i, "\n    at ", 8) != 0) i++;
        if (i + 8 <= len(t)) append_range(*out, data(t) + i, len(t) - i);
    }
    if (vm->throwing != 2) { vm->throwing = was; vm->exception = saved; }
    return 1;
}

/* a collection's count, which the inspector writes after its class's name: an array's, a typed array's and an arguments
   object's length, a map's and a set's size, a buffer's and a DataView's bytes */
static int st_counted(js_vm *vm, uint32_t o, uint32_t *n) {
    uint32_t k = vm->objs[o].kind;
    *n = vm->objs[k == JK_ARGUMENTS ? vm->objs[o].a : o].b;
    return k == JK_ARRAY || k == JK_ARGUMENTS || k == JK_MAP || k == JK_SET || k == JK_TYPEDARRAY || k == JK_ARRAYBUFFER || k == JK_DATAVIEW;
}

/* what a page's console says of a value nothing caught: an error's description; a function's or a regular expression's text,
   another object by its class, a collection with its count, a proxy by its target's class; a primitive its string, -0 and a
   BigInt's n told */
void js_uncaught_text(js_vm *vm, jv e, vector<char> *out) {
    char b[48];
    if (js_error_describe(vm, e, out)) return;
    if (jv_is_num(e) && jv_dbl(e) == 0 && signbit(jv_dbl(e))) { append_range(*out, "-0", 2); return; }
    if (jv_is_big(e)) { js_error_text(vm, e, out); push(*out, 'n'); return; }
    if (jv_is_sym(e)) { js_str_to_utf8(vm, js_sym_text(vm, jv_idx(e)), out); return; }
    uint32_t o = jv_is_obj(e) ? jv_idx(e) : 0, k = o ? vm->objs[o].kind : JK_FREE, n = 0;
    if (k == JK_PROXY) {
        append_range(*out, "Proxy", 5);
        if (!vm->objs[o].b) return;             /* revoked */
        push(*out, '(');
        js_str_to_utf8(vm, js_constructor_name(vm, jv_obj(vm->objs[o].a)), out);
        push(*out, ')');
        return;
    }
    if (js_is_callable(vm, e)) { js_value_text(vm, e, out); return; }
    if (!o || k == JK_REGEXP || k == JK_DATE) { js_error_text(vm, e, out); return; }
    js_str_to_utf8(vm, js_constructor_name(vm, e), out);
    if (!(vm->objs[o].flags & JO_WEAK) && st_counted(vm, o, &n)) { snprintf(b, sizeof b, "(%u)", n); append_range(*out, b, strlen(b)); }
}

static jv st_capture(js_vm *vm, uint32_t args, uint32_t argc) {
    jv ov = js_arg(vm, args, argc, 0), f = js_arg(vm, args, argc, 1);
    if (!jv_is_obj(ov) || vm->objs[jv_idx(ov)].kind == JK_PROXY) return js_throw_msg(vm, vm->type_error_proto, "invalid_argument");
    uint32_t o = jv_idx(ov), k = jv_is_obj(f) ? vm->objs[jv_idx(f)].kind : JK_FREE;
    if (!js_define_pair(vm, o, A_STACK, vm->stack_acc)) return JV_HOLE;
    js_stack_capture(vm, o, k == JK_CLOSURE || k == JK_NATIVE ? f : JV_HOLE);
    return JV_UNDEF;
}

/* node's own Error.prepareStackTrace, called by a script: the error's header, the trace's items written each on a line */
static jv st_prepare(js_vm *vm, uint32_t args, uint32_t argc) {
    jv e = js_arg(vm, args, argc, 0), tr = js_arg(vm, args, argc, 1);
    if (!jv_is_obj(e)) return js_throw_msg(vm, vm->type_error_proto, "Error.prototype.toString requires that 'this' be a Object");
    vector<uint16_t> t;
    if (!st_header(vm, jv_idx(e), &t)) return JV_HOLE;
    jv nv = js_get(vm, tr, A_LENGTH);
    double n = vm->throwing ? 0 : js_to_number(vm, nv);
    for (uint32_t i = 0; i < n && !vm->throwing; i++) {
        jv x = js_get_value(vm, tr, jv_num(i));
        if (vm->throwing) break;
        st_put(&t, "\n    at ");
        if (!jv_is_nullish(x)) st_put_str(vm, js_to_string(vm, x), &t);
    }
    if (vm->throwing) return JV_HOLE;
    return jv_str(st_string(vm, &t));
}

/* the SHA-256 of a source, as hex (its UTF-8 text) */
static jv st_hash(js_vm *vm, uint32_t si) {
    if (!si) return jv_str(A_EMPTY);
    js_script s = vm->scripts[si - 1];
    vector<uint8_t> t;
    for (uint32_t i = 0; i < s.len; i++) push(t, (uint8_t)vm->src[s.src + i]);
    uint8_t h[32];
    net_sha256(data(t), len(t), h);
    char b[65];
    for (int i = 0; i < 32; i++) snprintf(b + 2 * i, 3, "%02x", h[i]);
    return jv_str(js_str_ascii(vm, b));
}

/* whether V8 gives a call's function and receiver away: not once strict code, or a native, was met on the way down */
static int st_strict(js_vm *vm, uint32_t arr, uint32_t i) {
    for (uint32_t k = 0; k <= i; k++) {
        st_call c = st_at(vm, arr, k);
        if ((c.fl & STF_COMB) ? 0 : !c.func || (vm->funcs[c.func].flags & JF_STRICT) != 0) return 1;
    }
    return 0;
}

static jv st_name_value(js_vm *vm, uint32_t s) { return st_len(vm, s) ? jv_str(s) : JV_NULL; }
static jv st_line_value(uint32_t n) { return n ? jv_num(n) : JV_NULL; }

static jv st_this(js_vm *vm, uint32_t arr, uint32_t i, st_call c) {
    if (st_strict(vm, arr, i)) return JV_UNDEF;
    /* (a sloppy function's this: undefined the global object) */
    return jv_is_nullish(c.recv) ? jv_obj(vm->global) : c.recv;
}

static jv st_function(js_vm *vm, uint32_t arr, uint32_t i, st_call c) {
    if (c.fl & STF_COMB) return js_data_prop(vm, vm->promise_ctor, js_atom(vm, st_fn_name(vm, c)));
    if (st_strict(vm, arr, i) || !c.callee || (vm->funcs[c.func].flags & JF_TOPLEVEL)) return JV_UNDEF;
    return jv_obj(c.callee);
}

/* the source's name: its own (own: getFileName's), or its sourceURL comment's first; an eval's undefined, a native's null */
static jv st_source_name(js_vm *vm, uint32_t si, int plain) {
    if (!si) return JV_NULL;
    js_script s = vm->scripts[si - 1];
    vector<uint16_t> t;
    if (s.nurl && !plain) st_put_name(vm, s.url, s.nurl, &t);
    else if (s.nname) st_put_name(vm, s.name, s.nname, &t);
    else return JV_UNDEF;
    return jv_str(st_string(vm, &t));
}

/* where a function's text begins (V8's function token: "function", a method's key, "get"), a program's its start. A
   written constructor's text is its class's: its own begins at the word before its parenthesis */
static uint32_t st_token(js_vm *vm, uint32_t func) {
    js_func f = vm->funcs[func];
    if (!f.src_len || (f.flags & JF_TOPLEVEL)) return f.start;
    if (!(f.flags & JF_CLASS_CTOR) || f.start <= f.src_off + 11) return f.src_off;
    uint32_t p = f.start;
    while (p > f.src_off && vm->src[p - 1] != 'r') p--;
    if (p < f.src_off + 11 || memcmp(data(vm->src) + p - 11, "constructor", 11) != 0) return f.src_off;
    p -= 11;
    return p > f.src_off && (vm->src[p - 1] == '"' || vm->src[p - 1] == '\'') ? p - 1 : p;
}

static jv st_site(js_vm *vm, uint32_t which, uint32_t arr, uint32_t i) {
    st_call c = st_at(vm, arr, i);
    uint32_t si = st_script_of(vm, c);
    switch (which) {
    case JST_CS_THIS: return st_this(vm, arr, i, c);
    case JST_CS_TYPE: return st_name_value(vm, st_type(vm, c));
    case JST_CS_FUNCTION: return st_function(vm, arr, i, c);
    case JST_CS_FNAME: return st_name_value(vm, st_fn_name(vm, c));
    case JST_CS_METHOD: return st_name_value(vm, st_method(vm, c));
    case JST_CS_FILE: return st_source_name(vm, si, 1);
    case JST_CS_URL: return st_source_name(vm, si, 0);
    case JST_CS_LINE: return st_line_value(st_call_place(vm, c).line);
    case JST_CS_COLUMN: return st_line_value(st_call_place(vm, c).col);
    case JST_CS_ENCLINE: return si ? st_line_value(st_place_at(vm, st_token(vm, c.func), 1).line) : JV_NULL;
    case JST_CS_ENCCOLUMN: return si ? st_line_value(st_place_at(vm, st_token(vm, c.func), 1).col) : JV_NULL;
    case JST_CS_POSITION: return jv_num((c.fl & STF_COMB) ? c.pc : st_call_place(vm, c).unit);
    case JST_CS_ORIGIN: {
        if (!st_is_eval(vm, c)) return JV_UNDEF;
        vector<uint16_t> t;
        st_put_origin(vm, si, 0, &t);
        return jv_str(st_string(vm, &t));
    }
    case JST_CS_HASH: return st_hash(vm, si);
    case JST_CS_TOPLEVEL: return jv_bool(!(c.fl & STF_CTOR) ? st_toplevel(vm, c) : !c.func);
    case JST_CS_EVAL: return jv_bool(st_is_eval(vm, c));
    case JST_CS_NATIVE: return JV_FALSE;
    case JST_CS_CTOR: return jv_bool((c.fl & STF_CTOR) != 0);
    case JST_CS_ASYNC: return jv_bool((c.fl & STF_ASYNC) != 0);
    case JST_CS_ALL: return jv_bool((c.fl & STF_ALL) != 0);
    case JST_CS_INDEX: return (c.fl & STF_COMB) ? jv_num(c.pc) : JV_NULL;
    case JST_CS_TOSTRING: {
        vector<uint16_t> t;
        st_put_call(vm, c, &t);
        return jv_str(st_string(vm, &t));
    }
    }
    return JV_UNDEF;
}

/* CallSite.prototype's methods, in V8's order */
static const char *const st_site_names[] = { "getColumnNumber", "getEnclosingColumnNumber", "getEnclosingLineNumber", "getEvalOrigin",
    "getFileName", "getFunction", "getFunctionName", "getLineNumber", "getMethodName", "getPosition", "getPromiseIndex",
    "getScriptNameOrSourceURL", "getScriptHash", "getThis", "getTypeName", "isAsync", "isConstructor", "isEval", "isNative",
    "isPromiseAll", "isToplevel", "toString" };
static const uint32_t st_site_ids[] = { JST_CS_COLUMN, JST_CS_ENCCOLUMN, JST_CS_ENCLINE, JST_CS_ORIGIN,
    JST_CS_FILE, JST_CS_FUNCTION, JST_CS_FNAME, JST_CS_LINE, JST_CS_METHOD, JST_CS_POSITION, JST_CS_INDEX,
    JST_CS_URL, JST_CS_HASH, JST_CS_THIS, JST_CS_TYPE, JST_CS_ASYNC, JST_CS_CTOR, JST_CS_EVAL, JST_CS_NATIVE,
    JST_CS_ALL, JST_CS_TOPLEVEL, JST_CS_TOSTRING };
#define ST_SITE_N 22

jv js_stack_native(js_vm *vm, uint32_t which, jv callee, jv thisv, uint32_t args, uint32_t argc, jv newt) {
    (void)newt;
    if (which == JST_GET) return st_get(vm, thisv);
    if (which == JST_SET) {
        jv st;
        uint32_t o = st_holder(vm, thisv, &st);
        if (o) st_hold(vm, o, js_arg(vm, args, argc, 0));
        return JV_UNDEF;
    }
    if (which == JST_CAPTURE) return st_capture(vm, args, argc);
    if (which == JST_PREPARE) return st_prepare(vm, args, argc);
    if (which == JST_CALLSITE) return js_throw_msg(vm, vm->type_error_proto, "Illegal constructor");
    if (!jv_is_obj(thisv) || vm->objs[jv_idx(thisv)].kind != JK_CALLSITE) {
        uint32_t name = jv_is_obj(callee) ? vm->objs[jv_idx(callee)].c : A_EMPTY;
        uint32_t m = js_str_concat(vm, js_str_ascii(vm, "CallSite method "), js_str_concat(vm, name, js_str_ascii(vm, " expects CallSite as receiver")));
        return js_throw(vm, jv_obj(js_error_new(vm, vm->type_error_proto, m)));
    }
    uint32_t s = jv_idx(thisv);
    return st_site(vm, which, vm->objs[s].a, vm->objs[s].b);
}

void js_stack_init(js_vm *vm, uint32_t first) {
    /* the one accessor every error has: V8's two functions with no name */
    uint32_t g = js_native_new(vm, first + JST_GET, A_EMPTY, 0), s = js_native_new(vm, first + JST_SET, A_EMPTY, 1);
    uint32_t acc = js_obj_new(vm, JK_ACCESSOR, 0);
    vm->objs[acc].x = jv_obj(g);
    vm->objs[acc].a = s;
    vm->stack_acc = acc;
    uint32_t y = js_sym_new(vm, A_STACK);
    vm->syms[y].reg = JS_SYM_PRIVATE;
    vm->stack_key = JS_SYM_KEY | y;
    uint32_t e = vm->error_ctor;
    uint32_t c = js_native_new(vm, first + JST_CAPTURE, js_atom_ascii(vm, "captureStackTrace"), 2);
    js_define(vm, e, js_atom_ascii(vm, "captureStackTrace"), jv_obj(c), JS_SHAPE_HIDDEN);
    if (!vm->host) {
        c = js_native_new(vm, first + JST_PREPARE, js_atom_ascii(vm, "ErrorPrepareStackTrace"), 2);
        vm->stack_prepare = c;
        js_define(vm, e, A_PREPARESTACKTRACE, jv_obj(c), JS_SHAPE_HIDDEN);
    }
    js_define(vm, e, A_STACKTRACELIMIT, jv_num(10), 0);
    uint32_t p = js_obj_new(vm, JK_PLAIN, vm->object_proto);
    vm->callsite_proto = p;
    uint32_t fixed = JS_SHAPE_HIDDEN | JS_SHAPE_READONLY | JS_SHAPE_FIXED;
    c = js_native_new(vm, first + JST_CALLSITE, js_atom_ascii(vm, "CallSite"), 0);
    js_define(vm, c, A_PROTOTYPE, jv_obj(p), JS_SHAPE_PROTO);
    js_define(vm, p, A_CONSTRUCTOR, jv_obj(c), JS_SHAPE_HIDDEN);
    for (uint32_t i = 0; i < ST_SITE_N; i++) {
        uint32_t nm = js_atom_ascii(vm, st_site_names[i]);
        js_define(vm, p, nm, jv_obj(js_native_new(vm, first + st_site_ids[i], nm, 0)), fixed);
    }
}
