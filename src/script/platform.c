/* src/script/platform.c -- the small interfaces pages ask for first (Phase 12at, item 3): each a few lines over what the
   units around it know (src/script/idl/platform.pl lists them).

   BASE64 (Infra's forgiving decode): white space left out, the padding asked for only where it is written, the bits
   past the last byte let go. A string's characters are its bytes both ways.

   SEEN OR NOT: checkVisibility() reads the page's computed styles on the flat tree (a slotted node below its slot, a
   shadow tree's below its host). A closed details element's content is no part of the page; content-visibility is no
   property of the cascade's yet, so nothing is left out for it. */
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
#include "idl/nodes.h"
#include "idl/platform.h"

int sh_utf8(js_vm *vm, jv v, vector<char> *out);
void sh_page_url_v(js_vm *vm, vector<char> *out);
int net_url_origin(const char *url, char *out, size_t cap);
void form_options(const dom_document *d, uint32_t s, vector<uint32_t> *opts, vector<uint8_t> *how);

/* an options argument: undefined and null are none, an object is read; 0 for any other, refused by the dictionary's name */
static int pf_options(js_vm *vm, jv v, const char *dictionary) {
    char m[120];
    if (jv_is_nullish(v) || jv_is_obj(v)) return 1;
    snprintf(m, sizeof m, "The provided value is not of type '%s'.", dictionary);
    idl_throw(vm, m);
    return 0;
}
/* a boolean member of one, false when it is not there; -1 when reading it threw */
static int pf_flag(js_vm *vm, jv options, const char *name) {
    if (!jv_is_obj(options)) return 0;
    jv v = js_get(vm, options, js_atom_ascii(vm, name));
    return vm->throwing ? -1 : js_truthy(vm, v);
}

/* ---- nodes: the root, whether an element is seen ---- */

static jv pf_root(js_vm *vm, uint32_t o, jv options) {
    if (!pf_options(vm, options, "GetRootNodeOptions")) return JV_HOLE;
    int composed = pf_flag(vm, options, "composed");
    uint32_t x = composed < 0 ? 0 : sh_node(vm, jv_obj(o), 1);
    if (!x) return JV_HOLE;
    const dom_document *d = vm->host->d;
    for (;;) {
        while (d->node[x].parent) x = d->node[x].parent;
        uint32_t host = composed ? script_shadow_host(d, x) : 0;
        if (!host) return sh_wrap(vm, x);
        x = host;
    }
}

/* whether x is in the content of a closed details element, its parent p: all but its first summary */
static int pf_closed(const dom_document *d, uint32_t x, uint32_t p) {
    if (!sh_named(d, p, "details") || sh_attr_z(d, p, "open")) return 0;
    uint32_t c = d->node[p].first_child;
    while (c && !sh_named(d, c, "summary")) c = d->node[c].next_sibling;
    return c != x;
}
/* x has no box whatever its display is: a hidden input; an option of a drop-down, or a group of them */
static int pf_boxless(const dom_document *d, uint32_t x) {
    uint32_t a = sh_named(d, x, "input") ? sh_attr_z(d, x, "type") : 0, s = x;
    if (a) return d->attr[a].value.len == 6 && sh_ci_eq(text_ptr(d, d->attr[a].value), "hidden", 6);
    if (!sh_named(d, x, "option") && !sh_named(d, x, "optgroup")) return 0;
    while (s && !sh_named(d, s, "select")) s = d->node[s].parent;
    if (!s || sh_attr_z(d, s, "multiple")) return 0;
    a = sh_attr_z(d, s, "size");
    return !a || !d->attr[a].value.len || atoi(text_ptr(d, d->attr[a].value)) <= 1;
}
/* checkVisibility(options), CSSOM View 6: the options read in Web IDL's order, each under both of its names */
static jv pf_visible(js_vm *vm, uint32_t o, jv options) {
    static const char *const names[] = { "checkOpacity", "checkVisibilityCSS", "contentVisibilityAuto", "opacityProperty", "visibilityProperty" };
    int on[5];
    if (!pf_options(vm, options, "CheckVisibilityOptions")) return JV_HOLE;
    for (int i = 0; i < 5; i++) if ((on[i] = pf_flag(vm, options, names[i])) < 0) return JV_HOLE;
    uint32_t x = sh_node(vm, jv_obj(o), 1);
    if (!x) return JV_HOLE;
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    if (!sh_connected(d, x) || script_view_is(h, x, SV_DISPLAY, "contents") || pf_boxless(d, x)) return JV_FALSE;
    if ((on[1] || on[4]) && !script_view_is(h, x, SV_VISIBILITY, "visible")) return JV_FALSE;
    for (uint32_t y = x; y && d->node[y].kind != DOM_NODE_KIND_DOCUMENT;) {
        uint32_t p = script_event_parent(d, y, x, 1);
        if (d->node[y].kind == DOM_NODE_KIND_ELEMENT) {
            if (!script_view_is(h, y, SV_DISPLAY, 0) || script_view_is(h, y, SV_DISPLAY, "none")) return JV_FALSE;
            if ((on[0] || on[3]) && script_view_is(h, y, SV_OPACITY, "0")) return JV_FALSE;
            if (p && pf_closed(d, y, p)) return JV_FALSE;
        }
        y = p;
    }
    return JV_TRUE;
}

