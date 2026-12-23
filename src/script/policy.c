/* src/script/policy.c -- document.featurePolicy and an iframe's (Permissions Policy 6; Phase 12at, item 3): which of the
   browser's features a document may use, as its scripts ask.

   THE FEATURES are the names headless Chromium 159 knows, in its features()' order, each with its default allowlist:
   every origin (a * before the name here) or the document's own. Ambitious has few of them; what is told is the policy, not
   that a feature works.

   A DOCUMENT'S POLICY is its response's Permissions-Policy header (a structured dictionary: a feature, then *, self or a
   list of origins; the last of two for one feature counts, and one that is no dictionary counts for nothing; what is wrong
   with it the page's console is told), over what it
   inherits: a frame has a feature only when its parent document has it, the parent's header does not keep the frame's
   origin from it, and its iframe's allow attribute gives it, or, unnamed there, its default does. An iframe's own object
   says the same of the document its src would load. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <vector.pl>
#include <amb.pl>
amb_interface(dom);
amb_interface(net);
amb_interface(script);
#include "../js/js.h"
#include "host.h"
#include "script.h"
#include "idl.h"
#include "idl/policy.h"

int sh_utf8(js_vm *vm, jv v, vector<char> *out);
void sh_page_url_v(js_vm *vm, vector<char> *out);
int net_url_origin(const char *url, char *out, size_t cap);
int net_url_whole(const char *base, const char *ref, size_t n, int enc, vector<char> *out);

static const char *const pc_features[] = {
    "geolocation", "ch-ua-full-version-list", "cross-origin-isolated", "screen-wake-lock", "on-device-speech-recognition", "translator",
    "publickey-credentials-get", "ch-ua-arch", "compute-pressure", "*focus-without-user-activation", "ch-prefers-reduced-transparency",
    "deferred-fetch", "web-app-installation", "usb", "*ch-save-data", "publickey-credentials-create", "*deferred-fetch-minimal",
    "ch-downlink", "ch-ua-form-factors", "otp-credentials", "payment", "*ch-ua", "ch-ua-model", "ch-ect", "autoplay", "camera",
    "language-detector", "*private-state-token-issuance", "digital-credentials-get", "accelerometer", "ch-ua-platform-version",
    "idle-detection", "language-model", "speaker-selection", "ch-viewport-height", "captured-surface-control", "local-fonts",
    "*ch-ua-platform", "midi", "ch-ua-full-version", "xr-spatial-tracking", "clipboard-read", "*gamepad", "display-capture",
    "keyboard-map", "*aria-notify", "local-network", "*ch-ua-high-entropy-values", "ch-width", "ch-prefers-reduced-motion",
    "encrypted-media", "local-network-access", "gyroscope", "serial", "ch-rtt", "*ch-ua-mobile", "window-management", "*unload", "ch-dpr",
    "ch-prefers-color-scheme", "ch-ua-wow64", "fullscreen", "identity-credentials-get", "*private-state-token-redemption", "hid",
    "summarizer", "ch-ua-bitness", "digital-credentials-create", "*storage-access", "*sync-xhr", "ch-device-memory",
    "ch-viewport-width", "*picture-in-picture", "loopback-network", "magnetometer", "clipboard-write",
    "*media-playback-while-not-visible", "microphone" };
enum { PC_N = sizeof pc_features / sizeof pc_features[0], PC_ORIGIN = 512 };

static const char *pc_name(int f) { return pc_features[f] + (pc_features[f][0] == '*'); }
static int pc_find(const char *s, size_t n) {
    for (int f = 0; f < PC_N; f++) if (strlen(pc_name(f)) == n && memcmp(pc_name(f), s, n) == 0) return f;
    return -1;
}

/* what a header or an allow attribute says of a feature: whether it does, every origin, the document's own, the src's, and
   the origins it names (a line each) */
typedef struct pc_rule { int given, all, self, src; vector<char> origins; } pc_rule;

