/* src/script/url.c -- URL and URLSearchParams (the URL standard's API, 6) over src/net/url.c's
   parser, getters, setters and form decoding.

   A URL object holds its href, a string of the engine's, and its searchParams once one was asked for;
   its parts are read from the href each time, by the parser. A URLSearchParams holds the URL it
   belongs to (none, for one a script made) and its pairs, strings of the engine's, in one array. A
   change to either is the other's at once: the list is parsed again when its URL's search or href is
   set, and written to the URL's query when it changes (a sort, and the deletion of what is not there,
   too: the query is serialized anew, as the standard has it).

   The members are src/script/idl/url.pl's; the messages are Chromium's (measured: tests/pages/url-api.html).
   What parses is what the URL standard says: Chromium's own parser differs from it in a few
   (docs/limitations.md). */
#include <stdio.h>
#include <string.h>
#include <vector.pl>
#include <amb.pl>
#include "../net/url.h"
#include "../js/js.h"
amb_interface(dom);
amb_interface(net);
amb_interface(script);
#include "host.h"
#include "script.h"
#include "idl.h"
#include "idl/url.h"

int sh_utf8(js_vm *vm, jv v, vector<char> *out);
void script_params_text(js_vm *vm, uint32_t o, vector<char> *out);
void script_url_part(const char *u, size_t n, int part, vector<char> *out);

/* a value as a USVString, in UTF-8 (a lone surrogate U+FFFD): 0 with its error thrown */
static int su_usv(js_vm *vm, jv v, vector<char> *out) {
    clear(*out);
    if (jv_is_sym(v)) { idl_throw(vm, "Cannot convert a Symbol value to a string"); return 0; }
    return sh_utf8(vm, v, out);
}
static jv su_str(js_vm *vm, const vector<char> *t) { return sh_str(vm, len(*t) ? data(*t) : "", len(*t)); }

/* ---- URL ---- */

/* the most bytes a text's URL can take: an escape three a byte, a name's letters beyond ASCII more */
static size_t su_room(const vector<char> *t) {
    size_t n = 3 * len(*t) + 64;
    for (size_t i = 0; i < len(*t); i++) if ((*t)[i] & 0x80) n += 6;
    return n;
}
/* in parsed against base (none without one), serialized into out: 1; 0 when it is no URL, -1 when base is none */
static int su_parse(const vector<char> *in, const vector<char> *base, vector<char> *out) {
    url_parts p;
    size_t bn = base ? len(*base) : 0;
    clear(*out);
    resize(*out, base && bn > len(*in) ? su_room(base) : su_room(in));
    if (base && !url_parse(bn ? data(*base) : "", bn, 0, 0, data(*out), len(*out), &p)) return -1;
    if (base) {
        vector<char> b;
        append_range(b, data(*out), p.len);
        clear(*out);
        resize(*out, su_room(in) + len(b));
        if (!url_parse(len(*in) ? data(*in) : "", len(*in), data(b), len(b), data(*out), len(*out), &p)) return 0;
    } else if (!url_parse(len(*in) ? data(*in) : "", len(*in), 0, 0, data(*out), len(*out), &p)) return 0;
    resize(*out, p.len);
    return 1;
}
static jv su_new(js_vm *vm, const vector<char> *href) {
    uint32_t a = js_array_new(vm, 0);
    js_array_push(vm, a, su_str(vm, href));
    js_array_push(vm, a, JV_UNDEF);
    uint32_t o = idl_new(vm, IDL_URL, HK_URL);
    vm->objs[o].x = jv_obj(a);
    return jv_obj(o);
}
/* a URL object's href, and the places of its parts in it */
static void su_href(js_vm *vm, uint32_t o, vector<char> *h, url_parts *p) {
    vector<char> t;
    clear(*h);
    js_str_to_utf8(vm, jv_idx(js_array_get(vm, jv_idx(vm->objs[o].x), 0)), h);
    resize(t, 3 * len(*h) + 64);
    memset(p, 0, sizeof *p);
    url_parse(data(*h), len(*h), 0, 0, data(t), len(t), p);
}
static jv su_part(js_vm *vm, uint32_t o, int part) {
    if (part == URL_HREF) return js_array_get(vm, jv_idx(vm->objs[o].x), 0);
    vector<char> h, out;
    js_str_to_utf8(vm, jv_idx(js_array_get(vm, jv_idx(vm->objs[o].x), 0)), &h);
    script_url_part(data(h), len(h), part, &out);
    return len(out) ? sh_str(vm, data(out), len(out)) : jv_str(A_EMPTY);
}
static void su_fill(js_vm *vm, uint32_t a, const char *s, size_t n);
/* a part of a URL object set to a value, its searchParams told: 0 when the setter refused it (href's alone does) */
static int su_change(js_vm *vm, uint32_t o, int part, const vector<char> *v) {
    vector<char> h, out;
    url_parts p, q;
    uint32_t held = jv_idx(vm->objs[o].x);
    su_href(vm, o, &h, &p);
    push(h, 0);
    resize(out, len(h) + su_room(v));
    if (!url_set(data(h), &p, part, len(*v) ? data(*v) : "", len(*v), data(out), len(out), &q)) return 0;
    js_array_set(vm, held, 0, sh_str(vm, data(out), q.len));
    jv sp = js_array_get(vm, held, 1);
    if (jv_is_obj(sp) && (part == URL_HREF || part == URL_SEARCH)) {
        uint32_t a = jv_idx(vm->objs[jv_idx(sp)].x);
        js_array_set_length(vm, a, 1);
        if (q.query_start != URL_NONE) su_fill(vm, a, data(out) + q.query_start, q.query_end - q.query_start);
    }
    return 1;
}