/* ---- Image and Option ---- */

/* an attribute that reflects an unsigned long: modulo 2^32, one past 2^31 - 1 its default, 0 (HTML 2.6.1) */
static void pf_ulong_attr(dom_document *d, dom_node_h x, const char *name, double v) {
    uint32_t u = (uint32_t)js_to_int32(v);
    char t[16];
    snprintf(t, sizeof t, "%u", (unsigned)(u > 0x7FFFFFFFu ? 0 : u));
    dom_set_attribute(d, x, name, strlen(name), t, strlen(t));
}
static jv pf_image(js_vm *vm, uint32_t args, uint32_t argc) {
    double v[2] = { 0, 0 };
    if (argc > 2) argc = 2;
    while (argc && js_arg(vm, args, argc, argc - 1) == JV_UNDEF) argc--;
    for (uint32_t i = 0; i < argc; i++) {
        v[i] = js_to_number(vm, js_arg(vm, args, argc, i));
        if (vm->throwing) return JV_HOLE;
    }
    dom_document *d = vm->host->d;
    dom_node_h x = dom_create_element(d, "img", 3);
    if (argc) pf_ulong_attr(d, x, "width", v[0]);
    if (argc > 1) pf_ulong_attr(d, x, "height", v[1]);
    return sh_wrap(vm, x.index);
}
/* an option's selectedness is its selected attribute here (src/script/elements.c) */
static jv pf_option(js_vm *vm, uint32_t args, uint32_t argc) {
    jv text = js_arg(vm, args, argc, 0), value = js_arg(vm, args, argc, 1);
    int selected = js_truthy(vm, js_arg(vm, args, argc, 2)) || js_truthy(vm, js_arg(vm, args, argc, 3));
    vector<char> t, v;
    if (text != JV_UNDEF && !sh_utf8(vm, text, &t)) return JV_HOLE;
    if (value != JV_UNDEF && !sh_utf8(vm, value, &v)) return JV_HOLE;
    dom_document *d = vm->host->d;
    dom_node_h x = dom_create_element(d, "option", 6);
    if (len(t)) {
        dom_node_h c = dom_create_text(d, data(t), len(t));
        dom_append_child(d, x, c);
    }
    if (value != JV_UNDEF) dom_set_attribute(d, x, "value", 5, data(v), len(v));
    if (selected) dom_set_attribute(d, x, "selected", 8, "", 0);
    return sh_wrap(vm, x.index);
}

