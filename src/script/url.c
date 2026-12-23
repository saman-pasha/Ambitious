/* src/script/url.c -- URL and URLSearchParams (the URL standard's API, 6) over src/net/url.c's
   parser, getters, setters and form decoding.

   A URL object holds its href, a string of the engine's, and its searchParams once one was asked for;
   its parts are read from the href each time, by the parser. A URLSearchParams holds the URL it
   belongs to (none, for one a script made) and its pairs, strings of the engine's, in one array. A
   change to either is the other's at once: the list is parsed again when its URL's search or href is
   set, and written to the URL's query when it changes (a sort, and the deletion of what is not there,
   too: the query is serialized anew, as the standard has it).

   The messages are Chromium's (measured: tests/pages/url-api.html). What parses is what the URL
   standard says: Chromium's own parser differs from it in a few (docs/limitations.md). */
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

int sh_utf8(js_vm *vm, jv v, vector<char> *out);
void script_params_text(js_vm *vm, uint32_t o, vector<char> *out);
void script_url_part(const char *u, size_t n, int part, vector<char> *out);

/* the natives: an accessor's getter and setter are SU_GET and SU_SET with its part (URL_HREF ...) */
enum { SU_URL = SH_URL_FIRST, SU_CANPARSE, SU_PARSE, SU_CREATE, SU_REVOKE, SU_STRING, SU_PARAMS_OF, SU_GET, SU_SET = SU_GET + 16,
       SU_PARAMS = SU_SET + 16, SU_SIZE, SU_APPEND, SU_DELETE, SU_READ, SU_ALL, SU_HAS, SU_PUT, SU_SORT, SU_TEXT };
/* URL.prototype's accessors in Web IDL's order, each with its part; searchParams stands before hash */
static const struct { const char *name; int part; } su_parts[] = {
    { "origin", URL_ORIGIN }, { "protocol", URL_PROTOCOL }, { "username", URL_USERNAME }, { "password", URL_PASSWORD }, { "host", URL_HOST },
    { "hostname", URL_HOSTNAME }, { "port", URL_PORT }, { "pathname", URL_PATHNAME }, { "search", URL_SEARCH }, { "searchParams", -1 },
    { "hash", URL_HASH }, { "href", URL_HREF } };

