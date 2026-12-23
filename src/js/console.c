/* src/js/console.c -- the console as V8 and its inspector have it (builtins-console.cc, v8-console.cc, v8-console-message.cc,
   the Console standard's Formatter): its functions, their counts and timers, and the text of what they are given.

   WHAT RUNS OF THE PAGE'S CODE. A format string's conversions (%s String(), %d and %i parseInt, %f parseFloat) and a
   label's String(), whose errors go to the caller; then for each argument what V8 runs to write its message: the toString
   of a function, a date, a regular expression and an error, an array's getters and the same of its elements, another
   object's Symbol.toStringTag, whose errors are dropped. What these give is dropped too, there as here: the text is
   written from the objects themselves, by a walk that runs nothing but the getters of an error's class.

   THE TEXT. The arguments with a space between them, a format string's specifiers replaced by what they take, as the
   console of Chromium's DevTools shows them (%c's style and %_'s argument left out). What JSON can write is written as JSON
   has it; the rest as DevTools has it, on one line: K {"a":1}, Map(1) {"a" => 1}, Promise {<pending>}, p#id.class, an
   accessor "(...)".

   The counts and timers of a console (the page's one, or one that console.context made) are two objects without a
   prototype, their labels their keys, in an array that each of its functions holds. */
#include <math.h>
#include <stdio.h>
#include "js.h"
#include "console.h"

/* js_console's levels, those of V8's messages: a count and a timer's end debug, a table, a group, a trace ... info */
enum { CON_LOG, CON_INFO, CON_WARN, CON_ERROR, CON_DEBUG };

#define CON_NONE 0xFFFFFFFFu
#define CON_VALUES 10000u       /* the values one argument's text holds, */
#define CON_DEEP 32u            /* how deep they lie, */
#define CON_MADE 2u             /* how many objects within each other that are no plain data, */
#define CON_FEW 100u            /* and how many properties, elements or entries each of these shows */
#define CON_ARRAYS 10000u       /* V8's: the elements of an argument's arrays its message reads, and how deep these lie */

/* ---- what V8 runs to write a message ---- */

typedef struct con_run { vector<uint32_t> open; uint32_t left; } con_run;

/* an error of the page's code dropped (0: the page's time is spent) */
static int con_drop(js_vm *vm) {
    if (vm->throwing == 1) { vm->throwing = 0; vm->exception = JV_UNDEF; }
    return !vm->throwing;
}
static int con_runs(js_vm *vm, con_run *r, jv v) {
    if (!jv_is_obj(v)) return 1;
    uint32_t o = jv_idx(v), k = vm->objs[o].kind;
    if (k == JK_PROXY || k == JK_BOOLEAN || k == JK_NUMBER || k == JK_STRING || k == JK_SYMBOL || k == JK_BIGINT) return 1;
    if (k == JK_ARRAY) {
        uint32_t n = vm->objs[o].b;
        for (size_t i = 0; i < len(r->open); i++) if (r->open[i] == o) return 1;
        if (n > r->left || len(r->open) > CON_DEEP) return 0;
        r->left -= n;
        push(r->open, o);
        int ok = 1;
        for (uint32_t i = 0; i < n && ok; i++) {
            jv x = js_get_value(vm, v, jv_num(i));
            if (vm->throwing) ok = con_drop(vm);
            else ok = con_runs(vm, r, x);
        }
        pop(r->open);
        return ok;
    }
    if (k == JK_DATE || k == JK_REGEXP || k == JK_ERROR || js_is_callable(vm, v)) js_to_string(vm, v);
    else js_get(vm, v, JS_SYM_KEY | JSYM_TO_STRING_TAG);
    return con_drop(vm);
}

/* ---- the text ---- */

typedef struct con_text {
    vector<uint16_t> o;         /* it */
    vector<uint32_t> open;      /* the objects being written, outermost first */
    uint32_t left;              /* the values it still takes */
    uint32_t made;              /* how many of the open ones are no plain data */
} con_text;