/* ---- URLSearchParams: its URL (undefined for none), then its pairs' names and values in turn, in an array ---- */

static jv su_params_new(js_vm *vm, jv url) {
    uint32_t a = js_array_new(vm, 0), o = idl_new(vm, IDL_URLSearchParams, HK_PARAMS);
    js_array_push(vm, a, url);
    vm->objs[o].x = jv_obj(a);
    return jv_obj(o);
}
/* its i-th pair */
int script_url_pair(js_vm *vm, uint32_t o, uint32_t i, jv *k, jv *v) {
    uint32_t a = jv_idx(vm->objs[o].x);
    if (2 * (uint64_t)i + 2 >= vm->objs[a].b) return 0;
    *k = js_array_get(vm, a, 1 + 2 * i);
    *v = js_array_get(vm, a, 2 + 2 * i);
    return 1;
}
/* the pairs of a query (without its `?') put after those there are */
static void su_fill(js_vm *vm, uint32_t a, const char *s, size_t n) {
    size_t at = 0, name = 0, nn = 0, value = 0, vn = 0;
    vector<char> t;
    while (url_form_next(s, n, &at, &name, &nn, &value, &vn)) {
        resize(t, 3 * (nn > vn ? nn : vn) + 4);
        js_array_push(vm, a, sh_str(vm, data(t), url_form_decode(s + name, nn, data(t), len(t))));
        js_array_push(vm, a, sh_str(vm, data(t), url_form_decode(s + value, vn, data(t), len(t))));
    }
}
/* a list as application/x-www-form-urlencoded */
void script_params_text(js_vm *vm, uint32_t o, vector<char> *out) {
    uint32_t a = jv_idx(vm->objs[o].x), n = vm->objs[a].b;
    vector<char> t, e;
    clear(*out);
    for (uint32_t i = 1; i < n; i++) {
        if (i > 1) push(*out, i % 2 ? '&' : '=');
        clear(t);
        js_str_to_utf8(vm, jv_idx(js_array_get(vm, a, i)), &t);
        resize(e, 3 * len(t) + 4);
        size_t en = url_form_encode(len(t) ? data(t) : "", len(t), data(e), len(e));
        append_range(*out, data(e), en);
    }
}
/* a list changed: its URL's query is it */
static void su_told(js_vm *vm, uint32_t o) {
    jv url = js_array_get(vm, jv_idx(vm->objs[o].x), 0);
    if (!jv_is_obj(url)) return;
    uint32_t held = jv_idx(vm->objs[jv_idx(url)].x);
    vector<char> q, h, out;
    url_parts p, np;
    script_params_text(vm, o, &q);
    su_href(vm, jv_idx(url), &h, &p);
    push(h, 0);
    resize(out, len(h) + 3 * len(q) + 64);
    if (url_set(data(h), &p, URL_SEARCH, len(q) ? data(q) : "", len(q), data(out), len(out), &np)) js_array_set(vm, held, 0, sh_str(vm, data(out), np.len));
}
/* a sequence of pairs' names and values put after what a list has: 0 with an error thrown. All of it is converted
   first, then each member's length looked at, as Web IDL converts an argument before the constructor sees it */
