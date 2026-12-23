/* src/script/fetch.c -- the network a page's scripts reach: fetch() with Request,
   Response and Headers (Fetch), and XMLHttpRequest (XHR), through the loader
   (src/net/), in virtual time.

   A REQUEST is made when a script asks: its URL resolved against the page's, its method,
   header lines and body as the script gave them, its modes (its mode, credentials, redirect
   and cache modes), fetched by the loader's net_fetch_as. Its answer is a host task on the
   timers' queue, 1 ms of virtual time later, as a response comes from the network: a timeout
   of 0 the script set before runs first. fetch's promise is settled then, an asynchronous
   XMLHttpRequest's events fired then; a synchronous one's before send() returns. A request that
   can be ended meanwhile (an XMLHttpRequest, one with an AbortSignal) and that was slow to be
   answered waits behind the timers due while it was: one of them may abort it.

   THE ORIGIN'S RULES are the loader's (src/net/cors.c): another origin's answer is given when
   its server says it may be, asked first by a preflight when the request is one no form could
   make; in no-cors mode it is opaque, its status 0 and no body to read. What fetch refuses
   before any request is here, in Blink's order: another origin in same-origin mode, a redirect
   mode that no-cors does not take, a scheme that is not fetched. Each refusal, and each HTTP
   error, writes the lines Chromium's console does (src/script/cors.c), at the moment the
   answer comes.

   HEADERS. A Headers object's list keeps the names as they were given (they are sent so) and
   gives them in lower case, sorted, one name's values joined. Its guard says what it takes: a
   request's not the names a browser keeps for itself, a no-cors request's only the few any
   form could send, a response's no cookie. A response's are what its page may read of them,
   the loader's own lines of it.

   What is simplified: a response's body is whole when it comes, no stream. Each request a script made is a record of the runtime
   (script_request/5 ...): what asked, the method, the URL, how it ended, the loader's record
   of it. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
#include <vector.pl>
#include <amb.pl>
#include "../net/url.h"
amb_interface(dom);
amb_interface(net);
amb_interface(script);
#include "../net/ask.h"
#include "../js/js.h"
#include "host.h"
#include "script.h"
#include "idl.h"
#include "idl/abort.h"
#include "idl/xhr.h"

/* script.c's and input.c's, which take a vector */
int sh_utf8(js_vm *vm, jv v, vector<char> *out);
void script_formdata_body(js_vm *vm, uint32_t owner, vector<char> *out, char *ctype, size_t cap);
/* cors.c's: a response's header lines its page may read, its status text */
void script_response_lines(const net_loader *l, uint32_t res, vector<char> *out);
void script_status_text(const net_loader *l, uint32_t res, vector<char> *out);

/* the natives of this unit */
enum {
    SF_FETCH = SH_FETCH_FIRST, SF_RESPONSE, SF_RESPONSE_ERROR, SF_RS_TEXT, SF_RS_JSON, SF_RS_BUFFER, SF_RS_CLONE,
    SF_HEADERS, SF_H_GET, SF_H_SET, SF_H_APPEND, SF_H_HAS, SF_H_DELETE, SF_H_FOREACH, SF_H_ENTRIES, SF_H_KEYS, SF_H_VALUES,
    SF_REQUEST, SF_RQ_CLONE, SF_RQ_TEXT, SF_H_COOKIES, SF_RESPONSE_REDIRECT, SF_RESPONSE_JSON, SF_N
};
/* a request's kind; its mode and credentials mode, as sf_modes and sf_creds name them; its redirect
   and cache modes are the loader's (src/net/ask.h) */
enum { SR_FETCH = 1, SR_XHR, SR_OBJECT, SR_BODY };
enum { SM_CORS, SM_NO_CORS, SM_SAME_ORIGIN, SM_NAVIGATE };
enum { SC_SAME_ORIGIN, SC_OMIT, SC_INCLUDE };
static const char *const sf_modes[4] = { "cors", "no-cors", "same-origin", "navigate" };
static const char *const sf_creds[3] = { "same-origin", "omit", "include" };
static const char *const sf_redirs[3] = { "follow", "error", "manual" };                                          /* ASK_FOLLOW ... */
static const char *const sf_caches[6] = { "default", "no-store", "reload", "no-cache", "force-cache", "only-if-cached" };   /* ASK_DEFAULT ... */
/* a response's type */
enum { ST_BASIC, ST_CORS, ST_OPAQUE, ST_DEFAULT, ST_ERROR, ST_OPAQUEREDIRECT };
/* XMLHttpRequest's responseType */
enum { RT_TEXT, RT_JSON, RT_ARRAYBUFFER, RT_BLOB, RT_DOCUMENT };
static const char *const sf_rtypes[5] = { "", "json", "arraybuffer", "blob", "document" };
/* a request's flags */
#define SRF_SENT 1u
#define SRF_ABORTED 2u
#define SRF_DONE 4u
#define SRF_READ 8u            /* a Request's body read */
#define SRF_SAME_MODE 32u      /* refused before it was asked: another origin in same-origin mode */
#define SRF_REDIR_MODE 64u     /* ... a no-cors request whose redirect mode is not follow */
#define SRF_SCHEME 128u        /* ... a URL whose scheme is not fetched */
#define SRF_CREDENTIALS 256u   /* an XMLHttpRequest's withCredentials */
#define SRF_UPLOAD 512u        /* ... whose upload was listened to when it was sent */
#define SRF_BODY 1024u         /* a Request with a body */
#define SRF_TOLD 2048u         /* an XMLHttpRequest whose upload's events are told */

/* ---- the network text ---- */