static void con_value(js_vm *vm, con_text *w, jv v, int top);

static void con_put(con_text *w, const char *s) { while (*s) { push(w->o, (uint16_t)(uint8_t)*s); s++; } }
/* the string s from its unit i to its unit n */
static void con_units(js_vm *vm, con_text *w, uint32_t s, uint32_t i, uint32_t n) {
    js_str_flatten(vm, s);
    uint32_t off = vm->strs[s].off;
    for (; i < n; i++) push(w->o, vm->units[off + i]);
}
static void con_str(js_vm *vm, con_text *w, uint32_t s) { con_units(vm, w, s, 0, vm->strs[s].len); }
static void con_utf8(js_vm *vm, con_text *w, const char *s, size_t n) { con_str(vm, w, js_str_utf8(vm, s, n)); }

/* a list's next place: a comma, or the end of what is shown (0) */
static int con_next(con_text *w, uint32_t i, uint32_t most) {
    if (i) con_put(w, ",");
    if (w->left && i < most) return 1;
    con_put(w, "...");
    return 0;
}

/* an array's elements, those of the array arr (its own, or an arguments object's) */
static void con_elements(js_vm *vm, con_text *w, uint32_t o, uint32_t arr, uint32_t most) {
    con_put(w, "[");
    for (uint32_t i = 0; i < vm->objs[arr].b && con_next(w, i, most); i++) {
        jv v = vm->slots[vm->objs[arr].a + i];
        uint32_t f = 0;
        if (v == JV_HOLE && (vm->objs[o].flags & JO_ELEMPROPS) && !js_get_own(vm, o, js_atom(vm, js_num_to_str(vm, i)), &v, &f)) v = JV_HOLE;
        if (v == JV_HOLE) { w->left--; con_put(w, "empty"); }
        else if (f & JS_SHAPE_ACCESSOR) { w->left--; con_put(w, "(...)"); }
        else con_value(vm, w, v, 0);
    }
    con_put(w, "]");
}

/* an object's own enumerable properties */
static void con_props(js_vm *vm, con_text *w, uint32_t o, uint32_t most) {
    uint32_t keys = js_array_new(vm, 0), n = 0;
    js_own_keys(vm, o, 1, keys);
    con_put(w, "{");
    for (uint32_t i = 0; i < vm->objs[keys].b; i++) {
        uint32_t key = js_atom(vm, jv_idx(js_array_get(vm, keys, i))), f = 0;
        jv v = JV_UNDEF;
        if (!js_get_own(vm, o, key, &v, &f)) continue;
        if (!con_next(w, n++, most)) break;
        js_json_quoted(vm, key, &w->o);
        con_put(w, ":");
        if (f & JS_SHAPE_ACCESSOR) { w->left--; con_put(w, "(...)"); }
        else con_value(vm, w, v, 0);
    }
    con_put(w, "}");
}

/* a map's or a set's entries */
static void con_entries(js_vm *vm, con_text *w, uint32_t o) {
    uint32_t arr = vm->objs[o].a, step = vm->objs[o].kind == JK_MAP ? 2 : 1, n = 0;
    con_put(w, "{");
    for (uint32_t i = 0; arr && i + step <= vm->objs[arr].b; i += step) {
        jv k = vm->slots[vm->objs[arr].a + i];
        if (k == JV_HOLE) continue;
        if (!con_next(w, n++, CON_FEW)) break;
        con_value(vm, w, k, 0);
        if (step == 1) continue;
        con_put(w, " => ");
        con_value(vm, w, vm->slots[vm->objs[arr].a + i + 1], 0);
    }
    con_put(w, "}");
}

