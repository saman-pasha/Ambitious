/* src/js/json.c -- JSON.stringify as V8's json-stringifier writes it (ECMA-262 25.5.2): a replacer's function or its list
   of keys, the gap (a number's spaces or a string's first ten units), toJSON given its key, the wrappers' own values, and
   the TypeError of a structure that holds itself, with the path that closes the circle.

   What is open is kept in lists rather than in C frames, but for one small frame an object or array written: a toJSON or
   a replacer that calls JSON.stringify again goes as deep as the C stack lets it (js_c_room). */
#include <math.h>
#include <stdio.h>
#include "js.h"
#include "console.h"

/* V8's longest string (2^29 - 24) */
#define JSON_MAX 536870888.0
/* an array's element for a key (its index below): V8's Smi keys, "index 1" in the circle's path */
#define JSON_ELEM 0x100000000ull
/* the objects open that a walk looks through */
#define JSON_WALK 64

typedef struct js_json {
    vector<uint16_t> o;         /* the text */
    vector<uint16_t> gap;       /* one level's indent */
    vector<uint32_t> objs;      /* the objects open, outermost first */
    vector<uint64_t> keys;      /* the key each was met under */
    /* past JSON_WALK objects open, a table finds one: heads the deepest open object (its index plus one) of each hash,
       chain the next of the same hash above each; closed in the order they were opened, each is its hash's head again */
    vector<uint32_t> heads, chain;
    jv fn;                      /* the replacer function, or undefined */
    uint32_t list;              /* an array of the keys a replacer's list keeps, or 0 */
    int gapped;
} js_json;

static int json_value(js_vm *vm, js_json *w, jv holder, jv v, uint64_t key);

static void json_put(js_json *w, const char *s) { while (*s) { push(w->o, (uint16_t)(uint8_t)*s); s++; } }

/* a character a string's text escapes */
static int json_escaped(uint16_t c) { return c < 0x20 || c == '"' || c == '\\' || (c >= 0xD800 && c <= 0xDFFF); }

static void json_escape(js_json *w, uint16_t c) {
    char b[8];
    if (c == '"') json_put(w, "\\\"");
    else if (c == '\\') json_put(w, "\\\\");
    else if (c == '\n') json_put(w, "\\n");
    else if (c == '\r') json_put(w, "\\r");
    else if (c == '\t') json_put(w, "\\t");
    else if (c == '\b') json_put(w, "\\b");
    else if (c == '\f') json_put(w, "\\f");
    else { snprintf(b, sizeof b, "\\u%04x", c); json_put(w, b); }
}

/* a string's text in quotes: the runs with nothing to escape at once; a lone surrogate escaped (ES2019), a pair as it is */
static void json_quote(js_vm *vm, js_json *w, uint32_t s) {
    js_str_flatten(vm, s);
    push(w->o, (uint16_t)'"');
    uint32_t n = vm->strs[s].len, off = vm->strs[s].off, i = 0;
    while (i < n) {
        uint32_t k = i;
        while (k < n && !json_escaped(vm->units[off + k])) k++;
        for (; i < k; i++) push(w->o, vm->units[off + i]);
        if (i >= n) break;
        uint16_t c = vm->units[off + i], d = i + 1 < n ? vm->units[off + i + 1] : (uint16_t)0;
        if (c >= 0xD800 && c <= 0xDBFF && d >= 0xDC00 && d <= 0xDFFF) { push(w->o, c); push(w->o, d); i++; }
        else json_escape(w, c);
        i++;
    }
    push(w->o, (uint16_t)'"');
}

/* the same added to a text of the console's (src/js/console.c) */
void js_json_quoted(js_vm *vm, uint32_t s, vector<uint16_t> *out) {
    js_json w;
    json_quote(vm, &w, s);
    append_range(*out, data(w.o), len(w.o));
}

/* a new line inside depth levels, where there is a gap (an empty one too) */
static void json_line(js_json *w, uint32_t depth) {
    if (!w->gapped) return;
    push(w->o, (uint16_t)'\n');
    for (uint32_t d = 0; d < depth; d++) for (size_t i = 0; i < len(w->gap); i++) push(w->o, w->gap[i]);
}

static uint32_t json_key_str(js_vm *vm, uint64_t key) { return key & JSON_ELEM ? js_num_to_str(vm, (double)(uint32_t)key) : (uint32_t)key; }

