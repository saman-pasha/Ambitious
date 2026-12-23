/* src/script/location.c -- the window's Location (HTML 7.2.4): the document's URL in its parts, each read
   live by src/net/url.c's getters and set by its setters, a set one a navigation to the URL it leaves (also
   when that is the URL there was, as Chromium has it; the same fragment alone does nothing). Every member is
   the object's own and may not be taken off it, an accessor or a method the object alone answers. And what
   names it, window.location and document.location: an assignment to either is one to its href.

   Its ancestorOrigins is the origins of the frames' documents around it, a DOMStringList. */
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
/* links.c's: a part of a URL (URL_HREF ...) and a part set; a reference resolved against the document's base; one
   that is no URL as Chromium writes it in a message */
void script_url_part(const char *u, size_t n, int part, vector<char> *out);
int script_url_put(const char *u, size_t n, int part, const char *v, size_t vn, vector<char> *out);
int script_url_resolve(js_vm *vm, const char *s, size_t n, vector<char> *out);
void script_url_broken(js_vm *vm, const char *s, size_t n, vector<char> *out);

enum { SL_ASSIGN = SH_LOCATION_FIRST, SL_REPLACE, SL_RELOAD, SL_STRING, SL_VALUEOF, SL_ORIGINS, SL_ITEM, SL_CONTAINS, SL_THE, SL_THE_SET, SL_ILLEGAL,
       SL_GET, SL_SET = SL_GET + 16 };
/* the parts, in Web IDL's order */
static const struct { const char *name; int part; } sl_parts[] = {
    { "href", URL_HREF }, { "origin", URL_ORIGIN }, { "protocol", URL_PROTOCOL }, { "host", URL_HOST }, { "hostname", URL_HOSTNAME }, { "port", URL_PORT },
    { "pathname", URL_PATHNAME }, { "search", URL_SEARCH }, { "hash", URL_HASH } };