static int su_sequence(js_vm *vm, uint32_t a, jv init) {
    vector<uint32_t> counts;
    vector<char> t;
    jv it = js_iter_of(vm, init), x = JV_UNDEF;
    if (vm->throwing) return 0;
    while (js_iter_step(vm, jv_idx(it), &x)) {
        if (!jv_is_obj(x)) { idl_throw(vm, "The provided value cannot be converted to a sequence."); return 0; }
        jv f = js_get(vm, x, JS_KEY_ITERATOR), y = JV_UNDEF;
        if (vm->throwing) return 0;
        if (!js_is_callable(vm, f)) { idl_throw(vm, "The object must have a callable @@iterator property."); return 0; }
        jv in = js_iter_of(vm, x);
        uint32_t n = 0;
        if (vm->throwing) return 0;
        while (js_iter_step(vm, jv_idx(in), &y)) {
            if (!su_usv(vm, y, &t)) return 0;
            /* (a member of more than two is refused below: what it holds past them is not kept) */
            if (n < 2) js_array_push(vm, a, su_str(vm, &t));
            n++;
        }
        if (vm->throwing) return 0;
        push(counts, n);
    }
    if (vm->throwing) return 0;
    for (size_t i = 0; i < len(counts); i++)
        if (counts[i] != 2) {
            idl_throw(vm, "Failed to construct 'URLSearchParams': Sequence initializer must only contain pair elements");
            return 0;
        }
    return 1;
}
/* an own enumerable property of o's whose key is a symbol */
static int su_symbol_key(js_vm *vm, uint32_t o) {
    uint32_t a = js_array_new(vm, 0), f;
    jv v;
    js_own_symbols(vm, o, a);
    for (uint32_t i = 0; i < vm->objs[a].b && !vm->throwing; i++)
        if (js_get_own(vm, o, JS_SYM_KEY | jv_idx(js_array_get(vm, a, i)), &v, &f) && !(f & JS_SHAPE_HIDDEN)) return 1;
    return 0;
}
/* a record's: its own enumerable properties; a name that is one already there (once both are strings of Unicode)
   gives that one its value */