static jv su_fail(js_vm *vm, const char *who, const char *what) {
    char msg[300];
    snprintf(msg, sizeof msg, "%s%s", who, what);
    return js_throw_msg(vm, vm->type_error_proto, msg);
}
static int su_is(const js_vm *vm, jv v, uint32_t kind) { return jv_is_obj(v) && vm->objs[jv_idx(v)].kind == JK_HOST && vm->objs[jv_idx(v)].c == kind; }
/* a value as a USVString, in UTF-8 (a lone surrogate U+FFFD): 0 with its error thrown, who a message's first words */
static int su_usv(js_vm *vm, jv v, const char *who, vector<char> *out) {
    clear(*out);
    if (jv_is_sym(v)) { su_fail(vm, who, "Cannot convert a Symbol value to a string"); return 0; }
    return sh_utf8(vm, v, out);
}
static jv su_str(js_vm *vm, const vector<char> *t) { return sh_str(vm, len(*t) ? data(*t) : "", len(*t)); }
/* fewer arguments than a method takes: Web IDL's TypeError */
static int su_few(js_vm *vm, const char *who, uint32_t need, uint32_t argc) {
    char msg[120];
    if (argc >= need) return 0;
    snprintf(msg, sizeof msg, "%u argument%s required, but only %u present.", need, need > 1 ? "s" : "", argc);
    su_fail(vm, who, msg);
    return 1;
}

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
    uint32_t o = js_obj_new(vm, JK_HOST, vm->web_protos[JW_URL]);
    vm->objs[o].c = HK_URL;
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
    uint32_t a = js_array_new(vm, 0), o = js_obj_new(vm, JK_HOST, vm->web_protos[JW_PARAMS]);
    js_array_push(vm, a, url);
    vm->objs[o].c = HK_PARAMS;
    vm->objs[o].x = jv_obj(a);
    return jv_obj(o);
}
uint32_t script_params_pairs(js_vm *vm, uint32_t o, uint32_t *first) {
    *first = 1;
    return jv_idx(vm->objs[o].x);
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
static int su_sequence(js_vm *vm, uint32_t a, jv init, const char *who) {
    vector<uint32_t> counts;
    vector<char> t;
    jv it = js_iter_of(vm, init), x = JV_UNDEF;
    if (vm->throwing) return 0;
    while (js_iter_step(vm, jv_idx(it), &x)) {
        if (!jv_is_obj(x)) { su_fail(vm, who, "The provided value cannot be converted to a sequence."); return 0; }
        jv f = js_get(vm, x, JS_KEY_ITERATOR), y = JV_UNDEF;
        if (vm->throwing) return 0;
        if (!js_is_callable(vm, f)) { su_fail(vm, who, "The object must have a callable @@iterator property."); return 0; }
        jv in = js_iter_of(vm, x);
        uint32_t n = 0;
        if (vm->throwing) return 0;
        while (js_iter_step(vm, jv_idx(in), &y)) {
            if (!su_usv(vm, y, who, &t)) return 0;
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
            su_fail(vm, who, "Failed to construct 'URLSearchParams': Sequence initializer must only contain pair elements");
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
static int su_record(js_vm *vm, uint32_t a, jv init, const char *who) {
    uint32_t keys = js_array_new(vm, 0), o = jv_idx(init);
    vector<char> n, v;
    js_own_keys(vm, o, 1, keys);
    if (vm->throwing) return 0;
    for (uint32_t i = 0; i < vm->objs[keys].b; i++) {
        jv k = js_array_get(vm, keys, i), val = js_get(vm, init, js_atom(vm, jv_idx(k)));
        if (vm->throwing || !su_usv(vm, k, who, &n) || !su_usv(vm, val, who, &v)) return 0;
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
    if (su_symbol_key(vm, o)) su_fail(vm, who, "Cannot convert a Symbol value to a string");
    return !vm->throwing;
}
static jv su_params_make(js_vm *vm, jv init) {
    static const char who[] = "Failed to construct 'URLSearchParams': ";
    jv o = su_params_new(vm, JV_UNDEF);
    uint32_t a = jv_idx(vm->objs[jv_idx(o)].x);
    if (init == JV_UNDEF) return o;
    if (!jv_is_obj(init)) {
        vector<char> t;
        if (!su_usv(vm, init, who, &t)) return JV_HOLE;
        size_t from = len(t) && t[0] == '?' ? 1 : 0;
        if (len(t) > from) su_fill(vm, a, data(t) + from, len(t) - from);
        return o;
    }
    jv f = js_get(vm, init, JS_KEY_ITERATOR);
    if (vm->throwing) return JV_HOLE;
    if (!jv_is_nullish(f) && !js_is_callable(vm, f)) return su_fail(vm, who, "@@iterator must be a callable.");
    int ok = jv_is_nullish(f) ? su_record(vm, a, init, who) : su_sequence(vm, a, init, who);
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
static jv su_params_op(js_vm *vm, uint32_t id, uint32_t o, uint32_t args, uint32_t argc) {
    static const char *const names[] = { "append", "delete", "get", "getAll", "has", "set" };
    uint32_t need = id == SU_APPEND || id == SU_PUT ? 2 : 1, a = jv_idx(vm->objs[o].x), n = vm->objs[a].b;
    char who[80];
    vector<char> t;
    snprintf(who, sizeof who, "Failed to execute '%s' on 'URLSearchParams': ", names[id - SU_APPEND]);
    if (su_few(vm, who, need, argc)) return JV_HOLE;
    if (!su_usv(vm, js_arg(vm, args, argc, 0), who, &t)) return JV_HOLE;
    jv name = su_str(vm, &t), value = js_arg(vm, args, argc, 1);
    /* the value: append's and set's; delete's and has's when one is given, those of the name with it alone */
    int valued = need == 2 || ((id == SU_DELETE || id == SU_HAS) && value != JV_UNDEF);
    if (valued) {
        if (!su_usv(vm, value, who, &t)) return JV_HOLE;
        value = su_str(vm, &t);
    }
    if (id == SU_APPEND) {
        js_array_push(vm, a, name);
        js_array_push(vm, a, value);
        su_told(vm, o);
        return JV_UNDEF;
    }
    uint32_t keep = 1, put = 0, all = id == SU_ALL ? js_array_new(vm, 0) : 0;
    for (uint32_t i = 1; i + 1 < n; i += 2) {
        jv k = js_array_get(vm, a, i), v = js_array_get(vm, a, i + 1);
        int it = js_str_eq(vm, jv_idx(k), jv_idx(name)) && (!valued || id == SU_PUT || js_str_eq(vm, jv_idx(v), jv_idx(value)));
        if (it && id == SU_READ) return v;
        if (it && id == SU_HAS) return JV_TRUE;
        if (it && id == SU_ALL) js_array_push(vm, all, v);
        if (id != SU_DELETE && id != SU_PUT) continue;
        /* set's first of the name takes the value; the others of it, and delete's, go */
        if (it && (id == SU_DELETE || put)) continue;
        if (it) { v = value; put = 1; }
        js_array_set(vm, a, keep, k);
        js_array_set(vm, a, keep + 1, v);
        keep += 2;
    }
    if (id == SU_READ) return JV_NULL;
    if (id == SU_HAS) return JV_FALSE;
    if (id == SU_ALL) return jv_obj(all);
    js_array_set_length(vm, a, keep);
    if (id == SU_PUT && !put) {
        js_array_push(vm, a, name);
        js_array_push(vm, a, value);
    }
    su_told(vm, o);
    return JV_UNDEF;
}

/* ---- the unit's natives ---- */

/* URL(), URL.parse and URL.canParse */
static jv su_make(js_vm *vm, uint32_t id, uint32_t args, uint32_t argc) {
    const char *who = id == SU_URL ? "Failed to construct 'URL': " : id == SU_PARSE ? "Failed to execute 'parse' on 'URL': " : "Failed to execute 'canParse' on 'URL': ";
    if (su_few(vm, who, 1, argc)) return JV_HOLE;
    vector<char> in, base, out;
    int based = argc > 1 && js_arg(vm, args, argc, 1) != JV_UNDEF, ok;
    if (!su_usv(vm, js_arg(vm, args, argc, 0), who, &in) || (based && !su_usv(vm, js_arg(vm, args, argc, 1), who, &base))) return JV_HOLE;
    if (based) ok = su_parse(&in, &base, &out);
    else ok = su_parse(&in, 0, &out);
    if (id == SU_CANPARSE) return jv_bool(ok > 0);
    if (ok > 0) return su_new(vm, &out);
    return id == SU_PARSE ? JV_NULL : su_fail(vm, who, ok < 0 ? "Invalid base URL" : "Invalid URL");
}
jv script_url_call(js_vm *vm, uint32_t id, jv thisv, uint32_t args, uint32_t argc, jv newt, int *handled) {
    static const char construct[] = "Please use the 'new' operator, this DOM object constructor cannot be called as a function.";
    jv a0 = js_arg(vm, args, argc, 0);
    vector<char> v;
    *handled = 1;
    if (id == SU_URL && !jv_is_obj(newt)) return su_fail(vm, "Failed to construct 'URL': ", construct);
    if (id == SU_PARAMS && !jv_is_obj(newt)) return su_fail(vm, "Failed to construct 'URLSearchParams': ", construct);
    if (id == SU_URL || id == SU_PARSE || id == SU_CANPARSE) return su_make(vm, id, args, argc);
    if (id == SU_PARAMS) return su_params_make(vm, a0);
    /* there is no Blob here, the one thing a blob: URL is made of */
    if (id == SU_CREATE) return su_few(vm, "Failed to execute 'createObjectURL' on 'URL': ", 1, argc) ? JV_HOLE : su_fail(vm, "Failed to execute 'createObjectURL' on 'URL': ", "Overload resolution failed.");
    if (id == SU_REVOKE) return su_few(vm, "Failed to execute 'revokeObjectURL' on 'URL': ", 1, argc) ? JV_HOLE : JV_UNDEF;
    if (!su_is(vm, thisv, id < SU_PARAMS ? HK_URL : HK_PARAMS)) return js_throw_msg(vm, vm->type_error_proto, "Illegal invocation");
    uint32_t o = jv_idx(thisv);
    if (id == SU_STRING) return su_part(vm, o, URL_HREF);
    if (id == SU_PARAMS_OF) {
        uint32_t held = jv_idx(vm->objs[o].x);
        jv sp = js_array_get(vm, held, 1);
        if (jv_is_obj(sp)) return sp;
        vector<char> h;
        url_parts p;
        su_href(vm, o, &h, &p);
        sp = su_params_new(vm, thisv);
        js_array_set(vm, held, 1, sp);
        if (p.query_start != URL_NONE) su_fill(vm, jv_idx(vm->objs[jv_idx(sp)].x), data(h) + p.query_start, p.query_end - p.query_start);
        return sp;
    }
    if (id >= SU_GET && id < SU_SET) return su_part(vm, o, (int)(id - SU_GET));
    if (id >= SU_SET && id < SU_PARAMS) {
        char who[80];
        const char *name = "href";
        for (size_t i = 0; i < sizeof su_parts / sizeof su_parts[0]; i++) if (su_parts[i].part == (int)(id - SU_SET)) name = su_parts[i].name;
        snprintf(who, sizeof who, "Failed to set the '%s' property on 'URL': ", name);
        if (!su_usv(vm, a0, who, &v)) return JV_HOLE;
        return su_change(vm, o, (int)(id - SU_SET), &v) || id != SU_SET + URL_HREF ? JV_UNDEF : su_fail(vm, who, "Invalid URL");
    }
    uint32_t a = jv_idx(vm->objs[o].x);
    if (id == SU_SIZE) return jv_num((vm->objs[a].b - 1) / 2);
    if (id == SU_TEXT) { script_params_text(vm, o, &v); return su_str(vm, &v); }
    if (id == SU_SORT) { su_sort(vm, a); su_told(vm, o); return JV_UNDEF; }
    return su_params_op(vm, id, o, args, argc);
}

/* ---- the globals: every member of the two interfaces, in Web IDL's order ---- */

static void su_method(js_vm *vm, uint32_t o, const char *name, uint32_t id, uint32_t arity) {
    uint32_t a = js_atom_ascii(vm, name);
    js_define(vm, o, a, jv_obj(js_native_new(vm, id, a, arity)), 0);
}
static void su_accessor(js_vm *vm, uint32_t o, const char *name, uint32_t get, uint32_t set) {
    uint32_t a = js_atom_ascii(vm, name);
    jv g = jv_obj(js_native_new(vm, get, a, 0)), s = JV_UNDEF;
    if (set) s = jv_obj(js_native_new(vm, set, a, 1));
    js_define_accessor(vm, o, a, g, s, 0);
}
void script_url_setup(js_vm *vm) {
    uint32_t up = js_obj_new(vm, JK_PLAIN, vm->object_proto), pp = js_obj_new(vm, JK_PLAIN, vm->object_proto);
    vm->web_protos[JW_URL] = up;
    vm->web_protos[JW_PARAMS] = pp;
    for (size_t i = 0; i < sizeof su_parts / sizeof su_parts[0]; i++) {
        int part = su_parts[i].part;
        if (part < 0) su_accessor(vm, up, su_parts[i].name, SU_PARAMS_OF, 0);
        else su_accessor(vm, up, su_parts[i].name, SU_GET + (uint32_t)part, part == URL_ORIGIN ? 0 : SU_SET + (uint32_t)part);
    }
    su_method(vm, up, "toJSON", SU_STRING, 0);
    su_method(vm, up, "toString", SU_STRING, 0);
    uint32_t uc = sh_interface(vm, "URL", SU_URL, up);
    vm->objs[uc].b = 1;
    su_method(vm, uc, "canParse", SU_CANPARSE, 1);
    su_method(vm, uc, "parse", SU_PARSE, 1);
    su_method(vm, uc, "createObjectURL", SU_CREATE, 1);
    su_method(vm, uc, "revokeObjectURL", SU_REVOKE, 1);
    js_define(vm, vm->global, js_atom_ascii(vm, "webkitURL"), jv_obj(uc), JS_SHAPE_HIDDEN);
    js_define(vm, up, JS_SYM_KEY | JSYM_TO_STRING_TAG, sh_cstr(vm, "URL"), JS_SHAPE_HIDDEN | JS_SHAPE_READONLY);
    su_accessor(vm, pp, "size", SU_SIZE, 0);
    static const struct { const char *name; uint32_t id, arity; } methods[] = {
        { "append", SU_APPEND, 2 }, { "delete", SU_DELETE, 1 }, { "get", SU_READ, 1 }, { "getAll", SU_ALL, 1 }, { "has", SU_HAS, 1 },
        { "set", SU_PUT, 2 }, { "sort", SU_SORT, 0 }, { "toString", SU_TEXT, 0 } };
    for (size_t i = 0; i < sizeof methods / sizeof methods[0]; i++) su_method(vm, pp, methods[i].name, methods[i].id, methods[i].arity);
    script_pairs_setup(vm, HK_PARAMS, pp);
    sh_interface(vm, "URLSearchParams", SU_PARAMS, pp);
    js_define(vm, pp, JS_SYM_KEY | JSYM_TO_STRING_TAG, sh_cstr(vm, "URLSearchParams"), JS_SHAPE_HIDDEN | JS_SHAPE_READONLY);
}