static void sl_url(js_vm *vm, vector<char> *out) {
    char u[8400];
    sh_page_url(vm, u, sizeof u);
    clear(*out);
    append_range(*out, u, strlen(u));
}
static jv sl_syntax(js_vm *vm, const char *who, const vector<char> *what, const char *why) {
    vector<char> msg;
    append_range(msg, who, strlen(who));
    push(msg, '\'');
    append_range(msg, data(*what), len(*what));
    append_range(msg, why, strlen(why));
    push(msg, 0);
    return sh_dom_error(vm, "SyntaxError", data(msg));
}
/* a value as the string of a member: 0 with its error thrown */
static int sl_string(js_vm *vm, jv v, const char *who, vector<char> *out) {
    clear(*out);
    if (jv_is_sym(v)) {
        char msg[160];
        snprintf(msg, sizeof msg, "%sCannot convert a Symbol value to a string", who);
        js_throw_msg(vm, vm->type_error_proto, msg);
        return 0;
    }
    return sh_utf8(vm, v, out);
}
/* the navigation href, assign() and replace() make: to a URL of the document's, or a SyntaxError */
static jv sl_go(js_vm *vm, jv v, const char *who) {
    vector<char> t, abs;
    if (!sl_string(vm, v, who, &t)) return JV_HOLE;
    if (!script_url_resolve(vm, data(t), len(t), &abs)) {
        script_url_broken(vm, data(t), len(t), &abs);
        return sl_syntax(vm, who, &abs, "' is not a valid URL.");
    }
    script_navigate(vm, SCRIPT_NAV_CAUSE_LOCATION, data(abs), len(abs));
    return JV_UNDEF;
}
/* the document's URL with another fragment (its `#' kept when that is empty): 1, 0 when it is the one there is */
static int sl_hash(const vector<char> *u, const vector<char> *v, vector<char> *out) {
    vector<char> was, now;
    size_t cut = 0, from = len(*v) && (*v)[0] == '#' ? 1 : 0;
    while (cut < len(*u) && (*u)[cut] != '#') cut++;
    clear(*out);
    append_range(*out, data(*u), cut);
    push(*out, '#');
    append_range(*out, data(*v) + from, len(*v) - from);
    script_url_part(data(*u), len(*u), URL_HASH, &was);
    script_url_part(data(*out), len(*out), URL_HASH, &now);
    return len(was) != len(now) || (len(was) && memcmp(data(was), data(now), len(was)) != 0);
}
/* a scheme that may be given to protocol: a letter, then letters, digits, `+', `-' and `.', to a `:' or the end */
static int sl_scheme(const vector<char> *v) {
    size_t i = 0;
    for (; i < len(*v) && (*v)[i] != ':'; i++) {
        char c = (*v)[i];
        int letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        if (!letter && (!i || !((c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.'))) return 0;
    }
    return i > 0;
}
static jv sl_set(js_vm *vm, int part, jv v) {
    char who[80];
    const char *name = "href";
    for (size_t i = 0; i < sizeof sl_parts / sizeof sl_parts[0]; i++) if (sl_parts[i].part == part) name = sl_parts[i].name;
    snprintf(who, sizeof who, "Failed to set the '%s' property on 'Location': ", name);
    if (part == URL_HREF) return sl_go(vm, v, who);
    vector<char> t, u, to;
    if (!sl_string(vm, v, who, &t)) return JV_HOLE;
    sl_url(vm, &u);
    if (part == URL_HASH) {
        if (!sl_hash(&u, &t, &to)) return JV_UNDEF;
    } else {
        if (part == URL_PROTOCOL && !sl_scheme(&t)) return sl_syntax(vm, who, &t, "' is an invalid protocol.");
        if (!script_url_put(data(u), len(u), part, data(t), len(t), &to)) {
            clear(to);
            append_range(to, data(u), len(u));
        }
        /* an empty query keeps its `?', as Chromium's */
        if (part == URL_SEARCH && (!len(t) || (len(t) == 1 && t[0] == '?'))) {
            vector<char> whole;
            size_t cut = 0;
            while (cut < len(to) && to[cut] != '#') cut++;
            append_range(whole, data(to), cut);
            push(whole, '?');
            append_range(whole, data(to) + cut, len(to) - cut);
            clear(to);
            append_range(to, data(whole), len(whole));
        }
    }
    script_navigate(vm, SCRIPT_NAV_CAUSE_LOCATION, data(to), len(to));
    return JV_UNDEF;
}

/* ---- ancestorOrigins (HTML 7.2.4), a DOMStringList (2.5.2) ---- */

static jv sl_origins(js_vm *vm) {
    struct js_host *h = vm->host;
    uint32_t list = js_obj_new(vm, JK_PLAIN, h->protos[HP_STRINGLIST]), n = 0;
    sh_frames *fr = h->fr;
    for (uint32_t k = h->frame; fr && k && k <= fr->n; n++) {
        k = fr->f[k].parent;
        const char *o = fr->f[k].origin_text;
        jv v = sh_cstr(vm, o[0] ? o : "null");
        js_define(vm, list, js_atom(vm, js_num_to_str(vm, n)), v, JS_SHAPE_READONLY);
    }
    js_define(vm, list, A_LENGTH, jv_num(n), JS_SHAPE_HIDDEN | JS_SHAPE_READONLY);
    return jv_obj(list);
}
static jv sl_list(js_vm *vm, uint32_t id, jv thisv, uint32_t args, uint32_t argc) {
    if (!argc) return js_throw_msg(vm, vm->type_error_proto, id == SL_ITEM ? "Failed to execute 'item' on 'DOMStringList': 1 argument required, but only 0 present."
                                                                          : "Failed to execute 'contains' on 'DOMStringList': 1 argument required, but only 0 present.");
    if (!jv_is_obj(thisv)) return js_throw_msg(vm, vm->type_error_proto, "Illegal invocation");
    double n = js_to_number(vm, js_get(vm, thisv, A_LENGTH));
    if (id == SL_ITEM) {
        double i = js_to_number(vm, js_arg(vm, args, argc, 0));
        if (vm->throwing) return JV_HOLE;
        i = i == i ? (double)(uint32_t)(int64_t)i : 0;
        return i < n ? js_get(vm, thisv, js_atom(vm, js_num_to_str(vm, i))) : JV_NULL;
    }
    uint32_t s = js_to_string(vm, js_arg(vm, args, argc, 0));
    if (!s) return JV_HOLE;
    for (double i = 0; i < n; i++) {
        jv x = js_get(vm, thisv, js_atom(vm, js_num_to_str(vm, i)));
        if (jv_is_str(x) && js_str_eq(vm, jv_idx(x), s)) return JV_TRUE;
    }
    return JV_FALSE;
}

jv script_location_call(js_vm *vm, uint32_t id, jv thisv, uint32_t args, uint32_t argc, int *handled) {
    struct js_host *h = vm->host;
    vector<char> u, t;
    *handled = 1;
    if (id == SL_ILLEGAL) return js_throw_msg(vm, vm->type_error_proto, "Illegal constructor");
    if (id == SL_THE) return jv_obj(h->location);
    if (id == SL_THE_SET) return sl_set(vm, URL_HREF, js_arg(vm, args, argc, 0));
    if (id == SL_ITEM || id == SL_CONTAINS) return sl_list(vm, id, thisv, args, argc);
    if (thisv != jv_obj(h->location)) return js_throw_msg(vm, vm->type_error_proto, "Illegal invocation");
    if (id == SL_VALUEOF) return thisv;
    if (id == SL_ORIGINS) {
        /* one object, until the page goes */
        jv o;
        uint32_t f, key = js_atom_ascii(vm, "\001origins");
        if (js_get_own(vm, h->protos[HP_STRINGLIST], key, &o, &f)) return o;
        o = sl_origins(vm);
        js_define(vm, h->protos[HP_STRINGLIST], key, o, JS_SHAPE_HIDDEN);
        return o;
    }
    if (id == SL_ASSIGN || id == SL_REPLACE) {
        const char *who = id == SL_ASSIGN ? "Failed to execute 'assign' on 'Location': " : "Failed to execute 'replace' on 'Location': ";
        if (argc) return sl_go(vm, js_arg(vm, args, argc, 0), who);
        char msg[120];
        snprintf(msg, sizeof msg, "%s1 argument required, but only 0 present.", who);
        return js_throw_msg(vm, vm->type_error_proto, msg);
    }
    if (id >= SL_SET) return sl_set(vm, (int)(id - SL_SET), js_arg(vm, args, argc, 0));
    sl_url(vm, &u);
    if (id == SL_RELOAD) { script_navigate(vm, SCRIPT_NAV_CAUSE_RELOAD, data(u), len(u)); return JV_UNDEF; }
    script_url_part(data(u), len(u), id == SL_STRING ? URL_HREF : (int)(id - SL_GET), &t);
    return sh_str(vm, len(t) ? data(t) : "", len(t));
}

/* ---- the window's and the document's: every member, in Chromium's order ---- */

static void sl_method(js_vm *vm, uint32_t o, const char *name, uint32_t id, uint32_t arity, uint32_t flags) {
    uint32_t a = js_atom_ascii(vm, name);
    js_define(vm, o, a, jv_obj(js_native_new(vm, id, a, arity)), flags);
}
static void sl_accessor(js_vm *vm, uint32_t o, const char *name, uint32_t get, uint32_t set) {
    uint32_t a = js_atom_ascii(vm, name);
    jv g = jv_obj(js_native_new(vm, get, a, 0)), s = JV_UNDEF;
    if (set) s = jv_obj(js_native_new(vm, set, a, 1));
    js_define_accessor(vm, o, a, g, s, JS_SHAPE_FIXED);
}
void script_location_setup(js_vm *vm) {
    struct js_host *h = vm->host;
    uint32_t p = js_obj_new(vm, JK_PLAIN, vm->object_proto), l = js_obj_new(vm, JK_PLAIN, vm->object_proto), loc = js_obj_new(vm, JK_PLAIN, p);
    h->protos[HP_STRINGLIST] = l;
    h->location = loc;
    sl_method(vm, loc, "valueOf", SL_VALUEOF, 0, JS_SHAPE_PROTO);
    sl_accessor(vm, loc, "ancestorOrigins", SL_ORIGINS, 0);
    for (size_t i = 0; i < sizeof sl_parts / sizeof sl_parts[0]; i++)
        sl_accessor(vm, loc, sl_parts[i].name, SL_GET + (uint32_t)sl_parts[i].part, sl_parts[i].part == URL_ORIGIN ? 0 : SL_SET + (uint32_t)sl_parts[i].part);
    sl_method(vm, loc, "assign", SL_ASSIGN, 1, JS_SHAPE_READONLY | JS_SHAPE_FIXED);
    sl_method(vm, loc, "reload", SL_RELOAD, 0, JS_SHAPE_READONLY | JS_SHAPE_FIXED);
    sl_method(vm, loc, "replace", SL_REPLACE, 1, JS_SHAPE_READONLY | JS_SHAPE_FIXED);
    sl_method(vm, loc, "toString", SL_STRING, 0, JS_SHAPE_READONLY | JS_SHAPE_FIXED);
    js_define(vm, loc, JS_SYM_KEY | JSYM_TO_PRIMITIVE, JV_UNDEF, JS_SHAPE_PROTO);
    js_define(vm, p, JS_SYM_KEY | JSYM_TO_STRING_TAG, sh_cstr(vm, "Location"), JS_SHAPE_HIDDEN | JS_SHAPE_READONLY);
    sh_interface(vm, "Location", SL_ILLEGAL, p);
    sl_method(vm, l, "contains", SL_CONTAINS, 1, 0);
    sl_method(vm, l, "item", SL_ITEM, 1, 0);
    js_define(vm, l, JS_KEY_ITERATOR, js_get(vm, jv_obj(vm->array_proto), JS_KEY_ITERATOR), JS_SHAPE_HIDDEN);
    js_define(vm, l, JS_SYM_KEY | JSYM_TO_STRING_TAG, sh_cstr(vm, "DOMStringList"), JS_SHAPE_HIDDEN | JS_SHAPE_READONLY);
    sh_interface(vm, "DOMStringList", SL_ILLEGAL, l);
    sl_accessor(vm, vm->global, "location", SL_THE, SL_THE_SET);
    jv doc = sh_wrap(vm, 1);
    if (jv_is_obj(doc)) sl_accessor(vm, jv_idx(doc), "location", SL_THE, SL_THE_SET);
}