/* ---- a structure that holds itself ---- */

static void json_say(js_vm *vm, vector<char> *m, const char *pre, uint64_t key, int named) {
    append_range(*m, pre, strlen(pre));
    if (!named) return;
    char b[32];
    if (key & JSON_ELEM) snprintf(b, sizeof b, "index %u", (uint32_t)key);
    else if (vm->strs[(uint32_t)key].len == 0) snprintf(b, sizeof b, "<anonymous>");
    else snprintf(b, sizeof b, "property '");
    append_range(*m, b, strlen(b));
    if (!(key & JSON_ELEM) && vm->strs[(uint32_t)key].len) { js_str_to_utf8(vm, (uint32_t)key, m); push(*m, '\''); }
}
static void json_ctor(js_vm *vm, vector<char> *m, uint32_t o) {
    append_range(*m, "object with constructor '", 25);
    js_str_to_utf8(vm, js_constructor_name(vm, jv_obj(o)), m);
    push(*m, '\'');
}
/* the object at of those open met again under key: V8's words, the circle's first two steps and its last */
static void json_circle(js_vm *vm, js_json *w, size_t first, uint64_t key) {
    vector<char> m;
    size_t n = len(w->objs), end = first + 3 < n ? first + 3 : n, after = n - 1 > end ? n - 1 : end;
    json_say(vm, &m, "Converting circular structure to JSON\n    --> starting at ", 0, 0);
    json_ctor(vm, &m, w->objs[first]);
    for (size_t i = first + 1; i < end; i++) {
        json_say(vm, &m, "\n    |     ", w->keys[i], 1);
        json_say(vm, &m, " -> ", 0, 0);
        json_ctor(vm, &m, w->objs[i]);
    }
    if (n > end + 1) json_say(vm, &m, "\n    |     ...", 0, 0);
    for (size_t i = after; i < n; i++) {
        json_say(vm, &m, "\n    |     ", w->keys[i], 1);
        json_say(vm, &m, " -> ", 0, 0);
        json_ctor(vm, &m, w->objs[i]);
    }
    json_say(vm, &m, "\n    --- ", key, 1);
    json_say(vm, &m, " closes the circle", 0, 0);
    js_throw(vm, jv_obj(js_error_new(vm, vm->type_error_proto, js_str_utf8(vm, data(m), len(m)))));
}

/* the open objects' table made, or made larger */
static void json_table(js_json *w) {
    size_t cap = len(w->heads) ? len(w->heads) * 8 : 1024;
    clear(w->heads);
    resize(w->heads, cap, 0);
    clear(w->chain);
    for (size_t i = 0; i < len(w->objs); i++) {
        size_t h = w->objs[i] & (cap - 1);
        push(w->chain, w->heads[h]);
        w->heads[h] = (uint32_t)i + 1;
    }
}

/* the object about to be written: 0 with an error thrown (it is open already, the C stack is low) */
static int json_open(js_vm *vm, js_json *w, uint32_t o, uint64_t key) {
    if (!js_c_room(vm)) return 0;
    size_t n = len(w->objs);
    if (n >= JSON_WALK && n >= len(w->heads)) json_table(w);
    if (len(w->heads)) {
        size_t h = o & (len(w->heads) - 1);
        for (uint32_t i = w->heads[h]; i; i = w->chain[i - 1]) if (w->objs[i - 1] == o) { json_circle(vm, w, i - 1, key); return 0; }
        push(w->chain, w->heads[h]);
        w->heads[h] = (uint32_t)n + 1;
    } else for (size_t i = 0; i < n; i++) if (w->objs[i] == o) { json_circle(vm, w, i, key); return 0; }
    push(w->objs, o);
    push(w->keys, key);
    return 1;
}
static void json_shut(js_json *w) {
    size_t n = len(w->objs);
    if (len(w->heads)) { w->heads[w->objs[n - 1] & (len(w->heads) - 1)] = w->chain[n - 1]; pop(w->chain); }
    pop(w->objs);
    pop(w->keys);
}

/* ---- the values ---- */

