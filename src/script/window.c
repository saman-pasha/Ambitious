/* src/script/window.c -- the window's own objects: history (HTML 7.4), Web Storage (HTML
   12), screen and the window's sizes (CSSOM View), matchMedia (CSSOM View 4, Media Queries
   4) and navigator's fields.

   HISTORY is the session history of a tab opened blank and navigated to the page, as
   Playwright's is: about:blank, then the page. pushState(state, title, url) adds an entry
   after the current one (those after it dropped), replaceState replaces the current one:
   the state a structured clone (primitives, arrays and plain objects; a function refused),
   the URL resolved against the document's and of its origin, location changed with it, no
   request made. back(), forward() and go(n) traverse in a task: the entry's state and URL
   the document's, popstate fired, and hashchange when only the fragment changed; to the
   blank entry, or go(0), the page navigates away. Each pushState and replaceState is a
   navigation of the reasoner's (cause history).

   STORAGE: localStorage, an origin's, kept in the profile's directory (the storage file,
   a line a key: origin, key and value, tab-separated and escaped) read when first asked
   for and written when the page comes to rest; a private session's, or one with no profile,
   for the run; sessionStorage the run's. getItem, setItem, removeItem, clear, key, length,
   and the keys as properties. Each write is recorded with its key's name, never its value:
   whether the value looks like a credential (a JWT, or a token-like value under a key named
   for one) is all the record keeps of it. The storage event fires at the origin's other
   documents, of which a page here has none.

   SCREEN: 800x600, the viewport's, 24 bits; the window's outer size the viewport's, at
   (0, 0). matchMedia(query): a MediaQueryList whose matches is the cascade's own answer to
   the query (src/css/media.c), its media the query as CSSOM serializes it; the viewport
   never changes, so change never fires. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <vector.pl>
#include <amb.pl>
#include "../net/url.h"
amb_interface(dom);
amb_interface(net);
amb_interface(script);
#include "../js/js.h"
#include "host.h"
#include "script.h"
#include "idl.h"
#include "idl/nodes.h"
#include "idl/window.h"
#include "../css/media.h"

int sh_utf8(js_vm *vm, jv v, vector<char> *out);
void sh_page_url_v(js_vm *vm, vector<char> *out);
int script_url_resolve(js_vm *vm, const char *s, size_t n, vector<char> *out);
int script_url_rewrites(const char *page, size_t pn, const char *u, size_t n);
void script_url_part(const char *u, size_t n, int part, vector<char> *out);
void script_url_broken(js_vm *vm, const char *s, size_t n, vector<char> *out);

enum { SW_LOCAL = 1, SW_SESSION = 2 };

static uint32_t sw_atom(js_vm *vm, const char *s) { return js_atom_ascii(vm, s); }

/* ---- history ---- */

/* a structured clone (HTML 2.7.3) of what JSON's data can be: primitives, arrays, plain
   objects (own enumerable string keys); a function or a host object refused, *bad the
   value refused (its string is the refusal's) */