/* an object within the others open: what it holds, after its class's name */
static void con_inside(js_vm *vm, con_text *w, uint32_t o, int plain) {
    uint32_t k = vm->objs[o].kind, most = plain ? CON_NONE : CON_FEW;
    int weak = (vm->objs[o].flags & JO_WEAK) != 0;
    if (k == JK_ARRAY) con_elements(vm, w, o, o, most);
    else if (k == JK_ARGUMENTS) con_elements(vm, w, o, vm->objs[o].a, most);
    else if (k == JK_TYPEDARRAY) {
        con_put(w, "[");
        for (uint32_t i = 0; i < vm->objs[o].b && con_next(w, i, most); i++) con_value(vm, w, js_ta_get(vm, o, i), 0);
        con_put(w, "]");
    } else if ((k == JK_MAP || k == JK_SET) && !weak) con_entries(vm, w, o);
    else if (k == JK_PROMISE) {
        uint32_t st = vm->objs[o].a;
        con_put(w, st == JP_PENDING ? "{<pending>}" : st == JP_FULFILLED ? "{<fulfilled>: " : "{<rejected>: ");
        if (st == JP_PENDING) return;
        con_value(vm, w, vm->objs[o].x, 0);
        con_put(w, "}");
    } else if (k == JK_BOOLEAN || k == JK_NUMBER || k == JK_STRING || k == JK_SYMBOL || k == JK_BIGINT) {
        con_put(w, "{");
        con_value(vm, w, vm->objs[o].x, 0);
        con_put(w, "}");
    } else con_props(vm, w, o, most);
}

/* an object's class as V8's inspector names it, a collection's with its count: 1 for plain data, which has none here */
static int con_class(js_vm *vm, con_text *w, uint32_t o) {
    uint32_t k = vm->objs[o].kind, n = 0;
    if (k == JK_ARRAY && vm->objs[o].proto == vm->array_proto) return 1;
    uint32_t name = js_constructor_name(vm, jv_obj(o));
    if (k == JK_PLAIN && js_str_eq(vm, name, js_str_ascii(vm, "Object"))) return 1;
    con_str(vm, w, name);
    if (!(vm->objs[o].flags & JO_WEAK) && js_counted(vm, o, &n)) {
        char b[24];
        snprintf(b, sizeof b, "(%u)", (unsigned)n);
        con_put(w, b);
    }
    return 0;
}