/* the value a toJSON method and the replacer make of v */
static jv json_convert(js_vm *vm, js_json *w, jv holder, jv v, uint64_t key) {
    if (jv_is_obj(v) || jv_is_big(v)) {
        jv tj = js_get(vm, v, A_TOJSON);
        if (vm->throwing) return JV_HOLE;
        if (js_is_callable(vm, tj)) {
            jv a1[1] = { jv_str(json_key_str(vm, key)) };
            v = js_call(vm, tj, v, a1, 1);
            if (vm->throwing) return JV_HOLE;
        }
    }
    if (w->fn == JV_UNDEF) return v;
    jv a2[2] = { jv_str(json_key_str(vm, key)), v };
    return js_call(vm, w->fn, holder, a2, 2);
}

static jv json_element(js_vm *vm, jv v, uint32_t i) {
    uint32_t a = jv_idx(v);
    if (vm->objs[a].kind == JK_ARRAY) {
        jv e = i < vm->objs[a].b ? vm->slots[vm->objs[a].a + i] : JV_HOLE;
        if (e != JV_HOLE) return e;
    }
    return js_get_value(vm, v, jv_num((double)i));
}

static void json_array(js_vm *vm, js_json *w, jv v) {
    double n = vm->objs[jv_idx(v)].b;
    uint32_t depth = (uint32_t)len(w->objs);
    if (vm->objs[jv_idx(v)].kind != JK_ARRAY) {
        jv l = js_get(vm, v, A_LENGTH);
        n = vm->throwing ? 0 : js_to_number(vm, l);
        if (n != n || n < 0) n = 0;
        n = trunc(n);
    }
    json_put(w, "[");
    for (uint32_t i = 0; i < n && !vm->throwing; i++) {
        if (i) json_put(w, ",");
        json_line(w, depth);
        jv e = json_element(vm, v, i);
        if (vm->throwing) return;
        if (!json_value(vm, w, v, e, JSON_ELEM | i)) json_put(w, "null");
        if (len(w->o) > JSON_MAX) return;
    }
    if (n) json_line(w, depth - 1);
    json_put(w, "]");
}

static void json_object(js_vm *vm, js_json *w, jv v) {
    uint32_t depth = (uint32_t)len(w->objs), keys = w->list;
    if (!keys) {
        keys = js_array_new(vm, 0);
        js_own_keys(vm, jv_idx(v), 1, keys);
    }
    json_put(w, "{");
    int any = 0;
    for (uint32_t i = 0; !vm->throwing && i < vm->objs[keys].b; i++) {
        uint32_t ks = jv_idx(js_array_get(vm, keys, i));
        jv pv = js_get(vm, v, js_atom(vm, ks));
        if (vm->throwing) return;
        size_t mark = len(w->o);
        if (any) json_put(w, ",");
        json_line(w, depth);
        json_quote(vm, w, ks);
        json_put(w, w->gapped ? ": " : ":");
        if (json_value(vm, w, v, pv, ks)) any = 1;
        else resize(w->o, mark);
        if (len(w->o) > JSON_MAX) return;
    }
    if (any) json_line(w, depth - 1);
    json_put(w, "}");
}

static void json_number(js_json *w, double d) {
    char b[40];
    if (d != d || d == INFINITY || d == -INFINITY) { json_put(w, "null"); return; }
    js_num_format(d, b, sizeof b);
    json_put(w, b);
}

/* a value that is no object's text: 1 written, 0 none (undefined, a symbol) */
static int json_plain(js_vm *vm, js_json *w, jv v) {
    if (jv_is_str(v)) { json_quote(vm, w, jv_idx(v)); return 1; }
    if (jv_is_num(v)) { json_number(w, jv_dbl(v)); return 1; }
    if (jv_is_big(v)) { js_throw_msg(vm, vm->type_error_proto, "Do not know how to serialize a BigInt"); return 0; }
    if (v == JV_NULL) json_put(w, "null");
    else if (v == JV_TRUE) json_put(w, "true");
    else if (v == JV_FALSE) json_put(w, "false");
    else return 0;
    return 1;
}

/* a wrapper's own value: a number's and a string's by their conversions, a boolean's as it was made */
static jv json_unwrap(js_vm *vm, jv v) {
    uint32_t o = jv_idx(v), k = vm->objs[o].kind;
    if (k == JK_NUMBER) { double d = js_to_number(vm, v); return vm->throwing ? JV_HOLE : jv_num(d); }
    if (k == JK_STRING) { uint32_t s = js_to_string(vm, v); return s ? jv_str(s) : JV_HOLE; }
    return k == JK_BOOLEAN || k == JK_BIGINT ? vm->objs[o].x : v;
}