/* an option's text: its characters but a script's, white space at its ends off, each run of it one space */
static void pf_option_text(const dom_document *d, uint32_t x, vector<char> *out) {
    int gap = 0;
    clear(*out);
    for (uint32_t c = d->node[x].first_child; c;) {
        amb_span s = d->node[c].kind == DOM_NODE_KIND_TEXT ? d->node[c].value : (amb_span){ 0, 0 };
        for (uint32_t i = 0; i < s.len; i++) {
            char q = text_ptr(d, s)[i];
            if (sh_ws(q)) { gap = 1; continue; }
            if (gap && len(*out)) push(*out, ' ');
            gap = 0;
            push(*out, q);
        }
        if (d->node[c].first_child && !sh_named(d, c, "script")) { c = d->node[c].first_child; continue; }
        while (c && c != x && !d->node[c].next_sibling) c = d->node[c].parent;
        c = c && c != x ? d->node[c].next_sibling : 0;
    }
}
/* its label: the attribute's, unless that is empty: its text */
static jv pf_option_label(js_vm *vm, uint32_t x, int label) {
    const dom_document *d = vm->host->d;
    uint32_t a = label ? sh_attr_z(d, x, "label") : 0;
    vector<char> t;
    if (a && d->attr[a].value.len) return sh_span(vm, d, d->attr[a].value);
    pf_option_text(d, x, &t);
    return sh_str(vm, data(t), len(t));
}
/* its place among its select's */
static jv pf_option_index(js_vm *vm, uint32_t x) {
    const dom_document *d = vm->host->d;
    vector<uint32_t> opts;
    vector<uint8_t> how;
    uint32_t s = d->node[x].parent;
    if (s && sh_named(d, s, "optgroup")) s = d->node[s].parent;
    if (!s || !sh_named(d, s, "select")) return jv_num(0);
    form_options(d, s, &opts, &how);
    for (size_t i = 0; i < len(opts); i++) if (opts[i] == x) return jv_num((double)i);
    return jv_num(0);
}

/* ---- base64 ---- */

static jv pf_btoa(js_vm *vm, jv v) {
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    uint32_t s = idl_string(vm, v);
    if (!s) return JV_HOLE;
    js_str_flatten(vm, s);
    size_t n = vm->strs[s].len, from = vm->strs[s].off;
    vector<uint16_t> out;
    resize(&out, (n + 2) / 3 * 4);
    for (size_t i = 0; i < n; i++) if (vm->units[from + i] > 0xFF) return idl_throw_dom(vm, "InvalidCharacterError", "The string to be encoded contains characters outside of the Latin1 range.");
    for (size_t i = 0, q = 0; i < n; i += 3, q += 4) {
        uint32_t left = (uint32_t)(n - i), a = (uint32_t)vm->units[from + i] << 16;
        if (left > 1) a |= (uint32_t)vm->units[from + i + 1] << 8;
        if (left > 2) a |= vm->units[from + i + 2];
        out[q] = (uint16_t)digits[a >> 18];
        out[q + 1] = (uint16_t)digits[a >> 12 & 63];
        out[q + 2] = (uint16_t)(left > 1 ? digits[a >> 6 & 63] : '=');
        out[q + 3] = (uint16_t)(left > 2 ? digits[a & 63] : '=');
    }
    return jv_str(js_str_new(vm, data(out), len(out)));
}
/* a digit's six bits; 64 for none */
static uint32_t pf_digit(uint32_t c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    return c == '+' ? 62 : c == '/' ? 63 : 64;
}
static jv pf_atob(js_vm *vm, jv v) {
    uint32_t s = idl_string(vm, v), bits = 0, have = 0;
    if (!s) return JV_HOLE;
    js_str_flatten(vm, s);
    size_t n = vm->strs[s].len, from = vm->strs[s].off, digits = 0, pads = 0, q = 0;
    int bad = 0;
    for (size_t i = 0; i < n; i++) {
        uint32_t c = vm->units[from + i];
        if (c > 0xFF) return idl_throw_dom(vm, "InvalidCharacterError", "The string to be decoded contains characters outside of the Latin1 range.");
        if (c == ' ' || c == '\t' || c == '\n' || c == '\f' || c == '\r') continue;
        if (c == '=') pads++;
        else if (pads || pf_digit(c) == 64) bad = 1;
        else digits++;
    }
    /* padding only as much as makes the last four whole; no lone digit at the end */
    if (bad || digits % 4 == 1 || (pads && (pads > 2 || (digits + pads) % 4))) return idl_throw_dom(vm, "InvalidCharacterError", "The string to be decoded is not correctly encoded.");
    vector<uint16_t> out;
    resize(&out, digits * 3 / 4);
    for (size_t i = 0; i < n; i++) {
        uint32_t d = pf_digit(vm->units[from + i]);
        if (d == 64) continue;
        bits = bits << 6 | d;
        have += 6;
        if (have < 8) continue;
        have -= 8;
        out[q++] = (uint16_t)(bits >> have & 0xFF);
    }
    return jv_str(js_str_new(vm, data(out), len(out)));
}