static void con_object(js_vm *vm, con_text *w, uint32_t o, int top) {
    uint32_t k = vm->objs[o].kind;
    vector<char> t;
    if (k == JK_CLOSURE || k == JK_NATIVE || k == JK_BOUND) {
        /* a function's source, or within others its name */
        uint32_t fn = k == JK_CLOSURE ? vm->objs[o].a : 0, name = fn ? vm->funcs[fn].name : k == JK_NATIVE ? vm->objs[o].c : 0;
        if (top) { con_str(vm, w, js_func_source(vm, o)); return; }
        con_put(w, fn && (vm->funcs[fn].flags & JF_CLASS_CTOR) ? "class" : "function");
        if (name && !js_key_is_sym(name) && vm->strs[name].len) { con_put(w, " "); con_str(vm, w, name); }
        return;
    }
    if (k == JK_ERROR) {
        /* an error as the console describes it, its calls' lines only when it is an argument itself */
        js_error_describe(vm, jv_obj(o), &t);
        size_t n = len(t);
        for (size_t i = 0; !top && i + 8 <= len(t); i++) if (memcmp(data(t) + i, "\n    at ", 8) == 0) { n = i; break; }
        con_utf8(vm, w, data(t), n);
        return;
    }
    if (k == JK_REGEXP) { con_str(vm, w, js_re_string(vm, o)); return; }
    if (k == JK_DATE) {
        int valid = jv_dbl(vm->objs[o].x) == jv_dbl(vm->objs[o].x);
        if (top || !valid) con_str(vm, w, js_date_string(vm, o, 0));
        else js_json_quoted(vm, js_date_string(vm, o, 4), &w->o);
        return;
    }
    if (o == vm->global) { con_str(vm, w, js_constructor_name(vm, jv_obj(o))); return; }
    uint32_t n = 0;
    if (k == JK_HOST && js_host_describe(vm, jv_obj(o), &t, &n)) {
        con_utf8(vm, w, data(t), len(t));
        if (!n) return;
        con_put(w, " [");
        for (uint32_t i = 0; i < n && con_next(w, i, CON_FEW); i++) {
            jv v = JV_UNDEF;
            js_host_item(vm, o, i, &v);
            con_value(vm, w, v, 0);
        }
        con_put(w, "]");
        return;
    }
    for (size_t i = 0; i < len(w->open); i++) if (w->open[i] == o) { con_put(w, "[Circular]"); return; }
    int plain = k != JK_PROXY && con_class(vm, w, o);
    int arr = k == JK_ARRAY || k == JK_ARGUMENTS || k == JK_TYPEDARRAY;
    if (k == JK_PROXY) {
        /* a proxy: its target's class, and what that holds (no trap is run) */
        uint32_t to = vm->objs[o].b ? vm->objs[o].a : 0;
        con_put(w, "Proxy");
        if (!to) return;
        con_put(w, "(");
        con_str(vm, w, js_constructor_name(vm, jv_obj(to)));
        con_put(w, ")");
        if (vm->objs[to].kind != JK_PLAIN && vm->objs[to].kind != JK_ARRAY) return;
        o = to;
        arr = vm->objs[to].kind == JK_ARRAY;
    } else if (k == JK_ARRAYBUFFER || k == JK_DATAVIEW) return;
    if (!plain) con_put(w, " ");
    if (len(w->open) >= CON_DEEP || (!plain && w->made >= CON_MADE)) { con_put(w, arr ? "[...]" : "{...}"); return; }
    push(w->open, o);
    if (!plain) w->made++;
    con_inside(vm, w, o, plain);
    if (!plain) w->made--;
    pop(w->open);
}

/* a value: an argument itself (top), or one within an argument */
static void con_value(js_vm *vm, con_text *w, jv v, int top) {
    if (w->left) w->left--;
    if (jv_is_obj(v)) { con_object(vm, w, jv_idx(v), top); return; }
    if (jv_is_str(v)) {
        if (top) con_str(vm, w, jv_idx(v));
        else js_json_quoted(vm, jv_idx(v), &w->o);
        return;
    }
    if (jv_is_sym(v)) { con_str(vm, w, js_sym_text(vm, jv_idx(v))); return; }
    if (jv_is_big(v)) { con_str(vm, w, js_big_to_string(vm, v, 10)); con_put(w, "n"); return; }
    if (jv_is_num(v) && jv_dbl(v) == 0 && signbit(jv_dbl(v))) { con_put(w, "-0"); return; }
    con_str(vm, w, js_to_string(vm, v));
}

/* ---- the Formatter ---- */

/* a string being read for its specifiers, and how far */
typedef struct con_read { uint32_t str, off; } con_read;

/* the next % of a string from its unit i on, but for one that ends it */
static uint32_t con_percent(js_vm *vm, uint32_t s, uint32_t i) {
    js_str_flatten(vm, s);
    uint32_t off = vm->strs[s].off, n = vm->strs[s].len;
    for (; i + 1 < n; i++) if (vm->units[off + i] == '%') return i;
    return CON_NONE;
}
static int con_takes(uint16_t c) { return c == 's' || c == 'd' || c == 'i' || c == 'f' || c == 'c' || c == 'o' || c == 'O' || c == '_'; }