/* the value v met under key in holder: 1 with its text written, 0 when it has none or something was thrown */
static int json_value(js_vm *vm, js_json *w, jv holder, jv v, uint64_t key) {
    if (jv_is_obj(v) || w->fn != JV_UNDEF || jv_is_big(v)) {
        v = json_convert(vm, w, holder, v, key);
        if (vm->throwing) return 0;
        if (jv_is_obj(v)) v = json_unwrap(vm, v);
        if (vm->throwing) return 0;
    }
    if (!jv_is_obj(v)) return json_plain(vm, w, v);
    if (js_is_callable(vm, v)) return 0;
    int arr = vm->objs[jv_idx(v)].kind == JK_ARRAY || (vm->objs[jv_idx(v)].kind == JK_PROXY && js_is_array(vm, v));
    if (vm->throwing || !json_open(vm, w, jv_idx(v), key)) return 0;
    if (arr) json_array(vm, w, v);
    else json_object(vm, w, v);
    json_shut(w);
    return !vm->throwing;
}

/* ---- the arguments ---- */

/* a replacer's list: its strings and numbers, their wrappers too, each once */
static uint32_t json_list(js_vm *vm, jv r) {
    uint32_t out = js_array_new(vm, 0);
    vector<uint32_t> seen;
    jv l = js_get(vm, r, A_LENGTH);
    double n = vm->throwing ? 0 : js_to_number(vm, l);
    for (uint32_t i = 0; i < n && !vm->throwing; i++) {
        jv e = json_element(vm, r, i);
        if (vm->throwing) return 0;
        uint32_t k = jv_is_obj(e) ? vm->objs[jv_idx(e)].kind : JK_FREE;
        if (!jv_is_str(e) && !jv_is_num(e) && k != JK_STRING && k != JK_NUMBER) continue;
        uint32_t s = js_to_string(vm, e);
        if (!s) return 0;
        uint32_t a = js_atom(vm, s);
        int had = 0;
        for (size_t j = 0; j < len(seen); j++) if (seen[j] == a) had = 1;
        if (had) continue;
        push(seen, a);
        js_array_push(vm, out, jv_str(s));
    }
    return vm->throwing ? 0 : out;
}

static void json_gap(js_vm *vm, js_json *w, jv sp) {
    if (jv_is_obj(sp) && (vm->objs[jv_idx(sp)].kind == JK_NUMBER || vm->objs[jv_idx(sp)].kind == JK_STRING)) sp = json_unwrap(vm, sp);
    if (vm->throwing) return;
    if (jv_is_num(sp) && jv_dbl(sp) > 0) {
        uint32_t n = jv_dbl(sp) > 10 ? 10 : (uint32_t)jv_dbl(sp);
        for (uint32_t i = 0; i < n; i++) push(w->gap, (uint16_t)' ');
        w->gapped = 1;
    } else if (jv_is_str(sp) && vm->strs[jv_idx(sp)].len) {
        uint32_t s = jv_idx(sp);
        for (uint32_t i = 0; i < 10 && i < vm->strs[s].len; i++) push(w->gap, js_str_at(vm, s, i));
        w->gapped = 1;
    }
}

/* JSON.stringify(v, replacer, space) */
jv js_json_stringify(js_vm *vm, jv v, jv replacer, jv space) {
    js_json w;
    w.fn = js_is_callable(vm, replacer) ? replacer : JV_UNDEF;
    w.list = 0;
    w.gapped = 0;
    if (w.fn == JV_UNDEF && jv_is_obj(replacer) && js_is_array(vm, replacer)) w.list = json_list(vm, replacer);
    if (!vm->throwing) json_gap(vm, &w, space);
    if (vm->throwing) return JV_HOLE;
    jv holder = JV_UNDEF;
    if (w.fn != JV_UNDEF) {
        uint32_t h = js_obj_new(vm, JK_PLAIN, vm->object_proto);
        js_define(vm, h, A_EMPTY, v, 0);
        holder = jv_obj(h);
    }
    int any = json_value(vm, &w, holder, v, A_EMPTY);
    if (vm->throwing) return JV_HOLE;
    if (!any) return JV_UNDEF;
    if (len(w.o) > JSON_MAX) return js_throw_msg(vm, vm->range_error_proto, "Invalid string length");
    return jv_str(js_str_new(vm, data(w.o), len(w.o)));
}