static uint32_t sf_put(struct js_host *h, const char *p, size_t n) {
    uint32_t off = (uint32_t)len(h->ntext);
    append_range(h->ntext, p, n);
    return off;
}
static jv sf_text(js_vm *vm, uint32_t off, uint32_t n) { return sh_str(vm, data(vm->host->ntext) + off, n); }
static int sf_ci_eq(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        char x = a[i] >= 'A' && a[i] <= 'Z' ? (char)(a[i] + 32) : a[i], y = b[i] >= 'A' && b[i] <= 'Z' ? (char)(b[i] + 32) : b[i];
        if (x != y) return 0;
    }
    return 1;
}
static int sf_ws(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

/* a message of the browser's own on the console, as Chromium writes it: an error */
static void sf_console(js_vm *vm, const char *msg) { script_console_error(vm, msg, strlen(msg)); }

/* a value as bytes, one a character (Web IDL's ByteString), into out: 0 when its conversion threw,
   or it has a character past U+00FF (the error's words after who, a caller's "Failed to ...: ") */
static int sf_bytes(js_vm *vm, jv v, vector<char> *out, const char *who) {
    clear(out);
    uint32_t s = jv_is_str(v) ? jv_idx(v) : js_to_string(vm, v);
    if (!s && vm->throwing) return 0;
    js_str_flatten(vm, s);
    uint32_t n = vm->strs[s].len;
    for (uint32_t i = 0; i < n; i++) {
        uint16_t c = js_str_at(vm, s, i);
        if (c > 255) {
            char msg[300];
            snprintf(msg, sizeof msg, "%sString contains non ISO-8859-1 code point.", who);
            js_throw_msg(vm, vm->type_error_proto, msg);
            return 0;
        }
        push(out, (char)(uint8_t)c);
    }
    return 1;
}
/* bytes as a string, a character each */
static jv sf_latin(js_vm *vm, const char *p, size_t n) {
    vector<uint16_t> u;
    for (size_t i = 0; i < n; i++) push(u, (uint16_t)(uint8_t)p[i]);
    return jv_str(js_str_new(vm, data(u), len(u)));
}
/* an enumeration's value by its name, from a RequestInit's member: -1 with a TypeError thrown */
static int sf_enum(js_vm *vm, jv v, const char *const *names, int count, const char *who, const char *member, const char *type) {
    vector<char> t;
    if (!sh_utf8(vm, v, &t)) return -1;
    for (int i = 0; i < count; i++) if (len(t) == strlen(names[i]) && memcmp(data(t), names[i], len(t)) == 0) return i;
    char msg[600];
    snprintf(msg, sizeof msg, "%sFailed to read the '%s' property from 'RequestInit': The provided value '%.*s' is not a valid enum value of type %s.",
             who, member, (int)(len(t) < 200 ? len(t) : 200), data(t), type);
    js_throw_msg(vm, vm->type_error_proto, msg);
    return -1;
}

/* ---- the origin's rules ---- */

/* the scheme of a URL: 1 http or https, 2 data, 3 blob, 0 another */
static int sf_scheme(const char *u) {
    if (strncmp(u, "http:", 5) == 0 || strncmp(u, "https:", 6) == 0) return 1;
    if (strncmp(u, "data:", 5) == 0) return 2;
    if (strncmp(u, "blob:", 5) == 0) return 3;
    return 0;
}
/* the page's origin, serialized (null for a file: page's), and whether a URL is of it */
static void sf_page_origin(js_vm *vm, char *out, size_t cap) {
    struct js_host *h = vm->host;
    amb_span o = h->nt->resource[h->page].origin;
    snprintf(out, cap, "%.*s", (int)o.len, text_ptr(h->nt, o));
    if (!out[0]) snprintf(out, cap, "null");
}
static int sf_same_origin(js_vm *vm, const char *url) {
    char a[600], b[600];
    sf_page_origin(vm, a, sizeof a);
    if (!net_url_origin(url, b, sizeof b)) return 0;
    return strcmp(a, "null") != 0 && strcmp(a, b) == 0;
}

/* ---- the records ---- */

/* the runtime's record of a request: who asked, what, how it ended */
static uint32_t sf_rec(js_vm *vm, uint32_t api, const char *method, const char *url, uint32_t resource, uint32_t status,
                       script_req_outcome oc, int cross) {
    struct js_host *h = vm->host;
    amb_span m = text_add(h->rt, method, strlen(method));
    amb_span u = text_add(h->rt, url, strlen(url));
    script_request_h r = request_new(h->rt);
    h->rt->request[r.index].run = vm->cur_run;
    h->rt->request[r.index].api = (script_api)api;
    h->rt->request[r.index].method = m;
    h->rt->request[r.index].url = u;
    net_resource_h none = { 0, 0, 0 };
    h->rt->request[r.index].resource = resource ? resource_handle(h->nt, resource) : none;
    h->rt->request[r.index].status = status;
    h->rt->request[r.index].outcome = oc;
    h->rt->request[r.index].cross = (uint8_t)(cross ? 1 : 0);
    return r.index;
}

/* a host object of this unit: its kind, its prototype, its record */
static jv sf_obj(js_vm *vm, uint32_t kind, uint32_t proto, uint32_t rec) {
    uint32_t o = js_obj_new(vm, JK_HOST, vm->host->protos[proto]);
    vm->objs[o].a = rec;
    vm->objs[o].c = kind;
    vm->objs[o].flags |= JO_EXOTIC | JO_NAMES_FIRST;
    return jv_obj(o);
}
static int sf_is(js_vm *vm, jv v, uint32_t kind) { return jv_is_obj(v) && vm->objs[jv_idx(v)].kind == JK_HOST && vm->objs[jv_idx(v)].c == kind; }

/* ---- Headers (Fetch 5.2): an object's list of names and values, in the host's hdrs: its first
   entry's place plus one in the object's a, its last's in its x; its guard in its b ---- */

static void sf_hdr_add(js_vm *vm, uint32_t o, const char *n, size_t nn, const char *v, size_t vn) {
    struct js_host *h = vm->host;
    /* the value's leading and trailing white space is not its */
    while (vn && sf_ws(v[vn - 1])) vn--;
    while (vn && sf_ws(v[0])) { v++; vn--; }
    sh_hdr e;
    e.next = 0;
    e.noff = sf_put(h, n, nn);
    e.nlen = (uint32_t)nn;
    e.voff = sf_put(h, v, vn);
    e.vlen = (uint32_t)vn;
    e.live = 1;
    push(h->hdrs, e);
    uint32_t k = (uint32_t)len(h->hdrs);
    if (vm->objs[o].a) h->hdrs[(uint32_t)jv_dbl(vm->objs[o].x) - 1].next = k;
    else vm->objs[o].a = k;
    vm->objs[o].x = jv_num(k);
}
static void sf_hdr_del(js_vm *vm, uint32_t o, const char *n, size_t nn) {
    struct js_host *h = vm->host;
    for (uint32_t i = vm->objs[o].a; i; i = h->hdrs[i - 1].next) {
        sh_hdr e = h->hdrs[i - 1];
        if (e.live && e.nlen == nn && sf_ci_eq(data(h->ntext) + e.noff, n, nn)) h->hdrs[i - 1].live = 0;
    }
}
/* the values of a name, joined by ", " (Fetch's get), into out: 0 when it has none */
static int sf_hdr_get(js_vm *vm, uint32_t o, const char *n, size_t nn, vector<char> *out) {
    struct js_host *h = vm->host;
    clear(*out);
    int any = 0;
    for (uint32_t i = vm->objs[o].a; i; i = h->hdrs[i - 1].next) {
        sh_hdr e = h->hdrs[i - 1];
        if (!e.live || e.nlen != nn || !sf_ci_eq(data(h->ntext) + e.noff, n, nn)) continue;
        if (any) append_range(*out, ", ", 2);
        append_range(*out, data(h->ntext) + e.voff, e.vlen);
        any = 1;
    }
    return any;
}
/* a header's name is a token (RFC 9110 5.6.2), its value has no NUL, CR or LF once its white space is off */
static int sf_token(const char *n, size_t nn) {
    if (!nn) return 0;
    for (size_t i = 0; i < nn; i++) {
        unsigned char c = (unsigned char)n[i];
        if (c <= 32 || c >= 127 || strchr("()<>@,;:\\\"/[]?={}", c)) return 0;
    }
    return 1;
}
static int sf_value(const char *v, size_t vn) {
    while (vn && sf_ws(v[vn - 1])) vn--;
    size_t i = 0;
    while (i < vn && sf_ws(v[i])) i++;
    for (; i < vn; i++) if (v[i] == '\n' || v[i] == '\r' || v[i] == 0) return 0;
    return 1;
}
/* two entries by their names, as bytes in lower case */
static int sf_hdr_cmp(const struct js_host *h, uint32_t a, uint32_t b) {
    sh_hdr x = h->hdrs[a - 1], y = h->hdrs[b - 1];
    for (uint32_t i = 0; i < x.nlen && i < y.nlen; i++) {
        uint8_t p = (uint8_t)h->ntext[x.noff + i], q = (uint8_t)h->ntext[y.noff + i];
        if (p >= 'A' && p <= 'Z') p = (uint8_t)(p + 32);
        if (q >= 'A' && q <= 'Z') q = (uint8_t)(q + 32);
        if (p != q) return p < q ? -1 : 1;
    }
    return x.nlen == y.nlen ? 0 : x.nlen < y.nlen ? -1 : 1;
}
/* a list's live entries by name, those of a name in their order: their places plus one, into out
   (merged, runs of twice the length each time) */
static void sf_hdr_order(js_vm *vm, uint32_t o, vector<uint32_t> *out) {
    struct js_host *h = vm->host;
    clear(out);
    for (uint32_t i = vm->objs[o].a; i; i = h->hdrs[i - 1].next) if (h->hdrs[i - 1].live) push(out, i);
    size_t n = len(*out);
    vector<uint32_t> t;
    resize(t, n);
    for (size_t w = 1; w < n; w *= 2) {
        for (size_t lo = 0; lo < n; lo += 2 * w) {
            size_t mid = lo + w < n ? lo + w : n, hi = lo + 2 * w < n ? lo + 2 * w : n, a = lo, b = mid, k = lo;
            while (a < mid || b < hi) {
                if (a < mid && (b >= hi || sf_hdr_cmp(h, (*out)[a], (*out)[b]) <= 0)) t[k++] = (*out)[a++];
                else t[k++] = (*out)[b++];
            }
        }
        for (size_t i = 0; i < n; i++) (*out)[i] = t[i];
    }
}
/* a list's header lines, each ending in CRLF, by name, a name's values joined: to send, its names
   as they were given (lower 0); to show, in lower case (1) */
static void sf_hdr_lines(js_vm *vm, uint32_t o, int lower, vector<char> *out) {
    struct js_host *h = vm->host;
    vector<uint32_t> order;
    sf_hdr_order(vm, o, &order);
    for (size_t i = 0; i < len(order); i++) {
        sh_hdr e = h->hdrs[order[i] - 1];
        if (i && sf_hdr_cmp(h, order[i - 1], order[i]) == 0) append_range(*out, ", ", 2);
        else {
            if (i) append_range(*out, "\r\n", 2);
            for (uint32_t k = 0; k < e.nlen; k++) {
                char c = h->ntext[e.noff + k];
                push(*out, lower && c >= 'A' && c <= 'Z' ? (char)(c + 32) : c);
            }
            append_range(*out, ": ", 2);
        }
        append_range(*out, data(h->ntext) + e.voff, e.vlen);
    }
    if (len(order)) append_range(*out, "\r\n", 2);
}
/* header lines given to a list as they are */
static void sf_hdr_from(js_vm *vm, uint32_t o, const vector<char> *lines) {
    size_t at = 0, a, an, v, vn;
    while (script_line_next(data(*lines), len(*lines), &at, &a, &an, &v, &vn)) sf_hdr_add(vm, o, data(*lines) + a, an, data(*lines) + v, vn);
}
/* a Headers object: new, empty, of a guard (HG_NONE ...) */
static jv sf_headers_new(js_vm *vm, uint32_t guard) {
    jv o = sf_obj(vm, HK_HEADERS, HP_HEADERS, 0);
    vm->objs[jv_idx(o)].b = guard;
    return o;
}
/* a header given to a list by its guard's leave: 0 with a TypeError thrown when it is none (its
   words after who) */
static int sf_hdr_give(js_vm *vm, uint32_t o, const vector<char> *n, const vector<char> *v, const char *who) {
    char msg[300];
    int name = sf_token(data(*n), len(*n));
    if (!name || !sf_value(data(*v), len(*v))) {
        snprintf(msg, sizeof msg, "%s%s", who, name ? "Invalid value" : "Invalid name");
        js_throw_msg(vm, vm->type_error_proto, msg);
        return 0;
    }
    int ok = script_header_guard(vm, vm->objs[o].b, data(*n), len(*n), data(*v), len(*v), "append");
    if (ok > 0) sf_hdr_add(vm, o, data(*n), len(*n), data(*v), len(*v));
    return ok >= 0;
}
/* a sequence's members, into an array: 0 with an error thrown when it is none */
static uint32_t sf_sequence(js_vm *vm, jv v, const char *who, const char *member) {
    jv f = jv_is_obj(v) ? js_get(vm, v, JS_KEY_ITERATOR) : JV_UNDEF;
    if (vm->throwing) return 0;
    if (!js_is_callable(vm, f)) {
        char msg[400];
        snprintf(msg, sizeof msg, "%s%sThe provided value cannot be converted to a sequence.", who, member);
        js_throw_msg(vm, vm->type_error_proto, msg);
        return 0;
    }
    jv it = js_iter_of(vm, v), x = JV_UNDEF;
    if (vm->throwing) return 0;
    uint32_t out = js_array_new(vm, 0);
    while (js_iter_step(vm, jv_idx(it), &x)) js_array_push(vm, out, x);
    return vm->throwing ? 0 : out;
}
/* a HeadersInit (a sequence of pairs, a Headers one, or a record) given to the list of an object:
   who the words an error begins with ("Failed to construct 'Headers': "), member those of the
   RequestInit's member it is */
static int sf_hdr_fill(js_vm *vm, uint32_t o, jv init, const char *who, const char *member) {
    struct js_host *h = vm->host;
    char at[400];
    snprintf(at, sizeof at, "%s%s", who, member);
    if (!jv_is_obj(init)) {
        char msg[600];
        snprintf(msg, sizeof msg, "%sThe provided value is not of type '(record<ByteString, ByteString> or sequence<sequence<ByteString>>)'.", at);
        js_throw_msg(vm, vm->type_error_proto, msg);
        return 0;
    }
    vector<char> n, v;
    if (sf_is(vm, init, HK_HEADERS)) {
        for (uint32_t i = vm->objs[jv_idx(init)].a; i; i = h->hdrs[i - 1].next) {
            sh_hdr e = h->hdrs[i - 1];
            if (!e.live) continue;
            clear(n); clear(v);
            append_range(n, data(h->ntext) + e.noff, e.nlen);
            append_range(v, data(h->ntext) + e.voff, e.vlen);
            if (!sf_hdr_give(vm, o, &n, &v, who)) return 0;
        }
        return 1;
    }
    jv f = js_get(vm, init, JS_KEY_ITERATOR);
    if (vm->throwing) return 0;
    if (!jv_is_nullish(f)) {
        uint32_t a = sf_sequence(vm, init, who, member);
        if (!a) return 0;
        for (uint32_t i = 0; i < vm->objs[a].b; i++) {
            uint32_t pair = sf_sequence(vm, js_array_get(vm, a, i), who, member);
            if (!pair) return 0;
            if (vm->objs[pair].b != 2) {
                char msg[400];
                snprintf(msg, sizeof msg, "%sInvalid value", who);
                js_throw_msg(vm, vm->type_error_proto, msg);
                return 0;
            }
            if (!sf_bytes(vm, js_array_get(vm, pair, 0), &n, at) || !sf_bytes(vm, js_array_get(vm, pair, 1), &v, at)) return 0;
            if (!sf_hdr_give(vm, o, &n, &v, who)) return 0;
        }
        return 1;
    }
    uint32_t keys = js_array_new(vm, 0);
    js_own_keys(vm, jv_idx(init), 1, keys);
    for (uint32_t i = 0; i < vm->objs[keys].b; i++) {
        jv k = js_array_get(vm, keys, i);
        jv val = js_get(vm, init, js_atom(vm, jv_idx(k)));
        if (vm->throwing) return 0;
        if (!sf_bytes(vm, k, &n, at) || !sf_bytes(vm, val, &v, at)) return 0;
        if (!sf_hdr_give(vm, o, &n, &v, who)) return 0;
    }
    return 1;
}
/* the header list by name and combined (Fetch's sort and combine: each Set-Cookie apart), as pairs
   of strings in an array */
static jv sf_hdr_sorted(js_vm *vm, uint32_t o) {
    struct js_host *h = vm->host;
    vector<uint32_t> order;
    sf_hdr_order(vm, o, &order);
    uint32_t out = js_array_new(vm, 0);
    vector<char> v, n;
    for (size_t i = 0; i < len(order); i++) {
        sh_hdr e = h->hdrs[order[i] - 1];
        clear(n);
        clear(v);
        for (uint32_t k = 0; k < e.nlen; k++) {
            char c = h->ntext[e.noff + k];
            push(n, c >= 'A' && c <= 'Z' ? (char)(c + 32) : c);
        }
        append_range(v, data(h->ntext) + e.voff, e.vlen);
        int apart = len(n) == 10 && memcmp(data(n), "set-cookie", 10) == 0;
        while (!apart && i + 1 < len(order) && sf_hdr_cmp(h, order[i], order[i + 1]) == 0) {
            i++;
            append_range(v, ", ", 2);
            append_range(v, data(h->ntext) + h->hdrs[order[i] - 1].voff, h->hdrs[order[i] - 1].vlen);
        }
        uint32_t pair = js_array_new(vm, 0);
        js_array_push(vm, pair, sf_latin(vm, data(n), len(n)));
        js_array_push(vm, pair, sf_latin(vm, data(v), len(v)));
        js_array_push(vm, out, jv_obj(pair));
    }
    return jv_obj(out);
}

/* ---- Response (Fetch 5.5) ---- */

static uint32_t sf_resp_push(struct js_host *h, const sh_resp *r) {
    if (!len(h->resps)) { sh_resp none; memset(&none, 0, sizeof none); push(h->resps, none); }
    push(h->resps, *r);
    return (uint32_t)len(h->resps) - 1;
}
/* a body's text: its bytes as UTF-8, a byte order mark not its */
static jv sf_body_text(js_vm *vm, uint32_t off, uint32_t n) {
    const char *p = data(vm->host->ntext) + off;
    if (n >= 3 && (unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) { off += 3; n -= 3; }
    return sf_text(vm, off, n);
}
/* a body as an ArrayBuffer of its bytes */
static jv sf_body_buffer(js_vm *vm, uint32_t off, uint32_t n) {
    jv ctor = js_get(vm, jv_obj(vm->global), js_atom_ascii(vm, "ArrayBuffer"));
    jv len0 = jv_num(n);
    jv ab = js_construct(vm, ctor, &len0, 1, ctor);
    if (vm->throwing || !jv_is_obj(ab) || vm->objs[jv_idx(ab)].kind != JK_ARRAYBUFFER) return JV_HOLE;
    uint32_t first = vm->objs[jv_idx(ab)].a;
    for (uint32_t i = 0; i < n; i++) vm->bytes[first + i] = (uint8_t)vm->host->ntext[off + i];
    return ab;
}
/* a body parsed as JSON, by the page's own JSON.parse */
static jv sf_body_json(js_vm *vm, uint32_t off, uint32_t n) {
    jv text = sf_body_text(vm, off, n);
    jv json = js_get(vm, jv_obj(vm->global), js_atom_ascii(vm, "JSON"));
    jv parse = js_get(vm, json, js_atom_ascii(vm, "parse"));
    if (vm->throwing) return JV_HOLE;
    return js_call(vm, parse, json, &text, 1);
}
static jv sf_rejected(js_vm *vm, const char *msg) {
    uint32_t e = js_error_new(vm, vm->type_error_proto, js_str_ascii(vm, msg));
    uint32_t p = js_promise_new(vm);
    js_promise_settle(vm, p, 1, jv_obj(e));
    return jv_obj(p);
}
/* a promise rejected with a signal's reason */
static jv sf_aborted(js_vm *vm, uint32_t signal) {
    uint32_t p = js_promise_new(vm);
    js_promise_settle(vm, p, 1, script_signal_reason(vm, signal));
    return jv_obj(p);
}
/* the signal an object of the unit follows (a Request's KEPT_rq_signal, a Response's KEPT_rs_signal): 0 for none */
static uint32_t sf_signal(js_vm *vm, uint32_t o, uint32_t field) {
    jv v = idl_field(vm, o, field);
    return jv_is_obj(v) ? jv_idx(v) : 0;
}
static uint32_t sf_req_push(struct js_host *h, const sh_req *q);
/* a body read by text(), json() or arrayBuffer(): its promise, settled by a host task, as
   a body's stream is read after the task that asked; a body already read rejects, and one
   whose request's signal is aborted, before the read or during it */
static jv sf_read_body(js_vm *vm, uint32_t id, const char *what, uint32_t boff, uint32_t blen, uint32_t *used, const char *iface, uint32_t signal, double sent, uint32_t took) {
    if (*used) {
        char msg[200];
        snprintf(msg, sizeof msg, "Failed to execute '%s' on '%s': body stream already read", what, iface);
        return sf_rejected(vm, msg);
    }
    *used = 1;
    if (script_signal_reason(vm, signal) != JV_UNDEF) return sf_aborted(vm, signal);
    sh_req q;
    memset(&q, 0, sizeof q);
    q.kind = SR_BODY;
    q.obj = js_promise_new(vm);
    q.mode = id;
    q.boff = boff;
    q.blen = blen;
    q.sent = sent;
    q.took = took;
    q.signal = signal;
    uint32_t r = sf_req_push(vm->host, &q);
    if (signal) script_signal_request(vm, signal, r);
    sh_task(vm, 0, SH_TASK_BODY, r);
    return jv_obj(q.obj);
}
/* the body read: its promise settled with the text, the JSON's value or the ArrayBuffer */
static void sf_body_task(js_vm *vm, uint32_t r) {
    sh_req q = vm->host->reqs[r];
    jv v = q.mode == SF_RS_JSON ? sf_body_json(vm, q.boff, q.blen) : q.mode == SF_RS_BUFFER ? sf_body_buffer(vm, q.boff, q.blen)
                                                                                              : sf_body_text(vm, q.boff, q.blen);
    if (vm->throwing == 1) {
        jv e = vm->exception;
        vm->throwing = 0;
        vm->exception = JV_UNDEF;
        js_promise_settle(vm, q.obj, 1, e);
    } else if (!vm->throwing) js_promise_resolve_with(vm, q.obj, v);
    /* the promise settled: the host no longer holds it */
    vm->host->reqs[r].obj = vm->host->reqs[r].signal = 0;
}

/* whether an answer is the redirect itself, which a request in manual mode is given */
static int sf_is_redirect(const net_loader *l, uint32_t res) {
    uint32_t st = l->resource[res].status;
    amb_span h = l->resource[res].head;
    const char *p = text_ptr(l, h);
    size_t at = 0, a, an, v, vn;
    if (st != 301 && st != 302 && st != 303 && st != 307 && st != 308) return 0;
    while (script_line_next(p, h.len, &at, &a, &an, &v, &vn)) if (an == 8 && sf_ci_eq(p + a, "location", 8)) return vn > 0;
    return 0;
}
/* the Response of a request the loader answered: its status, type, URL, body */
static jv sf_response_of(js_vm *vm, uint32_t id) {
    struct js_host *h = vm->host;
    sh_req q = h->reqs[id];
    sh_resp r;
    memset(&r, 0, sizeof r);
    r.type = ST_BASIC;
    r.resource = q.resource;
    r.sent = q.sent;
    r.took = q.took;
    r.uoff = r.boff = r.toff = r.soff = (uint32_t)len(h->ntext);
    int manual = q.redirect == ASK_MANUAL && sf_is_redirect(h->nt, q.resource);
    if (q.outcome == SCRIPT_REQ_OUTCOME_OPAQUE) r.type = ST_OPAQUE;
    else {
        amb_span fu = h->nt->resource[q.resource].final_url, ty = h->nt->resource[q.resource].type, cs = h->nt->resource[q.resource].charset;
        r.redirected = (uint32_t)script_redirected(h->nt, q.resource);
        if (r.redirected || manual) {
            r.uoff = sf_put(h, text_ptr(h->nt, fu), fu.len);
            r.ulen = fu.len;
        } else {
            /* the URL asked for, but its fragment */
            r.uoff = q.uoff;
            while (r.ulen < q.ulen && h->ntext[q.uoff + r.ulen] != '#') r.ulen++;
        }
        if (h->nt->resource[q.resource].tainting == NET_TAINTING_CORS) r.type = ST_CORS;
        if (manual) r.type = ST_OPAQUEREDIRECT;
        else {
            amb_span body = h->nt->resource[q.resource].body;
            r.status = h->nt->resource[q.resource].status;
            if (r.status == 205) body.len = 0;                                   /* a null body status (204 and 304 end at their heads) */
            r.boff = sf_put(h, bytes_ptr(h->nt, body), body.len);
            r.blen = body.len;
            vector<char> t;
            append_range(t, text_ptr(h->nt, ty), ty.len);
            if (cs.len) { append_range(t, ";charset=", 9); append_range(t, text_ptr(h->nt, cs), cs.len); }
            r.toff = sf_put(h, data(t), len(t));
            r.tlen = (uint32_t)len(t);
            script_status_text(h->nt, q.resource, &t);
            if (!h->nt->resource[q.resource].head.len) append_range(t, "OK", 2);
            r.soff = sf_put(h, data(t), len(t));
            r.slen = (uint32_t)len(t);
        }
    }
    uint32_t ri = sf_resp_push(h, &r);
    return sf_obj(vm, HK_RESPONSE, HP_RESPONSE, ri);
}
/* the header lines of a response its page may read: the loader's record's; a data: URL's (no
   head) its content type alone */
static void sf_resp_lines(js_vm *vm, uint32_t ri, vector<char> *out) {
    struct js_host *h = vm->host;
    sh_resp r = h->resps[ri];
    clear(out);
    if (!r.resource || r.type == ST_OPAQUE || r.type == ST_OPAQUEREDIRECT) return;
    if (h->nt->resource[r.resource].head.len) {
        script_response_lines(h->nt, r.resource, out);
        return;
    }
    if (!r.tlen) return;
    append_range(out, "content-type: ", 14);
    append_range(out, data(h->ntext) + r.toff, r.tlen);
    append_range(out, "\r\n", 2);
}
/* a Response object's Headers, in its x: a network response's, immutable, made at the first ask */
static jv sf_resp_headers(js_vm *vm, uint32_t o) {
    if (jv_is_obj(vm->objs[o].x)) return vm->objs[o].x;
    vector<char> lines;
    sf_resp_lines(vm, vm->objs[o].a, &lines);
    jv hv = sf_headers_new(vm, HG_IMMUTABLE);
    sf_hdr_from(vm, jv_idx(hv), &lines);
    vm->objs[o].x = hv;
    return hv;
}

/* ---- a request's parts from a script's arguments ---- */

/* a method, as Fetch normalizes one (the standard ones upper-cased): 0 with a TypeError thrown
   (a SyntaxError, a SecurityError for XMLHttpRequest's open) when it is no token or is forbidden
   (CONNECT, TRACE, TRACK) */
static int sf_method(js_vm *vm, jv v, vector<char> *out, const char *who, int dom) {
    if (!sf_bytes(vm, v, out, who)) return 0;
    static const char *const std[] = { "DELETE", "GET", "HEAD", "OPTIONS", "POST", "PUT" };
    for (size_t i = 0; i < sizeof std / sizeof std[0]; i++)
        if (len(*out) == strlen(std[i]) && sf_ci_eq(data(*out), std[i], len(*out))) { clear(*out); append_range(*out, std[i], strlen(std[i])); }
    char msg[600];
    int shown = (int)(len(*out) < 300 ? len(*out) : 300);
    if (!sf_token(data(*out), len(*out))) {
        snprintf(msg, sizeof msg, "%s'%.*s' is not a valid HTTP method.", who, shown, data(*out));
        if (dom) sh_dom_error(vm, "SyntaxError", msg);
        else js_throw_msg(vm, vm->type_error_proto, msg);
        return 0;
    }
    static const char *const bad[] = { "CONNECT", "TRACE", "TRACK" };
    for (size_t i = 0; i < 3; i++)
        if (len(*out) == strlen(bad[i]) && sf_ci_eq(data(*out), bad[i], len(*out))) {
            snprintf(msg, sizeof msg, "%s'%.*s' HTTP method is unsupported.", who, shown, data(*out));
            if (dom) sh_dom_error(vm, "SecurityError", msg);
            else js_throw_msg(vm, vm->type_error_proto, msg);
            return 0;
        }
    return 1;
}
/* a URL resolved against the page's, whole (its fragment and its credentials too), into out: 0
   when it is none. XMLHttpRequest's open encoding-parses it (its query in the document's
   encoding, enc: measured, as Chromium writes it), fetch parses it as UTF-8 (enc -1) */
static int sf_resolve(js_vm *vm, const vector<char> *ref, int enc, vector<char> *out, url_parts *p) {
    char base[8400];
    sh_page_url(vm, base, sizeof base);
    size_t cap = 3 * len(*ref) + strlen(base) + 64;
    resize(out, cap);
    int ok = base[0] ? url_parse_enc(data(*ref), len(*ref), base, strlen(base), enc, data(*out), cap, p) : url_parse_enc(data(*ref), len(*ref), 0, 0, enc, data(*out), cap, p);
    resize(out, ok ? p->len : 0);
    return ok;
}
/* a body as bytes: a string's UTF-8, an ArrayBuffer's or a view's bytes; its default
   content type into ct ("" for none) */
static int sf_body(js_vm *vm, jv v, vector<char> *out, char *ct, size_t cap) {
    clear(*out);
    ct[0] = 0;
    if (jv_is_nullish(v)) return 1;
    if (jv_is_obj(v)) {
        uint32_t o = jv_idx(v), k = vm->objs[o].kind;
        if (k == JK_ARRAYBUFFER) {
            for (uint32_t i = 0; i < vm->objs[o].b; i++) push(*out, (char)vm->bytes[vm->objs[o].a + i]);
            return 1;
        }
        if (k == JK_HOST && idl_kind(vm->objs[o].c) == HK_FORMDATA) { script_formdata_body(vm, vm->objs[o].a, out, ct, cap); return 1; }
        if (k == JK_TYPEDARRAY || k == JK_DATAVIEW) {
            uint32_t buf = vm->objs[o].a, at = vm->objs[o].c;
            uint32_t n = k == JK_DATAVIEW ? vm->objs[o].b : (uint32_t)jv_dbl(js_get(vm, v, js_atom_ascii(vm, "byteLength")));
            for (uint32_t i = 0; i < n; i++) push(*out, (char)vm->bytes[vm->objs[buf].a + at + i]);
            return 1;
        }
    }
    snprintf(ct, cap, "text/plain;charset=UTF-8");
    return sh_utf8(vm, v, out);
}

/* what a RequestInit gives, as its dictionary's conversion reads it: each member that is there, in
   the order of their names; -1 for one that is not; its signal (0: null) */
typedef struct sf_given { int any, cache, cred, mode, redirect, method, headers, body, has_signal; uint32_t signal; } sf_given;

/* a member of an init, or JV_UNDEF: 0 when its getter threw */
static int sf_member(js_vm *vm, jv init, const char *name, jv *out, sf_given *g) {
    *out = js_get(vm, init, js_atom_ascii(vm, name));
    if (vm->throwing) return 0;
    if (*out != JV_UNDEF) g->any = 1;
    return 1;
}
/* an init read: its body as bytes with its default content type, its header list in the object hl,
   its method as it is given */
static int sf_init_read(js_vm *vm, jv init, sf_given *g, vector<char> *body, char *ct, size_t cap, uint32_t hl, vector<char> *method, const char *who) {
    char msg[300];
    jv v = JV_UNDEF;
    g->any = g->method = g->headers = g->body = g->has_signal = 0;
    g->signal = 0;
    g->cache = g->cred = g->mode = g->redirect = -1;
    if (jv_is_nullish(init)) return 1;
    if (!jv_is_obj(init)) {
        snprintf(msg, sizeof msg, "%sThe provided value is not of type 'RequestInit'.", who);
        js_throw_msg(vm, vm->type_error_proto, msg);
        return 0;
    }
    if (!sf_member(vm, init, "body", &v, g)) return 0;
    if (!jv_is_nullish(v)) {
        if (!sf_body(vm, v, body, ct, cap)) return 0;
        g->body = 1;
    }
    if (!sf_member(vm, init, "cache", &v, g)) return 0;
    if (v != JV_UNDEF && (g->cache = sf_enum(vm, v, sf_caches, 6, who, "cache", "RequestCache")) < 0) return 0;
    if (!sf_member(vm, init, "credentials", &v, g)) return 0;
    if (v != JV_UNDEF && (g->cred = sf_enum(vm, v, sf_creds, 3, who, "credentials", "RequestCredentials")) < 0) return 0;
    if (!sf_member(vm, init, "headers", &v, g)) return 0;
    if (v != JV_UNDEF) {
        if (!sf_hdr_fill(vm, hl, v, who, "Failed to read the 'headers' property from 'RequestInit': ")) return 0;
        g->headers = 1;
    }
    if (!sf_member(vm, init, "method", &v, g)) return 0;
    if (v != JV_UNDEF) {
        snprintf(msg, sizeof msg, "%sFailed to read the 'method' property from 'RequestInit': ", who);
        if (!sf_bytes(vm, v, method, msg)) return 0;
        g->method = 1;
    }
    if (!sf_member(vm, init, "mode", &v, g)) return 0;
    if (v != JV_UNDEF && (g->mode = sf_enum(vm, v, sf_modes, 4, who, "mode", "RequestMode")) < 0) return 0;
    if (!sf_member(vm, init, "redirect", &v, g)) return 0;
    if (v != JV_UNDEF && (g->redirect = sf_enum(vm, v, sf_redirs, 3, who, "redirect", "RequestRedirect")) < 0) return 0;
    if (!sf_member(vm, init, "signal", &v, g)) return 0;
    if (v == JV_UNDEF) return 1;
    g->has_signal = 1;
    g->signal = script_signal(vm, v);
    if (g->signal || v == JV_NULL) return 1;
    snprintf(msg, sizeof msg, "%sFailed to read the 'signal' property from 'RequestInit': Failed to convert value to 'AbortSignal'.", who);
    js_throw_msg(vm, vm->type_error_proto, msg);
    return 0;
}
static int sf_refuse(js_vm *vm, const char *who, const char *msg) {
    char m[9000];
    snprintf(m, sizeof m, "%s%s", who, msg);
    js_throw_msg(vm, vm->type_error_proto, m);
    return 0;
}
/* a Request object of q, which keeps its signal */
static jv sf_request_of(js_vm *vm, sh_req q) {
    uint32_t signal = q.signal;
    q.signal = 0;
    uint32_t ri = sf_req_push(vm->host, &q);
    jv r = sf_obj(vm, HK_REQUEST, HP_REQUEST, ri);
    if (signal) idl_set_field(vm, jv_idx(r), KEPT_rq_signal, jv_obj(signal));
    return r;
}
/* a Request object's header lines: its Headers object's, once it was asked for, else those it was made with */
static void sf_req_lines(js_vm *vm, uint32_t o, vector<char> *out) {
    struct js_host *h = vm->host;
    sh_req q = h->reqs[vm->objs[o].a];
    clear(out);
    if (jv_is_obj(vm->objs[o].x)) sf_hdr_lines(vm, jv_idx(vm->objs[o].x), 0, out);
    else append_range(out, data(h->ntext) + q.hoff, q.hlen);
}
/* fetch's and Request's input into the request q, as Fetch's Request constructor takes one: a URL,
   or a Request, whose parts are q's then (its body with them: read by that) */
static int sf_input(js_vm *vm, sh_req *q, jv input, vector<char> *url, vector<char> *lines, vector<char> *body, const char *who) {
    struct js_host *h = vm->host;
    clear(url);
    if (sf_is(vm, input, HK_REQUEST)) {
        uint32_t o = jv_idx(input), at = vm->objs[o].a;
        sh_req from = h->reqs[at];
        if ((from.flags & SRF_READ) && (from.flags & SRF_BODY)) return sf_refuse(vm, who, "Cannot construct a Request with a Request object that has already been used.");
        append_range(url, data(h->ntext) + from.uoff, from.ulen);
        sf_req_lines(vm, o, lines);
        append_range(body, data(h->ntext) + from.boff, from.blen);
        q->mode = from.mode;
        q->cred = from.cred;
        q->cache = from.cache;
        q->redirect = from.redirect;
        q->moff = from.moff;
        q->mlen = from.mlen;
        q->flags = from.flags & SRF_BODY;
        q->signal = sf_signal(vm, o, KEPT_rq_signal);
        h->reqs[at].flags |= from.flags & SRF_BODY ? SRF_READ : 0;
        return 1;
    }
    vector<char> ref;
    url_parts p;
    char msg[8400];
    if (!sh_utf8(vm, input, &ref)) return 0;
    if (!sf_resolve(vm, &ref, -1, url, &p)) {
        snprintf(msg, sizeof msg, "Failed to parse URL from %.*s", (int)(len(ref) < 8000 ? len(ref) : 8000), data(ref));
        return sf_refuse(vm, who, msg);
    }
    if (p.user_end > p.user_start || p.pass_end > p.pass_start) {
        snprintf(msg, sizeof msg, "Request cannot be constructed from a URL that includes credentials: %.*s", (int)(len(*url) < 8000 ? len(*url) : 8000), data(*url));
        return sf_refuse(vm, who, msg);
    }
    q->mode = SM_CORS;
    q->moff = sf_put(h, "GET", 3);
    q->mlen = 3;
    return 1;
}
/* fetch's and Request's input and init into the request q: its URL, its method, its header lines
   (what its guard takes of them), its body and its modes. 0 with a TypeError thrown, its words
   after who; its signal, when it is given one, in its record */
static int sf_init(js_vm *vm, sh_req *q, jv input, jv init, const char *who) {
    struct js_host *h = vm->host;
    vector<char> method, url, lines, body, more;
    char ct[64], msg[700];
    sf_given g;
    ct[0] = 0;
    jv given = sf_headers_new(vm, HG_NONE);
    if (!sf_input(vm, q, input, &url, &lines, &body, who)) return 0;
    if (!sf_init_read(vm, init, &g, &more, ct, sizeof ct, jv_idx(given), &method, who)) return 0;
    if (g.mode == SM_NAVIGATE) return sf_refuse(vm, who, "Cannot construct a Request with a RequestInit whose mode member is set as 'navigate'.");
    if (g.mode >= 0) q->mode = (uint32_t)g.mode;
    if (g.cred >= 0) q->cred = (uint32_t)g.cred;
    if (g.cache >= 0) q->cache = (uint32_t)g.cache;
    if (g.redirect >= 0) q->redirect = (uint32_t)g.redirect;
    if (q->cache == ASK_ONLY_IF_CACHED && q->mode != SM_SAME_ORIGIN) return sf_refuse(vm, who, "'only-if-cached' can be set only with 'same-origin' mode");
    if (g.method) {
        jv m = sf_latin(vm, data(method), len(method));
        if (!sf_method(vm, m, &method, who, 0)) return 0;
        q->moff = sf_put(h, data(method), len(method));
        q->mlen = (uint32_t)len(method);
    } else append_range(method, data(h->ntext) + q->moff, q->mlen);
    int plain = (len(method) == 3 && memcmp(data(method), "GET", 3) == 0) || (len(method) == 4 && memcmp(data(method), "HEAD", 4) == 0);
    if (q->mode == SM_NO_CORS && !plain && !(len(method) == 4 && memcmp(data(method), "POST", 4) == 0)) {
        snprintf(msg, sizeof msg, "'%.*s' is unsupported in no-cors mode.", (int)(len(method) < 300 ? len(method) : 300), data(method));
        return sf_refuse(vm, who, msg);
    }
    /* its headers through its guard: the init's, or the Request's own */
    jv kept = sf_headers_new(vm, q->mode == SM_NO_CORS ? HG_NO_CORS : HG_REQUEST);
    if (!g.headers) sf_hdr_from(vm, jv_idx(given), &lines);
    if (!sf_hdr_fill(vm, jv_idx(kept), given, who, "")) return 0;
    if (g.body) {
        clear(body);
        append_range(body, data(more), len(more));
        q->flags |= SRF_BODY;
        if (ct[0] && !sf_hdr_get(vm, jv_idx(kept), "content-type", 12, &more)) sf_hdr_add(vm, jv_idx(kept), "Content-Type", 12, ct, strlen(ct));
    }
    if ((q->flags & SRF_BODY) && plain) return sf_refuse(vm, who, "Request with GET/HEAD method cannot have body.");
    clear(lines);
    sf_hdr_lines(vm, jv_idx(kept), 0, &lines);
    q->uoff = sf_put(h, data(url), len(url));
    q->ulen = (uint32_t)len(url);
    q->hoff = sf_put(h, data(lines), len(lines));
    q->hlen = (uint32_t)len(lines);
    q->boff = sf_put(h, data(body), len(body));
    q->blen = (uint32_t)len(body);
    /* its own signal, aborted when the one given is: the init's, or the Request's */
    if (g.has_signal) q->signal = g.signal;
    if (q->signal) q->signal = script_signal_follow(vm, q->signal);
    return 1;
}
static uint32_t sf_req_push(struct js_host *h, const sh_req *q) {
    if (!len(h->reqs)) { sh_req none; memset(&none, 0, sizeof none); push(h->reqs, none); }
    push(h->reqs, *q);
    return (uint32_t)len(h->reqs) - 1;
}

/* ---- the request made ---- */

static int64_t sf_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}
/* an answer (fetch's its beginning, else the whole of it) that took SF_SLOW ms or more, of a request that can be ended (an
   XMLHttpRequest, one with a signal), while a timer or a timeout is due before it came: its task again at that moment. 1
   when it waits */
enum { SF_SLOW = 20 };
static int sf_waits(js_vm *vm, uint32_t id, uint32_t kind) {
    sh_req q = vm->host->reqs[id];
    uint32_t took = kind == SH_TASK_FETCH ? q.head : q.took;
    double due = q.sent + took;
    if (took < SF_SLOW || vm->now >= due || (!q.signal && q.kind != SR_XHR)) return 0;
    for (size_t i = 0; i < len(vm->timers); i++) {
        js_timer t = vm->timers[i];
        if (!t.live || t.due > due) continue;
        double k = t.rec == SH_TASK_REC ? jv_dbl(js_array_get(vm, t.args, 0)) : SH_TASK_TIMEOUT;
        if (k != SH_TASK_TIMEOUT && k != SH_TASK_ABORT) continue;
        sh_task(vm, due - vm->now, kind, id);
        return 1;
    }
    return 0;
}

/* the request id asked for now, by the loader, as its modes have it, or refused before it (what
   Blink's fetch looks at first): its outcome and the loader's record kept with it, and the
   runtime's record made */
static void sf_send(js_vm *vm, uint32_t id) {
    struct js_host *h = vm->host;
    sh_req q = h->reqs[id];
    vector<char> url, method, hdrs, body;
    append_range(url, data(h->ntext) + q.uoff, q.ulen);
    push(url, 0);
    append_range(method, data(h->ntext) + q.moff, q.mlen);
    push(method, 0);
    int scheme = sf_scheme(data(url)), xhr = q.kind == SR_XHR, same = scheme == 2 || sf_same_origin(vm, data(url));
    script_req_outcome oc = SCRIPT_REQ_OUTCOME_BLOCKED;
    uint32_t res = 0, status = 0, refused = 0;
    if (!xhr && !same) {
        if (q.mode == SM_SAME_ORIGIN) refused = SRF_SAME_MODE;
        else if (q.mode == SM_NO_CORS && q.redirect != ASK_FOLLOW) refused = SRF_REDIR_MODE;
        else if (scheme != 1 && !(scheme == 3 && q.mode == SM_NO_CORS)) refused = SRF_SCHEME;
    }
    if (!refused) {
        append_range(hdrs, data(h->ntext) + q.hoff, q.hlen);
        append_range(body, data(h->ntext) + q.boff, q.blen);
        net_ask ask;
        memset(&ask, 0, sizeof ask);
        ask.mode = q.mode == SM_NO_CORS ? NET_MODE_NO_CORS : q.mode == SM_SAME_ORIGIN ? NET_MODE_SAME_ORIGIN : NET_MODE_CORS;
        ask.credentials = q.cred == SC_INCLUDE ? NET_CREDENTIALS_INCLUDE : q.cred == SC_OMIT ? NET_CREDENTIALS_OMIT : NET_CREDENTIALS_SAME_ORIGIN;
        ask.redirect = q.redirect;
        ask.cache = q.cache;
        if (q.flags & SRF_UPLOAD) ask.flags = ASK_PREFLIGHT;
        int64_t began = sf_ms();
        net_resource_h r = net_fetch_as(h->nt, data(url), len(url) - 1, NET_KIND_OTHER, &ask, data(method), data(body), len(body), data(hdrs), len(hdrs), h->page, "");
        int64_t first = net_answer_began(), ended = sf_ms();
        h->reqs[id].took = (uint32_t)(ended - began);
        h->reqs[id].head = (uint32_t)((first >= began ? first : ended) - began);
        res = r.index;
        net_outcome no = h->nt->resource[res].outcome;
        net_tainting taint = h->nt->resource[res].tainting;
        if (taint != NET_TAINTING_BASIC) same = 0;
        if (no == NET_OUTCOME_OK) oc = SCRIPT_REQ_OUTCOME_OK;
        else if (no == NET_OUTCOME_HTTP_ERROR) oc = SCRIPT_REQ_OUTCOME_HTTP_ERROR;
        else if (no != NET_OUTCOME_BLOCKED && no != NET_OUTCOME_CORS_REFUSED) oc = SCRIPT_REQ_OUTCOME_FAILED;
        if (taint == NET_TAINTING_OPAQUE && (no == NET_OUTCOME_OK || no == NET_OUTCOME_HTTP_ERROR)) oc = SCRIPT_REQ_OUTCOME_OPAQUE;
        if (oc == SCRIPT_REQ_OUTCOME_OK || oc == SCRIPT_REQ_OUTCOME_HTTP_ERROR) status = h->nt->resource[res].status;
    }
    h->reqs[id].sent = vm->now;
    h->reqs[id].resource = res;
    h->reqs[id].status = status;
    h->reqs[id].outcome = oc;
    h->reqs[id].flags |= SRF_SENT | refused;
    h->reqs[id].rec = sf_rec(vm, xhr ? SCRIPT_API_XHR : SCRIPT_API_FETCH, data(method), data(url), res, status, oc, scheme == 1 && !same);
}
/* a request that has no answer for its script */
static int sf_failed(const sh_req *q) { return q->outcome == SCRIPT_REQ_OUTCOME_FAILED || q->outcome == SCRIPT_REQ_OUTCOME_BLOCKED; }

/* the console's messages for a request answered as it was (src/script/cors.c's), or refused before
   it was asked. An asynchronous XMLHttpRequest's network error is written after its events (late) */
static void sf_messages(js_vm *vm, uint32_t id, int late) {
    struct js_host *h = vm->host;
    sh_req q = h->reqs[id];
    int xhr = q.kind == SR_XHR;
    const char *what = xhr ? "XMLHttpRequest" : "fetch";
    if (q.flags & (SRF_SAME_MODE | SRF_REDIR_MODE | SRF_SCHEME)) {
        if (late) return;
        vector<char> url;
        append_range(url, data(h->ntext) + q.uoff, q.ulen);
        push(url, 0);
        char origin[600], msg[9000];
        sf_page_origin(vm, origin, sizeof origin);
        const char *u = data(url);
        if (q.flags & SRF_SAME_MODE)
            snprintf(msg, sizeof msg, "Fetch API cannot load %s. Request mode is \"same-origin\" but the URL's origin is not same as the request origin %s.", u, origin);
        else if (q.flags & SRF_REDIR_MODE)
            snprintf(msg, sizeof msg, "Fetch API cannot load %s. Request mode is \"no-cors\" but the redirect mode is not \"follow\".", u);
        else {
            int sn = 0;
            while (u[sn] && u[sn] != ':') sn++;
            snprintf(msg, sizeof msg, "Fetch API cannot load %s. URL scheme \"%.*s\" is not supported.", u, sn, u);
        }
        sf_console(vm, msg);
        return;
    }
    if (xhr && !q.sync && sf_failed(&q)) script_net_lines(vm, q.resource, what, late ? NL_NETWORK : NL_REFUSAL);
    else if (!late) script_net_lines(vm, q.resource, what, NL_BOTH);
}

/* ---- fetch() ---- */

static jv sf_fetch(js_vm *vm, uint32_t args, uint32_t argc) {
    sh_req q;
    memset(&q, 0, sizeof q);
    q.kind = SR_FETCH;
    if (!argc) js_throw_msg(vm, vm->type_error_proto, "Failed to execute 'fetch' on 'Window': 1 argument required, but only 0 present.");
    if (!argc || !sf_init(vm, &q, js_arg(vm, args, argc, 0), js_arg(vm, args, argc, 1), "Failed to execute 'fetch' on 'Window': ")) {
        /* fetch rejects where Request's constructor throws */
        jv e = vm->exception;
        vm->throwing = 0;
        vm->exception = JV_UNDEF;
        uint32_t p = js_promise_new(vm);
        js_promise_settle(vm, p, 1, e);
        return jv_obj(p);
    }
    if (script_signal_reason(vm, q.signal) != JV_UNDEF) return sf_aborted(vm, q.signal);
    uint32_t p = js_promise_new(vm);
    q.obj = p;
    uint32_t id = sf_req_push(vm->host, &q);
    sf_send(vm, id);
    if (q.signal) script_signal_request(vm, q.signal, id);
    sh_task(vm, 1, SH_TASK_FETCH, id);
    return jv_obj(p);
}
/* a signal's abort: fetch's promise, or a body's read, rejected with its reason */
void script_fetch_abort(js_vm *vm, uint32_t id, jv reason) {
    struct js_host *h = vm->host;
    sh_req q = h->reqs[id];
    if (!script_fetch_waits(vm, id)) return;
    h->reqs[id].flags |= SRF_ABORTED;
    h->reqs[id].obj = h->reqs[id].signal = 0;
    if (q.rec && q.rec < h->rt->request_len) h->rt->request[q.rec].outcome = SCRIPT_REQ_OUTCOME_ABORTED;
    js_promise_settle(vm, q.obj, 1, reason);
}
int script_fetch_waits(js_vm *vm, uint32_t id) { return id < len(vm->host->reqs) && vm->host->reqs[id].obj && vm->host->reqs[id].signal; }

/* ---- XMLHttpRequest (XHR 3; its members: src/script/idl/xhr.pl) ---- */

static jv sf_progress(js_vm *vm, const char *type, double loaded, double total) {
    jv ev = sh_event_of(vm, IDL_ProgressEvent, js_atom_ascii(vm, type), EV_TRUSTED);
    uint32_t e = jv_idx(ev);
    idl_set_field(vm, e, ProgressEvent_lengthComputable, jv_bool(total > 0));
    idl_set_field(vm, e, ProgressEvent_loaded, jv_num(loaded));
    idl_set_field(vm, e, ProgressEvent_total, jv_num(total));
    return ev;
}
/* the bytes an answer said it has: its Content-Length, unless its body came in a content coding (0:
   it did not say); a data: URL's, its body's own */
static double sf_expected(const net_loader *l, uint32_t res) {
    amb_span hd = l->resource[res].head;
    const char *p = text_ptr(l, hd);
    size_t at = 0, a, an, v, vn;
    if (!hd.len) return l->resource[res].body.len;
    if (l->resource[res].coded) return 0;
    while (script_line_next(p, hd.len, &at, &a, &an, &v, &vn)) if (an == 14 && sf_ci_eq(p + a, "content-length", 14)) return atof(p + v);
    return 0;
}
/* an XHR's event: a plain one, or a progress event of its bytes so far (loadstart's none) */
static void sf_xhr_fire(js_vm *vm, uint32_t id, const char *type, int progress) {
    struct js_host *h = vm->host;
    sh_req q = h->reqs[id];
    double n = 0, total = 0;
    if (progress && q.resource && !sf_failed(&q) && !(q.flags & SRF_ABORTED) && strcmp(type, "loadstart") != 0) {
        n = h->nt->resource[q.resource].body.len;
        total = sf_expected(h->nt, q.resource);
    }
    jv ev = progress ? sf_progress(vm, type, n, total) : sh_event_new(vm, js_atom_ascii(vm, type), EV_TRUSTED);
    sh_dispatch(vm, SH_OBJECT_TARGET | q.obj, ev);
}
static void sf_xhr_state(js_vm *vm, uint32_t id, uint32_t state) {
    vm->host->reqs[id].state = state;
    sf_xhr_fire(vm, id, "readystatechange", 0);
}
/* an event of an XHR's upload, where its request lets one be told: loaded bytes of total */
static void sf_upload_fire(js_vm *vm, uint32_t id, const char *type, double loaded, double total) {
    sh_req q = vm->host->reqs[id];
    if (!(q.flags & SRF_TOLD) || !jv_is_obj(vm->objs[q.obj].x)) return;
    jv ev = sf_progress(vm, type, loaded, total);
    sh_dispatch(vm, SH_OBJECT_TARGET | jv_idx(vm->objs[q.obj].x), ev);
}
/* a request that ends without an answer: its last state, then what ended it (error, abort, timeout) told its upload and it */
static void sf_xhr_failed(js_vm *vm, uint32_t id, const char *what) {
    sf_xhr_state(vm, id, 4);
    sf_upload_fire(vm, id, what, 0, 0);
    sf_upload_fire(vm, id, "loadend", 0, 0);
    sf_xhr_fire(vm, id, what, 1);
    sf_xhr_fire(vm, id, "loadend", 1);
}
/* a request under way ended by its script, or by its clock */
static void sf_xhr_end(js_vm *vm, uint32_t id, const char *what) {
    struct js_host *h = vm->host;
    uint32_t rec = h->reqs[id].rec;
    h->reqs[id].flags |= SRF_ABORTED;
    h->reqs[id].status = h->reqs[id].resp = 0;
    if (rec && rec < h->rt->request_len) h->rt->request[rec].outcome = SCRIPT_REQ_OUTCOME_ABORTED;
    sf_xhr_failed(vm, id, what);
}
/* the XHR's answer: its upload's events, its response's states and events in order; or an error's, an upload under way told
   first. A listener that aborts it or opens it anew ends them: nothing more is told of this one, but the loadend after a load */
static void sf_xhr_done(js_vm *vm, uint32_t id) {
    struct js_host *h = vm->host;
    sh_req q = h->reqs[id];
    if (q.flags & (SRF_ABORTED | SRF_DONE)) return;
    sf_messages(vm, id, 0);
    if (sf_failed(&q)) {
        h->reqs[id].flags |= SRF_DONE;
        h->reqs[id].status = 0;
        if (q.sync) { h->reqs[id].state = 4; return; }
        sf_xhr_failed(vm, id, "error");
        sf_messages(vm, id, 1);
        return;
    }
    jv resp = sf_response_of(vm, id);
    h->reqs[id].resp = vm->objs[jv_idx(resp)].a;
    if (!q.sync && q.blen) {
        sf_upload_fire(vm, id, "progress", q.blen, q.blen);
        sf_upload_fire(vm, id, "load", q.blen, q.blen);
        sf_upload_fire(vm, id, "loadend", q.blen, q.blen);
    }
    int told = !q.sync;
    for (uint32_t s = 2; s < 4 && told; s++) {
        told = !(h->reqs[id].flags & SRF_ABORTED);
        if (told) sf_xhr_state(vm, id, s);
    }
    if (told) sf_xhr_fire(vm, id, "progress", 1);      /* one that state 3's listener aborted, too */
    if (h->reqs[id].flags & SRF_ABORTED) return;
    h->reqs[id].flags |= SRF_DONE;
    sf_xhr_state(vm, id, 4);
    if ((h->reqs[id].flags & SRF_ABORTED) || h->reqs[id].state != 4) return;
    sf_xhr_fire(vm, id, "load", 1);
    sf_xhr_fire(vm, id, "loadend", 1);
}
/* its timeout, counted from its send: a task when it is over */
static void sf_xhr_clock(js_vm *vm, uint32_t id) {
    sh_req q = vm->host->reqs[id];
    if (!q.timeout || !(q.flags & SRF_SENT) || (q.flags & (SRF_DONE | SRF_ABORTED))) return;
    double left = q.sent + q.timeout - vm->now;
    sh_task(vm, left > 0 ? left : 0, SH_TASK_TIMEOUT, id);
}
static void sf_xhr_over(js_vm *vm, uint32_t id) {
    sh_req q = vm->host->reqs[id];
    if (q.timeout && vm->now >= q.sent + q.timeout && !(q.flags & (SRF_DONE | SRF_ABORTED))) sf_xhr_end(vm, id, "timeout");
}
/* an XHR's response as its responseType makes it */
static jv sf_xhr_response(js_vm *vm, uint32_t id, int text_only) {
    struct js_host *h = vm->host;
    sh_req q = h->reqs[id];
    if (text_only && q.rtype != RT_TEXT) {
        char msg[300];
        snprintf(msg, sizeof msg, "The value is only accessible if the object's 'responseType' is '' or 'text' (was '%s').", sf_rtypes[q.rtype]);
        return idl_throw_dom(vm, "InvalidStateError", msg);
    }
    int have = q.resp && q.state >= 3 && !sf_failed(&q);
    if (q.rtype == RT_TEXT) {
        if (!have) return jv_str(A_EMPTY);
        sh_resp r = h->resps[q.resp];
        return sf_body_text(vm, r.boff, r.blen);
    }
    if (!have || q.state != 4) return JV_NULL;
    sh_resp r = h->resps[q.resp];
    if (q.rtype == RT_JSON) {
        jv v = sf_body_json(vm, r.boff, r.blen);
        if (vm->throwing == 1) { vm->throwing = 0; vm->exception = JV_UNDEF; return JV_NULL; }
        return v;
    }
    if (q.rtype == RT_ARRAYBUFFER) return sf_body_buffer(vm, r.boff, r.blen);
    return JV_NULL;
}

/* ---- the unit's natives ---- */

/* new Response(body, init): a response of the script's own, its type default */
static jv sf_response_new(js_vm *vm, jv body, jv init, const char *type, const char *who) {
    struct js_host *h = vm->host;
    vector<char> n, v;
    char ct[64], msg[300];
    sh_resp r;
    memset(&r, 0, sizeof r);
    r.type = ST_DEFAULT;
    r.status = 200;
    r.nobody = jv_is_nullish(body);
    if (!sf_body(vm, body, &v, ct, sizeof ct)) return JV_HOLE;
    if (type) snprintf(ct, sizeof ct, "%s", type);
    r.boff = sf_put(h, data(v), len(v));
    r.blen = (uint32_t)len(v);
    r.uoff = r.soff = r.toff = (uint32_t)len(h->ntext);
    jv hv = sf_headers_new(vm, HG_RESPONSE), hinit = JV_UNDEF;
    if (jv_is_obj(init)) {
        hinit = js_get(vm, init, js_atom_ascii(vm, "headers"));
        if (vm->throwing) return JV_HOLE;
        jv st = js_get(vm, init, js_atom_ascii(vm, "status"));
        if (vm->throwing) return JV_HOLE;
        if (st != JV_UNDEF) {
            double d = js_to_number(vm, st);
            if (vm->throwing) return JV_HOLE;
            r.status = (uint32_t)js_to_int32(d) & 0xffff;
        }
        jv tx = js_get(vm, init, js_atom_ascii(vm, "statusText"));
        if (vm->throwing) return JV_HOLE;
        if (tx != JV_UNDEF) {
            snprintf(msg, sizeof msg, "%sFailed to read the 'statusText' property from 'ResponseInit': ", who);
            if (!sf_bytes(vm, tx, &n, msg)) return JV_HOLE;
        }
    }
    if (r.status < 200 || r.status > 599) {
        snprintf(msg, sizeof msg, "%sThe status provided (%u) is outside the range [200, 599].", who, r.status);
        return js_throw_msg(vm, vm->range_error_proto, msg);
    }
    for (size_t i = 0; i < len(n); i++)
        if (((uint8_t)n[i] < 32 && n[i] != '\t') || n[i] == 127) { sf_refuse(vm, who, "Invalid statusText"); return JV_HOLE; }
    r.soff = sf_put(h, data(n), len(n));
    r.slen = (uint32_t)len(n);
    if (hinit != JV_UNDEF && !sf_hdr_fill(vm, jv_idx(hv), hinit, who, "Failed to read the 'headers' property from 'ResponseInit': ")) return JV_HOLE;
    if (!r.nobody && (r.status == 204 || r.status == 205 || r.status == 304)) { sf_refuse(vm, who, "Response with null body status cannot have body"); return JV_HOLE; }
    if (ct[0] && !sf_hdr_get(vm, jv_idx(hv), "content-type", 12, &n)) sf_hdr_add(vm, jv_idx(hv), "content-type", 12, ct, strlen(ct));
    jv o = sf_obj(vm, HK_RESPONSE, HP_RESPONSE, sf_resp_push(h, &r));
    vm->objs[jv_idx(o)].x = hv;
    return o;
}
/* Response.redirect(url, status), Response.json(data, init), Response.error() */
static jv sf_response_static(js_vm *vm, uint32_t id, uint32_t args, uint32_t argc) {
    struct js_host *h = vm->host;
    jv a0 = js_arg(vm, args, argc, 0), a1 = js_arg(vm, args, argc, 1);
    if (id == SF_RESPONSE_JSON) {
        jv json = js_get(vm, jv_obj(vm->global), js_atom_ascii(vm, "JSON"));
        jv text = js_call(vm, js_get(vm, json, js_atom_ascii(vm, "stringify")), json, &a0, 1);
        if (vm->throwing) return JV_HOLE;
        if (!jv_is_str(text)) return js_throw_msg(vm, vm->type_error_proto, "Failed to execute 'json' on 'Response': The data is not JSON serializable");
        return sf_response_new(vm, text, a1, "application/json", "Failed to execute 'json' on 'Response': ");
    }
    sh_resp r;
    memset(&r, 0, sizeof r);
    r.type = ST_ERROR;
    r.nobody = 1;
    r.uoff = r.soff = r.toff = r.boff = (uint32_t)len(h->ntext);
    jv hv = sf_headers_new(vm, HG_IMMUTABLE);
    if (id == SF_RESPONSE_REDIRECT) {
        const char *who = "Failed to execute 'redirect' on 'Response': ";
        vector<char> ref, url;
        url_parts p;
        char msg[8400];
        if (!argc) return js_throw_msg(vm, vm->type_error_proto, "Failed to execute 'redirect' on 'Response': 1 argument required, but only 0 present.");
        if (!sh_utf8(vm, a0, &ref)) return JV_HOLE;
        double st = a1 == JV_UNDEF ? 302 : js_to_number(vm, a1);
        if (vm->throwing) return JV_HOLE;
        if (!sf_resolve(vm, &ref, -1, &url, &p)) {
            snprintf(msg, sizeof msg, "Failed to parse URL from %.*s", (int)(len(ref) < 8000 ? len(ref) : 8000), data(ref));
            sf_refuse(vm, who, msg);
            return JV_HOLE;
        }
        r.status = (uint32_t)js_to_int32(st) & 0xffff;
        if (r.status != 301 && r.status != 302 && r.status != 303 && r.status != 307 && r.status != 308)
            return js_throw_msg(vm, vm->range_error_proto, "Failed to execute 'redirect' on 'Response': Invalid status code");
        r.type = ST_DEFAULT;
        sf_hdr_add(vm, jv_idx(hv), "location", 8, data(url), len(url));
    }
    jv o = sf_obj(vm, HK_RESPONSE, HP_RESPONSE, sf_resp_push(h, &r));
    vm->objs[jv_idx(o)].x = hv;
    return o;
}

/* a Headers object's get, set, append, has and delete, held to its guard */
static jv sf_headers_op(js_vm *vm, uint32_t id, jv thisv, uint32_t args, uint32_t argc) {
    static const char *const what[] = { "get", "set", "append", "has", "delete" };
    const char *nm = what[id - SF_H_GET];
    uint32_t need = id == SF_H_SET || id == SF_H_APPEND ? 2 : 1;
    char msg[200], who[80];
    vector<char> n, v, old;
    if (!sf_is(vm, thisv, HK_HEADERS)) return js_throw_msg(vm, vm->type_error_proto, "Illegal invocation");
    uint32_t o = jv_idx(thisv), guard = vm->objs[o].b;
    snprintf(who, sizeof who, "Failed to execute '%s' on 'Headers': ", nm);
    if (argc < need) {
        snprintf(msg, sizeof msg, "%s%u argument%s required, but only %u present.", who, need, need > 1 ? "s" : "", argc);
        return js_throw_msg(vm, vm->type_error_proto, msg);
    }
    if (!sf_bytes(vm, js_arg(vm, args, argc, 0), &n, who)) return JV_HOLE;
    if (need == 2 && !sf_bytes(vm, js_arg(vm, args, argc, 1), &v, who)) return JV_HOLE;
    if (!sf_token(data(n), len(n)) || !sf_value(data(v), len(v))) {
        sf_refuse(vm, who, sf_token(data(n), len(n)) ? "Invalid value" : "Invalid name");
        return JV_HOLE;
    }
    if (id == SF_H_GET) return sf_hdr_get(vm, o, data(n), len(n), &v) ? sf_latin(vm, data(v), len(v)) : JV_NULL;
    if (id == SF_H_HAS) return jv_bool(sf_hdr_get(vm, o, data(n), len(n), &v));
    /* a no-cors request's list takes a value with those of its name before it, together short enough;
       one of its few names is deleted whatever its value was */
    int had = sf_hdr_get(vm, o, data(n), len(n), &old);
    if (id == SF_H_APPEND && had && guard == HG_NO_CORS) {
        append_range(old, ", ", 2);
        append_range(old, data(v), len(v));
    } else {
        clear(old);
        append_range(old, data(v), len(v));
    }
    int ok = script_header_guard(vm, guard, data(n), len(n), data(old), len(old), nm);
    if (ok < 0) return JV_HOLE;
    if (!ok) return JV_UNDEF;
    if (id != SF_H_APPEND) sf_hdr_del(vm, o, data(n), len(n));
    if (id != SF_H_DELETE) sf_hdr_add(vm, o, data(n), len(n), data(v), len(v));
    return JV_UNDEF;
}

/* XMLHttpRequest's open: its method, its URL, whether it waits. One sent already is this one no more: another record */
static jv sf_xhr_open(js_vm *vm, uint32_t o, uint32_t args, uint32_t argc) {
    struct js_host *h = vm->host;
    vector<char> method, ref, url;
    url_parts p;
    uint32_t xi = vm->objs[o].a;
    if (!sh_utf8(vm, js_arg(vm, args, argc, 1), &ref)) return JV_HOLE;
    if (!sf_method(vm, js_arg(vm, args, argc, 0), &method, "Failed to execute 'open' on 'XMLHttpRequest': ", 1)) return JV_HOLE;
    if (!sf_resolve(vm, &ref, h->charset - 1, &url, &p)) return idl_throw_dom(vm, "SyntaxError", "Invalid URL");
    sh_req q = h->reqs[xi];
    uint32_t sync = argc >= 3 && !js_truthy(vm, js_arg(vm, args, argc, 2));
    if (sync && q.timeout) return idl_throw_dom(vm, "InvalidAccessError", "Synchronous requests must not set a timeout.");
    q.sync = sync;
    q.moff = sf_put(h, data(method), len(method));
    q.mlen = (uint32_t)len(method);
    q.uoff = sf_put(h, data(url), len(url));
    q.ulen = (uint32_t)len(url);
    q.hoff = (uint32_t)len(h->ntext);
    q.hlen = 0;
    q.status = 0;
    q.resp = 0;
    q.resource = 0;
    q.outcome = SCRIPT_REQ_OUTCOME_PENDING;
    q.mode = SM_CORS;
    int sent = (q.flags & SRF_SENT) != 0;
    q.flags &= SRF_CREDENTIALS;
    if (sent) {
        h->reqs[xi].flags |= SRF_ABORTED;
        xi = sf_req_push(h, &q);
        vm->objs[o].a = xi;
    } else h->reqs[xi] = q;
    if (q.state != 1) sf_xhr_state(vm, xi, 1);      /* one opened already says nothing */
    return JV_UNDEF;
}
/* setRequestHeader: a line more; a name a script may not set refused on the console */
static jv sf_xhr_header(js_vm *vm, uint32_t xi, uint32_t args, uint32_t argc) {
    struct js_host *h = vm->host;
    sh_req q = h->reqs[xi];
    const char *who = "Failed to execute 'setRequestHeader' on 'XMLHttpRequest': ";
    vector<char> n, v;
    char msg[700];
    if (!sf_bytes(vm, js_arg(vm, args, argc, 0), &n, who) || !sf_bytes(vm, js_arg(vm, args, argc, 1), &v, who)) return JV_HOLE;
    if (q.state != 1 || (q.flags & SRF_SENT)) return idl_throw_dom(vm, "InvalidStateError", "The object's state must be OPENED.");
    int name = sf_token(data(n), len(n));
    if (!name || !sf_value(data(v), len(v))) {
        const vector<char> *bad = name ? &v : &n;
        snprintf(msg, sizeof msg, "'%.*s' is not a valid HTTP header field %s.", (int)(len(*bad) < 400 ? len(*bad) : 400), data(*bad), name ? "value" : "name");
        return idl_throw_dom(vm, "SyntaxError", msg);
    }
    if (script_forbidden_header(data(n), len(n), data(v), len(v))) {
        snprintf(msg, sizeof msg, "Refused to set unsafe header \"%.*s\"", (int)(len(n) < 400 ? len(n) : 400), data(n));
        sf_console(vm, msg);
        return JV_UNDEF;
    }
    /* its lines, one after another: moved to the text's end when something came after them */
    if (q.hoff + q.hlen != len(h->ntext)) {
        vector<char> lines;
        append_range(lines, data(h->ntext) + q.hoff, q.hlen);
        q.hoff = sf_put(h, data(lines), len(lines));
    }
    sf_put(h, data(n), len(n));
    sf_put(h, ": ", 2);
    sf_put(h, data(v), len(v));
    sf_put(h, "\r\n", 2);
    h->reqs[xi].hoff = q.hoff;
    h->reqs[xi].hlen = (uint32_t)len(h->ntext) - q.hoff;
    return JV_UNDEF;
}
/* send(body): the request made; a synchronous one answered now, one that failed a NetworkError */
static jv sf_xhr_send(js_vm *vm, uint32_t xi, jv body) {
    struct js_host *h = vm->host;
    sh_req q = h->reqs[xi];
    if (q.state != 1 || (q.flags & SRF_SENT)) return idl_throw_dom(vm, "InvalidStateError", "The object's state must be OPENED.");
    char ct[64];
    vector<char> v, lines, has, url;
    const char *m = data(h->ntext) + q.moff;
    int plain = (q.mlen == 3 && memcmp(m, "GET", 3) == 0) || (q.mlen == 4 && memcmp(m, "HEAD", 4) == 0);
    int simple = plain || (q.mlen == 4 && memcmp(m, "POST", 4) == 0), had = !plain && !jv_is_nullish(body);
    if (!sf_body(vm, had ? body : JV_NULL, &v, ct, sizeof ct)) return JV_HOLE;
    append_range(lines, data(h->ntext) + q.hoff, q.hlen);
    jv hv = sf_headers_new(vm, HG_NONE);
    sf_hdr_from(vm, jv_idx(hv), &lines);
    if (ct[0] && !sf_hdr_get(vm, jv_idx(hv), "content-type", 12, &has)) sf_hdr_add(vm, jv_idx(hv), "Content-Type", 12, ct, strlen(ct));
    clear(lines);
    sf_hdr_lines(vm, jv_idx(hv), 0, &lines);
    h->reqs[xi].hoff = sf_put(h, data(lines), len(lines));
    h->reqs[xi].hlen = (uint32_t)len(lines);
    h->reqs[xi].boff = sf_put(h, data(v), len(v));
    h->reqs[xi].blen = (uint32_t)len(v);
    h->reqs[xi].cred = q.flags & SRF_CREDENTIALS ? SC_INCLUDE : SC_SAME_ORIGIN;
    /* its upload's events are told where they give nothing away: its own origin, a request with a preflight, one the
       upload's listeners make to have one */
    int heard = had && !q.sync && jv_is_obj(vm->objs[q.obj].x) && script_listened(vm, SH_OBJECT_TARGET | jv_idx(vm->objs[q.obj].x));
    append_range(url, data(h->ntext) + q.uoff, q.ulen);
    push(url, 0);
    if (heard) h->reqs[xi].flags |= SRF_UPLOAD | SRF_TOLD;
    else if (!q.sync && (!simple || sf_same_origin(vm, data(url)))) h->reqs[xi].flags |= SRF_TOLD;
    sf_send(vm, xi);
    if (!q.sync) {
        sf_xhr_fire(vm, xi, "loadstart", 1);
        if (had) sf_upload_fire(vm, xi, "loadstart", 0, (double)len(v));
        sf_xhr_clock(vm, xi);
        sh_task(vm, 1, SH_TASK_XHR, xi);
        return JV_UNDEF;
    }
    sf_xhr_done(vm, xi);
    q = h->reqs[xi];
    if (!sf_failed(&q)) return JV_UNDEF;
    char msg[8400];
    snprintf(msg, sizeof msg, "Failed to load '%.*s'.", (int)(q.ulen < 8000 ? q.ulen : 8000), data(h->ntext) + q.uoff);
    return idl_throw_dom(vm, "NetworkError", msg);
}
/* abort(): a request under way ended; then, or when it was done, nothing of it left, unless a listener opened it anew */
static void sf_xhr_abort(js_vm *vm, uint32_t o) {
    struct js_host *h = vm->host;
    uint32_t xi = vm->objs[o].a, f = h->reqs[xi].flags;
    if ((f & SRF_SENT) && !(f & (SRF_DONE | SRF_ABORTED))) sf_xhr_end(vm, xi, "abort");
    xi = vm->objs[o].a;
    if (h->reqs[xi].state != 4) return;
    h->reqs[xi].state = h->reqs[xi].status = h->reqs[xi].resp = h->reqs[xi].resource = 0;
}
/* getResponseHeader(name) (one): its values joined, or null; a name the page may not read refused on the
   console; getAllResponseHeaders(): every one it may, a line each */
static jv sf_xhr_headers(js_vm *vm, uint32_t xi, int one, jv name) {
    struct js_host *h = vm->host;
    sh_req q = h->reqs[xi];
    vector<char> n, v, lines;
    if (one && !sf_bytes(vm, name, &n, "Failed to execute 'getResponseHeader' on 'XMLHttpRequest': ")) return JV_HOLE;
    if (!q.resp || q.state < 2) return one ? JV_NULL : jv_str(A_EMPTY);
    jv hv = sf_headers_new(vm, HG_NONE);
    sf_resp_lines(vm, q.resp, &lines);
    sf_hdr_from(vm, jv_idx(hv), &lines);
    if (!one) {
        clear(lines);
        sf_hdr_lines(vm, jv_idx(hv), 1, &lines);
        return sf_latin(vm, data(lines), len(lines));
    }
    if (sf_hdr_get(vm, jv_idx(hv), data(n), len(n), &v)) return sf_latin(vm, data(v), len(v));
    int cookie = (len(n) == 10 && sf_ci_eq(data(n), "set-cookie", 10)) || (len(n) == 11 && sf_ci_eq(data(n), "set-cookie2", 11));
    if (cookie || (h->resps[q.resp].type == ST_CORS && !script_header_exposed(h->nt, q.resource, data(n), len(n)))) {
        char msg[500];
        snprintf(msg, sizeof msg, "Refused to get unsafe header \"%.*s\"", (int)(len(n) < 400 ? len(n) : 400), data(n));
        sf_console(vm, msg);
    }
    return JV_NULL;
}

jv script_xhr_new(js_vm *vm, uint32_t m, uint32_t iface, uint32_t args, uint32_t argc, jv newt) {
    (void)m; (void)args; (void)argc; (void)newt;
    uint32_t o = idl_new(vm, iface, 0);
    sh_req q;
    memset(&q, 0, sizeof q);
    q.kind = SR_XHR;
    q.obj = o;
    uint32_t id = sf_req_push(vm->host, &q);
    vm->objs[o].a = id;
    vm->objs[o].x = JV_UNDEF;
    return jv_obj(o);
}
jv script_xhr_get(js_vm *vm, uint32_t m, uint32_t o) {
    struct js_host *h = vm->host;
    uint32_t id = vm->objs[o].a;
    sh_req q = h->reqs[id];
    switch (m) {
    case XMLHttpRequest_readyState: return jv_num(q.state);
    case XMLHttpRequest_timeout: return jv_num(q.timeout);
    case XMLHttpRequest_withCredentials: return jv_bool((q.flags & SRF_CREDENTIALS) != 0);
    case XMLHttpRequest_status: return jv_num(q.state >= 2 && q.resp ? q.status : 0);
    case XMLHttpRequest_responseType: return sh_cstr(vm, sf_rtypes[q.rtype]);
    case XMLHttpRequest_response: case XMLHttpRequest_responseText: return sf_xhr_response(vm, id, m == XMLHttpRequest_responseText);
    case XMLHttpRequest_upload:
        if (!jv_is_obj(vm->objs[o].x)) {
            uint32_t u = idl_new(vm, IDL_XMLHttpRequestUpload, 0);
            vm->objs[o].x = jv_obj(u);
        }
        return vm->objs[o].x;
    default: break;
    }
    /* responseURL, statusText */
    if (!q.resp || (m == XMLHttpRequest_statusText && q.state < 2)) return jv_str(A_EMPTY);
    sh_resp r = h->resps[q.resp];
    return m == XMLHttpRequest_statusText ? sf_text(vm, r.soff, r.slen) : sf_text(vm, r.uoff, r.ulen);
}
void script_xhr_set(js_vm *vm, uint32_t m, uint32_t o, jv v) {
    struct js_host *h = vm->host;
    uint32_t id = vm->objs[o].a;
    sh_req q = h->reqs[id];
    if (m == XMLHttpRequest_timeout) {
        uint32_t ms = (uint32_t)js_to_int32(js_to_number(vm, v));
        if (vm->throwing) return;
        if (q.sync) { idl_throw_dom(vm, "InvalidAccessError", "Timeouts cannot be set for synchronous requests made from a document."); return; }
        h->reqs[id].timeout = ms;
        sf_xhr_clock(vm, id);
    } else if (m == XMLHttpRequest_withCredentials) {
        if (q.state > 1 || (q.flags & SRF_SENT)) { idl_throw_dom(vm, "InvalidStateError", "The value may only be set if the object's state is UNSENT or OPENED."); return; }
        h->reqs[id].flags = js_truthy(vm, v) ? q.flags | SRF_CREDENTIALS : q.flags & ~SRF_CREDENTIALS;
    } else {
        vector<char> t;
        if (!sh_utf8(vm, v, &t)) return;
        push(t, 0);
        static const char *const rts[] = { "text", "json", "arraybuffer", "blob", "document" };
        if (!data(t)[0]) h->reqs[id].rtype = RT_TEXT;
        for (uint32_t i = 0; i < 5; i++) if (strcmp(data(t), rts[i]) == 0) h->reqs[id].rtype = i;
    }
}
jv script_xhr_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    uint32_t id = vm->objs[o].a;
    switch (m) {
    case XMLHttpRequest_open: return sf_xhr_open(vm, o, args, argc);
    case XMLHttpRequest_setRequestHeader: return sf_xhr_header(vm, id, args, argc);
    case XMLHttpRequest_send: return sf_xhr_send(vm, id, js_arg(vm, args, argc, 0));
    case XMLHttpRequest_getResponseHeader: return sf_xhr_headers(vm, id, 1, js_arg(vm, args, argc, 0));
    case XMLHttpRequest_getAllResponseHeaders: return sf_xhr_headers(vm, id, 0, JV_UNDEF);
    case XMLHttpRequest_abort: sf_xhr_abort(vm, o); return JV_UNDEF;
    default: return JV_UNDEF;
    }
}

