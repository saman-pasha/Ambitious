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
   (0, 0). matchMedia(query): a MediaQueryList whose matches is the query against the
   viewport (width, height, aspect-ratio, orientation, resolution, the user's preferences as
   Chromium's headless shell has them, hover and pointer, color), its media the query as
   CSSOM serializes it; the viewport never changes, so change never fires. */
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
#include "idl/window.h"

int sh_utf8(js_vm *vm, jv v, vector<char> *out);
void sh_page_url_v(js_vm *vm, vector<char> *out);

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
    vector<char> page, ref;
    sh_page_url_v(vm, &page);
    char abs[8400];
    push(page, 0);
    if (!jv_is_nullish(url)) {
        if (!sh_utf8(vm, url, &ref)) return JV_HOLE;
        push(ref, 0);
        if (!net_url_resolve_enc(data(page), data(ref), vm->host->charset - 1, abs, sizeof abs)) {
            char msg[600];
            snprintf(msg, sizeof msg, "%sAn invalid URL '%s' was given.", pre[replace], data(ref));
            return sh_dom_error(vm, "SecurityError", msg);
        }
        /* the fragment the resolution drops, put back */
        size_t hn = 0;
        while (ref[hn] && ref[hn] != '#') hn++;
        if (ref[hn] == '#' && strlen(abs) + strlen(data(ref) + hn) < sizeof abs) strcat(abs, data(ref) + hn);
        char o1[600], o2[600];
        int a = net_url_origin(data(page), o1, sizeof o1), b = net_url_origin(abs, o2, sizeof o2);
        if (!a || !b || strcmp(o1, o2) != 0) {
            char msg[9000];
            /* (a char array beside a string literal in a conditional is miscompiled: a toolchain finding) */
            if (!a) snprintf(o1, sizeof o1, "null");
            snprintf(msg, sizeof msg, "%sA history state object with URL '%s' cannot be created in a document with origin '%s' and URL '%s'.", pre[replace],
                     abs, o1, data(page));
            return sh_dom_error(vm, "SecurityError", msg);
        }
    } else snprintf(abs, sizeof abs, "%s", data(page));
    /* the states kept: the history object holds them */
    js_array_push(vm, h->hstates, cl);
    sh_hent e;
    memset(&e, 0, sizeof e);
    e.uoff = (uint32_t)len(h->htext);
    append_range(h->htext, abs, strlen(abs));
    e.ulen = (uint32_t)strlen(abs);
    e.state = cl;
    e.doc = 1;
    if (replace) h->hents[h->hcur] = e;
    else {
        while (len(h->hents) > (size_t)h->hcur + 1) pop(h->hents);
        push(h->hents, e);
        h->hcur++;
    }
    sh_location_set(vm, abs);
    sw_record(vm, replace ? "replaceState" : "pushState", abs, strlen(abs));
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

static int sw_ws(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }
/* a length in px (px, em: 16px, 0), or a ratio's value, or a resolution in dppx; -1 when not one */
static double sw_value(const char *s, size_t n, int *ratio) {
    *ratio = 0;
    char buf[64];
    if (n >= sizeof buf) return -1;
    memcpy(buf, s, n);
    buf[n] = 0;
    char *slash = strchr(buf, '/');
    if (slash) {
        *ratio = 1;
        double a = atof(buf), b = atof(slash + 1);
        return b > 0 ? a / b : -1;
    }
    char *end = 0;
    double v = strtod(buf, &end);
    if (end == buf) return -1;
    while (*end && sw_ws(*end)) end++;
    if (!*end) return v == 0 ? 0 : (*ratio = 1, v);
    if (strcmp(end, "px") == 0) return v;
    if (strcmp(end, "em") == 0 || strcmp(end, "rem") == 0) return v * 16;
    if (strcmp(end, "dppx") == 0 || strcmp(end, "x") == 0) return v;
    if (strcmp(end, "dpi") == 0) return v / 96;
    if (strcmp(end, "dpcm") == 0) return v * 2.54 / 96;
    return -1;
}
/* a feature's value against the viewport: 1 true, 0 false, -1 not a feature this knows */
static int sw_feature(const char *name, size_t nn, const char *val, size_t vn, int has_val, int cmp) {
    double w = 800, hh = 600;
#define SW_IS(s) (nn == strlen(s) && memcmp(name, s, nn) == 0)
#define SW_VAL(s) (vn == strlen(s) && memcmp(val, s, vn) == 0)
    int ratio = 0;
    double v = has_val ? sw_value(val, vn, &ratio) : 0;
    double actual = -1;
    const char *base = name;
    size_t bn = nn;
    int mode = cmp;   /* 0 equal, 1 min (>=), 2 max (<=), 3 >, 4 < */
    if (!cmp && nn > 4 && memcmp(name, "min-", 4) == 0) { base = name + 4; bn = nn - 4; mode = 1; }
    else if (!cmp && nn > 4 && memcmp(name, "max-", 4) == 0) { base = name + 4; bn = nn - 4; mode = 2; }
    if (bn == 5 && memcmp(base, "width", 5) == 0) actual = w;
    else if (bn == 6 && memcmp(base, "height", 6) == 0) actual = hh;
    else if (bn == 12 && memcmp(base, "aspect-ratio", 12) == 0) actual = w / hh;
    else if (bn == 10 && memcmp(base, "resolution", 10) == 0) actual = 1;
    else if (bn == 5 && memcmp(base, "color", 5) == 0) actual = 8;
    else if (bn == 10 && memcmp(base, "monochrome", 10) == 0) actual = 0;
    if (actual >= 0) {
        if (!has_val) return actual != 0;
        if (v < 0) return -1;
        if (mode == 0) return actual == v;
        if (mode == 1) return actual >= v;
        if (mode == 2) return actual <= v;
        if (mode == 3) return actual > v;
        return actual < v;
    }
    if (mode) return -1;
    if (SW_IS("orientation")) return has_val ? SW_VAL("landscape") : 1;
    if (SW_IS("prefers-color-scheme")) return has_val ? SW_VAL("light") : 1;
    if (SW_IS("prefers-reduced-motion") || SW_IS("prefers-contrast") || SW_IS("prefers-reduced-transparency") || SW_IS("prefers-reduced-data"))
        return has_val ? SW_VAL("no-preference") : 0;
    if (SW_IS("forced-colors") || SW_IS("inverted-colors")) return has_val ? SW_VAL("none") : 0;
    if (SW_IS("hover") || SW_IS("any-hover")) return has_val ? SW_VAL("hover") : 1;
    if (SW_IS("pointer") || SW_IS("any-pointer")) return has_val ? SW_VAL("fine") : 1;
    if (SW_IS("display-mode")) return has_val ? SW_VAL("browser") : 1;
    if (SW_IS("scripting")) return has_val ? SW_VAL("enabled") : 1;
    if (SW_IS("grid")) return has_val ? SW_VAL("0") : 0;
    if (SW_IS("color-gamut")) return has_val ? SW_VAL("srgb") : 1;
    if (SW_IS("update")) return has_val ? SW_VAL("fast") : 1;
#undef SW_IS
#undef SW_VAL
    return -1;
}
/* a feature in parentheses, plain or a range ((width >= 600px), (400px < width < 1000px)):
   its value, and its serialization appended; -1 not one this reads */
static int sw_paren(const char *s, size_t n, vector<char> *ser) {
    size_t c = 0;
    while (c < n && s[c] != ':' && s[c] != '<' && s[c] != '>' && s[c] != '=') c++;
    if (c >= n) {
        /* a boolean feature */
        size_t a = 0, b = n;
        while (a < b && sw_ws(s[a])) a++;
        while (b > a && sw_ws(s[b - 1])) b--;
        push(*ser, '(');
        append_range(*ser, s + a, b - a);
        push(*ser, ')');
        return sw_feature(s + a, b - a, "", 0, 0, 0);
    }
    if (s[c] == ':') {
        size_t a = 0, b = c, va = c + 1, vb = n;
        while (a < b && sw_ws(s[a])) a++;
        while (b > a && sw_ws(s[b - 1])) b--;
        while (va < vb && sw_ws(s[va])) va++;
        while (vb > va && sw_ws(s[vb - 1])) vb--;
        push(*ser, '(');
        append_range(*ser, s + a, b - a);
        append_range(*ser, ": ", 2);
        /* a ratio written with spaces about its slash */
        for (size_t i = va; i < vb; i++) {
            if (s[i] == '/') {
                while (len(*ser) && (*ser)[len(*ser) - 1] == ' ') pop(*ser);
                append_range(*ser, " / ", 3);
                while (i + 1 < vb && sw_ws(s[i + 1])) i++;
            } else if (!sw_ws(s[i]) || (i + 1 < vb && s[i + 1] != '/')) push(*ser, s[i]);
        }
        push(*ser, ')');
        return sw_feature(s + a, b - a, s + va, vb - va, 1, 0);
    }
    /* a range: the text as it is, its comparisons each checked */
    push(*ser, '(');
    append_range(*ser, s, n);
    push(*ser, ')');
    /* split into operands and operators */
    vector<uint32_t> parts;
    size_t i = 0;
    while (i < n) {
        while (i < n && sw_ws(s[i])) i++;
        size_t b = i;
        if (i < n && (s[i] == '<' || s[i] == '>' || s[i] == '=')) { i++; if (i < n && s[i] == '=') i++; }
        else while (i < n && !sw_ws(s[i]) && s[i] != '<' && s[i] != '>' && s[i] != '=') i++;
        if (i > b) { push(parts, (uint32_t)b); push(parts, (uint32_t)(i - b)); }
    }
    size_t np = len(parts) / 2;
    if (np != 3 && np != 5) return -1;
    int all = 1;
    for (size_t k = 0; k + 2 < np; k += 2) {
        const char *l = s + parts[2 * k], *op = s + parts[2 * k + 2], *r = s + parts[2 * k + 4];
        size_t ln = parts[2 * k + 1], opn = parts[2 * k + 3], rn = parts[2 * k + 5];
        /* the feature's side: the name's (letters and hyphens) */
        int name_left = (l[0] >= 'a' && l[0] <= 'z');
        int lt = op[0] == '<', ge = opn == 2, eq = op[0] == '=';
        int mode;
        if (eq) mode = 0;
        else if (name_left) mode = lt ? (ge ? 2 : 4) : (ge ? 1 : 3);
        else mode = lt ? (ge ? 1 : 3) : (ge ? 2 : 4);
        int got = name_left ? sw_feature(l, ln, r, rn, 1, mode ? mode : 5) : sw_feature(r, rn, l, ln, 1, mode ? mode : 5);
        if (mode == 0) got = name_left ? sw_feature(l, ln, r, rn, 1, 0) : sw_feature(r, rn, l, ln, 1, 0);
        if (got < 0) return -1;
        if (!got) all = 0;
    }
    return all;
}
/* one query: [not|only] type? (and feature)*: 1, 0, or -1 when it is not one */
static int sw_query(const char *s, size_t n, vector<char> *ser) {
    size_t i = 0;
    int neg = 0, ok = 1, words = 0, features = 0;
    vector<char> type, conds;
    while (i < n) {
        while (i < n && sw_ws(s[i])) i++;
        if (i >= n) break;
        if (s[i] == '(') {
            size_t depth = 0, e = i;
            for (; e < n; e++) { if (s[e] == '(') depth++; else if (s[e] == ')' && --depth == 0) break; }
            if (e >= n) return -1;
            if (len(conds)) append_range(conds, " and ", 5);
            int got = sw_paren(s + i + 1, e - i - 1, &conds);
            if (got < 0) return -1;
            if (!got) ok = 0;
            features++;
            i = e + 1;
            continue;
        }
        size_t b = i;
        while (i < n && !sw_ws(s[i]) && s[i] != '(') i++;
        const char *w = s + b;
        size_t wn = i - b;
        words++;
        if (wn == 3 && memcmp(w, "not", 3) == 0 && words == 1) { neg = 1; continue; }
        if (wn == 4 && memcmp(w, "only", 4) == 0 && words == 1) { append_range(type, "only ", 5); continue; }
        if (wn == 3 && memcmp(w, "and", 3) == 0) continue;
        if (len(type) && type[len(type) - 1] != ' ') return -1;
        if (wn == 3 && memcmp(w, "all", 3) == 0) { append_range(type, "all", 3); continue; }
        if (wn == 6 && memcmp(w, "screen", 6) == 0) { append_range(type, "screen", 6); continue; }
        if ((wn == 5 && memcmp(w, "print", 5) == 0) || (wn == 6 && memcmp(w, "speech", 6) == 0)) { append_range(type, w, wn); ok = 0; continue; }
        return -1;
    }
    /* the serialization: not, the type (all omitted before conditions), the conditions */
    if (neg) append_range(*ser, "not ", 4);
    int all_only = len(type) == 3 && memcmp(data(type), "all", 3) == 0;
    if (len(type) && !(all_only && features)) {
        append_range(*ser, data(type), len(type));
        if (features) append_range(*ser, " and ", 5);
    }
    append_range(*ser, data(conds), len(conds));
    return neg ? !ok : ok;
}
/* a media query list: its matching and its serialization (an invalid one's text as given) */
static int sw_media(const char *q, size_t n, vector<char> *ser) {
    vector<char> low;
    for (size_t i = 0; i < n; i++) push(low, (char)(q[i] >= 'A' && q[i] <= 'Z' ? q[i] + 32 : q[i]));
    size_t a = 0;
    while (a < n && sw_ws(low[a])) a++;
    if (a >= n) return 1;
    int any = 0, bad = 0;
    clear(*ser);
    size_t i = 0;
    while (i <= n) {
        size_t e = i;
        int depth = 0;
        while (e < n && (low[e] != ',' || depth)) { if (low[e] == '(') depth++; else if (low[e] == ')') depth--; e++; }
        vector<char> one;
        int got = sw_query(data(low) + i, e - i, &one);
        if (got < 0) bad = 1;
        if (got > 0) any = 1;
        if (len(*ser)) append_range(*ser, ", ", 2);
        append_range(*ser, data(one), len(one));
        i = e + 1;
    }
    if (bad) {
        clear(*ser);
        append_range(*ser, q, n);
        return 0;
    }
    return any;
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
/* the window's screen: the viewport's size, as a headless browser's */
static jv sw_screen(js_vm *vm) {
    uint32_t s = idl_new(vm, IDL_Screen, 0);
    double w = vm->host->view_w, h = vm->host->view_h;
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
/* history.scrollRestoration, one of its two words (another ignored) */
void script_window_set(js_vm *vm, uint32_t m, uint32_t o, jv v) {
    (void)m;
    vector<char> t;
    if (!sh_utf8(vm, v, &t)) return;
    if ((len(t) == 4 && memcmp(data(t), "auto", 4) == 0) || (len(t) == 6 && memcmp(data(t), "manual", 6) == 0))
        idl_set_field(vm, o, KEPT_restoration, sh_str(vm, data(t), len(t)));
}
jv script_window_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    struct js_host *h = vm->host;
    jv a0 = js_arg(vm, args, argc, 0), a1 = js_arg(vm, args, argc, 1), a2 = js_arg(vm, args, argc, 2);
    switch (m) {
    case window_matchMedia: return sw_match_media(vm, a0);
    case History_pushState: case History_replaceState: return sw_push(vm, m == History_replaceState, a0, a2);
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
    default: return JV_UNDEF;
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
    idl_set_field(vm, vm->global, window_outerWidth, jv_num(h->view_w));
    idl_set_field(vm, vm->global, window_outerHeight, jv_num(h->view_h));
}