/* ---- the page's place ---- */

/* the document's origin as it is written: its frame's (the page's is there once its frames are), or its URL's; "null" for
   an opaque one */
void sh_origin(js_vm *vm, char *out, size_t cap) {
    struct js_host *h = vm->host;
    vector<char> u;
    if (h->fr && h->fr->f[h->frame].origin_text[0]) { snprintf(out, cap, "%s", h->fr->f[h->frame].origin_text); return; }
    sh_page_url_v(vm, &u);
    push(u, 0);
    if (!net_url_origin(data(u), out, cap)) snprintf(out, cap, "null");
}
/* a URL whose origin is potentially trustworthy (Secure Contexts 3.1): https:, wss:, file:, this machine's own */
static int pf_trusted(const char *u) {
    char og[300];
    if (strncmp(u, "https:", 6) == 0 || strncmp(u, "wss:", 4) == 0 || strncmp(u, "file:", 5) == 0) return 1;
    if (!net_url_origin(u, og, sizeof og) || strncmp(og, "http://", 7) != 0) return 0;
    const char *host = og + 7;
    size_t n = strcspn(host, host[0] == '[' ? "]" : ":");
    if (strncmp(host, "127.", 4) == 0 && strspn(host, "0123456789.") >= n) return 1;
    return strncmp(host, "[::1]", 5) == 0 || (n == 9 && strncmp(host, "localhost", 9) == 0) || (n > 10 && strncmp(host + n - 10, ".localhost", 10) == 0);
}
/* the page and every document above it: one of about:'s is as its parent is */
static int pf_secure(js_vm *vm) {
    struct js_host *h = vm->host;
    for (uint32_t k = h->frame;; k = h->fr->f[k].parent) {
        vector<char> u;
        sh_page_url_v(h->fr ? h->fr->vm[k] : vm, &u);
        push(u, 0);
        if (!pf_trusted(data(u)) && (!k || strncmp(data(u), "about:", 6) != 0)) return 0;
        if (!k) return 1;
    }
}