jv script_fetch_call(js_vm *vm, uint32_t id, jv callee, jv thisv, uint32_t args, uint32_t argc, jv newt, int *handled) {
    (void)callee;
    (void)newt;
    struct js_host *h = vm->host;
    *handled = 1;
    jv a0 = js_arg(vm, args, argc, 0), a1 = js_arg(vm, args, argc, 1);
    vector<char> n, v;
    switch (id) {
    case SF_FETCH: return sf_fetch(vm, args, argc);
    case SF_RESPONSE: return sf_response_new(vm, a0, a1, 0, "Failed to construct 'Response': ");
    case SF_RESPONSE_ERROR: case SF_RESPONSE_REDIRECT: case SF_RESPONSE_JSON: return sf_response_static(vm, id, args, argc);
    case SF_RS_TEXT: case SF_RS_JSON: case SF_RS_BUFFER: case SF_RS_CLONE: {
        static const char *const what[] = { "text", "json", "arrayBuffer", "clone" };
        int is_req = sf_is(vm, thisv, HK_REQUEST);
        if (!sf_is(vm, thisv, HK_RESPONSE) && !is_req) return js_throw_msg(vm, vm->type_error_proto, "Illegal invocation");
        uint32_t ri = vm->objs[jv_idx(thisv)].a;
        if (is_req) {
            if (id == SF_RS_CLONE) return JV_UNDEF;
            sh_req q = h->reqs[ri];
            uint32_t used = (q.flags & SRF_READ) && (q.flags & SRF_BODY);
            jv p = sf_read_body(vm, id, what[id - SF_RS_TEXT], q.boff, q.blen, &used, "Request", 0, 0, 0);
            if (q.flags & SRF_BODY) h->reqs[ri].flags |= SRF_READ;
            return p;
        }
        sh_resp r = h->resps[ri];
        if (id == SF_RS_CLONE) {
            if (r.used) return js_throw_msg(vm, vm->type_error_proto, "Failed to execute 'clone' on 'Response': Response body is already used");
            /* its Headers, copied under the same guard */
            jv from = sf_resp_headers(vm, jv_idx(thisv)), hv = sf_headers_new(vm, HG_NONE);
            if (!sf_hdr_fill(vm, jv_idx(hv), from, "", "")) return JV_HOLE;
            vm->objs[jv_idx(hv)].b = vm->objs[jv_idx(from)].b;
            jv c = sf_obj(vm, HK_RESPONSE, HP_RESPONSE, sf_resp_push(h, &r));
            vm->objs[jv_idx(c)].x = hv;
            uint32_t s = sf_signal(vm, jv_idx(thisv), KEPT_rs_signal);
            if (s) idl_set_field(vm, jv_idx(c), KEPT_rs_signal, jv_obj(s));
            return c;
        }
        uint32_t used = r.used;
        jv p = sf_read_body(vm, id, what[id - SF_RS_TEXT], r.boff, r.blen, &used, "Response", sf_signal(vm, jv_idx(thisv), KEPT_rs_signal), r.sent, r.took);
        h->resps[ri].used = used && !r.nobody;
        return p;
    }
    case SF_HEADERS: {
        jv hv = sf_headers_new(vm, HG_NONE);
        if (a0 != JV_UNDEF && !sf_hdr_fill(vm, jv_idx(hv), a0, "Failed to construct 'Headers': ", "")) return JV_HOLE;
        return hv;
    }
    case SF_H_GET: case SF_H_SET: case SF_H_APPEND: case SF_H_HAS: case SF_H_DELETE: return sf_headers_op(vm, id, thisv, args, argc);
    case SF_H_COOKIES: {
        /* getSetCookie(): each Set-Cookie's value */
        if (!sf_is(vm, thisv, HK_HEADERS)) return js_throw_msg(vm, vm->type_error_proto, "Illegal invocation");
        uint32_t out = js_array_new(vm, 0);
        for (uint32_t i = vm->objs[jv_idx(thisv)].a; i; i = h->hdrs[i - 1].next) {
            sh_hdr e = h->hdrs[i - 1];
            if (e.live && e.nlen == 10 && sf_ci_eq(data(h->ntext) + e.noff, "set-cookie", 10)) js_array_push(vm, out, sf_latin(vm, data(h->ntext) + e.voff, e.vlen));
        }
        return jv_obj(out);
    }
    case SF_H_FOREACH: case SF_H_ENTRIES: case SF_H_KEYS: case SF_H_VALUES: {
        if (!sf_is(vm, thisv, HK_HEADERS)) return js_throw_msg(vm, vm->type_error_proto, "Illegal invocation");
        jv pairs = sf_hdr_sorted(vm, jv_idx(thisv));
        uint32_t pa = jv_idx(pairs);
        if (id == SF_H_FOREACH) {
            if (!js_is_callable(vm, a0)) return js_throw_msg(vm, vm->type_error_proto, "Failed to execute 'forEach' on 'Headers': The callback provided as parameter 1 is not a function.");
            for (uint32_t i = 0; i < vm->objs[pa].b; i++) {
                jv pair = js_array_get(vm, pa, i);
                jv cargs[3] = { js_array_get(vm, jv_idx(pair), 1), js_array_get(vm, jv_idx(pair), 0), thisv };
                js_call(vm, a0, a1, cargs, 3);
                if (vm->throwing) return JV_HOLE;
            }
            return JV_UNDEF;
        }
        uint32_t out = js_array_new(vm, 0);
        for (uint32_t i = 0; i < vm->objs[pa].b; i++) {
            jv pair = js_array_get(vm, pa, i);
            if (id == SF_H_ENTRIES) js_array_push(vm, out, pair);
            else js_array_push(vm, out, js_array_get(vm, jv_idx(pair), id == SF_H_KEYS ? 0 : 1));
        }
        return js_iter_object(vm, out, "Headers Iterator");
    }
    case SF_REQUEST: {
        sh_req q;
        memset(&q, 0, sizeof q);
        q.kind = SR_OBJECT;
        if (!argc) return js_throw_msg(vm, vm->type_error_proto, "Failed to construct 'Request': 1 argument required, but only 0 present.");
        if (!sf_init(vm, &q, a0, a1, "Failed to construct 'Request': ")) return JV_HOLE;
        return sf_request_of(vm, q);
    }
    case SF_RQ_CLONE: {
        if (!sf_is(vm, thisv, HK_REQUEST)) return js_throw_msg(vm, vm->type_error_proto, "Illegal invocation");
        sh_req q = h->reqs[vm->objs[jv_idx(thisv)].a];
        if ((q.flags & SRF_READ) && (q.flags & SRF_BODY)) return js_throw_msg(vm, vm->type_error_proto, "Failed to execute 'clone' on 'Request': Request body is already used");
        sf_req_lines(vm, jv_idx(thisv), &v);
        q.hoff = sf_put(h, data(v), len(v));
        q.hlen = (uint32_t)len(v);
        uint32_t s = sf_signal(vm, jv_idx(thisv), KEPT_rq_signal);
        q.signal = s ? script_signal_follow(vm, s) : 0;
        return sf_request_of(vm, q);
    }
    default: break;
    }
    *handled = 0;
    return JV_UNDEF;
}