static jv sw_clone(js_vm *vm, jv v, int depth, jv *bad) {
    if (!jv_is_obj(v)) return v;
    if (depth > 100) return js_throw_msg(vm, vm->range_error_proto, "Maximum call stack size exceeded");
    uint32_t o = jv_idx(v);
    if (js_is_callable(vm, v) || vm->objs[o].kind == JK_HOST) {
        *bad = v;
        return sh_dom_error(vm, "DataCloneError", "could not be cloned.");
    }
    jv keys = js_call(vm, js_get(vm, js_get(vm, jv_obj(vm->global), sw_atom(vm, "Object")), sw_atom(vm, "keys")), JV_UNDEF, &v, 1);
    if (vm->throwing) return JV_HOLE;
    int arr = js_truthy(vm, js_call(vm, js_get(vm, js_get(vm, jv_obj(vm->global), sw_atom(vm, "Array")), sw_atom(vm, "isArray")), JV_UNDEF, &v, 1));
    uint32_t c = arr ? js_array_new(vm, 0) : js_obj_new(vm, JK_PLAIN, vm->object_proto);
    jv lv = js_get(vm, keys, sw_atom(vm, "length"));
    uint32_t n = jv_is_num(lv) ? (uint32_t)jv_dbl(lv) : 0;
    for (uint32_t i = 0; i < n && !vm->throwing; i++) {
        jv k = js_array_get(vm, jv_idx(keys), i);
        uint32_t ka = js_atom(vm, js_to_string(vm, k));
        jv x = sw_clone(vm, js_get(vm, v, ka), depth + 1, bad);
        if (vm->throwing) return JV_HOLE;
        js_set(vm, jv_obj(c), ka, x);
    }
    return vm->throwing ? JV_HOLE : jv_obj(c);
}
/* the URL of an entry, from the host's history text */
static void sw_entry_url(struct js_host *h, uint32_t i, vector<char> *out) {
    clear(*out);
    append_range(*out, data(h->htext) + h->hents[i].uoff, h->hents[i].ulen);
}
/* the session history begun: the blank entry, then the page's */
static void sw_history_start(js_vm *vm) {
    struct js_host *h = vm->host;
    if (len(h->hents)) return;
    vector<char> page;
    sh_page_url_v(vm, &page);
    sh_hent blank, here;
    memset(&blank, 0, sizeof blank);
    blank.uoff = (uint32_t)len(h->htext);
    append_range(h->htext, "about:blank", 11);
    blank.ulen = 11;
    blank.state = JV_NULL;
    push(h->hents, blank);
    memset(&here, 0, sizeof here);
    here.uoff = (uint32_t)len(h->htext);
    append_range(h->htext, data(page), len(page));
    here.ulen = (uint32_t)len(page);
    here.state = JV_NULL;
    here.doc = 1;
    push(h->hents, here);
    h->hcur = 1;
}
/* a navigation record of the reasoner's for a history change */
static void sw_record(js_vm *vm, const char *method, const char *url, size_t n) {
    struct js_host *h = vm->host;
    script_navigation_h nh = navigation_new(h->rt);
    script_navigation *nv = &h->rt->navigation[nh.index];
    nv->run = vm->cur_run;
    nv->cause = SCRIPT_NAV_CAUSE_HISTORY;
    nv->method = text_add(h->rt, method, strlen(method));
    nv->url = text_add(h->rt, url, n);
}
static jv sw_push(js_vm *vm, int replace, jv state, jv url) {
    struct js_host *h = vm->host;
    sw_history_start(vm);
    static const char *const pre[] = { "Failed to execute 'pushState' on 'History': ", "Failed to execute 'replaceState' on 'History': " };
    jv bad = JV_UNDEF;
    jv cl = sw_clone(vm, state, 0, &bad);
    if (vm->throwing) {
        /* the clone's refusal, said as Chromium's: the value refused, as its string */
        if (bad == JV_UNDEF) return JV_HOLE;
        vm->throwing = 0;
        vm->exception = JV_UNDEF;
        vector<char> what;
        if (!sh_utf8(vm, bad, &what)) return JV_HOLE;
        vector<char> msg;
        append_range(msg, pre[replace], strlen(pre[replace]));
        append_range(msg, data(what), len(what));
        append_range(msg, " could not be cloned.", 21);
        push(msg, 0);
        return sh_dom_error(vm, "DataCloneError", data(msg));
    }
    vector<char> page, ref, abs;
    sh_page_url_v(vm, &page);
    push(page, 0);
    if (!jv_is_nullish(url) && !sh_utf8(vm, url, &ref)) return JV_HOLE;
    /* (no URL, or an empty one, is the document's own as it is, whatever its base: measured) */
    if (len(ref)) {
        int ok = script_url_resolve(vm, data(ref), len(ref), &abs);
        if (!ok) script_url_broken(vm, data(ref), len(ref), &abs);
        push(abs, 0);
        if (!ok || !script_url_rewrites(data(page), len(page) - 1, data(abs), len(abs) - 1)) {
            vector<char> msg, its;
            script_url_part(data(page), len(page) - 1, URL_ORIGIN, &its);
            append_range(msg, pre[replace], strlen(pre[replace]));
            append_range(msg, "A history state object with URL '", 33);
            append_range(msg, data(abs), len(abs) - 1);
            append_range(msg, "' cannot be created in a document with origin '", 47);
            if (strncmp(data(page), "file:", 5) == 0) append_range(msg, "null", 4);
            else append_range(msg, data(its), len(its));
            append_range(msg, "' and URL '", 11);
            append_range(msg, data(page), len(page) - 1);
            append_range(msg, "'.", 3);
            return sh_dom_error(vm, "SecurityError", data(msg));
        }
    } else append_range(abs, data(page), len(page));
    /* the states kept: the history object holds them */
    js_array_push(vm, h->hstates, cl);
    sh_hent e;
    memset(&e, 0, sizeof e);
    e.uoff = (uint32_t)len(h->htext);
    append_range(h->htext, data(abs), len(abs) - 1);
    e.ulen = (uint32_t)len(abs) - 1;
    e.state = cl;
    e.doc = 1;
    if (replace) h->hents[h->hcur] = e;
    else {
        while (len(h->hents) > (size_t)h->hcur + 1) pop(h->hents);
        push(h->hents, e);
        h->hcur++;
    }
    sh_location_set(vm, data(abs));
    sw_record(vm, replace ? "replaceState" : "pushState", data(abs), len(abs) - 1);
    return JV_UNDEF;
}
/* a traversal by delta, in a task (HTML 7.4.6.4) */
static void sw_go(js_vm *vm, int delta) {
    struct js_host *h = vm->host;
    sw_history_start(vm);
    if (delta == 0) { script_navigate(vm, SCRIPT_NAV_CAUSE_RELOAD, data(h->htext) + h->hents[h->hcur].uoff, h->hents[h->hcur].ulen); return; }
    long to = (long)h->hcur + delta;
    if (to < 0 || to >= (long)len(h->hents)) return;
    sh_task(vm, 0, SH_TASK_TRAVERSE, (uint32_t)to);
}
void script_window_task(js_vm *vm, uint32_t kind, uint32_t arg) {
    struct js_host *h = vm->host;
    if (kind != SH_TASK_TRAVERSE || arg >= len(h->hents) || h->navigated) return;
    sh_hent e = h->hents[arg];
    vector<char> url, old;
    sw_entry_url(h, arg, &url);
    sw_entry_url(h, h->hcur, &old);
    h->hcur = arg;
    if (!e.doc) {
        /* the blank entry: another document's */
        push(url, 0);
        script_navigate(vm, SCRIPT_NAV_CAUSE_HISTORY, data(url), len(url) - 1);
        h->navigated = 1;
        return;
    }
    push(url, 0);
    push(old, 0);
    sh_location_set(vm, data(url));
    script_state_event(vm, e.state);
    /* only the fragment changed: hashchange too, in a task */
    size_t a = 0, b = 0;
    while (url[a] && url[a] != '#') a++;
    while (old[b] && old[b] != '#') b++;
    if (a == b && memcmp(data(url), data(old), a) == 0 && strcmp(data(url) + a, data(old) + b) != 0)
        script_hash_event(vm, sh_cstr(vm, data(old)), sh_cstr(vm, data(url)));
}