/* an origin it names: 0 for a text that is none */
static int pc_rule_origin(pc_rule *r, const char *s, size_t n) {
    vector<char> u;
    char og[PC_ORIGIN];
    append_range(u, s, n);
    push(u, 0);
    if (!net_url_origin(data(u), og, sizeof og) || strcmp(og, "null") == 0) return 0;
    append_range(r->origins, og, strlen(og));
    push(r->origins, '\n');
    return 1;
}
static int pc_rule_has(const pc_rule *r, const char *origin) {
    size_t n = strlen(origin), i = 0;
    while (i < len(r->origins)) {
        size_t b = i;
        while (r->origins[i] != '\n') i++;
        if (i - b == n && memcmp(data(r->origins) + b, origin, n) == 0) return 1;
        i++;
    }
    return 0;
}

/* ---- the header: a structured dictionary (RFC 9651) ---- */

static int pc_lower(char c) { return c >= 'a' && c <= 'z'; }
static int pc_digit(char c) { return c >= '0' && c <= '9'; }
static int pc_word(char c) { return pc_lower(c) || (c >= 'A' && c <= 'Z') || pc_digit(c) || (c && strchr("!#$%&'*+-.^_`|~:/", c) != 0); }
static size_t pc_blank(const char *s, size_t n, size_t i) {
    while (i < n && (s[i] == ' ' || s[i] == '\t')) i++;
    return i;
}
/* a name past i (a member's, a parameter's): the place past it, 0 for none */
static size_t pc_key(const char *s, size_t n, size_t i) {
    if (i >= n || (!pc_lower(s[i]) && s[i] != '*')) return 0;
    while (i < n && (pc_lower(s[i]) || pc_digit(s[i]) || s[i] == '_' || s[i] == '-' || s[i] == '.' || s[i] == '*')) i++;
    return i;
}
/* one item past i: a token, a string (its text without its quotes) or another kind; the place past it, 0 for a fault */
enum { PC_OTHER, PC_TOKEN, PC_STRING };
static size_t pc_item(const char *s, size_t n, size_t i, int *kind, vector<char> *text) {
    size_t b = i;
    *kind = PC_OTHER;
    clear(*text);
    if (i >= n) return 0;
    if (s[i] == '"') {
        for (i++; i < n && s[i] != '"'; i++) {
            if (s[i] == '\\' && (++i >= n || (s[i] != '"' && s[i] != '\\'))) return 0;
            push(*text, s[i]);
        }
        *kind = PC_STRING;
        return i < n ? i + 1 : 0;
    }
    if (s[i] == '*' || pc_lower(s[i]) || (s[i] >= 'A' && s[i] <= 'Z')) {
        while (i < n && pc_word(s[i])) i++;
        append_range(*text, s + b, i - b);
        *kind = PC_TOKEN;
        return i;
    }
    if (s[i] == '?') return i + 1 < n && (s[i + 1] == '0' || s[i + 1] == '1') ? i + 2 : 0;
    if (s[i] == ':') { for (i++; i < n && s[i] != ':'; i++) {} return i < n ? i + 1 : 0; }
    if (s[i] == '-') i++;
    if (i >= n || !pc_digit(s[i])) return 0;
    while (i < n && (pc_digit(s[i]) || s[i] == '.')) i++;
    return i;
}
/* parameters (;name, ;name=item) passed over: the place past them, 0 for a fault */
static size_t pc_params(const char *s, size_t n, size_t i) {
    vector<char> t;
    int k;
    while (i && i < n && s[i] == ';') {
        i = pc_key(s, n, pc_blank(s, n, i + 1));
        if (i && i < n && s[i] == '=') i = pc_item(s, n, i + 1, &k, &t);
    }
    return i;
}
/* a member of the dictionary: its name, and its value when it has one */
typedef struct pc_member { size_t name, name_end, value, value_end; } pc_member;
/* the one at *i, *i past it: 1; 0 past the last; -1 for a fault */
static int pc_next(const char *s, size_t n, size_t *i, pc_member *m) {
    vector<char> t;
    int k;
    size_t p = pc_blank(s, n, *i);
    if (p >= n) return 0;
    m->name = p;
    m->name_end = m->value = m->value_end = p = pc_key(s, n, p);
    if (!p) return -1;
    if (p < n && s[p] == '=') {
        m->value = ++p;
        if (p < n && s[p] == '(') {
            for (p = pc_blank(s, n, p + 1); p && p < n && s[p] != ')';) {
                p = pc_item(s, n, p, &k, &t);
                if (p) p = pc_params(s, n, p);
                if (p && p < n && s[p] != ' ' && s[p] != ')') return -1;
                if (p) p = pc_blank(s, n, p);
            }
            p = p && p < n ? p + 1 : 0;
        } else p = pc_item(s, n, p, &k, &t);
        m->value_end = p;
    }
    if (p) p = pc_params(s, n, p);
    if (!p) return -1;
    p = pc_blank(s, n, p);
    if (p < n && (s[p] != ',' || pc_blank(s, n, p + 1) >= n)) return -1;
    *i = p < n ? p + 1 : p;
    return 1;
}
/* what a member's value says of its feature; its items that no allowlist holds, and the strings that are no origin, each
   given to a page's console (told: 1 the first, 2 the second; 0 neither) */