jv script_platform_get(js_vm *vm, uint32_t m, uint32_t o) {
    struct js_host *h = vm->host;
    char t[512];
    switch (m) {
    case window_isSecureContext: return jv_bool(pf_secure(vm));
    case window_origin: sh_origin(vm, t, sizeof t); return sh_cstr(vm, t);
    case window_originAgentCluster: sh_origin(vm, t, sizeof t); return jv_bool(strncmp(t, "http", 4) == 0);
    case window_status: {
        jv v = idl_field(vm, o, KEPT_status);
        return v == JV_HOLE ? jv_str(A_EMPTY) : v;
    }
    case window_external: return jv_obj(idl_new(vm, IDL_External, 0));
    case window_clientInformation: return idl_same(vm, o, AREA_nodes, window_navigator);
    case window_visualViewport: return jv_obj(idl_new(vm, IDL_VisualViewport, 0));
    case window_locationbar: case window_menubar: case window_personalbar: case window_scrollbars: case window_statusbar: case window_toolbar:
        return jv_obj(idl_new(vm, IDL_BarProp, 0));
    case VisualViewport_width: return jv_num(h->view_w);
    case VisualViewport_height: return jv_num(h->view_h);
    case VisualViewport_pageLeft: case VisualViewport_pageTop: {
        jv v = idl_field(vm, vm->global, m == VisualViewport_pageLeft ? window_scrollX : window_scrollY);
        return jv_is_num(v) ? v : jv_num(0);
    }
    case Navigator_appVersion: {
        /* the user agent past its first slash */
        jv ua = script_nodes_get(vm, Navigator_userAgent, o);
        vector<char> u;
        if (!sh_utf8(vm, ua, &u)) return JV_HOLE;
        size_t i = 0;
        while (i < len(u) && u[i] != '/') i++;
        return i < len(u) ? sh_str(vm, data(u) + i + 1, len(u) - i - 1) : ua;
    }
    case HTMLOptionElement_text: case HTMLOptionElement_label: return pf_option_label(vm, vm->objs[o].a, m == HTMLOptionElement_label);
    case HTMLOptionElement_index: return pf_option_index(vm, vm->objs[o].a);
    case Navigator_plugins: return jv_obj(idl_new(vm, IDL_PluginArray, 0));
    case Navigator_mimeTypes: return jv_obj(idl_new(vm, IDL_MimeTypeArray, 0));
    default: return JV_UNDEF;
    }
}
/* window.status, a string; an option's text and label */
void script_platform_set(js_vm *vm, uint32_t m, uint32_t o, jv v) {
    uint32_t s = idl_string(vm, v);
    if (!s) return;
    if (m == window_status) idl_set_field(vm, o, KEPT_status, jv_str(s));
    else if (m == HTMLOptionElement_text) script_nodes_set(vm, Node_textContent, o, jv_str(s));
    else if (m == HTMLOptionElement_label) sh_set_attr_v(vm, vm->objs[o].a, "label", jv_str(s));
}
/* an orientation the screen may be held to: headless Chromium takes each, and stays as it is */
static jv pf_lock(js_vm *vm, jv v) {
    static const char *const ways[] = { "any", "natural", "landscape", "portrait", "portrait-primary", "portrait-secondary",
                                        "landscape-primary", "landscape-secondary" };
    vector<char> t;
    char m[200];
    if (!sh_utf8(vm, v, &t)) return JV_HOLE;
    push(t, 0);
    for (size_t i = 0; i < sizeof ways / sizeof ways[0]; i++) if (strcmp(ways[i], data(t)) == 0) return jv_obj(js_promise_of(vm, JV_UNDEF));
    snprintf(m, sizeof m, "The provided value '%.80s' is not a valid enum value of type OrientationLockType.", data(t));
    return idl_throw(vm, m);
}
jv script_platform_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    jv a0 = js_arg(vm, args, argc, 0);
    switch (m) {
    case Node_getRootNode: return pf_root(vm, o, a0);
    case Element_checkVisibility: return pf_visible(vm, o, a0);
    case window_atob: return pf_atob(vm, a0);
    case window_btoa: return pf_btoa(vm, a0);
    case window_queueMicrotask:
        if (!js_is_callable(vm, a0)) return idl_throw(vm, "parameter 1 is not of type 'Function'.");
        js_job_push(vm, JOB_CALL, 0, a0, JV_UNDEF, JV_UNDEF);
        return JV_UNDEF;
    case ScreenOrientation_lock: return pf_lock(vm, a0);
    case Navigator_javaEnabled: return JV_FALSE;
    case PluginArray_item: return JV_NULL;
    default: return JV_UNDEF;
    }
}
jv script_platform_new(js_vm *vm, uint32_t m, uint32_t iface, uint32_t args, uint32_t argc, jv newt) {
    (void)iface; (void)newt;
    return m == Image_new ? pf_image(vm, args, argc) : pf_option(vm, args, argc);
}