/* ---- storage ---- */

/* the storage file's text: \\, \t and \n escaped */
static void sw_escape(const char *s, size_t n, vector<char> *out) {
    for (size_t i = 0; i < n; i++) {
        if (s[i] == '\\') append_range(*out, "\\\\", 2);
        else if (s[i] == '\t') append_range(*out, "\\t", 2);
        else if (s[i] == '\n') append_range(*out, "\\n", 2);
        else push(*out, s[i]);
    }
}
static void sw_unescape(const char *s, size_t n, vector<char> *out) {
    clear(*out);
    for (size_t i = 0; i < n; i++) {
        if (s[i] == '\\' && i + 1 < n) {
            i++;
            push(*out, s[i] == 't' ? '\t' : s[i] == 'n' ? '\n' : s[i]);
        } else push(*out, s[i]);
    }
}
/* a stored item: its area, origin, key and value in the host's storage text */
static void sw_item_add(struct js_host *h, uint32_t area, const char *o, size_t on, const char *k, size_t kn, const char *v, size_t vn) {
    sh_item it;
    memset(&it, 0, sizeof it);
    it.area = area;
    it.ooff = (uint32_t)len(h->stext);
    append_range(h->stext, o, on);
    it.olen = (uint32_t)on;
    it.koff = (uint32_t)len(h->stext);
    append_range(h->stext, k, kn);
    it.klen = (uint32_t)kn;
    it.voff = (uint32_t)len(h->stext);
    append_range(h->stext, v, vn);
    it.vlen = (uint32_t)vn;
    it.live = 1;
    push(h->items, it);
}
/* the page's origin, as storage keys it (a file: page's file://) */
static void sw_origin(js_vm *vm, vector<char> *out) {
    vector<char> page;
    sh_page_url_v(vm, &page);
    push(page, 0);
    char o[600];
    if (strncmp(data(page), "file:", 5) == 0) snprintf(o, sizeof o, "file://");
    else if (!net_url_origin(data(page), o, sizeof o)) snprintf(o, sizeof o, "null");
    clear(*out);
    append_range(*out, o, strlen(o));
}
/* localStorage read from the storage file, once */
static void sw_load(struct js_host *h) {
    if (h->sloaded) return;
    h->sloaded = 1;
    if (!len(h->spath)) return;
    vector<char> path;
    append_range(path, data(h->spath), len(h->spath));
    push(path, 0);
    vector<char> all;
    {
        own FILE *f = fopen(data(path), "rb");
        if (!f) return;
        defer(f) { fclose(f); }
        char buf[4096];
        size_t got;
        while ((got = fread(buf, 1, sizeof buf, f)) > 0) append_range(all, buf, got);
    }
    size_t i = 0;
    while (i < len(all)) {
        size_t e = i;
        while (e < len(all) && all[e] != '\n') e++;
        size_t t1 = i;
        while (t1 < e && all[t1] != '\t') t1++;
        size_t t2 = t1 < e ? t1 + 1 : e;
        while (t2 < e && all[t2] != '\t') t2++;
        if (t2 < e) {
            vector<char> o, k, v;
            sw_unescape(data(all) + i, t1 - i, &o);
            sw_unescape(data(all) + t1 + 1, t2 - t1 - 1, &k);
            sw_unescape(data(all) + t2 + 1, e - t2 - 1, &v);
            sw_item_add(h, SW_LOCAL, data(o), len(o), data(k), len(k), data(v), len(v));
        }
        i = e + 1;
    }
}
void script_storage_file(js_vm *vm, const char *path) {
    clear(vm->host->spath);
    append_range(vm->host->spath, path, strlen(path));
}
/* localStorage written back, when it changed */
void script_storage_save(js_vm *vm) {
    struct js_host *h = vm->host;
    if (!h->sdirty || !len(h->spath)) return;
    h->sdirty = 0;
    vector<char> out, path;
    for (size_t i = 0; i < len(h->items); i++) {
        sh_item it = h->items[i];
        if (!it.live || it.area != SW_LOCAL) continue;
        sw_escape(data(h->stext) + it.ooff, it.olen, &out);
        push(out, '\t');
        sw_escape(data(h->stext) + it.koff, it.klen, &out);
        push(out, '\t');
        sw_escape(data(h->stext) + it.voff, it.vlen, &out);
        push(out, '\n');
    }
    append_range(path, data(h->spath), len(h->spath));
    push(path, 0);
    own FILE *f = fopen(data(path), "wb");
    if (!f) return;
    defer(f) { fclose(f); }
    fwrite(data(out), 1, len(out), f);
}
/* an area's item of a key for the page's origin: its place plus one, 0 for none */
static uint32_t sw_find(struct js_host *h, uint32_t area, const vector<char> *origin, const char *k, size_t kn) {
    for (size_t i = 0; i < len(h->items); i++) {
        sh_item it = h->items[i];
        if (!it.live || it.area != area || it.olen != len(*origin) || it.klen != kn) continue;
        if (memcmp(data(h->stext) + it.ooff, data(*origin), it.olen) == 0 && memcmp(data(h->stext) + it.koff, k, kn) == 0) return (uint32_t)i + 1;
    }
    return 0;
}
/* whether a key names a credential (token, password, secret ...) */
static int sw_key_secret(const char *k, size_t n) {
    static const char *const words[] = { "token", "password", "passwd", "secret", "auth", "session", "credential", "apikey", "api_key", "api-key",
                                         "jwt", "bearer", "private" };
    vector<char> low;
    for (size_t i = 0; i < n; i++) push(low, (char)(k[i] >= 'A' && k[i] <= 'Z' ? k[i] + 32 : k[i]));
    push(low, 0);
    for (size_t i = 0; i < sizeof words / sizeof words[0]; i++) if (strstr(data(low), words[i])) return 1;
    return 0;
}
/* whether a value looks like a credential: a JWT's three base64url parts, or a token-like
   run (base64's or hex's characters, letters and digits, no space, 16 or more) under a key
   named for one */