static void pc_note(js_vm *vm, uint32_t level, const char *what, const char *name, size_t n, const char *rest) {
    vector<char> m;
    append_range(m, "Error with Permissions-Policy header: ", 38);
    append_range(m, what, strlen(what));
    append_range(m, name, n > 300 ? 300 : n);
    append_range(m, rest, strlen(rest));
    push(m, 0);
    script_console_note(vm, level, data(m));
}
static void pc_value(js_vm *vm, const char *s, const pc_member *m, int told, pc_rule *r) {
    vector<char> t, bad;
    int k;
    size_t e = m->value_end, i = m->value, list = i < e && s[i] == '(';
    if (list) { i = pc_blank(s, e, i + 1); e--; }
    r->given = 1;
    if (m->value == m->value_end) { i = 0; e = 1; }
    while (i < e) {
        k = PC_OTHER;
        size_t p = m->value == m->value_end ? e : pc_item(s, e, i, &k, &t);
        if (p && p < e) p = pc_blank(s, e, pc_params(s, e, p));
        i = p ? p : e;
        if ((k == PC_TOKEN || k == PC_STRING) && len(t) == 1 && t[0] == '*') r->all = 1;
        else if (k == PC_TOKEN && len(t) == 4 && memcmp(data(t), "self", 4) == 0) r->self = 1;
        else if (k == PC_STRING) { if (!pc_rule_origin(r, data(t), len(t)) && told == 2) pc_note(vm, 2, "Unrecognized origin: '", data(t), len(t), "'."); }
        else if (told == 1) {
            clear(bad);
            if (k == PC_TOKEN) { push(bad, '('); append_range(bad, data(t), len(t)); push(bad, ')'); }
            append_range(bad, " for feature ", 13);
            append_range(bad, s + m->name, m->name_end - m->name);
            pc_note(vm, 2, "Invalid allowlist item", data(bad), len(bad), k == PC_TOKEN ? ". Allowlist item must be *, self or quoted url." : ". Allowlist item must be *, self, or quoted url.");
        }
    }
}
/* the document's header, its lines one after another */
static void pc_header_text(js_vm *vm, vector<char> *all) {
    struct js_host *h = vm->host;
    size_t at = 0, a, an, v, vn;
    vector<char> head;
    if (!h->nt || !h->page || h->page >= h->nt->resource_len) return;
    amb_span sp = h->nt->resource[h->page].head;
    if (!sp.len) return;
    append_range(head, text_ptr(h->nt, sp), sp.len);
    while (script_line_next(data(head), len(head), &at, &a, &an, &v, &vn)) {
        if (an != 18 || !sh_ci_eq(data(head) + a, "permissions-policy", 18)) continue;
        if (len(*all)) push(*all, ',');
        append_range(*all, data(head) + v, vn);
    }
}
/* its rule for a feature: the last member of the name; a header with a fault says nothing */
static void pc_header(js_vm *vm, int f, pc_rule *out) {
    vector<char> all;
    size_t i = 0, want = strlen(pc_name(f));
    pc_member m = { 0 }, mine = { 0 };
    int k;
    pc_header_text(vm, &all);
    while ((k = pc_next(data(all), len(all), &i, &m)) == 1) if (m.name_end - m.name == want && memcmp(data(all) + m.name, pc_name(f), want) == 0) mine = m;
    if (k == 0 && mine.name_end) pc_value(vm, data(all), &mine, 0, out);
}
/* the page's header read as its scripts begin: what is wrong with it told on the console, as Chromium tells it */
void script_policy_setup(js_vm *vm) {
    vector<char> all;
    vector<pc_member> ms;
    pc_member m = { 0 };
    size_t i = 0;
    int k;
    pc_header_text(vm, &all);
    if (!len(all)) return;
    while ((k = pc_next(data(all), len(all), &i, &m)) == 1) {
        /* a name given again: its last value, at its first place */
        size_t w = 0, n = m.name_end - m.name;
        while (w < len(ms) && (ms[w].name_end - ms[w].name != n || memcmp(data(all) + ms[w].name, data(all) + m.name, n) != 0)) w++;
        if (w < len(ms)) ms[w] = m;
        else if (len(ms) < 1000) push(ms, m);
    }
    if (k < 0) { pc_note(vm, 3, "Parse of permissions policy failed because of errors reported by structured header parser.", "", 0, ""); return; }
    for (int told = 1; told < 3; told++)
        for (size_t w = 0; w < len(ms); w++) {
            pc_rule r = { 0 };
            pc_member x = ms[w];
            if (told == 2 && pc_find(data(all) + x.name, x.name_end - x.name) < 0) pc_note(vm, 2, "Unrecognized feature: '", data(all) + x.name, x.name_end - x.name, "'.");
            else pc_value(vm, data(all), &x, told, &r);
        }
}