/* ---- the unit's objects' properties ---- */

jv script_fetch_get(js_vm *vm, uint32_t o, uint32_t atom, int *handled) {
    struct js_host *h = vm->host;
    uint32_t kind = vm->objs[o].c, rec = vm->objs[o].a;
    *handled = 0;
    if (js_key_is_sym(atom)) return JV_UNDEF;
    vector<char> name;
    js_str_to_utf8(vm, atom, &name);
    push(name, 0);
    const char *nm = data(name);
    if (kind == HK_RESPONSE) {
        sh_resp r = h->resps[rec];
        *handled = 1;
        if (strcmp(nm, "status") == 0) return jv_num(r.status);
        if (strcmp(nm, "ok") == 0) return jv_bool(r.status >= 200 && r.status <= 299);
        if (strcmp(nm, "statusText") == 0) return sf_text(vm, r.soff, r.slen);
        if (strcmp(nm, "url") == 0) return sf_text(vm, r.uoff, r.ulen);
        if (strcmp(nm, "redirected") == 0) return jv_bool(r.redirected);
        if (strcmp(nm, "bodyUsed") == 0) return jv_bool(r.used);
        if (strcmp(nm, "headers") == 0) return sf_resp_headers(vm, o);
        if (strcmp(nm, "type") == 0) {
            static const char *const types[] = { "basic", "cors", "opaque", "default", "error", "opaqueredirect" };
            return sh_cstr(vm, types[r.type]);
        }
        *handled = 0;
        return JV_UNDEF;
    }
    if (kind == HK_REQUEST) {
        sh_req q = h->reqs[rec];
        *handled = 1;
        if (strcmp(nm, "method") == 0) return sf_text(vm, q.moff, q.mlen);
        if (strcmp(nm, "url") == 0) return sf_text(vm, q.uoff, q.ulen);
        if (strcmp(nm, "mode") == 0) return sh_cstr(vm, sf_modes[q.mode]);
        if (strcmp(nm, "credentials") == 0) return sh_cstr(vm, sf_creds[q.cred]);
        if (strcmp(nm, "cache") == 0) return sh_cstr(vm, sf_caches[q.cache]);
        if (strcmp(nm, "redirect") == 0) return sh_cstr(vm, sf_redirs[q.redirect]);
        if (strcmp(nm, "bodyUsed") == 0) return jv_bool((q.flags & SRF_READ) && (q.flags & SRF_BODY));
        if (strcmp(nm, "referrer") == 0) return sh_cstr(vm, "about:client");
        if (strcmp(nm, "duplex") == 0) return sh_cstr(vm, "half");
        if (strcmp(nm, "referrerPolicy") == 0 || strcmp(nm, "integrity") == 0 || strcmp(nm, "destination") == 0) return jv_str(A_EMPTY);
        if (strcmp(nm, "keepalive") == 0 || strcmp(nm, "isHistoryNavigation") == 0) return JV_FALSE;
        if (strcmp(nm, "signal") == 0) {
            /* its own signal, made now when none was given to it */
            uint32_t s = sf_signal(vm, o, KEPT_rq_signal);
            if (!s) {
                s = script_signal_new(vm);
                idl_set_field(vm, o, KEPT_rq_signal, jv_obj(s));
            }
            return jv_obj(s);
        }
        if (strcmp(nm, "headers") == 0) {
            /* its header lines, a Headers object from the first ask on, held to its guard */
            if (jv_is_obj(vm->objs[o].x)) return vm->objs[o].x;
            vector<char> lines;
            append_range(lines, data(h->ntext) + q.hoff, q.hlen);
            jv hv = sf_headers_new(vm, q.mode == SM_NO_CORS ? HG_NO_CORS : HG_REQUEST);
            sf_hdr_from(vm, jv_idx(hv), &lines);
            vm->objs[o].x = hv;
            return hv;
        }
        *handled = 0;
        return JV_UNDEF;
    }
    return JV_UNDEF;
}