/* the arguments that a format string's specifiers take, converted in their places; what %s gives is read for specifiers too (0: one threw) */
static int con_convert(js_vm *vm, vector<jv> *a) {
    if (len(*a) < 2 || !jv_is_str((*a)[0])) return 1;
    vector<con_read> st;
    con_read first = { jv_idx((*a)[0]), 0 };
    push(st, first);
    size_t at = 1;
    while (len(st) && at < len(*a)) {
        size_t top = len(st) - 1;
        uint32_t s = st[top].str, i = con_percent(vm, s, st[top].off);
        if (i == CON_NONE) { pop(st); continue; }
        uint16_t c = js_str_at(vm, s, i + 1);
        st[top].off = c == '%' || con_takes(c) ? i + 2 : i + 1;
        if (!con_takes(c)) continue;
        jv v = (*a)[at];
        if (c == 's') {
            uint32_t t = jv_is_sym(v) ? js_sym_text(vm, jv_idx(v)) : js_to_string(vm, v);
            if (vm->throwing || !t) return 0;
            (*a)[at] = jv_str(t);
            con_read more = { t, 0 };
            push(st, more);
        } else if (c == 'd' || c == 'i' || c == 'f') {
            jv n = jv_is_sym(v) ? jv_num(NAN) : c == 'f' ? js_parse_float(vm, v) : js_parse_int(vm, v, jv_num(10));
            if (vm->throwing) return 0;
            (*a)[at] = n;
        }
        at++;
    }
    return 1;
}

/* a format string with its specifiers' arguments, once converted, in their places: how many of the arguments that took */
static size_t con_format(js_vm *vm, con_text *w, const vector<jv> *a) {
    vector<con_read> st;
    con_read first = { jv_idx((*a)[0]), 0 };
    push(st, first);
    size_t at = 1;
    while (len(st)) {
        size_t top = len(st) - 1;
        uint32_t s = st[top].str, from = st[top].off, i = con_percent(vm, s, from);
        if (i == CON_NONE) { con_units(vm, w, s, from, vm->strs[s].len); pop(st); continue; }
        uint16_t c = js_str_at(vm, s, i + 1);
        con_units(vm, w, s, from, i);
        st[top].off = i + 2;
        if (c == '%') con_put(w, "%");
        else if (!con_takes(c)) { con_put(w, "%"); st[top].off = i + 1; }
        else if (at >= len(*a)) con_units(vm, w, s, i, i + 2);
        else {
            jv v = (*a)[at++];
            if (c == 's') {
                con_read more = { jv_idx(v), 0 };
                push(st, more);
            } else if (c != 'c' && c != '_') { w->left = CON_VALUES; con_value(vm, w, v, 1); }
        }
    }
    return at;
}

/* ---- the functions ---- */

/* a message of these values */
/* what V8 runs for a message's arguments, each in its turn: 0 when the page's time is spent */
static int con_runs_all(js_vm *vm, const vector<jv> *a) {
    for (size_t j = 0; j < len(*a); j++) {
        con_run r;
        r.left = CON_ARRAYS;
        con_runs(vm, &r, (*a)[j]);
        if (vm->throwing) return 0;
    }
    return 1;
}
static void con_say(js_vm *vm, uint32_t level, const vector<jv> *a) {
    size_t n = len(*a), i = 0;
    if (!con_runs_all(vm, a)) return;
    if (n == 1 && jv_is_str((*a)[0])) { js_console(vm, level, jv_idx((*a)[0])); return; }
    con_text w;
    w.made = 0;
    if (n > 1 && jv_is_str((*a)[0])) i = con_format(vm, &w, a);
    for (; i < n; i++) {
        if (i) con_put(&w, " ");
        w.left = CON_VALUES;
        con_value(vm, &w, (*a)[i], 1);
    }
    if (!vm->throwing) js_console(vm, level, js_str_new(vm, data(w.o), len(w.o)));
}
/* a message of a call's arguments from its first on; without any, of the words none (0: no message) */
static jv con_call(js_vm *vm, uint32_t level, uint32_t args, uint32_t argc, uint32_t first, const char *none) {
    if (argc <= first) {
        if (none) js_console(vm, level, js_str_ascii(vm, none));
        return JV_UNDEF;
    }
    vector<jv> a;
    for (uint32_t i = first; i < argc; i++) push(a, js_arg(vm, args, argc, i));
    if (con_convert(vm, &a)) con_say(vm, level, &a);
    return vm->throwing ? JV_HOLE : JV_UNDEF;
}