/* ---- an iframe's allow attribute: features, each with its origins, a ; or a , between them ---- */

static void pc_allow(const dom_document *d, uint32_t x, int f, pc_rule *out) {
    uint32_t at = sh_attr_z(d, x, "allow");
    vector<char> s;
    if (at) append_range(s, text_ptr(d, d->attr[at].value), d->attr[at].value.len);
    push(s, ';');
    for (size_t i = 0, b = 0; i < len(s); i++) {
        if (s[i] != ';' && s[i] != ',') continue;
        size_t p = b, words = 0;
        int mine = 0;
        b = i + 1;
        while (p < i) {
            while (p < i && sh_ws(s[p])) p++;
            size_t w = p;
            while (p < i && !sh_ws(s[p])) p++;
            if (p == w) break;
            const char *t = data(s) + w;
            size_t n = p - w;
            if (!words++) { mine = !out->given && pc_find(t, n) == f; if (mine) out->given = 1; continue; }
            if (!mine) break;
            if (n == 1 && t[0] == '*') out->all = 1;
            else if (n == 6 && memcmp(t, "'self'", 6) == 0) out->self = 1;
            else if (n == 5 && memcmp(t, "'src'", 5) == 0) out->src = 1;
            else if (n != 6 || memcmp(t, "'none'", 6) != 0) pc_rule_origin(out, t, n);
        }
        if (mine && words == 1) out->src = 1;
    }
    if (!out->given && f == pc_find("fullscreen", 10) && sh_attr_z(d, x, "allowfullscreen")) { out->given = 1; out->all = 1; }
}

/* ---- a policy asked ---- */

/* every origin, for a feature no rule names; a page of the network's has unload no more (Chromium's deprecation) */
static int pc_open(js_vm *vm, int f) {
    char og[PC_ORIGIN];
    if (strcmp(pc_name(f), "unload") != 0) return pc_features[f][0] == '*';
    sh_origin(vm, og, PC_ORIGIN);
    return strncmp(og, "http", 4) != 0;
}
/* ... for the document's own origin (same), which has every other feature */
static int pc_default(js_vm *vm, int f, int same) { return (same && strcmp(pc_name(f), "unload") != 0) || pc_open(vm, f); }
static int pc_inherited(js_vm *vm, int f);
/* whether the document of the VM lets an origin have the feature (same: it is the document's) */
static int pc_allows(js_vm *vm, int f, const char *origin, int same) {
    char self[PC_ORIGIN];
    pc_rule r = { 0 };
    if (!pc_inherited(vm, f)) return 0;
    sh_origin(vm, self, PC_ORIGIN);
    if (strcmp(origin, "null") != 0 && strcmp(origin, self) == 0) same = 1;
    pc_header(vm, f, &r);
    if (r.given) return r.all || (r.self && same) || pc_rule_has(&r, origin);
    return pc_default(vm, f, same);
}
/* whether the document that the iframe x of the VM's document holds, of an origin (same: its parent's), has the feature: as it
   finds it itself (within), or as its parent sees it (a sandboxed document finds itself without focus-without-user-activation) */