static int su_record(js_vm *vm, uint32_t a, jv init) {
    uint32_t keys = js_array_new(vm, 0), o = jv_idx(init);
    vector<char> n, v;
    js_own_keys(vm, o, 1, keys);
    if (vm->throwing) return 0;
    for (uint32_t i = 0; i < vm->objs[keys].b; i++) {
        jv k = js_array_get(vm, keys, i), val = js_get(vm, init, js_atom(vm, jv_idx(k)));
        if (vm->throwing || !su_usv(vm, k, &n) || !su_usv(vm, val, &v)) return 0;
        jv name = su_str(vm, &n);
        uint32_t at = 0;
        /* (a name comes twice only when both had a lone surrogate) */
        if (memchr(data(n), (char)0xEF, len(n)))
            for (uint32_t q = 1; q < vm->objs[a].b && !at; q += 2) if (js_str_eq(vm, jv_idx(js_array_get(vm, a, q)), jv_idx(name))) at = q;
        if (at) { js_array_set(vm, a, at + 1, su_str(vm, &v)); continue; }
        js_array_push(vm, a, name);
        js_array_push(vm, a, su_str(vm, &v));
    }
    /* (the symbols come after the strings: a key that is one cannot be a string) */
    if (su_symbol_key(vm, o)) idl_throw(vm, "Cannot convert a Symbol value to a string");
    return !vm->throwing;
}
static jv su_params_make(js_vm *vm, jv init) {
    jv o = su_params_new(vm, JV_UNDEF);
    uint32_t a = jv_idx(vm->objs[jv_idx(o)].x);
    if (init == JV_UNDEF) return o;
    if (!jv_is_obj(init)) {
        vector<char> t;
        if (!su_usv(vm, init, &t)) return JV_HOLE;
        size_t from = len(t) && t[0] == '?' ? 1 : 0;
        if (len(t) > from) su_fill(vm, a, data(t) + from, len(t) - from);
        return o;
    }
    jv f = js_get(vm, init, JS_KEY_ITERATOR);
    if (vm->throwing) return JV_HOLE;
    if (!jv_is_nullish(f) && !js_is_callable(vm, f)) return idl_throw(vm, "@@iterator must be a callable.");
    int ok = jv_is_nullish(f) ? su_record(vm, a, init) : su_sequence(vm, a, init);
    return ok ? o : JV_HOLE;
}
/* the list sorted by its names' code units, those of a name in their order: merged, runs of twice the length each time */
static void su_sort(js_vm *vm, uint32_t a) {
    uint32_t n = (vm->objs[a].b - 1) / 2;
    vector<uint32_t> at, t;
    vector<jv> pairs;
    for (uint32_t i = 0; i < n; i++) {
        push(at, i);
        push(pairs, js_array_get(vm, a, 1 + 2 * i));
        push(pairs, js_array_get(vm, a, 2 + 2 * i));
    }
    resize(t, n);
    for (size_t w = 1; w < n; w *= 2) {
        for (size_t lo = 0; lo < n; lo += 2 * w) {
            size_t mid = lo + w < n ? lo + w : n, hi = lo + 2 * w < n ? lo + 2 * w : n, x = lo, y = mid, k = lo;
            while (x < mid || y < hi) {
                if (x < mid && (y >= hi || js_str_cmp(vm, jv_idx(pairs[2 * at[x]]), jv_idx(pairs[2 * at[y]])) <= 0)) t[k++] = at[x++];
                else t[k++] = at[y++];
            }
        }
        for (size_t i = 0; i < n; i++) at[i] = t[i];
    }
    for (uint32_t i = 0; i < n; i++) {
        js_array_set(vm, a, 1 + 2 * i, pairs[2 * at[i]]);
        js_array_set(vm, a, 2 + 2 * i, pairs[2 * at[i] + 1]);
    }
}
/* append, delete, get, getAll, has and set */
static jv su_params_op(js_vm *vm, uint32_t m, uint32_t o, jv a0, jv value) {
    int adds = m == URLSearchParams_append || m == URLSearchParams_set, removes = m == URLSearchParams_delete;
    uint32_t a = jv_idx(vm->objs[o].x), n = vm->objs[a].b;
    vector<char> t;
    if (!su_usv(vm, a0, &t)) return JV_HOLE;
    jv name = su_str(vm, &t);
    /* the value: append's and set's; delete's and has's when one is given, those of the name with it alone */
    int valued = adds || ((removes || m == URLSearchParams_has) && value != JV_UNDEF);
    if (valued) {
        if (!su_usv(vm, value, &t)) return JV_HOLE;
        value = su_str(vm, &t);
    }
    if (m == URLSearchParams_append) {
        js_array_push(vm, a, name);
        js_array_push(vm, a, value);
        su_told(vm, o);
        return JV_UNDEF;
    }
    uint32_t keep = 1, put = 0, all = m == URLSearchParams_getAll ? js_array_new(vm, 0) : 0;
    for (uint32_t i = 1; i + 1 < n; i += 2) {
        jv k = js_array_get(vm, a, i), v = js_array_get(vm, a, i + 1);
        int it = js_str_eq(vm, jv_idx(k), jv_idx(name)) && (!valued || adds || js_str_eq(vm, jv_idx(v), jv_idx(value)));
        if (it && m == URLSearchParams_get) return v;
        if (it && m == URLSearchParams_has) return JV_TRUE;
        if (it && all) js_array_push(vm, all, v);
        if (!removes && !adds) continue;
        /* set's first of the name takes the value; the others of it, and delete's, go */
        if (it && (removes || put)) continue;
        if (it) { v = value; put = 1; }
        js_array_set(vm, a, keep, k);
        js_array_set(vm, a, keep + 1, v);
        keep += 2;
    }
    if (m == URLSearchParams_get) return JV_NULL;
    if (m == URLSearchParams_has) return JV_FALSE;
    if (all) return jv_obj(all);
    js_array_set_length(vm, a, keep);
    if (adds && !put) {
        js_array_push(vm, a, name);
        js_array_push(vm, a, value);
    }
    su_told(vm, o);
    return JV_UNDEF;
}