static int sw_value_secret(const char *k, size_t kn, const char *v, size_t n) {
    int jwt = n > 10 && memcmp(v, "eyJ", 3) == 0, dots = 0, tokenish = n >= 16, letters = 0, digits = 0;
    for (size_t i = 0; i < n; i++) {
        char c = v[i];
        int b64 = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
        if (c == '.') dots++;
        else if (!b64) jwt = 0;
        if (!b64 && c != '.' && c != '+' && c != '/' && c != '=') tokenish = 0;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) letters = 1;
        if (c >= '0' && c <= '9') digits = 1;
    }
    if (jwt && dots == 2) return 1;
    return tokenish && letters && digits && sw_key_secret(k, kn);
}
/* a write's record: its area, the operation, its key's name and the value's length,
   whether the value looked like a credential; never the value */
static void sw_write_rec(js_vm *vm, uint32_t area, script_storage_op op, const char *k, size_t kn, size_t vn, int secret) {
    struct js_host *h = vm->host;
    script_storage_h sh = storage_new(h->rt);
    script_storage *s = &h->rt->storage[sh.index];
    s->run = vm->cur_run;
    s->area = area == SW_LOCAL ? SCRIPT_STORAGE_AREA_LOCAL : SCRIPT_STORAGE_AREA_SESSION;
    s->op = op;
    s->key = text_add(h->rt, k, kn);
    s->bytes = (uint32_t)vn;
    s->secret = (uint8_t)secret;
}
/* an origin's items of an area hold 5 Mi code units in all, the keys and the values (Chromium's 10 MiB) */
enum { SW_QUOTA = 5 * 1024 * 1024 };
/* the UTF-16 code units of UTF-8 text */
static size_t sw_units(const char *s, size_t n) {
    size_t u = 0;
    for (size_t i = 0; i < n; i++) if (((unsigned char)s[i] & 0xC0) != 0x80) u += (unsigned char)s[i] >= 0xF0 ? 2 : 1;
    return u;
}
/* whether an area has room for n bytes of a key and a value of u units, in place of the item old (0: none) */
static int sw_room(const struct js_host *h, uint32_t area, const vector<char> *origin, uint32_t old, size_t n, size_t u) {
    /* (no more units than bytes: counted alone when the bytes are too many) */
    for (int units = 0; units < 2; units++) {
        size_t all = units ? u : n;
        for (size_t i = 0; i < len(h->items); i++) {
            sh_item it = h->items[i];
            if (!it.live || i + 1 == old || it.area != area || it.olen != len(*origin) || memcmp(data(h->stext) + it.ooff, data(*origin), it.olen) != 0) continue;
            all += units ? sw_units(data(h->stext) + it.koff, it.klen) + sw_units(data(h->stext) + it.voff, it.vlen) : (size_t)it.klen + it.vlen;
        }
        if (all <= SW_QUOTA) return 1;
    }
    return 0;
}
static jv sw_set_item(js_vm *vm, uint32_t area, jv key, jv value) {
    struct js_host *h = vm->host;
    vector<char> k, v, origin;
    if (!sh_utf8(vm, key, &k) || !sh_utf8(vm, value, &v)) return JV_HOLE;
    sw_load(h);
    sw_origin(vm, &origin);
    uint32_t it = sw_find(h, area, &origin, data(k), len(k));
    if (!sw_room(h, area, &origin, it, len(k) + len(v), sw_units(data(k), len(k)) + sw_units(data(v), len(v)))) {
        vector<char> m;
        append_range(m, "Setting the value of '", 22);
        append_range(m, data(k), len(k));
        append_range(m, "' exceeded the quota.", 21);
        push(m, 0);
        return idl_throw_dom(vm, "QuotaExceededError", data(m));
    }
    if (it) h->items[it - 1].live = 0;
    sw_item_add(h, area, data(origin), len(origin), data(k), len(k), data(v), len(v));
    if (area == SW_LOCAL) h->sdirty = 1;
    sw_write_rec(vm, area, SCRIPT_STORAGE_OP_SET, data(k), len(k), len(v), sw_value_secret(data(k), len(k), data(v), len(v)));
    return JV_UNDEF;
}
/* an item's record in the runtime's: its removal, or an area's clearing */
static void sw_removed(js_vm *vm, uint32_t area, uint32_t it, const char *k, size_t kn) {
    struct js_host *h = vm->host;
    h->items[it - 1].live = 0;
    if (area == SW_LOCAL) h->sdirty = 1;
    sw_write_rec(vm, area, SCRIPT_STORAGE_OP_REMOVE, k, kn, 0, 0);
}
/* the item of a property's key (its number when it is an index) in o's area: its place plus one, 0 for none; its key's text */
static uint32_t sw_item(js_vm *vm, uint32_t o, uint32_t key, uint32_t i, vector<char> *k) {
    vector<char> origin;
    js_str_to_utf8(vm, key ? key : js_num_to_str(vm, (double)i), k);
    sw_load(vm->host);
    sw_origin(vm, &origin);
    return sw_find(vm->host, vm->objs[o].a, &origin, data(*k), len(*k));
}
/* a Storage's keys as its properties (HTML 12.2.1), after the interface's own names */
int script_window_own(js_vm *vm, uint32_t o, uint32_t key, uint32_t i, jv *v, uint32_t *flags) {
    struct js_host *h = vm->host;
    vector<char> k;
    uint32_t it = sw_item(vm, o, key, i, &k);
    if (!it) return 0;
    *flags = 0;
    *v = sh_str(vm, data(h->stext) + h->items[it - 1].voff, h->items[it - 1].vlen);
    return 1;
}
void script_window_names(js_vm *vm, uint32_t o, int enumerable, uint32_t arr) {
    (void)enumerable;
    struct js_host *h = vm->host;
    vector<char> origin;
    sw_load(h);
    sw_origin(vm, &origin);
    for (size_t i = 0; i < len(h->items); i++) {
        sh_item it = h->items[i];
        if (!it.live || it.area != vm->objs[o].a || it.olen != len(origin) || memcmp(data(h->stext) + it.ooff, data(origin), it.olen) != 0) continue;
        js_array_push(vm, arr, sh_str(vm, data(h->stext) + it.koff, it.klen));
    }
}
int script_window_put(js_vm *vm, uint32_t o, uint32_t key, uint32_t i, jv v, int *handled) {
    *handled = 1;
    sw_set_item(vm, vm->objs[o].a, jv_str(key ? key : js_num_to_str(vm, (double)i)), v);
    return !vm->throwing;
}
int script_window_delete(js_vm *vm, uint32_t o, uint32_t key, uint32_t i) {
    vector<char> k;
    uint32_t it = sw_item(vm, o, key, i, &k);
    if (!it) return -1;
    sw_removed(vm, vm->objs[o].a, it, data(k), len(k));
    return 1;
}