static int pc_framed(js_vm *vm, uint32_t x, int f, const char *origin, int same, int within) {
    char self[PC_ORIGIN];
    pc_rule r = { 0 }, a = { 0 };
    sh_origin(vm, self, PC_ORIGIN);
    if (!pc_allows(vm, f, self, 1)) return 0;
    pc_header(vm, f, &r);
    if (r.given && !(r.all || (r.self && same) || pc_rule_has(&r, origin))) return 0;
    pc_allow(vm->host->d, x, f, &a);
    if (a.given) return a.all || a.src || (a.self && same) || pc_rule_has(&a, origin);
    if (within && f == pc_find("focus-without-user-activation", 29) && sh_attr_z(vm->host->d, x, "sandbox")) return 0;
    return pc_default(vm, f, same);
}
static int pc_inherited(js_vm *vm, int f) {
    struct js_host *h = vm->host;
    if (!h->fr || !h->frame) return 1;
    const sh_frames *fr = h->fr;
    uint32_t p = fr->f[h->frame].parent;
    return pc_framed(fr->vm[p], fr->f[h->frame].iframe, f, fr->f[h->frame].origin_text, fr->f[h->frame].origin && fr->f[h->frame].origin == fr->f[p].origin, 1);
}

/* the origin of the document an iframe's src names; *same when it is its parent's own */
static void pc_src_origin(js_vm *vm, uint32_t x, char *out, int *same) {
    const dom_document *d = vm->host->d;
    uint32_t src = sh_attr_z(d, x, "src"), box = sh_attr_z(d, x, "sandbox");
    char self[PC_ORIGIN];
    vector<char> base, u;
    snprintf(out, PC_ORIGIN, "null");
    *same = 0;
    if (box) {
        /* a sandbox without allow-same-origin: an origin of its own */
        vector<char> t;
        append_range(t, text_ptr(d, d->attr[box].value), d->attr[box].value.len);
        for (size_t i = 0; i < len(t); i++) if (t[i] >= 'A' && t[i] <= 'Z') t[i] = (char)(t[i] + 32);
        push(t, 0);
        if (!strstr(data(t), "allow-same-origin")) return;
    }
    sh_origin(vm, self, PC_ORIGIN);
    *same = 1;
    snprintf(out, PC_ORIGIN, "%s", self);
    if (!src || sh_attr_z(d, x, "srcdoc")) return;
    sh_page_url_v(vm, &base);
    push(base, 0);
    if (!net_url_whole(data(base), text_ptr(d, d->attr[src].value), d->attr[src].value.len, -1, &u)) return;
    push(u, 0);
    if (strncmp(data(u), "about:", 6) == 0) return;
    if (!net_url_origin(data(u), out, PC_ORIGIN)) snprintf(out, PC_ORIGIN, "null");
    *same = strcmp(out, "null") != 0 && strcmp(out, self) == 0;
}