/* ---- the members (src/script/idl/url.pl) ---- */

/* the part of a URL an attribute of URL's is: the facts give them in src/net/url.h's order */
static int su_which(uint32_t m) { return (int)(m - URL_href) + URL_HREF; }

/* a URL made of the arguments, URL()'s, parse()'s and canParse()'s */
static jv su_make(js_vm *vm, uint32_t m, uint32_t args, uint32_t argc) {
    vector<char> in, base, out;
    int based = argc > 1 && js_arg(vm, args, argc, 1) != JV_UNDEF, ok;
    if (!su_usv(vm, js_arg(vm, args, argc, 0), &in) || (based && !su_usv(vm, js_arg(vm, args, argc, 1), &base))) return JV_HOLE;
    if (based) ok = su_parse(&in, &base, &out);
    else ok = su_parse(&in, 0, &out);
    if (m == URL_static_canParse) return jv_bool(ok > 0);
    if (ok > 0) return su_new(vm, &out);
    return m == URL_static_parse ? JV_NULL : idl_throw(vm, ok < 0 ? "Invalid base URL" : "Invalid URL");
}
/* a URL's searchParams, one object */
static jv su_params_of(js_vm *vm, uint32_t o) {
    uint32_t held = jv_idx(vm->objs[o].x);
    jv sp = js_array_get(vm, held, 1);
    if (jv_is_obj(sp)) return sp;
    vector<char> h;
    url_parts p;
    su_href(vm, o, &h, &p);
    sp = su_params_new(vm, jv_obj(o));
    js_array_set(vm, held, 1, sp);
    if (p.query_start != URL_NONE) su_fill(vm, jv_idx(vm->objs[jv_idx(sp)].x), data(h) + p.query_start, p.query_end - p.query_start);
    return sp;
}

jv script_url_new(js_vm *vm, uint32_t m, uint32_t iface, uint32_t args, uint32_t argc, jv newt) {
    (void)iface;
    (void)newt;
    return m == URL_new ? su_make(vm, m, args, argc) : su_params_make(vm, js_arg(vm, args, argc, 0));
}
jv script_url_get(js_vm *vm, uint32_t m, uint32_t o) {
    if (m == URLSearchParams_size) return jv_num((vm->objs[jv_idx(vm->objs[o].x)].b - 1) / 2);
    if (m == URL_searchParams) return su_params_of(vm, o);
    return su_part(vm, o, su_which(m));
}
void script_url_set(js_vm *vm, uint32_t m, uint32_t o, jv v) {
    vector<char> t;
    if (!su_usv(vm, v, &t)) return;
    if (!su_change(vm, o, su_which(m), &t) && m == URL_href) idl_throw(vm, "Invalid URL");
}
jv script_url_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    vector<char> t;
    switch (m) {
    case URL_static_parse: case URL_static_canParse: return su_make(vm, m, args, argc);
    /* there is no Blob here, the one thing a blob: URL is made of */
    case URL_static_createObjectURL: return idl_throw(vm, "Overload resolution failed.");
    case URL_static_revokeObjectURL: return JV_UNDEF;
    case URL_toJSON: return su_part(vm, o, URL_HREF);
    case URLSearchParams_toString: script_params_text(vm, o, &t); return su_str(vm, &t);
    case URLSearchParams_sort: su_sort(vm, jv_idx(vm->objs[o].x)); su_told(vm, o); return JV_UNDEF;
    default: return su_params_op(vm, m, o, js_arg(vm, args, argc, 0), js_arg(vm, args, argc, 1));
    }
}