/* the label a count or a timer goes by, an ATOM: String() of the first argument, "default" for none (0: it threw) */
static uint32_t con_label(js_vm *vm, uint32_t args, uint32_t argc) {
    jv v = js_arg(vm, args, argc, 0);
    uint32_t s = v == JV_UNDEF ? js_str_ascii(vm, "default") : js_to_string(vm, v);
    return s && !vm->throwing ? js_atom(vm, s) : 0;
}
/* the words before a label, it, and those after it */
static uint32_t con_words(js_vm *vm, const char *pre, uint32_t label, const char *post) {
    return js_str_concat(vm, js_str_concat(vm, js_str_ascii(vm, pre), label), js_str_ascii(vm, post));
}

static jv con_counted(js_vm *vm, uint32_t which, uint32_t counts, uint32_t args, uint32_t argc) {
    uint32_t label = con_label(vm, args, argc), f = 0;
    jv n = jv_num(0);
    if (!label) return JV_HOLE;
    int had = js_get_own(vm, counts, label, &n, &f);
    if (which == JCON_COUNTRESET) {
        if (had) js_define(vm, counts, label, jv_num(0), 0);
        else js_console(vm, CON_WARN, con_words(vm, "Count for '", label, "' does not exist"));
        return JV_UNDEF;
    }
    n = jv_num(jv_dbl(n) + 1);
    js_define(vm, counts, label, n, 0);
    js_console(vm, CON_DEBUG, js_str_concat(vm, con_words(vm, "", label, ": "), js_to_string(vm, n)));
    return JV_UNDEF;
}

static jv con_timed(js_vm *vm, uint32_t which, uint32_t timers, uint32_t args, uint32_t argc) {
    uint32_t label = con_label(vm, args, argc), f = 0;
    jv t = JV_UNDEF;
    if (!label) return JV_HOLE;
    int had = js_get_own(vm, timers, label, &t, &f);
    if (which == JCON_TIME) {
        if (had) js_console(vm, CON_WARN, con_words(vm, "Timer '", label, "' already exists"));
        else js_define(vm, timers, label, jv_num(js_clock(vm)), 0);
        return JV_UNDEF;
    }
    if (!had) { js_console(vm, CON_WARN, con_words(vm, "Timer '", label, "' does not exist")); return JV_UNDEF; }
    /* its time in ms, to a microsecond */
    uint32_t s = js_str_concat(vm, con_words(vm, "", label, ": "), js_num_to_str(vm, round((js_clock(vm) - jv_dbl(t)) * 1000) / 1000));
    s = js_str_concat(vm, s, js_str_ascii(vm, " ms"));
    if (which == JCON_TIMEEND) { js_delete(vm, timers, label); js_console(vm, CON_DEBUG, s); return JV_UNDEF; }
    vector<jv> a;
    push(a, jv_str(s));
    for (uint32_t i = 1; i < argc; i++) push(a, js_arg(vm, args, argc, i));
    if (argc > 1) {
        if (!con_runs_all(vm, &a)) return JV_HOLE;
        /* (no format string: its words are read as they are) */
        con_text w;
        w.made = 0;
        for (size_t i = 0; i < len(a); i++) {
            if (i) con_put(&w, " ");
            w.left = CON_VALUES;
            con_value(vm, &w, a[i], 1);
        }
        s = js_str_new(vm, data(w.o), len(w.o));
    }
    js_console(vm, CON_LOG, s);
    return JV_UNDEF;
}

/* the members in V8's order, of the page's console and of one that console.context makes */
static const char *const con_names[] = { "debug", "error", "info", "log", "warn", "dir", "dirxml", "table", "trace", "group", "groupCollapsed",
    "groupEnd", "clear", "count", "countReset", "assert", "profile", "profileEnd", "time", "timeLog", "timeEnd", "timeStamp", "context", "createTask" };