/* a policy's object asked for a feature: whose policy (x: an iframe's of the document), its own origin */
typedef struct pc_scope { uint32_t x; int same; char origin[PC_ORIGIN]; } pc_scope;
static void pc_scope_of(js_vm *vm, uint32_t o, pc_scope *s) {
    jv w = idl_field(vm, o, KEPT_policy_of);
    s->x = jv_is_obj(w) ? sh_node(vm, w, 0) : 0;
    s->same = 1;
    if (s->x) pc_src_origin(vm, s->x, s->origin, &s->same);
    else sh_origin(vm, s->origin, PC_ORIGIN);
}
/* a parent sees unload in a frame's document of an origin of its own, which finds itself without */
static int pc_unloads(const pc_scope *s, int f) { return s->x && strcmp(s->origin, "null") == 0 && strcmp(pc_name(f), "unload") == 0; }
/* the feature for an origin (0: the policy's own) */
static int pc_ask(js_vm *vm, const pc_scope *s, int f, const char *origin) {
    if (!s->x) return pc_allows(vm, f, origin ? origin : s->origin, !origin);
    if (pc_unloads(s, f)) return 1;
    if (!pc_framed(vm, s->x, f, s->origin, s->same, 0)) return 0;
    return !origin || pc_open(vm, f) || (strcmp(origin, "null") != 0 && strcmp(origin, s->origin) == 0);
}
static void pc_push(js_vm *vm, uint32_t arr, const char *s, size_t n) { js_array_push(vm, arr, sh_str(vm, s, n)); }
static jv pc_list(js_vm *vm, const pc_scope *s, int f) {
    uint32_t arr = js_array_new(vm, 0);
    pc_rule r = { 0 };
    if (s->x ? !pc_ask(vm, s, f, 0) : !pc_inherited(vm, f)) return jv_obj(arr);
    if (!s->x) pc_header(vm, f, &r);
    if (r.given ? r.all : pc_open(vm, f) || pc_unloads(s, f)) { pc_push(vm, arr, "*", 1); return jv_obj(arr); }
    if ((!r.given || r.self) && strcmp(pc_name(f), "unload") != 0 && strcmp(s->origin, "null") != 0) pc_push(vm, arr, s->origin, strlen(s->origin));
    for (size_t i = 0, b = 0; i < len(r.origins); i++) if (r.origins[i] == '\n') { pc_push(vm, arr, data(r.origins) + b, i - b); b = i + 1; }
    return jv_obj(arr);
}
/* the feature an argument names: -1 with a line on the console for one there is none of, -2 when it threw */
static int pc_arg(js_vm *vm, jv v, vector<char> *name) {
    char m[300];
    if (!sh_utf8(vm, v, name)) return -2;
    int f = pc_find(data(*name), len(*name));
    if (f >= 0) return f;
    snprintf(m, sizeof m, "Unrecognized feature: '%.*s'.", (int)(len(*name) < 200 ? len(*name) : 200), data(*name));
    js_console(vm, 2, js_str_utf8(vm, m, strlen(m)));
    return -1;
}

jv script_policy_get(js_vm *vm, uint32_t m, uint32_t o) {
    uint32_t p = idl_new(vm, IDL_PermissionsPolicy, 0);
    if (m == HTMLIFrameElement_featurePolicy) idl_set_field(vm, p, KEPT_policy_of, jv_obj(o));
    return jv_obj(p);
}
jv script_policy_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    pc_scope s;
    vector<char> name, url;
    char og[PC_ORIGIN], t[700];
    if (m == PermissionsPolicy_features || m == PermissionsPolicy_allowedFeatures) {
        uint32_t arr = js_array_new(vm, 0);
        pc_scope_of(vm, o, &s);
        for (int f = 0; f < PC_N; f++) if (m == PermissionsPolicy_features || pc_ask(vm, &s, f, 0)) pc_push(vm, arr, pc_name(f), strlen(pc_name(f)));
        return jv_obj(arr);
    }
    int f = pc_arg(vm, js_arg(vm, args, argc, 0), &name);
    if (f == -2) return JV_HOLE;
    if (m == PermissionsPolicy_getAllowlistForFeature) {
        if (f < 0) return jv_obj(js_array_new(vm, 0));
        pc_scope_of(vm, o, &s);
        return pc_list(vm, &s, f);
    }
    jv u = js_arg(vm, args, argc, 1);
    if (u != JV_UNDEF && !sh_utf8(vm, u, &url)) return JV_HOLE;
    if (f < 0) return JV_FALSE;
    pc_scope_of(vm, o, &s);
    if (u == JV_UNDEF) return jv_bool(pc_ask(vm, &s, f, 0));
    push(url, 0);
    if (net_url_origin(data(url), og, sizeof og) && strcmp(og, "null") != 0) return jv_bool(pc_ask(vm, &s, f, og));
    snprintf(t, sizeof t, "Invalid origin url for feature '%s': %.400s.", pc_name(f), data(url));
    js_console(vm, 2, js_str_utf8(vm, t, strlen(t)));
    return JV_FALSE;
}