/* ---- matchMedia ---- */

/* a media query list as it holds now, where the cascade is (src/css/media.c), and its text */
static int sw_media(const char *q, size_t n, vector<char> *ser) {
    css_menv e;
    css_media_env(&e);
    return css_media_text(&e, q, n, ser);
}

/* ---- the members (src/script/idl/window.pl) ---- */

/* the items of o's area for the page's origin: how many (key()'s: its nth, null past them) */
static jv sw_nth(js_vm *vm, uint32_t o, double nth, int counted) {
    struct js_host *h = vm->host;
    vector<char> origin;
    sw_load(h);
    sw_origin(vm, &origin);
    uint32_t n = 0;
    for (size_t i = 0; i < len(h->items); i++) {
        sh_item it = h->items[i];
        if (!it.live || it.area != vm->objs[o].a || it.olen != len(origin) || memcmp(data(h->stext) + it.ooff, data(origin), it.olen) != 0) continue;
        if (!counted && (double)n == (double)(uint32_t)nth) return sh_str(vm, data(h->stext) + it.koff, it.klen);
        n++;
    }
    return counted ? jv_num(n) : JV_NULL;
}
static void sw_clear(js_vm *vm, uint32_t area) {
    struct js_host *h = vm->host;
    vector<char> origin;
    sw_load(h);
    sw_origin(vm, &origin);
    uint32_t n = 0;
    for (size_t i = 0; i < len(h->items); i++) {
        sh_item it = h->items[i];
        if (!it.live || it.area != area || it.olen != len(origin) || memcmp(data(h->stext) + it.ooff, data(origin), it.olen) != 0) continue;
        h->items[i].live = 0;
        n++;
    }
    if (area == SW_LOCAL) h->sdirty = 1;
    if (n) sw_write_rec(vm, area, SCRIPT_STORAGE_OP_CLEAR, "", 0, 0, 0);
}
/* the window's screen: the window's size, as a headless browser's */
static jv sw_screen(js_vm *vm) {
    uint32_t s = idl_new(vm, IDL_Screen, 0);
    css_menv e;
    css_media_env(&e);
    double w = e.screen_w, h = e.screen_h;
    idl_set_field(vm, s, Screen_width, jv_num(w));
    idl_set_field(vm, s, Screen_height, jv_num(h));
    idl_set_field(vm, s, Screen_availWidth, jv_num(w));
    idl_set_field(vm, s, Screen_availHeight, jv_num(h));
    return jv_obj(s);
}
/* a MediaQueryList: its query as it was written kept, and as it is said */
static jv sw_match_media(js_vm *vm, jv a0) {
    vector<char> q, ser;
    if (!sh_utf8(vm, a0, &q)) return JV_HOLE;
    sw_media(data(q), len(q), &ser);
    uint32_t o = idl_new(vm, IDL_MediaQueryList, HK_MQL);
    idl_set_field(vm, o, MediaQueryList_media, sh_str(vm, data(ser), len(ser)));
    idl_set_field(vm, o, KEPT_query, sh_str(vm, data(q), len(q)));
    return jv_obj(o);
}
jv script_window_get(js_vm *vm, uint32_t m, uint32_t o) {
    struct js_host *h = vm->host;
    switch (m) {
    case window_history: return jv_obj(idl_new(vm, IDL_History, 0));
    case window_localStorage: case window_sessionStorage: {
        uint32_t s = idl_new(vm, IDL_Storage, HK_STORAGE);
        vm->objs[s].a = m == window_localStorage ? SW_LOCAL : SW_SESSION;
        return jv_obj(s);
    }
    case window_screen: return sw_screen(vm);
    case Screen_orientation: return jv_obj(idl_new(vm, IDL_ScreenOrientation, 0));
    case History_length: sw_history_start(vm); return jv_num((double)len(h->hents));
    case History_state: sw_history_start(vm); return h->hents[h->hcur].state;
    case History_scrollRestoration: {
        jv v = idl_field(vm, o, KEPT_restoration);
        return v != JV_HOLE ? v : sh_cstr(vm, "auto");
    }
    case Storage_length: return sw_nth(vm, o, 0, 1);
    default: {
        /* MediaQueryList's matches: the query as it holds now */
        jv q = idl_field(vm, o, KEPT_query);
        vector<char> t, ser;
        if (q == JV_HOLE || !jv_is_str(q)) return JV_FALSE;
        js_str_to_utf8(vm, jv_idx(q), &t);
        return jv_bool(sw_media(data(t), len(t), &ser));
    }
    }
}
/* history.scrollRestoration, one of its two words */
void script_window_set(js_vm *vm, uint32_t m, uint32_t o, jv v) {
    (void)m;
    static const char *const words[] = { "auto", "manual" };
    int k = idl_enum(vm, v, words, 2, "ScrollRestoration");
    if (k >= 0) idl_set_field(vm, o, KEPT_restoration, sh_cstr(vm, words[k]));
}
jv script_window_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    struct js_host *h = vm->host;
    jv a0 = js_arg(vm, args, argc, 0), a1 = js_arg(vm, args, argc, 1), a2 = js_arg(vm, args, argc, 2);
    switch (m) {
    case window_matchMedia: return sw_match_media(vm, a0);
    case History_pushState: case History_replaceState:
        /* the title, which says nothing, is a string all the same */
        return js_to_string(vm, a1) ? sw_push(vm, m == History_replaceState, a0, a2) : JV_HOLE;
    case History_back: sw_go(vm, -1); return JV_UNDEF;
    case History_forward: sw_go(vm, 1); return JV_UNDEF;
    case History_go: {
        double n = argc ? js_to_number(vm, a0) : 0;
        if (vm->throwing) return JV_HOLE;
        sw_go(vm, n != n ? 0 : (int)n);
        return JV_UNDEF;
    }
    case Storage_setItem: return sw_set_item(vm, vm->objs[o].a, a0, a1);
    case Storage_key: {
        double n = js_to_number(vm, a0);
        return vm->throwing ? JV_HOLE : sw_nth(vm, o, n, 0);
    }
    case Storage_clear: sw_clear(vm, vm->objs[o].a); return JV_UNDEF;
    case Storage_getItem: case Storage_removeItem: {
        uint32_t s = js_to_string(vm, a0);
        vector<char> k;
        if (!s) return JV_HOLE;
        uint32_t it = sw_item(vm, o, s, 0, &k);
        if (m == Storage_getItem) return it ? sh_str(vm, data(h->stext) + h->items[it - 1].voff, h->items[it - 1].vlen) : JV_NULL;
        if (it) sw_removed(vm, vm->objs[o].a, it, data(k), len(k));
        return JV_UNDEF;
    }
    /* a MediaQueryList's addListener and removeListener: change's listeners, which the fixed viewport never calls */
    default: return jv_is_nullish(a0) || jv_is_obj(a0) ? JV_UNDEF : idl_throw(vm, "parameter 1 is not of type 'Object'.");
    }
}

/* the collector's roots of this unit (script.h's sh_hent, the host's hstates): each
   history entry's state, and the array that keeps every state pushed (the stored items are
   text, no value) */
void script_window_roots(js_vm *vm, vector<jv> *out) {
    struct js_host *h = vm->host;
    for (size_t i = 0; i < len(h->hents); i++) push(*out, h->hents[i].state);
    if (h->hstates) push(*out, jv_obj(h->hstates));
}

void script_window_setup(js_vm *vm) {
    struct js_host *h = vm->host;
    h->hstates = js_array_new(vm, 0);
    /* the window itself, as large as its screen, and the px of the device to one of the page's */
    css_menv e;
    css_media_env(&e);
    idl_set_field(vm, vm->global, window_outerWidth, jv_num(e.screen_w));
    idl_set_field(vm, vm->global, window_outerHeight, jv_num(e.screen_h));
    idl_set_field(vm, vm->global, window_devicePixelRatio, jv_num(e.dppx));
}
