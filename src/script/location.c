/* src/script/location.c -- the window's Location (HTML 7.2.4; src/script/idl/location.pl): the document's URL in its
   parts, each read live by src/net/url.c's getters and set by its setters, a set one a navigation to the URL it leaves
   (also when that is the URL there was, as Chromium has it; the same fragment alone does nothing). And what names it,
   window.location and document.location: an assignment to either is one to its href.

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
#include "idl.h"
#include "idl/location.h"

int sh_utf8(js_vm *vm, jv v, vector<char> *out);
/* links.c's: a part of a URL (URL_HREF ...) and a part set; a reference resolved against the document's base; one
   that is no URL as Chromium writes it in a message */
void script_url_part(const char *u, size_t n, int part, vector<char> *out);
int script_url_put(const char *u, size_t n, int part, const char *v, size_t vn, vector<char> *out);
int script_url_resolve(js_vm *vm, const char *s, size_t n, vector<char> *out);
void script_url_broken(js_vm *vm, const char *s, size_t n, vector<char> *out);

void sh_page_url_v(js_vm *vm, vector<char> *out);

/* its one object: the window's, the document's (its prototype may not be another: src/js/js.h) */
static jv sl_the(js_vm *vm) {
    struct js_host *h = vm->host;
    if (!h->location) {
        h->location = idl_new(vm, IDL_Location, 0);
        vm->objs[h->location].flags |= JO_FIXED_PROTO;
    }
    return jv_obj(h->location);
}
/* a member's error, a TypeError or (name) a DOMException: of the member that runs, or of href, which an assignment to
   window.location or document.location (the) is one to */
static jv sl_error(js_vm *vm, int the, const char *name, const vector<char> *msg) {
    vector<char> m;
    static const char href[] = "Failed to set the 'href' property on 'Location': ";
    if (the) append_range(m, href, strlen(href));
    append_range(m, data(*msg), len(*msg));
    push(m, 0);
    if (the) return name ? sh_dom_error(vm, name, data(m)) : js_throw_msg(vm, vm->type_error_proto, data(m));
    return name ? idl_throw_dom(vm, name, data(m)) : idl_throw(vm, data(m));
}
/* a SyntaxError for what a script gave, and why */
static jv sl_syntax(js_vm *vm, int the, const vector<char> *what, const char *why) {
    vector<char> msg;
    push(msg, '\'');
    append_range(msg, data(*what), len(*what));
    append_range(msg, why, strlen(why));
    return sl_error(vm, the, "SyntaxError", &msg);
}
/* a value as the string of a member: 0 with its error thrown */
static int sl_string(js_vm *vm, jv v, int the, vector<char> *out) {
    clear(*out);
    if (jv_is_sym(v)) {
        static const char no[] = "Cannot convert a Symbol value to a string";
        append_range(*out, no, strlen(no));
        sl_error(vm, the, 0, out);
        return 0;
    }
    return sh_utf8(vm, v, out);
}
/* the navigation href, assign() and replace() make: to a URL of the document's, or a SyntaxError */
static jv sl_go(js_vm *vm, jv v, int the) {
    vector<char> t, abs;
    if (!sl_string(vm, v, the, &t)) return JV_HOLE;
    if (!script_url_resolve(vm, data(t), len(t), &abs)) {
        script_url_broken(vm, data(t), len(t), &abs);
        return sl_syntax(vm, the, &abs, "' is not a valid URL.");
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
    vector<char> t, u, to;
    if (!sl_string(vm, v, 0, &t)) return JV_HOLE;
    sh_page_url_v(vm, &u);
    if (part == URL_HASH) {
        if (!sl_hash(&u, &t, &to)) return JV_UNDEF;
    } else {
        if (part == URL_PROTOCOL && !sl_scheme(&t)) return sl_syntax(vm, 0, &t, "' is an invalid protocol.");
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

/* ---- the members (src/script/idl/location.pl) ---- */

/* the part of the URL an attribute is (src/net/url.h) */
static int sl_part(uint32_t m) {
    switch (m) {
    case Location_protocol: return URL_PROTOCOL;
    case Location_host: return URL_HOST;
    case Location_hostname: return URL_HOSTNAME;
    case Location_port: return URL_PORT;
    case Location_pathname: return URL_PATHNAME;
    case Location_search: return URL_SEARCH;
    case Location_hash: return URL_HASH;
    case Location_origin: return URL_ORIGIN;
    default: return URL_HREF;
    }
}
static jv sl_read(js_vm *vm, int part) {
    vector<char> u, t;
    sh_page_url_v(vm, &u);
    script_url_part(data(u), len(u), part, &t);
    return sh_str(vm, len(t) ? data(t) : "", len(t));
}
/* the origins of the documents around this one's frame, the nearest first */
static jv sl_origins(js_vm *vm) {
    struct js_host *h = vm->host;
    uint32_t list = js_array_new(vm, 0);
    sh_frames *fr = h->fr;
    for (uint32_t k = h->frame; fr && k && k <= fr->n;) {
        k = fr->f[k].parent;
        const char *o = fr->f[k].origin_text;
        js_array_push(vm, list, sh_cstr(vm, o[0] ? o : "null"));
    }
    return sh_fixed_list(vm, IDL_DOMStringList, list);
}
jv script_location_get(js_vm *vm, uint32_t m, uint32_t o) {
    (void)o;
    if (m == window_location || m == Document_location) return sl_the(vm);
    return m == Location_ancestorOrigins ? sl_origins(vm) : sl_read(vm, sl_part(m));
}
void script_location_set(js_vm *vm, uint32_t m, uint32_t o, jv v) {
    (void)o;
    if (m == window_location || m == Document_location) sl_go(vm, v, 1);
    else if (m == Location_href) sl_go(vm, v, 0);
    else sl_set(vm, sl_part(m), v);
}
jv script_location_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    jv a0 = js_arg(vm, args, argc, 0);
    if (m == Location_valueOf) return jv_obj(o);
    if (m == Location_toString) return sl_read(vm, URL_HREF);
    if (m == Location_reload) {
        vector<char> u;
        sh_page_url_v(vm, &u);
        script_navigate(vm, SCRIPT_NAV_CAUSE_RELOAD, data(u), len(u));
        return JV_UNDEF;
    }
    if (m != DOMStringList_contains) return sl_go(vm, a0, 0);
    uint32_t s = js_to_string(vm, a0), a = jv_idx(vm->objs[o].x);
    if (!s) return JV_HOLE;
    for (uint32_t i = 0; i < vm->objs[a].b; i++) if (js_str_eq(vm, jv_idx(js_array_get(vm, a, i)), s)) return JV_TRUE;
    return JV_FALSE;
}