static const uint8_t con_order[] = { JCON_DIR, JCON_DIRXML, JCON_TABLE, JCON_GROUPEND, JCON_CLEAR, JCON_COUNT, JCON_COUNTRESET, JCON_PROFILE,
    JCON_PROFILEEND, JCON_DEBUG, JCON_ERROR, JCON_INFO, JCON_LOG, JCON_WARN, JCON_TRACE, JCON_GROUP, JCON_GROUPCOLLAPSED, JCON_TIME, JCON_TIMELOG,
    JCON_TIMEEND, JCON_TIMESTAMP, JCON_ASSERT };
#define CON_ORDER 22u

/* a console: n of its functions, those of the page's (order none) or of a context, over counts and timers of its own */
static uint32_t con_new(js_vm *vm, uint32_t first, uint32_t n, const uint8_t *order, uint32_t nargs) {
    uint32_t c = js_obj_new(vm, JK_PLAIN, js_obj_new(vm, JK_PLAIN, vm->object_proto)), st = js_array_new(vm, 0);
    js_array_push(vm, st, jv_obj(js_obj_new(vm, JK_PLAIN, 0)));
    js_array_push(vm, st, jv_obj(js_obj_new(vm, JK_PLAIN, 0)));
    for (uint32_t i = 0; i < n; i++) {
        uint32_t k = order ? order[i] : i, name = js_atom_ascii(vm, con_names[k]);
        uint32_t f = js_native_new(vm, first + k, name, k == JCON_CONTEXT ? 1 : nargs);
        vm->objs[f].x = jv_obj(st);
        js_define(vm, c, name, jv_obj(f), 0);
    }
    return c;
}

jv js_console_native(js_vm *vm, uint32_t which, jv callee, jv thisv, uint32_t args, uint32_t argc) {
    uint32_t me = jv_idx(callee), first = vm->objs[me].a - which;
    jv x = vm->objs[me].x, a0 = js_arg(vm, args, argc, 0);
    switch (which) {
    case JCON_LOG: case JCON_INFO: case JCON_WARN: case JCON_ERROR: case JCON_DEBUG: {
        /* (without arguments nothing; node, whose console a script without a page has, an empty line) */
        uint32_t level = which == JCON_LOG ? CON_LOG : which == JCON_INFO ? CON_INFO : which == JCON_WARN ? CON_WARN : which == JCON_ERROR ? CON_ERROR : CON_DEBUG;
        return con_call(vm, level, args, argc, 0, vm->host ? 0 : "");
    }
    case JCON_DIR: case JCON_DIRXML: return con_call(vm, CON_INFO, args, argc, 0, 0);
    /* (a table shows its first argument alone, when that is an object) */
    case JCON_TABLE: return con_call(vm, CON_INFO, args, argc && jv_is_obj(a0) ? 1 : argc, 0, 0);
    case JCON_TRACE: return con_call(vm, CON_INFO, args, argc, 0, "console.trace");
    case JCON_GROUP: return con_call(vm, CON_INFO, args, argc, 0, "console.group");
    case JCON_GROUPCOLLAPSED: return con_call(vm, CON_INFO, args, argc, 0, "console.groupCollapsed");
    case JCON_GROUPEND: return con_call(vm, CON_INFO, args, 0, 0, "console.groupEnd");
    case JCON_CLEAR: return con_call(vm, CON_INFO, args, 0, 0, "console.clear");
    case JCON_ASSERT: return js_truthy(vm, a0) ? JV_UNDEF : con_call(vm, CON_ERROR, args, argc, 1, "console.assert");
    case JCON_COUNT: case JCON_COUNTRESET: return con_counted(vm, which, jv_idx(js_array_get(vm, jv_idx(x), 0)), args, argc);
    case JCON_TIME: case JCON_TIMELOG: case JCON_TIMEEND: return con_timed(vm, which, jv_idx(js_array_get(vm, jv_idx(x), 1)), args, argc);
    case JCON_CONTEXT:
        if (argc && !js_to_string(vm, a0)) return JV_HOLE;
        return jv_obj(con_new(vm, first, CON_ORDER, con_order, 1));
    case JCON_CREATETASK: {
        /* a task: its function run, which holds the task it is of */
        if (!jv_is_str(a0) || !vm->strs[jv_idx(a0)].len) return js_throw_msg(vm, vm->error_proto, "First argument must be a non-empty string.");
        uint32_t p = js_obj_new(vm, JK_PLAIN, vm->object_proto), t = js_obj_new(vm, JK_PLAIN, p), run = js_atom_ascii(vm, "run");
        js_define(vm, p, A_CONSTRUCTOR, jv_obj(js_native_new(vm, first + JCON_TASK, A_EMPTY, 0)), JS_SHAPE_HIDDEN);
        uint32_t f = js_native_new(vm, first + JCON_RUN, run, 0);
        vm->objs[f].x = jv_obj(t);
        js_define(vm, t, run, jv_obj(f), 0);
        return jv_obj(t);
    }
    case JCON_RUN:
        if (thisv != x) return js_throw_msg(vm, vm->type_error_proto, "Illegal invocation");
        if (!js_is_callable(vm, a0)) return js_throw_msg(vm, vm->error_proto, "First argument must be a function.");
        return js_call(vm, a0, JV_UNDEF, 0, 0);
    case JCON_MEMORY: return jv_obj(js_obj_new(vm, JK_PLAIN, jv_idx(x)));
    /* the sizes Chromium tells a page: in steps, and the heap's limit of a machine of 16 GB */
    case JCON_TOTAL: case JCON_USED: return jv_num(10000000);
    case JCON_LIMIT: return jv_num(3760000000.0);
    default: return JV_UNDEF;           /* profile, profileEnd, timeStamp, memory set, a task's class: nothing of theirs is shown */
    }
}