/* ---- the answers, as host tasks ---- */

void script_fetch_task(js_vm *vm, uint32_t kind, uint32_t id) {
    struct js_host *h = vm->host;
    if (!id || id >= len(h->reqs)) return;
    if (kind == SH_TASK_TIMEOUT) { sf_xhr_over(vm, id); return; }
    if ((h->reqs[id].flags & SRF_ABORTED) || sf_waits(vm, id, kind)) return;
    if (kind == SH_TASK_XHR) { sf_xhr_done(vm, id); return; }
    if (kind == SH_TASK_BODY) { sf_body_task(vm, id); return; }
    sh_req q = h->reqs[id];
    sf_messages(vm, id, 0);
    /* fetch's promise settled now: the host no longer holds it */
    h->reqs[id].obj = h->reqs[id].signal = 0;
    if (sf_failed(&q)) {
        uint32_t e = js_error_new(vm, vm->type_error_proto, js_str_ascii(vm, "Failed to fetch"));
        js_promise_settle(vm, q.obj, 1, jv_obj(e));
        return;
    }
    jv resp = sf_response_of(vm, id);
    if (q.signal) idl_set_field(vm, jv_idx(resp), KEPT_rs_signal, jv_obj(q.signal));
    js_promise_resolve_with(vm, q.obj, resp);
}