static void con_getter(js_vm *vm, uint32_t o, const char *name, uint32_t get) {
    uint32_t key = js_atom_ascii(vm, name);
    js_define_accessor(vm, o, key, jv_obj(js_native_new(vm, get, key, 0)), JV_UNDEF, 0);
}

void js_console_init(js_vm *vm, uint32_t first) {
    uint32_t c = con_new(vm, first, JCON_CREATETASK + 1, 0, 0);
    js_define(vm, c, JS_SYM_KEY | JSYM_TO_STRING_TAG, jv_str(js_str_ascii(vm, "console")), JS_SHAPE_HIDDEN | JS_SHAPE_READONLY);
    if (vm->host) {
        /* console.memory, another object at each reading */
        uint32_t p = js_obj_new(vm, JK_PLAIN, vm->object_proto), key = js_atom_ascii(vm, "memory"), f = js_native_new(vm, first + JCON_MEMORY, A_EMPTY, 0);
        con_getter(vm, p, "totalJSHeapSize", first + JCON_TOTAL);
        con_getter(vm, p, "usedJSHeapSize", first + JCON_USED);
        con_getter(vm, p, "jsHeapSizeLimit", first + JCON_LIMIT);
        js_define(vm, p, JS_SYM_KEY | JSYM_TO_STRING_TAG, jv_str(js_str_ascii(vm, "MemoryInfo")), JS_SHAPE_HIDDEN | JS_SHAPE_READONLY);
        vm->objs[f].x = jv_obj(p);
        js_define_accessor(vm, c, key, jv_obj(f), jv_obj(js_native_new(vm, first + JCON_SETMEMORY, A_EMPTY, 1)), 0);
    }
    js_define(vm, vm->global, js_atom_ascii(vm, "console"), jv_obj(c), JS_SHAPE_HIDDEN);
}