/* ---- the collector's roots ---- */

/* the engine's values this unit's state holds (script.h's sh_req): each request's object, and its
   signal, while the host may use them: fetch's promise and a read's until they are settled, an
   XMLHttpRequest while its request is under way. A Request's, a Response's Headers and an
   XMLHttpRequest's upload are held by their object's own x, which the collector follows; a
   Headers object's list by the object itself */
void script_fetch_roots(js_vm *vm, vector<jv> *out) {
    struct js_host *h = vm->host;
    for (size_t i = 0; i < len(h->reqs); i++) {
        sh_req q = h->reqs[i];
        if (q.obj && (q.kind != SR_XHR || ((q.flags & SRF_SENT) && !(q.flags & (SRF_DONE | SRF_ABORTED))))) push(*out, jv_obj(q.obj));
        if (q.signal) push(*out, jv_obj(q.signal));
    }
}

/* ---- the globals ---- */

void script_fetch_setup(js_vm *vm) {
    struct js_host *h = vm->host;
    uint32_t g = vm->global;
    h->protos[HP_RESPONSE] = js_obj_new(vm, JK_PLAIN, vm->object_proto);
    h->protos[HP_REQUEST] = js_obj_new(vm, JK_PLAIN, vm->object_proto);
    h->protos[HP_HEADERS] = js_obj_new(vm, JK_PLAIN, vm->object_proto);
    sh_method(vm, g, "fetch", SF_FETCH, 1);
    uint32_t rp = h->protos[HP_RESPONSE], qp = h->protos[HP_REQUEST], hp = h->protos[HP_HEADERS];
    sh_method(vm, rp, "text", SF_RS_TEXT, 0);
    sh_method(vm, rp, "json", SF_RS_JSON, 0);
    sh_method(vm, rp, "arrayBuffer", SF_RS_BUFFER, 0);
    sh_method(vm, rp, "clone", SF_RS_CLONE, 0);
    sh_method(vm, qp, "text", SF_RS_TEXT, 0);
    sh_method(vm, qp, "json", SF_RS_JSON, 0);
    sh_method(vm, qp, "arrayBuffer", SF_RS_BUFFER, 0);
    sh_method(vm, qp, "clone", SF_RQ_CLONE, 0);
    static const char *const hm[] = { "get", "set", "append", "has", "delete", "forEach", "entries", "keys", "values" };
    for (uint32_t i = 0; i < 9; i++) sh_method(vm, hp, hm[i], SF_H_GET + i, i == 1 || i == 2 ? 2 : i >= 6 ? 0 : 1);
    sh_method(vm, hp, "getSetCookie", SF_H_COOKIES, 0);
    js_define(vm, hp, JS_KEY_ITERATOR, js_get(vm, jv_obj(hp), js_atom_ascii(vm, "entries")), JS_SHAPE_HIDDEN);
    uint32_t rc = sh_interface(vm, "Response", SF_RESPONSE, rp);
    sh_method(vm, rc, "error", SF_RESPONSE_ERROR, 0);
    sh_method(vm, rc, "redirect", SF_RESPONSE_REDIRECT, 1);
    sh_method(vm, rc, "json", SF_RESPONSE_JSON, 1);
    sh_interface(vm, "Request", SF_REQUEST, qp);
    sh_interface(vm, "Headers", SF_HEADERS, hp);
}
